/* SPDX-License-Identifier: GPL-3.0-only */
#include "sample_voice.h"

/* Sin <math.h> (toolchain pi32v2 freestanding): un rango cerrado escrito
 * como comparaciones positivas rechaza NaN e infinitos sin isfinite. */
static int unit_range(float value)
{
    return value >= 0.0f && value <= 1.0f;
}

static ss_audio_result_t config_valid(const ss_sample_voice_config_t *config,
                                      const ss_pcm_source_t *source)
{
    const ss_sample_loop_t *loop;
    uint64_t length;
    if (config == NULL || !unit_range(config->gain)) return SS_AUDIO_INVALID;
    loop = &config->loop;
    if (loop->enabled != 0 && loop->enabled != 1) return SS_AUDIO_INVALID;
    if (!loop->enabled) {
        return loop->start_frame == 0 && loop->end_frame == 0 &&
               loop->crossfade_frames == 0 ? SS_AUDIO_OK : SS_AUDIO_INVALID;
    }
    if (loop->start_frame >= loop->end_frame ||
        loop->end_frame > source->frame_count) return SS_AUDIO_RANGE;
    length = loop->end_frame - loop->start_frame;
    /* Dividir por 2 (desplazamiento) en vez de multiplicar X: sin overflow. */
    if (length < 2 || (uint64_t)loop->crossfade_frames > length / 2) {
        return SS_AUDIO_RANGE;
    }
    return SS_AUDIO_OK;
}

static ss_audio_result_t voice_valid(const ss_sample_voice_t *voice)
{
    const ss_sample_cursor_t *cursor;
    ss_audio_result_t result;
    uint64_t end;
    if (voice == NULL) return SS_AUDIO_INVALID;
    cursor = &voice->cursor;
    result = ss_pcm_source_validate(&cursor->source);
    if (result != SS_AUDIO_OK) return result;
    result = config_valid(&voice->config, &cursor->source);
    if (result != SS_AUDIO_OK) return result;
    end = voice->config.loop.enabled ? voice->config.loop.end_frame :
                                      cursor->source.frame_count;
    if (cursor->step_q32 < SS_SAMPLE_MIN_STEP_Q32 ||
        cursor->step_q32 > SS_SAMPLE_MAX_STEP_Q32 ||
        (cursor->active != 0 && cursor->active != 1) ||
        cursor->source_frame > end ||
        (cursor->active && cursor->source_frame == end) ||
        !unit_range(voice->envelope) || !unit_range(voice->release_start) ||
        voice->attack_position > voice->config.attack_frames ||
        voice->release_position > voice->config.release_frames ||
        (voice->releasing != 0 && voice->releasing != 1) ||
        (cursor->active && voice->releasing &&
         voice->release_position == voice->config.release_frames)) {
        return SS_AUDIO_INVALID;
    }
    return SS_AUDIO_OK;
}

ss_audio_result_t ss_sample_voice_prepare(ss_sample_voice_t *voice,
                                          const ss_pcm_source_t *source,
                                          uint32_t output_rate_hz,
                                          const ss_sample_pitch_t *pitch,
                                          const ss_sample_voice_config_t *config)
{
    ss_sample_voice_t candidate = {0};
    ss_audio_result_t result;
    if (voice == NULL) return SS_AUDIO_INVALID;
    result = ss_pcm_source_validate(source);
    if (result == SS_AUDIO_OK) result = config_valid(config, source);
    if (result == SS_AUDIO_OK) {
        candidate.config = *config;
        result = ss_sample_cursor_prepare(&candidate.cursor, source,
                                           output_rate_hz, pitch);
    }
    *voice = (ss_sample_voice_t){0};
    if (result == SS_AUDIO_OK) *voice = candidate;
    return result;
}

ss_audio_result_t ss_sample_voice_note_off(ss_sample_voice_t *voice)
{
    ss_audio_result_t result = voice_valid(voice);
    if (result != SS_AUDIO_OK) return result;
    if (!voice->cursor.active) return SS_AUDIO_END;
    if (voice->releasing) return SS_AUDIO_OK;
    voice->releasing = 1;
    voice->release_start = voice->envelope;
    voice->release_position = 0;
    if (voice->config.release_frames == 0 || voice->envelope == 0.0f) {
        voice->cursor.active = 0;
        voice->envelope = 0.0f;
    }
    return SS_AUDIO_OK;
}

/* Limitar vecino al loop, incluso cuando hay datos posteriores a E. */
static ss_audio_result_t bounded_linear(const ss_sample_voice_t *voice,
                                         uint64_t frame, uint32_t fraction_q32,
                                         float *out)
{
    const ss_sample_loop_t *loop = &voice->config.loop;
    const ss_pcm_source_t *source = &voice->cursor.source;
    float first, next;
    ss_audio_result_t result;
    uint64_t next_frame;
    if (!loop->enabled || frame != loop->end_frame - 1) {
        return ss_pcm_linear(source, frame, fraction_q32, out);
    }
    result = ss_pcm_read(source, frame, &first);
    if (result != SS_AUDIO_OK) return result;
    next_frame = loop->crossfade_frames ? frame : loop->start_frame;
    result = ss_pcm_read(source, next_frame, &next);
    if (result != SS_AUDIO_OK) return result;
    *out = ss_pcm_lerp(first, next, fraction_q32);
    return SS_AUDIO_OK;
}

