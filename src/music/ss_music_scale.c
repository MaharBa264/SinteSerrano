/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_scale.h"

ss_music_result_t ss_music_scale_init(ss_music_scale_snapshot_t *out,
                                     ss_music_scale_id_t id, uint32_t root, uint32_t revision)
{ (void)out; (void)id; (void)root; (void)revision; return SS_MUSIC_INVALID; }
ss_music_result_t ss_music_scale_map_white(const ss_music_scale_snapshot_t *scale,
                                          int32_t index, uint8_t *pitch)
{ (void)scale; (void)index; (void)pitch; return SS_MUSIC_INVALID; }
ss_music_result_t ss_music_scale_contains(const ss_music_scale_snapshot_t *scale,
                                         uint32_t pitch, uint8_t *contains)
{ (void)scale; (void)pitch; (void)contains; return SS_MUSIC_INVALID; }
