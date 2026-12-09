/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_bridge.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) do { \
    if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); exit(EXIT_FAILURE); } \
} while (0)

static void exact_phase(void)
{
    ss_bridge_t bridge;
    uint64_t frame = 0;
    /* 8000*60000/(300000*96) = 16 + 2/3 frames/tick. */
    ss_music_tempo_t tempo = {8000, 300000, SS_MUSIC_QUARTER};
    CHECK(ss_bridge_init(&bridge, tempo, 10, 9, 1) == SS_BRIDGE_OK);
    CHECK(ss_bridge_frame(&bridge, 11, &frame) == SS_BRIDGE_OK && frame == 26);
    /* 9 + 50/3 + 25 + 100/3 = 84 exacto. Si cada ancla usa el
     * techo de la fase previa, el resultado sería 85. */
    CHECK(ss_bridge_tempo(&bridge, 11, 200000, SS_MUSIC_QUARTER) == SS_BRIDGE_OK);
    CHECK(ss_bridge_tempo(&bridge, 12, 300000, SS_MUSIC_QUARTER) == SS_BRIDGE_OK);
    CHECK(ss_bridge_frame(&bridge, 14, &frame) == SS_BRIDGE_OK && frame == 84);
    CHECK(ss_bridge_frame(&bridge, 10, &frame) == SS_BRIDGE_OK && frame == 9);
}

static void retime_and_order(void)
{
    ss_bridge_t bridge;
    const ss_music_tempo_t tempo = {48000, 120000, SS_MUSIC_QUARTER};
    const ss_bridge_note_t first = {0, 4, SS_BRIDGE_AUTO, 4, 60, 90, 0};
    const ss_bridge_note_t auto_next = {4, 5, SS_BRIDGE_AUTO, 4, 60, 80, 0};
    const ss_bridge_note_t manual_next = {4, 5, SS_BRIDGE_MANUAL, 4, 60, 100, 0};
    ss_bridge_event_t events[8];
    size_t written = 123;
    uint64_t ids[3];
    CHECK(ss_bridge_init(&bridge, tempo, 0, 0, 7) == SS_BRIDGE_OK);
    CHECK(ss_bridge_submit(&bridge, first, &ids[0]) == SS_BRIDGE_OK);
    CHECK(ss_bridge_submit(&bridge, auto_next, &ids[1]) == SS_BRIDGE_OK);
    CHECK(ss_bridge_submit(&bridge, manual_next, &ids[2]) == SS_BRIDGE_OK);
    CHECK(ids[0] == 1 && ids[1] == 2 && ids[2] == 3);
    CHECK(ss_bridge_commit(&bridge, 500, events, 8, &written) == SS_BRIDGE_OK);
    CHECK(written == 1 && events[0].note_id == ids[0] && events[0].audio_frame == 0);
    CHECK(ss_bridge_tempo(&bridge, 1, 60000, SS_MUSIC_QUARTER) == SS_BRIDGE_LATE);
    CHECK(ss_bridge_tempo(&bridge, 2, 60000, SS_MUSIC_QUARTER) == SS_BRIDGE_OK);
    /* [500,1500) no incluye los tres eventos con frame 1500. */
    CHECK(ss_bridge_commit(&bridge, 1000, NULL, 0, &written) == SS_BRIDGE_OK && written == 0);
    CHECK(ss_bridge_commit(&bridge, 501, events, 2, &written) == SS_BRIDGE_CAPACITY);
    CHECK(bridge.next_frame == 1500 && written == 0);
    CHECK(ss_bridge_commit(&bridge, 501, events, 8, &written) == SS_BRIDGE_OK);
    CHECK(written == 5);
    CHECK(events[0].kind == SS_BRIDGE_OFF && events[0].note_id == ids[0] && events[0].velocity == 0);
    CHECK(events[1].kind == SS_BRIDGE_ON && events[1].note_id == ids[2] && events[1].velocity == 100);
    CHECK(events[2].kind == SS_BRIDGE_ON && events[2].note_id == ids[1] && events[2].velocity == 80);
    for (size_t i = 0; i < 5; ++i) {
        CHECK(events[i].epoch == 7 && events[i].layer_id == 4 && events[i].pitch_midi == 60);
        CHECK(events[i].audio_frame == (i < 3 ? 1500u : 2000u));
        CHECK(events[i].event_order == (i < 3 ? i : i - 3));
    }
    CHECK(events[3].kind == SS_BRIDGE_OFF && events[3].note_id == ids[1]);
    CHECK(events[4].kind == SS_BRIDGE_OFF && events[4].note_id == ids[2]);
    CHECK(ss_bridge_commit(&bridge, 1, NULL, 0, &written) == SS_BRIDGE_OK && written == 0);
    CHECK(ss_bridge_submit(&bridge, first, &ids[0]) == SS_BRIDGE_LATE && ids[0] == 1);
}

