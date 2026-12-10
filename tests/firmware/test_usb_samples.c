/* SPDX-License-Identifier: GPL-3.0-only */
/* Pruebas del endpoint RAM; no incluyen HAL/USB real ni escriben flash.
 * cc -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -Ifirmware
 *   -Isrc/platform -Isrc/storage -Isrc/transfer firmware/ss_usb_samples.c
 *   src/storage/ss_sample_store.c src/transfer/ss_sample_transfer.c
 *   tests/firmware/test_usb_samples.c -o /tmp/test_usb_samples
 */
#include "ss_usb_samples.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks, groups;
#define CHECK(x) do { ++checks; if (!(x)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); \
    exit(EXIT_FAILURE); } } while (0)

static ss_usb_samples_t ctx;
static uint8_t request[SS_XFER_MAX_FRAME], response[SS_XFER_MAX_RESPONSE];
static size_t request_bytes, response_bytes;
static int16_t fixture[SS_USB_SAMPLES_MAX_FRAMES];

static uint16_t get16(const uint8_t *p)
{ return (uint16_t)((uint16_t)p[0] | (uint16_t)p[1] << 8); }
static uint32_t get32(const uint8_t *p)
{ return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t get64(const uint8_t *p)
{ return (uint64_t)get32(p) | (uint64_t)get32(p + 4) << 32; }
static void put16(uint8_t *p, uint16_t v)
{ p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v)
{ for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8 * i)); }
static void put64(uint8_t *p, uint64_t v)
{ put32(p, (uint32_t)v); put32(p + 4, (uint32_t)(v >> 32)); }

static void fresh(void)
{
    CHECK(ss_usb_samples_init(&ctx) == SS_USB_SAMPLES_OK);
    CHECK(sizeof ctx <= SS_USB_SAMPLES_MAX_STATE_BYTES);
    for (unsigned i = 0; i < SS_USB_SAMPLES_MAX_FRAMES; ++i)
        fixture[i] = (int16_t)((int)(i % 251u) * 200 - 25000);
}

static void make_frame(uint8_t type, uint32_t session, uint32_t seq,
                       const uint8_t *payload, uint16_t n)
{
    CHECK(ss_xfer_encode_frame(type, session, seq, payload, n,
          request, sizeof request, &request_bytes) == SS_XFER_OK);
}

/* Drena en fragmentos de 7 B: la respuesta debe permanecer intacta hasta que
 * la plataforma confirme cada prefijo, sin pérdida ni duplicación. */
static void drain(void)
{
    size_t n;
    const uint8_t *p;
    response_bytes = 0;
    while ((p = ss_usb_samples_tx_peek(&ctx, &n)) != NULL) {
        size_t k = n < 7u ? n : 7u;
        CHECK(n > 0 && response_bytes + k <= sizeof response);
        memcpy(response + response_bytes, p, k);
        response_bytes += k;
        CHECK(ss_usb_samples_tx_consume(&ctx, k) == SS_USB_SAMPLES_OK);
    }
    CHECK(n == 0);
    CHECK(response_bytes >= 20u);
    CHECK(response_bytes == 20u + get16(response + 12));
    CHECK(ss_xfer_crc32(response, response_bytes - 4) ==
          get32(response + response_bytes - 4));
}

static void feed_fragments(size_t fragment)
{
    size_t offset = 0;
    while (offset < request_bytes) {
        size_t n = request_bytes - offset, used = SIZE_MAX;
        if (n > fragment) n = fragment;
        CHECK(ss_usb_samples_rx_push(&ctx, request + offset, n, &used) ==
              SS_USB_SAMPLES_OK);
        CHECK(used == n);
        offset += used;
    }
    drain();
}

static void check_reply(uint8_t type, uint8_t code, uint32_t session,
                        uint32_t seq)
{
    CHECK(response[0] == 1 && response[1] == 0);
    CHECK(response[2] == type && response[17] == code);
    CHECK(get32(response + 4) == session && get32(response + 8) == seq);
}

static uint32_t pcm_crc(unsigned n)
{
    uint32_t crc = 0;
    CHECK(ss_sample_store_crc_pcm16(fixture, n, &crc) == SS_STORE_OK);
    return crc;
}

