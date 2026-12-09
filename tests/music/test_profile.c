/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_profile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
#define CHECK(c) do { ++checks; if (!(c)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
    exit(EXIT_FAILURE); \
} } while (0)

#define MAXEV 4096u
static ss_music_profile_event_t buf[MAXEV], ref[MAXEV], base[MAXEV];

static ss_music_profile_request_t req(ss_music_profile_id_t p, uint8_t layer, uint8_t h,
                                      uint32_t seed, uint64_t anchor)
{
    ss_music_profile_request_t r;
    memset(&r, 0, sizeof r);
    r.profile = p;
    r.layer = layer;
    r.humanize_ticks = h;
    r.seed = seed;
    r.anchor_tick = anchor;
    return r;
}

static int same(const ss_music_profile_event_t *a, const ss_music_profile_event_t *b)
{
    return a->tick == b->tick && a->nominal_tick == b->nominal_tick &&
        a->cycle_index == b->cycle_index && a->gate_ticks == b->gate_ticks &&
        a->rel_pitch == b->rel_pitch && a->role == b->role && a->velocity == b->velocity &&
        a->accent == b->accent && a->index == b->index;
}

/* Emite [from,to) reanudando ante CAPACITY con bloques de cap eventos. */
static size_t emit_all(const ss_music_profile_request_t *r, uint64_t from, uint64_t to,
                       ss_music_profile_event_t *dst, size_t cap)
{
    size_t total = 0u;
    for (;;) {
        size_t n = 99u;
        uint64_t resume = 0u;
        ss_music_result_t res = ss_music_profile_emit(r, from, to, dst + total, cap, &n, &resume);
        CHECK(res == SS_MUSIC_OK || res == SS_MUSIC_CAPACITY);
        CHECK(n <= cap);
        total += n;
        CHECK(total <= MAXEV);
        if (res == SS_MUSIC_OK) { CHECK(resume == to); return total; }
        CHECK(resume >= from && resume < to);
        if (n > 0u) CHECK(resume > dst[total - 1u].tick);
        from = resume;
    }
}

static void test_info(void)
{
    static const ss_music_meter_t meters[] = {SS_MUSIC_6_8, SS_MUSIC_6_8, SS_MUSIC_3_4,
                                              SS_MUSIC_3_4, SS_MUSIC_2_4, SS_MUSIC_FREE};
    static const uint32_t anchors[] = {288u, 288u, 288u, 288u, 192u, 288u};
    ss_music_profile_info_t info;
    ss_music_profile_layer_info_t li;
    int p;
    uint8_t layer;
    for (p = SS_MUSIC_PROFILE_ZAMBA; p <= SS_MUSIC_PROFILE_LIBRE; ++p) {
        CHECK(ss_music_profile_info((ss_music_profile_id_t)p, &info) == SS_MUSIC_OK);
        CHECK(info.meter == meters[p - 1]);
        CHECK(info.anchor_ticks == anchors[p - 1]);
        CHECK(info.pulse == SS_MUSIC_QUARTER || info.pulse == SS_MUSIC_DOTTED_QUARTER);
        CHECK(info.default_bpm_milli >= 20000u && info.default_bpm_milli <= 300000u);
        CHECK(info.name && info.name[0] != '\0');
        for (layer = 0u; layer < SS_MUSIC_PROFILE_LAYERS; ++layer) {
            CHECK(ss_music_profile_layer((ss_music_profile_id_t)p, layer, &li) == SS_MUSIC_OK);
            if (li.count == 0u) { CHECK(li.cycle_ticks == 0u); continue; }
            CHECK(layer >= 1u && layer <= 3u); /* Sólo cuerdas y percusión. */
            CHECK(li.cycle_ticks % info.anchor_ticks == 0u);
        }
    }
    CHECK(ss_music_profile_info((ss_music_profile_id_t)0, &info) == SS_MUSIC_INVALID);
    CHECK(ss_music_profile_info((ss_music_profile_id_t)7, &info) == SS_MUSIC_INVALID);
    CHECK(ss_music_profile_info(SS_MUSIC_PROFILE_ZAMBA, NULL) == SS_MUSIC_INVALID);
    CHECK(ss_music_profile_layer(SS_MUSIC_PROFILE_ZAMBA, 6u, &li) == SS_MUSIC_INVALID);
    CHECK(ss_music_profile_layer(SS_MUSIC_PROFILE_ZAMBA, 1u, NULL) == SS_MUSIC_INVALID);
    /* Ninguna métrica igual para todos: hay al menos tres distintas. */
    CHECK(meters[0] != meters[2] && meters[2] != meters[4] && meters[4] != meters[5]);
}

