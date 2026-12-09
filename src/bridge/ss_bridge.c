/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_bridge.h"
#include "ss_div64.h"

/* Hasta 16 factores menores que 2^26. Hay margen para sumar dos
 * numeradores antes de extraer el acarreo de frame. */
_Static_assert(32 * SS_BRIDGE_PHASE_WORDS >= 26 * SS_BRIDGE_SEGMENTS + 1,
               "Espacio insuficiente para la fase temporal exacta");
_Static_assert(SS_BRIDGE_NOTES <= 32, "Máscaras de notas de 32 bits");

static bool has_fraction(const ss_bridge_fraction_t *phase)
{
    for (size_t i = 0; i < SS_BRIDGE_PHASE_WORDS; ++i) {
        if (phase->numerator[i] != 0) return true;
    }
    return false;
}

static bool numerator_at_least_denominator(const ss_bridge_fraction_t *phase)
{
    for (size_t i = SS_BRIDGE_PHASE_WORDS; i > 0; --i) {
        uint32_t numerator = phase->numerator[i - 1];
        uint32_t denominator = phase->denominator[i - 1];
        if (numerator != denominator) return numerator > denominator;
    }
    return true;
}

static bool add_fraction(ss_bridge_fraction_t *phase, uint32_t rest, uint32_t divisor)
{
    if (rest == 0) return false;
    uint64_t carry_num = 0, carry_den = 0;
    for (size_t i = 0; i < SS_BRIDGE_PHASE_WORDS; ++i) {
        uint64_t den = phase->denominator[i];
        uint64_t numerator = (uint64_t)phase->numerator[i] * divisor + den * rest + carry_num;
        uint64_t denominator = den * divisor + carry_den;
        phase->numerator[i] = (uint32_t)numerator;
        phase->denominator[i] = (uint32_t)denominator;
        carry_num = numerator >> 32;
        carry_den = denominator >> 32;
    }
    if (!numerator_at_least_denominator(phase)) return false;

    uint64_t borrow = 0;
    for (size_t i = 0; i < SS_BRIDGE_PHASE_WORDS; ++i) {
        uint64_t numerator = phase->numerator[i];
        uint64_t sub = (uint64_t)phase->denominator[i] + borrow;
        phase->numerator[i] = (uint32_t)(numerator - sub);
        borrow = numerator < sub;
    }
    if (!has_fraction(phase)) {
        *phase = (ss_bridge_fraction_t){.denominator = {1}};
    }
    return true;
}

static bool accumulate(uint64_t *sum, uint64_t a, uint64_t b)
{
    if (b != 0 && a > ss_udiv64(UINT64_MAX - *sum, b)) return false;
    *sum += a * b;
    return true;
}

/* Convierte usando frames enteros más fase: (dt * N) nunca se evalúa. */
static ss_bridge_result_t position(const ss_bridge_segment_t *segment, uint32_t rate,
                                 uint64_t tick, ss_bridge_segment_t *out)
{
    uint64_t n = (uint64_t)rate * 60000u;
    uint32_t d = segment->ticks_denominator;
    uint64_t dt = tick - segment->tick;
    uint64_t remainder, dt_rest, tail_rest;
    uint64_t whole = ss_udivmod64(n, d, &remainder);
    uint64_t dt_whole = ss_udivmod64(dt, d, &dt_rest);
    uint64_t tail = dt_rest * remainder;
    uint64_t tail_whole = ss_udivmod64(tail, d, &tail_rest);
    *out = *segment;
    out->tick = tick;
    if (!accumulate(&out->floor_frame, dt, whole) ||
        !accumulate(&out->floor_frame, dt_whole, remainder) ||
        !accumulate(&out->floor_frame, tail_whole, 1)) {
        return SS_BRIDGE_OVERFLOW;
    }
    if (add_fraction(&out->phase, (uint32_t)tail_rest, d) &&
        !accumulate(&out->floor_frame, 1, 1)) {
        return SS_BRIDGE_OVERFLOW;
    }
    return SS_BRIDGE_OK;
}

static ss_bridge_result_t ceil_frame(const ss_bridge_segment_t *position, uint64_t *out)
{
    uint64_t frame = position->floor_frame;
    if (has_fraction(&position->phase) && !accumulate(&frame, 1, 1)) {
        return SS_BRIDGE_OVERFLOW;
    }
    *out = frame;
    return SS_BRIDGE_OK;
}

static ss_bridge_result_t frame_from(const ss_bridge_segment_t *s, uint32_t rate,
                                    uint64_t tick, uint64_t *frame)
{
    ss_bridge_segment_t value;
    ss_bridge_result_t result = position(s, rate, tick, &value);
    if (result != SS_BRIDGE_OK) return result;
    return ceil_frame(&value, frame);
}

