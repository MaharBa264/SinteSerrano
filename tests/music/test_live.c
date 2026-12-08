/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_live.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
#define CHECK(c) do { ++checks; if (!(c)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
    exit(EXIT_FAILURE); \
} } while (0)

static ss_music_scale_snapshot_t scale(ss_music_scale_id_t mode, uint32_t root, uint32_t revision)
{
    ss_music_scale_snapshot_t result;
    CHECK(ss_music_scale_init(&result, mode, root, revision) == SS_MUSIC_OK);
    return result;
}

static void start(ss_music_live_t *live, uint64_t tick)
{
    ss_music_scale_snapshot_t initial = scale(SS_MUSIC_IONIAN, 60u, 1u);
    CHECK(ss_music_live_init(live, &initial, tick) == SS_MUSIC_OK);
}

static void three(ss_music_live_t *live, uint64_t first)
{
    ss_music_live_update_t update;
    const int32_t degrees[3] = {0, 2, 4};
    for (uint8_t key = 0; key < 3u; ++key) {
        uint64_t tick = first + (uint64_t)key * 20u;
        CHECK(ss_music_live_key_down(live, key, degrees[key], 90u, tick, &update) == SS_MUSIC_OK);
        CHECK(update.action.kind == SS_MUSIC_LIVE_ACTION_ON);
        CHECK(update.action.key_id == key && update.action.tick == tick);
        CHECK(ss_music_live_key_up(live, key, tick + 10u, &update) == SS_MUSIC_OK);
        CHECK(update.action.kind == SS_MUSIC_LIVE_ACTION_OFF && update.action.velocity == 0u);
    }
}

static void theme(ss_music_live_t *live)
{
    ss_music_live_update_t update;
    start(live, 0u); three(live, 10u);
    CHECK(ss_music_live_poll(live, 252u, &update) == SS_MUSIC_OK);
    CHECK(update.finish == SS_MUSIC_LIVE_CAPTURED && live->has_motif);
}

static void check_same_theme(const ss_music_motif_t *a, const ss_music_motif_t *b)
{
    CHECK(a->motif_id == b->motif_id && a->count == b->count && a->duration_ticks == b->duration_ticks);
    CHECK(a->scale.scale_id == b->scale.scale_id && a->scale.root_midi == b->scale.root_midi);
    CHECK(a->scale.revision == b->scale.revision);
    for (uint32_t i = 0; i < a->count; ++i) {
        CHECK(a->notes[i].input_id == b->notes[i].input_id);
        CHECK(a->notes[i].pitch_midi == b->notes[i].pitch_midi && a->notes[i].velocity == b->notes[i].velocity);
        CHECK(a->notes[i].offset_ticks == b->notes[i].offset_ticks && a->notes[i].gate_ticks == b->notes[i].gate_ticks);
        CHECK(a->intervals[i] == b->intervals[i]);
    }
}

static void close_exactly_and_seeded_response(void)
{
    ss_music_live_t live;
    ss_music_live_update_t update;
    ss_music_response_t a = {0}, b, other;
    start(&live, 0u); three(&live, 10u);
    a.count = 99u;
    CHECK(ss_music_live_response(&live, 1u, &a) == SS_MUSIC_RANGE && a.count == 99u);
    CHECK(ss_music_live_poll(&live, 251u, &update) == SS_MUSIC_OK);
    CHECK(live.phrase_open && update.finish == SS_MUSIC_LIVE_FINISH_NONE);
    CHECK(ss_music_live_poll(&live, 252u, &update) == SS_MUSIC_OK);
    CHECK(!live.phrase_open && update.finish == SS_MUSIC_LIVE_CAPTURED);
    CHECK(update.closed_motif_id == 1u && update.action.kind == SS_MUSIC_LIVE_ACTION_NONE);
    CHECK(live.motif.count == 3u && live.motif.duration_ticks == 242u);
    CHECK(live.motif.notes[0].offset_ticks == 0u && live.motif.notes[0].gate_ticks == 10u);
    CHECK(live.motif.notes[1].offset_ticks == 20u && live.motif.notes[2].offset_ticks == 40u);
    CHECK(live.motif.intervals[1] == 4 && live.motif.intervals[2] == 7);
    CHECK(ss_music_live_response(&live, 1u, &a) == SS_MUSIC_OK);
    CHECK(ss_music_live_response(&live, 1u, &b) == SS_MUSIC_OK);
    CHECK(ss_music_live_response(&live, 2u, &other) == SS_MUSIC_OK);
    CHECK(a.source_motif_id == 1u && a.count == 3u && a.duration_ticks == 242u);
    for (uint32_t i = 0; i < a.count; ++i) {
        CHECK(a.notes[i].pitch_midi == b.notes[i].pitch_midi);
        CHECK(a.notes[i].input_id == live.motif.notes[i].input_id);
        CHECK(a.notes[i].gate_ticks == b.notes[i].gate_ticks && a.notes[i].offset_ticks == b.notes[i].offset_ticks);
    }
    CHECK(a.notes[0].pitch_midi != other.notes[0].pitch_midi);
    CHECK(ss_music_live_poll(&live, 252u, &update) == SS_MUSIC_OK);
    CHECK(update.finish == SS_MUSIC_LIVE_FINISH_NONE);
}