/* Un ciclo sin humanizar: pertenencia, orden, rangos de datos. */
static void test_tables(void)
{
    int p;
    uint8_t layer;
    for (p = SS_MUSIC_PROFILE_ZAMBA; p <= SS_MUSIC_PROFILE_LIBRE; ++p) {
        for (layer = 0u; layer < SS_MUSIC_PROFILE_LAYERS; ++layer) {
            ss_music_profile_layer_info_t li;
            ss_music_profile_request_t r = req((ss_music_profile_id_t)p, layer, 0u, 1u, 5000u);
            size_t n, i;
            CHECK(ss_music_profile_layer((ss_music_profile_id_t)p, layer, &li) == SS_MUSIC_OK);
            n = emit_all(&r, 5000u, 5000u + 3u * (li.cycle_ticks ? li.cycle_ticks : 288u), buf, MAXEV);
            CHECK(n == 3u * li.count);
            for (i = 0u; i < n; ++i) {
                CHECK(buf[i].tick == buf[i].nominal_tick);
                CHECK(buf[i].tick - 5000u - buf[i].cycle_index * li.cycle_ticks < li.cycle_ticks);
                CHECK(buf[i].cycle_index == i / li.count);
                CHECK(buf[i].index == i % li.count);
                CHECK(buf[i].gate_ticks >= 1u);
                CHECK(buf[i].velocity >= 1u && buf[i].velocity <= 127u);
                CHECK(buf[i].role >= SS_MUSIC_ROLE_STRUM_DOWN && buf[i].role <= SS_MUSIC_ROLE_CAJA);
                CHECK(buf[i].role == SS_MUSIC_ROLE_BASS || buf[i].rel_pitch == 0);
                if (i > 0u) CHECK(buf[i].tick > buf[i - 1u].tick);
            }
        }
    }
}

typedef struct {
    ss_music_profile_id_t p;
    uint8_t layer;
    uint32_t n;
    uint16_t ticks[8];
} accents_t;

static void test_accents(void)
{
    static const accents_t want[] = {
        {SS_MUSIC_PROFILE_ZAMBA, 1u, 2u, {0u, 144u}},
        {SS_MUSIC_PROFILE_ZAMBA, 2u, 2u, {0u, 192u}},
        {SS_MUSIC_PROFILE_ZAMBA, 3u, 3u, {0u, 96u, 192u}},
        {SS_MUSIC_PROFILE_CHACARERA, 1u, 2u, {0u, 144u}},
        {SS_MUSIC_PROFILE_CHACARERA, 2u, 2u, {0u, 144u}},
        {SS_MUSIC_PROFILE_CHACARERA, 3u, 5u, {0u, 144u, 288u, 384u, 480u}},
        {SS_MUSIC_PROFILE_VIDALA, 1u, 2u, {0u, 192u}},
        {SS_MUSIC_PROFILE_VIDALA, 2u, 1u, {0u}},
        {SS_MUSIC_PROFILE_VIDALA, 3u, 3u, {0u, 96u, 192u}},
        {SS_MUSIC_PROFILE_BAGUALA, 3u, 3u, {0u, 96u, 192u}},
        {SS_MUSIC_PROFILE_HUAYNO, 1u, 1u, {0u}},
        {SS_MUSIC_PROFILE_HUAYNO, 2u, 1u, {0u}},
        {SS_MUSIC_PROFILE_HUAYNO, 3u, 1u, {0u}},
        {SS_MUSIC_PROFILE_LIBRE, 1u, 0u, {0u}},
        {SS_MUSIC_PROFILE_LIBRE, 2u, 0u, {0u}}
    };
    size_t w;
    for (w = 0u; w < sizeof want / sizeof want[0]; ++w) {
        ss_music_profile_layer_info_t li;
        ss_music_profile_request_t r = req(want[w].p, want[w].layer, 0u, 9u, 0u);
        size_t n, i;
        uint32_t found = 0u;
        unsigned min_acc = 128u, max_plain = 0u;
        CHECK(ss_music_profile_layer(want[w].p, want[w].layer, &li) == SS_MUSIC_OK);
        n = emit_all(&r, 0u, li.cycle_ticks, buf, MAXEV);
        for (i = 0u; i < n; ++i) {
            if (buf[i].accent) {
                CHECK(found < want[w].n);
                CHECK(buf[i].tick == want[w].ticks[found]);
                ++found;
                if (buf[i].velocity < min_acc) min_acc = buf[i].velocity;
            } else if (buf[i].velocity > max_plain) {
                max_plain = buf[i].velocity;
            }
        }
        CHECK(found == want[w].n);
        if (found > 0u) CHECK(min_acc > max_plain); /* El acento pesa más. */
    }
}

