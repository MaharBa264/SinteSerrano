/* SPDX-License-Identifier: GPL-3.0-only */
/* Render de escena M15 para escucha humana (docs/research/f2-render.md).
 *
 * perfil -> ss_music_profile_emit (capas 1 rasguido, 2 bajo, 3 percusión)
 *        -> ss_bridge_submit -> ss_bridge_publish (anillo de ss_safety)
 *        -> ss_safety_begin_block/take -> voces ss_sample_voice -> WAV PCM16.
 *
 * Timbres 100 % sintéticos generados en este archivo (Karplus-Strong para
 * cuerdas, seno+ruido con envolvente para percusión). Sin samples externos.
 * Sin heap: toda la memoria es estática o de pila con tamaño fijo.
 *
 * Con SS_SCENE_NO_MAIN definido se compila sin main para que una prueba
 * reutilice exactamente el mismo pipeline (tests/music/test_scene.c). */
#include "sample_voice.h"
#include "ss_bridge.h"
#include "ss_music_form.h"
#include "ss_music_harmony.h"
#include "ss_music_melody.h"
#include "ss_music_profile.h"
#include "ss_sound_bank.h"
#include "ss_safety.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    SCENE_RATE = 24000,
    SCENE_BLOCK_MAX = 1024,
    SCENE_VOICES = 24,
    SCENE_QUEUE = 64,          /* Eventos de perfil en espera por capa. */
    SCENE_ROLE_TABLE = 64,     /* > 16 notas del ledger + 32 del anillo. */
    SCENE_OPEN = 64,
    SCENE_MAX_MINUTES = 240,
    SCENE_TAIL_MAX = SCENE_RATE * 10,
    SCENE_LAYERS = 5           /* Índices 1..4 usados; 4 = lead (melodía). */
};

/* Timbres. */
enum { T_STRUM_DOWN, T_STRUM_UP, T_CHASQUIDO, T_BASS, T_PARCHE, T_ARO, T_CAJA, T_LEAD, T_COUNT };
enum {
    LEN_STRUM = SCENE_RATE * 3 / 2, LEN_CHASQUIDO = SCENE_RATE / 8,
    LEN_BASS = SCENE_RATE * 2, LEN_PARCHE = SCENE_RATE * 6 / 10,
    LEN_ARO = SCENE_RATE / 8, LEN_CAJA = SCENE_RATE * 4 / 10, LEN_LEAD = SCENE_RATE * 2
};
#define LEAD_ROOT_MIDI 69u   /* La4: muestra del violín; la melodía la transpone. */
#define LEAD_TONIC_MIDI 57   /* rel_pitch del lead es relativo a La3. */
#define BASS_ROOT_MIDI 45u   /* La2: tónica del bajo; + raíz del acorde + rel_pitch. */
#define STRUM_PITCH_MIDI 57u /* La3: tónica; el rasguido usa el acorde del compás. */
#define CHORD_KEYS 36u       /* (raíz -6..+5) x 3 calidades. */

typedef struct {
    ss_music_profile_id_t profile;
    uint32_t seed;
    uint32_t seconds;
    uint8_t humanize;
    uint32_t block_frames;   /* 1..SCENE_BLOCK_MAX. */
    int render_audio;        /* 0: sólo eventos (sin voces ni WAV). */
    ss_sound_assignment_t sounds; /* Sonido por capa; todo cero = por defecto. */
} ss_scene_config_t;

typedef struct {
    uint64_t frames;             /* Frames totales (escena + cola). */
    uint64_t scene_frames;       /* Duración pedida en frames. */
    uint64_t ons, offs;
    uint64_t orphan_on;          /* ON sin OFF al terminar la cola. */
    uint64_t orphan_off;         /* OFF sin ON previo. */
    uint64_t closed_by_all_off;  /* Notas abiertas cerradas por ALL_OFF. */
    uint64_t submitted, submit_capacity, submit_late, submit_other, form_muted;
    uint64_t emit_capacity;      /* CAPACITY de ss_music_profile_emit (reanudado). */
    uint64_t all_off, discarded;
    uint64_t voice_steals, voice_errors, clipped;
    uint64_t tick_regressions, frame_regressions;
    uint64_t layer_ons[SCENE_LAYERS];
    uint64_t max_gap_frames[SCENE_LAYERS]; /* Entre ON, incluye inicio y fin. */
    uint64_t last_on_frame[SCENE_LAYERS];
    uint64_t last_event_frame;
    uint32_t max_ledger, max_voices;
    uint64_t event_hash;         /* FNV-1a 64 de los eventos consumidos. */
    uint64_t audio_hash;         /* FNV-1a 64 de las muestras PCM16 emitidas. */
    float peak;
    double sum_sq[SCENE_MAX_MINUTES];
    uint64_t minute_frames[SCENE_MAX_MINUTES];
    uint32_t minutes;
} ss_scene_stats_t;

static int16_t timbre_pcm_strum_down[LEN_STRUM], timbre_pcm_strum_up[LEN_STRUM];
static int16_t timbre_pcm_chasquido[LEN_CHASQUIDO], timbre_pcm_bass[LEN_BASS];
static int16_t timbre_pcm_parche[LEN_PARCHE], timbre_pcm_aro[LEN_ARO], timbre_pcm_caja[LEN_CAJA];
static int16_t timbre_pcm_lead[LEN_LEAD];
static ss_pcm_source_t timbre_source[T_COUNT];
static float synth_scratch[LEN_BASS];
static int timbres_ready;
/* Rasguidos por acorde, construidos la primera vez que se usan. */
/* Rasguidos por (sonido de rasguido, acorde, dirección): guitarra, charango,
 * teclado. Construidos la primera vez que se usan. */
#define STRUM_SOUNDS 3u
static int16_t strum_pcm[STRUM_SOUNDS][CHORD_KEYS][2][LEN_STRUM];
static ss_pcm_source_t strum_source[STRUM_SOUNDS][CHORD_KEYS][2];
static uint8_t strum_ready[STRUM_SOUNDS][CHORD_KEYS];
/* Timbres de un solo PCM de los sonidos no predeterminados (ver sound_slot). */
#define LEN_SLOT (SCENE_RATE * 2)
#define SOUND_SLOTS 16u
static int16_t slot_pcm[SOUND_SLOTS][LEN_SLOT];
static uint32_t slot_len[SOUND_SLOTS];
static ss_pcm_source_t slot_source[SOUND_SLOTS];
static uint8_t slot_ready[SOUND_SLOTS];

static uint32_t noise_state = UINT32_C(0x2545F491);
static float noise(void)
{
    uint32_t x = noise_state;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    noise_state = x;
    return (float)((double)x / 2147483648.0 - 1.0);
}

static void to_pcm(const float *in, int16_t *out, uint32_t n, float target)
{
    float peak = 0.0f;
    uint32_t i;
    for (i = 0; i < n; ++i) if (fabsf(in[i]) > peak) peak = fabsf(in[i]);
    for (i = 0; i < n; ++i) {
        float v = peak > 0.0f ? in[i] * target / peak : 0.0f;
        out[i] = (int16_t)lrintf(v * 32767.0f);
    }
}

/* Karplus-Strong: cuerda pulsada sumada en acc desde start. damping < 1. */
static void ks_add(float *acc, uint32_t n, uint32_t start, double hz, float amp, float damping,
                   float brightness)
{
    static float line[2048];
    uint32_t period = (uint32_t)lround(SCENE_RATE / hz), i, pos = 0;
    float prev = 0.0f;
    if (period < 2u) period = 2u;
    if (period > 2048u) period = 2048u;
    for (i = 0; i < period; ++i) { /* Ruido filtrado: excitación de púa. */
        float w = noise();
        prev = brightness * w + (1.0f - brightness) * prev;
        line[i] = prev;
    }
    for (i = start; i < n; ++i) {
        uint32_t next = (pos + 1u) % period;
        float out = line[pos];
        line[pos] = damping * 0.5f * (line[pos] + line[next]);
        pos = next;
        acc[i] += amp * out;
    }
}

