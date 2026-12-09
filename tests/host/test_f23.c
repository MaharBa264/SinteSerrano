/* SPDX-License-Identifier: GPL-3.0-only */
#include "sample_voice.h"
#include "ss_bridge.h"
#include "ss_manual_session.h"
#include "ss_sample_store.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) do { \
    if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); exit(EXIT_FAILURE); } \
} while (0)

static size_t step_until(ss_bridge_t *bridge, uint64_t tick, ss_bridge_event_t *events)
{
    uint64_t target;
    size_t count;
    CHECK(ss_bridge_frame(bridge, tick, &target) == SS_BRIDGE_OK);
    CHECK(target > bridge->next_frame && target - bridge->next_frame <= UINT32_MAX);
    CHECK(ss_bridge_commit(bridge, (uint32_t)(target - bridge->next_frame),
                           events, 2 * SS_BRIDGE_NOTES, &count) == SS_BRIDGE_OK);
    return count;
}

static void capture_and_respond(void)
{
    const ss_music_tempo_t tempo = {24000, 120000, SS_MUSIC_QUARTER};
    const ss_bridge_note_t auto_lead = {0, 192, SS_BRIDGE_AUTO, SS_BRIDGE_LEAD, 62, 85, 0};
    ss_music_scale_snapshot_t c_major, d_major;
    ss_manual_session_t session;
    ss_bridge_t bridge;
    ss_music_live_update_t update;
    ss_bridge_event_t events[2 * SS_BRIDGE_NOTES];
    ss_music_response_t response;
    uint64_t automatic_id;
    const uint8_t keys[] = {4, 6, 8};
    const int32_t degrees[] = {0, 2, 4};
    const uint8_t pitches[] = {60, 64, 67};
    const uint64_t down[] = {8, 40, 64};
    const uint64_t up[] = {20, 52, 80};

    CHECK(ss_music_scale_init(&c_major, SS_MUSIC_IONIAN, 60, 1) == SS_MUSIC_OK);
    CHECK(ss_music_scale_init(&d_major, SS_MUSIC_IONIAN, 62, 2) == SS_MUSIC_OK);
    CHECK(ss_bridge_init(&bridge, tempo, 0, 0, 7) == SS_BRIDGE_OK);
    CHECK(ss_manual_session_init(&session, &bridge, &c_major, 0) == SS_BRIDGE_OK);
    CHECK(ss_bridge_submit(&bridge, auto_lead, &automatic_id) == SS_BRIDGE_OK);
    CHECK(step_until(&bridge, down[0], events) == 1 && events[0].note_id == automatic_id);

    for (size_t i = 0; i < 3; ++i) {
        CHECK(ss_manual_session_down(&session, keys[i], degrees[i], 90, down[i], &update) == SS_BRIDGE_OK);
        CHECK(update.action.kind == SS_MUSIC_LIVE_ACTION_ON && update.action.pitch_midi == pitches[i]);
        uint64_t capture_id = update.action.capture_id;
        uint64_t audio_id = session.audio_ids[keys[i]];
        CHECK(audio_id != capture_id); /* El bridge ya emitió una nota automática. */
        if (i == 0) {
            CHECK(ss_manual_session_scale(&session, &d_major, 9, &update) == SS_BRIDGE_OK);
            CHECK(session.live.has_pending_scale && session.live.current_scale.root_midi == 60);
        }
        size_t n = step_until(&bridge, up[i], events);
        CHECK(n == (i == 0 ? 2u : 1u));
        if (i == 0) CHECK(events[0].kind == SS_BRIDGE_OFF && events[0].note_id == automatic_id);
        CHECK(events[n - 1].kind == SS_BRIDGE_ON && events[n - 1].note_id == audio_id);
        CHECK(events[n - 1].audio_frame == down[i] * 125u);
        CHECK(ss_manual_session_up(&session, keys[i], up[i], &update) == SS_BRIDGE_OK);
        CHECK(update.action.kind == SS_MUSIC_LIVE_ACTION_OFF && update.action.capture_id == capture_id);
        CHECK(update.action.pitch_midi == pitches[i]);
        CHECK(step_until(&bridge, i == 2 ? 272 : down[i + 1], events) == 1);
        CHECK(events[0].kind == SS_BRIDGE_OFF && events[0].note_id == audio_id);
        CHECK(events[0].audio_frame == up[i] * 125u);
    }
    CHECK(ss_manual_session_poll(&session, 271, &update) == SS_BRIDGE_OK);
    CHECK(update.finish == SS_MUSIC_LIVE_FINISH_NONE && bridge.manual_lead);
    CHECK(ss_music_live_response(&session.live, 17, &response) != SS_MUSIC_OK);
    CHECK(ss_manual_session_poll(&session, 272, &update) == SS_BRIDGE_OK);
    CHECK(update.finish == SS_MUSIC_LIVE_CAPTURED && !bridge.manual_lead);
    CHECK(session.live.current_scale.root_midi == 62 && !session.live.has_pending_scale);
    CHECK(ss_music_live_response(&session.live, 17, &response) == SS_MUSIC_OK);
    CHECK(response.count == 3 && response.scale.root_midi == 60);
    for (uint32_t i = 0; i < response.count; ++i) {
        const ss_music_phrase_note_t *note = &response.notes[i];
        const uint64_t start = 272 + note->offset_ticks;
        ss_bridge_note_t scheduled = {start, start + note->gate_ticks, SS_BRIDGE_AUTO,
                                      SS_BRIDGE_LEAD, note->pitch_midi, note->velocity, 0};
        uint64_t id;
        CHECK(ss_bridge_submit(&bridge, scheduled, &id) == SS_BRIDGE_OK);
    }
    CHECK(step_until(&bridge, 480, events) == 6);
    CHECK(events[0].origin == SS_BRIDGE_AUTO && events[0].kind == SS_BRIDGE_ON);
    CHECK(events[0].audio_frame == 272 * 125u);
}

