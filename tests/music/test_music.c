/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_clock.h"
#include "ss_music_scale.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

static unsigned checks;
#define CHECK(expr) do { \
    ++checks; \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static void clock_units_and_offsets(void)
{
    ss_music_clock_t clock;
    ss_music_tempo_t tempo = {48000u, 120000u, SS_MUSIC_QUARTER};
    uint64_t frame = 0;
    CHECK(ss_music_clock_init(&clock, &tempo, 100u, 700u) == SS_MUSIC_OK);
    CHECK(ss_music_clock_frame_at(&clock, 100u, &frame) == SS_MUSIC_OK && frame == 700u);
    CHECK(ss_music_clock_frame_at(&clock, 388u, &frame) == SS_MUSIC_OK && frame == 72700u);
    CHECK(ss_music_clock_frame_at(&clock, 99u, &frame) == SS_MUSIC_RANGE && frame == 72700u);
    CHECK(clock.tick == 100u); /* Una consulta no avanza el transporte. */
    CHECK(ss_music_clock_advance(&clock, 96u, &frame) == SS_MUSIC_OK && frame == 24700u);
    CHECK(clock.tick == 196u);
    tempo.pulse = SS_MUSIC_DOTTED_QUARTER;
    CHECK(ss_music_clock_init(&clock, &tempo, 0, 0) == SS_MUSIC_OK);
    CHECK(ss_music_clock_frame_at(&clock, 288u, &frame) == SS_MUSIC_OK && frame == 48000u);
    tempo.bpm_milli = 80000u;
    CHECK(ss_music_clock_init(&clock, &tempo, 0, 0) == SS_MUSIC_OK);
    CHECK(ss_music_clock_frame_at(&clock, 288u, &frame) == SS_MUSIC_OK && frame == 72000u);
}

static void clock_fraction_has_no_step_drift(void)
{
    /* 44100 Hz, 123 negra BPM: frames por tick = 91875/410.
     * ceil(96*91875/410)=21513, ceil(288*...)=64537. */
    ss_music_clock_t stepped, jumped;
    ss_music_tempo_t tempo = {44100u, 123000u, SS_MUSIC_QUARTER};
    uint64_t frame = 0, other = 0, previous = 0, i;
    CHECK(ss_music_clock_init(&stepped, &tempo, 0, 0) == SS_MUSIC_OK);
    CHECK(ss_music_clock_init(&jumped, &tempo, 0, 0) == SS_MUSIC_OK);
    CHECK(ss_music_clock_frame_at(&stepped, 96u, &frame) == SS_MUSIC_OK && frame == 21513u);
    CHECK(ss_music_clock_frame_at(&stepped, 288u, &frame) == SS_MUSIC_OK && frame == 64537u);
    for (i = 1; i <= 288000u; ++i) {
        CHECK(ss_music_clock_advance(&stepped, 1u, &frame) == SS_MUSIC_OK);
        CHECK(ss_music_clock_frame_at(&jumped, i, &other) == SS_MUSIC_OK);
        CHECK(frame == other && frame > previous);
        previous = frame;
    }
    CHECK(frame == 64536586u);
    CHECK(ss_music_clock_advance(&jumped, 288000u, &other) == SS_MUSIC_OK && frame == other);
    CHECK(ss_music_clock_advance(&jumped, 0u, &other) == SS_MUSIC_OK && frame == other);
}

