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

#define CH SS_MUSIC_PROFILE_CHACARERA

typedef struct {
    ss_music_melody_note_t n[SS_MUSIC_MELODY_MAX_PER_BAR];
    uint8_t count;
} bar_t;

static bar_t get(uint64_t bar, uint32_t seed)
{
    bar_t b;
    memset(&b, 0, sizeof b);
    CHECK(ss_music_melody_bar(CH, bar, seed, b.n, &b.count) == SS_MUSIC_OK);
    return b;
}

static int same(const bar_t *a, const bar_t *b)
{
    return a->count == b->count && memcmp(a->n, b->n, sizeof a->n[0] * a->count) == 0;
}

static int chord_tone(uint64_t bar, uint8_t pitch)
{
    ss_music_chord_t c;
    uint8_t iv[SS_MUSIC_HARMONY_MAX_TONES], n, i;
    CHECK(ss_music_harmony_chord(CH, bar, &c) == SS_MUSIC_OK);
    CHECK(ss_music_chord_intervals(c, iv, &n) == SS_MUSIC_OK);
    for (i = 0; i < n; ++i)
        if ((pitch - 57 - c.root - iv[i] + 120) % 12 == 0) return 1;
    return 0;
}

/* Invariantes de cada compás, para varias semillas y dos vueltas de forma. */
static void test_invariants(void)
{
    uint32_t seed;
    for (seed = 0u; seed < 64u; ++seed) {
        uint64_t bar;
        unsigned strong = 0u, strong_ct = 0u, moves = 0u, small = 0u;
        int prev = -1;
        for (bar = 0u; bar < 112u; ++bar) {
            bar_t b = get(bar, seed), again = get(bar, seed);
            uint8_t i;
            CHECK(same(&b, &again)); /* Función pura. */
            CHECK(b.count >= 1u);
            for (i = 0u; i < b.count; ++i) {
                const ss_music_melody_note_t *n = &b.n[i];
                CHECK(n->tick < 288u && n->gate >= 1u);
                CHECK(n->velocity >= 1u && n->velocity <= 127u);
                CHECK(n->pitch_midi >= SS_MUSIC_MELODY_LOW && n->pitch_midi <= SS_MUSIC_MELODY_HIGH);
                if (i > 0u) {
                    CHECK(n->tick > b.n[i - 1u].tick);
                    CHECK(b.n[i - 1u].tick + b.n[i - 1u].gate <= n->tick); /* Monofónica. */
                }
                /* Saltos de hasta una sexta mayor; el grueso por 2.as, 3.as y
                 * 4.as (corpus de Santillán). */
                if (prev >= 0) {
                    const int d = abs((int)n->pitch_midi - prev);
                    CHECK(d <= 9);
                    ++moves;
                    small += d <= 5;
                }
                prev = n->pitch_midi;
                if (n->tick == 0u || n->tick == 96u || n->tick == 144u || n->tick == 192u) {
                    ++strong;
                    strong_ct += (unsigned)chord_tone(bar, n->pitch_midi);
                }
            }
            /* Una nota ligada no pisa la primera del compás siguiente. */
            {
                bar_t next = get(bar + 1u, seed);
                const ss_music_melody_note_t *last = &b.n[b.count - 1u];
                CHECK((uint32_t)last->tick + last->gate <= 288u + next.n[0].tick);
            }
        }
        CHECK(strong_ct * 10u >= strong * 8u); /* >= 80 % de apoyos en tono del acorde. */
        CHECK(small * 20u >= moves * 17u);     /* >= 85 % de movimientos hasta una cuarta (96 % en total). */
    }
}

/* Forma: estrofas iguales salvo el cierre, intro igual al interludio,
 * estribillo distinto; densidad, síncopa y cierre en la tónica. */
