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

/* Mezclador de la variación: dominio propio, sin estado global. */
static uint32_t vary_mix(uint32_t seed, uint32_t index, uint32_t salt)
{
    uint32_t x = seed != 0u ? seed : UINT32_C(0x6D2B79F5);
    x ^= UINT32_C(0x9E3779B9) ^ salt;
    x ^= x >> 16; x *= UINT32_C(0x7FEB352D);
    x ^= x >> 15; x *= UINT32_C(0x846CA68B);
    x ^= x >> 16;
    x ^= index;
    x ^= x >> 16; x *= UINT32_C(0x7FEB352D);
    x ^= x >> 15; x *= UINT32_C(0x846CA68B);
    x ^= x >> 16;
    return x;
}

static int unique_id(const ss_music_phrase_note_t *notes, uint32_t count, uint64_t id)
{
    uint32_t i;
    for (i = 0u; i < count; ++i) if (notes[i].input_id == id) return 0;
    return 1;
}

ss_music_result_t ss_music_variation_validate(const ss_music_variation_t *variation)
{
    if (!variation || variation->source_motif_id == 0u ||
        variation->algorithm_version != SS_MUSIC_VARIATION_VERSION)
        return SS_MUSIC_INVALID;
    return validate_notes(&variation->scale, variation->notes, variation->count,
                          variation->duration_ticks);
}

