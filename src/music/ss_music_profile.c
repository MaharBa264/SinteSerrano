/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_profile.h"

/* Tablas v2: PROPUESTA PENDIENTE DE ESCUCHA HUMANA (docs/research/f2-profiles.md).
 * Ticks PPQN96: corchea 48, semicorchea 24, compás 3/4 o 6/8 = 288, 2/4 = 192. */

typedef struct {
    uint16_t offset;
    uint16_t gate;
    int8_t rel_pitch;
    uint8_t role;
    uint8_t velocity;
    uint8_t accent;
} step_t;

typedef struct {
    const step_t *steps;
    uint8_t count;
    uint16_t cycle;
    ss_music_meter_t grid;
} layer_t;

typedef struct {
    ss_music_profile_info_t info;
    layer_t layers[SS_MUSIC_PROFILE_LAYERS];
} profile_t;

#define DN SS_MUSIC_ROLE_STRUM_DOWN
#define UP SS_MUSIC_ROLE_STRUM_UP
#define CH SS_MUSIC_ROLE_CHASQUIDO
#define BA SS_MUSIC_ROLE_BASS
#define PA SS_MUSIC_ROLE_PARCHE
#define AR SS_MUSIC_ROLE_ARO
#define CJ SS_MUSIC_ROLE_CAJA
#define N_OF(a) ((uint8_t)(sizeof(a) / sizeof((a)[0])))
#define LAYER(a, c, g) {a, N_OF(a), c, g}
#define NONE {0, 0u, 0u, SS_MUSIC_FREE}

/* Zamba: rasguido en 6/8 (chasquido en la 4.a corchea), bajo y parche en 3/4. */
static const step_t zamba_strum[] = {
    {0u, 40u, 0, DN, 96u, 1u}, {48u, 20u, 0, UP, 64u, 0u}, {96u, 40u, 0, DN, 72u, 0u},
    {144u, 16u, 0, CH, 110u, 1u}, {192u, 20u, 0, UP, 64u, 0u}, {240u, 40u, 0, DN, 72u, 0u}
};
static const step_t zamba_bass[] = {{0u, 136u, 0, BA, 100u, 1u}, {192u, 90u, -5, BA, 80u, 1u}};
static const step_t zamba_drum[] = {
    {0u, 40u, 0, PA, 112u, 1u}, {48u, 24u, 0, AR, 56u, 0u}, {96u, 40u, 0, PA, 92u, 1u},
    {144u, 24u, 0, AR, 70u, 0u}, {192u, 40u, 0, PA, 92u, 1u}, {240u, 24u, 0, AR, 56u, 0u}
};

/* Chacarera: rasguido 6/8; bombo de dos compases 6/8 | 3/4 (ciclo 576). */
static const step_t chacarera_strum[] = {
    {0u, 40u, 0, DN, 100u, 1u}, {48u, 20u, 0, DN, 70u, 0u}, {96u, 20u, 0, UP, 66u, 0u},
    {144u, 16u, 0, CH, 112u, 1u}, {192u, 40u, 0, DN, 74u, 0u}, {240u, 20u, 0, UP, 66u, 0u}
};
static const step_t chacarera_bass[] = {{0u, 130u, 0, BA, 100u, 1u}, {144u, 130u, -5, BA, 84u, 1u}};
static const step_t chacarera_drum[] = {
    {0u, 40u, 0, PA, 112u, 1u}, {48u, 24u, 0, AR, 56u, 0u}, {96u, 24u, 0, AR, 60u, 0u},
    {144u, 40u, 0, PA, 100u, 1u}, {192u, 24u, 0, AR, 56u, 0u}, {240u, 24u, 0, AR, 60u, 0u},
    {288u, 40u, 0, PA, 108u, 1u}, {336u, 24u, 0, AR, 56u, 0u}, {384u, 40u, 0, PA, 96u, 1u},
    {432u, 24u, 0, AR, 60u, 0u}, {480u, 40u, 0, PA, 96u, 1u}, {528u, 24u, 0, AR, 56u, 0u}
};

/* Vidala: 3/4 lento, caja con anacrusa suave, rasguido escaso. */
static const step_t vidala_strum[] = {{0u, 180u, 0, DN, 78u, 1u}, {192u, 80u, 0, UP, 62u, 1u}};
static const step_t vidala_bass[] = {{0u, 270u, 0, BA, 88u, 1u}};
static const step_t vidala_drum[] = {
    {0u, 40u, 0, CJ, 108u, 1u}, {96u, 32u, 0, CJ, 72u, 1u},
    {192u, 32u, 0, CJ, 76u, 1u}, {240u, 24u, 0, CJ, 52u, 0u}
};

