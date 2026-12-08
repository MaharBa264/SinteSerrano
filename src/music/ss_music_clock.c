/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_clock.h"

ss_music_result_t ss_music_clock_init(ss_music_clock_t *clock, const ss_music_tempo_t *tempo,
                                     uint64_t anchor_tick, uint64_t anchor_frame)
{ (void)clock; (void)tempo; (void)anchor_tick; (void)anchor_frame; return SS_MUSIC_INVALID; }
ss_music_result_t ss_music_clock_frame_at(const ss_music_clock_t *clock, uint64_t tick,
                                         uint64_t *frame)
{ (void)clock; (void)tick; (void)frame; return SS_MUSIC_INVALID; }
ss_music_result_t ss_music_clock_advance(ss_music_clock_t *clock, uint64_t delta,
                                        uint64_t *frame)
{ (void)clock; (void)delta; (void)frame; return SS_MUSIC_INVALID; }
ss_music_result_t ss_music_metric_at(ss_music_meter_t meter, uint64_t anchor, uint64_t tick,
                                    ss_music_metric_position_t *out)
{ (void)meter; (void)anchor; (void)tick; (void)out; return SS_MUSIC_INVALID; }
