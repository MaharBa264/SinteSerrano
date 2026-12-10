/* SPDX-License-Identifier: GPL-3.0-only */
/* Host: compilar con ss_dev_sample_link/voice/vertical, sample_asset/voice/
 * cursor/pcm_source, sample_store y dependencias del bridge/control. */
#include "ss_dev_sample_link.h"
#include "ss_dev_vertical.h"
#include "ss_usb_samples.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks, groups;
#define CHECK(c) do { ++checks; if (!(c)) { \
 fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#c);exit(EXIT_FAILURE); } } while (0)

static ss_usb_samples_t usb;
static ss_dev_sample_link_t link;
static ss_dev_voice_t voice;
static int16_t fixture[64];
static int32_t output[4096];

static ss_bridge_event_t note(uint64_t id, uint8_t pitch)
{
    ss_bridge_event_t e = {0};
    e.epoch = 1; e.note_id = id; e.layer_id = SS_BRIDGE_LEAD;
    e.kind = SS_BRIDGE_ON; e.origin = SS_BRIDGE_MANUAL;
    e.pitch_midi = pitch; e.velocity = 127;
    return e;
}

static void fresh(void)
{
    CHECK(ss_usb_samples_init(&usb) == SS_USB_SAMPLES_OK);
    CHECK(ss_dev_sample_link_init(&link, &usb.store, 44100) == SS_DEV_SAMPLE_OK);
    CHECK(ss_dev_voice_init(&voice, 44100) == SS_DEV_VOICE_OK);
}

static void install(int16_t level, int loop, int16_t cents, uint32_t rate)
{
    ss_sample_store_manifest_t manifest = {0};
    uint64_t generation;
    uint32_t crc;
    for (unsigned i = 0; i < 64; ++i) fixture[i] = level;
    manifest.asset_id[0] = (uint8_t)level;
    manifest.format = SS_STORE_FORMAT_PCM16_MONO;
    manifest.root_midi = 60;
    manifest.root_cents = cents;
    manifest.loop_mode = (uint8_t)loop;
    manifest.loop_end = loop ? 64 : 0;
    manifest.name_len = 1; manifest.name[0] = 'X';
    CHECK(ss_sample_store_generation(&usb.store, &generation) == SS_STORE_OK);
    CHECK(ss_sample_store_crc_pcm16(fixture, 64, &crc) == SS_STORE_OK);
    CHECK(ss_sample_store_begin_manifest(&usb.store, generation, 64, rate, crc,
                                        &manifest) == SS_STORE_OK);
    CHECK(ss_sample_store_write(&usb.store, 0, fixture, 64, crc) == SS_STORE_OK);
    CHECK(ss_sample_store_verify(&usb.store) == SS_STORE_OK);
    CHECK(ss_sample_store_commit(&usb.store) == SS_STORE_OK);
}

static void block(uint32_t frames)
{
    CHECK(ss_dev_sample_link_audio_begin(&link, &voice) == SS_DEV_SAMPLE_OK);
    CHECK(ss_dev_voice_render(&voice, output, frames, 4096) == SS_DEV_VOICE_OK);
    CHECK(ss_dev_sample_link_audio_end(&link, &voice) == SS_DEV_SAMPLE_OK);
}

static unsigned leases(void)
{
    unsigned result = 0;
    for (unsigned i = 0; i < SS_STORE_READER_LIMIT; ++i)
        result += usb.store.leases[i].id != 0;
    return result;
}

static void cold_link_keeps_demo_and_queries_are_cheap(void)
{
    ss_dev_sample_link_t cold = {0};
    ss_bridge_event_t e = note(1, 60);
    fresh();
    CHECK(ss_dev_sample_link_global() != NULL);
    CHECK(ss_dev_sample_link_audio_begin(&cold, &voice) == SS_DEV_SAMPLE_IGNORED);
    CHECK(ss_dev_sample_link_audio_end(&cold, &voice) == SS_DEV_SAMPLE_IGNORED);
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_EMPTY);
    CHECK(ss_dev_voice_event(&voice, &e) == SS_DEV_VOICE_OK);
    CHECK(voice.voice.cursor.source.frame_count == 128);
    CHECK(ss_dev_voice_sample_refs(&voice) == 0);
    block(256);
    CHECK(link.request_token == 0 && link.ack_token == 0 && leases() == 0);
}

