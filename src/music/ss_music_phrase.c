/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_phrase.h"

static ss_music_result_t validate_notes(const ss_music_scale_snapshot_t *scale,
    const ss_music_phrase_note_t *notes, uint32_t count, uint32_t duration)
{
    ss_music_scale_snapshot_t checked_scale;
    ss_music_result_t status;
    uint32_t i, j, covered_end = 0u;
    int has_pause = 0;
    if (!scale || !notes) return SS_MUSIC_INVALID;
    if (count < 3u || count > SS_MUSIC_MOTIF_MAX_NOTES ||
        duration == 0u || duration > SS_MUSIC_MOTIF_MAX_TICKS)
        return SS_MUSIC_RANGE;
    status = ss_music_scale_init(&checked_scale, scale->scale_id,
                                 scale->root_midi, scale->revision);
    if (status != SS_MUSIC_OK) return status;
    for (i = 0u; i < count; ++i) {
        uint8_t member;
        uint32_t end;
        if (notes[i].input_id == 0u) return SS_MUSIC_INVALID;
        for (j = 0u; j < i; ++j)
            if (notes[i].input_id == notes[j].input_id) return SS_MUSIC_INVALID;
        if (i != 0u && notes[i].offset_ticks < notes[i - 1u].offset_ticks)
            return SS_MUSIC_INVALID;
        if (notes[i].velocity == 0u || notes[i].velocity > 127u ||
            notes[i].offset_ticks >= duration || notes[i].gate_ticks == 0u ||
            notes[i].gate_ticks > duration - notes[i].offset_ticks)
            return SS_MUSIC_RANGE;
        status = ss_music_scale_contains(&checked_scale, notes[i].pitch_midi, &member);
        if (status != SS_MUSIC_OK) return status;
        if (!member) return SS_MUSIC_RANGE;
        end = notes[i].offset_ticks + notes[i].gate_ticks; /* Acotado por duration. */
        if (i != 0u && notes[i].offset_ticks > covered_end) has_pause = 1;
        if (end > covered_end) covered_end = end;
    }
    if (duration > covered_end) has_pause = 1;
    return has_pause ? SS_MUSIC_OK : SS_MUSIC_INVALID;
}

ss_music_result_t ss_music_motif_capture(ss_music_motif_t *out, uint64_t id,
    const ss_music_scale_snapshot_t *scale, const ss_music_phrase_note_t *notes,
    uint32_t count, uint32_t duration)
{
    ss_music_motif_t value = {0};
    ss_music_result_t status;
    uint32_t i;
    if (!out || id == 0u) return SS_MUSIC_INVALID;
    status = validate_notes(scale, notes, count, duration);
    if (status != SS_MUSIC_OK) return status;
    value.motif_id = id;
    value.scale = *scale;
    value.count = count;
    value.duration_ticks = duration;
    for (i = 0u; i < count; ++i) {
        value.notes[i] = notes[i];
        value.intervals[i] = (int16_t)((int)notes[i].pitch_midi - notes[0].pitch_midi);
    }
    *out = value;
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_motif_validate(const ss_music_motif_t *motif)
{
    ss_music_result_t status;
    uint32_t i;
    if (!motif || motif->motif_id == 0u) return SS_MUSIC_INVALID;
    status = validate_notes(&motif->scale, motif->notes, motif->count, motif->duration_ticks);
    if (status != SS_MUSIC_OK) return status;
    for (i = 0u; i < motif->count; ++i)
        if (motif->intervals[i] != (int)motif->notes[i].pitch_midi - motif->notes[0].pitch_midi)
            return SS_MUSIC_INVALID;
    return SS_MUSIC_OK;
}

static ss_music_result_t degree_of(const ss_music_scale_snapshot_t *scale,
                                  uint8_t pitch, int32_t *out)
{
    int32_t degree;
    /* MIDI0..127 y escalas de cardinalidad<=7: intervalo suficiente incluso
     * con root127. Búsqueda acotada, nunca recorre audio ni usa floats. */
    for (degree = -128; degree <= 128; ++degree) {
        uint8_t mapped;
        ss_music_result_t status = ss_music_scale_map_white(scale, degree, &mapped);
        if (status == SS_MUSIC_OK && mapped == pitch) {
            *out = degree;
            return SS_MUSIC_OK;
        }
        if (status != SS_MUSIC_OK && status != SS_MUSIC_RANGE) return status;
    }
    return SS_MUSIC_RANGE;
}

static uint32_t response_choice(uint32_t seed)
{
    uint32_t state = seed != 0u ? seed : UINT32_C(0x6D2B79F5);
    state ^= UINT32_C(0x1715609D); /* Stream de lead, capa4. */
    if (state == 0u) state = UINT32_C(0x6D2B79F5);
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state & 3u; /* 4 divide2^32: no sesgo de módulo. */
}

ss_music_result_t ss_music_phrase_respond(ss_music_response_t *out,
    const ss_music_motif_t *motif, uint32_t seed)
{
    static const int32_t shifts[4] = {1, -1, 2, -2};
    ss_music_response_t value = {0};
    int32_t degrees[SS_MUSIC_MOTIF_MAX_NOTES];
    uint8_t pitches[SS_MUSIC_MOTIF_MAX_NOTES];
    uint32_t i, attempt, choice;
    ss_music_result_t status;
    if (!out) return SS_MUSIC_INVALID;
    status = ss_music_motif_validate(motif);
    if (status != SS_MUSIC_OK) return status;
    value.source_motif_id = motif->motif_id;
    value.scale = motif->scale;
    value.count = motif->count;
    value.duration_ticks = motif->duration_ticks;
    value.seed = seed;
    value.algorithm_version = SS_MUSIC_RESPONSE_VERSION;
    for (i = 0u; i < motif->count; ++i) {
        value.notes[i] = motif->notes[i];
        status = degree_of(&motif->scale, motif->notes[i].pitch_midi, &degrees[i]);
        if (status != SS_MUSIC_OK) return status;
    }
    choice = response_choice(seed);
    for (attempt = 0u; attempt < 4u; ++attempt) {
        int valid = 1;
        int32_t shift = shifts[(choice + attempt) & 3u];
        for (i = 0u; i < motif->count; ++i) {
            status = ss_music_scale_map_white(&motif->scale, degrees[i] + shift, &pitches[i]);
            if (status != SS_MUSIC_OK) { valid = 0; break; }
        }
        if (valid) {
            for (i = 0u; i < motif->count; ++i) value.notes[i].pitch_midi = pitches[i];
            *out = value;
            return SS_MUSIC_OK;
        }
    }
    /* No cambiar notas de intentos fallidos. Última nota vecina conserva el
     * resto del motivo cuando MIDI0 y127 impiden transposición global. */
    for (attempt = 0u; attempt < 2u; ++attempt) {
        int32_t shift = ((choice + attempt) & 1u) == 0u ? 1 : -1;
        i = motif->count - 1u;
        status = ss_music_scale_map_white(&motif->scale, degrees[i] + shift, &pitches[i]);
        if (status == SS_MUSIC_OK) {
            value.notes[i].pitch_midi = pitches[i];
            *out = value;
            return SS_MUSIC_OK;
        }
    }
    return SS_MUSIC_RANGE;
}
