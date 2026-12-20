/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_form.h"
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
        CHECK(info.length >= 1u && info.length <= 64u);
        CHECK(ss_music_harmony_chord((ss_music_profile_id_t)p, 0u, &first) == SS_MUSIC_OK);
        /* Empieza en una función principal: tónica, dominante (introducción
         * del gato) o subdominante (introducción de la zamba). */
        CHECK(is_tonic(first, &info) || (first.root == -5 && first.quality == SS_MUSIC_CHORD_DOM7) ||
              first.root == 5);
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

/* Forma de la chacarera simple: intro, estrofa, interludio, estrofa,
 * interludio, estrofa, estribillo, 8 compases cada una, 56 en total. Cada
 * estrofa cierra V7 -> i justo antes del repique-vuelta del bombo, y el
 * bombo no suena en los primeros cuatro compases de la introducción. */
static void test_chacarera_form(void)
{
    static const uint8_t expected[] = {SS_MUSIC_SECTION_INTRO, SS_MUSIC_SECTION_VERSE,
        SS_MUSIC_SECTION_INTERLUDE, SS_MUSIC_SECTION_VERSE, SS_MUSIC_SECTION_INTERLUDE,
        SS_MUSIC_SECTION_VERSE, SS_MUSIC_SECTION_CHORUS};
    ss_music_form_info_t info;
    ss_music_form_position_t pos;
    ss_music_chord_t c7, c8;
    uint64_t bar;
    CHECK(ss_music_form_info(SS_MUSIC_PROFILE_CHACARERA, &info) == SS_MUSIC_OK);
    CHECK(info.total_bars == 56u && info.section_count == 7u);
    for (bar = 0u; bar < 112u; ++bar) {
        CHECK(ss_music_form_at(SS_MUSIC_PROFILE_CHACARERA, bar, &pos) == SS_MUSIC_OK);
        CHECK(pos.section == expected[(bar % 56u) / 8u] && pos.section_bars == 8u);
        CHECK(pos.bar_in_section == bar % 8u && pos.section_index == (bar % 56u) / 8u);
        CHECK(ss_music_form_layer_active(SS_MUSIC_PROFILE_CHACARERA, bar, 3u) ==
              !(bar % 56u < 4u));
        CHECK(ss_music_form_layer_active(SS_MUSIC_PROFILE_CHACARERA, bar, 1u));
        CHECK(ss_music_form_layer_active(SS_MUSIC_PROFILE_CHACARERA, bar, 2u));
        if (pos.section == SS_MUSIC_SECTION_VERSE && pos.bar_in_section == 7u) {
            CHECK(ss_music_harmony_chord(SS_MUSIC_PROFILE_CHACARERA, bar - 1u, &c7) == SS_MUSIC_OK);
            CHECK(ss_music_harmony_chord(SS_MUSIC_PROFILE_CHACARERA, bar, &c8) == SS_MUSIC_OK);
            CHECK(c7.root == -5 && c7.quality == SS_MUSIC_CHORD_DOM7);
            CHECK(c8.root == 0 && c8.quality == SS_MUSIC_CHORD_MINOR);
        }
    }
    /* Introducción e interludio comparten progresión; el estribillo difiere. */
    CHECK(ss_music_harmony_chord(SS_MUSIC_PROFILE_CHACARERA, 2u, &c7) == SS_MUSIC_OK);
    CHECK(ss_music_harmony_chord(SS_MUSIC_PROFILE_CHACARERA, 18u, &c8) == SS_MUSIC_OK);
    CHECK(c7.root == c8.root && c7.quality == c8.quality);
    CHECK(ss_music_harmony_chord(SS_MUSIC_PROFILE_CHACARERA, 48u, &c7) == SS_MUSIC_OK);
    CHECK(c7.root == -2 && c7.quality == SS_MUSIC_CHORD_DOM7);
}