static void test_form_rules(void)
{
    uint32_t seed;
    for (seed = 1u; seed < 32u; ++seed) {
        uint64_t k;
        bar_t v1_last = get(15u, seed), v2_last = get(31u, seed), v3_last = get(47u, seed);
        int chorus_differs = 0;
        for (k = 0u; k < 8u; ++k) {
            bar_t intro = get(k, seed), inter1 = get(16u + k, seed), inter2 = get(32u + k, seed);
            bar_t chorus = get(48u + k, seed), verse = get(8u + k, seed);
            CHECK(same(&intro, &inter1) && same(&intro, &inter2));
            if (k < 7u) {
                bar_t v2 = get(24u + k, seed), v3 = get(40u + k, seed);
                CHECK(same(&verse, &v2) && same(&verse, &v3));
            }
            chorus_differs |= !same(&chorus, &verse);
        }
        CHECK(chorus_differs);
        /* La estrofa que precede al estribillo lleva anacrusa; las que
         * preceden al interludio cierran con la nota larga sola. */
        CHECK(same(&v1_last, &v2_last));
        CHECK(v1_last.count == 1u && v3_last.count == 3u);
        CHECK(v1_last.n[0].pitch_midi % 12u == 9u); /* La. */
        CHECK(v3_last.n[0].pitch_midi % 12u == 9u);
        for (k = 0u; k < 56u; k += 8u) {
            bar_t b0 = get(k, seed), b1 = get(k + 1u, seed), b3 = get(k + 3u, seed);
            bar_t b4 = get(k + 4u, seed), b5 = get(k + 5u, seed);
            /* Densidad máxima al empezar el grupo, mínima en la resolución. */
            CHECK(b0.count >= b3.count && b4.count >= b3.count && b0.count >= 4u);
            CHECK(b3.n[0].tick == 0u && b3.n[0].gate >= 180u);
            /* Síncopa: la 6.a corchea de los compases 1 y 5 se liga sobre la barra. */
            CHECK(b0.n[b0.count - 1u].tick == 240u && 240u + b0.n[b0.count - 1u].gate > 288u);
            CHECK(b4.n[b4.count - 1u].tick == 240u && 240u + b4.n[b4.count - 1u].gate > 288u);
            CHECK(b1.n[0].tick >= 96u && b5.n[0].tick >= 96u);
            /* Repetición del motivo: mismo ritmo en los compases 5-6 que en 1-2. */
            {
                uint8_t i;
                CHECK(b0.count == b4.count && b1.count == b5.count);
                for (i = 0u; i < b0.count; ++i) CHECK(b0.n[i].tick == b4.n[i].tick);
                for (i = 0u; i < b1.count; ++i) CHECK(b1.n[i].tick == b5.n[i].tick);
            }
        }
    }
}

static void test_other_profiles_and_invalid(void)
{
    ss_music_melody_note_t n[SS_MUSIC_MELODY_MAX_PER_BAR];
    uint8_t count = 9u;
    int p;
    for (p = SS_MUSIC_PROFILE_ZAMBA; p <= SS_MUSIC_PROFILE_LIBRE; ++p) {
        CHECK(ss_music_melody_available((ss_music_profile_id_t)p) == (p == CH));
        if (p == CH) continue;
        count = 9u;
        CHECK(ss_music_melody_bar((ss_music_profile_id_t)p, 3u, 1u, n, &count) == SS_MUSIC_OK);
        CHECK(count == 0u);
    }
    CHECK(ss_music_melody_bar((ss_music_profile_id_t)0, 0u, 1u, n, &count) == SS_MUSIC_INVALID);
    CHECK(ss_music_melody_bar((ss_music_profile_id_t)6, 0u, 1u, n, &count) == SS_MUSIC_INVALID);
    CHECK(ss_music_melody_bar(CH, 0u, 1u, NULL, &count) == SS_MUSIC_INVALID);
    CHECK(ss_music_melody_bar(CH, 0u, 1u, n, NULL) == SS_MUSIC_INVALID);
    CHECK(ss_music_melody_bar(CH, UINT64_MAX, 1u, n, &count) == SS_MUSIC_OK && count >= 1u);
}

int main(void)
{
    test_invariants();
    test_form_rules();
    test_other_profiles_and_invalid();
    printf("melody: checks=%u failures=0\n", checks);
    return EXIT_SUCCESS;
}
