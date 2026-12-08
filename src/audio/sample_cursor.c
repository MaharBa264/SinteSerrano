/* SPDX-License-Identifier: GPL-3.0-only */
/* Paquete previo de tests: stubs rojos intencionales, no implementación. */
#include "sample_cursor.h"
#include <string.h>
ss_audio_result_t ss_sample_step(uint32_t s, uint32_t r,
                                 const ss_sample_pitch_t *p, double *o)
{ if (o) *o = 0; (void)s; (void)r; (void)p; return SS_AUDIO_INVALID; }
ss_audio_result_t ss_sample_cursor_prepare(ss_sample_cursor_t *c,
                                           const ss_pcm_source_t *s,
                                           uint32_t r,
                                           const ss_sample_pitch_t *p)
{ if (c) memset(c, 0, sizeof *c); (void)s; (void)r; (void)p; return SS_AUDIO_INVALID; }
ss_audio_result_t ss_sample_cursor_render(ss_sample_cursor_t *c, float *o,
                                          uint32_t n, uint32_t *w)
{
    uint32_t i;
    if (w) *w = 0;
    if (o) for (i = 0; i < n; ++i) o[i] = 0;
    (void)c;
    return SS_AUDIO_INVALID;
}