static void snapshot_pending_during_hold_and_pause(void)
{
    ss_music_live_t live;
    ss_music_live_update_t update;
    ss_music_scale_snapshot_t initial = scale(SS_MUSIC_LYDIAN, 60u, 1u);
    ss_music_scale_snapshot_t next = scale(SS_MUSIC_HARMONIC_MINOR, 62u, 2u);
    CHECK(ss_music_live_init(&live, &initial, 0u) == SS_MUSIC_OK);
    CHECK(ss_music_live_key_down(&live, 7u, 3, 100u, 0u, &update) == SS_MUSIC_OK);
    CHECK(update.action.pitch_midi == 66u && update.action.capture_id == 1u);
    CHECK(ss_music_live_set_scale(&live, &next, 10u, &update) == SS_MUSIC_OK);
    next.root_midi = 127u; /* Se copió: no cambiará el pending. */
    CHECK(live.has_pending_scale && live.pending_scale.root_midi == 62u && live.current_scale.root_midi == 60u);
    CHECK(ss_music_live_key_down(&live, 7u, INT32_MAX, 0u, 11u, &update) == SS_MUSIC_OK);
    CHECK(update.action.kind == SS_MUSIC_LIVE_ACTION_NONE && live.held_count == 1u && live.capture_count == 1u);
    CHECK(ss_music_live_key_up(&live, 7u, 20u, &update) == SS_MUSIC_OK);
    CHECK(update.action.capture_id == 1u && update.action.pitch_midi == 66u);
    CHECK(ss_music_live_key_up(&live, 7u, 21u, &update) == SS_MUSIC_OK);
    CHECK(update.action.kind == SS_MUSIC_LIVE_ACTION_NONE && live.capture_count == 1u);
    CHECK(ss_music_live_key_down(&live, 8u, 3, 90u, 100u, &update) == SS_MUSIC_OK);
    CHECK(update.action.pitch_midi == 66u && update.action.capture_id == 2u);
    CHECK(ss_music_live_key_up(&live, 8u, 110u, &update) == SS_MUSIC_OK);
    CHECK(ss_music_live_key_down(&live, 9u, 0, 90u, 130u, &update) == SS_MUSIC_OK);
    CHECK(update.action.pitch_midi == 60u);
    CHECK(ss_music_live_key_up(&live, 9u, 140u, &update) == SS_MUSIC_OK);
    next = scale(SS_MUSIC_DORIAN, 65u, 3u);
    CHECK(ss_music_live_set_scale(&live, &next, 150u, &update) == SS_MUSIC_OK);
    CHECK(ss_music_live_poll(&live, 331u, &update) == SS_MUSIC_OK && live.phrase_open);
    CHECK(ss_music_live_poll(&live, 332u, &update) == SS_MUSIC_OK);
    CHECK(update.finish == SS_MUSIC_LIVE_CAPTURED && live.motif.count == 3u);
    CHECK(live.motif.scale.scale_id == SS_MUSIC_LYDIAN && live.motif.scale.root_midi == 60u);
    CHECK(!live.has_pending_scale && live.current_scale.root_midi == 65u && live.current_scale.revision == 3u);
    CHECK(ss_music_live_key_down(&live, 7u, 0, 90u, 333u, &update) == SS_MUSIC_OK);
    CHECK(update.action.capture_id == 4u && update.action.pitch_midi == 65u);
}

