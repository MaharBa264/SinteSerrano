/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_engine.h"

#include "ss_div64.h"
#include "ss_music_form.h"
#include "ss_music_harmony.h"
#include "ss_music_melody.h"

#define BASS_ROOT_MIDI 45   /* La2 + raíz del acorde + rel_pitch. */
#define STRUM_PITCH_MIDI 57 /* La3 + raíz (informativo). */
#define LEAD_TONIC_MIDI 57  /* rel_pitch del lead es relativo a La3. */
#define OUT_SCALE 8300000.0f
#define REFILL_ROOM 16u

static uint32_t slot(uint64_t id) { return (uint32_t)id & (SS_ENGINE_ROLE_TABLE - 1u); }

static void zero(void *p, uint32_t n)
{
    uint8_t *b = p;
    uint32_t i;
    for (i = 0; i < n; ++i) b[i] = 0u;
}

int ss_engine_init(ss_engine_t *e, ss_music_profile_id_t profile, uint32_t seed,
                   const ss_sound_assignment_t *sounds, uint32_t sample_rate)
{
    ss_music_profile_info_t info;
    ss_music_tempo_t tempo;
    uint8_t layer;
    if (!e) return -1;
    zero(e, (uint32_t)sizeof *e);
    if (ss_music_profile_info(profile, &info) != SS_MUSIC_OK) return -1;
    e->profile = profile;
    e->seed = seed;
    e->sample_rate = sample_rate;
    e->anchor_ticks = info.anchor_ticks;
    if (sounds) e->sounds = *sounds;
    else ss_sound_assignment_default(&e->sounds);
    for (layer = 0u; layer < SS_SOUND_LAYERS; ++layer) {
        ss_sound_info_t si;
        if (e->sounds.id[layer] &&
            (ss_sound_find(e->sounds.id[layer], &si) != SS_AUDIO_OK || si.layer != layer)) return -1;
    }
    tempo.sample_rate_hz = sample_rate;
    tempo.bpm_milli = info.default_bpm_milli;
    tempo.pulse = info.pulse;
    if (ss_bridge_init(&e->bridge, tempo, 0u, 0u, 1u) != SS_BRIDGE_OK) return -1;
    if (ss_safety_init(&e->ring, &e->mailbox, &e->consumer, 1u) != SS_BRIDGE_OK) return -1;
    if (ss_synth_init(&e->synth, sample_rate) != 0) return -1;
    for (layer = 1u; layer < SS_ENGINE_LANES; ++layer) {
        ss_music_profile_layer_info_t li;
        ss_engine_lane_t *lane = &e->lanes[layer];
        if (ss_music_profile_layer(profile, layer, &li) != SS_MUSIC_OK) return -1;
        lane->active = (uint8_t)(layer == 4u ? ss_music_melody_available(profile) : li.count > 0u);
        lane->chunk_ticks = li.cycle_ticks ? li.cycle_ticks : info.anchor_ticks;
        lane->request.profile = profile;
        lane->request.layer = layer;
        lane->request.humanize_ticks = 2u;
        lane->request.seed = seed;
        lane->request.anchor_tick = 0u;
    }
    e->ready = 1u;
    return 0;
}

int ss_engine_set_sound(ss_engine_t *e, uint8_t layer, uint8_t sound)
{
    if (!e) return -1;
    return ss_sound_assign(&e->sounds, layer, sound) == SS_AUDIO_OK ? 0 : -1;
}

static void push(ss_engine_lane_t *lane, const ss_music_profile_event_t *ev)
{
    lane->items[(lane->head + lane->count) % SS_ENGINE_QUEUE] = *ev;
    ++lane->count;
}

static int refill_melody(ss_engine_t *e, ss_engine_lane_t *lane)
{
    unsigned guard = 0u;
    while (lane->count + SS_MUSIC_MELODY_MAX_PER_BAR <= SS_ENGINE_QUEUE && guard++ < 8u) {
        ss_music_melody_note_t notes[SS_MUSIC_MELODY_MAX_PER_BAR];
        uint8_t n = 0u, i;
        const uint64_t bar = ss_udiv64(lane->gen_tick - lane->request.anchor_tick, e->anchor_ticks);
        if (ss_music_melody_bar(e->profile, bar, e->seed, notes, &n) != SS_MUSIC_OK) return 0;
        for (i = 0u; i < n; ++i) {
            ss_music_profile_event_t ev;
            zero(&ev, (uint32_t)sizeof ev);
            ev.tick = ev.nominal_tick = lane->gen_tick + notes[i].tick;
            ev.cycle_index = bar;
            ev.gate_ticks = notes[i].gate;
            ev.rel_pitch = (int8_t)((int)notes[i].pitch_midi - LEAD_TONIC_MIDI);
            ev.role = SS_MUSIC_ROLE_LEAD;
            ev.velocity = notes[i].velocity;
            ev.index = i;
            push(lane, &ev);
        }
        lane->gen_tick += e->anchor_ticks;
        if (n > 0u) break;
    }
    return 1;
}

