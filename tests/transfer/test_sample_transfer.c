/* SPDX-License-Identifier: GPL-3.0-only */
/* Pruebas host del receptor SSXF v1.0 sobre el almacén simulado.
 * Uso: test_sample_transfer [vectors.txt]        verifica vectores dorados
 *      test_sample_transfer --write vectors.txt  regenera vectores (determinista) */
#include "ss_sample_transfer.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks, failures, groups;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; \
    fprintf(stderr, "FALLA %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define GROUP(name) do { ++groups; (void)(name); } while (0)

#define BANK_FRAMES 6000u
static int16_t bank_a[BANK_FRAMES], bank_b[BANK_FRAMES];

typedef struct {
    ss_sample_store_persist_t persist;
    ss_sample_store_t store;
    ss_sample_transfer_t rx;
    ss_xfer_config_t cfg;
} fixture_t;

typedef struct {
    ss_xfer_result_t result;
    uint8_t type, req, code, state;
    uint32_t session, seq, next_seq;
    uint64_t value;
    uint8_t bytes[SS_XFER_MAX_RESPONSE];
    size_t len;
} resp_t;

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { unsigned i; for (i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8 * i)); }
static void put64(uint8_t *p, uint64_t v) { unsigned i; for (i = 0; i < 8; ++i) p[i] = (uint8_t)(v >> (8 * i)); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t get64(const uint8_t *p) { return (uint64_t)get32(p) | (uint64_t)get32(p + 4) << 32; }

static ss_xfer_config_t default_cfg(void)
{
    ss_xfer_config_t c;
    c.max_frames = 8192;
    c.min_rate_hz = 8000;
    c.max_rate_hz = 48000;
    c.timeout_ticks = 1000;
    c.max_chunk_frames = 256;
    c.retry_limit = 3;
    c.max_name_bytes = 32;
    return c;
}

static void fx_init(fixture_t *fx, const ss_xfer_config_t *cfg)
{
    ss_sample_store_backend_t backend;
    memset(fx, 0, sizeof *fx);
    memset(bank_a, 0, sizeof bank_a);
    memset(bank_b, 0, sizeof bank_b);
    backend.pcm[0] = bank_a;
    backend.pcm[1] = bank_b;
    backend.capacity_frames[0] = BANK_FRAMES;
    backend.capacity_frames[1] = BANK_FRAMES;
    fx->cfg = cfg ? *cfg : default_cfg();
    if (ss_sample_store_mount(&fx->store, &fx->persist, &backend, 1) != SS_STORE_OK) abort();
    if (ss_sample_transfer_init(&fx->rx, &fx->store, &fx->cfg) != SS_XFER_OK) abort();
}

static resp_t feed(fixture_t *fx, const uint8_t *frame, size_t len)
{
    resp_t r;
    memset(&r, 0, sizeof r);
    r.result = ss_sample_transfer_process(&fx->rx, frame, len, r.bytes, sizeof r.bytes, &r.len);
    if (r.result == SS_XFER_OK && r.len >= 20) {
        r.type = r.bytes[2];
        r.session = get32(r.bytes + 4);
        r.seq = get32(r.bytes + 8);
        if (r.type == SS_XFER_ACK || r.type == SS_XFER_NAK) {
            r.req = r.bytes[16];
            r.code = r.bytes[17];
            r.state = r.bytes[18];
            r.next_seq = get32(r.bytes + 20);
            r.value = get64(r.bytes + 24);
        }
    }
    return r;
}

static resp_t send(fixture_t *fx, uint8_t type, uint32_t session, uint32_t seq,
                   const uint8_t *payload, uint16_t len)
{
    uint8_t frame[SS_XFER_MAX_FRAME];
    size_t n;
    if (ss_xfer_encode_frame(type, session, seq, payload, len, frame, sizeof frame, &n) != SS_XFER_OK) abort();
    return feed(fx, frame, n);
}

typedef struct {
    uint8_t asset_id[16];
    uint64_t expected_generation, frame_count, loop_start, loop_end;
    uint32_t rate, crc;
    int16_t root_cents;
    uint8_t format, tonal, loop_mode, root_midi, reserved;
    const char *name;
    int name_len; /* -1: strlen */
} begin_t;

static uint16_t begin_payload(const begin_t *b, uint8_t *p)
{
    size_t n = b->name_len < 0 ? strlen(b->name) : (size_t)b->name_len;
    memcpy(p, b->asset_id, 16);
    put64(p + 16, b->expected_generation);
    put64(p + 24, b->frame_count);
    put64(p + 32, b->loop_start);
    put64(p + 40, b->loop_end);
    put32(p + 48, b->rate);
    put32(p + 52, b->crc);
    put16(p + 56, (uint16_t)b->root_cents);
    p[58] = b->format;
    p[59] = b->tonal;
    p[60] = b->loop_mode;
    p[61] = b->root_midi;
    p[62] = (uint8_t)n;
    p[63] = b->reserved;
    memcpy(p + 64, b->name, n);
    return (uint16_t)(64 + n);
}

static uint32_t pcm_crc(const int16_t *pcm, uint64_t frames)
{
    uint32_t crc;
    if (ss_sample_store_crc_pcm16(pcm, frames, &crc) != SS_STORE_OK) abort();
    return crc;
}

static begin_t make_begin(const int16_t *pcm, uint64_t frames, uint64_t expected)
{
    begin_t b;
    unsigned i;
    memset(&b, 0, sizeof b);
    for (i = 0; i < 16; ++i) b.asset_id[i] = (uint8_t)i;
    b.expected_generation = expected;
    b.frame_count = frames;
    b.rate = 22050;
    b.crc = pcm_crc(pcm, frames);
    b.format = SS_XFER_FORMAT_PCM16_MONO;
    b.root_midi = 69;
    b.name = "Vidala";
    b.name_len = -1;
    return b;
}

static resp_t send_begin(fixture_t *fx, uint32_t session, const begin_t *b)
{
    uint8_t p[64 + 300];
    return send(fx, SS_XFER_BEGIN, session, 0, p, begin_payload(b, p));
}

static uint16_t chunk_payload(uint64_t offset, const int16_t *pcm, uint32_t frames, uint8_t *p, int bad_crc)
{
    uint32_t i;
    put64(p, offset);
    put16(p + 8, (uint16_t)frames);
    put16(p + 10, 0);
    for (i = 0; i < frames; ++i) put16(p + 16 + 2 * i, (uint16_t)pcm[i]);
    put32(p + 12, ss_xfer_crc32(p + 16, 2u * frames) ^ (bad_crc ? 1u : 0u));
    return (uint16_t)(16 + 2 * frames);
}

static resp_t send_chunk(fixture_t *fx, uint32_t session, uint32_t seq, uint64_t offset,
                         const int16_t *pcm, uint32_t frames, int bad_crc)
{
    uint8_t p[SS_XFER_MAX_PAYLOAD];
    return send(fx, SS_XFER_CHUNK, session, seq, p, chunk_payload(offset, pcm + offset, frames, p, bad_crc));
}

static resp_t send_finish(fixture_t *fx, uint32_t session, uint32_t seq, uint64_t frames, uint32_t crc)
{
    uint8_t p[16] = {0};
    put64(p, frames);
    put32(p + 8, crc);
    return send(fx, SS_XFER_FINISH, session, seq, p, sizeof p);
}

/* Sube la muestra completa; devuelve respuesta de FINISH (o la primera falla). */
static resp_t upload(fixture_t *fx, uint32_t session, const int16_t *pcm, uint64_t frames,
                     uint64_t expected, uint32_t chunk)
{
    begin_t b = make_begin(pcm, frames, expected);
    resp_t r = send_begin(fx, session, &b);
    uint64_t off = 0;
    uint32_t seq = 1;
    if (r.type != SS_XFER_ACK) return r;
    while (off < frames) {
        uint32_t n = (uint32_t)(frames - off < chunk ? frames - off : chunk);
        r = send_chunk(fx, session, seq++, off, pcm, n, 0);
        if (r.type != SS_XFER_ACK) return r;
        off += n;
    }
    return send_finish(fx, session, seq, frames, b.crc);
}

static void fill(int16_t *pcm, uint32_t frames, uint32_t salt)
{
    uint32_t i, x = 0x9E3779B9u ^ salt;
    for (i = 0; i < frames; ++i) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        pcm[i] = (int16_t)((int32_t)(x & 0xFFFFu) - 32768);
    }
}

