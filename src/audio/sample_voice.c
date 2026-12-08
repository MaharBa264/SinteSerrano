/* SPDX-License-Identifier: GPL-3.0-only */
/* Stubs previos a implementación: comparación rojo/verde pendiente CI. */
#include "sample_voice.h"
ss_audio_result_t ss_sample_voice_prepare(ss_sample_voice_t *v,
    const ss_pcm_source_t *s, uint32_t r, const ss_sample_pitch_t *p,
    const ss_sample_voice_config_t *c)
{
    if (v) *v = (ss_sample_voice_t){0};
    (void)s; (void)r; (void)p; (void)c;
    return SS_AUDIO_INVALID;
}
ss_audio_result_t ss_sample_voice_note_off(ss_sample_voice_t *v)
{ (void)v; return SS_AUDIO_INVALID; }
ss_audio_result_t ss_sample_voice_render(ss_sample_voice_t *v, float *out,
    uint32_t count, uint32_t *rendered)
{
    uint32_t i;
    if (rendered) *rendered = 0;
    if (out) for (i = 0; i < count; ++i) out[i] = 0;
    (void)v;
    return SS_AUDIO_INVALID;
}