static double midi_hz(int midi) { return 440.0 * pow(2.0, (midi - 69) / 12.0); }

static uint8_t chord_key(ss_music_chord_t c) { return (uint8_t)((c.root + 6) * 3 + c.quality); }

/* Voicing de guitarra de cinco cuerdas: desde la raíz o la quinta más grave
 * en o sobre Si2 (47), se apilan tonos del acorde hacia arriba. Da las
 * posiciones abiertas habituales (Am 52-57-60-64-69, C 48-52-55-60-64,
 * E7 47-50-52-56-59). */
static void chord_voicing(ss_music_chord_t c, int notes[5])
{
    uint8_t iv[SS_MUSIC_HARMONY_MAX_TONES], n = 0, k;
    int root_pc = ((int)STRUM_PITCH_MIDI + c.root) % 12, m, got = 0;
    if (ss_music_chord_intervals(c, iv, &n) != SS_MUSIC_OK) { fprintf(stderr, "acorde inválido\n"); exit(EXIT_FAILURE); }
    for (m = 47; got < 5 && m < 96; ++m) {
        int rel = ((m - root_pc) % 12 + 12) % 12, tone = 0;
        for (k = 0; k < n; ++k) tone |= rel == iv[k];
        if (!tone || (got == 0 && rel != 0 && rel != 7)) continue;
        notes[got++] = m;
    }
}

static void make_strum(int16_t *out, int down, float amp_scale, ss_music_chord_t c)
{
    int chord[5];
    uint32_t s;
    chord_voicing(c, chord);
    memset(synth_scratch, 0, sizeof synth_scratch);
    for (s = 0; s < 5u; ++s) {
        uint32_t order = down ? s : 4u - s;
        uint32_t delay = order * (down ? 168u : 120u); /* 7 ms / 5 ms entre cuerdas. */
        float amp = (down ? 1.0f : 0.7f) * (s == 0u && !down ? 0.4f : 1.0f);
        ks_add(synth_scratch, LEN_STRUM, delay, midi_hz(chord[s]), amp, 0.9965f,
               down ? 0.55f : 0.75f);
    }
    to_pcm(synth_scratch, out, LEN_STRUM, 0.8f * amp_scale);
}

/* Charango: el mismo acorde una octava arriba, órdenes dobles levemente
 * desafinados, rasguido más rápido, brillante y corto. */
static void make_strum_charango(int16_t *out, int down, float amp_scale, ss_music_chord_t c)
{
    int chord[5];
    uint32_t s;
    chord_voicing(c, chord);
    memset(synth_scratch, 0, sizeof synth_scratch);
    for (s = 0; s < 5u; ++s) {
        uint32_t order = down ? s : 4u - s, delay = order * 96u; /* 4 ms. */
        float amp = down ? 1.0f : 0.75f;
        int note = chord[s] + 12 > 81 ? chord[s] : chord[s] + 12;
        ks_add(synth_scratch, LEN_STRUM, delay, midi_hz(note), amp, 0.993f, 0.85f);
        ks_add(synth_scratch, LEN_STRUM, delay + 40u, midi_hz(note) * 1.003, amp * 0.8f, 0.993f, 0.85f);
    }
    to_pcm(synth_scratch, out, LEN_STRUM, 0.75f * amp_scale);
}

/* Teclado sintético: acorde de dientes de sierra (aditivo, 8 armónicos),
 * ataque de 8 ms y caída de medio segundo; arriba más suave. */
static void make_strum_teclado(int16_t *out, int down, float amp_scale, ss_music_chord_t c)
{
    const double tau = 6.2831853071795864769;
    int chord[5];
    uint32_t i, s;
    chord_voicing(c, chord);
    for (i = 0; i < LEN_STRUM; ++i) {
        const double t = (double)i / SCENE_RATE;
        const double env = (t < 0.008 ? t / 0.008 : 1.0) * exp(-t / (down ? 0.5 : 0.3));
        double v = 0.0;
        for (s = 0; s < 5u; ++s) {
            const double f = midi_hz(chord[s] + 12);
            unsigned h;
            for (h = 1u; h <= 8u; ++h) v += sin(tau * f * h * t) / h * (h > 4u ? 0.5 : 1.0);
        }
        synth_scratch[i] = (float)(v * env);
    }
    to_pcm(synth_scratch, out, LEN_STRUM, (down ? 0.7f : 0.55f) * amp_scale);
}

static int strum_sound_index(uint8_t sound)
{
    switch (sound) {
    case SS_SOUND_CHARANGO: return 1;
    case SS_SOUND_TECLADO: return 2;
    default: return 0;
    }
}

static const ss_pcm_source_t *strum_for(uint8_t sound, uint8_t key, int down)
{
    const int k = strum_sound_index(sound);
    if (key >= CHORD_KEYS) return 0;
    if (!strum_ready[k][key]) {
        ss_music_chord_t c;
        int d;
        c.root = (int8_t)(key / 3u) - 6;
        c.quality = (uint8_t)(key % 3u);
        if (k != 0) noise_state = UINT32_C(0x9E3779B9) ^ ((uint32_t)k << 8) ^ key; /* Independiente del orden. */
        for (d = 0; d < 2; ++d) {
            if (k == 1) make_strum_charango(strum_pcm[k][key][d], d, d ? 1.0f : 0.85f, c);
            else if (k == 2) make_strum_teclado(strum_pcm[k][key][d], d, d ? 1.0f : 0.85f, c);
            else make_strum(strum_pcm[k][key][d], d, d ? 1.0f : 0.85f, c);
            if (ss_pcm_source_init(&strum_source[k][key][d], strum_pcm[k][key][d], LEN_STRUM,
                                   SCENE_RATE) != SS_AUDIO_OK) return 0;
        }
        strum_ready[k][key] = 1u;
    }
    return &strum_source[k][key][down ? 1 : 0];
}

/* Ranura del timbre de un sonido no predeterminado para un rol; -1 si el rol
 * usa el timbre por defecto (sonidos de fábrica o chasquido de charango). */
static int sound_slot(uint8_t sound, uint8_t role)
{
    switch (sound) {
    case SS_SOUND_TECLADO: return role == SS_MUSIC_ROLE_CHASQUIDO ? 0 : -1;
    case SS_SOUND_BAJO_ELECTRICO: return role == SS_MUSIC_ROLE_BASS ? 1 : -1;
    case SS_SOUND_BAJO_SINTE: return role == SS_MUSIC_ROLE_BASS ? 2 : -1;
    case SS_SOUND_KIT_ELECTRONICO:
        return role == SS_MUSIC_ROLE_PARCHE ? 3 : role == SS_MUSIC_ROLE_ARO ? 4
             : role == SS_MUSIC_ROLE_CAJA ? 5 : -1;
    case SS_SOUND_KIT_CAJON:
        return role == SS_MUSIC_ROLE_PARCHE ? 6 : role == SS_MUSIC_ROLE_ARO ? 7
             : role == SS_MUSIC_ROLE_CAJA ? 8 : -1;
    case SS_SOUND_QUENA: return role == SS_MUSIC_ROLE_LEAD ? 9 : -1;
    case SS_SOUND_ACORDEON: return role == SS_MUSIC_ROLE_LEAD ? 10 : -1;
    case SS_SOUND_SINTE: return role == SS_MUSIC_ROLE_LEAD ? 11 : -1;
    default: return -1;
    }
}