/* Comprueba que la generación activa es gen y su PCM coincide exactamente. */
static int active_is(fixture_t *fx, uint64_t gen, const int16_t *pcm, uint64_t frames)
{
    ss_sample_store_reader_t reader;
    ss_sample_store_view_t view;
    uint64_t g;
    int ok;
    if (ss_sample_store_generation(&fx->store, &g) != SS_STORE_OK || g != gen) return 0;
    if (gen == 0) return 1;
    if (ss_sample_store_acquire(&fx->store, &reader) != SS_STORE_OK) return 0;
    ok = ss_sample_store_view(&fx->store, &reader, &view) == SS_STORE_OK &&
         view.frame_count == frames && view.generation == gen &&
         memcmp(view.pcm, pcm, (size_t)frames * sizeof *pcm) == 0;
    if (ss_sample_store_release(&fx->store, &reader) != SS_STORE_OK) ok = 0;
    return ok;
}

static ss_xfer_status_t status_of(fixture_t *fx)
{
    ss_xfer_status_t s;
    if (ss_sample_transfer_status(&fx->rx, &s) != SS_XFER_OK) abort();
    return s;
}

static int16_t pcm_a[5000], pcm_b[5000], pcm_c[5000];

/* ------------------------------------------------------------ grupos */
static void test_crc_and_encode(void)
{
    uint8_t out[64], payload[8] = {0};
    size_t n = 0;
    GROUP("crc");
    CHECK(ss_xfer_crc32((const uint8_t *)"123456789", 9) == UINT32_C(0xCBF43926));
    CHECK(ss_xfer_encode_frame(SS_XFER_HELLO, 1, 2, NULL, 0, out, sizeof out, &n) == SS_XFER_OK && n == 20);
    CHECK(ss_xfer_encode_frame(SS_XFER_HELLO, 1, 2, payload, 8, out, 27, &n) == SS_XFER_INVALID);
    CHECK(ss_xfer_encode_frame(SS_XFER_HELLO, 1, 2, NULL, 4, out, sizeof out, &n) == SS_XFER_INVALID);
    CHECK(ss_xfer_encode_frame(SS_XFER_HELLO, 1, 2, out + 2, 4, out, sizeof out, &n) == SS_XFER_INVALID);
    CHECK(SS_XFER_MAX_FRAME == 1060u && SS_XFER_MAX_RESPONSE == 60u);
}

static void test_api_guards(void)
{
    fixture_t fx;
    ss_sample_transfer_t rx;
    ss_xfer_config_t c = default_cfg();
    uint8_t in[20] = {0}, out[SS_XFER_MAX_RESPONSE];
    size_t n;
    GROUP("api");
    fx_init(&fx, NULL);
    c.max_chunk_frames = SS_XFER_MAX_CHUNK_FRAMES + 1;
    CHECK(ss_sample_transfer_init(&rx, &fx.store, &c) == SS_XFER_INVALID);
    c = default_cfg(); c.retry_limit = 0;
    CHECK(ss_sample_transfer_init(&rx, &fx.store, &c) == SS_XFER_INVALID);
    c = default_cfg(); c.min_rate_hz = 7999;
    CHECK(ss_sample_transfer_init(&rx, &fx.store, &c) == SS_XFER_INVALID);
    c = default_cfg(); c.max_name_bytes = 33;
    CHECK(ss_sample_transfer_init(&rx, &fx.store, &c) == SS_XFER_INVALID);
    c = default_cfg(); c.timeout_ticks = 0;
    CHECK(ss_sample_transfer_init(&rx, &fx.store, &c) == SS_XFER_INVALID);
    CHECK(ss_sample_transfer_init(&rx, NULL, &fx.cfg) == SS_XFER_INVALID);
    CHECK(ss_sample_transfer_process(&fx.rx, in, sizeof in, out, sizeof out - 1, &n) == SS_XFER_INVALID);
    CHECK(ss_sample_transfer_process(&fx.rx, NULL, 4, out, sizeof out, &n) == SS_XFER_INVALID);
    CHECK(ss_sample_transfer_process(&fx.rx, out, 20, out, sizeof out, &n) == SS_XFER_INVALID);
    memset(&rx, 0, sizeof rx);
    CHECK(ss_sample_transfer_process(&rx, in, sizeof in, out, sizeof out, &n) == SS_XFER_INVALID);
    CHECK(ss_sample_transfer_tick(&rx, 1) == SS_XFER_INVALID);
}

static void test_happy_path(void)
{
    fixture_t fx;
    resp_t r;
    ss_xfer_manifest_t m;
    ss_xfer_status_t s;
    uint64_t g;
    GROUP("happy");
    fx_init(&fx, NULL);
    r = send(&fx, SS_XFER_HELLO, 0, 0, NULL, 0);
    CHECK(r.result == SS_XFER_OK && r.type == SS_XFER_CAPS && r.len == 52);
    CHECK(r.bytes[16] == 1 && r.bytes[17] == 0 && r.bytes[18] == 1 && r.bytes[19] == 32);
    r = upload(&fx, 10, pcm_a, 1000, 0, 256);
    CHECK(r.type == SS_XFER_ACK && r.code == SS_XFER_CODE_OK && r.value == 1 && r.req == SS_XFER_FINISH);
    CHECK(r.session == 10 && r.seq == 5);
    CHECK(active_is(&fx, 1, pcm_a, 1000));
    CHECK(ss_sample_transfer_committed(&fx.rx, &m, &g) == SS_XFER_OK && g == 1 &&
          m.frame_count == 1000 && strcmp(m.name, "Vidala") == 0 && m.root_midi == 69);
    s = status_of(&fx);
    CHECK(s.state == SS_XFER_STATE_IDLE && s.active_generation == 1 && s.last_code == SS_XFER_CODE_OK);
    /* FINISH repetido (ACK perdido): idempotente con la misma generación. */
    r = send_finish(&fx, 10, 5, 1000, pcm_crc(pcm_a, 1000));
    CHECK(r.type == SS_XFER_ACK && r.code == SS_XFER_CODE_DUPLICATE && r.value == 1);
    /* CANCEL tras publicar no finge rollback. */
    r = send(&fx, SS_XFER_CANCEL, 10, 6, NULL, 0);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_ALREADY_COMMITTED && r.value == 1);
    CHECK(active_is(&fx, 1, pcm_a, 1000));
    /* Reutilizar la sesión publicada se rechaza. */
    r = upload(&fx, 10, pcm_b, 500, 1, 256);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_SESSION);
    /* Reemplazo: generación 2, bloque máximo exacto y último bloque corto. */
    r = upload(&fx, 11, pcm_b, 4999, 1, 256);
    CHECK(r.type == SS_XFER_ACK && r.value == 2 && active_is(&fx, 2, pcm_b, 4999));
    /* Muestra de un frame (sin loop). */
    r = upload(&fx, 12, pcm_c, 1, 2, 256);
    CHECK(r.type == SS_XFER_ACK && r.value == 3 && active_is(&fx, 3, pcm_c, 1));
    /* STATUS por cable. */
    r = send(&fx, SS_XFER_STATUS, 99, 7, NULL, 0);
    CHECK(r.type == SS_XFER_STATUS_REPLY && r.len == 60 && get64(r.bytes + 16 + 32) == 3);
}