static void publishes_manifest_and_changes_only_at_block_start(void)
{
    ss_bridge_event_t e = note(1, 60);
    ss_sample_pitch_t pitch = {1,60,60,25,0,0};
    uint64_t expected;
    fresh(); install(16384, 1, 25, 22050);
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_OK);
    CHECK(leases() == 1 && link.request_token != 0 && link.ack_token == 0);
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_IGNORED);
    CHECK(leases() == 1);
    CHECK(ss_dev_voice_event(&voice, &e) == SS_DEV_VOICE_OK);
    CHECK(voice.voice.cursor.source.frame_count == 128); /* todavía demo */
    CHECK(ss_dev_voice_all_off(&voice, 1) == SS_DEV_VOICE_OK);
    block(0);
    CHECK(link.ack_token == link.request_token && link.refs_mask == 1);
    CHECK(ss_dev_voice_event(&voice, &e) == SS_DEV_VOICE_OK);
    CHECK(voice.voice.cursor.source.data == usb.pcm[0]);
    CHECK(voice.voice.cursor.source.sample_rate_hz == 22050);
    CHECK(ss_sample_step(22050, 44100, &pitch, &expected) == SS_AUDIO_OK);
    CHECK(voice.voice.cursor.step_q32 == expected);
    CHECK(voice.voice.config.loop.enabled && voice.voice.config.loop.end_frame == 64);
    block(512);
    CHECK(output[1022] > 0 && output[1022] <= SS_DEV_VOICE_BUS_LIMIT);
}

static void replacement_retains_sustain_release_and_pins_until_ack(void)
{
    ss_bridge_event_t a = note(1, 60), ending;
    uint32_t first_token;
    fresh(); install(16384, 1, 0, 44100);
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_OK);
    block(0);
    CHECK(ss_dev_voice_event(&voice, &a) == SS_DEV_VOICE_OK);
    block(256);
    first_token = link.request_token;
    install(-8192, 1, -20, 44100);
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_OK);
    CHECK(link.request_token != first_token && leases() == 2);
    CHECK(ss_dev_sample_link_reclaim(&link) == SS_DEV_SAMPLE_IGNORED);
    CHECK(leases() == 2);
    block(256);
    CHECK(voice.voice.cursor.source.data == usb.pcm[0] && output[510] > 0);
    CHECK(link.refs_mask == 3 && link.ack_token == link.request_token);
    CHECK(ss_dev_sample_link_reclaim(&link) == SS_DEV_SAMPLE_IGNORED);
    CHECK(ss_sample_store_begin(&usb.store, 2, 64, 44100, 0) == SS_STORE_BUSY);
    CHECK(usb.persist.records[0].committed != 0);
    ending = a; ending.kind = SS_BRIDGE_OFF;
    CHECK(ss_dev_voice_event(&voice, &ending) == SS_DEV_VOICE_OK);
    block(1322);
    CHECK(voice.voice.cursor.active && voice.voice.cursor.source.data == usb.pcm[0]);
    CHECK(ss_dev_sample_link_reclaim(&link) == SS_DEV_SAMPLE_IGNORED);
    block(1);
    CHECK(!voice.voice.cursor.active && link.refs_mask == 2);
    CHECK(ss_dev_sample_link_reclaim(&link) == SS_DEV_SAMPLE_OK && leases() == 1);
    a = note(2, 60);
    CHECK(ss_dev_voice_event(&voice, &a) == SS_DEV_VOICE_OK);
    block(256);
    CHECK(voice.voice.cursor.source.data == usb.pcm[1] && output[510] < 0);
    install(4096, 1, 0, 44100);
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_OK);
}

static void stolen_natural_error_and_panic_retire_only_old_bank(void)
{
    for (unsigned path = 0; path < 4; ++path) {
        ss_bridge_event_t a = note(1, 60), b = note(2, 60);
        fresh(); install(16384, path != 0, 0, 44100);
        CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_OK);
        block(0);
        CHECK(ss_dev_voice_event(&voice, &a) == SS_DEV_VOICE_OK);
        block(path == 0 ? 1 : 256);
        install(-8192, 1, 0, 44100);
        CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_OK);
        CHECK(ss_dev_sample_link_audio_begin(&link, &voice) == SS_DEV_SAMPLE_OK);
        if (path == 0) block(128);
        if (path == 1) CHECK(ss_dev_voice_event(&voice, &b) == SS_DEV_VOICE_STOLEN);
        if (path == 2) CHECK(ss_dev_voice_all_off(&voice, 2) == SS_DEV_VOICE_OK);
        if (path == 3) {
            union { uint32_t bits; float f; } nan = {UINT32_C(0x7fc00000)};
            voice.voice.config.gain = nan.f;
            CHECK(ss_dev_voice_render(&voice, output, 16, 4096) == SS_DEV_VOICE_AUDIO_ERROR);
        }
        CHECK(ss_dev_sample_link_audio_end(&link, &voice) == SS_DEV_SAMPLE_OK);
        CHECK(link.refs_mask == 2);
        CHECK(ss_dev_sample_link_reclaim(&link) == SS_DEV_SAMPLE_OK && leases() == 1);
    }
}