static int refill(ss_engine_t *e, ss_engine_lane_t *lane)
{
    if (lane->request.layer == 4u) return refill_melody(e, lane);
    while (lane->count + REFILL_ROOM <= SS_ENGINE_QUEUE) {
        ss_music_profile_event_t out[SS_ENGINE_QUEUE];
        size_t n = 0u, i;
        uint64_t resume = 0u;
        const size_t room = SS_ENGINE_QUEUE - lane->count;
        const ss_music_result_t r = ss_music_profile_emit(&lane->request, lane->gen_tick,
                                                          lane->gen_tick + lane->chunk_ticks, out, room,
                                                          &n, &resume);
        if (r != SS_MUSIC_OK && r != SS_MUSIC_CAPACITY) return 0;
        for (i = 0u; i < n; ++i) push(lane, &out[i]);
        lane->gen_tick = resume;
        if (r == SS_MUSIC_OK && n == 0u && lane->count == 0u) continue;
        if (n == 0u) break;
    }
    return 1;
}

static uint8_t pitch_for(const ss_music_profile_event_t *ev, ss_music_chord_t c)
{
    switch (ev->role) {
    case SS_MUSIC_ROLE_BASS: return (uint8_t)(BASS_ROOT_MIDI + c.root + ev->rel_pitch);
    case SS_MUSIC_ROLE_LEAD: return (uint8_t)(LEAD_TONIC_MIDI + ev->rel_pitch);
    case SS_MUSIC_ROLE_PARCHE: return 36u;
    case SS_MUSIC_ROLE_ARO: return 37u;
    case SS_MUSIC_ROLE_CAJA: return 38u;
    default: return (uint8_t)(STRUM_PITCH_MIDI + c.root);
    }
}

static void pop(ss_engine_t *e, ss_engine_lane_t *lane, int *ok)
{
    lane->head = (lane->head + 1u) % SS_ENGINE_QUEUE;
    --lane->count;
    if (lane->count + REFILL_ROOM <= SS_ENGINE_QUEUE && !refill(e, lane)) {
        ++e->stats.errors;
        *ok = 0;
    }
}

/* Entrega al bridge los ataques que caen en [next_frame, next_frame+frames). */
static void submit(ss_engine_t *e, uint32_t frames)
{
    uint8_t layer;
    const uint64_t end = e->bridge.next_frame + frames;
    for (layer = 1u; layer < SS_ENGINE_LANES; ++layer) {
        ss_engine_lane_t *lane = &e->lanes[layer];
        int ok = 1;
        if (!lane->active) continue;
        if (!refill(e, lane)) { ++e->stats.errors; continue; }
        while (ok && lane->count > 0u) {
            const ss_music_profile_event_t *ev = &lane->items[lane->head];
            ss_music_chord_t chord = {0, SS_MUSIC_CHORD_MINOR};
            ss_bridge_note_t note;
            uint64_t on_frame, id = 0u, bar;
            ss_bridge_result_t r;
            if (ss_bridge_frame(&e->bridge, ev->tick, &on_frame) != SS_BRIDGE_OK) { ++e->stats.errors; break; }
            if (on_frame >= end) break;
            bar = ss_udiv64(ev->nominal_tick - lane->request.anchor_tick, e->anchor_ticks);
            if (!ss_music_form_layer_active(e->profile, bar, layer)) {
                ++e->stats.form_muted;
                pop(e, lane, &ok);
                continue;
            }
            if (ss_music_harmony_chord(e->profile, bar, &chord) != SS_MUSIC_OK) { ++e->stats.errors; break; }
            zero(&note, (uint32_t)sizeof note);
            note.on_tick = ev->tick;
            note.off_tick = ev->tick + ev->gate_ticks;
            note.origin = SS_BRIDGE_AUTO;
            note.layer_id = layer;
            note.pitch_midi = pitch_for(ev, chord);
            note.velocity = ev->velocity;
            r = ss_bridge_submit(&e->bridge, note, &id);
            if (r == SS_BRIDGE_CAPACITY || r == SS_BRIDGE_BUSY) { ++e->stats.capacity; break; }
            if (r == SS_BRIDGE_OK) {
                const uint32_t k = slot(id);
                e->role_id[k] = id;
                e->role_by_id[k] = ev->role;
                e->layer_by_id[k] = layer;
                e->chord_root[k] = chord.root;
                e->chord_quality[k] = chord.quality;
                ++e->stats.submitted;
            } else if (r == SS_BRIDGE_LATE) {
                ++e->stats.late;
            } else {
                ++e->stats.errors;
            }
            pop(e, lane, &ok);
        }
    }
}