static bool initialized(const ss_bridge_t *bridge)
{
    return bridge != NULL && bridge->epoch != 0 &&
           bridge->segment_count > 0 && bridge->segment_count <= SS_BRIDGE_SEGMENTS;
}

static ss_bridge_result_t tempo_denominator(ss_music_tempo_t tempo, uint32_t *d)
{
    ss_music_clock_t clock;
    ss_music_result_t result = ss_music_clock_init(&clock, &tempo, 0, 0);
    if (result != SS_MUSIC_OK) {
        return result == SS_MUSIC_RANGE ? SS_BRIDGE_RANGE : SS_BRIDGE_INVALID;
    }
    *d = tempo.bpm_milli * (uint32_t)tempo.pulse;
    return SS_BRIDGE_OK;
}

ss_bridge_result_t ss_bridge_init(ss_bridge_t *bridge, ss_music_tempo_t tempo,
                                  uint64_t tick, uint64_t frame, uint32_t epoch)
{
    if (bridge == NULL || epoch == 0) return SS_BRIDGE_INVALID;
    uint32_t d;
    ss_bridge_result_t result = tempo_denominator(tempo, &d);
    if (result != SS_BRIDGE_OK) return result;
    *bridge = (ss_bridge_t){0};
    bridge->segments[0].tick = tick;
    bridge->segments[0].floor_frame = frame;
    bridge->segments[0].phase.denominator[0] = 1;
    bridge->segments[0].ticks_denominator = d;
    bridge->next_frame = frame;
    bridge->epoch = epoch;
    bridge->sample_rate_hz = tempo.sample_rate_hz;
    bridge->segment_count = 1;
    return SS_BRIDGE_OK;
}

ss_bridge_result_t ss_bridge_frame(const ss_bridge_t *bridge, uint64_t tick,
                                   uint64_t *frame)
{
    if (!initialized(bridge) || frame == NULL) return SS_BRIDGE_INVALID;
    if (tick < bridge->segments[0].tick) return SS_BRIDGE_RANGE;
    size_t i = bridge->segment_count - 1;
    while (tick < bridge->segments[i].tick) --i;
    return frame_from(&bridge->segments[i], bridge->sample_rate_hz, tick, frame);
}

ss_bridge_result_t ss_bridge_tempo(ss_bridge_t *bridge, uint64_t tick,
                                   uint32_t bpm_milli, ss_music_pulse_t pulse)
{
    if (!initialized(bridge)) return SS_BRIDGE_INVALID;
    uint32_t d;
    ss_music_tempo_t tempo = {bridge->sample_rate_hz, bpm_milli, pulse};
    ss_bridge_result_t result = tempo_denominator(tempo, &d);
    if (result != SS_BRIDGE_OK) return result;

    const ss_bridge_segment_t *previous = &bridge->segments[bridge->segment_count - 1];
    if (tick <= previous->tick) return SS_BRIDGE_RANGE;
    if (bridge->segment_count == SS_BRIDGE_SEGMENTS) return SS_BRIDGE_CAPACITY;

    ss_bridge_segment_t next;
    uint64_t frame;
    result = position(previous, bridge->sample_rate_hz, tick, &next);
    if (result != SS_BRIDGE_OK) return result;
    result = ceil_frame(&next, &frame);
    if (result != SS_BRIDGE_OK) return result;
    if (frame < bridge->next_frame) return SS_BRIDGE_LATE;
    next.ticks_denominator = d;
    /* Una actualización del mapa no puede dejar un apagado sin frame. */
    for (size_t i = 0; i < SS_BRIDGE_NOTES; ++i) {
        const ss_bridge_slot_t *slot = &bridge->notes[i];
        if (slot->id == 0 || slot->live || slot->release_queued || slot->note.off_tick < tick) continue;
        result = frame_from(&next, bridge->sample_rate_hz, slot->note.off_tick, &frame);
        if (result != SS_BRIDGE_OK) return result;
        if (frame == UINT64_MAX) return SS_BRIDGE_OVERFLOW;
    }
    bridge->segments[bridge->segment_count++] = next;
    return SS_BRIDGE_OK;
}

static bool automatic_lead(ss_bridge_note_t note)
{
    return note.origin == SS_BRIDGE_AUTO && note.layer_id == SS_BRIDGE_LEAD;
}