static void begin(uint32_t session, uint64_t generation, unsigned frames)
{
    uint8_t payload[SS_XFER_BEGIN_FIXED_BYTES + 3u] = {0};
    payload[0] = 0x17;
    put64(payload + 16, generation);
    put64(payload + 24, frames);
    put64(payload + 40, frames);
    put32(payload + 48, 44100);
    put32(payload + 52, pcm_crc(frames));
    put16(payload + 56, 7);
    payload[58] = SS_XFER_FORMAT_PCM16_MONO;
    payload[60] = 1; payload[61] = 69; payload[62] = 3;
    memcpy(payload + SS_XFER_BEGIN_FIXED_BYTES, "USB", 3);
    make_frame(SS_XFER_BEGIN, session, 0, payload, sizeof payload);
    feed_fragments(1);
    check_reply(SS_XFER_ACK, SS_XFER_CODE_OK, session, 0);
}

static void make_chunk(uint32_t session, uint32_t seq, unsigned offset,
                       unsigned frames)
{
    uint8_t payload[SS_XFER_MAX_PAYLOAD] = {0};
    put64(payload, offset);
    put16(payload + 8, (uint16_t)frames);
    for (unsigned i = 0; i < frames; ++i)
        put16(payload + SS_XFER_CHUNK_FIXED_BYTES + 2u * i,
              (uint16_t)fixture[offset + i]);
    put32(payload + 12, ss_xfer_crc32(payload + SS_XFER_CHUNK_FIXED_BYTES,
                                    2u * frames));
    make_frame(SS_XFER_CHUNK, session, seq, payload,
               (uint16_t)(SS_XFER_CHUNK_FIXED_BYTES + 2u * frames));
}

static void finish(uint32_t session, uint32_t seq, unsigned frames)
{
    uint8_t payload[SS_XFER_FINISH_BYTES] = {0};
    put64(payload, frames); put32(payload + 8, pcm_crc(frames));
    make_frame(SS_XFER_FINISH, session, seq, payload, sizeof payload);
    feed_fragments(11);
    check_reply(SS_XFER_ACK, SS_XFER_CODE_OK, session, seq);
}

static void publish(uint32_t session, uint64_t previous, unsigned frames)
{
    uint32_t seq = 1;
    begin(session, previous, frames);
    for (unsigned off = 0; off < frames; off += SS_XFER_MAX_CHUNK_FRAMES) {
        unsigned n = frames - off;
        if (n > SS_XFER_MAX_CHUNK_FRAMES) n = SS_XFER_MAX_CHUNK_FRAMES;
        make_chunk(session, seq, off, n);
        feed_fragments(63);
        check_reply(SS_XFER_ACK, SS_XFER_CODE_OK, session, seq);
        ++seq;
    }
    finish(session, seq, frames);
}

static void check_active(uint64_t generation, unsigned frames)
{
    ss_sample_store_asset_t asset;
    ss_sample_store_reader_t reader;
    ss_sample_store_view_t view;
    CHECK(ss_sample_store_active_asset(&ctx.store, &asset) == SS_STORE_OK);
    CHECK(asset.generation == generation && asset.frame_count == frames);
    CHECK(asset.payload_crc32 == pcm_crc(frames));
    CHECK(asset.manifest.root_midi == 69 && asset.manifest.root_cents == 7);
    CHECK(asset.manifest.loop_start == 0 && asset.manifest.loop_end == frames);
    CHECK(asset.manifest.asset_id[0] == 0x17 && asset.manifest.name_len == 3);
    CHECK(memcmp(asset.manifest.name, "USB", 3) == 0);
    CHECK(ss_sample_store_acquire(&ctx.store, &reader) == SS_STORE_OK);
    CHECK(ss_sample_store_view(&ctx.store, &reader, &view) == SS_STORE_OK);
    CHECK(memcmp(view.pcm, fixture, frames * sizeof fixture[0]) == 0);
    CHECK(ss_sample_store_release(&ctx.store, &reader) == SS_STORE_OK);
}