/* Síntesis de cada ranura. Los timbres pueden sonar sintéticos (pedido del
 * propietario); lo importante es que cada uno se distinga y se oiga en un
 * parlante chico (sin energía sólo por debajo de 100 Hz). */
static void make_slot(unsigned slot)
{
    const double tau = 6.2831853071795864769;
    uint32_t i, n = LEN_SLOT;
    float lp = 0.0f, lp2 = 0.0f, prev = 0.0f;
    double ph = 0.0, ph2 = 0.0;
    noise_state = UINT32_C(0x51ED2701) ^ (slot * UINT32_C(0x01000193));
    memset(synth_scratch, 0, sizeof synth_scratch);
    switch (slot) {
    case 0: /* Teclado: chasquido como clic filtrado corto. */
        n = SCENE_RATE / 10;
        for (i = 0; i < n; ++i) {
            const double t = (double)i / SCENE_RATE;
            float w = noise(), hp = w - prev;
            prev = w;
            synth_scratch[i] = hp * (float)exp(-t / 0.006) + (float)(0.5 * sin(tau * 1200.0 * t) * exp(-t / 0.01));
        }
        break;
    case 1: /* Bajo eléctrico: cuerda más amortiguada y redonda, con fundamental. */
        ks_add(synth_scratch, n, 0, midi_hz((int)BASS_ROOT_MIDI), 1.0f, 0.999f, 0.2f);
        for (i = 0; i < n; ++i) {
            const double t = (double)i / SCENE_RATE;
            synth_scratch[i] += (float)(0.5 * sin(tau * midi_hz((int)BASS_ROOT_MIDI) * t) * exp(-t / 0.8));
        }
        break;
    case 2: /* Bajo sintético: seno + segundo armónico saturados, caída de 0,6 s. */
        for (i = 0; i < n; ++i) {
            const double t = (double)i / SCENE_RATE, f = midi_hz((int)BASS_ROOT_MIDI);
            const double v = sin(tau * f * t) + 0.6 * sin(tau * 2.0 * f * t) + 0.3 * sin(tau * 3.0 * f * t);
            synth_scratch[i] = (float)(tanh(1.6 * v) * (t < 0.005 ? t / 0.005 : 1.0) * exp(-t / 0.6));
        }
        break;
    case 3: /* Electrónico, parche: bombo tipo 808 con caída de afinación y clic. */
        n = SCENE_RATE * 6 / 10;
        for (i = 0; i < n; ++i) {
            const double t = (double)i / SCENE_RATE, hz = 55.0 + 110.0 * exp(-t / 0.03);
            ph += tau * hz / SCENE_RATE;
            synth_scratch[i] = (float)(tanh(2.2 * sin(ph)) * exp(-t / 0.35)) +
                               noise() * 0.5f * (float)exp(-t / 0.003);
        }
        break;
    case 4: /* Electrónico, aro: aplauso (tres ráfagas de ruido en banda media). */
        n = SCENE_RATE / 5;
        for (i = 0; i < n; ++i) {
            const double t = (double)i / SCENE_RATE;
            const double env = exp(-fmod(t, 0.011) / 0.003) * (t < 0.033 ? 1.0 : 0.0) + exp(-t / 0.05) * 0.6;
            float w = noise();
            lp += 0.5f * (w - lp);
            lp2 += 0.12f * (lp - lp2);
            synth_scratch[i] = (lp - lp2) * (float)env;
        }
        break;
    case 5: /* Electrónico, caja: tono de 190 Hz + ruido. */
        n = SCENE_RATE * 3 / 10;
        for (i = 0; i < n; ++i) {
            const double t = (double)i / SCENE_RATE;
            synth_scratch[i] = (float)(0.6 * sin(tau * 190.0 * t) * exp(-t / 0.05)) + noise() * 0.7f * (float)exp(-t / 0.12);
        }
        break;
    case 6: /* Cajón, parche: golpe grave de la palma en el centro. */
        n = SCENE_RATE * 4 / 10;
        for (i = 0; i < n; ++i) {
            const double t = (double)i / SCENE_RATE, hz = 95.0 + 40.0 * exp(-t / 0.02);
            ph += tau * hz / SCENE_RATE;
            ph2 += tau * hz * 2.3 / SCENE_RATE;
            lp += 0.2f * (noise() - lp);
            synth_scratch[i] = (float)(tanh(1.5 * (sin(ph) + 0.4 * sin(ph2))) * exp(-t / 0.12)) +
                               lp * 1.2f * (float)exp(-t / 0.01);
        }
        break;
    case 7: /* Cajón, aro: golpe agudo en el borde con zumbido de bordona. */
    case 8:
        n = SCENE_RATE / 4;
        for (i = 0; i < n; ++i) {
            const double t = (double)i / SCENE_RATE;
            float w = noise(), hp = w - prev;
            prev = w;
            synth_scratch[i] = (float)(0.5 * sin(tau * (slot == 7u ? 420.0 : 330.0) * t) * exp(-t / 0.025)) +
                               hp * (slot == 7u ? 0.8f : 1.0f) * (float)exp(-t / (slot == 7u ? 0.03 : 0.06));
        }
        break;
    case 9: /* Quena: seno con pocos armónicos, soplido y vibrato tardío. */
        for (i = 0; i < n; ++i) {
            const double t = (double)i / SCENE_RATE;
            const double vib = 1.0 + 0.004 * sin(tau * 5.0 * t) * (t < 0.3 ? 0.0 : t < 0.6 ? (t - 0.3) / 0.3 : 1.0);
            const double env = (t < 0.05 ? t / 0.05 : 1.0) * exp(-t / 3.0);
            ph += tau * midi_hz((int)LEAD_ROOT_MIDI) * vib / SCENE_RATE;
            lp += 0.3f * (noise() - lp);
            synth_scratch[i] = (float)((sin(ph) + 0.18 * sin(2.0 * ph) + 0.08 * sin(3.0 * ph)) * env) +
                               lp * 0.12f * (float)env;
        }
        break;
    case 10: /* Acordeón: dos lengüetas desafinadas (batido), timbre de lengüeta. */
        for (i = 0; i < n; ++i) {
            const double t = (double)i / SCENE_RATE, f = midi_hz((int)LEAD_ROOT_MIDI);
            const double env = (t < 0.03 ? t / 0.03 : 1.0) * exp(-t / 4.0);
            double v = 0.0;
            unsigned h;
            ph += tau * f * 0.9965 / SCENE_RATE;
            ph2 += tau * f * 1.0035 / SCENE_RATE;
            for (h = 1u; h <= 10u; ++h) {
                const double a = (h % 2u ? 1.0 : 0.6) / h;
                v += a * (sin(ph * h) + sin(ph2 * h));
            }
            synth_scratch[i] = (float)(v * env);
        }
        break;
    case 11: /* Sinte: onda cuadrada (armónicos impares) con leve coro. */
        for (i = 0; i < n; ++i) {
            const double t = (double)i / SCENE_RATE, f = midi_hz((int)LEAD_ROOT_MIDI);
            const double env = (t < 0.01 ? t / 0.01 : 1.0) * exp(-t / 2.0);
            double v = 0.0;
            unsigned h;
            ph += tau * f / SCENE_RATE;
            ph2 += tau * f * 1.004 / SCENE_RATE;
            for (h = 1u; h <= 15u; h += 2u) v += (sin(ph * h) + 0.5 * sin(ph2 * h)) / h;
            synth_scratch[i] = (float)(v * env);
        }
        break;
    default:
        break;
    }
    slot_len[slot] = n;
    to_pcm(synth_scratch, slot_pcm[slot], n, slot >= 3u && slot <= 8u ? 0.85f : 0.75f);
}