static void test_bad_crc_retry(void)
{
    fixture_t fx;
    resp_t r;
    uint8_t frame[SS_XFER_MAX_FRAME], p[SS_XFER_MAX_PAYLOAD];
    size_t n;
    begin_t b;
    GROUP("crc-retry");
    fx_init(&fx, NULL);
    b = make_begin(pcm_a, 300, 0);
    r = send_begin(&fx, 7, &b);
    CHECK(r.type == SS_XFER_ACK && r.code == SS_XFER_CODE_OK && r.next_seq == 1);
    r = send_chunk(&fx, 7, 1, 0, pcm_a, 256, 1);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_CHUNK_CRC && r.value == 0);
    CHECK(status_of(&fx).consecutive_failures == 1);
    /* Marco con byte de datos alterado: CRC de marco falla, NAK FRAME sin eco. */
    ss_xfer_encode_frame(SS_XFER_CHUNK, 7, 1, p, chunk_payload(0, pcm_a, 256, p, 0), frame, sizeof frame, &n);
    frame[40] ^= 0x40;
    r = feed(&fx, frame, n);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_FRAME && r.session == 0 && r.seq == 0);
    CHECK(status_of(&fx).consecutive_failures == 2);
    /* Marco truncado. */
    r = feed(&fx, frame, n - 1);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_FRAME);
    r = send_chunk(&fx, 7, 1, 0, pcm_a, 256, 0);
    CHECK(r.type == SS_XFER_ACK && r.value == 256 && status_of(&fx).consecutive_failures == 0);
    r = send_chunk(&fx, 7, 2, 256, pcm_a, 44, 0);
    CHECK(r.type == SS_XFER_ACK && r.value == 300);
    /* FINISH con CRC total distinto del BEGIN: conflicto, no publica. */
    r = send_finish(&fx, 7, 3, 300, b.crc ^ 1);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_CONFLICT);
    r = send_finish(&fx, 7, 3, 300, b.crc);
    CHECK(r.type == SS_XFER_ACK && r.value == 1 && active_is(&fx, 1, pcm_a, 300));
}

static void test_retry_exhaustion(void)
{
    fixture_t fx;
    resp_t r;
    unsigned i;
    GROUP("retries");
    fx_init(&fx, NULL);
    r = upload(&fx, 1, pcm_a, 700, 0, 256);
    CHECK(r.type == SS_XFER_ACK && r.value == 1);
    { begin_t b = make_begin(pcm_b, 700, 1); r = send_begin(&fx, 2, &b); }
    r = send_chunk(&fx, 2, 1, 0, pcm_b, 256, 0);
    CHECK(r.type == SS_XFER_ACK);
    for (i = 0; i < fx.cfg.retry_limit; ++i) {
        r = send_chunk(&fx, 2, 2, 256, pcm_b, 256, 1);
        CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_CHUNK_CRC);
    }
    r = send_chunk(&fx, 2, 2, 256, pcm_b, 256, 1);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_ABORTED && r.value == 1 &&
          r.state == SS_XFER_STATE_IDLE);
    CHECK(status_of(&fx).state == SS_XFER_STATE_IDLE && status_of(&fx).last_code == SS_XFER_CODE_ABORTED);
    CHECK(active_is(&fx, 1, pcm_a, 700));
    r = send_chunk(&fx, 2, 2, 256, pcm_b, 256, 0);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_STATE);
    /* Duplicados infinitos también agotan reintentos. */
    { begin_t b = make_begin(pcm_b, 700, 1); r = send_begin(&fx, 3, &b); }
    r = send_chunk(&fx, 3, 1, 0, pcm_b, 256, 0);
    for (i = 0; i < fx.cfg.retry_limit; ++i) {
        r = send_chunk(&fx, 3, 1, 0, pcm_b, 256, 0);
        CHECK(r.type == SS_XFER_ACK && r.code == SS_XFER_CODE_DUPLICATE);
    }
    r = send_chunk(&fx, 3, 1, 0, pcm_b, 256, 0);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_ABORTED);
    CHECK(active_is(&fx, 1, pcm_a, 700));
    r = upload(&fx, 4, pcm_b, 700, 1, 256);
    CHECK(r.type == SS_XFER_ACK && r.value == 2 && active_is(&fx, 2, pcm_b, 700));
}

static void test_order_and_duplicates(void)
{
    fixture_t fx;
    resp_t r;
    begin_t b;
    ss_xfer_config_t c = default_cfg();
    GROUP("order");
    c.retry_limit = 20;   /* este grupo acumula fallos deliberados */
    fx_init(&fx, &c);
    b = make_begin(pcm_a, 600, 0);
    r = send_begin(&fx, 5, &b);
    CHECK(r.type == SS_XFER_ACK);
    r = send_begin(&fx, 5, &b);
    CHECK(r.type == SS_XFER_ACK && r.code == SS_XFER_CODE_DUPLICATE);
    r = send_begin(&fx, 6, &b);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_STATE);
    { begin_t other = b; other.rate = 44100; r = send_begin(&fx, 5, &other); }
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_CONFLICT);
    r = send_chunk(&fx, 5, 2, 256, pcm_a, 256, 0);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_ORDER && r.value == 0);
    r = send_chunk(&fx, 5, 1, 0, pcm_a, 256, 0);
    CHECK(r.type == SS_XFER_ACK && r.code == SS_XFER_CODE_OK && r.value == 256 && r.next_seq == 2);
    /* Duplicado idéntico: ACK DUPLICATE sin reescritura ni avance. */
    r = send_chunk(&fx, 5, 1, 0, pcm_a, 256, 0);
    CHECK(r.type == SS_XFER_ACK && r.code == SS_XFER_CODE_DUPLICATE && r.value == 256);
    /* Misma seq con bytes distintos: conflicto. */
    r = send_chunk(&fx, 5, 1, 0, pcm_b, 256, 0);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_CONFLICT);
    /* Offset que no sigue: orden. Seq vieja: orden. Otra sesión: SESSION. */
    r = send_chunk(&fx, 5, 2, 300, pcm_a, 100, 0);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_ORDER);
    r = send_chunk(&fx, 5, 0, 256, pcm_a, 100, 0);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_ORDER);
    r = send_chunk(&fx, 9, 2, 256, pcm_a, 100, 0);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_SESSION);
    /* FINISH prematuro: incompleto. */
    r = send_finish(&fx, 5, 2, 600, b.crc);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_INCOMPLETE && r.value == 256);
    r = send_chunk(&fx, 5, 2, 256, pcm_a, 256, 0);
    CHECK(r.type == SS_XFER_ACK && r.value == 512);
    r = send_chunk(&fx, 5, 3, 512, pcm_a, 88, 0);
    CHECK(r.type == SS_XFER_ACK && r.value == 600);
    r = send_finish(&fx, 5, 3, 600, b.crc);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_ORDER);
    r = send_finish(&fx, 5, 4, 600, b.crc);
    CHECK(r.type == SS_XFER_ACK && r.value == 1 && active_is(&fx, 1, pcm_a, 600));
}

static void expect_begin_nak(fixture_t *fx, const begin_t *b, uint8_t code)
{
    resp_t r = send_begin(fx, 77, b);
    CHECK(r.type == SS_XFER_NAK && r.code == code);
    if (r.code != code) fprintf(stderr, "  código %u, esperado %u\n", r.code, code);
    CHECK(fx->store.phase != SS_STORE_RECEIVING && status_of(fx).state == SS_XFER_STATE_IDLE);
}