static void disconnect_stale_ack_and_pending_selection_are_safe(void)
{
    ss_bridge_event_t a = note(1, 60);
    uint32_t old;
    fresh(); install(16384, 1, 0, 44100);
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_OK);
    block(0); old = link.ack_token;
    CHECK(ss_dev_voice_event(&voice, &a) == SS_DEV_VOICE_OK);
    block(256);
    install(-8192, 1, 0, 44100);
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_OK);
    link.ack_token = old; link.refs_mask = 0; /* snapshot obsoleto no libera A */
    CHECK(ss_dev_sample_link_reclaim(&link) == SS_DEV_SAMPLE_IGNORED && leases() == 2);
    CHECK(ss_usb_samples_disconnect(&usb) == SS_USB_SAMPLES_OK);
    block(256);
    CHECK(output[510] > 0 && link.refs_mask == 3 && leases() == 2);
    CHECK(ss_dev_voice_all_off(&voice, 1) == SS_DEV_VOICE_OK);
    block(0);
    CHECK(ss_dev_sample_link_reclaim(&link) == SS_DEV_SAMPLE_OK);
    CHECK(ss_dev_voice_event(&voice, &(ss_bridge_event_t){
        .epoch=1,.note_id=2,.layer_id=SS_BRIDGE_LEAD,.kind=SS_BRIDGE_ON,
        .origin=SS_BRIDGE_MANUAL,.pitch_midi=60,.velocity=127}) == SS_DEV_VOICE_OK);
    block(256); CHECK(output[510] < 0);
    fresh(); install(16384, 1, 0, 44100);
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_OK);
    install(-8192, 1, 0, 44100);
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_OK);
    CHECK(leases() == 2 && link.ack_token == 0);
    block(0);
    CHECK(ss_dev_sample_link_reclaim(&link) == SS_DEV_SAMPLE_OK && leases() == 1);
}

static void invalid_metadata_pitch_and_tokens_preserve_selection(void)
{
    ss_bridge_event_t a = note(1, 60), extreme = note(2, 127);
    uint32_t token;
    fresh(); install(16384, 1, 0, 44100);
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_OK);
    block(0); token = link.request_token;
    CHECK(ss_dev_voice_event(&voice, &a) == SS_DEV_VOICE_OK);
    block(256);
    CHECK(ss_dev_voice_event(&voice, &extreme) == SS_DEV_VOICE_RANGE);
    CHECK(voice.note_id == 1 && voice.voice.cursor.source.data == usb.pcm[0]);
    install(-8192, 1, 0, 44100);
    usb.persist.records[1].manifest.root_midi = 255;
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_STORE_ERROR);
    CHECK(link.last_store_result == SS_STORE_CORRUPT && link.request_token == token);
    CHECK(leases() == 1);
    CHECK(ss_dev_sample_link_publish(NULL) == SS_DEV_SAMPLE_INVALID);
    CHECK(ss_dev_sample_link_reclaim(NULL) == SS_DEV_SAMPLE_INVALID);
    CHECK(ss_dev_sample_link_init(NULL, &usb.store, 44100) == SS_DEV_SAMPLE_INVALID);
}

