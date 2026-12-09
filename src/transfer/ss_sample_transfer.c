/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_sample_transfer.h"
#include "ss_mem.h"

#define XFER_MAGIC UINT32_C(0x58464552)

/* ------------------------------------------------------------ LE y CRC */
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | (uint16_t)p[1] << 8); }
static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static uint64_t get64(const uint8_t *p)
{
    return (uint64_t)get32(p) | (uint64_t)get32(p + 4) << 32;
}
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v)
{
    unsigned i;
    for (i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8 * i));
}
static void put64(uint8_t *p, uint64_t v)
{
    unsigned i;
    for (i = 0; i < 8; ++i) p[i] = (uint8_t)(v >> (8 * i));
}

uint32_t ss_xfer_crc32(const uint8_t *bytes, size_t length)
{
    uint32_t crc = UINT32_MAX;
    size_t i;
    unsigned bit;
    if (!bytes) return 0;
    for (i = 0; i < length; ++i) {
        crc ^= bytes[i];
        for (bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1u) ? UINT32_C(0xEDB88320) : 0u);
    }
    return crc ^ UINT32_MAX;
}

ss_xfer_result_t ss_xfer_encode_frame(uint8_t type, uint32_t session, uint32_t seq,
    const uint8_t *payload, uint16_t payload_len, uint8_t *out, size_t out_cap, size_t *out_len)
{
    size_t total = (size_t)SS_XFER_HEADER_BYTES + payload_len + SS_XFER_TRAILER_BYTES;
    if (!out || !out_len || (payload_len && !payload) || out_cap < total) return SS_XFER_INVALID;
    if (payload_len && (uintptr_t)payload < (uintptr_t)out + out_cap &&
        (uintptr_t)out < (uintptr_t)payload + payload_len) return SS_XFER_INVALID;
    out[0] = (uint8_t)SS_XFER_VERSION_MAJOR;
    out[1] = (uint8_t)SS_XFER_VERSION_MINOR;
    out[2] = type;
    out[3] = 0;
    put32(out + 4, session);
    put32(out + 8, seq);
    put16(out + 12, payload_len);
    put16(out + 14, 0);
    if (payload_len) ss_mem_copy(out + SS_XFER_HEADER_BYTES, payload, payload_len);
    put32(out + SS_XFER_HEADER_BYTES + payload_len,
          ss_xfer_crc32(out, (size_t)SS_XFER_HEADER_BYTES + payload_len));
    *out_len = total;
    return SS_XFER_OK;
}

/* ------------------------------------------------------------ estado */
static int config_valid(const ss_xfer_config_t *c)
{
    return c && c->max_frames > 0 && c->min_rate_hz >= 8000u && c->max_rate_hz <= 192000u &&
        c->min_rate_hz <= c->max_rate_hz && c->timeout_ticks > 0 &&
        c->max_chunk_frames > 0 && c->max_chunk_frames <= SS_XFER_MAX_CHUNK_FRAMES &&
        c->max_chunk_frames <= SS_STORE_MAX_BLOCK_FRAMES && c->retry_limit > 0 &&
        c->max_name_bytes > 0 && c->max_name_bytes <= SS_XFER_MAX_NAME_BYTES;
}
static int rx_valid(const ss_sample_transfer_t *rx)
{
    return rx && rx->initialized == XFER_MAGIC && rx->store && config_valid(&rx->config) &&
        (unsigned)rx->state <= (unsigned)SS_XFER_STATE_NEEDS_RECOVERY;
}
static uint64_t active_generation(const ss_sample_transfer_t *rx)
{
    uint64_t g;
    return ss_sample_store_generation(rx->store, &g) == SS_STORE_OK ? g : UINT64_MAX;
}
static void clear_session(ss_sample_transfer_t *rx)
{
    rx->session = 0;
    rx->next_seq = 0;
    rx->written_frames = 0;
    rx->begin_crc32 = 0;
    rx->last_chunk_crc32 = 0;
    rx->last_chunk_offset = 0;
    rx->last_chunk_frames = 0;
    rx->consecutive_failures = 0;
    rx->idle_ticks = 0;
    ss_mem_set(&rx->manifest, 0, sizeof rx->manifest);
}
/* Aborta el candidato conservando la generación activa. */
static ss_xfer_result_t abort_candidate(ss_sample_transfer_t *rx, ss_xfer_code_t code)
{
    ss_store_result_t r = ss_sample_store_abort(rx->store);
    rx->last_code = code;
    clear_session(rx);
    if (r == SS_STORE_CUT) {
        rx->state = SS_XFER_STATE_NEEDS_RECOVERY;
        return SS_XFER_CUT;
    }
    rx->state = SS_XFER_STATE_IDLE;
    return SS_XFER_OK;
}

