/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_harmony.h"

#include "ss_music_form.h"

/* Raíces relativas a la tónica La, en el registro -6..+5. */
#define I_   0
#define II_  2
#define III_ 3   /* Relativo mayor en tonalidad menor (Do en La menor). */
#define IV_  5
#define V_  (-5)
#define VI_ (-4)  /* bVI en menor (Fa en La menor). */
#define VII_ (-2) /* bVII en menor (Sol en La menor). */

#define MAJ SS_MUSIC_CHORD_MAJOR
#define MIN SS_MUSIC_CHORD_MINOR
#define D7 SS_MUSIC_CHORD_DOM7

typedef struct {
    uint8_t length;
    ss_music_chord_t chords[8];
} progression_t;

typedef struct {
    uint8_t minor_key;
    /* Progresión por sección (índice ss_music_section_t); 0 = usar la de LOOP. */
    const progression_t *by_section[5];
} harmony_t;

/* Tablas v1: PROPUESTA PENDIENTE DE ESCUCHA HUMANA (docs/ritmos). */
/* Zamba: i VII7 III V7 | i iv V7 i (Am G7 C E7 | Am Dm E7 Am). */
static const progression_t zamba_loop = {8u, {{I_, MIN}, {VII_, D7}, {III_, MAJ}, {V_, D7},
                                              {I_, MIN}, {IV_, MIN}, {V_, D7}, {I_, MIN}}};
/* Chacarera, estrofa: i i V7 i | VII7 III V7 i (Am Am E7 Am | G7 C E7 Am). */
static const progression_t chacarera_verse = {8u, {{I_, MIN}, {I_, MIN}, {V_, D7}, {I_, MIN},
                                                   {VII_, D7}, {III_, MAJ}, {V_, D7}, {I_, MIN}}};
/* Introducción e interludio: el círculo instrumental i–V7 (Am Am E7 E7 | E7 E7 Am Am). */
static const progression_t chacarera_intro = {8u, {{I_, MIN}, {I_, MIN}, {V_, D7}, {V_, D7},
                                                   {V_, D7}, {V_, D7}, {I_, MIN}, {I_, MIN}}};
/* Estribillo: pasa por el relativo mayor y vuelve (G7 C G7 C | E7 Am E7 Am). */
static const progression_t chacarera_chorus = {8u, {{VII_, D7}, {III_, MAJ}, {VII_, D7}, {III_, MAJ},
                                                    {V_, D7}, {I_, MIN}, {V_, D7}, {I_, MIN}}};
/* Gato, mayor: I I V7 I | I IV V7 I (A A E7 A | A D E7 A). */
static const progression_t gato_loop = {8u, {{I_, MAJ}, {I_, MAJ}, {V_, D7}, {I_, MAJ},
                                             {I_, MAJ}, {IV_, MAJ}, {V_, D7}, {I_, MAJ}}};
/* Chamamé, mayor: I I IV V7 | V7 V7 I I (A A D E7 | E7 E7 A A). */
static const progression_t chamame_loop = {8u, {{I_, MAJ}, {I_, MAJ}, {IV_, MAJ}, {V_, D7},
                                                {V_, D7}, {V_, D7}, {I_, MAJ}, {I_, MAJ}}};
/* Libre, modal sin dominante: i i bVI bVI | III III bVII bVII. */
static const progression_t libre_loop = {8u, {{I_, MIN}, {I_, MIN}, {VI_, MAJ}, {VI_, MAJ},
                                              {III_, MAJ}, {III_, MAJ}, {VII_, MAJ}, {VII_, MAJ}}};

static const harmony_t harmonies[] = {
    {1u, {&zamba_loop, 0, 0, 0, 0}},
    {1u, {&chacarera_verse, &chacarera_intro, &chacarera_verse, &chacarera_intro, &chacarera_chorus}},
    {0u, {&gato_loop, 0, 0, 0, 0}},
    {0u, {&chamame_loop, 0, 0, 0, 0}},
    {1u, {&libre_loop, 0, 0, 0, 0}}
};

static const harmony_t *find(ss_music_profile_id_t profile)
{
    if (profile < SS_MUSIC_PROFILE_ZAMBA || profile > SS_MUSIC_PROFILE_LIBRE) return 0;
    return &harmonies[profile - SS_MUSIC_PROFILE_ZAMBA];
}

ss_music_result_t ss_music_harmony_info(ss_music_profile_id_t profile,
                                        ss_music_harmony_info_t *out)
{
    const harmony_t *h = find(profile);
    ss_music_form_info_t form;
    if (!h || !out || ss_music_form_info(profile, &form) != SS_MUSIC_OK) return SS_MUSIC_INVALID;
    out->minor_key = h->minor_key;
    out->length = form.total_bars; /* Período armónico = vuelta completa de la forma. */
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_harmony_chord(ss_music_profile_id_t profile, uint64_t bar_index,
                                         ss_music_chord_t *out)
{
    const harmony_t *h = find(profile);
    const progression_t *p;
    ss_music_form_position_t pos;
    if (!h || !out || ss_music_form_at(profile, bar_index, &pos) != SS_MUSIC_OK)
        return SS_MUSIC_INVALID;
    p = pos.section < 5u && h->by_section[pos.section] ? h->by_section[pos.section]
                                                        : h->by_section[SS_MUSIC_SECTION_LOOP];
    *out = p->chords[pos.bar_in_section % p->length];
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_chord_intervals(ss_music_chord_t chord,
                                           uint8_t intervals[SS_MUSIC_HARMONY_MAX_TONES],
                                           uint8_t *count)
{
    if (!intervals || !count || chord.root < -6 || chord.root > 5) return SS_MUSIC_INVALID;
    intervals[0] = 0u;
    intervals[2] = 7u;
    switch (chord.quality) {
    case SS_MUSIC_CHORD_MAJOR: intervals[1] = 4u; *count = 3u; return SS_MUSIC_OK;
    case SS_MUSIC_CHORD_MINOR: intervals[1] = 3u; *count = 3u; return SS_MUSIC_OK;
    case SS_MUSIC_CHORD_DOM7: intervals[1] = 4u; intervals[3] = 10u; *count = 4u; return SS_MUSIC_OK;
    default: return SS_MUSIC_INVALID;
    }
}
