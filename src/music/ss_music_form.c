/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_form.h"

#include "ss_div64.h"

typedef struct {
    uint8_t section;
    uint8_t bars;
} section_t;

typedef struct {
    uint8_t count;
    section_t sections[SS_MUSIC_FORM_MAX_SECTIONS];
} form_t;

#define LOOP8 {1u, {{SS_MUSIC_SECTION_LOOP, 8u}}}
#define S(role, bars) {SS_MUSIC_SECTION_##role, bars}

/* Tablas v2: PROPUESTA PENDIENTE DE ESCUCHA HUMANA (informes en docs/ritmos).
 * Todas las secciones miden múltiplos de 4 (frases de cuatro compases). */
static const form_t forms[] = {
    /* Zamba: intro 8, estrofa 12, estrofa 12, estribillo 12 (44). */
    {4u, {S(INTRO, 8u), S(VERSE, 12u), S(VERSE, 12u), S(CHORUS, 12u)}},
    /* Chacarera simple (56). Secciones de 8 = ciclo del bombo llamador, así su
     * repique del compás 8 anuncia siempre un cambio de sección. */
    {7u, {S(INTRO, 8u), S(VERSE, 8u), S(INTERLUDE, 8u), S(VERSE, 8u),
          S(INTERLUDE, 8u), S(VERSE, 8u), S(CHORUS, 8u)}},
    /* Gato cuyano: intro 8; vuelta 8, giro 4, contragiro 4 (cantados),
     * zapateo 8 (instrumental), media vuelta 4, zapateo 8, giro final 4 (48). */
    {8u, {S(INTRO, 8u), S(VERSE, 8u), S(VERSE, 4u), S(VERSE, 4u),
          S(INTERLUDE, 8u), S(VERSE, 4u), S(INTERLUDE, 8u), S(VERSE, 4u)}},
    /* Chamamé canción: intro, estrofa, estrofa, estribillo, interludio,
     * estrofa, estribillo, de 8 cada una (56). */
    {7u, {S(INTRO, 8u), S(VERSE, 8u), S(VERSE, 8u), S(CHORUS, 8u),
          S(INTERLUDE, 8u), S(VERSE, 8u), S(CHORUS, 8u)}},
    LOOP8  /* Libre. */
};

static const form_t *find(ss_music_profile_id_t profile)
{
    if (profile < SS_MUSIC_PROFILE_ZAMBA || profile > SS_MUSIC_PROFILE_LIBRE) return 0;
    return &forms[profile - SS_MUSIC_PROFILE_ZAMBA];
}

static uint16_t total(const form_t *f)
{
    uint16_t t = 0u;
    uint8_t i;
    for (i = 0u; i < f->count; ++i) t = (uint16_t)(t + f->sections[i].bars);
    return t;
}

ss_music_result_t ss_music_form_info(ss_music_profile_id_t profile, ss_music_form_info_t *out)
{
    const form_t *f = find(profile);
    if (!f || !out) return SS_MUSIC_INVALID;
    out->total_bars = total(f);
    out->section_count = f->count;
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_form_at(ss_music_profile_id_t profile, uint64_t bar_index,
                                   ss_music_form_position_t *out)
{
    const form_t *f = find(profile);
    uint32_t bar;
    uint8_t i;
    if (!f || !out) return SS_MUSIC_INVALID;
    bar = (uint32_t)ss_umod64(bar_index, total(f));
    for (i = 0u; i < f->count; ++i) {
        if (bar < f->sections[i].bars) {
            out->section = f->sections[i].section;
            out->section_index = i;
            out->bar_in_section = (uint8_t)bar;
            out->section_bars = f->sections[i].bars;
            return SS_MUSIC_OK;
        }
        bar -= f->sections[i].bars;
    }
    return SS_MUSIC_INVALID; /* Inalcanzable con tablas válidas. */
}

int ss_music_form_layer_active(ss_music_profile_id_t profile, uint64_t bar_index, uint8_t layer)
{
    ss_music_form_position_t pos;
    if (layer < 1u || layer >= SS_MUSIC_PROFILE_LAYERS) return 0;
    if (ss_music_form_at(profile, bar_index, &pos) != SS_MUSIC_OK) return 0;
    /* Introducción de la chacarera: guitarra y bajo solos los primeros cuatro
     * compases; el bombo entra en el quinto y llama a la estrofa con el
     * repique del octavo. */
    if (profile == SS_MUSIC_PROFILE_CHACARERA && pos.section == SS_MUSIC_SECTION_INTRO &&
        layer == 3u && pos.bar_in_section < 4u) return 0;
    return 1;
}