/* M04: capas con rejillas distintas y ciclos distintos, mismo ancla/compás. */
static void test_m04_cross(void)
{
    ss_music_profile_layer_info_t strum, drum;
    ss_music_profile_info_t info;
    ss_music_metric_position_t m;
    const uint64_t anchor = 777u;
    size_t n, i;
    ss_music_profile_request_t r;
    CHECK(ss_music_profile_info(SS_MUSIC_PROFILE_ZAMBA, &info) == SS_MUSIC_OK);
    CHECK(ss_music_profile_layer(SS_MUSIC_PROFILE_ZAMBA, 1u, &strum) == SS_MUSIC_OK);
    CHECK(ss_music_profile_layer(SS_MUSIC_PROFILE_ZAMBA, 3u, &drum) == SS_MUSIC_OK);
    CHECK(strum.accent_grid == SS_MUSIC_6_8 && drum.accent_grid == SS_MUSIC_3_4);
    CHECK(info.meter == SS_MUSIC_6_8);
    r = req(SS_MUSIC_PROFILE_ZAMBA, 3u, 0u, 1u, anchor);
    n = emit_all(&r, anchor, anchor + 288u * 100u, buf, MAXEV);
    for (i = 0u; i < n; ++i) {
        CHECK(ss_music_metric_at(info.meter, anchor, buf[i].tick, &m) == SS_MUSIC_OK);
        /* Acento 3/4 de la capa: 0/96/192; el compás global sigue en 6/8. */
        CHECK(buf[i].accent == (m.tick_in_bar % 96u == 0u));
        if (m.tick_in_bar == 96u || m.tick_in_bar == 192u) CHECK(!m.is_accent && buf[i].accent);
        if (m.tick_in_bar == 144u) CHECK(m.is_accent && !buf[i].accent);
        CHECK(m.bar_index == buf[i].cycle_index);
    }
    /* Chacarera: bombo de 576 contra rasguido de 288 con el mismo ancla. */
    CHECK(ss_music_profile_layer(SS_MUSIC_PROFILE_CHACARERA, 3u, &drum) == SS_MUSIC_OK);
    CHECK(ss_music_profile_layer(SS_MUSIC_PROFILE_CHACARERA, 1u, &strum) == SS_MUSIC_OK);
    CHECK(drum.cycle_ticks == 576u && strum.cycle_ticks == 288u);
    r = req(SS_MUSIC_PROFILE_CHACARERA, 3u, 0u, 1u, anchor);
    n = emit_all(&r, anchor, anchor + 576u * 10u, buf, MAXEV);
    CHECK(n == 120u);
    for (i = 0u; i < n; ++i) {
        CHECK(ss_music_metric_at(SS_MUSIC_6_8, anchor, buf[i].tick, &m) == SS_MUSIC_OK);
        CHECK(m.bar_index == buf[i].cycle_index * 2u + (buf[i].index >= 6u));
        if (m.bar_index % 2u == 1u) CHECK(buf[i].accent == (m.tick_in_bar % 96u == 0u));
        else CHECK(buf[i].accent == (m.tick_in_bar % 144u == 0u));
    }
}

