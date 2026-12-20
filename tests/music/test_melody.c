/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_form.h"
#include "ss_music_harmony.h"
#include "ss_music_melody.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
#define CHECK(c) do { ++checks; if (!(c)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
    exit(EXIT_FAILURE); \
} } while (0)

static const ss_music_profile_id_t melodic[] = {SS_MUSIC_PROFILE_ZAMBA, SS_MUSIC_PROFILE_CHACARERA,
    SS_MUSIC_PROFILE_GATO, SS_MUSIC_PROFILE_CHAMAME};

typedef struct {
    ss_music_melody_note_t n[SS_MUSIC_MELODY_MAX_PER_BAR]; /* Sólo voz principal. */
    uint8_t count;
    ss_music_melody_note_t second[SS_MUSIC_MELODY_MAX_PER_BAR];
    uint8_t seconds;
} bar_t;

static bar_t get(ss_music_profile_id_t p, uint64_t bar, uint32_t seed)
{
    ss_music_melody_note_t raw[SS_MUSIC_MELODY_MAX_PER_BAR];
    uint8_t n = 0u, i;
    bar_t b;
    memset(&b, 0, sizeof b);
    CHECK(ss_music_melody_bar(p, bar, seed, raw, &n) == SS_MUSIC_OK);
    for (i = 0u; i < n; ++i) {
        if (raw[i].voice == 0u) b.n[b.count++] = raw[i];
        else {
            CHECK(raw[i].voice == 1u && i > 0u && raw[i - 1u].voice == 0u);
            b.second[b.seconds++] = raw[i];
        }
    }
    return b;
}

static int same(const bar_t *a, const bar_t *b)
{
    return a->count == b->count && memcmp(a->n, b->n, sizeof a->n[0] * a->count) == 0;
}

static int same_rhythm(const bar_t *a, const bar_t *b)
{
    uint8_t i;
    if (a->count != b->count) return 0;
    for (i = 0u; i < a->count; ++i) if (a->n[i].tick != b->n[i].tick) return 0;
    return 1;
}

static int chord_tone(ss_music_profile_id_t p, uint64_t bar, uint8_t pitch)
{
    ss_music_chord_t c;
    uint8_t iv[SS_MUSIC_HARMONY_MAX_TONES], n, i;
    CHECK(ss_music_harmony_chord(p, bar, &c) == SS_MUSIC_OK);
    CHECK(ss_music_chord_intervals(c, iv, &n) == SS_MUSIC_OK);
    for (i = 0; i < n; ++i)
        if ((pitch - 57 - c.root - iv[i] + 120) % 12 == 0) return 1;
    return 0;
}

/* Invariantes de cada compás, por perfil, semilla y dos vueltas de forma. */
static void test_invariants(void)
{
    size_t k;
    for (k = 0u; k < sizeof melodic / sizeof melodic[0]; ++k) {
        const ss_music_profile_id_t p = melodic[k];
        ss_music_form_info_t form;
        uint32_t seed;
        CHECK(ss_music_form_info(p, &form) == SS_MUSIC_OK);
        for (seed = 0u; seed < 48u; ++seed) {
            uint64_t bar;
            unsigned strong = 0u, strong_ct = 0u, moves = 0u, small = 0u;
            int prev = -1;
            for (bar = 0u; bar < 2u * form.total_bars; ++bar) {
                bar_t b = get(p, bar, seed), again = get(p, bar, seed);
                uint8_t i;
                CHECK(same(&b, &again)); /* Función pura. */
                CHECK(b.count >= 1u);
                CHECK(b.seconds == (ss_music_melody_has_thirds(p) ? b.count : 0u));
                for (i = 0u; i < b.count; ++i) {
                    const ss_music_melody_note_t *n = &b.n[i];
                    CHECK(n->tick < 288u && n->gate >= 1u);
                    CHECK(n->velocity >= 1u && n->velocity <= 127u);
                    CHECK(n->pitch_midi >= SS_MUSIC_MELODY_LOW && n->pitch_midi <= SS_MUSIC_MELODY_HIGH);
                    if (i > 0u) {
                        CHECK(n->tick > b.n[i - 1u].tick);
                        CHECK(b.n[i - 1u].tick + b.n[i - 1u].gate <= n->tick); /* Monofónica. */
                    }
                    /* Segunda voz: misma figura, una tercera (3 o 4 semitonos) abajo. */
                    if (b.seconds) {
                        const int d = (int)n->pitch_midi - (int)b.second[i].pitch_midi;
                        CHECK(b.second[i].tick == n->tick && b.second[i].gate == n->gate);
                        CHECK(d == 3 || d == 4);
                        CHECK(b.second[i].velocity < n->velocity);
                    }
                    if (prev >= 0) {
                        const int d = abs((int)n->pitch_midi - prev);
                        CHECK(d <= 9); /* Hasta una sexta mayor. */
                        ++moves;
                        small += d <= 5;
                    }
                    prev = n->pitch_midi;
                    if (n->tick == 0u || n->tick == 96u || n->tick == 144u || n->tick == 192u) {
                        ++strong;
                        strong_ct += (unsigned)chord_tone(p, bar, n->pitch_midi);
                    }
                }
                {   /* Una nota ligada no pisa la primera del compás siguiente. */
                    bar_t next = get(p, bar + 1u, seed);
                    const ss_music_melody_note_t *last = &b.n[b.count - 1u];
                    CHECK((uint32_t)last->tick + last->gate <= 288u + next.n[0].tick);
                }
            }
            CHECK(strong_ct * 10u >= strong * 8u); /* >= 80 % de apoyos en tono del acorde. */
            CHECK(small * 20u >= moves * 17u);     /* >= 85 % de movimientos hasta una cuarta. */
        }
    }
}