ss_xfer_result_t ss_sample_transfer_init(ss_sample_transfer_t *rx, ss_sample_store_t *store,
                                         const ss_xfer_config_t *config)
{
    uint64_t g;
    if (!rx || !store || !config_valid(config)) return SS_XFER_INVALID;
    if (ss_sample_store_generation(store, &g) == SS_STORE_INVALID) return SS_XFER_INVALID;
    ss_mem_set(rx, 0, sizeof *rx);
    rx->store = store;
    rx->config = *config;
    rx->state = SS_XFER_STATE_IDLE;
    rx->last_code = SS_XFER_CODE_OK;
    rx->initialized = XFER_MAGIC;
    return SS_XFER_OK;
}

ss_xfer_result_t ss_sample_transfer_status(const ss_sample_transfer_t *rx, ss_xfer_status_t *out)
{
    if (!rx_valid(rx) || !out) return SS_XFER_INVALID;
    out->state = rx->state;
    out->last_code = rx->last_code;
    out->consecutive_failures = rx->consecutive_failures;
    out->session = rx->session;
    out->next_seq = rx->next_seq;
    out->written_frames = rx->written_frames;
    out->total_frames = rx->manifest.frame_count;
    out->active_generation = rx->state == SS_XFER_STATE_NEEDS_RECOVERY ? UINT64_MAX : active_generation(rx);
    return SS_XFER_OK;
}

ss_xfer_result_t ss_sample_transfer_committed(const ss_sample_transfer_t *rx,
                                              ss_xfer_manifest_t *out, uint64_t *generation)
{
    ss_sample_store_asset_t asset;
    ss_xfer_manifest_t m;
    if (!rx_valid(rx) || !out || !generation) return SS_XFER_INVALID;
    if (ss_sample_store_active_asset(rx->store, &asset) != SS_STORE_OK) return SS_XFER_INVALID;
    ss_mem_set(&m, 0, sizeof m);
    ss_mem_copy(m.asset_id, asset.manifest.asset_id, sizeof m.asset_id);
    m.expected_generation = asset.previous_generation;
    m.frame_count = asset.frame_count;
    m.loop_start = asset.manifest.loop_start;
    m.loop_end = asset.manifest.loop_end;
    m.sample_rate_hz = asset.sample_rate_hz;
    m.total_crc32 = asset.payload_crc32;
    m.root_cents = asset.manifest.root_cents;
    m.format = asset.manifest.format;
    m.tonal_mode = asset.manifest.tonal_mode;
    m.loop_mode = asset.manifest.loop_mode;
    m.root_midi = asset.manifest.root_midi;
    m.name_len = asset.manifest.name_len;
    ss_mem_copy(m.name, asset.manifest.name, m.name_len);
    m.name[m.name_len] = '\0';
    *out = m;
    *generation = asset.generation;
    return SS_XFER_OK;
}

ss_xfer_result_t ss_sample_transfer_tick(ss_sample_transfer_t *rx, uint32_t elapsed)
{
    ss_xfer_result_t r;
    if (!rx_valid(rx)) return SS_XFER_INVALID;
    if (rx->state != SS_XFER_STATE_RECEIVING) return SS_XFER_OK;
    rx->idle_ticks = elapsed > UINT32_MAX - rx->idle_ticks ? UINT32_MAX : rx->idle_ticks + elapsed;
    if (rx->idle_ticks < rx->config.timeout_ticks) return SS_XFER_OK;
    r = abort_candidate(rx, SS_XFER_CODE_TIMEOUT);
    return r == SS_XFER_CUT ? r : SS_XFER_EVENT;
}