static void refused_input_is_not_captured(void)
{
    const ss_music_tempo_t tempo = {24000, 120000, SS_MUSIC_QUARTER};
    ss_bridge_note_t drone = {0, 1, SS_BRIDGE_AUTO, 0, 50, 40, 0};
    ss_bridge_t bridge;
    ss_manual_session_t session;
    ss_music_scale_snapshot_t scale;
    ss_music_live_update_t update = {.closed_motif_id = 99};
    ss_bridge_event_t events[2 * SS_BRIDGE_NOTES];
    uint64_t id;

    CHECK(ss_music_scale_init(&scale, SS_MUSIC_IONIAN, 60, 1) == SS_MUSIC_OK);
    CHECK(ss_bridge_init(&bridge, tempo, 0, 0, 9) == SS_BRIDGE_OK);
    CHECK(ss_manual_session_init(&session, &bridge, &scale, 0) == SS_BRIDGE_OK);
    for (size_t i = 0; i < SS_BRIDGE_NOTES; ++i) {
        CHECK(ss_bridge_submit(&bridge, drone, &id) == SS_BRIDGE_OK);
    }
    CHECK(ss_manual_session_down(&session, 2, 0, 90, 0, &update) == SS_BRIDGE_CAPACITY);
    CHECK(!session.live.phrase_open && !bridge.manual_lead && update.closed_motif_id == 99);
    CHECK(step_until(&bridge, 2, events) == 2 * SS_BRIDGE_NOTES);
    CHECK(ss_manual_session_down(&session, 2, 0, 90, 2, &update) == SS_BRIDGE_OK);
    CHECK(update.action.capture_id == 1 && session.audio_ids[2] == SS_BRIDGE_NOTES + 1);
    CHECK(step_until(&bridge, 3, events) == 1);
    CHECK(ss_manual_session_up(&session, 2, 3, &update) == SS_BRIDGE_OK);
    CHECK(ss_music_scale_init(&scale, SS_MUSIC_IONIAN, 62, 2) == SS_MUSIC_OK);
    CHECK(ss_manual_session_scale(&session, &scale, 4, &update) == SS_BRIDGE_OK);
    CHECK(step_until(&bridge, 195, events) == 1);
    drone.on_tick = 195;
    drone.off_tick = 196;
    for (size_t i = 0; i < SS_BRIDGE_NOTES; ++i) {
        CHECK(ss_bridge_submit(&bridge, drone, &id) == SS_BRIDGE_OK);
    }
    CHECK(ss_manual_session_down(&session, 3, 0, 90, 195, &update) == SS_BRIDGE_CAPACITY);
    CHECK(session.live.phrase_open && session.live.has_pending_scale && bridge.manual_lead);
    CHECK(update.finish == SS_MUSIC_LIVE_FINISH_NONE && session.live.current_scale.root_midi == 60);
    CHECK(step_until(&bridge, 197, events) == 2 * SS_BRIDGE_NOTES);
    CHECK(ss_manual_session_down(&session, 3, 0, 90, 197, &update) == SS_BRIDGE_OK);
    CHECK(update.finish == SS_MUSIC_LIVE_SHORT && update.action.pitch_midi == 62);
    CHECK(update.action.capture_id == 2 && bridge.manual_lead);
    CHECK(ss_bridge_init(&bridge, tempo, 197, bridge.next_frame, 10) == SS_BRIDGE_OK);
    CHECK(ss_manual_session_up(&session, 3, 197, &update) == SS_BRIDGE_INVALID);
}