static uint8_t melody_role(uint8_t s)
{
    return s == SS_MUSIC_SECTION_INTERLUDE ? SS_MUSIC_SECTION_INTRO : s;
}

/* Reglas de frase en cada sección de cada perfil. */
static void test_phrase_rules(void)
{
    size_t k;
    for (k = 0u; k < sizeof melodic / sizeof melodic[0]; ++k) {
        const ss_music_profile_id_t p = melodic[k];
        ss_music_form_info_t form;
        uint32_t seed;
        CHECK(ss_music_form_info(p, &form) == SS_MUSIC_OK);
        for (seed = 1u; seed < 24u; ++seed) {
            uint64_t start = 0u, s1;
            while (start < form.total_bars) {
                ss_music_form_position_t pos;
                uint32_t groups, g;
                CHECK(ss_music_form_at(p, start, &pos) == SS_MUSIC_OK && pos.bar_in_section == 0u);
                groups = pos.section_bars / 4u;
                CHECK(pos.section_bars % 4u == 0u && groups >= 1u && groups <= 3u);
                for (g = 0u; g < groups; ++g) {
                    const uint64_t b0 = start + 4u * g;
                    bar_t d = get(p, b0, seed), sy = get(p, b0 + 1u, seed), res = get(p, b0 + 3u, seed);
                    /* Compás denso con síncopa ligada al siguiente, resolución larga. */
                    CHECK(d.count >= 4u && d.count >= res.count);
                    CHECK(d.n[d.count - 1u].tick == 240u && 240u + d.n[d.count - 1u].gate > 288u);
                    CHECK(sy.n[0].tick >= 96u);
                    CHECK(res.n[0].tick == 0u && res.n[0].gate >= 180u);
                }
                if (groups >= 2u) { /* La última frase repite el ritmo de la primera. */
                    const uint64_t a = start, r = start + 4u * (groups - 1u);
                    bar_t a0 = get(p, a, seed), a1 = get(p, a + 1u, seed);
                    bar_t r0 = get(p, r, seed), r1 = get(p, r + 1u, seed);
                    CHECK(same_rhythm(&a0, &r0) && same_rhythm(&a1, &r1));
                }
                {   /* Cierre en la raíz del acorde del último compás. */
                    ss_music_chord_t c;
                    bar_t last = get(p, start + pos.section_bars - 1u, seed);
                    CHECK(ss_music_harmony_chord(p, start + pos.section_bars - 1u, &c) == SS_MUSIC_OK);
                    CHECK((last.n[0].pitch_midi - 57 - c.root + 120) % 12 == 0);
                }
                start += pos.section_bars;
            }
            /* Secciones del mismo rol y largo: misma melodía salvo el último
             * compás (la anacrusa depende de lo que sigue). */
            for (s1 = 0u; s1 < form.total_bars;) {
                ss_music_form_position_t p1, p2;
                uint64_t s2;
                CHECK(ss_music_form_at(p, s1, &p1) == SS_MUSIC_OK);
                for (s2 = s1 + p1.section_bars; s2 < form.total_bars; s2 += p2.section_bars) {
                    uint8_t b;
                    CHECK(ss_music_form_at(p, s2, &p2) == SS_MUSIC_OK);
                    if (melody_role(p1.section) != melody_role(p2.section) ||
                        p1.section_bars != p2.section_bars) continue;
                    for (b = 0u; b + 1u < p1.section_bars; ++b) {
                        bar_t x = get(p, s1 + b, seed), y = get(p, s2 + b, seed);
                        /* Misma armonía, misma melodía; si la armonía difiere (gato:
                         * media vuelta vs giros), al menos el mismo ritmo. */
                        ss_music_chord_t c1, c2;
                        CHECK(ss_music_harmony_chord(p, s1 + b, &c1) == SS_MUSIC_OK);
                        CHECK(ss_music_harmony_chord(p, s2 + b, &c2) == SS_MUSIC_OK);
                        CHECK(same_rhythm(&x, &y));
                        if (c1.root == c2.root && c1.quality == c2.quality && b < 2u) CHECK(same(&x, &y));
                    }
                }
                s1 += p1.section_bars;
            }
        }
    }
}