static void test_limits(void)
{
    fixture_t fx;
    begin_t base, b;
    resp_t r;
    uint8_t p[SS_XFER_MAX_PAYLOAD + 64], frame[SS_XFER_MAX_FRAME + 8];
    uint16_t len;
    size_t n;
    char longname[40];
    GROUP("limits");
    fx_init(&fx, NULL);
    CHECK(upload(&fx, 1, pcm_a, 100, 0, 64).value == 1);
    base = make_begin(pcm_b, 100, 1);
    base.loop_mode = 1; base.loop_start = 10; base.loop_end = 100;
    b = base; b.frame_count = 0; expect_begin_nak(&fx, &b, SS_XFER_CODE_LIMIT);
    b = base; b.frame_count = 8193; expect_begin_nak(&fx, &b, SS_XFER_CODE_LIMIT);
    b = base; b.frame_count = UINT64_MAX; expect_begin_nak(&fx, &b, SS_XFER_CODE_LIMIT);
    b = base; b.frame_count = 8000; b.loop_end = 8000; expect_begin_nak(&fx, &b, SS_XFER_CODE_NO_SPACE);
    b = base; b.rate = 7999; expect_begin_nak(&fx, &b, SS_XFER_CODE_LIMIT);
    b = base; b.rate = 48001; expect_begin_nak(&fx, &b, SS_XFER_CODE_LIMIT);
    b = base; b.format = 2; expect_begin_nak(&fx, &b, SS_XFER_CODE_FORMAT);
    b = base; b.format = 0; expect_begin_nak(&fx, &b, SS_XFER_CODE_FORMAT);
    b = base; b.tonal = 2; expect_begin_nak(&fx, &b, SS_XFER_CODE_LIMIT);
    b = base; b.root_midi = 128; expect_begin_nak(&fx, &b, SS_XFER_CODE_LIMIT);
    b = base; b.root_cents = 100; expect_begin_nak(&fx, &b, SS_XFER_CODE_LIMIT);
    b = base; b.root_cents = -100; expect_begin_nak(&fx, &b, SS_XFER_CODE_LIMIT);
    b = base; b.tonal = 1; expect_begin_nak(&fx, &b, SS_XFER_CODE_LIMIT);  /* raíz 69 en unpitched */
    b = base; b.tonal = 1; b.root_midi = 0xFF; b.root_cents = 5; expect_begin_nak(&fx, &b, SS_XFER_CODE_LIMIT);
    b = base; b.loop_start = 100; expect_begin_nak(&fx, &b, SS_XFER_CODE_LOOP);
    b = base; b.loop_start = 50; b.loop_end = 40; expect_begin_nak(&fx, &b, SS_XFER_CODE_LOOP);
    b = base; b.loop_end = 101; expect_begin_nak(&fx, &b, SS_XFER_CODE_LOOP);
    b = base; b.loop_start = 98; b.loop_end = 99; expect_begin_nak(&fx, &b, SS_XFER_CODE_LOOP);
    b = base; b.loop_start = UINT64_MAX - 1; b.loop_end = UINT64_MAX; expect_begin_nak(&fx, &b, SS_XFER_CODE_LOOP);
    b = base; b.loop_mode = 0; expect_begin_nak(&fx, &b, SS_XFER_CODE_LOOP);
    b = base; b.loop_mode = 2; expect_begin_nak(&fx, &b, SS_XFER_CODE_LOOP);
    memset(longname, 'a', 33); longname[33] = 0;
    b = base; b.name = longname; expect_begin_nak(&fx, &b, SS_XFER_CODE_NAME);
    b = base; b.name = ""; expect_begin_nak(&fx, &b, SS_XFER_CODE_NAME);
    b = base; b.name = "a\nb"; expect_begin_nak(&fx, &b, SS_XFER_CODE_NAME);
    b = base; b.name = "a\xC3"; expect_begin_nak(&fx, &b, SS_XFER_CODE_NAME);
    b = base; b.name = "\xC0\xAF"; expect_begin_nak(&fx, &b, SS_XFER_CODE_NAME);
    b = base; b.name = "\xED\xA0\x80"; expect_begin_nak(&fx, &b, SS_XFER_CODE_NAME);
    b = base; b.name = "\xC2\x85"; expect_begin_nak(&fx, &b, SS_XFER_CODE_NAME);
    b = base; b.reserved = 1; expect_begin_nak(&fx, &b, SS_XFER_CODE_LIMIT);
    b = base; b.expected_generation = 0; expect_begin_nak(&fx, &b, SS_XFER_CODE_GENERATION);
    /* Longitud del BEGIN que no coincide con name_len. */
    len = begin_payload(&base, p);
    r = send(&fx, SS_XFER_BEGIN, 77, 0, p, (uint16_t)(len - 1));
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_LENGTH);
    r = send(&fx, SS_XFER_BEGIN, 77, 0, p, 10);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_LENGTH);
    r = send(&fx, SS_XFER_BEGIN, 0, 0, p, len);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_SESSION);
    r = send(&fx, SS_XFER_BEGIN, 77, 3, p, len);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_ORDER);
    /* Nombre UTF-8 válido de 32 bytes y unpitched válido. */
    b = base; b.name = "Pañuelo serrano ñandú á"; CHECK(strlen(b.name) <= 32);
    b.tonal = 1; b.root_midi = 0xFF; b.root_cents = 0;
    r = send_begin(&fx, 78, &b);
    CHECK(r.type == SS_XFER_ACK);
    /* Bloque mayor que el máximo negociado, overflow offset+len, payload incoherente. */
    {
        ss_xfer_config_t c = default_cfg();
        fixture_t fy;
        c.max_chunk_frames = 64;
        fx_init(&fy, &c);
        b = make_begin(pcm_a, 100, 0);
        r = send_begin(&fy, 1, &b);
        r = send_chunk(&fy, 1, 1, 0, pcm_a, 65, 0);
        CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_LIMIT);
        r = send_chunk(&fy, 1, 1, 0, pcm_a, 64, 0);
        CHECK(r.type == SS_XFER_ACK && r.value == 64);
        r = send_chunk(&fy, 1, 2, 64, pcm_a, 37, 0);   /* 64+37 > 100 */
        CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_LIMIT);
        len = chunk_payload(64, pcm_a + 64, 36, p, 0);
        put16(p + 8, 35);
        r = send(&fy, SS_XFER_CHUNK, 1, 2, p, len);
        CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_LENGTH);
        len = chunk_payload(64, pcm_a + 64, 36, p, 0);
        put16(p + 10, 1);
        r = send(&fy, SS_XFER_CHUNK, 1, 2, p, len);
        CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_LENGTH);
        r = send_chunk(&fy, 1, 2, 64, pcm_a, 36, 0);
        CHECK(r.type == SS_XFER_ACK && r.value == 100);
        r = send_finish(&fy, 1, 3, 100, b.crc);
        CHECK(r.type == SS_XFER_ACK && active_is(&fy, 1, pcm_a, 100));
    }
    /* Marco sobredimensionado. */
    memset(frame, 0, sizeof frame);
    r = feed(&fx, frame, SS_XFER_MAX_FRAME + 1);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_FRAME);
    /* Payload declarado mayor que el máximo aunque el CRC sea coherente. */
    {
        static uint8_t big[SS_XFER_MAX_PAYLOAD + 2];
        static uint8_t bigframe[SS_XFER_MAX_FRAME + 2];
        ss_xfer_encode_frame(SS_XFER_CHUNK, 78, 1, big, (uint16_t)sizeof big, bigframe, sizeof bigframe, &n);
        r = feed(&fx, bigframe, n);
        CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_FRAME);
    }
    CHECK(active_is(&fx, 1, pcm_a, 100));
}

