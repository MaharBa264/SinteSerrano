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
    ss_music_chord_t chords[12];
} progression_t;

typedef struct {
    uint8_t minor_key;
    /* Progresión por sección de la forma (mismo índice que ss_music_form). */
    const progression_t *by_section[SS_MUSIC_FORM_MAX_SECTIONS];
} harmony_t;

#define C_(r, q) {r, q}
#define Am C_(I_, MIN)
#define A_ C_(I_, MAJ)
#define A7 C_(I_, D7)
#define Dm C_(IV_, MIN)
#define D_ C_(IV_, MAJ)
#define E7 C_(V_, D7)
#define G7 C_(VII_, D7)
#define G_ C_(VII_, MAJ)
#define C_M C_(III_, MAJ)
#define C7 C_(III_, D7)
#define F_ C_(VI_, MAJ)

/* Tablas v3: PROPUESTA PENDIENTE DE ESCUCHA HUMANA (docs/ritmos). */
/* Zamba, La menor con bimodalidad (Aretz): exposición en la tónica,
 * diferenciación por el relativo mayor y conclusión cadencial. */
static const progression_t zamba_intro = {8u, {Dm, Am, E7, Am, Dm, Am, E7, Am}};
static const progression_t zamba_verse = {12u, {Am, Am, E7, Am, G7, C_M, E7, Am, Dm, Am, E7, Am}};
static const progression_t zamba_chorus = {12u, {C_M, G7, G7, C_M, C7, F_, E7, Am, Dm, Am, E7, Am}};
/* Chacarera (Santillán: un acorde por compás, cadencias V7-I). */
static const progression_t chacarera_verse = {8u, {Am, Am, E7, Am, G7, C_M, E7, Am}};
static const progression_t chacarera_intro = {8u, {Am, Am, E7, E7, E7, E7, Am, Am}};
static const progression_t chacarera_chorus = {8u, {G7, C_M, G7, C_M, E7, Am, E7, Am}};
/* Gato cuyano, La mayor. Introducción V-I alternado. */
static const progression_t gato_intro = {8u, {E7, A_, E7, A_, E7, A_, E7, A_}};
static const progression_t gato_vuelta = {8u, {A_, A_, E7, A_, A_, D_, E7, A_}};
static const progression_t gato_giro = {4u, {D_, A_, E7, A_}};
static const progression_t gato_zapateo = {8u, {A_, E7, A_, E7, A_, E7, E7, A_}};
static const progression_t gato_media = {4u, {A_, D_, E7, A_}};
/* Chamamé, La mayor. */
static const progression_t chamame_intro = {8u, {A_, E7, E7, A_, A_, E7, E7, A_}};
static const progression_t chamame_verse = {8u, {A_, A_, E7, E7, A_, A7, D_, A_}};
static const progression_t chamame_chorus = {8u, {D_, A_, E7, A_, D_, A_, E7, A_}};
/* Libre, modal sin dominante: i i bVI bVI | III III bVII bVII. */
static const progression_t libre_loop = {8u, {Am, Am, F_, F_, C_M, C_M, G_, G_}};

static const harmony_t harmonies[] = {
    {1u, {&zamba_intro, &zamba_verse, &zamba_verse, &zamba_chorus}},
    {1u, {&chacarera_intro, &chacarera_verse, &chacarera_intro, &chacarera_verse,
          &chacarera_intro, &chacarera_verse, &chacarera_chorus}},
    {0u, {&gato_intro, &gato_vuelta, &gato_giro, &gato_giro, &gato_zapateo, &gato_media,
          &gato_zapateo, &gato_giro}},
    {0u, {&chamame_intro, &chamame_verse, &chamame_verse, &chamame_chorus, &chamame_intro,
          &chamame_verse, &chamame_chorus}},
    {1u, {&libre_loop}}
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
    p = pos.section_index < SS_MUSIC_FORM_MAX_SECTIONS ? h->by_section[pos.section_index] : 0;
    if (!p) return SS_MUSIC_INVALID;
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
