/* SPDX-License-Identifier: GPL-3.0-only */
#include "sample_cursor.h"

#include <math.h>

ss_audio_result_t ss_sample_step(uint32_t source_rate_hz,
                                 uint32_t output_rate_hz,
                                 const ss_sample_pitch_t *pitch,
                                 double *out_step)
{
    double cents = 0.0, step;
    if (out_step == NULL) return SS_AUDIO_INVALID;
    *out_step = 0.0;
    if (pitch == NULL || source_rate_hz == 0 || output_rate_hz == 0 ||
        (pitch->tonal != 0 && pitch->tonal != 1)) {
        return SS_AUDIO_INVALID;
    }
    if (pitch->tonal) {
        if (pitch->root_midi > 127 || pitch->target_midi > 127 ||
            pitch->root_cents < -99 || pitch->root_cents > 99 ||
            pitch->target_cents < -1200 || pitch->target_cents > 1200 ||
            pitch->user_cents < -1200 || pitch->user_cents > 1200) {
            return SS_AUDIO_INVALID;
        }
        /* Convertir antes de restar para evitar promoción unsigned/MIDI. */
        cents = 100.0 * ((double)pitch->target_midi - pitch->root_midi) +
                pitch->target_cents + pitch->user_cents - pitch->root_cents;
    }
    step = ((double)source_rate_hz / output_rate_hz) *
           pow(2.0, cents / 1200.0);
    if (!isfinite(step) || step < SS_SAMPLE_MIN_STEP ||
        step > SS_SAMPLE_MAX_STEP) {
        return SS_AUDIO_RANGE;
    }
    *out_step = step;
    return SS_AUDIO_OK;
}

ss_audio_result_t ss_sample_cursor_prepare(ss_sample_cursor_t *cursor,
                                           const ss_pcm_source_t *source,
                                           uint32_t output_rate_hz,
                                           const ss_sample_pitch_t *pitch)
{
    ss_sample_cursor_t candidate = {0};
    ss_audio_result_t result;
    if (cursor == NULL) return SS_AUDIO_INVALID;
    result = ss_pcm_source_validate(source);
    if (result == SS_AUDIO_OK) {
        candidate.source = *source;
        result = ss_sample_step(source->sample_rate_hz, output_rate_hz,
                                pitch, &candidate.step);
    }
    /* Completar lecturas antes de escribir: source puede ser cursor.source. */
    *cursor = (ss_sample_cursor_t){0};
    if (result == SS_AUDIO_OK) {
        candidate.active = 1;
        *cursor = candidate;
    }
    return result;
}

static ss_audio_result_t validate_cursor(const ss_sample_cursor_t *cursor)
{
    ss_audio_result_t result;
    if (cursor == NULL) return SS_AUDIO_INVALID;
    result = ss_pcm_source_validate(&cursor->source);
    if (result != SS_AUDIO_OK) return result;
    if (!isfinite(cursor->step) || cursor->step < SS_SAMPLE_MIN_STEP ||
        cursor->step > SS_SAMPLE_MAX_STEP ||
        !isfinite(cursor->fraction) || cursor->fraction < 0.0 ||
        cursor->fraction >= 1.0 ||
        (cursor->active != 0 && cursor->active != 1) ||
        cursor->source_frame > cursor->source.frame_count ||
        (cursor->active && cursor->source_frame == cursor->source.frame_count)) {
        return SS_AUDIO_INVALID;
    }
    return SS_AUDIO_OK;
}

static void advance_cursor(ss_sample_cursor_t *cursor)
{
    /* step<=4 y fraction<1: conversión a uint32 definida, sin loops de seek.
     * No convertir source_frame64 a double. Restar sólo tras validación. */
    double phase = cursor->fraction + cursor->step;
    uint32_t whole = (uint32_t)phase;
    uint64_t remaining = cursor->source.frame_count - cursor->source_frame;
    if ((uint64_t)whole >= remaining) {
        cursor->source_frame = cursor->source.frame_count;
        cursor->fraction = 0.0;
        cursor->active = 0;
    } else {
        cursor->source_frame += whole;
        cursor->fraction = phase - whole;
    }
}

ss_audio_result_t ss_sample_cursor_render(ss_sample_cursor_t *cursor,
                                          float *out, uint32_t out_frames,
                                          uint32_t *rendered_frames)
{
    ss_audio_result_t result;
    uint32_t i, rendered = 0;
    if (rendered_frames != NULL) *rendered_frames = 0;
    /* Un buffer de este tamaño debe ser representable antes de escribirlo. */
    if (out_frames != 0 && SIZE_MAX / out_frames < sizeof(float)) {
        return SS_AUDIO_RANGE;
    }
    if (out_frames != 0 && out == NULL) return SS_AUDIO_INVALID;
    for (i = 0; i < out_frames; ++i) out[i] = 0.0f;
    if (rendered_frames == NULL) return SS_AUDIO_INVALID;
    result = validate_cursor(cursor);
    if (result != SS_AUDIO_OK) return result;
    for (i = 0; i < out_frames && cursor->active; ++i) {
        result = ss_pcm_linear(&cursor->source, cursor->source_frame,
                               cursor->fraction, &out[i]);
        if (result != SS_AUDIO_OK) {
            cursor->active = 0;
            *rendered_frames = rendered;
            return result;
        }
        ++rendered;
        advance_cursor(cursor);
    }
    *rendered_frames = rendered;
    return rendered == out_frames ? SS_AUDIO_OK : SS_AUDIO_END;
}