static void test_version_and_type(void)
{
    fixture_t fx;
    uint8_t frame[64];
    size_t n;
    resp_t r;
    GROUP("version");
    fx_init(&fx, NULL);
    ss_xfer_encode_frame(SS_XFER_HELLO, 3, 4, NULL, 0, frame, sizeof frame, &n);
    frame[0] = 2; put32(frame + 16, ss_xfer_crc32(frame, 16));
    r = feed(&fx, frame, n);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_VERSION && r.session == 3 && r.seq == 4);
    CHECK(r.bytes[0] == 1 && r.bytes[1] == 0);
    frame[0] = 1; frame[1] = 1; put32(frame + 16, ss_xfer_crc32(frame, 16));
    r = feed(&fx, frame, n);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_VERSION);
    frame[1] = 0; frame[2] = 0x42; put32(frame + 16, ss_xfer_crc32(frame, 16));
    r = feed(&fx, frame, n);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_TYPE);
    frame[2] = SS_XFER_ACK; put32(frame + 16, ss_xfer_crc32(frame, 16));
    r = feed(&fx, frame, n);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_TYPE);
    frame[2] = SS_XFER_HELLO; frame[3] = 1; put32(frame + 16, ss_xfer_crc32(frame, 16));
    r = feed(&fx, frame, n);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_FRAME);
    frame[3] = 0; frame[14] = 1; put32(frame + 16, ss_xfer_crc32(frame, 16));
    r = feed(&fx, frame, n);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_FRAME);
    { uint8_t one = 0; r = send(&fx, SS_XFER_HELLO, 1, 1, &one, 1); }
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_LENGTH);
}

static void test_cancel(void)
{
    fixture_t fx;
    resp_t r;
    begin_t b;
    GROUP("cancel");
    fx_init(&fx, NULL);
    r = send(&fx, SS_XFER_CANCEL, 1, 0, NULL, 0);
    CHECK(r.type == SS_XFER_ACK && r.code == SS_XFER_CODE_OK && r.value == 0);
    CHECK(upload(&fx, 1, pcm_a, 400, 0, 128).value == 1);
    b = make_begin(pcm_b, 400, 1);
    send_begin(&fx, 2, &b);
    send_chunk(&fx, 2, 1, 0, pcm_b, 128, 0);
    r = send(&fx, SS_XFER_CANCEL, 3, 2, NULL, 0);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_SESSION);
    r = send(&fx, SS_XFER_CANCEL, 2, 2, NULL, 0);
    CHECK(r.type == SS_XFER_ACK && r.code == SS_XFER_CODE_OK && r.value == 1 && r.state == SS_XFER_STATE_IDLE);
    CHECK(status_of(&fx).last_code == SS_XFER_CODE_CANCELLED);
    CHECK(active_is(&fx, 1, pcm_a, 400));
    r = send(&fx, SS_XFER_CANCEL, 2, 3, NULL, 0);
    CHECK(r.type == SS_XFER_ACK);
    r = send_chunk(&fx, 2, 2, 128, pcm_b, 128, 0);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_STATE);
    /* Cancel tras todos los bloques, antes de FINISH. */
    b = make_begin(pcm_b, 400, 1);
    send_begin(&fx, 4, &b);
    send_chunk(&fx, 4, 1, 0, pcm_b, 256, 0);
    send_chunk(&fx, 4, 2, 256, pcm_b, 144, 0);
    r = send(&fx, SS_XFER_CANCEL, 4, 3, NULL, 0);
    CHECK(r.type == SS_XFER_ACK && active_is(&fx, 1, pcm_a, 400));
    r = send_finish(&fx, 4, 3, 400, b.crc);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_STATE);
    CHECK(upload(&fx, 5, pcm_b, 400, 1, 256).value == 2 && active_is(&fx, 2, pcm_b, 400));
}

static void test_disconnect_timeout(void)
{
    fixture_t fx;
    resp_t r;
    begin_t b;
    unsigned stage, i;
    GROUP("disconnect");
    fx_init(&fx, NULL);
    CHECK(ss_sample_transfer_disconnect(&fx.rx) == SS_XFER_OK);
    CHECK(upload(&fx, 1, pcm_a, 600, 0, 200).value == 1);
    /* stage 0: tras BEGIN; 1..3: tras k bloques (3 = todos, antes de FINISH). */
    for (stage = 0; stage <= 3; ++stage) {
        b = make_begin(pcm_b, 600, 1);
        r = send_begin(&fx, 10 + stage, &b);
        CHECK(r.type == SS_XFER_ACK);
        for (i = 0; i < stage; ++i) send_chunk(&fx, 10 + stage, i + 1, 200u * i, pcm_b, 200, 0);
        CHECK(ss_sample_transfer_disconnect(&fx.rx) == SS_XFER_EVENT);
        CHECK(status_of(&fx).state == SS_XFER_STATE_IDLE &&
              status_of(&fx).last_code == SS_XFER_CODE_DISCONNECTED);
        CHECK(active_is(&fx, 1, pcm_a, 600));
    }
    /* Timeout modelado por ticks: el progreso reinicia la cuenta. */
    b = make_begin(pcm_b, 600, 1);
    send_begin(&fx, 20, &b);
    CHECK(ss_sample_transfer_tick(&fx.rx, 999) == SS_XFER_OK);
    send_chunk(&fx, 20, 1, 0, pcm_b, 200, 0);
    CHECK(ss_sample_transfer_tick(&fx.rx, 999) == SS_XFER_OK);
    CHECK(ss_sample_transfer_tick(&fx.rx, 1) == SS_XFER_EVENT);
    CHECK(status_of(&fx).last_code == SS_XFER_CODE_TIMEOUT && active_is(&fx, 1, pcm_a, 600));
    send_begin(&fx, 21, &b);
    CHECK(ss_sample_transfer_tick(&fx.rx, UINT32_MAX) == SS_XFER_EVENT);
    CHECK(ss_sample_transfer_tick(&fx.rx, UINT32_MAX) == SS_XFER_OK);
    CHECK(upload(&fx, 22, pcm_b, 600, 1, 200).value == 2);
}

typedef struct { ss_store_cut_point_t point; uint32_t occurrence; int via_cancel; int publishes; } cut_case_t;

static void test_cuts(void)
{
    static const cut_case_t cases[] = {
        {SS_STORE_CUT_AFTER_BEGIN, 1, 0, 0}, {SS_STORE_CUT_AFTER_WRITE, 1, 0, 0},
        {SS_STORE_CUT_AFTER_WRITE, 3, 0, 0}, {SS_STORE_CUT_AFTER_VERIFY, 1, 0, 0},
        {SS_STORE_CUT_AFTER_RECORD, 1, 0, 0}, {SS_STORE_CUT_AFTER_PUBLISH, 1, 0, 1},
        {SS_STORE_CUT_AFTER_ABORT, 1, 1, 0},
    };
    unsigned i;
    GROUP("cuts");
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        fixture_t fx;
        resp_t r;
        ss_xfer_status_t s;
        fx_init(&fx, NULL);
        CHECK(upload(&fx, 1, pcm_a, 900, 0, 256).value == 1);
        CHECK(ss_sample_store_arm_cut(&fx.store, cases[i].point, cases[i].occurrence) == SS_STORE_OK);
        if (cases[i].via_cancel) {
            begin_t b = make_begin(pcm_b, 900, 1);
            send_begin(&fx, 2, &b);
            send_chunk(&fx, 2, 1, 0, pcm_b, 256, 0);
            r = send(&fx, SS_XFER_CANCEL, 2, 2, NULL, 0);
        } else {
            r = upload(&fx, 2, pcm_b, 900, 1, 256);
        }
        CHECK(r.result == SS_XFER_CUT && r.len == 0);
        s = status_of(&fx);
        CHECK(s.state == SS_XFER_STATE_NEEDS_RECOVERY);
        r = send(&fx, SS_XFER_STATUS, 2, 9, NULL, 0);
        CHECK(r.type == SS_XFER_STATUS_REPLY && r.bytes[16] == SS_XFER_STATE_NEEDS_RECOVERY);
        r = send(&fx, SS_XFER_HELLO, 2, 9, NULL, 0);
        CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_STATE);
        CHECK(ss_sample_transfer_recover(&fx.rx) == SS_XFER_OK);
        if (cases[i].publishes) CHECK(active_is(&fx, 2, pcm_b, 900));
        else CHECK(active_is(&fx, 1, pcm_a, 900));
        /* El host reconcilia con STATUS (generación activa) y continúa. */
        r = send(&fx, SS_XFER_STATUS, 3, 0, NULL, 0);
        CHECK(r.type == SS_XFER_STATUS_REPLY && get64(r.bytes + 48) == (cases[i].publishes ? 2u : 1u));
        r = upload(&fx, 3, pcm_c, 900, cases[i].publishes ? 2u : 1u, 256);
        CHECK(r.type == SS_XFER_ACK && active_is(&fx, r.value, pcm_c, 900));
    }
}