/* Huayno v2: compás global 2/4, un ciclo por compás y célula conservada
 * (corchea + dos semicorcheas por negra en el rasguido). */
static void test_huayno_two_four(void)
{
    static const uint16_t cell[] = {0u, 48u, 72u, 96u, 144u, 168u};
    ss_music_profile_info_t info;
    ss_music_metric_position_t m;
    const uint64_t anchor = 321u;
    uint8_t layer;
    size_t n, i;
    ss_music_profile_request_t r = req(SS_MUSIC_PROFILE_HUAYNO, 1u, 0u, 5u, anchor);
    CHECK(ss_music_profile_info(SS_MUSIC_PROFILE_HUAYNO, &info) == SS_MUSIC_OK);
    CHECK(info.meter == SS_MUSIC_2_4 && info.anchor_ticks == 192u);
    n = emit_all(&r, anchor, anchor + 192u * 2u, buf, MAXEV);
    CHECK(n == 12u);
    for (i = 0u; i < n; ++i) CHECK(buf[i].tick - anchor == cell[i % 6u] + 192u * (i / 6u));
    for (layer = 1u; layer <= 3u; ++layer) {
        r = req(SS_MUSIC_PROFILE_HUAYNO, layer, 3u, 77u, anchor);
        n = emit_all(&r, anchor, anchor + 192u * 200u, buf, MAXEV);
        CHECK(n > 0u);
        for (i = 0u; i < n; ++i) {
            CHECK(ss_music_metric_at(info.meter, anchor, buf[i].tick, &m) == SS_MUSIC_OK);
            CHECK(m.bar_index == buf[i].cycle_index);
            if (buf[i].accent) CHECK(m.is_bar && buf[i].tick == buf[i].nominal_tick);
        }
    }
}

/* M05: libre declara FREE, sin BAR/BEAT ni acentos. */
static void test_m05_free(void)
{
    ss_music_profile_info_t info;
    ss_music_metric_position_t m;
    uint8_t layer;
    CHECK(ss_music_profile_info(SS_MUSIC_PROFILE_LIBRE, &info) == SS_MUSIC_OK);
    CHECK(info.meter == SS_MUSIC_FREE && info.anchor_ticks == SS_MUSIC_PROFILE_FREE_WINDOW);
    for (layer = 0u; layer < SS_MUSIC_PROFILE_LAYERS; ++layer) {
        ss_music_profile_request_t r = req(SS_MUSIC_PROFILE_LIBRE, layer, 3u, 42u, 13u);
        size_t n = emit_all(&r, 0u, 288u * 40u, buf, MAXEV), i;
        for (i = 0u; i < n; ++i) {
            CHECK(!buf[i].accent);
            CHECK(ss_music_metric_at(info.meter, 13u, buf[i].tick, &m) == SS_MUSIC_OK);
            CHECK(!m.is_bar && !m.is_beat && !m.is_accent && m.bar_index == 0u);
        }
    }
}