static void install(ss_sample_store_t *store, uint64_t previous, const int16_t pcm[4])
{
    uint32_t checksum, first, last;
    CHECK(ss_sample_store_crc_pcm16(pcm, 4, &checksum) == SS_STORE_OK);
    CHECK(ss_sample_store_crc_pcm16(pcm, 2, &first) == SS_STORE_OK);
    CHECK(ss_sample_store_crc_pcm16(pcm + 2, 2, &last) == SS_STORE_OK);
    CHECK(ss_sample_store_begin(store, previous, 4, 24000, checksum) == SS_STORE_OK);
    CHECK(ss_sample_store_write(store, 0, pcm, 2, first) == SS_STORE_OK);
    CHECK(ss_sample_store_write(store, 2, pcm + 2, 2, last) == SS_STORE_OK);
    CHECK(ss_sample_store_verify(store) == SS_STORE_OK);
    CHECK(ss_sample_store_commit(store) == SS_STORE_OK);
}

static void open_voice(ss_sample_store_t *store, ss_sample_store_reader_t *reader,
                       ss_sample_voice_t *voice, uint64_t generation)
{
    ss_sample_store_view_t view;
    ss_pcm_source_t source;
    const ss_sample_voice_config_t config = {.loop = {1, 0, 4, 0}, .gain = 1.0f};
    const ss_sample_pitch_t pitch = {.tonal = 0};
    CHECK(ss_sample_store_acquire(store, reader) == SS_STORE_OK);
    CHECK(ss_sample_store_view(store, reader, &view) == SS_STORE_OK && view.generation == generation);
    CHECK(ss_pcm_source_init(&source, view.pcm, view.frame_count, view.sample_rate_hz) == SS_AUDIO_OK);
    CHECK(ss_sample_voice_prepare(voice, &source, 24000, &pitch, &config) == SS_AUDIO_OK);
}

static void voices_hold_generations(void)
{
    int16_t a[8] = {0}, b[8] = {0};
    const ss_sample_store_backend_t backend = {.pcm = {a, b}, .capacity_frames = {8, 8}};
    ss_sample_store_persist_t persist = {0};
    ss_sample_store_t store;
    ss_sample_store_reader_t old_reader, new_reader;
    ss_sample_voice_t old_voice, new_voice;
    const int16_t old_pcm[] = {8192, 8192, 8192, 8192};
    const int16_t new_pcm[] = {16384, 16384, 16384, 16384};
    float before[3], after[3], replacement[3];
    uint32_t rendered;

    CHECK(ss_sample_store_mount(&store, &persist, &backend, 1) == SS_STORE_OK);
    install(&store, 0, old_pcm);
    open_voice(&store, &old_reader, &old_voice, 1);
    CHECK(ss_sample_voice_render(&old_voice, before, 3, &rendered) == SS_AUDIO_OK && rendered == 3);
    install(&store, 1, new_pcm);
    open_voice(&store, &new_reader, &new_voice, 2);
    CHECK(ss_sample_voice_render(&old_voice, after, 3, &rendered) == SS_AUDIO_OK && rendered == 3);
    CHECK(ss_sample_voice_render(&new_voice, replacement, 3, &rendered) == SS_AUDIO_OK && rendered == 3);
    for (size_t i = 0; i < 3; ++i) {
        CHECK(before[i] == 0.25f && after[i] == 0.25f && replacement[i] == 0.5f);
    }
    CHECK(ss_sample_store_begin(&store, 2, 4, 24000, 0) == SS_STORE_BUSY);
    CHECK(ss_sample_voice_note_off(&old_voice) == SS_AUDIO_OK);
    CHECK(ss_sample_store_release(&store, &old_reader) == SS_STORE_OK);
    CHECK(ss_sample_store_begin(&store, 2, 4, 24000, 0) == SS_STORE_OK);
    CHECK(ss_sample_store_abort(&store) == SS_STORE_OK);
    CHECK(ss_sample_voice_note_off(&new_voice) == SS_AUDIO_OK);
    CHECK(ss_sample_store_release(&store, &new_reader) == SS_STORE_OK);
}

int main(void)
{
    capture_and_respond();
    refused_input_is_not_captured();
    voices_hold_generations();
    puts("F2/F3: captura, prioridad manual, respuesta y voces por generación verificadas");
    printf("F2/F3: sesión manual %zu B, almacén en control %zu B, metadatos %zu B (host)\n",
           sizeof(ss_manual_session_t), sizeof(ss_sample_store_t), sizeof(ss_sample_store_persist_t));
    return 0;
}