static void full_map(void)
{
    /* Oráculo calculado con Fraction de Python. El denominador reducido
     * supera 256 bits al final de la secuencia. */
    const uint32_t bpm[] = {120001, 120007, 120011, 120017, 120019, 120037,
                            120041, 120047, 120049, 120067, 120077, 120079,
                            120091, 120097, 120103, 120107};
    const uint32_t expected[] = {249, 402, 632, 785, 1015, 1168, 1398, 1551,
                                 1781, 1934, 2163, 2317, 2546, 2699, 2929, 3082};
    ss_bridge_t bridge;
    ss_music_tempo_t tempo = {44117, bpm[0], SS_MUSIC_QUARTER};
    uint64_t frame;
    CHECK(ss_bridge_init(&bridge, tempo, 10, 19, 1) == SS_BRIDGE_OK);
    for (size_t i = 1; i < SS_BRIDGE_SEGMENTS; ++i) {
        ss_music_pulse_t pulse = i % 2 ? SS_MUSIC_DOTTED_QUARTER : SS_MUSIC_QUARTER;
        CHECK(ss_bridge_tempo(&bridge, 10 + i, bpm[i], pulse) == SS_BRIDGE_OK);
    }
    CHECK(ss_bridge_tempo(&bridge, 26, 122000, SS_MUSIC_QUARTER) == SS_BRIDGE_CAPACITY);
    for (size_t i = 0; i < SS_BRIDGE_SEGMENTS; ++i) {
        CHECK(ss_bridge_frame(&bridge, 11 + i, &frame) == SS_BRIDGE_OK && frame == expected[i]);
    }
}

static void limits(void)
{
    ss_bridge_t bridge;
    ss_music_tempo_t tempo = {48000, 120000, SS_MUSIC_QUARTER};
    ss_bridge_note_t note = {0, 1, SS_BRIDGE_AUTO, 0, 60, 1, 0};
    size_t written = 17;
    uint64_t id = 55;
    CHECK(ss_bridge_init(&bridge, tempo, 0, UINT64_MAX - 300, 1) == SS_BRIDGE_OK);
    CHECK(ss_bridge_submit(&bridge, note, &id) == SS_BRIDGE_OK && id == 1);
    CHECK(ss_bridge_commit(&bridge, 301, NULL, 0, &written) == SS_BRIDGE_OVERFLOW && written == 17);
    CHECK(ss_bridge_frame(&bridge, 2, &id) == SS_BRIDGE_OVERFLOW && id == 1);
    CHECK(ss_bridge_init(&bridge, tempo, 0, UINT64_MAX - 250, 1) == SS_BRIDGE_OK);
    CHECK(ss_bridge_frame(&bridge, 1, &id) == SS_BRIDGE_OK && id == UINT64_MAX);
    CHECK(ss_bridge_submit(&bridge, note, &id) == SS_BRIDGE_OVERFLOW && id == UINT64_MAX);

    CHECK(ss_bridge_init(&bridge, tempo, 0, UINT64_MAX - 600, 1) == SS_BRIDGE_OK);
    note.off_tick = 2;
    CHECK(ss_bridge_submit(&bridge, note, &id) == SS_BRIDGE_OK);
    CHECK(ss_bridge_tempo(&bridge, 1, 60000, SS_MUSIC_QUARTER) == SS_BRIDGE_OVERFLOW);
    CHECK(bridge.segment_count == 1);
    CHECK(ss_bridge_frame(&bridge, 2, &id) == SS_BRIDGE_OK && id == UINT64_MAX - 100);

    CHECK(ss_bridge_init(&bridge, tempo, 0, 0, 1) == SS_BRIDGE_OK);
    for (uint64_t i = 1; i <= SS_BRIDGE_NOTES; ++i) {
        CHECK(ss_bridge_submit(&bridge, note, &id) == SS_BRIDGE_OK && id == i);
    }
    CHECK(ss_bridge_submit(&bridge, note, &id) == SS_BRIDGE_CAPACITY && id == SS_BRIDGE_NOTES);
    note.layer_id = 6;
    CHECK(ss_bridge_submit(&bridge, note, &id) == SS_BRIDGE_RANGE);
    CHECK(ss_bridge_tempo(&bridge, 0, 60000, SS_MUSIC_QUARTER) == SS_BRIDGE_RANGE);
}