/* ------------------------------------------------ A09-manifest persistido */
static resp_t upload_begin(fixture_t *fx, uint32_t session, const int16_t *pcm, const begin_t *b,
                           uint32_t chunk)
{
    resp_t r = send_begin(fx, session, b);
    uint64_t off = 0;
    uint32_t seq = 1;
    if (r.type != SS_XFER_ACK) return r;
    while (off < b->frame_count) {
        uint32_t n = (uint32_t)(b->frame_count - off < chunk ? b->frame_count - off : chunk);
        r = send_chunk(fx, session, seq++, off, pcm, n, 0);
        if (r.type != SS_XFER_ACK) return r;
        off += n;
    }
    return send_finish(fx, session, seq, b->frame_count, b->crc);
}

/* "Reinicio": almacén y receptor nuevos sobre el mismo persist y bancos. */
static void reboot(fixture_t *fx, uint64_t session)
{
    ss_sample_store_backend_t backend;
    backend.pcm[0] = bank_a;
    backend.pcm[1] = bank_b;
    backend.capacity_frames[0] = BANK_FRAMES;
    backend.capacity_frames[1] = BANK_FRAMES;
    memset(&fx->store, 0xA5, sizeof fx->store);
    memset(&fx->rx, 0xA5, sizeof fx->rx);
    if (ss_sample_store_mount(&fx->store, &fx->persist, &backend, session) != SS_STORE_OK) abort();
    if (ss_sample_transfer_init(&fx->rx, &fx->store, &fx->cfg) != SS_XFER_OK) abort();
}

static int manifest_matches(const ss_xfer_manifest_t *m, const begin_t *b)
{
    size_t n = strlen(b->name);
    return memcmp(m->asset_id, b->asset_id, 16) == 0 && m->expected_generation == b->expected_generation &&
        m->frame_count == b->frame_count && m->loop_start == b->loop_start && m->loop_end == b->loop_end &&
        m->sample_rate_hz == b->rate && m->total_crc32 == b->crc && m->root_cents == b->root_cents &&
        m->format == b->format && m->tonal_mode == b->tonal && m->loop_mode == b->loop_mode &&
        m->root_midi == b->root_midi && m->name_len == n && memcmp(m->name, b->name, n) == 0 &&
        m->name[n] == '\0';
}

static begin_t begin_alt(const int16_t *pcm, uint64_t frames, uint64_t expected)
{
    begin_t b = make_begin(pcm, frames, expected);
    unsigned i;
    for (i = 0; i < 16; ++i) b.asset_id[i] = (uint8_t)(0xF0 ^ (i * 7));
    b.rate = 44100;
    b.tonal = 1;
    b.root_midi = SS_XFER_UNPITCHED_ROOT;
    b.root_cents = 0;
    b.loop_mode = 1;
    b.loop_start = 10;
    b.loop_end = frames - 3;
    b.name = "Caja \xC3\xB1 sur";
    return b;
}

static void test_manifest_persisted(void)
{
    static const ss_store_cut_point_t points[] = {
        SS_STORE_CUT_AFTER_BEGIN, SS_STORE_CUT_AFTER_WRITE, SS_STORE_CUT_AFTER_VERIFY,
        SS_STORE_CUT_AFTER_RECORD, SS_STORE_CUT_AFTER_PUBLISH
    };
    fixture_t fx;
    resp_t r;
    ss_xfer_manifest_t m;
    uint64_t g = 0;
    begin_t a, b;
    unsigned i;
    GROUP("manifest_persisted");
    fx_init(&fx, NULL);
    CHECK(ss_sample_transfer_committed(&fx.rx, &m, &g) == SS_XFER_INVALID);
    a = make_begin(pcm_a, 1000, 0);
    a.root_midi = 57; a.root_cents = -37; a.loop_mode = 1; a.loop_start = 100; a.loop_end = 900;
    r = upload_begin(&fx, 21, pcm_a, &a, 256);
    CHECK(r.type == SS_XFER_ACK && r.code == SS_XFER_CODE_OK && r.value == 1);
    CHECK(ss_sample_transfer_committed(&fx.rx, &m, &g) == SS_XFER_OK && g == 1 && manifest_matches(&m, &a));
    /* Transferir, "reiniciar", leer el manifest idéntico desde el almacén. */
    reboot(&fx, 2);
    CHECK(ss_sample_transfer_committed(&fx.rx, &m, &g) == SS_XFER_OK && g == 1 && manifest_matches(&m, &a));
    CHECK(active_is(&fx, 1, pcm_a, 1000));
    /* Cortes en cada etapa del reemplazo con otro manifest: tras reinicio,
     * manifest y PCM corresponden al mismo asset completo. */
    for (i = 0; i < sizeof points / sizeof points[0]; ++i) {
        fixture_t cx;
        fx_init(&cx, NULL);
        CHECK(upload_begin(&cx, 1, pcm_a, &a, 256).value == 1);
        b = begin_alt(pcm_b, 1500, 1);
        CHECK(ss_sample_store_arm_cut(&cx.store, points[i], 1) == SS_STORE_OK);
        r = upload_begin(&cx, 2, pcm_b, &b, 256);
        CHECK(r.result == SS_XFER_CUT);
        reboot(&cx, 10 + i);
        if (points[i] == SS_STORE_CUT_AFTER_PUBLISH) {
            CHECK(ss_sample_transfer_committed(&cx.rx, &m, &g) == SS_XFER_OK && g == 2 &&
                  manifest_matches(&m, &b) && active_is(&cx, 2, pcm_b, 1500));
        } else {
            CHECK(ss_sample_transfer_committed(&cx.rx, &m, &g) == SS_XFER_OK && g == 1 &&
                  manifest_matches(&m, &a) && active_is(&cx, 1, pcm_a, 1000));
        }
    }
    /* Un manifest persistido corrupto no se devuelve: cae a la generación
     * previa íntegra (o INVALID si no la hay). */
    fx_init(&fx, NULL); /* los bancos son globales: fx_init de cx los limpió. */
    CHECK(upload_begin(&fx, 29, pcm_a, &a, 256).value == 1);
    b = begin_alt(pcm_b, 1500, 1);
    CHECK(upload_begin(&fx, 30, pcm_b, &b, 256).value == 2);
    fx.persist.records[fx.store.active_bank].manifest.loop_end ^= 1;
    reboot(&fx, 3);
    CHECK(ss_sample_transfer_committed(&fx.rx, &m, &g) == SS_XFER_OK && g == 1 && manifest_matches(&m, &a));
    /* Generación v2 sin manifest (begin directo al almacén): INVALID. */
    fx_init(&fx, NULL);
    CHECK(ss_sample_store_begin(&fx.store, 0, 4, 22050, pcm_crc(pcm_a, 4)) == SS_STORE_OK);
    CHECK(ss_sample_store_write(&fx.store, 0, pcm_a, 4, pcm_crc(pcm_a, 4)) == SS_STORE_OK);
    CHECK(ss_sample_store_verify(&fx.store) == SS_STORE_OK && ss_sample_store_commit(&fx.store) == SS_STORE_OK);
    CHECK(ss_sample_transfer_committed(&fx.rx, &m, &g) == SS_XFER_INVALID);
}