static void queries_and_fragmentation(void)
{
    size_t n = 7;
    fresh();
    CHECK(ss_usb_samples_tx_peek(&ctx, &n) == NULL && n == 0);
    for (size_t split = 0; split <= 20; ++split) {
        size_t used = SIZE_MAX;
        make_frame(SS_XFER_HELLO, 123, 4, NULL, 0);
        CHECK(ss_usb_samples_rx_push(&ctx, request, split, &used) == SS_USB_SAMPLES_OK);
        CHECK(used == split);
        if (split < 20) {
            CHECK(ss_usb_samples_tx_peek(&ctx, &n) == NULL && n == 0);
            CHECK(ss_usb_samples_rx_push(&ctx, request + split, 20 - split, &used) == SS_USB_SAMPLES_OK);
            CHECK(used == 20 - split);
        }
        drain();
        CHECK(response[2] == SS_XFER_CAPS && response_bytes == 52);
        CHECK(get32(response + 4) == 123 && get32(response + 8) == 4);
        CHECK(response[18] == 1 && response[19] == 32);
        CHECK(get16(response + 20) == SS_XFER_MAX_CHUNK_FRAMES);
        CHECK(get32(response + 24) == 8000 && get32(response + 28) == 192000);
        CHECK(get64(response + 32) == SS_USB_SAMPLES_MAX_FRAMES);
    }
    make_frame(SS_XFER_STATUS, 9, 17, NULL, 0);
    feed_fragments(1);
    CHECK(response[2] == SS_XFER_STATUS_REPLY && response_bytes == 60);
    CHECK(response[16] == SS_XFER_STATE_IDLE && get64(response + 48) == 0);
}

static void backpressure_and_coalesced_frames(void)
{
    uint8_t both[40];
    const uint8_t *p;
    size_t used, n;
    fresh();
    make_frame(SS_XFER_HELLO, 1, 0, NULL, 0); memcpy(both, request, 20);
    make_frame(SS_XFER_STATUS, 1, 1, NULL, 0); memcpy(both + 20, request, 20);
    CHECK(ss_usb_samples_rx_push(&ctx, both, sizeof both, &used) == SS_USB_SAMPLES_OK);
    CHECK(used == 20);
    p = ss_usb_samples_tx_peek(&ctx, &n);
    CHECK(p != NULL && n == 52);
    memcpy(response, p, n);
    CHECK(ss_usb_samples_rx_push(&ctx, both + 20, 20, &used) == SS_USB_SAMPLES_BLOCKED);
    CHECK(used == 0 && memcmp(response, p, n) == 0);
    CHECK(ss_usb_samples_tx_consume(&ctx, n + 1) == SS_USB_SAMPLES_INVALID);
    CHECK(ss_usb_samples_tx_peek(&ctx, &used) == p && used == n);
    drain();
    CHECK(ss_usb_samples_rx_push(&ctx, both + 20, 20, &used) == SS_USB_SAMPLES_OK);
    CHECK(used == 20);
    drain(); CHECK(response[2] == SS_XFER_STATUS_REPLY);
}

static void full_bank_and_duplicate_finish(void)
{
    fresh();
    publish(71, 0, SS_USB_SAMPLES_MAX_FRAMES);
    check_active(1, SS_USB_SAMPLES_MAX_FRAMES);
    /* request conserva el FINISH anterior: un reintento no publica dos veces. */
    feed_fragments(64);
    check_reply(SS_XFER_ACK, SS_XFER_CODE_DUPLICATE, 71,
                1 + SS_USB_SAMPLES_MAX_FRAMES / SS_XFER_MAX_CHUNK_FRAMES);
    check_active(1, SS_USB_SAMPLES_MAX_FRAMES);
}

static void duplicate_chunk_and_cancel(void)
{
    fresh(); publish(12, 0, 16);
    begin(13, 1, 32);
    make_chunk(13, 1, 0, 16); feed_fragments(8);
    feed_fragments(1);
    check_reply(SS_XFER_ACK, SS_XFER_CODE_DUPLICATE, 13, 1);
    make_frame(SS_XFER_CANCEL, 13, 2, NULL, 0); feed_fragments(1);
    check_reply(SS_XFER_ACK, SS_XFER_CODE_OK, 13, 2);
    CHECK(ctx.rx.last_code == SS_XFER_CODE_CANCELLED);
    CHECK(ctx.rx.state == SS_XFER_STATE_IDLE && ctx.rx.session == 0);
    check_active(1, 16);
}

static void crc_error_preserves_active(void)
{
    fresh(); publish(1, 0, 16); begin(2, 1, 32);
    make_chunk(2, 1, 0, 32); request[request_bytes - 1] ^= 0x80;
    feed_fragments(64);
    check_reply(SS_XFER_NAK, SS_XFER_CODE_FRAME, 0, 0);
    CHECK(ctx.rx.written_frames == 0);
    CHECK(ss_usb_samples_disconnect(&ctx) == SS_USB_SAMPLES_OK);
    check_active(1, 16);
}