ss_xfer_result_t ss_sample_transfer_disconnect(ss_sample_transfer_t *rx)
{
    ss_xfer_result_t r;
    if (!rx_valid(rx)) return SS_XFER_INVALID;
    if (rx->state != SS_XFER_STATE_RECEIVING) return SS_XFER_OK;
    r = abort_candidate(rx, SS_XFER_CODE_DISCONNECTED);
    return r == SS_XFER_CUT ? r : SS_XFER_EVENT;
}

ss_xfer_result_t ss_sample_transfer_recover(ss_sample_transfer_t *rx)
{
    if (!rx_valid(rx)) return SS_XFER_INVALID;
    if (ss_sample_store_reset(rx->store) != SS_STORE_OK) return SS_XFER_INVALID;
    /* El estado RAM del receptor se pierde en un reset real: el host reconcilia
     * por STATUS (generación activa) y nunca por un ACK previo. */
    clear_session(rx);
    rx->has_committed = 0;
    rx->committed_session = 0;
    rx->committed_seq = 0;
    rx->committed_generation = 0;
    rx->state = SS_XFER_STATE_IDLE;
    rx->last_code = SS_XFER_CODE_OK;
    return SS_XFER_OK;
}

/* ------------------------------------------------------------ respuestas */
typedef struct {
    uint8_t type;
    uint32_t session;
    uint32_t seq;
    uint16_t len;
    const uint8_t *payload;
} frame_t;

static ss_xfer_result_t reply(ss_sample_transfer_t *rx, const frame_t *req, int ok,
    ss_xfer_code_t code, uint64_t value, uint8_t *out, size_t cap, size_t *out_len)
{
    uint8_t p[SS_XFER_REPLY_BYTES];
    p[0] = req->type;
    p[1] = (uint8_t)code;
    p[2] = (uint8_t)rx->state;
    p[3] = 0;
    put32(p + 4, rx->state == SS_XFER_STATE_RECEIVING ? rx->next_seq : 0);
    put64(p + 8, value);
    if (!ok) rx->last_code = code;
    return ss_xfer_encode_frame(ok ? SS_XFER_ACK : SS_XFER_NAK, req->session, req->seq,
                                p, sizeof p, out, cap, out_len);
}
static uint64_t written(const ss_sample_transfer_t *rx)
{
    return rx->state == SS_XFER_STATE_RECEIVING ? rx->written_frames : 0;
}
/* Fallo recuperable durante RECEIVING: cuenta reintentos y aborta al agotar. */
static ss_xfer_result_t retryable(ss_sample_transfer_t *rx, const frame_t *req, ss_xfer_code_t code,
    uint8_t *out, size_t cap, size_t *out_len)
{
    if (rx->state == SS_XFER_STATE_RECEIVING) {
        if (rx->consecutive_failures < UINT16_MAX) ++rx->consecutive_failures;
        if (rx->consecutive_failures > rx->config.retry_limit) {
            if (abort_candidate(rx, SS_XFER_CODE_ABORTED) == SS_XFER_CUT) return SS_XFER_CUT;
            return reply(rx, req, 0, SS_XFER_CODE_ABORTED, active_generation(rx), out, cap, out_len);
        }
    }
    return reply(rx, req, 0, code, written(rx), out, cap, out_len);
}

/* ------------------------------------------------------------ BEGIN */
static int utf8_name_valid(const uint8_t *s, size_t n)
{
    size_t i = 0;
    while (i < n) {
        uint32_t cp;
        unsigned extra, k;
        uint8_t c = s[i];
        if (c < 0x80) { cp = c; extra = 0; }
        else if (c >= 0xC2 && c <= 0xDF) { cp = c & 0x1Fu; extra = 1; }
        else if (c >= 0xE0 && c <= 0xEF) { cp = c & 0x0Fu; extra = 2; }
        else if (c >= 0xF0 && c <= 0xF4) { cp = c & 0x07u; extra = 3; }
        else return 0;
        if (extra > n - i - 1) return 0;
        for (k = 1; k <= extra; ++k) {
            if ((s[i + k] & 0xC0u) != 0x80u) return 0;
            cp = cp << 6 | (s[i + k] & 0x3Fu);
        }
        if ((extra == 2 && cp < 0x800u) || (extra == 3 && (cp < 0x10000u || cp > 0x10FFFFu)) ||
            (cp >= 0xD800u && cp <= 0xDFFFu) || cp < 0x20u || (cp >= 0x7Fu && cp <= 0x9Fu))
            return 0;
        i += extra + 1;
    }
    return 1;
}