static void lease_exhaustion_and_token_limit_are_retryable(void)
{
    ss_sample_store_reader_t readers[SS_STORE_READER_LIMIT];
    fresh(); install(16384, 1, 0, 44100);
    for (unsigned i = 0; i < SS_STORE_READER_LIMIT; ++i)
        CHECK(ss_sample_store_acquire(&usb.store, &readers[i]) == SS_STORE_OK);
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_STORE_ERROR);
    CHECK(link.last_store_result == SS_STORE_BUSY && link.request_token == 0);
    CHECK(ss_sample_store_release(&usb.store, &readers[0]) == SS_STORE_OK);
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_OK);
    CHECK(link.request_token == 1);
    for (unsigned i = 1; i < SS_STORE_READER_LIMIT; ++i)
        CHECK(ss_sample_store_release(&usb.store, &readers[i]) == SS_STORE_OK);
    block(0);
    install(-8192, 1, 0, 44100);
    link.last_token = UINT32_MAX; /* agotamiento sin reutilizar tokens antiguos */
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_OVERFLOW);
    CHECK(link.request_token == 1 && leases() == 1);
    link.last_token = 1;
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_OK);
}

static void accepted_source_rates_still_enforce_per_note_step(void)
{
    ss_bridge_event_t e = note(1, 60);
    fresh(); install(16384, 1, 0, 192000);
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_OK);
    block(0);
    CHECK(ss_dev_voice_event(&voice, &e) == SS_DEV_VOICE_RANGE);
    CHECK(!voice.voice.cursor.active);
    e.pitch_midi = 48;
    CHECK(ss_dev_voice_event(&voice, &e) == SS_DEV_VOICE_OK);
    CHECK(voice.voice.cursor.source.sample_rate_hz == 192000);
    block(256);
    CHECK(output[510] > 0 && leases() == 1);
}

static void vertical_adopts_at_block_boundary_and_keeps_panic(void)
{
    ss_dev_vertical_t dev;
    ss_dev_sample_link_t cold = {0};
    fresh();
    CHECK(ss_dev_vertical_init(&dev, 44100));
    CHECK(ss_dev_vertical_attach_samples(&dev, &cold));
    ss_dev_vertical_render(&dev, output, 256, 4096, 0, 0);
    CHECK(dev.ready);
    CHECK(!ss_dev_vertical_attach_samples(&dev, &link));
    CHECK(ss_dev_vertical_init(&dev, 44100));
    CHECK(ss_dev_vertical_attach_samples(&dev, &link));
    install(16384, 1, 0, 44100);
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_OK);
    ss_dev_vertical_render(&dev, output, 256, 4096, 1, 0);
    CHECK(dev.voice.voice.cursor.source.data == usb.pcm[0] && output[510] > 0);
    install(-8192, 1, 0, 44100);
    CHECK(ss_dev_sample_link_publish(&link) == SS_DEV_SAMPLE_OK);
    ss_dev_vertical_render(&dev, output, 256, 4096, 1, 0);
    CHECK(dev.voice.voice.cursor.source.data == usb.pcm[0] && output[510] > 0);
    ss_dev_vertical_render(&dev, output, 256, 4096, 1, 1);
    CHECK(!dev.voice.voice.cursor.active && link.refs_mask == 2);
    CHECK(ss_dev_sample_link_reclaim(&link) == SS_DEV_SAMPLE_OK);
    ss_dev_vertical_render(&dev, output, 256, 4096, 0, 1);
    ss_dev_vertical_render(&dev, output, 256, 4096, 1, 1);
    CHECK(dev.voice.voice.cursor.source.data == usb.pcm[1] && output[510] < 0);
}

static void run(const char *name, void (*test)(void))
{ ++groups; test(); printf("PASS %s\n", name); }

int main(void)
{
    run("cold_link_demo", cold_link_keeps_demo_and_queries_are_cheap);
    run("manifest_boundary", publishes_manifest_and_changes_only_at_block_start);
    run("sustain_release_bank_pinning", replacement_retains_sustain_release_and_pins_until_ack);
    run("retire_paths", stolen_natural_error_and_panic_retire_only_old_bank);
    run("disconnect_stale_ack_pending", disconnect_stale_ack_and_pending_selection_are_safe);
    run("invalid_preserves_selection", invalid_metadata_pitch_and_tokens_preserve_selection);
    run("lease_token_limits", lease_exhaustion_and_token_limit_are_retryable);
    run("source_rate_step_limits", accepted_source_rates_still_enforce_per_note_step);
    run("vertical_boundary_panic", vertical_adopts_at_block_boundary_and_keeps_panic);
    printf("dev_sample_link: groups=%u checks=%u failures=0\n", groups, checks);
    printf("host state bytes: link=%zu voice=%zu descriptor=%zu\n",
           sizeof link, sizeof voice, sizeof(ss_dev_sample_desc_t));
    return 0;
}