/* Zamba: secciones de 12 en tres frases A B A'; B no repite el ritmo de A. */
static void test_zamba_abaprime(void)
{
    uint32_t seed;
    unsigned differs = 0u;
    for (seed = 1u; seed < 64u; ++seed) {
        bar_t a = get(SS_MUSIC_PROFILE_ZAMBA, 8u, seed), b = get(SS_MUSIC_PROFILE_ZAMBA, 12u, seed);
        bar_t a1 = get(SS_MUSIC_PROFILE_ZAMBA, 9u, seed), b1 = get(SS_MUSIC_PROFILE_ZAMBA, 13u, seed);
        differs += !(same_rhythm(&a, &b) && same_rhythm(&a1, &b1));
    }
    CHECK(differs * 2u > 63u); /* B suele tener otro ritmo (celdas al azar). */
}

static void test_other_profiles_and_invalid(void)
{
    ss_music_melody_note_t n[SS_MUSIC_MELODY_MAX_PER_BAR];
    uint8_t count = 9u;
    int p;
    for (p = SS_MUSIC_PROFILE_ZAMBA; p <= SS_MUSIC_PROFILE_LIBRE; ++p)
        CHECK(ss_music_melody_available((ss_music_profile_id_t)p) == (p != SS_MUSIC_PROFILE_LIBRE));
    CHECK(ss_music_melody_has_thirds(SS_MUSIC_PROFILE_CHAMAME));
    CHECK(!ss_music_melody_has_thirds(SS_MUSIC_PROFILE_ZAMBA));
    CHECK(ss_music_melody_bar(SS_MUSIC_PROFILE_LIBRE, 3u, 1u, n, &count) == SS_MUSIC_OK && count == 0u);
    CHECK(ss_music_melody_bar((ss_music_profile_id_t)0, 0u, 1u, n, &count) == SS_MUSIC_INVALID);
    CHECK(ss_music_melody_bar((ss_music_profile_id_t)6, 0u, 1u, n, &count) == SS_MUSIC_INVALID);
    CHECK(ss_music_melody_bar(SS_MUSIC_PROFILE_CHACARERA, 0u, 1u, NULL, &count) == SS_MUSIC_INVALID);
    CHECK(ss_music_melody_bar(SS_MUSIC_PROFILE_CHACARERA, 0u, 1u, n, NULL) == SS_MUSIC_INVALID);
    CHECK(ss_music_melody_bar(SS_MUSIC_PROFILE_CHACARERA, UINT64_MAX, 1u, n, &count) == SS_MUSIC_OK);
    CHECK(count >= 1u);
}

int main(void)
{
    test_invariants();
    test_phrase_rules();
    test_zamba_abaprime();
    test_other_profiles_and_invalid();
    printf("melody: checks=%u failures=0\n", checks);
    return EXIT_SUCCESS;
}