static ss_audio_result_t read_voice_sample(const ss_sample_voice_t *voice,
                                            float *out)
{
    const ss_sample_loop_t *loop = &voice->config.loop;
    const ss_sample_cursor_t *cursor = &voice->cursor;
    ss_audio_result_t result;
    float tail, head, position, weight;
    uint64_t cross_start, offset, head_frame;
    result = bounded_linear(voice, cursor->source_frame, cursor->fraction_q32, &tail);
    if (result != SS_AUDIO_OK) return result;
    *out = tail;
    if (!loop->enabled || loop->crossfade_frames == 0) return SS_AUDIO_OK;
    cross_start = loop->end_frame - loop->crossfade_frames;
    if (cursor->source_frame < cross_start) return SS_AUDIO_OK;
    /* offset<X<=UINT32_MAX; sólo el desplazamiento relativo pasa a float. */
    offset = cursor->source_frame - cross_start;
    head_frame = loop->start_frame + offset;
    result = bounded_linear(voice, head_frame, cursor->fraction_q32, &head);
    if (result != SS_AUDIO_OK) return result;
    /* Peso (offset+fracción)/X: división float simple, no entera de 64 bits. */
    position = (float)(uint32_t)offset;
    position = ss_pcm_lerp(position, position + 1.0f, cursor->fraction_q32);
    weight = position / (float)loop->crossfade_frames;
    *out = tail + (head - tail) * weight;
    return SS_AUDIO_OK;
}

static void advance_voice(ss_sample_voice_t *voice)
{
    ss_sample_cursor_t *cursor = &voice->cursor;
    const ss_sample_loop_t *loop = &voice->config.loop;
    /* fracción < 2^32 y paso <= 2^34: fase < 5*2^32, entero <= 4. */
    uint64_t phase = (uint64_t)cursor->fraction_q32 + cursor->step_q32;
    uint32_t whole = (uint32_t)(phase >> 32);
    uint64_t end = loop->enabled ? loop->end_frame : cursor->source.frame_count;
    uint64_t remaining = end - cursor->source_frame;
    if ((uint64_t)whole >= remaining) {
        if (loop->enabled) {
            uint64_t begin = loop->start_frame + loop->crossfade_frames;
            uint64_t period = end - begin; /* Validación garantiza >=1. */
            /* remaining>=1 => overshoot<=3: restar el periodo a lo sumo
             * 3 veces sustituye `%` de 64 bits (__umoddi3 en 32 bits). */
            uint64_t overshoot = (uint64_t)whole - remaining;
            while (overshoot >= period) overshoot -= period;
            cursor->source_frame = begin + overshoot;
            cursor->fraction_q32 = (uint32_t)phase;
        } else {
            cursor->source_frame = end;
            cursor->fraction_q32 = 0;
            cursor->active = 0;
        }
    } else {
        cursor->source_frame += whole;
        cursor->fraction_q32 = (uint32_t)phase;
    }
}

static int advance_envelope(ss_sample_voice_t *voice)
{
    if (voice->releasing) {
        ++voice->release_position; /* <R<=UINT32_MAX antes de avanzar. */
        voice->envelope = voice->release_start *
            ((float)(voice->config.release_frames - voice->release_position) /
             (float)voice->config.release_frames);
        return voice->release_position == voice->config.release_frames;
    }
    if (voice->config.attack_frames == 0) {
        voice->envelope = 1.0f;
    } else if (voice->attack_position < voice->config.attack_frames) {
        ++voice->attack_position;
        voice->envelope = (float)voice->attack_position /
                          (float)voice->config.attack_frames;
    }
    return 0;
}

ss_audio_result_t ss_sample_voice_render(ss_sample_voice_t *voice,
                                         float *out, uint32_t out_frames,
                                         uint32_t *rendered_frames)
{
    ss_audio_result_t result;
    uint32_t i, rendered = 0;
    if (rendered_frames != NULL) *rendered_frames = 0;
    if (!ss_audio_block_fits(out_frames)) return SS_AUDIO_RANGE;
    if (out_frames != 0 && out == NULL) return SS_AUDIO_INVALID;
    for (i = 0; i < out_frames; ++i) out[i] = 0.0f;
    if (rendered_frames == NULL) return SS_AUDIO_INVALID;
    result = voice_valid(voice);
    if (result != SS_AUDIO_OK) return result;
    for (i = 0; i < out_frames && voice->cursor.active; ++i) {
        float sample;
        int release_finished;
        result = read_voice_sample(voice, &sample);
        if (result != SS_AUDIO_OK) {
            voice->cursor.active = 0;
            *rendered_frames = rendered;
            return result;
        }
        release_finished = advance_envelope(voice);
        out[i] = sample * voice->envelope * voice->config.gain;
        ++rendered;
        if (release_finished) {
            voice->cursor.active = 0;
            voice->envelope = 0.0f;
        } else {
            advance_voice(voice);
        }
    }
    *rendered_frames = rendered;
    return rendered == out_frames ? SS_AUDIO_OK : SS_AUDIO_END;
}
