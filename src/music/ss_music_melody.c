/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_melody.h"

#include "ss_music_form.h"
#include "ss_music_harmony.h"

#define BAR 288u
#define TONIC_MIDI 57   /* La3; las raíces de armonía son relativas a La. */
#define MAX_SECTION_NOTES 64u
#define MAX_CELL 7u

typedef struct {
    uint8_t count;
    uint16_t ticks[MAX_CELL];
} cell_t;

/* Células rítmicas en corcheas de 6/8 (48 ticks). La última nota de las
 * densas cae en la 6.a corchea y se liga sobre la barra (síncopa entre
 * compases); las de síncopa empiezan entonces en la 3.a corchea. */
static const cell_t dense[] = {
    {6u, {0u, 48u, 96u, 144u, 192u, 240u}},
    {5u, {0u, 96u, 144u, 192u, 240u}},
    {5u, {0u, 48u, 96u, 192u, 240u}},
    {6u, {0u, 48u, 96u, 144u, 216u, 240u}}
};
static const cell_t sync_[] = {
    {4u, {96u, 144u, 192u, 240u}},
    {3u, {96u, 192u, 240u}},
    {3u, {96u, 144u, 192u}}
};
static const cell_t cont[] = {
    {5u, {0u, 48u, 96u, 144u, 192u}},
    {5u, {0u, 96u, 144u, 192u, 240u}},
    {4u, {0u, 48u, 96u, 192u}}
};

typedef struct {
    uint32_t tick;   /* Desde el inicio de la sección. */
    uint16_t gate;
    uint8_t pitch;
    uint8_t velocity;
} note_t;

