/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_harmony.h"

#include <stdio.h>
#include <stdlib.h>

static unsigned checks;
#define CHECK(c) do { ++checks; if (!(c)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
    exit(EXIT_FAILURE); \
} } while (0)

static int is_tonic(ss_music_chord_t c, const ss_music_harmony_info_t *info)
{
    return c.root == 0 && c.quality == (info->minor_key ? SS_MUSIC_CHORD_MINOR : SS_MUSIC_CHORD_MAJOR);
}

/* Cada progresión empieza y termina en la tónica, se repite y queda en el
 * registro -6..+5; las que tienen dominante resuelven V7 -> I. */
static void test_progressions(void)
{
    int p;
    for (p = SS_MUSIC_PROFILE_ZAMBA; p <= SS_MUSIC_PROFILE_LIBRE; ++p) {
        ss_music_harmony_info_t info;
        ss_music_chord_t c, next, first;
        uint64_t bar;
        unsigned v7_to_i = 0u, v7 = 0u;
        CHECK(ss_music_harmony_info((ss_music_profile_id_t)p, &info) == SS_MUSIC_OK);
        CHECK(info.length >= 1u && info.length <= 16u);
        CHECK(ss_music_harmony_chord((ss_music_profile_id_t)p, 0u, &first) == SS_MUSIC_OK);
        CHECK(is_tonic(first, &info));
        CHECK(ss_music_harmony_chord((ss_music_profile_id_t)p, info.length - 1u, &c) == SS_MUSIC_OK);
        if (p != SS_MUSIC_PROFILE_LIBRE) CHECK(is_tonic(c, &info));
        for (bar = 0u; bar < info.length; ++bar) {
            uint8_t iv[SS_MUSIC_HARMONY_MAX_TONES], n;
            CHECK(ss_music_harmony_chord((ss_music_profile_id_t)p, bar, &c) == SS_MUSIC_OK);
            CHECK(ss_music_harmony_chord((ss_music_profile_id_t)p, bar + 1u, &next) == SS_MUSIC_OK);
            CHECK(c.root >= -6 && c.root <= 5);
            CHECK(ss_music_chord_intervals(c, iv, &n) == SS_MUSIC_OK);
            CHECK((n == 4u) == (c.quality == SS_MUSIC_CHORD_DOM7));
            if (c.quality == SS_MUSIC_CHORD_DOM7 && c.root == -5) {
                ++v7;
                /* La dominante va a la tónica o se prolonga. */
                CHECK(is_tonic(next, &info) || (next.root == -5 && next.quality == SS_MUSIC_CHORD_DOM7));
                v7_to_i += is_tonic(next, &info);
            }
        }
        if (p != SS_MUSIC_PROFILE_LIBRE) CHECK(v7 > 0u && v7_to_i > 0u);
        else CHECK(v7 == 0u);
        /* Periódica, incluso en el extremo de uint64. */
        CHECK(ss_music_harmony_chord((ss_music_profile_id_t)p, (uint64_t)info.length * 1000003u, &c) == SS_MUSIC_OK);
        CHECK(c.root == first.root && c.quality == first.quality);
        CHECK(ss_music_harmony_chord((ss_music_profile_id_t)p, UINT64_MAX, &c) == SS_MUSIC_OK);
        CHECK(ss_music_harmony_chord((ss_music_profile_id_t)p, UINT64_MAX % info.length, &next) == SS_MUSIC_OK);
        CHECK(c.root == next.root && c.quality == next.quality);
    }
}

static void test_intervals_and_invalid(void)
{
    uint8_t iv[SS_MUSIC_HARMONY_MAX_TONES], n = 9u;
    ss_music_chord_t c = {0, SS_MUSIC_CHORD_MINOR};
    ss_music_harmony_info_t info;
    CHECK(ss_music_chord_intervals(c, iv, &n) == SS_MUSIC_OK && n == 3u);
    CHECK(iv[0] == 0u && iv[1] == 3u && iv[2] == 7u);
    c.quality = SS_MUSIC_CHORD_MAJOR;
    CHECK(ss_music_chord_intervals(c, iv, &n) == SS_MUSIC_OK && n == 3u && iv[1] == 4u);
    c.quality = SS_MUSIC_CHORD_DOM7;
    CHECK(ss_music_chord_intervals(c, iv, &n) == SS_MUSIC_OK && n == 4u && iv[3] == 10u);
    c.quality = 3u;
    CHECK(ss_music_chord_intervals(c, iv, &n) == SS_MUSIC_INVALID);
    c.quality = SS_MUSIC_CHORD_MAJOR; c.root = 6;
    CHECK(ss_music_chord_intervals(c, iv, &n) == SS_MUSIC_INVALID);
    c.root = 0;
    CHECK(ss_music_chord_intervals(c, NULL, &n) == SS_MUSIC_INVALID);
    CHECK(ss_music_chord_intervals(c, iv, NULL) == SS_MUSIC_INVALID);
    CHECK(ss_music_harmony_info((ss_music_profile_id_t)0, &info) == SS_MUSIC_INVALID);
    CHECK(ss_music_harmony_info((ss_music_profile_id_t)6, &info) == SS_MUSIC_INVALID);
    CHECK(ss_music_harmony_info(SS_MUSIC_PROFILE_ZAMBA, NULL) == SS_MUSIC_INVALID);
    CHECK(ss_music_harmony_chord((ss_music_profile_id_t)6, 0u, &c) == SS_MUSIC_INVALID);
    CHECK(ss_music_harmony_chord(SS_MUSIC_PROFILE_ZAMBA, 0u, NULL) == SS_MUSIC_INVALID);
}

/* La chacarera cierra el ciclo de 8 compases en la tónica, justo después del
 * repique del bombo en el compás 8: la vuelta cae sobre el i. */
static void test_chacarera_cadence(void)
{
    ss_music_chord_t c7, c8;
    CHECK(ss_music_harmony_chord(SS_MUSIC_PROFILE_CHACARERA, 6u, &c7) == SS_MUSIC_OK);
    CHECK(ss_music_harmony_chord(SS_MUSIC_PROFILE_CHACARERA, 7u, &c8) == SS_MUSIC_OK);
    CHECK(c7.root == -5 && c7.quality == SS_MUSIC_CHORD_DOM7);
    CHECK(c8.root == 0 && c8.quality == SS_MUSIC_CHORD_MINOR);
}

int main(void)
{
    test_progressions();
    test_intervals_and_invalid();
    test_chacarera_cadence();
    printf("harmony: checks=%u failures=0\n", checks);
    return EXIT_SUCCESS;
}