static ss_xfer_code_t parse_begin(const ss_sample_transfer_t *rx, const frame_t *f, ss_xfer_manifest_t *m)
{
    const uint8_t *p = f->payload;
    const ss_xfer_config_t *c = &rx->config;
    if (f->len < SS_XFER_BEGIN_FIXED_BYTES || f->len != SS_XFER_BEGIN_FIXED_BYTES + (unsigned)p[62])
        return SS_XFER_CODE_LENGTH;
    ss_mem_set(m, 0, sizeof *m);
    ss_mem_copy(m->asset_id, p, 16);
    m->expected_generation = get64(p + 16);
    m->frame_count = get64(p + 24);
    m->loop_start = get64(p + 32);
    m->loop_end = get64(p + 40);
    m->sample_rate_hz = get32(p + 48);
    m->total_crc32 = get32(p + 52);
    m->root_cents = (int16_t)((int32_t)get16(p + 56) - ((get16(p + 56) & 0x8000u) ? 65536 : 0));
    m->format = p[58];
    m->tonal_mode = p[59];
    m->loop_mode = p[60];
    m->root_midi = p[61];
    m->name_len = p[62];
    if (p[63] != 0) return SS_XFER_CODE_LIMIT;
    if (m->format != SS_XFER_FORMAT_PCM16_MONO) return SS_XFER_CODE_FORMAT;
    if (m->frame_count == 0 || m->frame_count > c->max_frames) return SS_XFER_CODE_LIMIT;
    if (m->sample_rate_hz < c->min_rate_hz || m->sample_rate_hz > c->max_rate_hz)
        return SS_XFER_CODE_LIMIT;
    if (m->tonal_mode == 0) {
        if (m->root_midi > 127u || m->root_cents < -99 || m->root_cents > 99) return SS_XFER_CODE_LIMIT;
    } else if (m->tonal_mode == 1) {
        if (m->root_midi != SS_XFER_UNPITCHED_ROOT || m->root_cents != 0) return SS_XFER_CODE_LIMIT;
    } else return SS_XFER_CODE_LIMIT;
    if (m->loop_mode == 0) {
        if (m->loop_start != 0 || m->loop_end != 0) return SS_XFER_CODE_LOOP;
    } else if (m->loop_mode == 1) {
        if (m->loop_end > m->frame_count || m->loop_start >= m->loop_end ||
            m->loop_end - m->loop_start < 2u) return SS_XFER_CODE_LOOP;
    } else return SS_XFER_CODE_LOOP;
    if (m->name_len == 0 || m->name_len > c->max_name_bytes ||
        !utf8_name_valid(p + SS_XFER_BEGIN_FIXED_BYTES, m->name_len)) return SS_XFER_CODE_NAME;
    ss_mem_copy(m->name, p + SS_XFER_BEGIN_FIXED_BYTES, m->name_len);
    m->name[m->name_len] = '\0';
    return SS_XFER_CODE_OK;
}

static ss_xfer_code_t map_store(ss_store_result_t r)
{
    switch (r) {
    case SS_STORE_NO_SPACE: return SS_XFER_CODE_NO_SPACE;
    case SS_STORE_BUSY: return SS_XFER_CODE_BUSY;
    case SS_STORE_CONFLICT: return SS_XFER_CODE_GENERATION;
    case SS_STORE_RANGE: return SS_XFER_CODE_LIMIT;
    case SS_STORE_CRC: return SS_XFER_CODE_TOTAL_CRC;
    default: return SS_XFER_CODE_STORE;
    }
}

