/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_profile.h"

/* Tablas v3: PROPUESTA PENDIENTE DE ESCUCHA HUMANA (docs/research/f2-profiles.md).
 * Ticks PPQN96: corchea 48, semicorchea 24, compás 3/4 o 6/8 = 288. */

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

/* v3 (2026-12-19): tras la primera escucha del propietario se quitan vidala,
 * baguala y huayno, se agregan gato y chamamé y se reescriben zamba y
 * chacarera según el reparto de registros de la familia de la chacarera:
 * agudos (chasquido, aro) sobre las negras con punto del 6/8 y graves
 * (bordón, parche) sobre la 2.a y 3.a negra del 3/4, el "dos-tres", con la
 * 1.a negra del 3/4 vacía en el grave (Taján, UNLP; Mola, UNLP). */

/* Zamba: 6/8 lento. Bordón y golpe en el 1, chasquido en la 4.a corchea y
 * la "tumbada" de la 3.a negra del 3/4 en el grave. */
static const step_t zamba_strum[] = {
    {0u, 44u, 0, DN, 104u, 1u}, {48u, 16u, 0, DN, 50u, 0u}, {96u, 24u, 0, UP, 66u, 0u},
    {144u, 14u, 0, CH, 118u, 1u}, {192u, 40u, 0, DN, 84u, 0u}, {240u, 20u, 0, UP, 60u, 0u}
};
static const step_t zamba_bass[] = {{0u, 180u, 0, BA, 96u, 1u}, {192u, 90u, -5, BA, 106u, 1u}};
/* Aro en las negras con punto, parche en el "dos-tres" del 3/4. */
static const step_t zamba_drum[] = {
    {0u, 24u, 0, AR, 100u, 1u}, {96u, 40u, 0, PA, 98u, 1u}, {144u, 24u, 0, AR, 80u, 0u},
    {192u, 48u, 0, PA, 114u, 1u}, {240u, 20u, 0, AR, 52u, 0u}
};

/* Chacarera v3.1 (docs/ritmos/chacarera.md). Modo tético 1 de Taján: sólo
 * cuatro golpes. Chasquido agudo en las corcheas 1 y 4 (las negras con punto
 * del 6/8) y rasgueo de bordonas en el "dos-tres" del 3/4: la 2.a negra hacia
 * arriba (de agudas a graves) y la 3.a hacia abajo, la más fuerte. El primer
 * golpe del compás no es el más fuerte. La rejilla de acentos es la del 3/4:
 * marca 0, 96 y 192; el segundo chasquido queda fuera y es el más suave. */
static const step_t chacarera_strum[] = {
    {0u, 14u, 0, CH, 90u, 1u}, {96u, 40u, 0, UP, 98u, 1u},
    {144u, 14u, 0, CH, 84u, 0u}, {192u, 48u, 0, DN, 110u, 1u}
};
/* Bajo en el "dos-tres": nada en la 1.a negra del 3/4. */
static const step_t chacarera_bass[] = {{96u, 90u, 0, BA, 100u, 1u}, {192u, 90u, -5, BA, 110u, 1u}};
/* Bombo "llamador" de ocho compases: eje estructural aro (1 y 4) y parche
 * (3 y 5) intacto en todos; un adorno interno al final del compás 4 y un
 * repique de semicorcheas en el 8 que anuncia la vuelta. Los adornos van en
 * posiciones candidatas de la rejilla de 12 semicorcheas y nunca desplazan
 * el eje (Mola; Guevara en Cajita de Música Argentina). */
#define CHAC_BAR(b) {(b) * 288u + 0u, 24u, 0, AR, 92u, 1u}, \
    {(b) * 288u + 96u, 40u, 0, PA, 103u, 1u}, {(b) * 288u + 144u, 24u, 0, AR, 84u, 0u}, \
    {(b) * 288u + 192u, 48u, 0, PA, 112u, 1u}