/* M14: humanización extrema ±3 en todos los perfiles, muchas semillas. */
static void test_m14_humanize(void)
{
    int p;
    uint32_t seed;
    unsigned moved = 0u, hist[7] = {0};
    for (p = SS_MUSIC_PROFILE_ZAMBA; p <= SS_MUSIC_PROFILE_LIBRE; ++p) {
        ss_music_profile_info_t info;
        uint8_t layer;
        CHECK(ss_music_profile_info((ss_music_profile_id_t)p, &info) == SS_MUSIC_OK);
        for (layer = 0u; layer < SS_MUSIC_PROFILE_LAYERS; ++layer) {
            for (seed = 0u; seed < 40u; ++seed) {
                const uint64_t anchor = 1000u + seed;
                ss_music_profile_request_t r = req((ss_music_profile_id_t)p, layer, 3u,
                                                   seed * 2654435761u, anchor);
                ss_music_profile_request_t r0 = r;
                size_t n, n0, i;
                r0.humanize_ticks = 0u;
                n = emit_all(&r, anchor, anchor + 576u * 6u, buf, MAXEV);
                n0 = emit_all(&r0, anchor, anchor + 576u * 6u, ref, MAXEV);
                CHECK(n == n0); /* Mismo conjunto de ataques: nada cruza el borde. */
                for (i = 0u; i < n; ++i) {
                    int64_t d = (int64_t)(buf[i].tick - buf[i].nominal_tick);
                    uint64_t bar = (buf[i].nominal_tick - anchor) / info.anchor_ticks;
                    CHECK(buf[i].nominal_tick == ref[i].tick);
                    CHECK(d >= -3 && d <= 3);
                    ++hist[d + 3];
                    if (d != 0) ++moved;
                    if ((buf[i].nominal_tick - anchor) % info.anchor_ticks == 0u) CHECK(d == 0);
                    else CHECK((buf[i].tick - anchor) % info.anchor_ticks != 0u);
                    CHECK((buf[i].tick - anchor) / info.anchor_ticks == bar);
                    CHECK(buf[i].gate_ticks >= 1u);
                    if (d > 0 && ref[i].gate_ticks > (uint32_t)d)
                        CHECK(buf[i].tick + buf[i].gate_ticks == ref[i].tick + ref[i].gate_ticks);
                    if (d <= 0) CHECK(buf[i].gate_ticks == ref[i].gate_ticks);
                    /* Velocidad humanizada aparte del tick: cota +-2h y misma
                     * base que la tabla (ref con h=0). */
                    {
                        int vel_d = (int)buf[i].velocity - (int)ref[i].velocity;
                        CHECK(vel_d >= -(int)(2u * r.humanize_ticks) &&
                              vel_d <= (int)(2u * r.humanize_ticks));
                        CHECK(buf[i].velocity >= 1u && buf[i].velocity <= 127u);
                    }
                    CHECK(buf[i].role == ref[i].role);
                    if (i > 0u) CHECK(buf[i].tick > buf[i - 1u].tick);
                }
            }
        }
    }
    CHECK(moved > 1000u);
    CHECK(hist[0] > 0u && hist[6] > 0u); /* Alcanza ±3. */
}

/* Determinismo: misma semilla => mismo resultado con cualquier partición. */
static void test_partitions(void)
{
    static const uint64_t blocks[] = {1u, 31u, 64u, 127u, 288u};
    int p;
    for (p = SS_MUSIC_PROFILE_ZAMBA; p <= SS_MUSIC_PROFILE_LIBRE; ++p) {
        uint8_t layer;
        for (layer = 1u; layer <= 3u; ++layer) {
            const uint64_t from = 0u, to = 288u * 24u + 17u;
            ss_music_profile_request_t r = req((ss_music_profile_id_t)p, layer, 3u, 0xC0FFEEu, 500u);
            size_t n = emit_all(&r, from, to, ref, MAXEV), b, i;
            for (b = 0u; b < sizeof blocks / sizeof blocks[0]; ++b) {
                size_t total = 0u;
                uint64_t t;
                for (t = from; t < to; t += blocks[b]) {
                    uint64_t end = t + blocks[b] < to ? t + blocks[b] : to;
                    total += emit_all(&r, t, end, buf + total, 5u);
                }
                CHECK(total == n);
                for (i = 0u; i < n; ++i) CHECK(same(&buf[i], &ref[i]));
            }
        }
    }
}

static void test_seeds(void)
{
    ss_music_profile_request_t a = req(SS_MUSIC_PROFILE_ZAMBA, 1u, 3u, 0u, 0u);
    ss_music_profile_request_t b = a, c = a, d = a;
    size_t na, nb, i;
    int differs = 0;
    b.seed = UINT32_C(0x6D2B79F5);
    c.seed = 12345u;
    d.layer = 3u;
    na = emit_all(&a, 0u, 288u * 50u, ref, MAXEV);
    nb = emit_all(&b, 0u, 288u * 50u, buf, MAXEV);
    CHECK(na == nb);
    for (i = 0u; i < na; ++i) CHECK(same(&ref[i], &buf[i])); /* Semilla cero sustituida. */
    nb = emit_all(&c, 0u, 288u * 50u, buf, MAXEV);
    CHECK(na == nb);
    for (i = 0u; i < na; ++i) differs |= ref[i].tick != buf[i].tick;
    CHECK(differs);
    /* Repetible. */
    nb = emit_all(&c, 0u, 288u * 50u, ref, MAXEV);
    for (i = 0u; i < nb; ++i) CHECK(same(&ref[i], &buf[i]));
    (void)d;
}