/* Manifest del cable -> manifest persistible del almacén (mismos límites). */
static void store_manifest(const ss_xfer_manifest_t *m, ss_sample_store_manifest_t *out)
{
    ss_mem_set(out, 0, sizeof *out);
    ss_mem_copy(out->asset_id, m->asset_id, sizeof out->asset_id);
    out->loop_start = m->loop_start;
    out->loop_end = m->loop_end;
    out->root_cents = m->root_cents;
    out->format = m->format;
    out->tonal_mode = m->tonal_mode;
    out->loop_mode = m->loop_mode;
    out->root_midi = m->root_midi;
    out->name_len = m->name_len;
    ss_mem_copy(out->name, m->name, m->name_len);
}

static ss_xfer_result_t on_begin(ss_sample_transfer_t *rx, const frame_t *f,
    uint8_t *out, size_t cap, size_t *out_len)
{
    ss_xfer_manifest_t m;
    ss_sample_store_manifest_t persisted;
    ss_xfer_code_t code;
    ss_store_result_t r;
    uint32_t crc;
    if (f->session == 0) return reply(rx, f, 0, SS_XFER_CODE_SESSION, 0, out, cap, out_len);
    if (rx->state == SS_XFER_STATE_RECEIVING) {
        crc = ss_xfer_crc32(f->payload, f->len);
        if (f->session != rx->session)
            return reply(rx, f, 0, SS_XFER_CODE_STATE, 0, out, cap, out_len);
        if (f->seq == 0 && crc == rx->begin_crc32) {
            /* BEGIN repetido idéntico (ACK perdido): idempotente, cuenta reintento. */
            if (rx->consecutive_failures < UINT16_MAX) ++rx->consecutive_failures;
            if (rx->consecutive_failures > rx->config.retry_limit)
                return retryable(rx, f, SS_XFER_CODE_ABORTED, out, cap, out_len);
            return reply(rx, f, 1, SS_XFER_CODE_DUPLICATE, written(rx), out, cap, out_len);
        }
        return retryable(rx, f, SS_XFER_CODE_CONFLICT, out, cap, out_len);
    }
    if (rx->has_committed && f->session == rx->committed_session)
        return reply(rx, f, 0, SS_XFER_CODE_SESSION, 0, out, cap, out_len);
    if (f->seq != 0) return reply(rx, f, 0, SS_XFER_CODE_ORDER, 0, out, cap, out_len);
    code = parse_begin(rx, f, &m);
    if (code != SS_XFER_CODE_OK) return reply(rx, f, 0, code, 0, out, cap, out_len);
    /* Toda validación antes del primer efecto en el almacén. */
    store_manifest(&m, &persisted);
    r = ss_sample_store_begin_manifest(rx->store, m.expected_generation, m.frame_count,
                                       m.sample_rate_hz, m.total_crc32, &persisted);
    if (r == SS_STORE_CUT) {
        clear_session(rx);
        rx->state = SS_XFER_STATE_NEEDS_RECOVERY;
        return SS_XFER_CUT;
    }
    if (r != SS_STORE_OK) {
        uint64_t value = r == SS_STORE_CONFLICT ? active_generation(rx) : 0;
        return reply(rx, f, 0, map_store(r), value, out, cap, out_len);
    }
    clear_session(rx);
    rx->manifest = m;
    rx->session = f->session;
    rx->next_seq = 1;
    rx->begin_crc32 = ss_xfer_crc32(f->payload, f->len);
    rx->state = SS_XFER_STATE_RECEIVING;
    rx->last_code = SS_XFER_CODE_OK;
    return reply(rx, f, 1, SS_XFER_CODE_OK, 0, out, cap, out_len);
}