static void test_in_use(void)
{
    fixture_t fx;
    resp_t r;
    ss_sample_store_reader_t reader;
    ss_sample_store_view_t view;
    GROUP("in-use");
    fx_init(&fx, NULL);
    CHECK(upload(&fx, 1, pcm_a, 500, 0, 256).value == 1);
    CHECK(ss_sample_store_acquire(&fx.store, &reader) == SS_STORE_OK);
    CHECK(upload(&fx, 2, pcm_b, 500, 1, 256).value == 2);
    /* El banco de la generación 1 sigue retenido por una voz: no se pisa. */
    r = upload(&fx, 3, pcm_c, 500, 2, 256);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_BUSY && r.req == SS_XFER_BEGIN);
    CHECK(ss_sample_store_view(&fx.store, &reader, &view) == SS_STORE_OK && view.generation == 1 &&
          memcmp(view.pcm, pcm_a, 500 * sizeof *pcm_a) == 0);
    CHECK(active_is(&fx, 2, pcm_b, 500));
    CHECK(ss_sample_store_release(&fx.store, &reader) == SS_STORE_OK);
    r = upload(&fx, 3, pcm_c, 500, 2, 256);
    CHECK(r.type == SS_XFER_ACK && active_is(&fx, 3, pcm_c, 500));
    /* Generación esperada obsoleta: compare-and-swap. */
    r = upload(&fx, 4, pcm_a, 500, 2, 256);
    CHECK(r.type == SS_XFER_NAK && r.code == SS_XFER_CODE_GENERATION && r.value == 3);
}

/* ------------------------------------------------------------ fuzz */
static uint64_t rng_state;
static uint32_t rng(void)
{
    rng_state ^= rng_state << 13; rng_state ^= rng_state >> 7; rng_state ^= rng_state << 17;
    return (uint32_t)(rng_state >> 16);
}

static void test_fuzz(void)
{
    enum { CORPUS = 16, ITER = 100000 };
    static uint8_t corpus[CORPUS][SS_XFER_MAX_FRAME];
    static size_t corpus_len[CORPUS];
    static uint8_t buf[SS_XFER_MAX_FRAME + 128];
    fixture_t fx;
    unsigned i, k, bad = 0, committed = 0, ncorpus = 0;
    uint8_t p[SS_XFER_MAX_PAYLOAD];
    begin_t b;
    GROUP("fuzz");
    fx_init(&fx, NULL);
    rng_state = UINT64_C(0x5353584600000001);
    /* Corpus válido: HELLO, BEGIN, 4 CHUNK, FINISH, CANCEL, STATUS. */
    b = make_begin(pcm_a, 1000, 0);
    b.loop_mode = 1; b.loop_start = 0; b.loop_end = 1000;
    ss_xfer_encode_frame(SS_XFER_HELLO, 50, 0, NULL, 0, corpus[ncorpus], SS_XFER_MAX_FRAME, &corpus_len[ncorpus]); ++ncorpus;
    ss_xfer_encode_frame(SS_XFER_BEGIN, 50, 0, p, begin_payload(&b, p), corpus[ncorpus], SS_XFER_MAX_FRAME, &corpus_len[ncorpus]); ++ncorpus;
    for (k = 0; k < 4; ++k) {
        uint32_t n = k < 3 ? 256 : 232;
        ss_xfer_encode_frame(SS_XFER_CHUNK, 50, k + 1, p, chunk_payload(256u * k, pcm_a + 256 * k, n, p, 0),
                             corpus[ncorpus], SS_XFER_MAX_FRAME, &corpus_len[ncorpus]); ++ncorpus;
    }
    { uint8_t fp[16] = {0}; put64(fp, 1000); put32(fp + 8, b.crc);
      ss_xfer_encode_frame(SS_XFER_FINISH, 50, 5, fp, 16, corpus[ncorpus], SS_XFER_MAX_FRAME, &corpus_len[ncorpus]); ++ncorpus; }
    ss_xfer_encode_frame(SS_XFER_CANCEL, 50, 6, NULL, 0, corpus[ncorpus], SS_XFER_MAX_FRAME, &corpus_len[ncorpus]); ++ncorpus;
    ss_xfer_encode_frame(SS_XFER_STATUS, 50, 7, NULL, 0, corpus[ncorpus], SS_XFER_MAX_FRAME, &corpus_len[ncorpus]); ++ncorpus;
    for (i = 0; i < ITER; ++i) {
        unsigned which = rng() % ncorpus, flips = 1 + rng() % 4;
        size_t len = corpus_len[which];
        resp_t r;
        memcpy(buf, corpus[which], len);
        if (rng() % 8 == 0) for (k = 0; k < 64 && k < len; ++k) buf[k] = (uint8_t)rng(); /* ruido */
        for (k = 0; k < flips; ++k) {
            unsigned mode = rng() % 4;
            size_t at = rng() % len;
            if (mode == 0) buf[at] ^= (uint8_t)(1u << (rng() % 8));
            else if (mode == 1) buf[at] = (uint8_t)rng();
            else if (mode == 2 && at < 16) buf[at] = (uint8_t)rng();
            else if (rng() % 2 && len > 1) len -= 1 + rng() % (len < 32 ? len - 1 : 31);
            else if (len + 16 <= sizeof buf) {
                size_t add = rng() % 16, j;
                for (j = 0; j < add; ++j) buf[len + j] = (uint8_t)rng();
                len += add;
            }
        }
        /* Mitad de las veces el marco es "coherente": longitud y CRC rehechos. */
        if (rng() % 2 && len >= 20 && len - 20 <= UINT16_MAX) {
            put16(buf + 12, (uint16_t)(len - 20));
            put32(buf + len - 4, ss_xfer_crc32(buf, len - 4));
        }
        r = feed(&fx, buf, len);
        if (r.result != SS_XFER_OK || r.len < 20 || r.len > SS_XFER_MAX_RESPONSE ||
            ss_xfer_crc32(r.bytes, r.len - 4) != get32(r.bytes + r.len - 4) ||
            (r.type != SS_XFER_ACK && r.type != SS_XFER_NAK && r.type != SS_XFER_CAPS &&
             r.type != SS_XFER_STATUS_REPLY)) ++bad;
        if (r.type == SS_XFER_ACK && r.req == SS_XFER_FINISH && r.code == SS_XFER_CODE_OK) ++committed;
        if (rng() % 97 == 0) (void)ss_sample_transfer_tick(&fx.rx, rng() % 1200);
        if (rng() % 509 == 0) (void)ss_sample_transfer_disconnect(&fx.rx);
        if (rng() % 211 == 0) {   /* inyectar el flujo válido completo con sesión fresca */
            uint64_t g;
            CHECK(ss_sample_store_generation(&fx.store, &g) == SS_STORE_OK);
            (void)ss_sample_transfer_disconnect(&fx.rx);
            r = upload(&fx, 0x10000u + i, pcm_b, 1000, g, 256);
            if (r.type == SS_XFER_ACK && r.code == SS_XFER_CODE_OK) ++committed;
        }
    }
    CHECK(bad == 0);
    CHECK(committed > 0);
    {
        uint64_t g;
        ss_sample_store_reader_t reader;
        CHECK(ss_sample_store_generation(&fx.store, &g) == SS_STORE_OK);
        if (g) {
            CHECK(ss_sample_store_acquire(&fx.store, &reader) == SS_STORE_OK);
            CHECK(ss_sample_store_release(&fx.store, &reader) == SS_STORE_OK);
        }
    }
    printf("fuzz: iterations=%u malformed_replies=%u commits=%u seed=0x5353584600000001\n",
           (unsigned)ITER, bad, committed);
}