/* Baguala: sólo caja, golpe regular por negra (voz y caja). */
static const step_t baguala_drum[] = {
    {0u, 40u, 0, CJ, 104u, 1u}, {96u, 40u, 0, CJ, 88u, 1u}, {192u, 40u, 0, CJ, 88u, 1u}
};

/* Huayno: binario en 2/4 (192 ticks, acentos 0/96). Célula por negra:
 * corchea + dos semicorcheas. Desde v2 un ciclo es un compás de 2/4; v1 lo
 * escribía dos veces dentro de un 4/4 de 384 ticks (ADR-0003 punto 2). */
static const step_t huayno_strum[] = {
    {0u, 40u, 0, DN, 100u, 1u}, {48u, 20u, 0, UP, 60u, 0u}, {72u, 20u, 0, DN, 64u, 0u},
    {96u, 40u, 0, DN, 84u, 0u}, {144u, 20u, 0, UP, 60u, 0u}, {168u, 20u, 0, DN, 64u, 0u}
};
static const step_t huayno_bass[] = {{0u, 90u, 0, BA, 96u, 1u}, {96u, 90u, -5, BA, 76u, 0u}};
static const step_t huayno_drum[] = {
    {0u, 40u, 0, PA, 108u, 1u}, {96u, 30u, 0, PA, 80u, 0u}, {144u, 20u, 0, AR, 60u, 0u}
};

/* Libre: sin compás; ventana de 288 ticks sólo como referencia, sin acentos. */
static const step_t libre_strum[] = {{0u, 200u, 0, DN, 72u, 0u}, {120u, 140u, 0, UP, 58u, 0u}};
static const step_t libre_bass[] = {{0u, 280u, 0, BA, 70u, 0u}};

static const profile_t profiles[] = {
    {{SS_MUSIC_6_8, SS_MUSIC_DOTTED_QUARTER, 54000u, 288u, "Zamba"},
     {NONE, LAYER(zamba_strum, 288u, SS_MUSIC_6_8), LAYER(zamba_bass, 288u, SS_MUSIC_3_4),
      LAYER(zamba_drum, 288u, SS_MUSIC_3_4), NONE, NONE}},
    {{SS_MUSIC_6_8, SS_MUSIC_DOTTED_QUARTER, 80000u, 288u, "Chacarera"},
     {NONE, LAYER(chacarera_strum, 288u, SS_MUSIC_6_8), LAYER(chacarera_bass, 288u, SS_MUSIC_6_8),
      LAYER(chacarera_drum, 576u, SS_MUSIC_6_8), NONE, NONE}},
    {{SS_MUSIC_3_4, SS_MUSIC_QUARTER, 66000u, 288u, "Vidala"},
     {NONE, LAYER(vidala_strum, 288u, SS_MUSIC_3_4), LAYER(vidala_bass, 288u, SS_MUSIC_3_4),
      LAYER(vidala_drum, 288u, SS_MUSIC_3_4), NONE, NONE}},
    {{SS_MUSIC_3_4, SS_MUSIC_QUARTER, 60000u, 288u, "Baguala"},
     {NONE, NONE, NONE, LAYER(baguala_drum, 288u, SS_MUSIC_3_4), NONE, NONE}},
    {{SS_MUSIC_2_4, SS_MUSIC_QUARTER, 100000u, 192u, "Huayno"},
     {NONE, LAYER(huayno_strum, 192u, SS_MUSIC_2_4), LAYER(huayno_bass, 192u, SS_MUSIC_2_4),
      LAYER(huayno_drum, 192u, SS_MUSIC_2_4), NONE, NONE}},
    {{SS_MUSIC_FREE, SS_MUSIC_QUARTER, 60000u, SS_MUSIC_PROFILE_FREE_WINDOW, "Libre"},
     {NONE, LAYER(libre_strum, 288u, SS_MUSIC_FREE), LAYER(libre_bass, 288u, SS_MUSIC_FREE),
      NONE, NONE, NONE}}
};

static const uint32_t layer_salt[SS_MUSIC_PROFILE_LAYERS] = {
    UINT32_C(0x9E3779B9), UINT32_C(0x3C6EF372), UINT32_C(0xDAA66D2B),
    UINT32_C(0x78DDE6E4), UINT32_C(0x1715609D), UINT32_C(0xB54CDA56)
};