/* ------------------------------------------------------------ CHUNK */
static ss_xfer_result_t on_chunk(ss_sample_transfer_t *rx, const frame_t *f,
    uint8_t *out, size_t cap, size_t *out_len)
{
    const uint8_t *p = f->payload;
    uint64_t offset;
    uint32_t frames, crc, i;
    ss_store_result_t r;
    if (rx->state != SS_XFER_STATE_RECEIVING) return reply(rx, f, 0, SS_XFER_CODE_STATE, 0, out, cap, out_len);
    if (f->session != rx->session) return reply(rx, f, 0, SS_XFER_CODE_SESSION, 0, out, cap, out_len);
    if (f->len < SS_XFER_CHUNK_FIXED_BYTES) return retryable(rx, f, SS_XFER_CODE_LENGTH, out, cap, out_len);
    offset = get64(p);
    frames = get16(p + 8);
    crc = get32(p + 12);
    if (get16(p + 10) != 0 || f->len != SS_XFER_CHUNK_FIXED_BYTES + 2u * frames)
        return retryable(rx, f, SS_XFER_CODE_LENGTH, out, cap, out_len);
    if (frames == 0 || frames > rx->config.max_chunk_frames)
        return retryable(rx, f, SS_XFER_CODE_LIMIT, out, cap, out_len);
    if (ss_xfer_crc32(p + SS_XFER_CHUNK_FIXED_BYTES, 2u * frames) != crc)
        return retryable(rx, f, SS_XFER_CODE_CHUNK_CRC, out, cap, out_len);
    if (rx->next_seq > 1 && f->seq == rx->next_seq - 1) {
        if (offset == rx->last_chunk_offset && frames == rx->last_chunk_frames && crc == rx->last_chunk_crc32) {
            if (rx->consecutive_failures < UINT16_MAX) ++rx->consecutive_failures;
            if (rx->consecutive_failures > rx->config.retry_limit)
                return retryable(rx, f, SS_XFER_CODE_ABORTED, out, cap, out_len);
            rx->idle_ticks = 0;
            return reply(rx, f, 1, SS_XFER_CODE_DUPLICATE, written(rx), out, cap, out_len);
        }
        return retryable(rx, f, SS_XFER_CODE_CONFLICT, out, cap, out_len);
    }
    if (f->seq != rx->next_seq || offset != rx->written_frames)
        return retryable(rx, f, SS_XFER_CODE_ORDER, out, cap, out_len);
    if (offset > rx->manifest.frame_count || frames > rx->manifest.frame_count - offset)
        return retryable(rx, f, SS_XFER_CODE_LIMIT, out, cap, out_len);
    for (i = 0; i < frames; ++i)
        rx->scratch[i] = (int16_t)((int32_t)get16(p + SS_XFER_CHUNK_FIXED_BYTES + 2u * i) -
            ((get16(p + SS_XFER_CHUNK_FIXED_BYTES + 2u * i) & 0x8000u) ? 65536 : 0));
    r = ss_sample_store_write(rx->store, offset, rx->scratch, frames, crc);
    if (r == SS_STORE_CUT) {
        clear_session(rx);
        rx->state = SS_XFER_STATE_NEEDS_RECOVERY;
        return SS_XFER_CUT;
    }
    if (r != SS_STORE_OK) return retryable(rx, f, map_store(r), out, cap, out_len);
    rx->written_frames += frames;
    rx->last_chunk_offset = offset;
    rx->last_chunk_frames = frames;
    rx->last_chunk_crc32 = crc;
    ++rx->next_seq;
    rx->consecutive_failures = 0;
    rx->idle_ticks = 0;
    return reply(rx, f, 1, SS_XFER_CODE_OK, written(rx), out, cap, out_len);
}