static void all_off_cb(void *context)
{
    ss_engine_t *e = context;
    ss_synth_all_off(&e->synth);
    ++e->stats.all_off;
}

static void apply(ss_engine_t *e, const ss_bridge_event_t *ev)
{
    const uint32_t k = slot(ev->note_id);
    if (ev->kind == SS_BRIDGE_ON) {
        ss_music_chord_t chord;
        uint8_t layer;
        ++e->stats.ons;
        if (e->role_id[k] != ev->note_id) { ++e->stats.errors; return; }
        layer = e->layer_by_id[k];
        chord.root = e->chord_root[k];
        chord.quality = e->chord_quality[k];
        if (ss_synth_note_on(&e->synth, ev->note_id, e->role_by_id[k],
                             layer < SS_SOUND_LAYERS ? e->sounds.id[layer] : 0u,
                             ev->pitch_midi, ev->velocity, chord) != 0)
            ++e->stats.errors;
    } else {
        ++e->stats.offs;
        ss_synth_note_off(&e->synth, ev->note_id);
    }
}

static void out_span(ss_engine_t *e, int32_t *stereo, uint32_t from, uint32_t to, float gain)
{
    while (from < to) {
        const uint32_t n = to - from > SS_ENGINE_CHUNK ? SS_ENGINE_CHUNK : to - from;
        uint32_t i;
        for (i = 0u; i < n; ++i) e->mix[i] = 0.0f;
        ss_synth_render(&e->synth, e->mix, n);
        for (i = 0u; i < n; ++i) {
            /* Limitador suave: lineal hasta 0,8 y rodilla hasta 1,0. */
            float m = e->mix[i] * gain, a = m < 0.0f ? -m : m, x;
            int32_t v;
            if (a > 0.8f) {
                const float over = (a - 0.8f) * 5.0f;
                a = 0.8f + 0.2f * over / (1.0f + over);
                m = m < 0.0f ? -a : a;
            }
            x = m * OUT_SCALE;
            v = (int32_t)x;
            stereo[2u * (from + i)] = v;
            stereo[2u * (from + i) + 1u] = v;
        }
        from += n;
    }
}

void ss_engine_render(ss_engine_t *e, int32_t *stereo, uint32_t frames, float gain)
{
    ss_bridge_event_t events[SS_EVENT_RING_SIZE];
    const uint64_t first = e ? e->bridge.next_frame : 0u;
    size_t published = 0u, taken, i;
    uint32_t pos = 0u;
    if (!e || !stereo || frames == 0u) return;
    if (!e->ready) {
        for (i = 0u; i < 2u * frames; ++i) stereo[i] = 0;
        return;
    }
    submit(e, frames);
    if (ss_bridge_publish(&e->bridge, frames, &e->ring, &e->mailbox, &published) != SS_BRIDGE_OK)
        ++e->stats.errors;
    (void)ss_safety_begin_block(&e->consumer, &e->mailbox, &e->ring, all_off_cb, e);
    taken = ss_safety_take(&e->consumer, &e->ring, first + frames, events, SS_EVENT_RING_SIZE);
    for (i = 0u; i < taken; ++i) {
        uint32_t at = events[i].audio_frame > first ? (uint32_t)(events[i].audio_frame - first) : 0u;
        if (at > frames) at = frames;
        out_span(e, stereo, pos, at, gain);
        pos = at;
        apply(e, &events[i]);
    }
    out_span(e, stereo, pos, frames, gain);
}

void ss_engine_silence(ss_engine_t *e)
{
    if (e) ss_synth_all_off(&e->synth);
}