static const step_t chacarera_drum[] = {
    CHAC_BAR(0u), CHAC_BAR(1u), CHAC_BAR(2u), CHAC_BAR(3u),
    {3u * 288u + 264u, 20u, 0, PA, 62u, 0u},
    CHAC_BAR(4u), CHAC_BAR(5u), CHAC_BAR(6u), CHAC_BAR(7u),
    {7u * 288u + 216u, 20u, 0, PA, 64u, 0u}, {7u * 288u + 240u, 20u, 0, PA, 72u, 0u},
    {7u * 288u + 264u, 20u, 0, PA, 80u, 0u}
};
#undef CHAC_BAR

/* Gato: misma familia, más rápido y liviano. Tético, con golpe y bordón en
 * el 1, chasquido en la 4.a corchea, bajo "uno-tres" y bombo sin repique. */
static const step_t gato_strum[] = {
    {0u, 36u, 0, DN, 108u, 1u}, {48u, 12u, 0, UP, 48u, 0u}, {96u, 28u, 0, UP, 80u, 0u},
    {144u, 14u, 0, CH, 114u, 1u}, {192u, 36u, 0, DN, 88u, 0u}, {240u, 16u, 0, UP, 56u, 0u}
};
static const step_t gato_bass[] = {{0u, 90u, 0, BA, 100u, 1u}, {192u, 80u, -5, BA, 104u, 1u}};
static const step_t gato_drum[] = {
    {0u, 24u, 0, AR, 100u, 1u}, {96u, 36u, 0, PA, 96u, 1u},
    {144u, 24u, 0, AR, 76u, 0u}, {192u, 44u, 0, PA, 108u, 1u}
};

/* Chamamé: 3/4 (Troitiño, UNLP: cinco sonidos de altura entre bordonas y
 * primas y un golpe percusivo acentuado de la palma sobre las bordonas).
 * El golpe usa el rol CHASQUIDO por ser el apagado disponible; el timbre lo
 * decide audio. Bordón en 1 y 3, primas hacia arriba, sin bombo. */
static const step_t chamame_strum[] = {
    {48u, 20u, 0, UP, 58u, 0u}, {96u, 16u, 0, CH, 114u, 1u},
    {144u, 22u, 0, UP, 66u, 0u}, {240u, 22u, 0, UP, 62u, 0u}
};
static const step_t chamame_bass[] = {{0u, 90u, 0, BA, 102u, 1u}, {192u, 80u, -5, BA, 94u, 1u}};

/* Libre: sin compás; ventana de 288 ticks sólo como referencia, sin acentos. */
static const step_t libre_strum[] = {{0u, 200u, 0, DN, 72u, 0u}, {120u, 140u, 0, UP, 58u, 0u}};
static const step_t libre_bass[] = {{0u, 280u, 0, BA, 70u, 0u}};

static const profile_t profiles[] = {
    {{SS_MUSIC_6_8, SS_MUSIC_DOTTED_QUARTER, 60000u, 288u, "Zamba"},
     {NONE, LAYER(zamba_strum, 288u, SS_MUSIC_6_8), LAYER(zamba_bass, 288u, SS_MUSIC_3_4),
      LAYER(zamba_drum, 288u, SS_MUSIC_3_4), NONE, NONE}},
    {{SS_MUSIC_6_8, SS_MUSIC_DOTTED_QUARTER, 108000u, 288u, "Chacarera"},
     {NONE, LAYER(chacarera_strum, 288u, SS_MUSIC_3_4), LAYER(chacarera_bass, 288u, SS_MUSIC_3_4),
      LAYER(chacarera_drum, 2304u, SS_MUSIC_3_4), NONE, NONE}},
    {{SS_MUSIC_6_8, SS_MUSIC_DOTTED_QUARTER, 92000u, 288u, "Gato"},
     {NONE, LAYER(gato_strum, 288u, SS_MUSIC_6_8), LAYER(gato_bass, 288u, SS_MUSIC_3_4),
      LAYER(gato_drum, 288u, SS_MUSIC_3_4), NONE, NONE}},
    {{SS_MUSIC_3_4, SS_MUSIC_QUARTER, 168000u, 288u, "Chamame"},
     {NONE, LAYER(chamame_strum, 288u, SS_MUSIC_3_4), LAYER(chamame_bass, 288u, SS_MUSIC_3_4),
      NONE, NONE, NONE}},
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
            e.velocity = s->velocity;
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