static const ss_pcm_source_t *slot_for(int slot)
{
    if (slot < 0 || (unsigned)slot >= SOUND_SLOTS) return 0;
    if (!slot_ready[slot]) {
        make_slot((unsigned)slot);
        if (ss_pcm_source_init(&slot_source[slot], slot_pcm[slot], slot_len[slot], SCENE_RATE) != SS_AUDIO_OK)
            return 0;
        slot_ready[slot] = 1u;
    }
    return &slot_source[slot];
}

static void make_timbres(void)
{
    uint32_t i;
    const double tau = 6.2831853071795864769;
    if (timbres_ready) return;
    noise_state = UINT32_C(0x2545F491); /* Determinista entre corridas. */
    {
        const ss_music_chord_t tonic = {0, SS_MUSIC_CHORD_MINOR}; /* Fuente por defecto. */
        make_strum(timbre_pcm_strum_down, 1, 1.0f, tonic);
        make_strum(timbre_pcm_strum_up, 0, 0.85f, tonic);
    }

    /* Chasquido: cuerdas muy apagadas + chasquido de ruido corto. */
    memset(synth_scratch, 0, sizeof synth_scratch);
    ks_add(synth_scratch, LEN_CHASQUIDO, 0, midi_hz(57), 0.6f, 0.90f, 0.9f);
    ks_add(synth_scratch, LEN_CHASQUIDO, 48, midi_hz(64), 0.5f, 0.90f, 0.9f);
    for (i = 0; i < LEN_CHASQUIDO; ++i)
        synth_scratch[i] += noise() * 0.9f * (float)exp(-(double)i / (SCENE_RATE * 0.006));
    to_pcm(synth_scratch, timbre_pcm_chasquido, LEN_CHASQUIDO, 0.75f);

    /* Bajo: La2 pulsado, más oscuro y largo. */
    memset(synth_scratch, 0, sizeof synth_scratch);
    ks_add(synth_scratch, LEN_BASS, 0, midi_hz((int)BASS_ROOT_MIDI), 1.0f, 0.9985f, 0.35f);
    to_pcm(synth_scratch, timbre_pcm_bass, LEN_BASS, 0.8f);

    /* Parche de bombo legüero. v1 era un seno de 52 Hz casi puro: inaudible
     * en parlantes chicos (notebook, el del propio FM-1). Ahora: fundamental
     * de 82 Hz con caída de afinación, modos de membrana inarmónicos (1,59 y
     * 2,14), saturación suave que agrega armónicos en 160-400 Hz para que el
     * oído reconstruya la fundamental aunque el parlante no la dé, y el
     * golpe de la maza de fieltro (ruido filtrado, ~1 kHz). */
    {
        double ph0 = 0.0, ph1 = 0.0, ph2 = 0.0;
        float lp = 0.0f, lp2 = 0.0f;
        for (i = 0; i < LEN_PARCHE; ++i) {
            double t = (double)i / SCENE_RATE;
            double hz = 82.0 + 70.0 * exp(-t / 0.025), body;
            float w = noise();
            ph0 += tau * hz / SCENE_RATE;
            ph1 += tau * hz * 1.59 / SCENE_RATE;
            ph2 += tau * hz * 2.14 / SCENE_RATE;
            body = sin(ph0) * exp(-t / 0.22) + 0.45 * sin(ph1) * exp(-t / 0.09) +
                   0.25 * sin(ph2) * exp(-t / 0.05);
            body = tanh(1.8 * body) / tanh(1.8);
            lp += 0.25f * (w - lp);      /* Maza: ruido con paso bajo ~1 kHz. */
            lp2 += 0.25f * (lp - lp2);
            synth_scratch[i] = (float)(0.85 * body) + lp2 * 1.6f * (float)exp(-t / 0.012);
        }
        to_pcm(synth_scratch, timbre_pcm_parche, LEN_PARCHE, 0.9f);
    }
    /* Aro: madera, dos parciales agudos y ruido muy corto. */
    {
        float prev = 0.0f;
        for (i = 0; i < LEN_ARO; ++i) {
            double t = (double)i / SCENE_RATE;
            float w = noise(), hp = w - prev;
            prev = w;
            synth_scratch[i] = (float)((0.6 * sin(tau * 1650.0 * t) + 0.4 * sin(tau * 930.0 * t)) *
                                       exp(-t / 0.018)) + hp * 0.5f * (float)exp(-t / 0.004);
        }
        to_pcm(synth_scratch, timbre_pcm_aro, LEN_ARO, 0.7f);
    }
    /* Caja: parche medio + chirlera (ruido) con caída propia. */
    {
        float lp = 0.0f;
        for (i = 0; i < LEN_CAJA; ++i) {
            double t = (double)i / SCENE_RATE;
            lp += 0.45f * (noise() - lp);
            synth_scratch[i] = (float)(0.7 * sin(tau * 185.0 * t) * exp(-t / 0.10)) +
                               lp * 0.8f * (float)exp(-t / 0.07);
        }
        to_pcm(synth_scratch, timbre_pcm_caja, LEN_CAJA, 0.85f);
    }
    /* Violín (lead): aditivo con brillo de arco (armónicos 1/n, cuerpo en
     * 2..5), ataque de arco de 60 ms, vibrato de 5,5 Hz que entra a los
     * 0,25 s y caída suave. Muestra en La4; la voz tonal transpone. */
    {
        double ph = 0.0;
        for (i = 0; i < LEN_LEAD; ++i) {
            double t = (double)i / SCENE_RATE, v = 0.0, env;
            double vib = 1.0 + 0.0035 * sin(tau * 5.5 * t) * (t < 0.25 ? 0.0 : t < 0.5 ? (t - 0.25) / 0.25 : 1.0);
            unsigned h;
            ph += tau * midi_hz((int)LEAD_ROOT_MIDI) * vib / SCENE_RATE;
            for (h = 1u; h <= 12u; ++h) {
                double a = 1.0 / h * (h >= 2u && h <= 5u ? 1.4 : 1.0) * (h > 8u ? 0.5 : 1.0);
                v += a * sin(ph * h);
            }
            env = (t < 0.06 ? t / 0.06 : 1.0) * exp(-t / 2.5);
            synth_scratch[i] = (float)(v * env * 0.35) + noise() * 0.01f * (float)env;
        }
        to_pcm(synth_scratch, timbre_pcm_lead, LEN_LEAD, 0.7f);
    }
    {
        const int16_t *data[T_COUNT] = {timbre_pcm_strum_down, timbre_pcm_strum_up,
            timbre_pcm_chasquido, timbre_pcm_bass, timbre_pcm_parche, timbre_pcm_aro, timbre_pcm_caja,
            timbre_pcm_lead};
        const uint32_t len[T_COUNT] = {LEN_STRUM, LEN_STRUM, LEN_CHASQUIDO, LEN_BASS,
            LEN_PARCHE, LEN_ARO, LEN_CAJA, LEN_LEAD};
        for (i = 0; i < T_COUNT; ++i) {
            if (ss_pcm_source_init(&timbre_source[i], data[i], len[i], SCENE_RATE) != SS_AUDIO_OK) {
                fprintf(stderr, "render_scene: timbre %u inválido\n", (unsigned)i);
                exit(EXIT_FAILURE);
            }
        }
    }
    timbres_ready = 1;
}

typedef struct {
    ss_music_profile_event_t items[SCENE_QUEUE];
    uint32_t head, count;
    uint64_t gen_tick;
    ss_music_profile_request_t request;
    uint32_t chunk_ticks;
    uint64_t last_tick;
    int has_last;
    int active;
} scene_lane_t;