static uint32_t rng_next(uint32_t *s)
{
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

static uint32_t rng_below(uint32_t *s, uint32_t n) { return rng_next(s) % n; }

static int pc_of(int midi) { return ((midi % 12) + 12) % 12; }

/* Escala de La menor natural; sobre la dominante (E7) la 7.a se eleva (Sol#). */
static uint16_t scale_mask(ss_music_chord_t c)
{
    static const uint8_t minor[] = {0u, 2u, 3u, 5u, 7u, 8u, 10u};
    uint16_t m = 0u;
    unsigned i;
    for (i = 0u; i < sizeof minor; ++i) {
        uint8_t iv = minor[i];
        if (iv == 10u && c.root == -5 && c.quality == SS_MUSIC_CHORD_DOM7) iv = 11u;
        m = (uint16_t)(m | (1u << pc_of(TONIC_MIDI + iv)));
    }
    return m;
}

static uint16_t chord_mask(ss_music_chord_t c)
{
    uint8_t iv[SS_MUSIC_HARMONY_MAX_TONES], n = 0u, i;
    uint16_t m = 0u;
    if (ss_music_chord_intervals(c, iv, &n) != SS_MUSIC_OK) return 0u;
    for (i = 0u; i < n; ++i) m = (uint16_t)(m | (1u << pc_of(TONIC_MIDI + c.root + iv[i])));
    return m;
}

static int in_mask(uint16_t mask, int midi) { return (mask >> pc_of(midi)) & 1u; }

/* Nota del conjunto más cercana a target dentro del ámbito; empate hacia dir. */
static int nearest(uint16_t mask, int target, int dir)
{
    int d;
    for (d = 0; d <= 12; ++d) {
        int a = target + (dir >= 0 ? d : -d), b = target - (dir >= 0 ? d : -d);
        if (a >= (int)SS_MUSIC_MELODY_LOW && a <= (int)SS_MUSIC_MELODY_HIGH && in_mask(mask, a)) return a;
        if (b >= (int)SS_MUSIC_MELODY_LOW && b <= (int)SS_MUSIC_MELODY_HIGH && in_mask(mask, b)) return b;
    }
    return TONIC_MIDI + 12;
}

/* Avanza steps grados de la escala (signo = dirección), rebotando en el ámbito. */
static int scale_step(uint16_t mask, int from, int steps, int *dir)
{
    int p = from, k = steps < 0 ? -steps : steps, s = steps < 0 ? -1 : 1;
    while (k > 0) {
        int q = p + s;
        while (!in_mask(mask, q)) q += s;
        if (q < (int)SS_MUSIC_MELODY_LOW || q > (int)SS_MUSIC_MELODY_HIGH) {
            s = -s;
            *dir = s;
            continue;
        }
        p = q;
        --k;
    }
    return p;
}

/* Nota inicial de una sección: tono del primer acorde cerca de Mi4..La4,
 * elegido por un hash propio para que la sección anterior pueda conocerlo y
 * dirigir su anacrusa hacia él. */
static uint8_t section_role(uint8_t section)
{
    return section == SS_MUSIC_SECTION_INTERLUDE ? SS_MUSIC_SECTION_INTRO : section;
}

static int start_pitch(ss_music_profile_id_t profile, uint8_t role, uint32_t seed,
                       ss_music_chord_t first)
{
    uint32_t h = (seed ^ 0xA511E9B3u) * 0x9E3779B1u ^ (role * 0x27D4EB2Fu) ^ (uint32_t)profile;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return nearest(chord_mask(first), 64 + (int)(h % 6u), 0);
}

static int strong(uint32_t t) { return t == 0u || t == 96u || t == 144u || t == 192u; }

static int is_phrase_section(uint8_t s)
{
    return s == SS_MUSIC_SECTION_VERSE || s == SS_MUSIC_SECTION_CHORUS;
}

/* Genera una sección completa. Determinista por (perfil, rol, semilla). */
static ss_music_result_t generate(ss_music_profile_id_t profile, uint64_t first_bar,
                                  const ss_music_form_position_t *pos, uint32_t seed,
                                  note_t *out, uint32_t *count)
{
    /* Las secciones del mismo rol comparten melodía; el interludio, la de la intro. */
    const uint8_t role = section_role(pos->section);
    uint32_t rng = (seed * 0x9E3779B1u) ^ (role * 0x85EBCA6Bu) ^ ((uint32_t)profile * 0xC2B2AE35u);
    const cell_t *cells[8];
    ss_music_form_position_t next;
    uint32_t n = 0u, bar, i;
    int pitch, dir = 1, next_is_phrase;
    if (rng == 0u) rng = 0x6D2B79F5u;
    (void)rng_next(&rng);
    if (ss_music_form_at(profile, first_bar + pos->section_bars, &next) != SS_MUSIC_OK)
        return SS_MUSIC_INVALID;
    next_is_phrase = is_phrase_section(next.section);
    if (pos->section_bars != 8u) return SS_MUSIC_INVALID; /* v1: secciones de 8. */
    cells[0] = &dense[rng_below(&rng, sizeof dense / sizeof dense[0])];
    cells[1] = &sync_[rng_below(&rng, sizeof sync_ / sizeof sync_[0])];
    cells[2] = &cont[rng_below(&rng, sizeof cont / sizeof cont[0])];
    cells[3] = 0;
    cells[4] = cells[0]; /* Repetición del motivo. */
    cells[5] = cells[1];
    cells[6] = &cont[rng_below(&rng, sizeof cont / sizeof cont[0])];
    cells[7] = 0;
    {
        ss_music_chord_t c0;
        if (ss_music_harmony_chord(profile, first_bar, &c0) != SS_MUSIC_OK) return SS_MUSIC_INVALID;
        pitch = start_pitch(profile, role, seed, c0);
    }
    for (bar = 0u; bar < 8u; ++bar) {
        ss_music_chord_t c;
        uint16_t sm, cm;
        if (ss_music_harmony_chord(profile, first_bar + bar, &c) != SS_MUSIC_OK) return SS_MUSIC_INVALID;
        sm = scale_mask(c);
        cm = chord_mask(c);
        if (bar == 4u) {
            /* Repetición parcial: mismo ritmo y contorno de los compases 1-2,
             * reajustado a la armonía de ahora (Santillán: repetición
             * fragmentaria con cambio de cierre). */
            uint32_t base = n, src;
            int shift = 0;
            for (src = 0u; src < base && out[src].tick < 2u * BAR; ++src) {
                note_t m = out[src];
                if (src == 0u) shift = nearest(cm, m.pitch, 0) - m.pitch;
                m.tick += 4u * BAR;
                m.pitch = (uint8_t)(m.pitch + shift);
                {
                    ss_music_chord_t mc;
                    uint16_t msm, mcm;
                    if (ss_music_harmony_chord(profile, first_bar + m.tick / BAR, &mc) != SS_MUSIC_OK)
                        return SS_MUSIC_INVALID;
                    msm = scale_mask(mc);
                    mcm = chord_mask(mc);
                    m.pitch = (uint8_t)nearest(strong(m.tick % BAR) ? mcm : msm, m.pitch, 0);
                }
                if (n >= MAX_SECTION_NOTES) return SS_MUSIC_CAPACITY;
                out[n++] = m;
            }
            if (n > base) pitch = out[n - 1u].pitch;
            bar = 5u; /* El compás 6 ya se copió con el 5. */
            continue;
        }
        if (!cells[bar]) {
            /* Resolución: nota larga de acorde; en el último compás, la raíz.
             * Anacrusa de dos corcheas si sigue una frase. */
            const int last = bar == 7u, anacrusis = !last || next_is_phrase;
            int goal = pitch, target; /* goal: nota a la que conduce la anacrusa. */
            if (anacrusis) {
                ss_music_chord_t gc;
                if (ss_music_harmony_chord(profile, first_bar + bar + 1u, &gc) != SS_MUSIC_OK)
                    return SS_MUSIC_INVALID;
                goal = last ? start_pitch(profile, section_role(next.section), seed, gc)
                            : nearest(chord_mask(gc), out[0].pitch, 0); /* Inicio del motivo repetido. */
            }
            /* La nota larga queda entre la frase que termina y la meta. */
            target = last ? nearest((uint16_t)(1u << pc_of(TONIC_MIDI + c.root)), (pitch + goal) / 2, 0)
                          : nearest(cm, (pitch + goal) / 2, -dir);
            if (n >= MAX_SECTION_NOTES - 3u) return SS_MUSIC_CAPACITY;
            out[n].tick = bar * BAR;
            out[n].gate = (uint16_t)(anacrusis ? 180u : 270u);
            out[n].pitch = (uint8_t)target;
            out[n].velocity = 84u;
            ++n;
            pitch = target;
            if (anacrusis) {
                /* Dos corcheas por grados conjuntos hacia la nota meta, desde el
                 * lado de la nota larga. */
                int side = target > goal ? 1 : -1, dummy = side;
                for (i = 0u; i < 2u; ++i) {
                    pitch = scale_step(sm, goal, side * (int)(2u - i), &dummy);
                    dummy = side;
                    out[n].tick = bar * BAR + 192u + 48u * i;
                    out[n].gate = 42u;
                    out[n].pitch = (uint8_t)pitch;
                    out[n].velocity = (uint8_t)(66u + 6u * i);
                    ++n;
                }
            }
            continue;
        }
        for (i = 0u; i < cells[bar]->count; ++i) {
            const uint32_t t = cells[bar]->ticks[i];
            const uint32_t next_t = i + 1u < cells[bar]->count ? cells[bar]->ticks[i + 1u] : BAR;
            int steps = 1 + (int)rng_below(&rng, 3u) / 2; /* 1 o 2 grados, más 1. */
            uint16_t gate;
            const int prev = pitch;
            if (bar == 0u && i == 0u) steps = 0; /* La sección arranca en su nota inicial. */
            if (rng_below(&rng, 4u) == 0u) dir = -dir;
            if (rng_below(&rng, 8u) == 0u) steps = 3; /* Ocasional cuarta. */
            pitch = scale_step(sm, pitch, dir * steps, &dir);
            if (strong(t) && steps > 0) {
                int snapped = nearest(cm, pitch, dir), d = snapped - pitch, k;
                if (d <= 5 && d >= -5) pitch = snapped;
                /* El ajuste al acorde no debe anular el paso: busca el tono del
                 * acorde siguiente en la dirección del movimiento (o la opuesta
                 * si se sale del ámbito), a una cuarta como máximo. */
                for (k = 1; pitch == prev && k <= 5; ++k) {
                    if (prev + dir * k >= (int)SS_MUSIC_MELODY_LOW &&
                        prev + dir * k <= (int)SS_MUSIC_MELODY_HIGH && in_mask(cm, prev + dir * k))
                        pitch = prev + dir * k;
                    else if (prev - dir * k >= (int)SS_MUSIC_MELODY_LOW &&
                             prev - dir * k <= (int)SS_MUSIC_MELODY_HIGH && in_mask(cm, prev - dir * k))
                        pitch = prev - dir * k;
                }
            }
            gate = (uint16_t)((next_t - t) * 7u / 8u);
            /* Síncopa: la 6.a corchea de los compases densos se liga a la 3.a del siguiente. */
            if ((bar == 0u || bar == 4u) && t == 240u) gate = 48u + 96u - 8u;
            if (n >= MAX_SECTION_NOTES) return SS_MUSIC_CAPACITY;
            out[n].tick = bar * BAR + t;
            out[n].gate = gate ? gate : 1u;
            out[n].pitch = (uint8_t)pitch;
            out[n].velocity = (uint8_t)(t == 0u && (bar == 0u || bar == 4u) ? 100u
                                        : strong(t) ? 88u : 70u);
            ++n;
        }
    }
    *count = n;
    return SS_MUSIC_OK;
}

int ss_music_melody_available(ss_music_profile_id_t profile)
{
    return profile == SS_MUSIC_PROFILE_CHACARERA;
}

ss_music_result_t ss_music_melody_bar(ss_music_profile_id_t profile, uint64_t bar_index,
                                      uint32_t seed,
                                      ss_music_melody_note_t out[SS_MUSIC_MELODY_MAX_PER_BAR],
                                      uint8_t *count)
{
    ss_music_form_position_t pos;
    note_t notes[MAX_SECTION_NOTES];
    uint32_t n = 0u, i, bar_in;
    uint8_t k = 0u;
    ss_music_result_t r;
    if (!out || !count) return SS_MUSIC_INVALID;
    if (ss_music_form_at(profile, bar_index, &pos) != SS_MUSIC_OK) return SS_MUSIC_INVALID;
    if (!ss_music_melody_available(profile)) { *count = 0u; return SS_MUSIC_OK; }
    r = generate(profile, bar_index - pos.bar_in_section, &pos, seed, notes, &n);
    if (r != SS_MUSIC_OK) return r;
    bar_in = pos.bar_in_section;
    for (i = 0u; i < n; ++i) {
        if (notes[i].tick / BAR != bar_in) continue;
        if (k >= SS_MUSIC_MELODY_MAX_PER_BAR) return SS_MUSIC_CAPACITY;
        out[k].tick = (uint16_t)(notes[i].tick % BAR);
        out[k].gate = notes[i].gate;
        out[k].pitch_midi = notes[i].pitch;
        out[k].velocity = notes[i].velocity;
        ++k;
    }
    *count = k;
    return SS_MUSIC_OK;
}
