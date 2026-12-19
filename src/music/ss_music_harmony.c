/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_harmony.h"

#include "ss_div64.h"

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
    uint8_t minor_key;
    uint8_t length;
    ss_music_chord_t chords[8];
} progression_t;

/* Tablas v1: PROPUESTA PENDIENTE DE ESCUCHA HUMANA (docs/ritmos). */
static const progression_t progressions[] = {
    /* Zamba: i VII7 III V7 | i iv V7 i (Am G7 C E7 | Am Dm E7 Am). */
    {1u, 8u, {{I_, MIN}, {VII_, D7}, {III_, MAJ}, {V_, D7},
              {I_, MIN}, {IV_, MIN}, {V_, D7}, {I_, MIN}}},
    /* Chacarera: i i V7 i | VII7 III V7 i (Am Am E7 Am | G7 C E7 Am). */
    {1u, 8u, {{I_, MIN}, {I_, MIN}, {V_, D7}, {I_, MIN},
              {VII_, D7}, {III_, MAJ}, {V_, D7}, {I_, MIN}}},
    /* Gato, mayor: I I V7 I | I IV V7 I (A A E7 A | A D E7 A). */
    {0u, 8u, {{I_, MAJ}, {I_, MAJ}, {V_, D7}, {I_, MAJ},
              {I_, MAJ}, {IV_, MAJ}, {V_, D7}, {I_, MAJ}}},
    /* Chamamé, mayor: I I IV V7 | V7 V7 I I (A A D E7 | E7 E7 A A). */
    {0u, 8u, {{I_, MAJ}, {I_, MAJ}, {IV_, MAJ}, {V_, D7},
              {V_, D7}, {V_, D7}, {I_, MAJ}, {I_, MAJ}}},
    /* Libre, modal sin dominante: i i bVI bVI | III III bVII bVII. */
    {1u, 8u, {{I_, MIN}, {I_, MIN}, {VI_, MAJ}, {VI_, MAJ},
              {III_, MAJ}, {III_, MAJ}, {VII_, MAJ}, {VII_, MAJ}}}
};

static const progression_t *find(ss_music_profile_id_t profile)
{
    if (profile < SS_MUSIC_PROFILE_ZAMBA || profile > SS_MUSIC_PROFILE_LIBRE) return 0;
    return &progressions[profile - SS_MUSIC_PROFILE_ZAMBA];
}

ss_music_result_t ss_music_harmony_info(ss_music_profile_id_t profile,
                                        ss_music_harmony_info_t *out)
{
    const progression_t *p = find(profile);
    if (!p || !out) return SS_MUSIC_INVALID;
    out->minor_key = p->minor_key;
    out->length = p->length;
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_harmony_chord(ss_music_profile_id_t profile, uint64_t bar_index,
                                         ss_music_chord_t *out)
{
    const progression_t *p = find(profile);
    if (!p || !out) return SS_MUSIC_INVALID;
    *out = p->chords[ss_umod64(bar_index, p->length)];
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
