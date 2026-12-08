/* SPDX-License-Identifier: GPL-3.0-only */
/* Paquete previo de tests: stubs rojos intencionales, no implementación. */
#include "pcm_source.h"
#include <string.h>
ss_audio_result_t ss_pcm_source_init(ss_pcm_source_t *o, const int16_t *d,
                                     uint64_t n, uint32_t r)
{ if (o) memset(o, 0, sizeof *o); (void)d; (void)n; (void)r; return SS_AUDIO_INVALID; }
ss_audio_result_t ss_pcm_source_validate(const ss_pcm_source_t *s)
{ (void)s; return SS_AUDIO_INVALID; }
ss_audio_result_t ss_pcm_read(const ss_pcm_source_t *s, uint64_t i, float *o)
{ if (o) *o = 0; (void)s; (void)i; return SS_AUDIO_INVALID; }
ss_audio_result_t ss_pcm_linear(const ss_pcm_source_t *s, uint64_t i,
                                double f, float *o)
{ if (o) *o = 0; (void)s; (void)i; (void)f; return SS_AUDIO_INVALID; }
