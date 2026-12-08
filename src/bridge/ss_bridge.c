/* SPDX-License-Identifier: GPL-3.0-only */
/* Stubs para verificar los fallos de las pruebas antes del puente. */
#include "ss_bridge.h"
ss_bridge_result_t ss_bridge_init(ss_bridge_t *b, ss_music_tempo_t t, uint64_t k, uint64_t f, uint32_t e)
{ (void)b; (void)t; (void)k; (void)f; (void)e; return SS_BRIDGE_INVALID; }
ss_bridge_result_t ss_bridge_frame(const ss_bridge_t *b, uint64_t k, uint64_t *f)
{ (void)b; (void)k; (void)f; return SS_BRIDGE_INVALID; }
ss_bridge_result_t ss_bridge_tempo(ss_bridge_t *b, uint64_t k, uint32_t bpm, ss_music_pulse_t p)
{ (void)b; (void)k; (void)bpm; (void)p; return SS_BRIDGE_INVALID; }
ss_bridge_result_t ss_bridge_submit(ss_bridge_t *b, ss_bridge_note_t n, uint64_t *id)
{ (void)b; (void)n; (void)id; return SS_BRIDGE_INVALID; }
ss_bridge_result_t ss_bridge_commit(ss_bridge_t *b, uint32_t n, ss_bridge_event_t *e, size_t c, size_t *w)
{ (void)b; (void)n; (void)e; (void)c; (void)w; return SS_BRIDGE_INVALID; }