/* ------------------------------------------------------------ FINISH/CANCEL */
static ss_xfer_result_t on_finish(ss_sample_transfer_t *rx, const frame_t *f,
    uint8_t *out, size_t cap, size_t *out_len)
{
    const uint8_t *p = f->payload;
    ss_store_result_t r;
    uint64_t generation;
    if (rx->state == SS_XFER_STATE_IDLE && rx->has_committed && f->session == rx->committed_session &&
        f->seq == rx->committed_seq)
        return reply(rx, f, 1, SS_XFER_CODE_DUPLICATE, rx->committed_generation, out, cap, out_len);
    if (rx->state != SS_XFER_STATE_RECEIVING) return reply(rx, f, 0, SS_XFER_CODE_STATE, 0, out, cap, out_len);
    if (f->session != rx->session) return reply(rx, f, 0, SS_XFER_CODE_SESSION, 0, out, cap, out_len);
    if (f->len != SS_XFER_FINISH_BYTES || get32(p + 12) != 0)
        return retryable(rx, f, SS_XFER_CODE_LENGTH, out, cap, out_len);
    if (f->seq != rx->next_seq) return retryable(rx, f, SS_XFER_CODE_ORDER, out, cap, out_len);
    if (get64(p) != rx->manifest.frame_count || get32(p + 8) != rx->manifest.total_crc32)
        return retryable(rx, f, SS_XFER_CODE_CONFLICT, out, cap, out_len);
    if (rx->written_frames != rx->manifest.frame_count)
        return retryable(rx, f, SS_XFER_CODE_INCOMPLETE, out, cap, out_len);
    r = ss_sample_store_verify(rx->store);
    if (r == SS_STORE_OK) r = ss_sample_store_commit(rx->store);
    if (r == SS_STORE_CUT) {
        clear_session(rx);
        rx->state = SS_XFER_STATE_NEEDS_RECOVERY;
        return SS_XFER_CUT;
    }
    if (r != SS_STORE_OK) {
        ss_xfer_code_t code = map_store(r);
        if (abort_candidate(rx, code) == SS_XFER_CUT) return SS_XFER_CUT;
        return reply(rx, f, 0, code, active_generation(rx), out, cap, out_len);
    }
    if (ss_sample_store_generation(rx->store, &generation) != SS_STORE_OK) generation = UINT64_MAX;
    rx->committed_session = rx->session;
    rx->committed_seq = f->seq;
    rx->committed_generation = generation;
    rx->has_committed = 1;
    clear_session(rx);
    rx->state = SS_XFER_STATE_IDLE;
    rx->last_code = SS_XFER_CODE_OK;
    return reply(rx, f, 1, SS_XFER_CODE_OK, generation, out, cap, out_len);
}

static ss_xfer_result_t on_cancel(ss_sample_transfer_t *rx, const frame_t *f,
    uint8_t *out, size_t cap, size_t *out_len)
{
    if (f->len != 0) return retryable(rx, f, SS_XFER_CODE_LENGTH, out, cap, out_len);
    if (rx->state == SS_XFER_STATE_RECEIVING) {
        if (f->session != rx->session) return reply(rx, f, 0, SS_XFER_CODE_SESSION, 0, out, cap, out_len);
        if (abort_candidate(rx, SS_XFER_CODE_CANCELLED) == SS_XFER_CUT) return SS_XFER_CUT;
        return reply(rx, f, 1, SS_XFER_CODE_OK, active_generation(rx), out, cap, out_len);
    }
    if (rx->has_committed && f->session == rx->committed_session)
        return reply(rx, f, 0, SS_XFER_CODE_ALREADY_COMMITTED, rx->committed_generation, out, cap, out_len);
    return reply(rx, f, 1, SS_XFER_CODE_OK, active_generation(rx), out, cap, out_len);
}

static ss_xfer_result_t on_hello(ss_sample_transfer_t *rx, const frame_t *f,
    uint8_t *out, size_t cap, size_t *out_len)
{
    uint8_t p[SS_XFER_CAPS_BYTES] = {0};
    const ss_xfer_config_t *c = &rx->config;
    if (f->len != 0) return retryable(rx, f, SS_XFER_CODE_LENGTH, out, cap, out_len);
    p[0] = (uint8_t)SS_XFER_VERSION_MAJOR;
    p[1] = (uint8_t)SS_XFER_VERSION_MINOR;
    p[2] = 1u << (SS_XFER_FORMAT_PCM16_MONO - 1u);
    p[3] = c->max_name_bytes;
    put16(p + 4, c->max_chunk_frames);
    put16(p + 6, c->retry_limit);
    put32(p + 8, c->min_rate_hz);
    put32(p + 12, c->max_rate_hz);
    put64(p + 16, c->max_frames);
    put32(p + 24, c->timeout_ticks);
    return ss_xfer_encode_frame(SS_XFER_CAPS, f->session, f->seq, p, sizeof p, out, cap, out_len);
}