static void close_and_new_on_same_command_and_short_preserves_theme(void)
{
    ss_music_live_t live;
    ss_music_live_update_t update;
    ss_music_response_t response;
    ss_music_scale_snapshot_t next = scale(SS_MUSIC_IONIAN, 62u, 2u);
    start(&live, 0u); three(&live, 10u);
    CHECK(ss_music_live_set_scale(&live, &next, 100u, &update) == SS_MUSIC_OK);
    CHECK(ss_music_live_key_down(&live, 3u, 0, 90u, 252u, &update) == SS_MUSIC_OK);
    CHECK(update.finish == SS_MUSIC_LIVE_CAPTURED && update.closed_motif_id == 1u);
    CHECK(update.action.kind == SS_MUSIC_LIVE_ACTION_ON && update.action.capture_id == 4u && update.action.pitch_midi == 62u);
    CHECK(live.phrase_start_tick == 252u && live.phrase_scale.root_midi == 62u && live.motif.scale.root_midi == 60u);
    CHECK(ss_music_live_response(&live, 1u, &response) == SS_MUSIC_RANGE);
    CHECK(ss_music_live_key_up(&live, 31u, 253u, &update) == SS_MUSIC_OK);
    CHECK(update.action.kind == SS_MUSIC_LIVE_ACTION_NONE && live.held_count == 1u);
    CHECK(ss_music_live_key_up(&live, 3u, 260u, &update) == SS_MUSIC_OK);
    CHECK(update.action.capture_id == 4u && update.action.pitch_midi == 62u);
    next = scale(SS_MUSIC_IONIAN, 65u, 3u);
    CHECK(ss_music_live_set_scale(&live, &next, 300u, &update) == SS_MUSIC_OK);
    CHECK(ss_music_live_poll(&live, 452u, &update) == SS_MUSIC_OK);
    CHECK(update.finish == SS_MUSIC_LIVE_SHORT && update.closed_motif_id == 0u);
    CHECK(live.motif.motif_id == 1u && live.motif.count == 3u && live.current_scale.root_midi == 65u);
    CHECK(ss_music_live_response(&live, 1u, &response) == SS_MUSIC_OK && response.source_motif_id == 1u);
}

static void all_keys_release_even_after_capture_capacity(void)
{
    ss_music_live_t live;
    ss_music_live_update_t update;
    ss_music_motif_t previous;
    uint64_t ids[32]; uint8_t pitches[32];
    theme(&live); previous = live.motif;
    for (uint8_t key = 0u; key < 32u; ++key) {
        CHECK(ss_music_live_key_down(&live, key, key % 7u, 90u, 400u + key, &update) == SS_MUSIC_OK);
        CHECK(update.action.kind == SS_MUSIC_LIVE_ACTION_ON);
        ids[key] = update.action.capture_id; pitches[key] = update.action.pitch_midi;
    }
    CHECK(live.held_count == 32u && live.capture_count == 16u && live.truncated);
    CHECK(ss_music_live_poll(&live, 490u, &update) == SS_MUSIC_OK);
    CHECK(update.finish == SS_MUSIC_LIVE_FINISH_NONE && live.phrase_open);
    for (uint8_t key = 0u; key < 32u; ++key) {
        CHECK(ss_music_live_key_up(&live, key, 500u + key, &update) == SS_MUSIC_OK);
        CHECK(update.action.kind == SS_MUSIC_LIVE_ACTION_OFF);
        CHECK(update.action.capture_id == ids[key] && update.action.pitch_midi == pitches[key]);
    }
    CHECK(ss_music_live_poll(&live, 723u, &update) == SS_MUSIC_OK);
    CHECK(update.finish == SS_MUSIC_LIVE_TRUNCATED && !live.phrase_open && live.held_count == 0u);
    check_same_theme(&live.motif, &previous);
    start(&live, 0u);
    for (uint8_t key = 0u; key < 16u; ++key)
        CHECK(ss_music_live_key_down(&live, key, key % 7u, 90u, 1u + key, &update) == SS_MUSIC_OK);
    for (uint8_t key = 0u; key < 16u; ++key)
        CHECK(ss_music_live_key_up(&live, key, 100u + key, &update) == SS_MUSIC_OK);
    CHECK(ss_music_live_poll(&live, 307u, &update) == SS_MUSIC_OK);
    CHECK(update.finish == SS_MUSIC_LIVE_CAPTURED && live.motif.count == 16u);
}