static void advertised_limit_is_enforced(void)
{
    uint8_t payload[SS_XFER_BEGIN_FIXED_BYTES + 3u] = {0};
    fresh(); publish(40, 0, 16);
    payload[0] = 0x17;
    put64(payload + 16, 1);
    put64(payload + 24, (uint64_t)SS_USB_SAMPLES_MAX_FRAMES + 1u);
    put32(payload + 48, 44100);
    payload[58] = SS_XFER_FORMAT_PCM16_MONO;
    payload[61] = 69; payload[62] = 3;
    memcpy(payload + SS_XFER_BEGIN_FIXED_BYTES, "USB", 3);
    make_frame(SS_XFER_BEGIN, 41, 0, payload, sizeof payload);
    feed_fragments(16);
    check_reply(SS_XFER_NAK, SS_XFER_CODE_LIMIT, 41, 0);
    CHECK(ctx.rx.state == SS_XFER_STATE_IDLE);
    check_active(1, 16);
}

static void malformed_stream_is_bounded(void)
{
    uint8_t noise[96];
    uint32_t rng = 0x1234abcdu;
    size_t used, n;
    fresh();
    for (unsigned round = 0; round < 2000; ++round) {
        size_t count = 1u + round % sizeof noise;
        for (size_t i = 0; i < count; ++i) {
            rng = rng * 1664525u + 1013904223u;
            noise[i] = (uint8_t)(rng >> 24);
        }
        ss_usb_samples_result_t result = ss_usb_samples_rx_push(&ctx, noise, count, &used);
        CHECK(result == SS_USB_SAMPLES_OK || result == SS_USB_SAMPLES_FAULT);
        CHECK(used <= count && ctx.rx_bytes <= SS_XFER_MAX_FRAME);
        const uint8_t *tx = ss_usb_samples_tx_peek(&ctx, &n);
        CHECK(n <= SS_XFER_MAX_RESPONSE && (tx != NULL || n == 0));
        CHECK(ss_usb_samples_disconnect(&ctx) == SS_USB_SAMPLES_OK);
    }
    /* El enlace se recupera por disconnect, no por interpretar ruido como
     * otro framing: la consulta posterior sigue íntegra. */
    make_frame(SS_XFER_STATUS, 999, 2, NULL, 0); feed_fragments(1);
    CHECK(response[2] == SS_XFER_STATUS_REPLY && get64(response + 48) == 0);
}

static void disconnect_preserves_commit_and_lease(void)
{
    ss_sample_store_reader_t reader;
    ss_sample_store_view_t before, after;
    size_t used, n;
    fresh(); publish(17, 0, 16);
    CHECK(ss_sample_store_acquire(&ctx.store, &reader) == SS_STORE_OK);
    CHECK(ss_sample_store_view(&ctx.store, &reader, &before) == SS_STORE_OK);
    begin(18, 1, 32); make_chunk(18, 1, 0, 32);
    CHECK(ss_usb_samples_rx_push(&ctx, request, request_bytes - 1, &used) == SS_USB_SAMPLES_OK);
    CHECK(used == request_bytes - 1);
    CHECK(ss_usb_samples_disconnect(&ctx) == SS_USB_SAMPLES_OK);
    CHECK(ss_usb_samples_tx_peek(&ctx, &n) == NULL && n == 0);
    CHECK(ctx.rx.state == SS_XFER_STATE_IDLE && ctx.rx.session == 0);
    CHECK(ctx.rx.has_committed == 0);
    CHECK(ss_sample_store_view(&ctx.store, &reader, &after) == SS_STORE_OK);
    CHECK(after.pcm == before.pcm && after.generation == 1);
    CHECK(ss_sample_store_release(&ctx.store, &reader) == SS_STORE_OK);
    make_frame(SS_XFER_STATUS, 18, 0, NULL, 0); feed_fragments(3);
    CHECK(response[2] == SS_XFER_STATUS_REPLY && get64(response + 48) == 1);
    /* Reutilizar session tras reconnect no confunde el FINISH de otra carga. */
    publish(17, 1, 32); check_active(2, 32);
}

static void disconnect_drops_pending_reply(void)
{
    size_t used, n;
    fresh(); make_frame(SS_XFER_HELLO, 1, 0, NULL, 0);
    CHECK(ss_usb_samples_rx_push(&ctx, request, request_bytes, &used) == SS_USB_SAMPLES_OK);
    CHECK(ss_usb_samples_tx_peek(&ctx, &n) != NULL);
    CHECK(ss_usb_samples_disconnect(&ctx) == SS_USB_SAMPLES_OK);
    CHECK(ss_usb_samples_tx_peek(&ctx, &n) == NULL && n == 0);
    make_frame(SS_XFER_STATUS, 55, 2, NULL, 0); feed_fragments(64);
    CHECK(response[2] == SS_XFER_STATUS_REPLY && get32(response + 4) == 55);
}

