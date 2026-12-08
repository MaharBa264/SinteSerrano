/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_phrase.h"

#include <stdio.h>
#include <stdlib.h>

static unsigned checks;
#define CHECK(c) do { ++checks; if (!(c)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
    exit(EXIT_FAILURE); \
} } while (0)

static void fixture(ss_music_motif_t *motif)
{
    ss_music_scale_snapshot_t scale;
    const ss_music_phrase_note_t notes[] = {
        {11u, 7u, 19u, 60u, 90u},
        {12u, 53u, 37u, 64u, 80u},
        {13u, 121u, 5u, 67u, 70u}
    };
    CHECK(ss_music_scale_init(&scale, SS_MUSIC_IONIAN, 60u, 7u) == SS_MUSIC_OK);
    CHECK(ss_music_motif_capture(motif, 123u, &scale, notes, 3u, 150u) == SS_MUSIC_OK);
}

static int same_note(const ss_music_phrase_note_t *a, const ss_music_phrase_note_t *b)
{
    return a->input_id == b->input_id && a->offset_ticks == b->offset_ticks &&
        a->gate_ticks == b->gate_ticks && a->pitch_midi == b->pitch_midi &&
        a->velocity == b->velocity;
}

static int same_scale(const ss_music_scale_snapshot_t *a, const ss_music_scale_snapshot_t *b)
{
    return a->scale_id == b->scale_id && a->root_midi == b->root_midi && a->revision == b->revision;
}

static int same_motif(const ss_music_motif_t *a, const ss_music_motif_t *b)
{
    uint32_t i;
    if (a->motif_id != b->motif_id || !same_scale(&a->scale, &b->scale) ||
        a->count != b->count || a->duration_ticks != b->duration_ticks) return 0;
    for (i = 0; i < a->count; ++i)
        if (!same_note(&a->notes[i], &b->notes[i]) || a->intervals[i] != b->intervals[i]) return 0;
    return 1;
}

static int same_response(const ss_music_response_t *a, const ss_music_response_t *b)
{
    uint32_t i;
    if (a->source_motif_id != b->source_motif_id || !same_scale(&a->scale, &b->scale) ||
        a->seed != b->seed || a->algorithm_version != b->algorithm_version ||
        a->count != b->count || a->duration_ticks != b->duration_ticks) return 0;
    for (i = 0; i < a->count; ++i) if (!same_note(&a->notes[i], &b->notes[i])) return 0;
    return 1;
}

static void capture_snapshot_intervals_and_manual_timing(void)
{
    ss_music_motif_t motif, copy;
    ss_music_scale_snapshot_t next;
    fixture(&motif);
    CHECK(ss_music_motif_validate(&motif) == SS_MUSIC_OK);
    CHECK(motif.motif_id == 123u && motif.count == 3u && motif.duration_ticks == 150u);
    CHECK(motif.intervals[0] == 0 && motif.intervals[1] == 4 && motif.intervals[2] == 7);
    CHECK(motif.notes[0].offset_ticks == 7u && motif.notes[1].offset_ticks == 53u);
    CHECK(motif.notes[2].offset_ticks == 121u && motif.notes[2].gate_ticks == 5u);
    copy = motif;
    next = motif.scale;
    CHECK(ss_music_scale_init(&next, SS_MUSIC_HARMONIC_MINOR, 62u, 8u) == SS_MUSIC_OK);
    CHECK(same_motif(&copy, &motif) && motif.scale.root_midi == 60u && motif.scale.revision == 7u);
    motif.notes[1].pitch_midi = 62u;
    CHECK(ss_music_motif_validate(&motif) == SS_MUSIC_INVALID); /* Intervalo manipulado. */
    CHECK(copy.notes[1].pitch_midi == 64u && copy.intervals[1] == 4);
}