static void long_hold_and_zero_gate_do_not_replace_theme(void)
{
    ss_music_live_t live;
    ss_music_live_update_t update;
    ss_music_motif_t previous;
    ss_music_scale_snapshot_t next = scale(SS_MUSIC_IONIAN, 62u, 2u);
    theme(&live); previous = live.motif;
    CHECK(ss_music_live_key_down(&live, 0u, 0, 90u, 400u, &update) == SS_MUSIC_OK);
    uint64_t id = update.action.capture_id;
    CHECK(ss_music_live_set_scale(&live, &next, 500u, &update) == SS_MUSIC_OK);
    CHECK(ss_music_live_poll(&live, 2000u, &update) == SS_MUSIC_OK);
    CHECK(live.phrase_open && live.held_count == 1u && update.finish == SS_MUSIC_LIVE_FINISH_NONE);
    CHECK(ss_music_live_key_up(&live, 0u, 2010u, &update) == SS_MUSIC_OK);
    CHECK(update.action.capture_id == id && update.action.pitch_midi == 60u);
    CHECK(ss_music_live_poll(&live, 2202u, &update) == SS_MUSIC_OK);
    CHECK(update.finish == SS_MUSIC_LIVE_TRUNCATED && live.current_scale.root_midi == 62u);
    check_same_theme(&live.motif, &previous);
    theme(&live); previous = live.motif;
    CHECK(ss_music_live_key_down(&live, 0u, 0, 90u, 400u, &update) == SS_MUSIC_OK);
    CHECK(ss_music_live_key_up(&live, 0u, 400u, &update) == SS_MUSIC_OK);
    CHECK(update.action.kind == SS_MUSIC_LIVE_ACTION_OFF && update.action.tick == 400u);
    CHECK(ss_music_live_key_down(&live, 1u, 2, 90u, 410u, &update) == SS_MUSIC_OK);
    CHECK(ss_music_live_key_up(&live, 1u, 420u, &update) == SS_MUSIC_OK);
    CHECK(ss_music_live_key_down(&live, 2u, 4, 90u, 430u, &update) == SS_MUSIC_OK);
    CHECK(ss_music_live_key_up(&live, 2u, 440u, &update) == SS_MUSIC_OK);
    CHECK(ss_music_live_poll(&live, 632u, &update) == SS_MUSIC_OK);
    CHECK(update.finish == SS_MUSIC_LIVE_INVALID);
    check_same_theme(&live.motif, &previous);
}

static void late_poll_and_uint64_boundaries(void)
{
    ss_music_live_t live;
    ss_music_live_update_t update;
    start(&live, 0u); three(&live, 10u);
    CHECK(ss_music_live_poll(&live, UINT64_MAX, &update) == SS_MUSIC_OK);
    CHECK(update.finish == SS_MUSIC_LIVE_CAPTURED && live.motif.duration_ticks == 242u);
    const uint64_t base = UINT64_MAX - 252u;
    start(&live, base); three(&live, base + 10u);
    CHECK(ss_music_live_poll(&live, UINT64_MAX, &update) == SS_MUSIC_OK);
    CHECK(update.finish == SS_MUSIC_LIVE_CAPTURED && live.motif.duration_ticks == 242u);
    start(&live, 0u); live.last_capture_id = UINT64_MAX - 1u;
    CHECK(ss_music_live_key_down(&live, 0u, 0, 90u, 10u, &update) == SS_MUSIC_OK);
    CHECK(update.action.capture_id == UINT64_MAX);
    CHECK(ss_music_live_key_down(&live, 0u, INT32_MAX, 0u, 11u, &update) == SS_MUSIC_OK);
    CHECK(update.action.kind == SS_MUSIC_LIVE_ACTION_NONE);
    CHECK(ss_music_live_key_up(&live, 0u, 20u, &update) == SS_MUSIC_OK && update.action.capture_id == UINT64_MAX);
    CHECK(ss_music_live_key_down(&live, 1u, 0, 90u, 30u, &update) == SS_MUSIC_OVERFLOW);
    CHECK(live.last_tick == 20u && live.last_capture_id == UINT64_MAX && live.held_count == 0u);
    CHECK(ss_music_live_poll(&live, 212u, &update) == SS_MUSIC_OK && update.finish == SS_MUSIC_LIVE_SHORT);
}