ss_bridge_result_t ss_bridge_submit(ss_bridge_t *bridge, ss_bridge_note_t note,
                                    uint64_t *note_id)
{
    if (!initialized(bridge) || note_id == NULL ||
        (note.origin != SS_BRIDGE_AUTO && note.origin != SS_BRIDGE_MANUAL)) {
        return SS_BRIDGE_INVALID;
    }
    if (note.on_tick >= note.off_tick || note.layer_id >= SS_BRIDGE_LAYER_COUNT ||
        note.pitch_midi > 127 || note.velocity == 0 || note.velocity > 127) {
        return SS_BRIDGE_RANGE;
    }
    if (bridge->pending_epoch != 0) return SS_BRIDGE_BUSY;
    if (bridge->manual_lead && automatic_lead(note)) return SS_BRIDGE_SUPPRESSED;
    uint64_t frame;
    ss_bridge_result_t result = ss_bridge_frame(bridge, note.on_tick, &frame);
    if (result != SS_BRIDGE_OK) return result;
    if (frame < bridge->next_frame) return SS_BRIDGE_LATE;
    result = ss_bridge_frame(bridge, note.off_tick, &frame);
    if (result != SS_BRIDGE_OK) return result;
    /* No hay extremo superior representable para un bloque con este frame. */
    if (frame == UINT64_MAX) return SS_BRIDGE_OVERFLOW;
    if (bridge->last_id == UINT64_MAX) return SS_BRIDGE_OVERFLOW;
    for (size_t i = 0; i < SS_BRIDGE_NOTES; ++i) {
        if (bridge->notes[i].id != 0) continue;
        bridge->notes[i] = (ss_bridge_slot_t){.note = note, .id = ++bridge->last_id};
        *note_id = bridge->last_id;
        return SS_BRIDGE_OK;
    }
    return SS_BRIDGE_CAPACITY;
}

ss_bridge_result_t ss_bridge_manual_on(ss_bridge_t *bridge, uint8_t pitch_midi,
                                       uint8_t velocity, uint64_t *note_id)
{
    if (!initialized(bridge) || note_id == NULL) return SS_BRIDGE_INVALID;
    if (pitch_midi > 127 || velocity == 0 || velocity > 127) return SS_BRIDGE_RANGE;
    if (bridge->pending_epoch != 0) return SS_BRIDGE_BUSY;
    /* Reservar un frame emitible también si la tecla se suelta inmediatamente. */
    if (bridge->last_id == UINT64_MAX || bridge->next_frame >= UINT64_MAX - 1) {
        return SS_BRIDGE_OVERFLOW;
    }
    size_t available = SS_BRIDGE_NOTES;
    for (size_t i = 0; i < SS_BRIDGE_NOTES; ++i) {
        const ss_bridge_slot_t *slot = &bridge->notes[i];
        if (slot->id == 0 || (!bridge->manual_lead && automatic_lead(slot->note) && !slot->started)) {
            available = i;
            break;
        }
    }
    if (available == SS_BRIDGE_NOTES) return SS_BRIDGE_CAPACITY;

    if (!bridge->manual_lead) {
        for (size_t i = 0; i < SS_BRIDGE_NOTES; ++i) {
            ss_bridge_slot_t *slot = &bridge->notes[i];
            if (slot->id == 0 || !automatic_lead(slot->note)) continue;
            if (slot->started) {
                slot->release_frame = bridge->next_frame;
                slot->release_queued = true;
            } else {
                *slot = (ss_bridge_slot_t){0};
            }
        }
    }
    bridge->manual_lead = true;
    bridge->notes[available] = (ss_bridge_slot_t){
        .note = {.origin = SS_BRIDGE_MANUAL, .layer_id = SS_BRIDGE_LEAD,
                 .pitch_midi = pitch_midi, .velocity = velocity},
        .id = ++bridge->last_id, .on_frame = bridge->next_frame, .live = true
    };
    *note_id = bridge->last_id;
    return SS_BRIDGE_OK;
}

ss_bridge_result_t ss_bridge_manual_off(ss_bridge_t *bridge, uint32_t epoch,
                                        uint64_t note_id)
{
    if (!initialized(bridge) || epoch == 0 || note_id == 0) return SS_BRIDGE_INVALID;
    if (epoch != bridge->epoch) return SS_BRIDGE_OK;
    for (size_t i = 0; i < SS_BRIDGE_NOTES; ++i) {
        ss_bridge_slot_t *slot = &bridge->notes[i];
        if (slot->id != note_id || !slot->live || slot->release_queued) continue;
        slot->release_frame = slot->started ? bridge->next_frame : slot->on_frame + 1;
        slot->release_queued = true;
        break;
    }
    return SS_BRIDGE_OK;
}