typedef struct {
    ss_sample_voice_t voice;
    uint64_t note_id;
    uint64_t started;
} scene_voice_t;

typedef struct {
    ss_scene_config_t config;
    ss_scene_stats_t *stats;
    ss_bridge_t bridge;
    ss_event_ring_t ring;
    ss_safety_mailbox_t mailbox;
    ss_safety_consumer_t consumer;
    scene_lane_t lanes[SCENE_LAYERS];
    uint8_t role_by_id[SCENE_ROLE_TABLE]; /* Tabla lateral: el evento no lleva rol. */
    uint64_t role_id[SCENE_ROLE_TABLE];
    uint8_t chord_by_id[SCENE_ROLE_TABLE]; /* Acorde del compás de cada nota. */
    uint64_t open_ids[SCENE_OPEN];
    scene_voice_t voices[SCENE_VOICES];
    uint64_t voice_clock;
    float mix[SCENE_BLOCK_MAX];
    float tmp[SCENE_BLOCK_MAX];
} scene_t;

static void hash_bytes(uint64_t *h, uint64_t value, unsigned bytes)
{
    unsigned i;
    for (i = 0; i < bytes; ++i) {
        *h ^= (uint8_t)(value >> (8u * i));
        *h *= UINT64_C(0x100000001B3);
    }
}

/* Capa 4: la melodía se genera compás a compás desde ss_music_melody y se
 * encola con la misma forma de evento que las capas de tabla. */
static int lane_refill_melody(scene_t *s, scene_lane_t *lane)
{
    ss_music_profile_info_t info;
    unsigned guard = 0u;
    if (ss_music_profile_info(s->config.profile, &info) != SS_MUSIC_OK) return 0;
    while (lane->count + SS_MUSIC_MELODY_MAX_PER_BAR <= SCENE_QUEUE && guard++ < 64u) {
        ss_music_melody_note_t notes[SS_MUSIC_MELODY_MAX_PER_BAR];
        uint8_t n = 0, i;
        const uint64_t bar = (lane->gen_tick - lane->request.anchor_tick) / info.anchor_ticks;
        if (ss_music_melody_bar(s->config.profile, bar, s->config.seed, notes, &n) != SS_MUSIC_OK)
            return 0;
        for (i = 0; i < n; ++i) {
            ss_music_profile_event_t e;
            memset(&e, 0, sizeof e);
            e.tick = e.nominal_tick = lane->gen_tick + notes[i].tick;
            e.cycle_index = bar;
            e.gate_ticks = notes[i].gate;
            e.rel_pitch = (int8_t)((int)notes[i].pitch_midi - LEAD_TONIC_MIDI);
            e.role = SS_MUSIC_ROLE_LEAD;
            e.velocity = notes[i].velocity;
            e.index = i;
            /* La segunda voz (terceras) comparte tick con su nota principal. */
            if (lane->has_last && (notes[i].voice ? e.tick != lane->last_tick : e.tick <= lane->last_tick))
                ++s->stats->tick_regressions;
            lane->last_tick = e.tick;
            lane->has_last = 1;
            lane->items[(lane->head + lane->count) % SCENE_QUEUE] = e;
            ++lane->count;
        }
        lane->gen_tick += info.anchor_ticks;
        if (n > 0u) break;
    }
    return 1;
}

static int lane_refill(scene_t *s, scene_lane_t *lane)
{
    if (lane->request.layer == 4u) return lane_refill_melody(s, lane);
    while (lane->count + 16u <= SCENE_QUEUE) {
        ss_music_profile_event_t out[SCENE_QUEUE];
        size_t n = 0, i;
        uint64_t resume = 0, to = lane->gen_tick + lane->chunk_ticks;
        size_t room = SCENE_QUEUE - lane->count;
        ss_music_result_t r = ss_music_profile_emit(&lane->request, lane->gen_tick, to, out, room,
                                                    &n, &resume);
        if (r != SS_MUSIC_OK && r != SS_MUSIC_CAPACITY) return 0;
        if (r == SS_MUSIC_CAPACITY) ++s->stats->emit_capacity;
        for (i = 0; i < n; ++i) {
            if (lane->has_last && out[i].tick <= lane->last_tick) ++s->stats->tick_regressions;
            lane->last_tick = out[i].tick;
            lane->has_last = 1;
            lane->items[(lane->head + lane->count) % SCENE_QUEUE] = out[i];
            ++lane->count;
        }
        lane->gen_tick = resume;
        if (r == SS_MUSIC_OK && n == 0u && lane->count == 0u) continue;
        if (n == 0u) break;
    }
    return 1;
}

static uint8_t pitch_for(const ss_music_profile_event_t *e, ss_music_chord_t c)
{
    switch (e->role) {
    case SS_MUSIC_ROLE_BASS: return (uint8_t)((int)BASS_ROOT_MIDI + c.root + e->rel_pitch);
    case SS_MUSIC_ROLE_STRUM_DOWN:
    case SS_MUSIC_ROLE_STRUM_UP: return (uint8_t)((int)STRUM_PITCH_MIDI + c.root);
    case SS_MUSIC_ROLE_PARCHE: return 36u; /* Mapa GM de percusión, sólo informativo. */
    case SS_MUSIC_ROLE_ARO: return 37u;
    case SS_MUSIC_ROLE_CAJA: return 38u;
    case SS_MUSIC_ROLE_LEAD: return (uint8_t)(LEAD_TONIC_MIDI + e->rel_pitch);
    default: return STRUM_PITCH_MIDI;
    }
}

static uint32_t ledger_used(const ss_bridge_t *bridge)
{
    uint32_t i, used = 0;
    for (i = 0; i < SS_BRIDGE_NOTES; ++i) used += bridge->notes[i].id != 0u;
    return used;
}

/* Entrega al bridge los ataques que caen en [next_frame, next_frame+frames). */
static void submit_block(scene_t *s, uint32_t frames)
{
    uint8_t layer;
    const uint64_t first = s->bridge.next_frame, end = first + frames;
    for (layer = 1; layer < SCENE_LAYERS; ++layer) {
        scene_lane_t *lane = &s->lanes[layer];
        if (!lane->active) continue;
        if (!lane_refill(s, lane)) { ++s->stats->submit_other; continue; }
        while (lane->count > 0u) {
            const ss_music_profile_event_t *e = &lane->items[lane->head];
            uint64_t on_frame, id = 0;
            ss_bridge_result_t r;
            if (ss_bridge_frame(&s->bridge, e->tick, &on_frame) != SS_BRIDGE_OK) {
                ++s->stats->submit_other;
                break;
            }
            if (on_frame >= end || on_frame >= s->stats->scene_frames) break;
            {
                ss_music_profile_info_t info;
                ss_music_chord_t chord = {0, SS_MUSIC_CHORD_MINOR};
                uint64_t bar;
                if (ss_music_profile_info(s->config.profile, &info) != SS_MUSIC_OK) {
                    ++s->stats->submit_other;
                    break;
                }
                bar = (e->nominal_tick - lane->request.anchor_tick) / info.anchor_ticks;
                if (!ss_music_form_layer_active(s->config.profile, bar, lane->request.layer)) {
                    ++s->stats->form_muted; /* Silenciada por la forma (arreglo). */
                    lane->head = (lane->head + 1u) % SCENE_QUEUE;
                    --lane->count;
                    if (lane->count + 16u <= SCENE_QUEUE && !lane_refill(s, lane)) {
                        ++s->stats->submit_other;
                        break;
                    }
                    continue;
                }
                if (ss_music_harmony_chord(s->config.profile, bar, &chord) != SS_MUSIC_OK) {
                    ++s->stats->submit_other;
                    break;
                }
                ss_bridge_note_t note = {
                    .on_tick = e->tick, .off_tick = e->tick + e->gate_ticks,
                    .origin = SS_BRIDGE_AUTO, .layer_id = layer,
                    .pitch_midi = pitch_for(e, chord), .velocity = e->velocity
                };
                r = ss_bridge_submit(&s->bridge, note, &id);
                if (r == SS_BRIDGE_OK) s->chord_by_id[id % SCENE_ROLE_TABLE] = chord_key(chord);
            }
            if (r == SS_BRIDGE_CAPACITY || r == SS_BRIDGE_BUSY) {
                ++s->stats->submit_capacity; /* Reintento en el próximo bloque. */
                break;
            }
            if (r == SS_BRIDGE_OK) {
                s->role_by_id[id % SCENE_ROLE_TABLE] = e->role;
                s->role_id[id % SCENE_ROLE_TABLE] = id;
                ++s->stats->submitted;
            } else if (r == SS_BRIDGE_LATE) {
                ++s->stats->submit_late;
            } else {
                ++s->stats->submit_other;
            }
            lane->head = (lane->head + 1u) % SCENE_QUEUE;
            --lane->count;
            if (lane->count + 16u <= SCENE_QUEUE && !lane_refill(s, lane)) {
                ++s->stats->submit_other;
                break;
            }
        }
    }
    {
        uint32_t used = ledger_used(&s->bridge);
        if (used > s->stats->max_ledger) s->stats->max_ledger = used;
    }
}