static void clock_boundaries_and_atomic_failure(void)
{
    ss_music_clock_t clock;
    ss_music_tempo_t tempo = {8000u, 300000u, SS_MUSIC_QUARTER};
    uint64_t frame = 42u, large_tick = UINT64_C(100000000000000000);
    CHECK(ss_music_clock_init(&clock, &tempo, 0, 0) == SS_MUSIC_OK);
    /* 50/3 frames/tick: el producto directo dt*N no cabe, resultado sí. */
    CHECK(ss_music_clock_frame_at(&clock, large_tick, &frame) == SS_MUSIC_OK);
    CHECK(frame == UINT64_C(1666666666666666667));
    CHECK(ss_music_clock_frame_at(&clock, UINT64_MAX, &frame) == SS_MUSIC_OVERFLOW);
    CHECK(frame == UINT64_C(1666666666666666667));
    CHECK(ss_music_clock_advance(&clock, UINT64_MAX, &frame) == SS_MUSIC_OVERFLOW);
    CHECK(clock.tick == 0u);
    CHECK(ss_music_clock_init(&clock, &tempo, UINT64_MAX - 1u, UINT64_MAX - 17u) == SS_MUSIC_OK);
    CHECK(ss_music_clock_advance(&clock, 1u, &frame) == SS_MUSIC_OK && frame == UINT64_MAX);
    CHECK(ss_music_clock_advance(&clock, 1u, &frame) == SS_MUSIC_OVERFLOW);
    CHECK(clock.tick == UINT64_MAX && frame == UINT64_MAX);
    CHECK(ss_music_clock_init(&clock, &tempo, 0u, UINT64_MAX - 16u) == SS_MUSIC_OK);
    frame = 42u;
    CHECK(ss_music_clock_advance(&clock, 1u, &frame) == SS_MUSIC_OVERFLOW);
    CHECK(clock.tick == 0u && frame == 42u);
    tempo.sample_rate_hz = 192000u; tempo.bpm_milli = 20000u;
    CHECK(ss_music_clock_init(&clock, &tempo, 0, 0) == SS_MUSIC_OK);
    CHECK(ss_music_clock_frame_at(&clock, 96u, &frame) == SS_MUSIC_OK && frame == 576000u);
    tempo.pulse = SS_MUSIC_DOTTED_QUARTER;
    CHECK(ss_music_clock_init(&clock, &tempo, 0, 0) == SS_MUSIC_OK);
    CHECK(ss_music_clock_frame_at(&clock, 144u, &frame) == SS_MUSIC_OK && frame == 576000u);
    tempo.bpm_milli = 19999u;
    CHECK(ss_music_clock_init(&clock, &tempo, 999u, 0u) == SS_MUSIC_RANGE && clock.tick == 0u);
    tempo.bpm_milli = 300001u;
    CHECK(ss_music_clock_init(&clock, &tempo, 999u, 0u) == SS_MUSIC_RANGE && clock.tick == 0u);
    tempo.bpm_milli = 120000u; tempo.sample_rate_hz = 7999u;
    CHECK(ss_music_clock_init(&clock, &tempo, 0, 0) == SS_MUSIC_RANGE);
    tempo.sample_rate_hz = 192001u;
    CHECK(ss_music_clock_init(&clock, &tempo, 0, 0) == SS_MUSIC_RANGE);
    tempo.sample_rate_hz = 48000u; tempo.pulse = (ss_music_pulse_t)0;
    CHECK(ss_music_clock_init(&clock, &tempo, 0, 0) == SS_MUSIC_INVALID);
    CHECK(ss_music_clock_init(NULL, &tempo, 0, 0) == SS_MUSIC_INVALID);
    CHECK(ss_music_clock_init(&clock, NULL, 0, 0) == SS_MUSIC_INVALID);
    CHECK(ss_music_clock_frame_at(NULL, 0, &frame) == SS_MUSIC_INVALID);
    CHECK(ss_music_clock_frame_at(&clock, 0, NULL) == SS_MUSIC_INVALID);
    CHECK(ss_music_clock_advance(NULL, 0, &frame) == SS_MUSIC_INVALID);
    CHECK(ss_music_clock_advance(&clock, 0, NULL) == SS_MUSIC_INVALID);
}

static void clock_rational_matrix(void)
{
    const uint32_t rates[] = {8000u, 44100u, 48000u, 192000u};
    const uint32_t tempos[] = {20000u, 80000u, 123457u, 300000u};
    const ss_music_pulse_t pulses[] = {SS_MUSIC_QUARTER, SS_MUSIC_DOTTED_QUARTER};
    const uint64_t ticks[] = {0u, 1u, 2u, 48u, 96u, 144u, 288u, 2880000u};
    unsigned r, b, p, t;
    for (r = 0; r < 4u; ++r) for (b = 0; b < 4u; ++b) for (p = 0; p < 2u; ++p) {
        ss_music_tempo_t tempo = {rates[r], tempos[b], pulses[p]};
        ss_music_clock_t clock;
        CHECK(ss_music_clock_init(&clock, &tempo, 0, 0) == SS_MUSIC_OK);
        for (t = 0; t < 8u; ++t) {
            uint64_t frame, denominator = (uint64_t)tempos[b] * (uint32_t)pulses[p];
            /* Referencia directa segura sólo en este rango acotado. */
            uint64_t numerator = ticks[t] * rates[r] * UINT64_C(60000);
            CHECK(ss_music_clock_frame_at(&clock, ticks[t], &frame) == SS_MUSIC_OK);
            CHECK(frame * denominator >= numerator);
            CHECK(frame == 0u || (frame - 1u) * denominator < numerator);
        }
    }
}