/* M16: humanización de velocity v3, independiente de la partición. */
static void test_m16_velocity(void)
{
    static const uint64_t blocks[] = {1u, 31u, 64u, 127u, 288u};
    int p;
    uint8_t layer;
    for (p = SS_MUSIC_PROFILE_ZAMBA; p <= SS_MUSIC_PROFILE_LIBRE; ++p) {
        for (layer = 1u; layer <= 3u; ++layer) {
            const uint64_t from = 0u, to = 288u * 37u + 11u;
            ss_music_profile_layer_info_t li;
            ss_music_profile_request_t r = req((ss_music_profile_id_t)p, layer, 3u, 0xBEEFu, 0u);
            ss_music_profile_request_t flat = r;
            size_t n, nf, b, i;
            unsigned moved_vel = 0u, moved_seed = 0u;
            CHECK(ss_music_profile_layer((ss_music_profile_id_t)p, layer, &li) == SS_MUSIC_OK);
            if (li.count == 0u) continue; /* Capa sin patrón en este perfil. */
            flat.humanize_ticks = 0u;
            n = emit_all(&r, from, to, ref, MAXEV);
            nf = emit_all(&flat, from, to, base, MAXEV);
            CHECK(n == nf && n > 0u); /* La humanización no pierde ni agrega ataques. */
            for (i = 0u; i < n; ++i) {
                int dv = (int)ref[i].velocity - (int)base[i].velocity;
                CHECK(ref[i].nominal_tick == base[i].tick);
                CHECK(ref[i].velocity >= 1u && ref[i].velocity <= 127u);
                CHECK(dv >= -(int)SS_MUSIC_PROFILE_VELOCITY_HUMANIZE_MAX &&
                      dv <= (int)SS_MUSIC_PROFILE_VELOCITY_HUMANIZE_MAX);
                CHECK(ref[i].role == base[i].role && ref[i].accent == base[i].accent);
                CHECK(ref[i].gate_ticks >= 1u); /* Todo ataque tiene off representable. */
                if (dv != 0) ++moved_vel;
                if (i > 0u) CHECK(ref[i].tick > ref[i - 1u].tick);
            }
            CHECK(moved_vel > 0u); /* La cota no deja la velocity sin humanizar. */
            /* Independencia de partición con capacidad 5 y reanudación. */
            for (b = 0u; b < sizeof blocks / sizeof blocks[0]; ++b) {
                size_t total = 0u;
                uint64_t t;
                for (t = from; t < to; t += blocks[b]) {
                    uint64_t end = t + blocks[b] < to ? t + blocks[b] : to;
                    total += emit_all(&r, t, end, buf + total, 5u);
                }
                CHECK(total == n);
                for (i = 0u; i < n; ++i) {
                    CHECK(same(&buf[i], &ref[i]));
                    CHECK(buf[i].nominal_tick == base[i].tick);
                }
            }
            /* Otra semilla cambia al menos una velocity (con igual conjunto). */
            r.seed = 0x51EEDu;
            CHECK(emit_all(&r, from, to, buf, MAXEV) == n);
            for (i = 0u; i < n; ++i)
                if (buf[i].velocity != ref[i].velocity) ++moved_seed;
            CHECK(moved_seed > 0u);
        }
    }
    /* La prioridad de acento por capa se conserva con la humanización máxima. */
    for (p = SS_MUSIC_PROFILE_ZAMBA; p <= SS_MUSIC_PROFILE_LIBRE; ++p) {
        for (layer = 1u; layer <= 3u; ++layer) {
            ss_music_profile_layer_info_t li;
            ss_music_profile_request_t r = req((ss_music_profile_id_t)p, layer, 3u, 123u, 0u);
            size_t n, i, cycle;
            unsigned min_acc = 128u, max_plain = 0u;
            CHECK(ss_music_profile_layer((ss_music_profile_id_t)p, layer, &li) == SS_MUSIC_OK);
            if (li.count == 0u) continue;
            cycle = li.cycle_ticks;
            n = emit_all(&r, 0u, cycle * 3u, buf, MAXEV);
            for (i = 0u; i < n; ++i) {
                if (buf[i].accent) { if (buf[i].velocity < min_acc) min_acc = buf[i].velocity; }
                else if (buf[i].velocity > max_plain) max_plain = buf[i].velocity;
            }
            CHECK(min_acc > max_plain);
        }
    }
}

