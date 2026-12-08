/* SPDX-License-Identifier: GPL-3.0-only */
#include "pcm_source.h"

#include <math.h>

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
    *out = (float)source->data[(size_t)source_frame] / 32768.0f;
    return SS_AUDIO_OK;
}

ss_audio_result_t ss_pcm_linear(const ss_pcm_source_t *source,
                                uint64_t source_frame, double fraction,
                                float *out)
{
    ss_audio_result_t result;
    uint64_t next;
    double first_value, next_value;
    if (out == NULL) return SS_AUDIO_INVALID;
    *out = 0.0f;
    if (!isfinite(fraction) || fraction < 0.0 || fraction >= 1.0) {
        return SS_AUDIO_INVALID;
    }
    result = ss_pcm_source_validate(source);
    if (result != SS_AUDIO_OK) return result;
    if (source_frame >= source->frame_count) return SS_AUDIO_END;
    /* source_frame < frame_count <= SIZE_MAX / sizeof(int16_t).
     * Evitar sumar1 al contador antes de comprobar el extremo. */
    next = source_frame;
    if (source_frame < source->frame_count - 1) ++next;
    first_value = source->data[(size_t)source_frame];
    next_value = source->data[(size_t)next];
    *out = (float)((first_value + (next_value - first_value) * fraction)
                    / 32768.0);
    return SS_AUDIO_OK;
}