static void timeout_and_oversized_header(void)
{
    size_t used, n;
    uint8_t bad[32] = {0};
    fresh(); publish(7, 0, 16); begin(8, 1, 32);
    CHECK(ss_usb_samples_tick(&ctx, SS_USB_SAMPLES_TIMEOUT_MS - 1) == SS_USB_SAMPLES_OK);
    CHECK(ss_usb_samples_tick(&ctx, 1) == SS_USB_SAMPLES_EVENT);
    CHECK(ctx.rx.last_code == SS_XFER_CODE_TIMEOUT);
    check_active(1, 16);
    make_frame(SS_XFER_STATUS, 9, 0, NULL, 0);
    CHECK(ss_usb_samples_rx_push(&ctx, request, 5, &used) == SS_USB_SAMPLES_OK);
    CHECK(ss_usb_samples_tick(&ctx, UINT32_MAX) == SS_USB_SAMPLES_FAULT);
    CHECK(ss_usb_samples_tx_peek(&ctx, &n) == NULL && n == 0);
    CHECK(ss_usb_samples_rx_push(&ctx, request + 5, 15, &used) == SS_USB_SAMPLES_FAULT && used == 0);
    CHECK(ss_usb_samples_disconnect(&ctx) == SS_USB_SAMPLES_OK);
    bad[12] = 0xff; bad[13] = 0xff;
    CHECK(ss_usb_samples_rx_push(&ctx, bad, sizeof bad, &used) == SS_USB_SAMPLES_FAULT);
    CHECK(used == SS_XFER_HEADER_BYTES);
    CHECK(ss_usb_samples_disconnect(&ctx) == SS_USB_SAMPLES_OK);
    check_active(1, 16);
    make_frame(SS_XFER_HELLO, 31, 0, NULL, 0); feed_fragments(1);
    CHECK(response[2] == SS_XFER_CAPS);
}

static void invalid_arguments(void)
{
    size_t used = 99, n = 99;
    fresh();
    CHECK(ss_usb_samples_init(NULL) == SS_USB_SAMPLES_INVALID);
    CHECK(ss_usb_samples_rx_push(NULL, NULL, 0, &used) == SS_USB_SAMPLES_INVALID && used == 0);
    CHECK(ss_usb_samples_rx_push(&ctx, NULL, 1, &used) == SS_USB_SAMPLES_INVALID && used == 0);
    CHECK(ss_usb_samples_rx_push(&ctx, NULL, 0, NULL) == SS_USB_SAMPLES_INVALID);
    CHECK(ss_usb_samples_rx_push(&ctx, NULL, 0, &used) == SS_USB_SAMPLES_OK && used == 0);
    CHECK(ss_usb_samples_tx_peek(NULL, &n) == NULL && n == 0);
    CHECK(ss_usb_samples_tx_peek(&ctx, NULL) == NULL);
    CHECK(ss_usb_samples_tx_consume(&ctx, 1) == SS_USB_SAMPLES_INVALID);
    CHECK(ss_usb_samples_tick(NULL, 1) == SS_USB_SAMPLES_INVALID);
    CHECK(ss_usb_samples_disconnect(NULL) == SS_USB_SAMPLES_INVALID);
}

static void run(const char *name, void (*fn)(void))
{ ++groups; fn(); printf("PASS %s\n", name); }

int main(void)
{
    run("queries_and_fragmentation", queries_and_fragmentation);
    run("backpressure_and_coalesced_frames", backpressure_and_coalesced_frames);
    run("full_bank_and_duplicate_finish", full_bank_and_duplicate_finish);
    run("duplicate_chunk_and_cancel", duplicate_chunk_and_cancel);
    run("crc_error_preserves_active", crc_error_preserves_active);
    run("advertised_limit_is_enforced", advertised_limit_is_enforced);
    run("malformed_stream_is_bounded", malformed_stream_is_bounded);
    run("disconnect_preserves_commit_and_lease", disconnect_preserves_commit_and_lease);
    run("disconnect_drops_pending_reply", disconnect_drops_pending_reply);
    run("timeout_and_oversized_header", timeout_and_oversized_header);
    run("invalid_arguments", invalid_arguments);
    printf("usb_samples: groups=%u checks=%u failures=0 state_bytes=%zu banks_bytes=%zu\n",
           groups, checks, sizeof ctx, sizeof ctx.pcm);
    return 0;
}