static void real_pause_uses_union_and_explicit_tail(void)
{
    ss_music_scale_snapshot_t scale;
    ss_music_motif_t motif;
    ss_music_phrase_note_t notes[] = {
        {1u, 0u, 48u, 60u, 90u}, {2u, 48u, 48u, 62u, 90u}, {3u, 96u, 48u, 64u, 90u}
    };
    CHECK(ss_music_scale_init(&scale, SS_MUSIC_IONIAN, 60u, 1u) == SS_MUSIC_OK);
    CHECK(ss_music_motif_capture(&motif, 1u, &scale, notes, 3u, 144u) == SS_MUSIC_INVALID);
    CHECK(ss_music_motif_capture(&motif, 1u, &scale, notes, 3u, 145u) == SS_MUSIC_OK);
    notes[0].offset_ticks = 48u; notes[1].offset_ticks = 96u; notes[2].offset_ticks = 144u;
    CHECK(ss_music_motif_capture(&motif, 1u, &scale, notes, 3u, 192u) == SS_MUSIC_INVALID);
    /* Dos notas cortas aparentan hueco; una sostenida cubre toda la frase. */
    notes[0].offset_ticks = 0u; notes[0].gate_ticks = 144u;
    notes[1].offset_ticks = 48u; notes[1].gate_ticks = 1u;
    notes[2].offset_ticks = 96u; notes[2].gate_ticks = 1u;
    CHECK(ss_music_motif_capture(&motif, 1u, &scale, notes, 3u, 144u) == SS_MUSIC_INVALID);
    CHECK(ss_music_motif_capture(&motif, 1u, &scale, notes, 3u, 145u) == SS_MUSIC_OK);
    notes[0].gate_ticks = 24u; notes[1].gate_ticks = 48u;
    notes[2].offset_ticks = 144u; notes[2].gate_ticks = 48u;
    CHECK(ss_music_motif_capture(&motif, 1u, &scale, notes, 3u, 192u) == SS_MUSIC_OK);
    /* Acorde repetido: tres eventos diferentes, pausa final real. */
    notes[1].offset_ticks = 0u; notes[2].offset_ticks = 0u;
    CHECK(ss_music_motif_capture(&motif, 1u, &scale, notes, 3u, 96u) == SS_MUSIC_OK);
}

