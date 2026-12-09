/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_serrana.h"

ss_music_result_t ss_serrana_frame(ss_music_meter_t meter, uint64_t anchor_tick,
    uint64_t tick, bool reduced_motion, ss_serrana_frame_t *out)
{
    if (!out) return SS_MUSIC_INVALID;
    if (meter != SS_MUSIC_3_4 && meter != SS_MUSIC_6_8) return SS_MUSIC_RANGE;
    ss_music_metric_position_t metric;
    ss_music_result_t result = ss_music_metric_at(meter, anchor_tick, tick, &metric);
    if (result != SS_MUSIC_OK) return result;
    if (reduced_motion) {
        *out = (ss_serrana_frame_t){0};
        return SS_MUSIC_OK;
    }
    int phase = metric.tick_in_bar;
    int since_beat = phase % (meter == SS_MUSIC_3_4 ? 96 : 144);
    int wave = phase <= 72 ? phase : (phase <= 216 ? 144 - phase : phase - 288);
    *out = (ss_serrana_frame_t){
        .eighth = metric.eighth_index,
        .pulse = (uint8_t)(since_beat < 18 ? 18 - since_beat : 0),
        .sway = (int8_t)(wave / 6)
    };
    return SS_MUSIC_OK;
}