static void metric_accents_and_free(void)
{
    ss_music_metric_position_t three, six, four, free_position;
    uint64_t i;
    for (i = 0; i < 288u * 100u; ++i) {
        unsigned in_bar = (unsigned)(i % 288u);
        CHECK(ss_music_metric_at(SS_MUSIC_3_4, 100u, 100u + i, &three) == SS_MUSIC_OK);
        CHECK(ss_music_metric_at(SS_MUSIC_6_8, 100u, 100u + i, &six) == SS_MUSIC_OK);
        CHECK(three.bar_index == i / 288u && six.bar_index == three.bar_index);
        CHECK(three.tick_in_bar == in_bar && six.tick_in_bar == in_bar);
        CHECK(three.eighth_index == in_bar / 48u && six.eighth_index == three.eighth_index);
        CHECK(three.is_subdivision == (in_bar % 48u == 0u));
        CHECK(six.is_subdivision == three.is_subdivision);
        CHECK(three.is_accent == (in_bar == 0u || in_bar == 96u || in_bar == 192u));
        CHECK(six.is_accent == (in_bar == 0u || in_bar == 144u));
        CHECK(three.is_beat == three.is_accent && six.is_beat == six.is_accent);
        CHECK(three.is_bar == (in_bar == 0u) && six.is_bar == three.is_bar);
    }
    CHECK(ss_music_metric_at(SS_MUSIC_4_4, 0, 384u, &four) == SS_MUSIC_OK);
    CHECK(four.bar_index == 1u && four.is_bar && four.is_accent);
    CHECK(ss_music_metric_at(SS_MUSIC_4_4, 0, 336u, &four) == SS_MUSIC_OK);
    CHECK(four.eighth_index == 7u && four.is_subdivision && !four.is_beat);
    CHECK(ss_music_metric_at(SS_MUSIC_FREE, 0, UINT64_MAX, &free_position) == SS_MUSIC_OK);
    CHECK(!free_position.is_bar && !free_position.is_beat && !free_position.is_subdivision);
    CHECK(!free_position.is_accent && free_position.bar_index == 0u);
    three.tick_in_bar = 17u;
    CHECK(ss_music_metric_at((ss_music_meter_t)99, 0, 100u, &three) == SS_MUSIC_INVALID);
    CHECK(three.tick_in_bar == 17u);
    CHECK(ss_music_metric_at(SS_MUSIC_3_4, 2u, 1u, &three) == SS_MUSIC_RANGE);
    CHECK(three.tick_in_bar == 17u);
    CHECK(ss_music_metric_at(SS_MUSIC_3_4, 0, 0, NULL) == SS_MUSIC_INVALID);
    CHECK(ss_music_metric_at(SS_MUSIC_6_8, UINT64_MAX, UINT64_MAX, &six) == SS_MUSIC_OK);
    CHECK(six.is_bar && six.tick_in_bar == 0u);
}

/* M01 para 2/4 (ADR-0003 punto 2): 10000 compases de 192 ticks recorridos
 * tick a tick desde un ancla no nula; ningún tick omitido ni extra. */