/* ------------------------------------------------------------ vectores */
#define VEC_MAX 32
typedef struct { char name[32]; uint8_t bytes[SS_XFER_MAX_FRAME]; size_t len; } vec_t;
static vec_t vecs[VEC_MAX];
static unsigned nvecs;

static void vec_add(const char *name, const uint8_t *bytes, size_t len)
{
    if (nvecs >= VEC_MAX) abort();
    snprintf(vecs[nvecs].name, sizeof vecs[nvecs].name, "%s", name);
    memcpy(vecs[nvecs].bytes, bytes, len);
    vecs[nvecs].len = len;
    ++nvecs;
}

/* Escenario determinista compartido con tests/web/transfer.test.mjs. */
static void build_vectors(void)
{
    static int16_t pcm[12];
    ss_xfer_config_t c = default_cfg();
    fixture_t fx;
    uint8_t frame[SS_XFER_MAX_FRAME], p[SS_XFER_MAX_PAYLOAD];
    size_t n;
    resp_t r;
    begin_t b;
    unsigned i;
    const uint32_t s = 0x53530001u;
    nvecs = 0;
    for (i = 0; i < 12; ++i) pcm[i] = (int16_t)((int32_t)((i * 5381u) % 65536u) - 32768);
    c.max_chunk_frames = 8;
    fx_init(&fx, &c);
#define ROUND(nm_req, nm_rsp) do { vec_add(nm_req, frame, n); r = feed(&fx, frame, n); \
        if (r.result != SS_XFER_OK) { abort(); }         vec_add(nm_rsp, r.bytes, r.len); } while (0)
    ss_xfer_encode_frame(SS_XFER_HELLO, s, 0, NULL, 0, frame, sizeof frame, &n);
    ROUND("hello", "hello.caps");
    b = make_begin(pcm, 12, 0);
    b.name = "Vidala ñ"; b.root_midi = 69; b.root_cents = -12;
    b.loop_mode = 1; b.loop_start = 2; b.loop_end = 12;
    ss_xfer_encode_frame(SS_XFER_BEGIN, s, 0, p, begin_payload(&b, p), frame, sizeof frame, &n);
    ROUND("begin", "begin.ack");
    ss_xfer_encode_frame(SS_XFER_CHUNK, s, 1, p, chunk_payload(0, pcm, 8, p, 1), frame, sizeof frame, &n);
    ROUND("chunk1.badcrc", "chunk1.badcrc.nak");
    ss_xfer_encode_frame(SS_XFER_CHUNK, s, 1, p, chunk_payload(0, pcm, 8, p, 0), frame, sizeof frame, &n);
    ROUND("chunk1", "chunk1.ack");
    ss_xfer_encode_frame(SS_XFER_CHUNK, s, 2, p, chunk_payload(8, pcm + 8, 4, p, 0), frame, sizeof frame, &n);
    ROUND("chunk2", "chunk2.ack");
    { uint8_t fp[16] = {0}; put64(fp, 12); put32(fp + 8, b.crc);
      ss_xfer_encode_frame(SS_XFER_FINISH, s, 3, fp, 16, frame, sizeof frame, &n); }
    ROUND("finish", "finish.ack");
    ss_xfer_encode_frame(SS_XFER_STATUS, s, 4, NULL, 0, frame, sizeof frame, &n);
    ROUND("status", "status.reply");
    ss_xfer_encode_frame(SS_XFER_CANCEL, s, 5, NULL, 0, frame, sizeof frame, &n);
    ROUND("cancel", "cancel.nak");
#undef ROUND
    vec_add("crc.123456789", (const uint8_t *)"123456789", 9);
}

static void hex_of(const uint8_t *b, size_t n, char *out)
{
    static const char digits[] = "0123456789abcdef";
    size_t i;
    for (i = 0; i < n; ++i) { out[2 * i] = digits[b[i] >> 4]; out[2 * i + 1] = digits[b[i] & 15]; }
    out[2 * n] = 0;
}

static int write_vectors(const char *path)
{
    static char hex[2 * SS_XFER_MAX_FRAME + 1];
    FILE *f = fopen(path, "wb");
    unsigned i;
    if (!f) return 1;
    build_vectors();
    fprintf(f, "# SSXF v1.0 vectores dorados (generados por tests/transfer/test_sample_transfer.c --write).\n");
    fprintf(f, "# nombre hex; pares peticion/respuesta en orden. PCM: (i*5381 %% 65536) - 32768, 12 frames.\n");
    for (i = 0; i < nvecs; ++i) {
        hex_of(vecs[i].bytes, vecs[i].len, hex);
        fprintf(f, "%s %s\n", vecs[i].name, hex);
    }
    return fclose(f) != 0;
}

static void test_vectors(const char *path)
{
    static char line[2 * SS_XFER_MAX_FRAME + 128], hex[2 * SS_XFER_MAX_FRAME + 1];
    FILE *f;
    unsigned i = 0;
    GROUP("vectors");
    build_vectors();
    f = fopen(path, "rb");
    CHECK(f != NULL);
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        char *sp;
        size_t ln = strlen(line);
        while (ln && (line[ln - 1] == '\n' || line[ln - 1] == '\r')) line[--ln] = 0;
        if (line[0] == '#' || ln == 0) continue;
        sp = strchr(line, ' ');
        CHECK(sp != NULL && i < nvecs);
        if (!sp || i >= nvecs) break;
        *sp = 0;
        hex_of(vecs[i].bytes, vecs[i].len, hex);
        CHECK(strcmp(line, vecs[i].name) == 0);
        CHECK(strcmp(sp + 1, hex) == 0);
        if (strcmp(sp + 1, hex) != 0) fprintf(stderr, "  vector distinto: %s\n", line);
        ++i;
    }
    fclose(f);
    CHECK(i == nvecs);
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "--write") == 0) return write_vectors(argv[2]);
    fill(pcm_a, 5000, 1);
    fill(pcm_b, 5000, 2);
    fill(pcm_c, 5000, 3);
    test_crc_and_encode();
    test_api_guards();
    test_happy_path();
    test_bad_crc_retry();
    test_retry_exhaustion();
    test_order_and_duplicates();
    test_limits();
    test_version_and_type();
    test_cancel();
    test_disconnect_timeout();
    test_cuts();
    test_in_use();
    test_manifest_persisted();
    test_vectors(argc > 1 ? argv[1] : "tests/transfer/vectors.txt");
    test_fuzz();
    printf("sizeof: ss_sample_transfer_t=%zu ss_xfer_manifest_t=%zu ss_sample_store_t=%zu "
           "max_frame=%u max_response=%u\n", sizeof(ss_sample_transfer_t), sizeof(ss_xfer_manifest_t),
           sizeof(ss_sample_store_t), (unsigned)SS_XFER_MAX_FRAME, (unsigned)SS_XFER_MAX_RESPONSE);
    printf("transfer: groups=%u checks=%u failures=%u\n", groups, checks, failures);
    return failures ? 1 : 0;
}
