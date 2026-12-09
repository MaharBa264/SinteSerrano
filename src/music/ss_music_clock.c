/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_clock.h"
#include "ss_div64.h"

static ss_music_result_t tempo_valid(const ss_music_tempo_t *tempo)
{
    if (!tempo) return SS_MUSIC_INVALID;
    if (tempo->pulse != SS_MUSIC_QUARTER && tempo->pulse != SS_MUSIC_DOTTED_QUARTER)
        return SS_MUSIC_INVALID;
    if (tempo->sample_rate_hz < 8000u || tempo->sample_rate_hz > 192000u ||
        tempo->bpm_milli < 20000u || tempo->bpm_milli > 300000u)
        return SS_MUSIC_RANGE;
    return SS_MUSIC_OK;
}

static int checked_add(uint64_t a, uint64_t b, uint64_t *out)
{
    if (b > UINT64_MAX - a) return 0;
    *out = a + b;
    return 1;
}

static int checked_mul(uint64_t a, uint64_t b, uint64_t *out)
{
    if (b != 0u && a > ss_udiv64(UINT64_MAX, b)) return 0;
    *out = a * b;
    return 1;
}

ss_music_result_t ss_music_clock_init(ss_music_clock_t *clock, const ss_music_tempo_t *tempo,
                                     uint64_t anchor_tick, uint64_t anchor_frame)
{
    ss_music_clock_t value;
    ss_music_result_t status;
    if (!clock) return SS_MUSIC_INVALID;
    status = tempo_valid(tempo);
    if (status != SS_MUSIC_OK) return status;
    value.tempo = *tempo;
    value.anchor_tick = anchor_tick;
    value.anchor_frame = anchor_frame;
    value.tick = anchor_tick;
    *clock = value;
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_clock_frame_at(const ss_music_clock_t *clock, uint64_t tick,
                                         uint64_t *frame)
{
    uint64_t numerator, denominator, dt, whole, remainder, product, frames, extra;
    uint64_t dt_rest, product_rest;
    ss_music_result_t status;
    if (!clock || !frame) return SS_MUSIC_INVALID;
    status = tempo_valid(&clock->tempo);
    if (status != SS_MUSIC_OK) return status;
    if (clock->tick < clock->anchor_tick) return SS_MUSIC_INVALID;
    if (tick < clock->anchor_tick) return SS_MUSIC_RANGE;
    numerator = (uint64_t)clock->tempo.sample_rate_hz * UINT64_C(60000);
    denominator = (uint64_t)clock->tempo.bpm_milli * (uint32_t)clock->tempo.pulse;
    dt = tick - clock->anchor_tick;
    whole = ss_udivmod64(numerator, denominator, &remainder);

    /* dt*N/D = dt*whole + (dt/D)*remainder + (dt%D)*remainder/D.
     * No producto dt*N, ni redondeo incremental por bloque. */
    if (!checked_mul(dt, whole, &frames) ||
        !checked_mul(ss_udivmod64(dt, denominator, &dt_rest), remainder, &extra) ||
        !checked_add(frames, extra, &frames) ||
        !checked_mul(dt_rest, remainder, &product))
        return SS_MUSIC_OVERFLOW;
    extra = ss_udivmod64(product, denominator, &product_rest);
    if (product_rest != 0u) ++extra; /* Techo, nunca antes del ideal. */
    if (!checked_add(frames, extra, &frames) ||
        !checked_add(clock->anchor_frame, frames, &frames))
        return SS_MUSIC_OVERFLOW;
    *frame = frames;
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_clock_advance(ss_music_clock_t *clock, uint64_t delta,
                                        uint64_t *frame)
{
    uint64_t tick, next_frame;
    ss_music_result_t status;
    if (!clock || !frame) return SS_MUSIC_INVALID;
    if (!checked_add(clock->tick, delta, &tick)) return SS_MUSIC_OVERFLOW;
    status = ss_music_clock_frame_at(clock, tick, &next_frame);
    if (status != SS_MUSIC_OK) return status;
    clock->tick = tick;
    *frame = next_frame;
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_metric_at(ss_music_meter_t meter, uint64_t anchor, uint64_t tick,
                                    ss_music_metric_position_t *out)
{
    ss_music_metric_position_t value = {0};
    uint32_t bar_ticks, beat_ticks;
    uint64_t elapsed, in_bar;
    if (!out) return SS_MUSIC_INVALID;
    switch (meter) {
    case SS_MUSIC_FREE: bar_ticks = 0u; beat_ticks = 0u; break;
    case SS_MUSIC_3_4: bar_ticks = 288u; beat_ticks = 96u; break;
    case SS_MUSIC_6_8: bar_ticks = 288u; beat_ticks = 144u; break;
    case SS_MUSIC_4_4: bar_ticks = 384u; beat_ticks = 96u; break;
    case SS_MUSIC_2_4: bar_ticks = 192u; beat_ticks = 96u; break;
    default: return SS_MUSIC_INVALID;
    }
    if (tick < anchor) return SS_MUSIC_RANGE;
    if (meter != SS_MUSIC_FREE) {
        elapsed = tick - anchor;
        value.bar_index = ss_udivmod64(elapsed, bar_ticks, &in_bar);
        value.tick_in_bar = (uint16_t)in_bar;
        value.eighth_index = (uint8_t)(value.tick_in_bar / 48u);
        value.is_bar = (uint8_t)(value.tick_in_bar == 0u);
        value.is_beat = (uint8_t)(value.tick_in_bar % beat_ticks == 0u);
        value.is_subdivision = (uint8_t)(value.tick_in_bar % 48u == 0u);
        value.is_accent = value.is_beat;
    }
    *out = value;
    return SS_MUSIC_OK;
}