static void test_capacity(void)
{
    ss_music_profile_request_t r = req(SS_MUSIC_PROFILE_ZAMBA, 1u, 0u, 1u, 0u);
    size_t n = 77u;
    uint64_t resume = 77u;
    CHECK(ss_music_profile_emit(&r, 0u, 288u, buf, 3u, &n, &resume) == SS_MUSIC_CAPACITY);
    CHECK(n == 3u && resume == 144u);
    CHECK(buf[0].tick == 0u && buf[1].tick == 48u && buf[2].tick == 96u);
    CHECK(ss_music_profile_emit(&r, resume, 288u, buf, 3u, &n, &resume) == SS_MUSIC_OK);
    CHECK(n == 3u && resume == 288u && buf[0].tick == 144u && buf[2].tick == 240u);
    CHECK(ss_music_profile_emit(&r, 0u, 288u, NULL, 0u, &n, &resume) == SS_MUSIC_CAPACITY);
    CHECK(n == 0u && resume == 0u);
    /* Rango sin ataques no necesita buffer. */
    CHECK(ss_music_profile_emit(&r, 1u, 48u, NULL, 0u, &n, &resume) == SS_MUSIC_OK);
    CHECK(n == 0u && resume == 48u);
    /* Exactamente lleno: OK, no CAPACITY. */
    CHECK(ss_music_profile_emit(&r, 0u, 288u, buf, 6u, &n, &resume) == SS_MUSIC_OK);
    CHECK(n == 6u);
}

static void test_invalid(void)
{
    ss_music_profile_request_t r = req(SS_MUSIC_PROFILE_ZAMBA, 1u, 0u, 1u, 0u), bad;
    size_t n = 55u;
    uint64_t resume = 66u;
    CHECK(ss_music_profile_emit(NULL, 0u, 10u, buf, 4u, &n, &resume) == SS_MUSIC_INVALID);
    CHECK(ss_music_profile_emit(&r, 0u, 10u, buf, 4u, NULL, &resume) == SS_MUSIC_INVALID);
    CHECK(ss_music_profile_emit(&r, 0u, 10u, buf, 4u, &n, NULL) == SS_MUSIC_INVALID);
    CHECK(ss_music_profile_emit(&r, 0u, 10u, NULL, 4u, &n, &resume) == SS_MUSIC_INVALID);
    bad = r; bad.profile = (ss_music_profile_id_t)0;
    CHECK(ss_music_profile_emit(&bad, 0u, 10u, buf, 4u, &n, &resume) == SS_MUSIC_INVALID);
    bad.profile = (ss_music_profile_id_t)7;
    CHECK(ss_music_profile_emit(&bad, 0u, 10u, buf, 4u, &n, &resume) == SS_MUSIC_INVALID);
    bad = r; bad.layer = 6u;
    CHECK(ss_music_profile_emit(&bad, 0u, 10u, buf, 4u, &n, &resume) == SS_MUSIC_INVALID);
    bad = r; bad.humanize_ticks = 4u;
    CHECK(ss_music_profile_emit(&bad, 0u, 10u, buf, 4u, &n, &resume) == SS_MUSIC_RANGE);
    CHECK(ss_music_profile_emit(&r, 11u, 10u, buf, 4u, &n, &resume) == SS_MUSIC_RANGE);
    CHECK(n == 55u && resume == 66u); /* Salidas intactas. */
    /* Capas sin patrón: OK vacío. */
    bad = r; bad.layer = 0u;
    CHECK(ss_music_profile_emit(&bad, 0u, 1000u, buf, 4u, &n, &resume) == SS_MUSIC_OK && n == 0u);
    bad = req(SS_MUSIC_PROFILE_BAGUALA, 1u, 3u, 1u, 0u);
    CHECK(ss_music_profile_emit(&bad, 0u, UINT64_MAX, buf, 4u, &n, &resume) == SS_MUSIC_OK && n == 0u);
    /* Rango vacío y rango antes del ancla. */
    CHECK(ss_music_profile_emit(&r, 10u, 10u, buf, 4u, &n, &resume) == SS_MUSIC_OK && n == 0u);
    r.anchor_tick = 1000u;
    CHECK(ss_music_profile_emit(&r, 0u, 1000u, buf, 4u, &n, &resume) == SS_MUSIC_OK && n == 0u);
    CHECK(ss_music_profile_emit(&r, 0u, 1001u, buf, 4u, &n, &resume) == SS_MUSIC_OK);
    CHECK(n == 1u && buf[0].tick == 1000u);
}