static void invalid_commands_do_not_commit_due_close(void)
{
    ss_music_live_t live, before;
    ss_music_live_update_t update = {0}, update_before;
    ss_music_scale_snapshot_t next = scale(SS_MUSIC_IONIAN, 62u, 2u);
    start(&live, 0u); three(&live, 10u);
    CHECK(ss_music_live_set_scale(&live, &next, 100u, &update) == SS_MUSIC_OK);
    update.action.capture_id = 88u; update.closed_motif_id = 99u;
    memcpy(&before, &live, sizeof live); memcpy(&update_before, &update, sizeof update);
    CHECK(ss_music_live_key_down(&live, 31u, INT32_MAX, 90u, 252u, &update) == SS_MUSIC_RANGE);
    CHECK(memcmp(&before, &live, sizeof live) == 0 && memcmp(&update_before, &update, sizeof update) == 0);
    CHECK(ss_music_live_key_down(&live, 32u, 0, 90u, 252u, &update) == SS_MUSIC_RANGE);
    CHECK(ss_music_live_key_down(&live, 0u, 0, 0u, 252u, &update) == SS_MUSIC_RANGE);
    next.root_midi = 255u;
    CHECK(ss_music_live_set_scale(&live, &next, 252u, &update) == SS_MUSIC_RANGE);
    CHECK(memcmp(&before, &live, sizeof live) == 0);
    CHECK(ss_music_live_poll(&live, 99u, &update) == SS_MUSIC_RANGE);
    CHECK(ss_music_live_poll(&live, 252u, &update) == SS_MUSIC_OK);
    CHECK(update.finish == SS_MUSIC_LIVE_CAPTURED && live.current_scale.root_midi == 62u);
    CHECK(ss_music_live_key_up(&live, 32u, 253u, &update) == SS_MUSIC_RANGE);
    CHECK(ss_music_live_key_down(NULL, 0u, 0, 90u, 0u, &update) == SS_MUSIC_INVALID);
    CHECK(ss_music_live_key_up(NULL, 0u, 0u, &update) == SS_MUSIC_INVALID);
    CHECK(ss_music_live_poll(NULL, 0u, &update) == SS_MUSIC_INVALID);
    CHECK(ss_music_live_set_scale(&live, NULL, 253u, &update) == SS_MUSIC_INVALID);
    CHECK(ss_music_live_poll(&live, 253u, NULL) == SS_MUSIC_INVALID);
    CHECK(ss_music_live_init(NULL, &live.current_scale, 0u) == SS_MUSIC_INVALID);
    CHECK(ss_music_live_init(&live, NULL, 0u) == SS_MUSIC_INVALID);
    ss_music_live_t uninitialized = {0};
    ss_music_response_t response = {0};
    CHECK(ss_music_live_poll(&uninitialized, 0u, &update) == SS_MUSIC_INVALID);
    CHECK(ss_music_live_response(&uninitialized, 0u, &response) == SS_MUSIC_INVALID);
    CHECK(ss_music_live_response(&live, 0u, NULL) == SS_MUSIC_INVALID);
}

int main(void)
{
    close_exactly_and_seeded_response();
    snapshot_pending_during_hold_and_pause();
    close_and_new_on_same_command_and_short_preserves_theme();
    all_keys_release_even_after_capture_capacity();
    long_hold_and_zero_gate_do_not_replace_theme();
    late_poll_and_uint64_boundaries();
    invalid_commands_do_not_commit_due_close();
    printf("live: PASS (%u checks)\n", checks);
    return EXIT_SUCCESS;
}
