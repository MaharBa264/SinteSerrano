/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_live.h"

ss_music_result_t ss_music_live_init(ss_music_live_t *live,
    const ss_music_scale_snapshot_t *scale, uint64_t initial_tick)
{ (void)live; (void)scale; (void)initial_tick; return SS_MUSIC_INVALID; }
ss_music_result_t ss_music_live_key_down(ss_music_live_t *live, uint8_t key_id,
    int32_t degree, uint8_t velocity, uint64_t tick, ss_music_live_update_t *out)
{ (void)live; (void)key_id; (void)degree; (void)velocity; (void)tick; (void)out; return SS_MUSIC_INVALID; }
ss_music_result_t ss_music_live_key_up(ss_music_live_t *live, uint8_t key_id,
    uint64_t tick, ss_music_live_update_t *out)
{ (void)live; (void)key_id; (void)tick; (void)out; return SS_MUSIC_INVALID; }
ss_music_result_t ss_music_live_set_scale(ss_music_live_t *live,
    const ss_music_scale_snapshot_t *scale, uint64_t tick, ss_music_live_update_t *out)
{ (void)live; (void)scale; (void)tick; (void)out; return SS_MUSIC_INVALID; }
ss_music_result_t ss_music_live_poll(ss_music_live_t *live, uint64_t tick,
    ss_music_live_update_t *out)
{ (void)live; (void)tick; (void)out; return SS_MUSIC_INVALID; }
ss_music_result_t ss_music_live_response(const ss_music_live_t *live, uint32_t seed,
    ss_music_response_t *out)
{ (void)live; (void)seed; (void)out; return SS_MUSIC_INVALID; }