static void metric_two_four_m01(void)
{
    const uint64_t anchor = 1234u, bars = 10000u;
    ss_music_metric_position_t m, four;
    uint64_t t, bar_count = 0u, beat_count = 0u, accent_count = 0u, sub_count = 0u;
    uint64_t expected_tick = 0u, last_bar = 0u;
    CHECK(SS_MUSIC_2_4 == 4); /* Al final del enum, sin renumerar. */
    CHECK(SS_MUSIC_FREE == 0 && SS_MUSIC_3_4 == 1 && SS_MUSIC_6_8 == 2 && SS_MUSIC_4_4 == 3);
    for (t = anchor; t < anchor + bars * 192u; ++t) {
        unsigned in_bar = (unsigned)((t - anchor) % 192u);
        CHECK(ss_music_metric_at(SS_MUSIC_2_4, anchor, t, &m) == SS_MUSIC_OK);
        CHECK(m.tick_in_bar == expected_tick); /* Continuidad: sin saltos ni repeticiones. */
        CHECK(m.tick_in_bar == in_bar && m.bar_index == (t - anchor) / 192u);
        CHECK(m.eighth_index == in_bar / 48u && m.eighth_index < 4u);
        CHECK(m.is_bar == (in_bar == 0u));
        CHECK(m.is_beat == (in_bar == 0u || in_bar == 96u));
        CHECK(m.is_accent == m.is_beat);
        CHECK(m.is_subdivision == (in_bar % 48u == 0u));
        if (m.is_bar) {
            if (bar_count > 0u) CHECK(m.bar_index == last_bar + 1u);
            last_bar = m.bar_index;
            ++bar_count;
        }
        beat_count += m.is_beat;
        accent_count += m.is_accent;
        sub_count += m.is_subdivision;
        expected_tick = (expected_tick + 1u) % 192u;
    }
    CHECK(bar_count == bars && last_bar == bars - 1u);
    CHECK(beat_count == 2u * bars && accent_count == 2u * bars && sub_count == 4u * bars);
    /* El siguiente tick abre el compás 10000; 192 no es barra en 4/4. */
    CHECK(ss_music_metric_at(SS_MUSIC_2_4, anchor, anchor + bars * 192u, &m) == SS_MUSIC_OK);
    CHECK(m.is_bar && m.bar_index == bars && m.tick_in_bar == 0u);
    CHECK(ss_music_metric_at(SS_MUSIC_4_4, 0u, 192u, &four) == SS_MUSIC_OK);
    CHECK(!four.is_bar && four.is_beat && four.bar_index == 0u);
    CHECK(ss_music_metric_at(SS_MUSIC_2_4, 0u, 192u, &m) == SS_MUSIC_OK && m.is_bar);
    CHECK(ss_music_metric_at(SS_MUSIC_2_4, 5u, 4u, &m) == SS_MUSIC_RANGE);
    CHECK(ss_music_metric_at((ss_music_meter_t)5, 0u, 0u, &m) == SS_MUSIC_INVALID);
    CHECK(ss_music_metric_at(SS_MUSIC_2_4, UINT64_MAX, UINT64_MAX, &m) == SS_MUSIC_OK && m.is_bar);
}

static void scale_ids_exhaustive_and_snapshots(void)
{
    /* Independiente del código productivo: expectativas auditadas por ID. */
    const uint8_t cardinalities[9] = {7,7,7,7,7,7,5,5,7};
    const uint8_t intervals[9][7] = {
        {0,2,4,5,7,9,11}, {0,2,3,5,7,9,10}, {0,1,3,5,7,8,10},
        {0,2,4,6,7,9,11}, {0,2,4,5,7,9,10}, {0,2,3,5,7,8,10},
        {0,2,4,7,9,0,0}, {0,3,5,7,10,0,0}, {0,2,3,5,7,8,11}
    };
    unsigned mode, root, note, degree;
    int index;
    for (mode = 0; mode < 9u; ++mode) for (root = 0; root < 128u; ++root) {
        ss_music_scale_snapshot_t snapshot;
        CHECK(ss_music_scale_init(&snapshot, (ss_music_scale_id_t)mode, root, 55u) == SS_MUSIC_OK);
        for (note = 0; note < 128u; ++note) {
            unsigned relative = (note + 132u - root) % 12u;
            uint8_t member = 0u, wanted = 0u;
            for (degree = 0; degree < cardinalities[mode]; ++degree)
                if (intervals[mode][degree] == relative) wanted = 1u;
            CHECK(ss_music_scale_contains(&snapshot, note, &member) == SS_MUSIC_OK && member == wanted);
        }
        for (index = -128; index <= 128; ++index) {
            int octave = 0, remaining = index, expected;
            uint8_t pitch = 211u;
            ss_music_result_t result;
            /* Modelo de grados por pasos, sin copiar floor/mod productivo. */
            while (remaining < 0) { remaining += cardinalities[mode]; --octave; }
            while (remaining >= cardinalities[mode]) { remaining -= cardinalities[mode]; ++octave; }
            expected = (int)root + 12 * octave + intervals[mode][remaining];
            result = ss_music_scale_map_white(&snapshot, index, &pitch);
            if (expected < 0 || expected > 127) CHECK(result == SS_MUSIC_RANGE && pitch == 211u);
            else CHECK(result == SS_MUSIC_OK && pitch == expected);
        }
    }
    {
        ss_music_scale_snapshot_t next, held;
        uint8_t pitch = 0u;
        CHECK(ss_music_scale_init(&next, SS_MUSIC_LYDIAN, 60u, 1u) == SS_MUSIC_OK);
        held = next;
        CHECK(ss_music_scale_init(&next, SS_MUSIC_HARMONIC_MINOR, 62u, 2u) == SS_MUSIC_OK);
        CHECK(ss_music_scale_map_white(&held, 3, &pitch) == SS_MUSIC_OK && pitch == 66u);
        CHECK(ss_music_scale_map_white(&next, 3, &pitch) == SS_MUSIC_OK && pitch == 67u);
        CHECK(held.revision == 1u && next.revision == 2u);
    }
}