static void collect(uint32_t block, ss_bridge_event_t events[4])
{
    ss_bridge_t bridge;
    const ss_music_tempo_t tempo = {44100, 123457, SS_MUSIC_QUARTER};
    const ss_bridge_note_t a = {0, 12, SS_BRIDGE_AUTO, 0, 61, 50, 0};
    const ss_bridge_note_t b = {12, 13, SS_BRIDGE_MANUAL, 5, 61, 90, 0};
    uint64_t id;
    size_t total = 0;
    CHECK(ss_bridge_init(&bridge, tempo, 0, 0, 3) == SS_BRIDGE_OK);
    CHECK(ss_bridge_submit(&bridge, a, &id) == SS_BRIDGE_OK);
    CHECK(ss_bridge_submit(&bridge, b, &id) == SS_BRIDGE_OK);
    CHECK(ss_bridge_tempo(&bridge, 9, 141321, SS_MUSIC_DOTTED_QUARTER) == SS_BRIDGE_OK);
    while (bridge.next_frame < 8000) {
        size_t n;
        CHECK(ss_bridge_commit(&bridge, block, events + total, 4 - total, &n) == SS_BRIDGE_OK);
        total += n;
    }
    CHECK(total == 4);
}

static void partition(void)
{
    ss_bridge_event_t a[4], b[4];
    collect(1, a);
    collect(256, b);
    for (size_t i = 0; i < 4; ++i) {
        CHECK(a[i].audio_frame == b[i].audio_frame && a[i].event_order == b[i].event_order);
        CHECK(a[i].note_id == b[i].note_id && a[i].epoch == b[i].epoch && a[i].kind == b[i].kind);
        CHECK(a[i].layer_id == b[i].layer_id && a[i].origin == b[i].origin);
        CHECK(a[i].pitch_midi == b[i].pitch_midi && a[i].velocity == b[i].velocity);
    }
}

static void manual_lead(void)
{
    ss_bridge_t bridge;
    ss_music_tempo_t tempo = {48000, 120000, SS_MUSIC_QUARTER};
    ss_bridge_note_t automatic = {0, 10, SS_BRIDGE_AUTO, 4, 60, 80, 0};
    ss_bridge_event_t events[8];
    size_t written;
    uint64_t lead, drone, discarded, first, second;

    CHECK(ss_bridge_init(&bridge, tempo, 0, 0, 13) == SS_BRIDGE_OK);
    CHECK(ss_bridge_submit(&bridge, automatic, &lead) == SS_BRIDGE_OK);
    automatic.layer_id = 0;
    CHECK(ss_bridge_submit(&bridge, automatic, &drone) == SS_BRIDGE_OK);
    automatic.layer_id = 4;
    automatic.on_tick = 3;
    CHECK(ss_bridge_submit(&bridge, automatic, &discarded) == SS_BRIDGE_OK);
    CHECK(ss_bridge_commit(&bridge, 256, events, 8, &written) == SS_BRIDGE_OK && written == 2);
    CHECK(ss_bridge_manual_on(&bridge, 60, 105, &first) == SS_BRIDGE_OK && first > discarded);
    CHECK(ss_bridge_submit(&bridge, automatic, &discarded) == SS_BRIDGE_SUPPRESSED);
    CHECK(ss_bridge_manual_on(&bridge, 60, 115, &second) == SS_BRIDGE_OK && second > first);
    CHECK(ss_bridge_manual_finish(&bridge) == SS_BRIDGE_BUSY);
    CHECK(ss_bridge_commit(&bridge, 1, events, 8, &written) == SS_BRIDGE_OK && written == 3);
    CHECK(events[0].kind == SS_BRIDGE_OFF && events[0].note_id == lead && events[0].audio_frame == 256);
    CHECK(events[1].kind == SS_BRIDGE_ON && events[1].note_id == first && events[1].event_order == 1);
    CHECK(events[2].kind == SS_BRIDGE_ON && events[2].note_id == second && events[2].event_order == 2);
    CHECK(ss_bridge_manual_off(&bridge, 13, second) == SS_BRIDGE_OK);
    CHECK(ss_bridge_manual_off(&bridge, 13, second) == SS_BRIDGE_OK);
    CHECK(ss_bridge_commit(&bridge, 1, events, 8, &written) == SS_BRIDGE_OK && written == 1);
    CHECK(events[0].kind == SS_BRIDGE_OFF && events[0].note_id == second && events[0].audio_frame == 257);
    CHECK(ss_bridge_manual_off(&bridge, 12, first) == SS_BRIDGE_OK);
    CHECK(ss_bridge_manual_finish(&bridge) == SS_BRIDGE_BUSY);
    CHECK(ss_bridge_manual_off(&bridge, 13, first) == SS_BRIDGE_OK);
    CHECK(ss_bridge_submit(&bridge, automatic, &discarded) == SS_BRIDGE_SUPPRESSED);
    CHECK(ss_bridge_manual_finish(&bridge) == SS_BRIDGE_OK);
    CHECK(ss_bridge_commit(&bridge, 2600, events, 8, &written) == SS_BRIDGE_OK && written == 2);
    CHECK(events[0].kind == SS_BRIDGE_OFF && events[0].note_id == first && events[0].audio_frame == 258);
    CHECK(events[1].kind == SS_BRIDGE_OFF && events[1].note_id == drone && events[1].audio_frame == 2500);
    automatic.on_tick = 12;
    automatic.off_tick = 13;
    CHECK(ss_bridge_submit(&bridge, automatic, &discarded) == SS_BRIDGE_OK);
}