static void test_uint64_edge(void)
{
    int p;
    for (p = SS_MUSIC_PROFILE_ZAMBA; p <= SS_MUSIC_PROFILE_LIBRE; ++p) {
        uint8_t layer;
        for (layer = 1u; layer <= 3u; ++layer) {
            ss_music_profile_layer_info_t li;
            const uint64_t anchor = UINT64_MAX - 2000u;
            ss_music_profile_request_t r = req((ss_music_profile_id_t)p, layer, 3u, 7u, anchor);
            size_t n, i, n2 = 0u;
            uint64_t t;
            CHECK(ss_music_profile_layer((ss_music_profile_id_t)p, layer, &li) == SS_MUSIC_OK);
            n = emit_all(&r, 0u, UINT64_MAX, ref, MAXEV);
            if (li.count) CHECK(n > 0u);
            for (i = 0u; i < n; ++i) {
                CHECK(ref[i].tick >= anchor && ref[i].tick < UINT64_MAX);
                if (i > 0u) CHECK(ref[i].tick > ref[i - 1u].tick);
            }
            for (t = anchor; t < UINT64_MAX; t += t < UINT64_MAX - 127u ? 127u : UINT64_MAX - t) {
                uint64_t end = t < UINT64_MAX - 127u ? t + 127u : UINT64_MAX;
                n2 += emit_all(&r, t, end, buf + n2, 2u);
            }
            CHECK(n2 == n);
            for (i = 0u; i < n; ++i) CHECK(same(&buf[i], &ref[i]));
        }
    }
    {
        /* Ancla justo antes del máximo: sólo el ataque en el ancla cabe. */
        ss_music_profile_request_t r = req(SS_MUSIC_PROFILE_ZAMBA, 1u, 3u, 7u, UINT64_MAX - 5u);
        size_t n;
        uint64_t resume;
        CHECK(ss_music_profile_emit(&r, 0u, UINT64_MAX, buf, 8u, &n, &resume) == SS_MUSIC_OK);
        CHECK(n == 1u && buf[0].tick == UINT64_MAX - 5u && resume == UINT64_MAX);
        r.anchor_tick = UINT64_MAX;
        CHECK(ss_music_profile_emit(&r, 0u, UINT64_MAX, buf, 8u, &n, &resume) == SS_MUSIC_OK);
        CHECK(n == 0u);
    }
}

int main(void)
{
    test_info();
    test_tables();
    test_accents();
    test_m04_cross();
    test_huayno_two_four();
    test_m05_free();
    test_m14_humanize();
    test_partitions();
    test_seeds();
    test_m16_velocity();
    test_capacity();
    test_invalid();
    test_uint64_edge();
    printf("profile: checks=%u failures=0\n", checks);
    return EXIT_SUCCESS;
}