static void scale_invalid_and_extreme_degrees(void)
{
    ss_music_scale_snapshot_t scale;
    uint8_t pitch = 42u, member = 42u;
    CHECK(ss_music_scale_init(&scale, SS_MUSIC_IONIAN, 60u, 1u) == SS_MUSIC_OK);
    CHECK(ss_music_scale_map_white(&scale, -1, &pitch) == SS_MUSIC_OK && pitch == 59u);
    CHECK(ss_music_scale_map_white(&scale, -7, &pitch) == SS_MUSIC_OK && pitch == 48u);
    pitch = 42u;
    CHECK(ss_music_scale_map_white(&scale, INT32_MIN, &pitch) == SS_MUSIC_RANGE && pitch == 42u);
    CHECK(ss_music_scale_map_white(&scale, INT32_MAX, &pitch) == SS_MUSIC_RANGE && pitch == 42u);
    CHECK(ss_music_scale_init(&scale, SS_MUSIC_IONIAN, 128u, 1u) == SS_MUSIC_RANGE && scale.root_midi == 60u);
    CHECK(ss_music_scale_init(&scale, (ss_music_scale_id_t)-1, 0, 0) == SS_MUSIC_INVALID);
    CHECK(ss_music_scale_init(&scale, SS_MUSIC_SCALE_COUNT, 0, 0) == SS_MUSIC_INVALID);
    CHECK(ss_music_scale_init(NULL, SS_MUSIC_IONIAN, 0, 0) == SS_MUSIC_INVALID);
    CHECK(ss_music_scale_map_white(NULL, 0, &pitch) == SS_MUSIC_INVALID);
    CHECK(ss_music_scale_map_white(&scale, 0, NULL) == SS_MUSIC_INVALID);
    CHECK(ss_music_scale_contains(NULL, 0, &member) == SS_MUSIC_INVALID);
    CHECK(ss_music_scale_contains(&scale, 0, NULL) == SS_MUSIC_INVALID);
    CHECK(ss_music_scale_contains(&scale, 128u, &member) == SS_MUSIC_RANGE && member == 42u);
    scale.scale_id = (ss_music_scale_id_t)99;
    CHECK(ss_music_scale_map_white(&scale, 0, &pitch) == SS_MUSIC_INVALID);
    scale.scale_id = SS_MUSIC_IONIAN; scale.root_midi = 255u;
    CHECK(ss_music_scale_contains(&scale, 60u, &member) == SS_MUSIC_RANGE && member == 42u);
}

int main(void)
{
    clock_units_and_offsets();
    clock_fraction_has_no_step_drift();
    clock_boundaries_and_atomic_failure();
    clock_rational_matrix();
    metric_accents_and_free();
    metric_two_four_m01();
    scale_ids_exhaustive_and_snapshots();
    scale_invalid_and_extreme_degrees();
    printf("music: PASS (%u checks)\n", checks);
    return EXIT_SUCCESS;
}