static void manual_tap_and_admission(void)
{
    ss_bridge_t bridge;
    ss_music_tempo_t tempo = {48000, 120000, SS_MUSIC_QUARTER};
    ss_bridge_note_t scheduled = {0, 4, SS_BRIDGE_AUTO, 4, 60, 80, 0};
    ss_bridge_event_t events[SS_BRIDGE_NOTES];
    size_t written;
    uint64_t id = 0;

    CHECK(ss_bridge_init(&bridge, tempo, 0, 7, 1) == SS_BRIDGE_OK);
    CHECK(ss_bridge_manual_on(&bridge, 60, 90, &id) == SS_BRIDGE_OK);
    CHECK(ss_bridge_manual_off(&bridge, 1, id) == SS_BRIDGE_OK);
    CHECK(ss_bridge_manual_finish(&bridge) == SS_BRIDGE_OK);
    CHECK(ss_bridge_commit(&bridge, 2, events, SS_BRIDGE_NOTES, &written) == SS_BRIDGE_OK && written == 2);
    CHECK(events[0].kind == SS_BRIDGE_ON && events[0].audio_frame == 7);
    CHECK(events[1].kind == SS_BRIDGE_OFF && events[1].audio_frame == 8 && events[1].note_id == id);
    CHECK(ss_bridge_manual_off(&bridge, 1, id) == SS_BRIDGE_OK);

    CHECK(ss_bridge_init(&bridge, tempo, 0, 0, 1) == SS_BRIDGE_OK);
    for (unsigned i = 0; i < SS_BRIDGE_NOTES; ++i) {
        CHECK(ss_bridge_submit(&bridge, scheduled, &id) == SS_BRIDGE_OK);
    }
    CHECK(ss_bridge_commit(&bridge, 1, events, SS_BRIDGE_NOTES, &written) == SS_BRIDGE_OK);
    CHECK(ss_bridge_manual_on(&bridge, 60, 90, &id) == SS_BRIDGE_CAPACITY && id == SS_BRIDGE_NOTES);
    CHECK(!bridge.manual_lead);
    CHECK(ss_bridge_commit(&bridge, 1000, events, SS_BRIDGE_NOTES, &written) == SS_BRIDGE_OK);
    CHECK(written == SS_BRIDGE_NOTES && events[0].audio_frame == 1000);
}

int main(void)
{
    exact_phase();
    retime_and_order();
    full_map();
    limits();
    partition();
    manual_lead();
    manual_tap_and_admission();
    puts("bridge: fase exacta, note-off retimado, orden, reintento y límites correctos");
    puts("bridge: control manual, apagados por identidad y prioridad sobre el lead verificados");
    printf("bridge: estado host %zu B, evento %zu B\n", sizeof(ss_bridge_t), sizeof(ss_bridge_event_t));
    return 0;
}