static void invalid_capture_is_atomic_and_bounded(void)
{
    ss_music_motif_t motif, before;
    ss_music_phrase_note_t notes[SS_MUSIC_MOTIF_MAX_NOTES];
    ss_music_scale_snapshot_t scale;
    uint32_t i;
    fixture(&motif); before = motif; scale = motif.scale;
    for (i = 0; i < SS_MUSIC_MOTIF_MAX_NOTES; ++i) {
        notes[i] = motif.notes[i % 3u]; notes[i].input_id = i + 1u;
        notes[i].offset_ticks = i * 96u; notes[i].gate_ticks = 48u;
    }
    CHECK(ss_music_motif_capture(&motif, 9u, &scale, notes, 16u, 1536u) == SS_MUSIC_OK);
    CHECK(motif.count == 16u && motif.duration_ticks == 1536u);
    motif = before;
    CHECK(ss_music_motif_capture(&motif, 9u, &scale, notes, 17u, 1536u) == SS_MUSIC_RANGE);
    CHECK(same_motif(&motif, &before));
    CHECK(ss_music_motif_capture(&motif, 9u, &scale, notes, 2u, 1536u) == SS_MUSIC_RANGE);
    CHECK(ss_music_motif_capture(&motif, 9u, &scale, notes, 3u, 1537u) == SS_MUSIC_RANGE);
    CHECK(ss_music_motif_capture(&motif, 9u, &scale, notes, 3u, 0u) == SS_MUSIC_RANGE);
    CHECK(ss_music_motif_capture(&motif, 0u, &scale, notes, 3u, 300u) == SS_MUSIC_INVALID);
    notes[1].input_id = notes[0].input_id;
    CHECK(ss_music_motif_capture(&motif, 9u, &scale, notes, 3u, 300u) == SS_MUSIC_INVALID);
    notes[1].input_id = 2u; notes[0].input_id = 0u;
    CHECK(ss_music_motif_capture(&motif, 9u, &scale, notes, 3u, 300u) == SS_MUSIC_INVALID);
    notes[0].input_id = 1u; notes[1].offset_ticks = 0u; notes[0].offset_ticks = 1u;
    CHECK(ss_music_motif_capture(&motif, 9u, &scale, notes, 3u, 300u) == SS_MUSIC_INVALID);
    notes[0].offset_ticks = 0u; notes[1].offset_ticks = 96u; notes[0].gate_ticks = 0u;
    CHECK(ss_music_motif_capture(&motif, 9u, &scale, notes, 3u, 300u) == SS_MUSIC_RANGE);
    notes[0].gate_ticks = UINT32_MAX;
    CHECK(ss_music_motif_capture(&motif, 9u, &scale, notes, 3u, 300u) == SS_MUSIC_RANGE);
    notes[0].gate_ticks = 48u; notes[2].offset_ticks = UINT32_MAX;
    CHECK(ss_music_motif_capture(&motif, 9u, &scale, notes, 3u, 300u) == SS_MUSIC_RANGE);
    notes[2].offset_ticks = 290u; notes[2].gate_ticks = 11u;
    CHECK(ss_music_motif_capture(&motif, 9u, &scale, notes, 3u, 300u) == SS_MUSIC_RANGE);
    notes[2].offset_ticks = 192u; notes[2].gate_ticks = 48u; notes[0].pitch_midi = 61u;
    CHECK(ss_music_motif_capture(&motif, 9u, &scale, notes, 3u, 300u) == SS_MUSIC_RANGE);
    notes[0].pitch_midi = 255u;
    CHECK(ss_music_motif_capture(&motif, 9u, &scale, notes, 3u, 300u) == SS_MUSIC_RANGE);
    notes[0].pitch_midi = 60u; notes[0].velocity = 0u;
    CHECK(ss_music_motif_capture(&motif, 9u, &scale, notes, 3u, 300u) == SS_MUSIC_RANGE);
    notes[0].velocity = 128u;
    CHECK(ss_music_motif_capture(&motif, 9u, &scale, notes, 3u, 300u) == SS_MUSIC_RANGE);
    CHECK(same_motif(&motif, &before));
    CHECK(ss_music_motif_capture(NULL, 1u, &scale, notes, 3u, 300u) == SS_MUSIC_INVALID);
    CHECK(ss_music_motif_capture(&motif, 1u, NULL, notes, 3u, 300u) == SS_MUSIC_INVALID);
    CHECK(ss_music_motif_capture(&motif, 1u, &scale, NULL, 3u, 300u) == SS_MUSIC_INVALID);
    CHECK(ss_music_motif_validate(NULL) == SS_MUSIC_INVALID);
    scale.scale_id = (ss_music_scale_id_t)99;
    CHECK(ss_music_motif_capture(&motif, 1u, &scale, before.notes, 3u, 150u) == SS_MUSIC_INVALID);
    scale = before.scale; scale.root_midi = 255u;
    CHECK(ss_music_motif_capture(&motif, 1u, &scale, before.notes, 3u, 150u) == SS_MUSIC_RANGE);
}

static void seeded_response_is_original_and_preserves_rhythm(void)
{
    ss_music_motif_t motif, before;
    ss_music_response_t a, again, b, zero;
    uint32_t i;
    fixture(&motif); before = motif;
    CHECK(ss_music_phrase_respond(&a, &motif, 1u) == SS_MUSIC_OK);
    CHECK(ss_music_phrase_respond(&again, &motif, 1u) == SS_MUSIC_OK);
    CHECK(same_response(&a, &again));
    CHECK(ss_music_phrase_respond(&b, &motif, 2u) == SS_MUSIC_OK);
    CHECK(a.notes[0].pitch_midi != b.notes[0].pitch_midi);
    CHECK(ss_music_phrase_respond(&zero, &motif, 0u) == SS_MUSIC_OK);
    CHECK(zero.seed == 0u && zero.algorithm_version == 1u);
    CHECK(a.source_motif_id == motif.motif_id && same_scale(&a.scale, &motif.scale));
    CHECK(a.count == motif.count && a.duration_ticks == motif.duration_ticks);
    for (i = 0; i < motif.count; ++i) {
        CHECK(a.notes[i].input_id == motif.notes[i].input_id);
        CHECK(a.notes[i].offset_ticks == motif.notes[i].offset_ticks);
        CHECK(a.notes[i].gate_ticks == motif.notes[i].gate_ticks);
        CHECK(a.notes[i].velocity == motif.notes[i].velocity);
        CHECK(a.notes[i].pitch_midi != motif.notes[i].pitch_midi);
    }
    CHECK(same_motif(&motif, &before));
    again = a;
    motif.intervals[1] = 99;
    CHECK(ss_music_phrase_respond(&a, &motif, 1u) == SS_MUSIC_INVALID);
    CHECK(same_response(&a, &again));
    CHECK(ss_music_phrase_respond(NULL, &before, 1u) == SS_MUSIC_INVALID);
    CHECK(ss_music_phrase_respond(&a, NULL, 1u) == SS_MUSIC_INVALID);
}