static void all_off_cb(void *context)
{
    scene_t *s = context;
    uint32_t i;
    for (i = 0; i < SCENE_VOICES; ++i) {
        if (s->voices[i].voice.cursor.active) (void)ss_sample_voice_note_off(&s->voices[i].voice);
        s->voices[i].note_id = 0u;
    }
    for (i = 0; i < SCENE_OPEN; ++i) {
        if (s->open_ids[i] != 0u) { ++s->stats->closed_by_all_off; s->open_ids[i] = 0u; }
    }
}

static int timbre_for(uint8_t role, uint32_t *release, uint32_t *attack, float *gain)
{
    *attack = 24u;
    switch (role) {
    case SS_MUSIC_ROLE_STRUM_DOWN: *release = 2400u; *gain = 0.55f; return T_STRUM_DOWN;
    case SS_MUSIC_ROLE_STRUM_UP: *release = 2400u; *gain = 0.55f; return T_STRUM_UP;
    case SS_MUSIC_ROLE_CHASQUIDO: *release = 480u; *gain = 0.50f; return T_CHASQUIDO;
    case SS_MUSIC_ROLE_BASS: *release = 3600u; *gain = 0.60f; return T_BASS;
    case SS_MUSIC_ROLE_PARCHE: *attack = 4u; *release = 9600u; *gain = 0.75f; return T_PARCHE;
    case SS_MUSIC_ROLE_ARO: *attack = 4u; *release = 2400u; *gain = 0.45f; return T_ARO;
    case SS_MUSIC_ROLE_CAJA: *attack = 4u; *release = 7200u; *gain = 0.65f; return T_CAJA;
    case SS_MUSIC_ROLE_LEAD: *attack = 240u; *release = 2400u; *gain = 0.36f; return T_LEAD;
    default: return -1;
    }
}

static void voice_on(scene_t *s, const ss_bridge_event_t *ev)
{
    uint32_t i, pick = SCENE_VOICES, active = 0, release, attack;
    uint8_t role = s->role_id[ev->note_id % SCENE_ROLE_TABLE] == ev->note_id
        ? s->role_by_id[ev->note_id % SCENE_ROLE_TABLE] : 0u;
    float gain;
    int timbre = timbre_for(role, &release, &attack, &gain);
    const ss_pcm_source_t *source;
    if (timbre < 0) { ++s->stats->voice_errors; return; }
    source = &timbre_source[timbre];
    {
        const uint8_t sound = ev->layer_id < SS_SOUND_LAYERS ? s->config.sounds.id[ev->layer_id] : 0u;
        const int slot = sound_slot(sound, role);
        if (timbre == T_STRUM_DOWN || timbre == T_STRUM_UP)
            source = strum_for(sound, s->chord_by_id[ev->note_id % SCENE_ROLE_TABLE], timbre == T_STRUM_DOWN);
        else if (slot >= 0)
            source = slot_for(slot);
        if (!source) { ++s->stats->voice_errors; return; }
    }
    for (i = 0; i < SCENE_VOICES; ++i) {
        if (!s->voices[i].voice.cursor.active) { if (pick == SCENE_VOICES) pick = i; }
        else ++active;
    }
    if (pick == SCENE_VOICES) { /* Robo: la voz más antigua. */
        uint64_t oldest = UINT64_MAX;
        for (i = 0; i < SCENE_VOICES; ++i)
            if (s->voices[i].started < oldest) { oldest = s->voices[i].started; pick = i; }
        ++s->stats->voice_steals;
    }
    if (active + 1u > s->stats->max_voices) s->stats->max_voices = active + 1u;
    {
        const ss_sample_pitch_t pitch = {
            .tonal = timbre == T_BASS || timbre == T_LEAD,
            .root_midi = timbre == T_LEAD ? LEAD_ROOT_MIDI : BASS_ROOT_MIDI,
            .target_midi = ev->pitch_midi
        };
        const ss_sample_voice_config_t config = {
            .loop = {0, 0, 0, 0}, .attack_frames = attack, .release_frames = release,
            .gain = gain * (float)ev->velocity / 127.0f
        };
        if (ss_sample_voice_prepare(&s->voices[pick].voice, source, SCENE_RATE,
                                    &pitch, &config) != SS_AUDIO_OK) {
            ++s->stats->voice_errors;
            s->voices[pick].note_id = 0u;
            return;
        }
    }
    s->voices[pick].note_id = ev->note_id;
    s->voices[pick].started = ++s->voice_clock;
}

static void voice_off(scene_t *s, const ss_bridge_event_t *ev)
{
    uint32_t i;
    for (i = 0; i < SCENE_VOICES; ++i) {
        if (s->voices[i].note_id != ev->note_id) continue;
        if (s->voices[i].voice.cursor.active) (void)ss_sample_voice_note_off(&s->voices[i].voice);
        s->voices[i].note_id = 0u;
    }
}

static void render_span(scene_t *s, uint32_t from, uint32_t to)
{
    uint32_t i, k;
    if (!s->config.render_audio || to <= from) return;
    for (i = 0; i < SCENE_VOICES; ++i) {
        uint32_t rendered = 0;
        ss_audio_result_t r;
        if (!s->voices[i].voice.cursor.active) continue;
        r = ss_sample_voice_render(&s->voices[i].voice, s->tmp, to - from, &rendered);
        if (r != SS_AUDIO_OK && r != SS_AUDIO_END) { ++s->stats->voice_errors; continue; }
        for (k = 0; k < to - from; ++k) s->mix[from + k] += s->tmp[k];
    }
}