/* Libre: un bucle de 8, todas las capas activas. */
static void test_loop_forms(void)
{
    static const ss_music_profile_id_t loops[] = {SS_MUSIC_PROFILE_LIBRE};
    ss_music_form_info_t info;
    ss_music_form_position_t pos;
    size_t i;
    uint8_t layer;
    for (i = 0u; i < sizeof loops / sizeof loops[0]; ++i) {
        CHECK(ss_music_form_info(loops[i], &info) == SS_MUSIC_OK);
        CHECK(info.total_bars == 8u && info.section_count == 1u);
        CHECK(ss_music_form_at(loops[i], 13u, &pos) == SS_MUSIC_OK);
        CHECK(pos.section == SS_MUSIC_SECTION_LOOP && pos.bar_in_section == 5u);
        for (layer = 1u; layer < SS_MUSIC_PROFILE_LAYERS; ++layer)
            CHECK(ss_music_form_layer_active(loops[i], 0u, layer));
        CHECK(!ss_music_form_layer_active(loops[i], 0u, 0u));
        CHECK(!ss_music_form_layer_active(loops[i], 0u, SS_MUSIC_PROFILE_LAYERS));
    }
    CHECK(ss_music_form_info((ss_music_profile_id_t)6, &info) == SS_MUSIC_INVALID);
    CHECK(ss_music_form_at((ss_music_profile_id_t)0, 0u, &pos) == SS_MUSIC_INVALID);
    CHECK(ss_music_form_at(SS_MUSIC_PROFILE_ZAMBA, 0u, NULL) == SS_MUSIC_INVALID);
    CHECK(!ss_music_form_layer_active((ss_music_profile_id_t)6, 0u, 1u));
    CHECK(ss_music_form_at(SS_MUSIC_PROFILE_CHACARERA, UINT64_MAX, &pos) == SS_MUSIC_OK);
    CHECK(pos.section_index == (UINT64_MAX % 56u) / 8u);
}

/* Zamba (44), gato cuyano (48) y chamamé (56): secciones de 4, 8 o 12, cada
 * sección con su progresión del mismo largo y cierre en la tónica. */
static void test_new_forms(void)
{
    static const struct { ss_music_profile_id_t p; uint16_t total; uint8_t sections; uint8_t bars[8]; } f[] = {
        {SS_MUSIC_PROFILE_ZAMBA, 44u, 4u, {8u, 12u, 12u, 12u}},
        {SS_MUSIC_PROFILE_GATO, 48u, 8u, {8u, 8u, 4u, 4u, 8u, 4u, 8u, 4u}},
        {SS_MUSIC_PROFILE_CHAMAME, 56u, 7u, {8u, 8u, 8u, 8u, 8u, 8u, 8u}}
    };
    size_t k;
    for (k = 0u; k < sizeof f / sizeof f[0]; ++k) {
        ss_music_form_info_t info;
        ss_music_harmony_info_t hinfo;
        uint64_t bar = 0u;
        uint8_t s;
        CHECK(ss_music_form_info(f[k].p, &info) == SS_MUSIC_OK);
        CHECK(info.total_bars == f[k].total && info.section_count == f[k].sections);
        CHECK(ss_music_harmony_info(f[k].p, &hinfo) == SS_MUSIC_OK && hinfo.length == f[k].total);
        for (s = 0u; s < f[k].sections; ++s) {
            ss_music_form_position_t pos;
            ss_music_chord_t last;
            uint8_t b;
            for (b = 0u; b < f[k].bars[s]; ++b) {
                CHECK(ss_music_form_at(f[k].p, bar + b, &pos) == SS_MUSIC_OK);
                CHECK(pos.section_index == s && pos.bar_in_section == b && pos.section_bars == f[k].bars[s]);
            }
            CHECK(ss_music_harmony_chord(f[k].p, bar + f[k].bars[s] - 1u, &last) == SS_MUSIC_OK);
            CHECK(is_tonic(last, &hinfo));
            bar += f[k].bars[s];
        }
    }
}

int main(void)
{
    test_progressions();
    test_intervals_and_invalid();
    test_chacarera_form();
    test_loop_forms();
    test_new_forms();
    printf("harmony+form: checks=%u failures=0\n", checks);
    return EXIT_SUCCESS;
}