static ss_xfer_result_t on_status(ss_sample_transfer_t *rx, const frame_t *f,
    uint8_t *out, size_t cap, size_t *out_len)
{
    uint8_t p[SS_XFER_STATUS_BYTES] = {0};
    ss_xfer_status_t s;
    if (f->len != 0) return retryable(rx, f, SS_XFER_CODE_LENGTH, out, cap, out_len);
    (void)ss_sample_transfer_status(rx, &s);
    p[0] = (uint8_t)s.state;
    p[1] = (uint8_t)s.last_code;
    put16(p + 2, s.consecutive_failures);
    put32(p + 4, s.session);
    put32(p + 8, s.next_seq);
    put64(p + 16, s.written_frames);
    put64(p + 24, s.total_frames);
    put64(p + 32, s.active_generation);
    return ss_xfer_encode_frame(SS_XFER_STATUS_REPLY, f->session, f->seq, p, sizeof p, out, cap, out_len);
}

/* ------------------------------------------------------------ entrada */
ss_xfer_result_t ss_sample_transfer_process(ss_sample_transfer_t *rx, const uint8_t *in, size_t in_len,
    uint8_t *out, size_t out_cap, size_t *out_len)
{
    frame_t f = {0};
    if (!rx_valid(rx) || (!in && in_len) || !out || !out_len || out_cap < SS_XFER_MAX_RESPONSE)
        return SS_XFER_INVALID;
    if (in_len && (uintptr_t)in < (uintptr_t)out + out_cap && (uintptr_t)out < (uintptr_t)in + in_len)
        return SS_XFER_INVALID;
    /* Validar longitud y CRC antes de confiar en cualquier campo. */
    if (in_len < SS_XFER_HEADER_BYTES + SS_XFER_TRAILER_BYTES || in_len > SS_XFER_MAX_FRAME ||
        (size_t)get16(in + 12) + SS_XFER_HEADER_BYTES + SS_XFER_TRAILER_BYTES != in_len ||
        ss_xfer_crc32(in, in_len - SS_XFER_TRAILER_BYTES) != get32(in + in_len - SS_XFER_TRAILER_BYTES))
        return retryable(rx, &f, SS_XFER_CODE_FRAME, out, out_cap, out_len);
    f.type = in[2];
    f.session = get32(in + 4);
    f.seq = get32(in + 8);
    f.len = get16(in + 12);
    f.payload = in + SS_XFER_HEADER_BYTES;
    /* Tras un corte simulado sólo STATUS responde hasta recover. */
    if (rx->state == SS_XFER_STATE_NEEDS_RECOVERY && !(f.type == SS_XFER_STATUS && f.len == 0 &&
        in[0] == SS_XFER_VERSION_MAJOR))
        return reply(rx, &f, 0, SS_XFER_CODE_STATE, 0, out, out_cap, out_len);
    if (in[0] != SS_XFER_VERSION_MAJOR || in[1] > SS_XFER_VERSION_MINOR)
        return retryable(rx, &f, SS_XFER_CODE_VERSION, out, out_cap, out_len);
    if (in[3] != 0 || get16(in + 14) != 0) return retryable(rx, &f, SS_XFER_CODE_FRAME, out, out_cap, out_len);
    switch (f.type) {
    case SS_XFER_HELLO: return on_hello(rx, &f, out, out_cap, out_len);
    case SS_XFER_BEGIN: return on_begin(rx, &f, out, out_cap, out_len);
    case SS_XFER_CHUNK: return on_chunk(rx, &f, out, out_cap, out_len);
    case SS_XFER_FINISH: return on_finish(rx, &f, out, out_cap, out_len);
    case SS_XFER_CANCEL: return on_cancel(rx, &f, out, out_cap, out_len);
    case SS_XFER_STATUS: return on_status(rx, &f, out, out_cap, out_len);
    default: return retryable(rx, &f, SS_XFER_CODE_TYPE, out, out_cap, out_len);
    }
}
