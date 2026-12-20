/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_melody.h"

#include "ss_music_form.h"
#include "ss_music_harmony.h"

#define BAR 288u
#define TONIC_MIDI 57   /* La3; las raíces de armonía son relativas a La. */
#define MAX_SECTION_NOTES 64u /* 12 compases: ~48 notas como máximo. */
#define MAX_CELL 7u
#define MAX_GROUPS 3u   /* Secciones de hasta 12 compases. */

typedef struct {
    uint8_t count;
    uint16_t ticks[MAX_CELL];
} cell_t;

/* Células rítmicas en corcheas (48 ticks), comunes al 6/8 de la familia de la
 * chacarera y a la melodía en 6/8 del chamamé. La última nota de las densas
 * cae en la 6.a corchea y se liga sobre la barra (síncopa entre compases);
 * las de síncopa empiezan entonces en la 3.a corchea. Una frase de cuatro
 * compases suma unos quince ataques (zamba: dieciséis, en grupos 7-5-4 o
 * 5-5-6). */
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

typedef struct {
    ss_music_profile_id_t profile;
    uint64_t first_bar;
    uint8_t minor_key;
} ctx_t;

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

/* La menor natural o La mayor; sobre E7 en menor la 7.a se eleva (Sol#). */
static uint16_t scale_mask(const ctx_t *x, ss_music_chord_t c)
{
    static const uint8_t minor[] = {0u, 2u, 3u, 5u, 7u, 8u, 10u};
    static const uint8_t major[] = {0u, 2u, 4u, 5u, 7u, 9u, 11u};
    const uint8_t *iv = x->minor_key ? minor : major;
    uint16_t m = 0u;
    unsigned i;
    for (i = 0u; i < 7u; ++i) {
        uint8_t v = iv[i];
        if (x->minor_key && v == 10u && c.root == -5 && c.quality == SS_MUSIC_CHORD_DOM7) v = 11u;
        m = (uint16_t)(m | (1u << pc_of(TONIC_MIDI + v)));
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

static int in_range(int p) { return p >= (int)SS_MUSIC_MELODY_LOW && p <= (int)SS_MUSIC_MELODY_HIGH; }

/* Nota del conjunto más cercana a target dentro del ámbito; empate hacia dir. */
static int nearest(uint16_t mask, int target, int dir)
{
    int d;
    for (d = 0; d <= 12; ++d) {
        int a = target + (dir >= 0 ? d : -d), b = target - (dir >= 0 ? d : -d);
        if (in_range(a) && in_mask(mask, a)) return a;
        if (in_range(b) && in_mask(mask, b)) return b;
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
        if (!in_range(q)) {
            s = -s;
            *dir = s;
            continue;
        }
        p = q;
        --k;
    }
    return p;
}

/* Tercera diatónica abajo: dos grados de la escala, sin límite de ámbito. */
static int third_below(uint16_t mask, int p)
{
    int k;
    for (k = 0; k < 2; ++k) {
        --p;
        while (!in_mask(mask, p)) --p;
    }
    return p;
}

static int strong(uint32_t t) { return t == 0u || t == 96u || t == 144u || t == 192u; }

static int is_phrase_section(uint8_t s)
{
    return s == SS_MUSIC_SECTION_VERSE || s == SS_MUSIC_SECTION_CHORUS;
}

/* Las secciones del mismo rol y largo comparten melodía; el interludio
 * comparte la de la introducción. */
static uint32_t section_key(uint8_t section, uint8_t bars)
{
    const uint8_t role = section == SS_MUSIC_SECTION_INTERLUDE ? SS_MUSIC_SECTION_INTRO : section;
    return (uint32_t)role * 16u + bars;
}

static int chord_at(const ctx_t *x, uint64_t bar, ss_music_chord_t *c)
{
    return ss_music_harmony_chord(x->profile, bar, c) == SS_MUSIC_OK;
}

/* Nota inicial de una frase nueva: tono del acorde cerca de Mi4..La4, por un
 * hash propio, para que la frase anterior pueda dirigir su anacrusa hacia
 * ella. variant distingue la frase de diferenciación (B) de la A. */
static int phrase_start(const ctx_t *x, uint32_t key, uint32_t variant, uint32_t seed,
                        ss_music_chord_t first)
{
    uint32_t h = (seed ^ 0xA511E9B3u) * 0x9E3779B1u ^ (key * 0x27D4EB2Fu) ^
                 (variant * 0x165667B1u) ^ (uint32_t)x->profile;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return nearest(chord_mask(first), 64 + (int)(h % 6u), 0);
}

/* Plan de frases de una sección de G grupos de cuatro compases:
 * G=1: A; G=2: A A' (repetición con cambio de cierre); G=3: A B A'
 * (exposición, diferenciación, conclusión). */
static int is_repeat(uint32_t groups, uint32_t g) { return groups >= 2u && g == groups - 1u; }
static int is_new_b(uint32_t groups, uint32_t g) { return groups == 3u && g == 1u; }

/* Genera una sección completa. Determinista por (perfil, rol, largo, semilla). */
static ss_music_result_t generate(const ctx_t *x, const ss_music_form_position_t *pos,
                                  uint32_t seed, note_t *out, uint32_t *count)
{
    const uint32_t key = section_key(pos->section, pos->section_bars);
    const uint32_t groups = pos->section_bars / 4u;
    uint32_t rng = (seed * 0x9E3779B1u) ^ (key * 0x85EBCA6Bu) ^ ((uint32_t)x->profile * 0xC2B2AE35u);
    const cell_t *cells[MAX_GROUPS][3];
    int starts[MAX_GROUPS];
    uint32_t group_first_note[MAX_GROUPS];
    ss_music_form_position_t next;
    uint32_t n = 0u, g, i;
    int pitch = 0, dir = 1, next_is_phrase, next_start;
    if (pos->section_bars % 4u != 0u || groups == 0u || groups > MAX_GROUPS) return SS_MUSIC_INVALID;
    if (rng == 0u) rng = 0x6D2B79F5u;
    (void)rng_next(&rng);
    if (ss_music_form_at(x->profile, x->first_bar + pos->section_bars, &next) != SS_MUSIC_OK)
        return SS_MUSIC_INVALID;
    next_is_phrase = is_phrase_section(next.section);
    {
        ss_music_chord_t nc;
        if (!chord_at(x, x->first_bar + pos->section_bars, &nc)) return SS_MUSIC_INVALID;
        next_start = phrase_start(x, section_key(next.section, next.section_bars), 0u, seed, nc);
    }
    for (g = 0u; g < groups; ++g) {
        ss_music_chord_t c0;
        if (!chord_at(x, x->first_bar + 4u * g, &c0)) return SS_MUSIC_INVALID;
        cells[g][0] = &dense[rng_below(&rng, sizeof dense / sizeof dense[0])];
        cells[g][1] = &sync_[rng_below(&rng, sizeof sync_ / sizeof sync_[0])];
        cells[g][2] = &cont[rng_below(&rng, sizeof cont / sizeof cont[0])];
        if (is_repeat(groups, g)) {
            cells[g][0] = cells[0][0];
            cells[g][1] = cells[0][1];
        }
        starts[g] = is_repeat(groups, g) ? 0 /* Se fija al copiar. */
                  : phrase_start(x, key, is_new_b(groups, g) ? 1u : 0u, seed, c0);
    }
    for (g = 0u; g < groups; ++g) {
        uint32_t b;
        group_first_note[g] = n;
        for (b = 0u; b < 4u; ++b) {
            const uint32_t bar = 4u * g + b;
            ss_music_chord_t c;
            uint16_t sm, cm;
            if (!chord_at(x, x->first_bar + bar, &c)) return SS_MUSIC_INVALID;
            sm = scale_mask(x, c);
            cm = chord_mask(c);
            if (b == 0u && is_repeat(groups, g)) {
                /* Repetición parcial: ritmo y contorno de los dos primeros
                 * compases de A, reajustados a la armonía de ahora
                 * (Santillán: repetición fragmentaria con cambio de cierre). */
                uint32_t src;
                int shift = 0, prev_orig = -1, prev_new = -1;
                for (src = group_first_note[0]; src < n && out[src].tick < 2u * BAR; ++src) {
                    note_t m = out[src];
                    ss_music_chord_t mc;
                    uint16_t mask;
                    const uint32_t local = m.tick;
                    const int orig = m.pitch;
                    int p;
                    if (src == group_first_note[0]) shift = nearest(cm, m.pitch, 0) - m.pitch;
                    m.tick = 4u * g * BAR + local;
                    if (!chord_at(x, x->first_bar + m.tick / BAR, &mc)) return SS_MUSIC_INVALID;
                    mask = strong(local % BAR) ? chord_mask(mc) : scale_mask(x, mc);
                    p = nearest(mask, orig + shift, 0);
                    /* Conserva el contorno: si el ajuste funde dos notas que en
                     * el original eran distintas, sigue la dirección original. */
                    if (prev_orig >= 0 && orig != prev_orig && p == prev_new) {
                        const int s = orig > prev_orig ? 1 : -1;
                        int k;
                        for (k = 1; k <= 5; ++k) {
                            if (in_range(p + s * k) && in_mask(mask, p + s * k)) { p += s * k; break; }
                        }
                        if (p == prev_new) { /* Sin lugar arriba: el vecino del otro lado. */
                            for (k = 1; k <= 5; ++k)
                                if (in_range(p - s * k) && in_mask(mask, p - s * k)) { p -= s * k; break; }
                        }
                    }
                    prev_orig = orig;
                    prev_new = p;
                    m.pitch = (uint8_t)p;
                    if (n >= MAX_SECTION_NOTES) return SS_MUSIC_CAPACITY;
                    out[n++] = m;
                }
                if (n > group_first_note[g]) {
                    starts[g] = out[group_first_note[g]].pitch;
                    pitch = out[n - 1u].pitch;
                }
                b = 1u; /* El segundo compás se copió con el primero. */
                continue;
            }
            if (b == 3u) {
                /* Resolución: nota larga de acorde; en el último compás de la
                 * sección, la raíz del acorde. Anacrusa de dos corcheas por
                 * grados conjuntos hacia la frase siguiente. */
                const int last = g + 1u == groups, anacrusis = !last || next_is_phrase;
                int goal = pitch, target;
                if (anacrusis) {
                    if (last) {
                        goal = next_start;
                    } else if (is_repeat(groups, g + 1u)) {
                        ss_music_chord_t gc;
                        if (!chord_at(x, x->first_bar + bar + 1u, &gc)) return SS_MUSIC_INVALID;
                        goal = nearest(chord_mask(gc), starts[0], 0);
                    } else {
                        goal = starts[g + 1u];
                    }
                }
                target = last ? nearest((uint16_t)(1u << pc_of(TONIC_MIDI + c.root)), (pitch + goal) / 2, 0)
                              : nearest(cm, (pitch + goal) / 2, -dir);
                if (n + 3u > MAX_SECTION_NOTES) return SS_MUSIC_CAPACITY;
                out[n].tick = bar * BAR;
                out[n].gate = (uint16_t)(anacrusis ? 180u : 270u);
                out[n].pitch = (uint8_t)target;
                out[n].velocity = 84u;
                ++n;
                pitch = target;
                if (anacrusis) {
                    const int side = target > goal ? 1 : -1;
                    for (i = 0u; i < 2u; ++i) {
                        int dummy = side;
                        pitch = scale_step(sm, goal, side * (int)(2u - i), &dummy);
                        out[n].tick = bar * BAR + 192u + 48u * i;
                        out[n].gate = 42u;
                        out[n].pitch = (uint8_t)pitch;
                        out[n].velocity = (uint8_t)(66u + 6u * i);
                        ++n;
                    }
                }
                continue;
            }
            for (i = 0u; i < cells[g][b]->count; ++i) {
                const cell_t *cell = cells[g][b];
                const uint32_t t = cell->ticks[i];
                const uint32_t next_t = i + 1u < cell->count ? cell->ticks[i + 1u] : BAR;
                const int prev = pitch;
                int steps = 1 + (int)rng_below(&rng, 3u) / 2; /* 1 o 2 grados. */
                uint16_t gate;
                if (rng_below(&rng, 4u) == 0u) dir = -dir;
                if (rng_below(&rng, 8u) == 0u) steps = 3; /* Ocasional cuarta. */
                if (b == 0u && i == 0u) {
                    pitch = starts[g]; /* La frase arranca en su nota inicial. */
                } else {
                    int k;
                    pitch = scale_step(sm, pitch, dir * steps, &dir);
                    if (strong(t)) {
                        int snapped = nearest(cm, pitch, dir), d = snapped - pitch;
                        if (d <= 5 && d >= -5) pitch = snapped;
                        /* El ajuste al acorde no debe anular el paso. */
                        for (k = 1; pitch == prev && k <= 5; ++k) {
                            if (in_range(prev + dir * k) && in_mask(cm, prev + dir * k)) pitch = prev + dir * k;
                            else if (in_range(prev - dir * k) && in_mask(cm, prev - dir * k)) pitch = prev - dir * k;
                        }
                    }
                }
                gate = (uint16_t)((next_t - t) * 7u / 8u);
                /* Síncopa: la 6.a corchea del compás denso se liga a la 3.a del siguiente. */
                if (b == 0u && t == 240u) gate = 48u + 96u - 8u;
                if (n >= MAX_SECTION_NOTES) return SS_MUSIC_CAPACITY;
                out[n].tick = bar * BAR + t;
                out[n].gate = gate ? gate : 1u;
                out[n].pitch = (uint8_t)pitch;
                out[n].velocity = (uint8_t)(t == 0u && b == 0u ? 100u : strong(t) ? 88u : 70u);
                ++n;
            }
        }
    }
    *count = n;
    return SS_MUSIC_OK;
}

int ss_music_melody_available(ss_music_profile_id_t profile)
{
    return profile >= SS_MUSIC_PROFILE_ZAMBA && profile <= SS_MUSIC_PROFILE_CHAMAME;
}

int ss_music_melody_has_thirds(ss_music_profile_id_t profile)
{
    return profile == SS_MUSIC_PROFILE_CHAMAME;
}

ss_music_result_t ss_music_melody_bar(ss_music_profile_id_t profile, uint64_t bar_index,
                                      uint32_t seed,
                                      ss_music_melody_note_t out[SS_MUSIC_MELODY_MAX_PER_BAR],
                                      uint8_t *count)
{
    ss_music_form_position_t pos;
    ss_music_harmony_info_t hinfo;
    note_t notes[MAX_SECTION_NOTES];
    ctx_t x;
    uint32_t n = 0u, i, bar_in;
    uint8_t k = 0u;
    ss_music_result_t r;
    if (!out || !count) return SS_MUSIC_INVALID;
    if (ss_music_form_at(profile, bar_index, &pos) != SS_MUSIC_OK) return SS_MUSIC_INVALID;
    if (!ss_music_melody_available(profile)) { *count = 0u; return SS_MUSIC_OK; }
    if (ss_music_harmony_info(profile, &hinfo) != SS_MUSIC_OK) return SS_MUSIC_INVALID;
    x.profile = profile;
    x.first_bar = bar_index - pos.bar_in_section;
    x.minor_key = hinfo.minor_key;
    r = generate(&x, &pos, seed, notes, &n);
    if (r != SS_MUSIC_OK) return r;
    bar_in = pos.bar_in_section;
    for (i = 0u; i < n; ++i) {
        if (notes[i].tick / BAR != bar_in) continue;
        if (k >= SS_MUSIC_MELODY_MAX_PER_BAR) return SS_MUSIC_CAPACITY;
        out[k].tick = (uint16_t)(notes[i].tick % BAR);
        out[k].gate = notes[i].gate;
        out[k].pitch_midi = notes[i].pitch;
        out[k].velocity = notes[i].velocity;
        out[k].voice = 0u;
        ++k;
        if (ss_music_melody_has_thirds(profile)) {
            /* Segunda voz homorrítmica una tercera diatónica abajo
             * (melodías paralelas del chamamé, Troitiño). */
            ss_music_chord_t c;
            if (!chord_at(&x, bar_index, &c)) return SS_MUSIC_INVALID;
            if (k >= SS_MUSIC_MELODY_MAX_PER_BAR) return SS_MUSIC_CAPACITY;
            out[k] = out[k - 1u];
            out[k].pitch_midi = (uint8_t)third_below(scale_mask(&x, c), notes[i].pitch);
            out[k].velocity = (uint8_t)(notes[i].velocity * 4u / 5u);
            out[k].voice = 1u;
            ++k;
        }
    }
    *count = k;
    return SS_MUSIC_OK;
}
