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
    /* Next tick is 33 + 1/3, relative to origin. Rounding the first
     * segment to 17 before adding the 25-frame increment would differ
     * after the second fractional change. */
    CHECK(ss_bridge_tempo(&bridge, 11, 200000, SS_MUSIC_QUARTER) == SS_BRIDGE_OK);
    CHECK(ss_bridge_tempo(&bridge, 12, 300000, SS_MUSIC_QUARTER) == SS_BRIDGE_OK);
    CHECK(ss_bridge_frame(&bridge, 14, &frame) == SS_BRIDGE_OK && frame == 84);
    CHECK(ss_bridge_frame(&bridge, 10, &frame) == SS_BRIDGE_OK && frame == 9);
}

static void retime_and_order(void)
{
    ss_bridge_t bridge;
    const ss_music_tempo_t tempo = {48000, 120000, SS_MUSIC_QUARTER};
    const ss_bridge_note_t first = {0, 4, SS_BRIDGE_AUTO, 4, 60, 90};
    const ss_bridge_note_t auto_next = {4, 5, SS_BRIDGE_AUTO, 4, 60, 80};
    const ss_bridge_note_t manual_next = {4, 5, SS_BRIDGE_MANUAL, 4, 60, 100};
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

static void limits(void)
{
    ss_bridge_t bridge;
    ss_music_tempo_t tempo = {48000, 120000, SS_MUSIC_QUARTER};
    ss_bridge_note_t note = {0, 1, SS_BRIDGE_AUTO, 0, 60, 1};
    size_t written = 17;
    uint64_t id = 55;
    CHECK(ss_bridge_init(&bridge, tempo, 0, UINT64_MAX - 300, 1) == SS_BRIDGE_OK);
    CHECK(ss_bridge_submit(&bridge, note, &id) == SS_BRIDGE_OK && id == 1);
    CHECK(ss_bridge_commit(&bridge, 301, NULL, 0, &written) == SS_BRIDGE_OVERFLOW && written == 17);
    CHECK(ss_bridge_frame(&bridge, 2, &id) == SS_BRIDGE_OVERFLOW && id == 1);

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

int main(void)
{
    exact_phase();
    retime_and_order();
    limits();
    puts("bridge: fase exacta, note-off retimado, orden, reintento y límites correctos");
    return 0;
}