static void track_event(scene_t *s, const ss_bridge_event_t *ev, uint64_t block_first)
{
    ss_scene_stats_t *st = s->stats;
    uint32_t i;
    if (ev->audio_frame < st->last_event_frame || ev->audio_frame < block_first)
        ++st->frame_regressions;
    st->last_event_frame = ev->audio_frame;
    hash_bytes(&st->event_hash, ev->audio_frame, 8);
    hash_bytes(&st->event_hash, ev->note_id, 8);
    hash_bytes(&st->event_hash, ev->epoch, 4);
    hash_bytes(&st->event_hash, (uint64_t)ev->kind, 1);
    hash_bytes(&st->event_hash, ev->layer_id, 1);
    hash_bytes(&st->event_hash, ev->pitch_midi, 1);
    hash_bytes(&st->event_hash, ev->velocity, 1);
    if (ev->kind == SS_BRIDGE_ON) {
        uint8_t layer = ev->layer_id < SCENE_LAYERS ? ev->layer_id : 0u;
        uint64_t prev = st->layer_ons[layer] ? st->last_on_frame[layer] : 0u;
        if (ev->audio_frame - prev > st->max_gap_frames[layer])
            st->max_gap_frames[layer] = ev->audio_frame - prev;
        st->last_on_frame[layer] = ev->audio_frame;
        ++st->layer_ons[layer];
        ++st->ons;
        for (i = 0; i < SCENE_OPEN; ++i) if (s->open_ids[i] == 0u) { s->open_ids[i] = ev->note_id; break; }
        if (i == SCENE_OPEN) ++st->orphan_on; /* Tabla llena: se cuenta como huérfana. */
    } else {
        ++st->offs;
        for (i = 0; i < SCENE_OPEN; ++i) if (s->open_ids[i] == ev->note_id) { s->open_ids[i] = 0u; break; }
        if (i == SCENE_OPEN) ++st->orphan_off;
    }
}

static void write_le(FILE *f, uint32_t v, unsigned n)
{
    unsigned i;
    for (i = 0; i < n; ++i) { fputc((int)(v & 255u), f); v >>= 8; }
}

static void wav_header(FILE *f, uint32_t frames)
{
    fwrite("RIFF", 1, 4, f); write_le(f, 36u + frames * 2u, 4);
    fwrite("WAVEfmt ", 1, 8, f); write_le(f, 16, 4); write_le(f, 1, 2); write_le(f, 1, 2);
    write_le(f, SCENE_RATE, 4); write_le(f, SCENE_RATE * 2, 4); write_le(f, 2, 2); write_le(f, 16, 2);
    fwrite("data", 1, 4, f); write_le(f, frames * 2u, 4);
}

static scene_t scene_storage; /* Estático: sin heap ni pila grande. */

/* Corre la escena completa. wav puede ser NULL. Devuelve 0 si la
 * configuración o la infraestructura fallan (no por métricas musicales). */
static int ss_scene_run(const ss_scene_config_t *config, ss_scene_stats_t *stats, FILE *wav)
{
    scene_t *s = &scene_storage;
    ss_music_profile_info_t info;
    ss_music_tempo_t tempo;
    uint8_t layer;
    uint64_t tail = 0;
    if (config->block_frames == 0u || config->block_frames > SCENE_BLOCK_MAX ||
        config->humanize > SS_MUSIC_PROFILE_HUMANIZE_MAX ||
        ss_music_profile_info(config->profile, &info) != SS_MUSIC_OK ||
        (uint64_t)config->seconds * SCENE_RATE / ((uint64_t)SCENE_RATE * 60u) >= SCENE_MAX_MINUTES)
        return 0;
    if (config->render_audio) make_timbres();
    memset(s, 0, sizeof *s);
    memset(stats, 0, sizeof *stats);
    s->config = *config;
    {
        uint8_t l, any = 0u;
        for (l = 0u; l < SS_SOUND_LAYERS; ++l) any |= s->config.sounds.id[l];
        if (!any) ss_sound_assignment_default(&s->config.sounds);
        for (l = 0u; l < SS_SOUND_LAYERS; ++l) {
            ss_sound_info_t si;
            if (s->config.sounds.id[l] &&
                (ss_sound_find(s->config.sounds.id[l], &si) != SS_AUDIO_OK || si.layer != l)) return 0;
        }
    }
    s->stats = stats;
    stats->event_hash = UINT64_C(0xCBF29CE484222325);
    stats->audio_hash = UINT64_C(0xCBF29CE484222325);
    stats->scene_frames = (uint64_t)config->seconds * SCENE_RATE;
    tempo.sample_rate_hz = SCENE_RATE;
    tempo.bpm_milli = info.default_bpm_milli;
    tempo.pulse = info.pulse;
    if (ss_bridge_init(&s->bridge, tempo, 0u, 0u, 1u) != SS_BRIDGE_OK ||
        ss_safety_init(&s->ring, &s->mailbox, &s->consumer, 1u) != SS_BRIDGE_OK)
        return 0;
    for (layer = 1; layer < SCENE_LAYERS; ++layer) {
        ss_music_profile_layer_info_t li;
        scene_lane_t *lane = &s->lanes[layer];
        if (ss_music_profile_layer(config->profile, layer, &li) != SS_MUSIC_OK) return 0;
        lane->active = layer == 4u ? ss_music_melody_available(config->profile) : li.count > 0u;
        lane->chunk_ticks = li.cycle_ticks ? li.cycle_ticks : info.anchor_ticks;
        lane->request.profile = config->profile;
        lane->request.layer = layer;
        lane->request.humanize_ticks = config->humanize;
        lane->request.seed = config->seed;
        lane->request.anchor_tick = 0u;
    }
    if (wav) wav_header(wav, 0u);

    for (;;) {
        const uint64_t first = s->bridge.next_frame;
        uint32_t frames = config->block_frames, i, pos = 0;
        ss_bridge_event_t events[SS_EVENT_RING_SIZE];
        size_t published = 0, taken;
        if (first >= stats->scene_frames) {
            int busy = ledger_used(&s->bridge) != 0u;
            for (i = 0; i < SCENE_VOICES && !busy; ++i)
                busy = config->render_audio && s->voices[i].voice.cursor.active;
            if (!busy || tail >= SCENE_TAIL_MAX) break;
            tail += frames;
        } else {
            submit_block(s, frames);
        }
        if (ss_bridge_publish(&s->bridge, frames, &s->ring, &s->mailbox, &published) != SS_BRIDGE_OK)
            return 0;
        if (ss_safety_begin_block(&s->consumer, &s->mailbox, &s->ring, all_off_cb, s))
            ++stats->all_off;
        taken = ss_safety_take(&s->consumer, &s->ring, first + frames, events, SS_EVENT_RING_SIZE);
        memset(s->mix, 0, sizeof(float) * frames);
        for (i = 0; i < taken; ++i) {
            uint32_t at = (uint32_t)(events[i].audio_frame - first);
            if (events[i].audio_frame < first) at = 0u;
            render_span(s, pos, at);
            pos = at;
            track_event(s, &events[i], first);
            if (config->render_audio) {
                if (events[i].kind == SS_BRIDGE_ON) voice_on(s, &events[i]);
                else voice_off(s, &events[i]);
            }
        }
        render_span(s, pos, frames);
        if (config->render_audio) {
            uint8_t bytes[SCENE_BLOCK_MAX * 2];
            for (i = 0; i < frames; ++i) {
                float v = s->mix[i] * 0.7f, a = fabsf(v);
                uint64_t frame = first + i;
                uint32_t minute = (uint32_t)(frame / ((uint64_t)SCENE_RATE * 60u));
                int16_t q;
                if (!isfinite(v)) { ++stats->voice_errors; v = 0.0f; a = 0.0f; }
                if (a > stats->peak) stats->peak = a;
                if (a > 1.0f) { ++stats->clipped; v = v > 0.0f ? 1.0f : -1.0f; }
                if (minute < SCENE_MAX_MINUTES) {
                    stats->sum_sq[minute] += (double)v * v;
                    ++stats->minute_frames[minute];
                    if (minute + 1u > stats->minutes) stats->minutes = minute + 1u;
                }
                q = (int16_t)lrintf(v * 32767.0f);
                hash_bytes(&stats->audio_hash, (uint16_t)q, 2);
                bytes[2u * i] = (uint8_t)((uint16_t)q & 255u);
                bytes[2u * i + 1u] = (uint8_t)((uint16_t)q >> 8);
            }
            if (wav && fwrite(bytes, 2, frames, wav) != frames) return 0;
        }
        stats->frames = first + frames;
    }
    /* Fin de escena: hueco final de cada capa activa hasta el fin pedido. */
    for (layer = 1; layer < SCENE_LAYERS; ++layer) {
        uint64_t last = stats->layer_ons[layer] ? stats->last_on_frame[layer] : 0u;
        if (s->lanes[layer].active && stats->scene_frames > last &&
            stats->scene_frames - last > stats->max_gap_frames[layer])
            stats->max_gap_frames[layer] = stats->scene_frames - last;
    }
    {
        uint32_t i;
        for (i = 0; i < SCENE_OPEN; ++i) stats->orphan_on += s->open_ids[i] != 0u;
    }
    stats->discarded = s->consumer.discarded;
    if (wav) {
        if (stats->frames > (UINT32_MAX - 36u) / 2u || fseek(wav, 0, SEEK_SET) != 0) return 0;
        wav_header(wav, (uint32_t)stats->frames);
    }
    return 1;
}

