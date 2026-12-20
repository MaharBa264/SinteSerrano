/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_sound_bank.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
#define CHECK(c) do { ++checks; if (!(c)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
    exit(EXIT_FAILURE); \
} } while (0)

static void test_catalog(void)
{
    static const size_t expected[SS_SOUND_LAYERS] = {0u, 3u, 3u, 3u, 4u, 0u};
    uint8_t layer, seen[256] = {0};
    for (layer = 0u; layer < SS_SOUND_LAYERS; ++layer) {
        size_t i;
        CHECK(ss_sound_count(layer) == expected[layer]);
        for (i = 0u; i < ss_sound_count(layer); ++i) {
            ss_sound_info_t a, b;
            CHECK(ss_sound_at(layer, i, &a) == SS_AUDIO_OK);
            CHECK(a.layer == layer && a.id != SS_SOUND_NONE && !seen[a.id]);
            seen[a.id] = 1u;
            CHECK(a.name && strlen(a.name) > 0u && strlen(a.name) <= 16u);
            { const char *c; for (c = a.name; *c; ++c) CHECK((unsigned char)*c < 128u); } /* ASCII. */
            CHECK(a.is_kit == (layer == 3u) && a.tonal == (layer != 3u));
            CHECK(ss_sound_find(a.id, &b) == SS_AUDIO_OK && memcmp(&a, &b, sizeof a) == 0);
        }
        CHECK(ss_sound_at(layer, ss_sound_count(layer), &(ss_sound_info_t){0}) == SS_AUDIO_RANGE);
    }
    CHECK(ss_sound_count(SS_SOUND_LAYERS) == 0u);
}

static void test_assignment(void)
{
    ss_sound_assignment_t a, before;
    ss_sound_assignment_default(&a);
    CHECK(a.id[0] == SS_SOUND_NONE && a.id[5] == SS_SOUND_NONE);
    CHECK(a.id[1] == SS_SOUND_GUITARRA && a.id[2] == SS_SOUND_BORDON);
    CHECK(a.id[3] == SS_SOUND_KIT_LEGUERO && a.id[4] == SS_SOUND_VIOLIN);
    CHECK(ss_sound_assign(&a, 4u, SS_SOUND_QUENA) == SS_AUDIO_OK && a.id[4] == SS_SOUND_QUENA);
    CHECK(ss_sound_assign(&a, 3u, SS_SOUND_KIT_CAJON) == SS_AUDIO_OK && a.id[3] == SS_SOUND_KIT_CAJON);
    before = a;
    CHECK(ss_sound_assign(&a, 1u, SS_SOUND_VIOLIN) == SS_AUDIO_INVALID); /* Otra capa. */
    CHECK(ss_sound_assign(&a, 1u, 99u) == SS_AUDIO_INVALID);
    CHECK(ss_sound_assign(&a, 1u, SS_SOUND_NONE) == SS_AUDIO_INVALID);
    CHECK(ss_sound_assign(&a, 6u, SS_SOUND_GUITARRA) == SS_AUDIO_INVALID);
    CHECK(ss_sound_assign(NULL, 1u, SS_SOUND_GUITARRA) == SS_AUDIO_INVALID);
    CHECK(memcmp(&a, &before, sizeof a) == 0); /* Error: sin cambios. */
    CHECK(ss_sound_find(SS_SOUND_NONE, &(ss_sound_info_t){0}) == SS_AUDIO_INVALID);
    CHECK(ss_sound_find(SS_SOUND_GUITARRA, NULL) == SS_AUDIO_INVALID);
}

static void test_step(void)
{
    CHECK(ss_sound_step(4u, SS_SOUND_VIOLIN, 1) == SS_SOUND_QUENA);
    CHECK(ss_sound_step(4u, SS_SOUND_SINTE, 1) == SS_SOUND_VIOLIN);    /* Circular. */
    CHECK(ss_sound_step(4u, SS_SOUND_VIOLIN, -1) == SS_SOUND_SINTE);
    CHECK(ss_sound_step(4u, SS_SOUND_VIOLIN, 9) == SS_SOUND_QUENA);    /* 9 mod 4 = 1. */
    CHECK(ss_sound_step(4u, SS_SOUND_VIOLIN, -9) == SS_SOUND_SINTE);
    CHECK(ss_sound_step(3u, 99u, 1) == SS_SOUND_KIT_ELECTRONICO);      /* Desconocido: desde el primero. */
    CHECK(ss_sound_step(0u, SS_SOUND_NONE, 1) == SS_SOUND_NONE);
}

int main(void)
{
    test_catalog();
    test_assignment();
    test_step();
    printf("sound_bank: checks=%u failures=0\n", checks);
    return EXIT_SUCCESS;
}