static void boundary_fallback_and_all_scales(void)
{
    const uint16_t masks[9] = {0xAB5,0x6AD,0x5AB,0xAD5,0x6B5,0x5AD,0x295,0x4A9,0x9AD};
    ss_music_scale_snapshot_t scale;
    ss_music_motif_t motif;
    ss_music_response_t response, again;
    ss_music_phrase_note_t notes[] = {
        {1u,0u,24u,0u,90u}, {2u,48u,24u,64u,90u}, {3u,96u,24u,127u,90u}
    };
    unsigned mode, root, seed;
    CHECK(ss_music_scale_init(&scale, SS_MUSIC_IONIAN, 60u, 1u) == SS_MUSIC_OK);
    CHECK(ss_music_motif_capture(&motif, 1u, &scale, notes, 3u, 144u) == SS_MUSIC_OK);
    for (seed = 0; seed < 16u; ++seed) {
        CHECK(ss_music_phrase_respond(&response, &motif, seed) == SS_MUSIC_OK);
        CHECK(response.notes[0].pitch_midi == 0u && response.notes[1].pitch_midi == 64u);
        CHECK(response.notes[2].pitch_midi == 125u && motif.notes[2].pitch_midi == 127u);
    }
    notes[0].pitch_midi = 127u; notes[2].pitch_midi = 0u;
    CHECK(ss_music_motif_capture(&motif, 1u, &scale, notes, 3u, 144u) == SS_MUSIC_OK);
    CHECK(motif.intervals[1] == -63 && motif.intervals[2] == -127);
    CHECK(ss_music_phrase_respond(&response, &motif, 1u) == SS_MUSIC_OK);
    CHECK(response.notes[2].pitch_midi == 2u && motif.notes[2].pitch_midi == 0u);
    for (mode = 0; mode < 9u; ++mode) for (root = 0; root < 128u; ++root) {
        unsigned pitch, count = 0u, i;
        CHECK(ss_music_scale_init(&scale, (ss_music_scale_id_t)mode, root, root) == SS_MUSIC_OK);
        /* Fixture de tres pitches de la escala, máscara independiente. */
        for (pitch = 0; pitch < 128u && count < 3u; ++pitch)
            if ((masks[mode] >> ((pitch + 132u - root) % 12u)) & 1u)
                notes[count++].pitch_midi = (uint8_t)pitch;
        CHECK(count == 3u);
        CHECK(ss_music_motif_capture(&motif, 7u, &scale, notes, 3u, 144u) == SS_MUSIC_OK);
        for (seed = 0; seed < 8u; ++seed) {
            unsigned changed = 0u;
            CHECK(ss_music_phrase_respond(&response, &motif, seed) == SS_MUSIC_OK);
            CHECK(ss_music_phrase_respond(&again, &motif, seed) == SS_MUSIC_OK);
            CHECK(same_response(&response, &again));
            CHECK(same_scale(&response.scale, &scale));
            for (i = 0; i < 3u; ++i) {
                unsigned relative = (response.notes[i].pitch_midi + 132u - root) % 12u;
                CHECK(response.notes[i].pitch_midi <= 127u && ((masks[mode] >> relative) & 1u));
                CHECK(response.notes[i].offset_ticks == notes[i].offset_ticks);
                CHECK(response.notes[i].gate_ticks == notes[i].gate_ticks);
                changed += response.notes[i].pitch_midi != notes[i].pitch_midi;
            }
            CHECK(changed > 0u);
        }
    }
}

int main(void)
{
    capture_snapshot_intervals_and_manual_timing();
    real_pause_uses_union_and_explicit_tail();
    invalid_capture_is_atomic_and_bounded();
    seeded_response_is_original_and_preserves_rhythm();
    boundary_fallback_and_all_scales();
    printf("phrase: PASS (%u checks)\n", checks);
    return EXIT_SUCCESS;
}