ss_music_result_t ss_music_phrase_vary(ss_music_variation_t *out,
    const ss_music_motif_t *motif, uint32_t seed, uint32_t variation_index)
{
    static const int32_t shifts[4] = {1, -1, 2, -2};
    ss_music_variation_t value = {0};
    int32_t degrees[SS_MUSIC_MOTIF_MAX_NOTES];
    uint32_t i, count, duration;
    int32_t shift;
    ss_music_result_t status;
    if (!out) return SS_MUSIC_INVALID;
    status = ss_music_motif_validate(motif);
    if (status != SS_MUSIC_OK) return status;
    count = motif->count;
    duration = motif->duration_ticks;
    value.source_motif_id = motif->motif_id;
    value.scale = motif->scale;
    value.seed = seed;
    value.variation_index = variation_index;
    value.algorithm_version = SS_MUSIC_VARIATION_VERSION;
    value.duration_ticks = duration;
    for (i = 0u; i < count; ++i) {
        status = degree_of(&motif->scale, motif->notes[i].pitch_midi, &degrees[i]);
        if (status != SS_MUSIC_OK) return status;
    }
    /* 1. Secuencia diatónica: el escalón rota con el índice, así la variación i
     *    y la i-1 usan siempre desplazamientos distintos. Si una nota no cabe
     *    en el rango MIDI, conserva su altura (no sale de escala). */
    shift = shifts[(vary_mix(seed, 0u, UINT32_C(0x1)) + variation_index) & 3u];
    for (i = 0u; i < count; ++i) {
        uint8_t mapped;
        value.notes[i] = motif->notes[i];
        if (ss_music_scale_map_white(&motif->scale, degrees[i] + shift, &mapped) == SS_MUSIC_OK)
            value.notes[i].pitch_midi = mapped;
    }
    /* 2. Desplazamiento rítmico acotado por nota, sin reordenar ni perder la
     *    pausa: el off nunca alcanza el final de la frase y el gate queda >= 1. */
    {
        uint32_t prev = 0u, off_max = duration > 2u ? duration - 2u : 0u;
        for (i = 0u; i < count; ++i) {
            uint32_t off = motif->notes[i].offset_ticks, gate = motif->notes[i].gate_ticks;
            if (i > 0u) {
                uint32_t span = 2u * SS_MUSIC_VARIATION_SHIFT_TICKS + 1u;
                uint32_t d = vary_mix(seed, variation_index * UINT32_C(0x9E3779B9) + i,
                                      UINT32_C(0x2)) % span;
                int32_t delta = (int32_t)d - (int32_t)SS_MUSIC_VARIATION_SHIFT_TICKS;
                if (delta < 0 && (uint32_t)(-delta) > off) off = 0u;
                else off = (uint32_t)((int64_t)off + delta);
            }
            if (off < prev) off = prev;
            if (off > off_max) off = off_max;
            if (off + gate > duration - 1u) gate = duration - 1u - off;
            if (gate == 0u) gate = 1u;
            value.notes[i].offset_ticks = off;
            value.notes[i].gate_ticks = gate;
            prev = off;
        }
    }
    value.count = count;
    /* 3. Adorno ocasional: nota de gracia una semicorchea antes de otra, dentro
     *    de escala, con ID sintético único (no es ID de audio). */
    if (count < SS_MUSIC_MOTIF_MAX_NOTES && (vary_mix(seed, variation_index, UINT32_C(0x3)) & 3u) == 0u) {
        uint32_t target = 1u + vary_mix(seed, variation_index, UINT32_C(0x4)) % (count - 1u);
        uint32_t toff = value.notes[target].offset_ticks;
        uint32_t goff = toff > SS_MUSIC_VARIATION_SHIFT_TICKS
            ? toff - SS_MUSIC_VARIATION_SHIFT_TICKS : 0u;
        int32_t tdeg, gdeg;
        uint8_t gpitch = 0u;
        int found = 0;
        if (degree_of(&motif->scale, value.notes[target].pitch_midi, &tdeg) == SS_MUSIC_OK) {
            int32_t dir = (vary_mix(seed, variation_index, UINT32_C(0x5)) & 1u) ? 1 : -1;
            gdeg = tdeg + dir;
            if (ss_music_scale_map_white(&motif->scale, gdeg, &gpitch) != SS_MUSIC_OK) {
                gdeg = tdeg - dir;
                found = ss_music_scale_map_white(&motif->scale, gdeg, &gpitch) == SS_MUSIC_OK;
            } else found = 1;
        }
        if (found) {
            ss_music_phrase_note_t grace = value.notes[target];
            uint32_t gate = duration - 1u - goff, pos = 0u;
            uint8_t vel = value.notes[target].velocity;
            int32_t vdelta = (int32_t)(vary_mix(seed, variation_index, UINT32_C(0x6)) % 7u) - 3;
            int32_t v = (int32_t)vel + vdelta;
            uint64_t id = UINT64_C(0x8000000000000000) |
                          ((uint64_t)(variation_index & 0xFFFFu) << 24) | (uint64_t)target;
            if (gate > 12u) gate = 12u;
            if (v < 1) v = 1;
            if (v > 127) v = 127;
            while (!unique_id(value.notes, count, id)) ++id;
            grace.input_id = id;
            grace.offset_ticks = goff;
            grace.gate_ticks = gate;
            grace.pitch_midi = gpitch;
            grace.velocity = (uint8_t)v;
            while (pos < count && value.notes[pos].offset_ticks <= goff) ++pos;
            for (i = count; i > pos; --i) value.notes[i] = value.notes[i - 1u];
            value.notes[pos] = grace;
            value.count = ++count;
        }
    }
    /* 4. Inflexión de velocity en una nota rotativa. Garantiza que la variación
     *    i difiere de la i-1 incluso si el rango MIDI o los límites rítmicos
     *    bloquean el resto: la posición cambia con el índice y el valor cambia
     *    siempre (delta >= 1 y clamp sin pérdida). */
    {
        uint32_t pick = variation_index % count;
        uint32_t delta = 1u + vary_mix(seed, variation_index, UINT32_C(0x7)) % 5u;
        uint32_t v = value.notes[pick].velocity;
        v = v + delta <= 127u ? v + delta : v - delta;
        value.notes[pick].velocity = (uint8_t)v;
    }
    status = validate_notes(&value.scale, value.notes, value.count, value.duration_ticks);
    if (status != SS_MUSIC_OK) return status;
    *out = value;
    return SS_MUSIC_OK;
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