#ifndef SS_SCENE_NO_MAIN
static void ss_scene_print(const ss_scene_config_t *c, const ss_scene_stats_t *st)
{
    ss_music_profile_info_t info;
    uint32_t m;
    uint8_t layer;
    (void)ss_music_profile_info(c->profile, &info);
    printf("scene: perfil=%s semilla=%u humanize=%u segundos=%u frames=%llu (escena %llu + cola %llu)\n",
           info.name, (unsigned)c->seed, (unsigned)c->humanize, (unsigned)c->seconds,
           (unsigned long long)st->frames, (unsigned long long)st->scene_frames,
           (unsigned long long)(st->frames - st->scene_frames));
    {
        uint8_t l;
        printf("scene: sonidos");
        for (l = 1u; l <= 4u; ++l) {
            ss_sound_info_t si;
            const uint8_t id = c->sounds.id[l] ? c->sounds.id[l] : ss_sound_default(l);
            printf(" capa%u=%s", (unsigned)l, ss_sound_find(id, &si) == SS_AUDIO_OK ? si.name : "?");
        }
        printf("\n");
    }
    printf("scene: on=%llu off=%llu huerfanas_on=%llu huerfanas_off=%llu cerradas_all_off=%llu\n",
           (unsigned long long)st->ons, (unsigned long long)st->offs,
           (unsigned long long)st->orphan_on, (unsigned long long)st->orphan_off,
           (unsigned long long)st->closed_by_all_off);
    printf("scene: all_off=%llu descartados=%llu submit_capacity=%llu submit_late=%llu "
           "submit_otros=%llu emit_capacity=%llu\n",
           (unsigned long long)st->all_off, (unsigned long long)st->discarded,
           (unsigned long long)st->submit_capacity, (unsigned long long)st->submit_late,
           (unsigned long long)st->submit_other, (unsigned long long)st->emit_capacity);
    printf("scene: ledger_max=%u voces_max=%u robos=%llu errores_voz=%llu clip=%llu "
           "regresiones_tick=%llu regresiones_frame=%llu\n",
           (unsigned)st->max_ledger, (unsigned)st->max_voices,
           (unsigned long long)st->voice_steals, (unsigned long long)st->voice_errors,
           (unsigned long long)st->clipped, (unsigned long long)st->tick_regressions,
           (unsigned long long)st->frame_regressions);
    for (layer = 1; layer < SCENE_LAYERS; ++layer)
        printf("scene: capa=%u on=%llu hueco_max=%.3f s\n", (unsigned)layer,
               (unsigned long long)st->layer_ons[layer],
               (double)st->max_gap_frames[layer] / SCENE_RATE);
    printf("scene: pico=%.4f hash_eventos=%016llx hash_audio=%016llx\n", (double)st->peak,
           (unsigned long long)st->event_hash, (unsigned long long)st->audio_hash);
    for (m = 0; m < st->minutes; ++m)
        printf("scene: rms_minuto[%u]=%.4f (%llu frames)\n", (unsigned)m,
               st->minute_frames[m] ? sqrt(st->sum_sq[m] / (double)st->minute_frames[m]) : 0.0,
               (unsigned long long)st->minute_frames[m]);
}

int main(int argc, char **argv)
{
    ss_scene_config_t config;
    memset(&config, 0, sizeof config);
    ss_scene_stats_t stats;
    unsigned long profile, seed, seconds, humanize = 2ul;
    FILE *wav;
    if (argc < 5 || argc > 7) {
        fprintf(stderr, "Uso: %s perfil(1..5) semilla segundos salida.wav [humanize 0..3] "
                        "[rasguido,bajo,percusion,lead]\n"
                        "  sonidos (IDs de ss_sound_bank.h): rasguido 1 guitarra, 2 charango, 3 teclado;\n"
                        "  bajo 10 bordon, 11 electrico, 12 sinte; percusion 20 leguero, 21 electronico,\n"
                        "  22 cajon; lead 30 violin, 31 quena, 32 acordeon, 33 sinte. 0 = por defecto.\n",
                argv[0]);
        return EXIT_FAILURE;
    }
    profile = strtoul(argv[1], NULL, 10);
    seed = strtoul(argv[2], NULL, 10);
    seconds = strtoul(argv[3], NULL, 10);
    if (argc >= 6) humanize = strtoul(argv[5], NULL, 10);
    ss_sound_assignment_default(&config.sounds);
    if (argc == 7) {
        unsigned long v[4];
        uint8_t l;
        if (sscanf(argv[6], "%lu,%lu,%lu,%lu", &v[0], &v[1], &v[2], &v[3]) != 4) {
            fprintf(stderr, "render_scene: sonidos como rasguido,bajo,percusion,lead\n");
            return EXIT_FAILURE;
        }
        for (l = 0u; l < 4u; ++l) {
            if (v[l] == 0ul) continue;
            if (v[l] > 255ul || ss_sound_assign(&config.sounds, (uint8_t)(l + 1u), (uint8_t)v[l]) != SS_AUDIO_OK) {
                fprintf(stderr, "render_scene: sonido %lu no vale para la capa %u\n", v[l], (unsigned)(l + 1u));
                return EXIT_FAILURE;
            }
        }
    }
    if (profile < 1ul || profile > 5ul || seconds == 0ul || seconds > 3600ul * 3ul ||
        humanize > SS_MUSIC_PROFILE_HUMANIZE_MAX || seed > UINT32_MAX) {
        fprintf(stderr, "render_scene: argumentos fuera de rango\n");
        return EXIT_FAILURE;
    }
    config.profile = (ss_music_profile_id_t)profile;
    config.seed = (uint32_t)seed;
    config.seconds = (uint32_t)seconds;
    config.humanize = (uint8_t)humanize;
    config.block_frames = 256u;
    config.render_audio = 1;
    wav = fopen(argv[4], "wb");
    if (!wav) { perror(argv[4]); return EXIT_FAILURE; }
    if (!ss_scene_run(&config, &stats, wav)) {
        fprintf(stderr, "render_scene: fallo de pipeline\n");
        fclose(wav);
        return EXIT_FAILURE;
    }
    if (fclose(wav) != 0) return EXIT_FAILURE;
    ss_scene_print(&config, &stats);
    /* Invariantes de seguridad: cualquier violación es fallo del render. */
    if (stats.orphan_on || stats.orphan_off || stats.submit_late || stats.submit_other ||
        stats.voice_errors || stats.tick_regressions || stats.frame_regressions || stats.ons != stats.offs) {
        fprintf(stderr, "render_scene: invariantes violados\n");
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
#endif
