/* SPDX-License-Identifier: GPL-3.0-only */
#include "pcm_source.h"

#define SS_PCM_SCALE (1.0f / 32768.0f)
/* 2^-24: convierte los 24 bits altos de una fracción Q0.32 en float exacto. */
#define SS_FRAC24_SCALE (1.0f / 16777216.0f)

ss_audio_result_t ss_pcm_source_validate(const ss_pcm_source_t *source)
{
    if (source == NULL || source->data == NULL ||
        source->frame_count == 0 || source->sample_rate_hz == 0) {
        return SS_AUDIO_INVALID;
    }
    if (source->frame_count > SIZE_MAX / sizeof(int16_t)) {
        return SS_AUDIO_RANGE;
    }
    return SS_AUDIO_OK;
}

ss_audio_result_t ss_pcm_source_init(ss_pcm_source_t *out,
                                     const int16_t *data,
                                     uint64_t frame_count,
                                     uint32_t sample_rate_hz)
{
    ss_pcm_source_t candidate;
    ss_audio_result_t result;
    if (out == NULL) return SS_AUDIO_INVALID;
    candidate.data = data;
    candidate.frame_count = frame_count;
    candidate.sample_rate_hz = sample_rate_hz;
    result = ss_pcm_source_validate(&candidate);
    *out = (ss_pcm_source_t){0};
    if (result == SS_AUDIO_OK) *out = candidate;
    return result;
}

ss_audio_result_t ss_pcm_read(const ss_pcm_source_t *source,
                              uint64_t source_frame, float *out)
{
    ss_audio_result_t result;
    if (out == NULL) return SS_AUDIO_INVALID;
    *out = 0.0f;
    result = ss_pcm_source_validate(source);
    if (result != SS_AUDIO_OK) return result;
    if (source_frame >= source->frame_count) return SS_AUDIO_END;
    *out = (float)source->data[(size_t)source_frame] * SS_PCM_SCALE;
    return SS_AUDIO_OK;
}

float ss_pcm_lerp(float first, float next, uint32_t fraction_q32)
{
    /* fraction>>8 < 2^24: la conversión int32->float es exacta. */
    float t = (float)(int32_t)(fraction_q32 >> 8) * SS_FRAC24_SCALE;
    return first + (next - first) * t;
}

ss_audio_result_t ss_pcm_linear(const ss_pcm_source_t *source,
                                uint64_t source_frame, uint32_t fraction_q32,
                                float *out)
{
    ss_audio_result_t result;
    uint64_t next;
    if (out == NULL) return SS_AUDIO_INVALID;
    *out = 0.0f;
    result = ss_pcm_source_validate(source);
    if (result != SS_AUDIO_OK) return result;
    if (source_frame >= source->frame_count) return SS_AUDIO_END;
    /* source_frame < frame_count <= SIZE_MAX / sizeof(int16_t).
     * Evitar sumar 1 al contador antes de comprobar el extremo. */
    next = source_frame;
    if (source_frame < source->frame_count - 1) ++next;
    *out = ss_pcm_lerp((float)source->data[(size_t)source_frame] * SS_PCM_SCALE,
                       (float)source->data[(size_t)next] * SS_PCM_SCALE,
                       fraction_q32);
    return SS_AUDIO_OK;
}

int ss_audio_block_fits(uint32_t out_frames)
{
    static const uint64_t max_frames = SIZE_MAX / sizeof(float);
    return (uint64_t)out_frames <= max_frames;
}