ss_bridge_result_t ss_bridge_manual_finish(ss_bridge_t *bridge)
{
    if (!initialized(bridge)) return SS_BRIDGE_INVALID;
    for (size_t i = 0; i < SS_BRIDGE_NOTES; ++i) {
        if (bridge->notes[i].live && !bridge->notes[i].release_queued) return SS_BRIDGE_BUSY;
    }
    bridge->manual_lead = false;
    return SS_BRIDGE_OK;
}

static ss_bridge_event_t event_for(const ss_bridge_slot_t *slot, uint32_t epoch,
                                   uint64_t frame, ss_bridge_kind_t kind)
{
    return (ss_bridge_event_t){
        .audio_frame = frame, .note_id = slot->id, .epoch = epoch,
        .kind = kind, .origin = slot->note.origin, .layer_id = slot->note.layer_id,
        .pitch_midi = slot->note.pitch_midi,
        .articulation = slot->note.articulation,
        .velocity = kind == SS_BRIDGE_ON ? slot->note.velocity : 0
    };
}

static unsigned priority(ss_bridge_event_t event)
{
    if (event.kind == SS_BRIDGE_OFF) return 0;
    return event.origin == SS_BRIDGE_MANUAL ? 1 : 2;
}

static bool comes_before(ss_bridge_event_t a, ss_bridge_event_t b)
{
    if (a.audio_frame != b.audio_frame) return a.audio_frame < b.audio_frame;
    if (priority(a) != priority(b)) return priority(a) < priority(b);
    return a.note_id < b.note_id;
}

ss_bridge_result_t ss_bridge_commit(ss_bridge_t *bridge, uint32_t frames,
                                    ss_bridge_event_t *events, size_t capacity,
                                    size_t *written)
{
    if (!initialized(bridge) || frames == 0 || written == NULL ||
        (capacity != 0 && events == NULL)) return SS_BRIDGE_INVALID;
    uint64_t end = bridge->next_frame;
    if (!accumulate(&end, frames, 1)) return SS_BRIDGE_OVERFLOW;

    ss_bridge_event_t pending[2 * SS_BRIDGE_NOTES];
    size_t count = 0;
    uint32_t started = 0, ended = 0;
    for (size_t i = 0; i < SS_BRIDGE_NOTES; ++i) {
        const ss_bridge_slot_t *slot = &bridge->notes[i];
        if (slot->id == 0) continue;
        if (end == UINT64_MAX && slot->live && !slot->release_queued) return SS_BRIDGE_OVERFLOW;
        uint64_t frame = slot->on_frame;
        if (!slot->started) {
            if (!slot->live) {
                ss_bridge_result_t result = ss_bridge_frame(bridge, slot->note.on_tick, &frame);
                if (result != SS_BRIDGE_OK) return result;
            }
            if (frame < bridge->next_frame) return SS_BRIDGE_LATE;
            if (frame >= end) continue;
            pending[count++] = event_for(slot, bridge->epoch, frame, SS_BRIDGE_ON);
            started |= UINT32_C(1) << i;
        }
        if (slot->release_queued) {
            frame = slot->release_frame;
        } else if (slot->live) {
            continue;
        } else {
            ss_bridge_result_t result = ss_bridge_frame(bridge, slot->note.off_tick, &frame);
            if (result != SS_BRIDGE_OK) return result;
        }
        if (frame < bridge->next_frame) return SS_BRIDGE_LATE;
        if (frame >= end) continue;
        pending[count++] = event_for(slot, bridge->epoch, frame, SS_BRIDGE_OFF);
        ended |= UINT32_C(1) << i;
    }
    if (count > capacity) return SS_BRIDGE_CAPACITY;

    for (size_t i = 1; i < count; ++i) {
        ss_bridge_event_t event = pending[i];
        size_t j = i;
        while (j > 0 && comes_before(event, pending[j - 1])) {
            pending[j] = pending[j - 1];
            --j;
        }
        pending[j] = event;
    }
    for (size_t i = 0; i < count; ++i) {
        if (i > 0 && pending[i].audio_frame == events[i - 1].audio_frame) {
            pending[i].event_order = events[i - 1].event_order + 1;
        }
        events[i] = pending[i];
    }
    for (size_t i = 0; i < SS_BRIDGE_NOTES; ++i) {
        uint32_t bit = UINT32_C(1) << i;
        if (ended & bit) bridge->notes[i] = (ss_bridge_slot_t){0};
        else if (started & bit) bridge->notes[i].started = true;
    }
    bridge->next_frame = end;
    *written = count;
    return SS_BRIDGE_OK;
}