static const profile_t *find(ss_music_profile_id_t id)
{
    if (id < SS_MUSIC_PROFILE_ZAMBA || id > SS_MUSIC_PROFILE_LIBRE) return 0;
    return &profiles[(unsigned)id - 1u];
}

ss_music_result_t ss_music_profile_info(ss_music_profile_id_t profile,
                                        ss_music_profile_info_t *out)
{
    const profile_t *p = find(profile);
    if (!p || !out) return SS_MUSIC_INVALID;
    *out = p->info;
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_profile_layer(ss_music_profile_id_t profile, uint8_t layer,
                                         ss_music_profile_layer_info_t *out)
{
    const profile_t *p = find(profile);
    const layer_t *l;
    if (!p || !out || layer >= SS_MUSIC_PROFILE_LAYERS) return SS_MUSIC_INVALID;
    l = &p->layers[layer];
    out->cycle_ticks = l->count ? l->cycle : 0u;
    out->count = l->count;
    out->accent_grid = l->grid;
    return SS_MUSIC_OK;
}

/* Mezclador de 32 bits ("lowbias32", C. Wellons, hash-prospector, dominio
 * público); sólo deriva el estado inicial por (ciclo, índice). */
static uint32_t mix32(uint32_t x)
{
    x ^= x >> 16;
    x *= UINT32_C(0x7FEB352D);
    x ^= x >> 15;
    x *= UINT32_C(0x846CA68B);
    x ^= x >> 16;
    return x;
}

static uint32_t xorshift32(uint32_t *state)
{
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

/* Desplazamiento en [-back, fwd], uniforme por rechazo. Tras 16 rechazos
 * (probabilidad < 2^-400) devuelve 0 de forma determinista. */
static int32_t draw(uint32_t seed, uint8_t layer, uint64_t cycle, uint32_t index,
                    uint32_t back, uint32_t fwd)
{
    uint32_t span = back + fwd + 1u, limit, state, tries;
    if (span == 1u) return 0;
    state = (seed != 0u ? seed : UINT32_C(0x6D2B79F5)) ^ layer_salt[layer];
    if (state == 0u) state = UINT32_C(0x6D2B79F5);
    state = mix32(state ^ mix32((uint32_t)cycle ^ mix32((uint32_t)(cycle >> 32) ^ mix32(index))));
    if (state == 0u) state = UINT32_C(0x6D2B79F5);
    limit = UINT32_MAX - (UINT32_MAX % span) - 1u; /* Acepta x <= limit. */
    for (tries = 0u; tries < 16u; ++tries) {
        uint32_t x = xorshift32(&state);
        if (x <= limit) return (int32_t)(x % span) - (int32_t)back;
    }
    return 0;
}

/* Desplazamiento de velocity en [-bound, bound]. Dominio propio (constante
 * 0xA5A5F00D) para no correlacionar con el desplazamiento de tick: el resultado
 * depende sólo de (seed, capa, ciclo, índice), igual que draw(). */
static int32_t draw_velocity(uint32_t seed, uint8_t layer, uint64_t cycle,
                             uint32_t index, uint32_t bound)
{
    uint32_t span = 2u * bound + 1u, limit, state, tries;
    if (bound == 0u) return 0;
    state = (seed != 0u ? seed : UINT32_C(0x6D2B79F5)) ^ layer_salt[layer];
    state ^= UINT32_C(0xA5A5F00D); /* Stream distinto al de la humanización de tick. */
    if (state == 0u) state = UINT32_C(0x6D2B79F5);
    state = mix32(state ^ mix32((uint32_t)cycle ^ mix32((uint32_t)(cycle >> 32) ^ mix32(index))));
    if (state == 0u) state = UINT32_C(0x6D2B79F5);
    limit = UINT32_MAX - (UINT32_MAX % span) - 1u;
    for (tries = 0u; tries < 16u; ++tries) {
        uint32_t x = xorshift32(&state);
        if (x <= limit) return (int32_t)(x % span) - (int32_t)bound;
    }
    return 0;
}

/* Velocity humanizada 1..127; cota +-2*humanize_ticks. */
static uint8_t humanized_velocity(uint32_t seed, uint8_t layer, uint64_t cycle,
                                  uint32_t index, uint8_t base, uint8_t humanize_ticks)
{
    int32_t v = (int32_t)base +
        draw_velocity(seed, layer, cycle, index, 2u * (uint32_t)humanize_ticks);
    if (v < 1) v = 1;
    if (v > 127) v = 127;
    return (uint8_t)v;
}

static uint32_t min_u32(uint32_t a, uint32_t b) { return a < b ? a : b; }

/* Límites de humanización: no mover anclas, no salir del compás/ventana,
 * y no alcanzar al vecino (cada uno se mueve < media brecha). */
static void limits(const layer_t *l, uint32_t bar, uint32_t n, uint32_t i,
                   uint32_t *back, uint32_t *fwd)
{
    uint32_t o = l->steps[i].offset, pos = o % bar, gap_prev, gap_next;
    if (pos == 0u || n == 0u || *back == 0u) { *back = 0u; *fwd = 0u; return; }
    gap_prev = i > 0u ? o - l->steps[i - 1u].offset
                      : o + l->cycle - l->steps[n - 1u].offset;
    gap_next = i + 1u < n ? l->steps[i + 1u].offset - o
                          : l->steps[0].offset + l->cycle - o;
    *back = min_u32(min_u32(*back, pos - 1u), (gap_prev - 1u) / 2u);
    *fwd = min_u32(min_u32(*fwd, bar - pos - 1u), (gap_next - 1u) / 2u);
}

ss_music_result_t ss_music_profile_emit(const ss_music_profile_request_t *request,
                                        uint64_t from_tick, uint64_t to_tick,
                                        ss_music_profile_event_t *out, size_t capacity,
                                        size_t *count, uint64_t *resume_tick)
{
    const profile_t *p;
    const layer_t *l;
    uint64_t k, k1;
    size_t written = 0u;
    if (!request || !count || !resume_tick || (!out && capacity != 0u)) return SS_MUSIC_INVALID;
    p = find(request->profile);
    if (!p || request->layer >= SS_MUSIC_PROFILE_LAYERS) return SS_MUSIC_INVALID;
    if (from_tick > to_tick || request->humanize_ticks > SS_MUSIC_PROFILE_HUMANIZE_MAX)
        return SS_MUSIC_RANGE;
    l = &p->layers[request->layer];
    if (from_tick < request->anchor_tick) from_tick = request->anchor_tick;
    if (l->count == 0u || from_tick >= to_tick) {
        *count = 0u;
        *resume_tick = to_tick;
        return SS_MUSIC_OK;
    }
    k = (from_tick - request->anchor_tick) / l->cycle;
    k1 = (to_tick - 1u - request->anchor_tick) / l->cycle;
    for (; k <= k1; ++k) {
        uint64_t start = request->anchor_tick + k * l->cycle; /* <= to-1: sin wrap. */
        uint32_t i;
        for (i = 0u; i < l->count; ++i) {
            const step_t *s = &l->steps[i];
            uint32_t back = request->humanize_ticks, fwd = request->humanize_ticks;
            uint64_t nominal, tick;
            int32_t d;
            ss_music_profile_event_t e;
            if (s->offset > UINT64_MAX - start) goto done; /* Más allá de to. */
            nominal = start + s->offset;
            limits(l, p->info.anchor_ticks, l->count, i, &back, &fwd);
            d = draw(request->seed, request->layer, k, i, back, fwd);
            if (d >= 0 && (uint64_t)d > UINT64_MAX - nominal) goto done;
            tick = d >= 0 ? nominal + (uint64_t)d : nominal - (uint64_t)(-d);
            if (tick < from_tick) continue;
            if (tick >= to_tick) goto done;
            if (written == capacity) {
                *count = written;
                *resume_tick = tick;
                return SS_MUSIC_CAPACITY;
            }
            e.tick = tick;
            e.nominal_tick = nominal;
            e.cycle_index = k;
            e.gate_ticks = s->gate;
            if (d > 0) e.gate_ticks = s->gate > (uint32_t)d ? s->gate - (uint32_t)d : 1u;
            e.rel_pitch = s->rel_pitch;
            e.role = s->role;
            e.velocity = humanized_velocity(request->seed, request->layer, k, i, s->velocity,
                                            request->humanize_ticks);
            e.accent = s->accent;
            e.index = (uint16_t)i;
            out[written++] = e;
        }
    }
done:
    *count = written;
    *resume_tick = to_tick;
    return SS_MUSIC_OK;
}
