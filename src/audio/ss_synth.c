/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_synth.h"

#include "ss_sound_bank.h"

enum { K_FREE = 0, K_STRING, K_BASSSTR, K_OSC, K_DRUM, K_CLICK };

/* Variantes de oscilador (param). */
enum { O_SAW_LP = 0, O_VIOLIN, O_QUENA, O_ACCORDION, O_SQUARE, O_BASS };
/* Variantes de percusión (param). */
enum { D_LEG_PARCHE = 0, D_LEG_ARO, D_LEG_CAJA, D_EL_KICK, D_EL_CLAP, D_EL_SNARE,
       D_CJ_BASS, D_CJ_SLAP, D_CJ_SNARE };

#define TONIC_MIDI 57
#define SILENT 0.002f /* -54 dB: la voz se libera. */

static const float SEMI[12] = {1.0f, 1.0594631f, 1.1224620f, 1.1892071f, 1.2599210f, 1.3348399f,
                               1.4142136f, 1.4983071f, 1.5874011f, 1.6817928f, 1.7817974f, 1.8877486f};

static float midi_hz(int m)
{
    int s = m - 69, oct = 0, k;
    float hz;
    while (s < 0) { s += 12; --oct; }
    while (s >= 12) { s -= 12; ++oct; }
    hz = 440.0f * SEMI[s];
    for (k = 0; k < oct; ++k) hz *= 2.0f;
    for (k = 0; k > oct; --k) hz *= 0.5f;
    return hz;
}

static float noise(ss_synth_t *s)
{
    uint32_t x = s->noise;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s->noise = x;
    return (float)(int32_t)x * (1.0f / 2147483648.0f);
}

/* sin(2*pi*p) para p en [0, 1). */
static float fsin(float p)
{
    float x = 2.0f * p - 1.0f, a = x < 0.0f ? -x : x, y = 4.0f * x * (1.0f - a);
    y = 0.225f * (y * (y < 0.0f ? -y : y) - y) + y;
    return -y;
}

static float wrap01(float p) { return p >= 1.0f ? p - (float)(int)p : p; }

/* Multiplicador por muestra para una caída exponencial de constante tau. */
static float decay(const ss_synth_t *s, float tau)
{
    const float n = tau * s->sample_rate;
    return n > 1.0f ? 1.0f - 1.0f / n : 0.0f;
}

static float soft(float x) { return x / (1.0f + (x < 0.0f ? -x : x)); }

/* polyBLEP para osciladores de sierra y cuadrada. */
static float blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

int ss_synth_init(ss_synth_t *s, uint32_t sample_rate)
{
    uint32_t i;
    uint8_t *p;
    if (!s || sample_rate < 8000u || sample_rate > 96000u) return -1;
    p = (uint8_t *)s;
    for (i = 0; i < sizeof *s; ++i) p[i] = 0u;
    s->sample_rate = (float)sample_rate;
    s->noise = 0x2545F491u;
    return 0;
}

static ss_synth_voice_t *alloc(ss_synth_t *s)
{
    uint32_t i, pick = SS_SYNTH_VOICES;
    uint64_t oldest = UINT64_MAX;
    for (i = 0; i < SS_SYNTH_VOICES; ++i)
        if (s->voices[i].kind == K_FREE) { pick = i; break; }
    if (pick == SS_SYNTH_VOICES) {
        for (i = 0; i < SS_SYNTH_VOICES; ++i)
            if (s->voice_start[i] < oldest) { oldest = s->voice_start[i]; pick = i; }
        ++s->steals;
    }
    s->voice_start[pick] = ++s->started;
    {
        ss_synth_voice_t *v = &s->voices[pick];
        uint8_t *b = (uint8_t *)v;
        for (i = 0; i < sizeof *v; ++i) b[i] = 0u;
        v->env = 1.0f;
        v->env_mul = 1.0f;
        v->rel_mul = decay(s, 0.05f);
        return v;
    }
}

static void kill_kind(ss_synth_t *s, uint8_t kind, uint8_t param, int match_param)
{
    uint32_t i;
    for (i = 0; i < SS_SYNTH_VOICES; ++i)
        if (s->voices[i].kind == kind && (!match_param || s->voices[i].param == param))
            s->voices[i].kind = K_FREE;
}

/* Voicing de cinco notas: desde la raíz o la quinta más grave en o sobre Si2,
 * se apilan tonos del acorde (el mismo que tools/render_scene.c). */
static int voicing(ss_music_chord_t c, int notes[5])
{
    uint8_t iv[SS_MUSIC_HARMONY_MAX_TONES], n = 0, k;
    int root_pc = ((TONIC_MIDI + c.root) % 12 + 12) % 12, m, got = 0;
    if (ss_music_chord_intervals(c, iv, &n) != SS_MUSIC_OK) return 0;
    for (m = 47; got < 5 && m < 96; ++m) {
        int rel = ((m - root_pc) % 12 + 12) % 12, tone = 0;
        for (k = 0; k < n; ++k) tone |= rel == iv[k];
        if (!tone || (got == 0 && rel != 0 && rel != 7)) continue;
        notes[got++] = m;
    }
    return got;
}

/* Cuerda: la excitación se suma a lo que la línea conserva (re-pulsar no
 * produce clic) al empezar, después del escalonado. */
static void string_start(ss_synth_t *s, ss_synth_voice_t *v)
{
    int16_t *line = v->kind == K_BASSSTR ? s->bass : s->strings[v->line];
    uint32_t i;
    float prev = 0.0f;
    for (i = 0; i < v->len; ++i) {
        float w = noise(s), x;
        prev = v->bright * w + (1.0f - v->bright) * prev;
        x = (float)line[i] * (0.25f / 32767.0f) + prev * v->amp;
        if (x > 1.0f) x = 1.0f;
        if (x < -1.0f) x = -1.0f;
        line[i] = (int16_t)(x * 32767.0f);
    }
    v->pos = 0u;
}

static void start_string(ss_synth_t *s, uint64_t id, uint8_t kind, uint8_t line, int midi, float amp,
                         float bright, float damp24, uint32_t delay)
{
    ss_synth_voice_t *v = alloc(s);
    const uint32_t cap = kind == K_BASSSTR ? SS_SYNTH_BASS_LEN : SS_SYNTH_STRING_LEN;
    uint32_t len = (uint32_t)(s->sample_rate / midi_hz(midi) + 0.5f);
    if (len < 2u) len = 2u;
    while (len > cap) len /= 2u; /* Una octava arriba si no entra. */
    v->note_id = id;
    v->kind = kind;
    v->line = line;
    v->len = (uint16_t)len;
    v->amp = amp;
    v->bright = bright;
    /* La pérdida por muestra de la v24 kHz, escalada a la frecuencia real. */
    v->damp = 1.0f - (1.0f - damp24) * 24000.0f / s->sample_rate;
    v->delay = delay;
    if (delay == 0u) string_start(s, v);
}

static void start_osc(ss_synth_t *s, uint64_t id, uint8_t param, int midi, float amp, uint32_t delay)
{
    ss_synth_voice_t *v = alloc(s);
    const float hz = midi_hz(midi), sr = s->sample_rate;
    v->note_id = id;
    v->kind = K_OSC;
    v->param = param;
    v->amp = amp;
    v->delay = delay;
    v->inc = hz / sr;
    v->env = 0.0f;
    v->vib_inc = 5.5f / sr;
    switch (param) {
    case O_SAW_LP:     /* Teclado: ataque 8 ms, caída 0,5 s. */
        v->tone = 0.008f * sr; v->env_mul = decay(s, 0.5f); v->bright = 0.25f; break;
    case O_VIOLIN:     /* Ataque de arco 60 ms, vibrato tardío. */
        v->tone = 0.06f * sr; v->env_mul = decay(s, 2.5f); v->bright = 0.18f; v->rel_mul = decay(s, 0.06f); break;
    case O_QUENA:
        v->tone = 0.05f * sr; v->env_mul = decay(s, 3.0f); v->bright = 0.5f; v->vib_inc = 5.0f / sr;
        v->rel_mul = decay(s, 0.06f); break;
    case O_ACCORDION:  /* Dos lengüetas desafinadas. */
        v->tone = 0.03f * sr; v->env_mul = decay(s, 4.0f); v->bright = 0.3f; v->inc2 = v->inc * 1.0035f;
        v->inc *= 0.9965f; v->rel_mul = decay(s, 0.05f); break;
    case O_SQUARE:
        v->tone = 0.01f * sr; v->env_mul = decay(s, 2.0f); v->bright = 0.35f; v->rel_mul = decay(s, 0.06f); break;
    case O_BASS:       /* Bajo sinte: sierra filtrada y saturada, caída 0,6 s. */
    default:
        v->tone = 0.005f * sr; v->env_mul = decay(s, 0.6f); v->bright = 0.12f; break;
    }
    if (v->tone < 1.0f) v->tone = 1.0f;
}

static void start_drum(ss_synth_t *s, uint64_t id, uint8_t param, float amp)
{
    ss_synth_voice_t *v;
    kill_kind(s, K_DRUM, param, 1); /* El mismo golpe corta su resonancia anterior. */
    v = alloc(s);
    const float sr = s->sample_rate;
    v->note_id = id;
    v->kind = K_DRUM;
    v->param = param;
    v->amp = amp;
    switch (param) {
    case D_LEG_PARCHE: /* 82 Hz con caída de afinación, saturado, maza de fieltro. */
        v->f_end = 82.0f; v->f_drop = 70.0f; v->drop_mul = decay(s, 0.025f); v->env_mul = decay(s, 0.22f);
        v->noise_amp = 1.2f; v->noise_mul = decay(s, 0.012f); v->bright = 0.25f; v->tone = 1.8f; break;
    case D_LEG_ARO:    /* Madera: dos parciales agudos y ruido corto. */
        v->f_end = 1650.0f; v->inc2 = 930.0f / sr; v->env_mul = decay(s, 0.018f);
        v->noise_amp = 0.5f; v->noise_mul = decay(s, 0.004f); v->bright = 0.9f; break;
    case D_LEG_CAJA:
        v->f_end = 220.0f; v->env_mul = decay(s, 0.08f); v->noise_amp = 0.8f; v->noise_mul = decay(s, 0.15f);
        v->bright = 0.6f; break;
    case D_EL_KICK:    /* Tipo 808. */
        v->f_end = 55.0f; v->f_drop = 110.0f; v->drop_mul = decay(s, 0.03f); v->env_mul = decay(s, 0.35f);
        v->noise_amp = 0.5f; v->noise_mul = decay(s, 0.003f); v->bright = 1.0f; v->tone = 2.2f; break;
    case D_EL_CLAP:    /* Ruido en banda media, ráfagas. */
        v->f_end = 0.0f; v->env_mul = decay(s, 0.05f); v->noise_amp = 1.0f; v->noise_mul = decay(s, 0.05f);
        v->bright = 0.5f; break;
    case D_EL_SNARE:
        v->f_end = 190.0f; v->env_mul = decay(s, 0.05f); v->noise_amp = 0.7f; v->noise_mul = decay(s, 0.12f);
        v->bright = 0.8f; break;
    case D_CJ_BASS:    /* Cajón, centro. */
        v->f_end = 95.0f; v->f_drop = 40.0f; v->drop_mul = decay(s, 0.02f); v->env_mul = decay(s, 0.12f);
        v->noise_amp = 1.0f; v->noise_mul = decay(s, 0.01f); v->bright = 0.2f; v->tone = 1.5f; break;
    case D_CJ_SLAP:
    case D_CJ_SNARE:
    default:           /* Cajón, borde con bordona. */
        v->f_end = param == D_CJ_SLAP ? 420.0f : 330.0f; v->env_mul = decay(s, 0.025f);
        v->noise_amp = param == D_CJ_SLAP ? 0.8f : 1.0f;
        v->noise_mul = decay(s, param == D_CJ_SLAP ? 0.03f : 0.06f); v->bright = 0.9f; break;
    }
    v->inc = (v->f_end + v->f_drop) / sr;
}

static void start_click(ss_synth_t *s, uint64_t id, int teclado, float amp)
{
    ss_synth_voice_t *v = alloc(s);
    v->note_id = id;
    v->kind = K_CLICK;
    v->amp = amp;
    v->param = (uint8_t)teclado;
    v->env_mul = decay(s, teclado ? 0.01f : 0.008f);
    v->noise_amp = 1.0f;
    v->noise_mul = decay(s, 0.006f);
    v->inc = (teclado ? 1200.0f : 700.0f) / s->sample_rate;
    v->bright = teclado ? 0.95f : 0.45f;
}

int ss_synth_note_on(ss_synth_t *s, uint64_t note_id, uint8_t role, uint8_t sound,
                     uint8_t pitch_midi, uint8_t velocity, ss_music_chord_t chord)
{
    const float vel = (float)velocity * (1.0f / 127.0f);
    const float ms = s ? s->sample_rate * 0.001f : 0.0f;
    if (!s || note_id == 0u || velocity == 0u) return -1;
    switch (role) {
    case SS_MUSIC_ROLE_STRUM_DOWN:
    case SS_MUSIC_ROLE_STRUM_UP: {
        const int down = role == SS_MUSIC_ROLE_STRUM_DOWN;
        int notes[5], n = voicing(chord, notes), k;
        if (n == 0) return -1;
        if (sound == SS_SOUND_TECLADO) {
            kill_kind(s, K_OSC, O_SAW_LP, 1);
            for (k = 0; k < n; ++k)
                start_osc(s, note_id, O_SAW_LP, notes[k] + 12, vel * (down ? 0.13f : 0.10f), (uint32_t)(k * 2.0f * ms));
            return 0;
        }
        kill_kind(s, K_STRING, 0u, 0); /* El rasguido nuevo apaga el anterior. */
        for (k = 0; k < n; ++k) {
            const int order = down ? k : n - 1 - k;
            const int charango = sound == SS_SOUND_CHARANGO;
            const int note = charango && notes[k] + 12 <= 81 ? notes[k] + 12 : notes[k];
            const float step = charango ? 4.0f : (down ? 7.0f : 5.0f);
            const float a = (down ? 1.0f : 0.7f) * (k == 0 && !down ? 0.4f : 1.0f) * vel * 0.55f;
            start_string(s, note_id, K_STRING, (uint8_t)k, note, a, charango ? 0.85f : (down ? 0.55f : 0.75f),
                         charango ? 0.993f : 0.9965f, (uint32_t)((float)order * step * ms));
        }
        return 0;
    }
    case SS_MUSIC_ROLE_CHASQUIDO:
        start_click(s, note_id, sound == SS_SOUND_TECLADO, vel * 0.6f);
        return 0;
    case SS_MUSIC_ROLE_BASS:
        if (sound == SS_SOUND_BAJO_SINTE) {
            start_osc(s, note_id, O_BASS, pitch_midi, vel * 0.55f, 0u);
        } else {
            kill_kind(s, K_BASSSTR, 0u, 0); /* Un solo bordón. */
            start_string(s, note_id, K_BASSSTR, 0u, pitch_midi, vel * 0.9f,
                         sound == SS_SOUND_BAJO_ELECTRICO ? 0.2f : 0.35f,
                         sound == SS_SOUND_BAJO_ELECTRICO ? 0.9992f : 0.9985f, 0u);
        }
        return 0;
    case SS_MUSIC_ROLE_PARCHE:
    case SS_MUSIC_ROLE_ARO:
    case SS_MUSIC_ROLE_CAJA: {
        const int r = role == SS_MUSIC_ROLE_PARCHE ? 0 : role == SS_MUSIC_ROLE_ARO ? 1 : 2;
        const int base = sound == SS_SOUND_KIT_ELECTRONICO ? D_EL_KICK : sound == SS_SOUND_KIT_CAJON ? D_CJ_BASS
                                                                                                        : D_LEG_PARCHE;
        start_drum(s, note_id, (uint8_t)(base + r), vel * (r == 0 ? 0.42f : r == 1 ? 0.3f : 0.35f));
        return 0;
    }
    case SS_MUSIC_ROLE_LEAD: {
        const uint8_t p = sound == SS_SOUND_QUENA ? O_QUENA : sound == SS_SOUND_ACORDEON ? O_ACCORDION
                        : sound == SS_SOUND_SINTE ? O_SQUARE : O_VIOLIN;
        start_osc(s, note_id, p, pitch_midi, vel * 0.32f, 0u);
        return 0;
    }
    default:
        return -1;
    }
}

void ss_synth_note_off(ss_synth_t *s, uint64_t note_id)
{
    uint32_t i;
    if (!s || note_id == 0u) return;
    for (i = 0; i < SS_SYNTH_VOICES; ++i)
        if (s->voices[i].kind != K_FREE && s->voices[i].note_id == note_id) s->voices[i].released = 1u;
}

void ss_synth_all_off(ss_synth_t *s)
{
    uint32_t i;
    if (!s) return;
    for (i = 0; i < SS_SYNTH_VOICES; ++i) s->voices[i].kind = K_FREE;
}

uint32_t ss_synth_active(const ss_synth_t *s)
{
    uint32_t i, n = 0u;
    if (!s) return 0u;
    for (i = 0; i < SS_SYNTH_VOICES; ++i) n += s->voices[i].kind != K_FREE;
    return n;
}

static float render_string(ss_synth_t *s, ss_synth_voice_t *v)
{
    int16_t *line = v->kind == K_BASSSTR ? s->bass : s->strings[v->line];
    const uint16_t a = v->pos, b = (uint16_t)(v->pos + 1u >= v->len ? 0u : v->pos + 1u);
    const float out = (float)line[a] * (1.0f / 32767.0f);
    const float nx = (out + (float)line[b] * (1.0f / 32767.0f)) * 0.5f * v->damp;
    line[a] = (int16_t)(nx * 32767.0f);
    v->pos = b;
    return out;
}

static float render_osc(ss_synth_voice_t *v)
{
    float x, vib = 1.0f;
    if (v->param == O_VIOLIN || v->param == O_QUENA) {
        /* Rampa del vibrato: nada hasta 0,25 s, completo a 0,5 s. */
        const float depth = v->age < 0.25f ? 0.0f : v->age < 0.5f ? (v->age - 0.25f) * 4.0f : 1.0f;
        vib = 1.0f + (v->param == O_VIOLIN ? 0.0035f : 0.004f) * depth * fsin(v->vib_phase);
        v->vib_phase = wrap01(v->vib_phase + v->vib_inc);
    }
    {
        const float dt = v->inc * vib;
        switch (v->param) {
        case O_QUENA:
            x = fsin(v->phase) * 0.85f + 0.15f * fsin(wrap01(v->phase * 2.0f));
            break;
        case O_SQUARE:
            x = (v->phase < 0.5f ? 1.0f : -1.0f) + blep(v->phase, dt) - blep(wrap01(v->phase + 0.5f), dt);
            x *= 0.6f;
            break;
        case O_ACCORDION:
            x = (2.0f * v->phase - 1.0f - blep(v->phase, dt)) +
                (2.0f * v->phase2 - 1.0f - blep(v->phase2, v->inc2));
            x *= 0.5f;
            v->phase2 = wrap01(v->phase2 + v->inc2);
            break;
        default:
            x = 2.0f * v->phase - 1.0f - blep(v->phase, dt);
            break;
        }
        v->phase = wrap01(v->phase + dt);
    }
    v->lp += v->bright * (x - v->lp); /* Paso bajo de un polo. */
    return v->param == O_BASS ? soft(2.0f * v->lp) : v->lp;
}

/* Ruido filtrado: brillo > 0,7 da paso alto (n - paso bajo lento); si no,
 * paso bajo con ese coeficiente. */
static float filtered_noise(ss_synth_t *s, ss_synth_voice_t *v)
{
    const float n = noise(s);
    const int hp = v->bright > 0.7f;
    v->lp += (hp ? 1.0f - v->bright : v->bright) * (n - v->lp);
    return hp ? n - v->lp : v->lp;
}

static float render_drum(ss_synth_t *s, ss_synth_voice_t *v)
{
    float body = 0.0f, n;
    if (v->param == D_EL_CLAP) { /* Banda media en tres ráfagas de 11 ms. */
        const float t = v->age * 1000.0f;
        const float burst = t < 33.0f ? 1.0f - (t - 11.0f * (float)(int)(t / 11.0f)) / 11.0f : 0.0f;
        const float w = noise(s);
        v->lp += 0.5f * (w - v->lp);
        v->phase2 += 0.12f * (v->lp - v->phase2);
        return (v->lp - v->phase2) * 2.0f * (burst + 0.6f * v->env);
    }
    n = filtered_noise(s, v);
    if (v->f_end > 0.0f) {
        const float hz = v->f_end + v->f_drop;
        v->f_drop *= v->drop_mul;
        v->phase = wrap01(v->phase + hz / s->sample_rate);
        body = fsin(v->phase);
        if (v->inc2 > 0.0f) { /* Segundo parcial (aro). */
            v->phase2 = wrap01(v->phase2 + v->inc2);
            body = 0.6f * body + 0.4f * fsin(v->phase2);
        }
        if (v->tone > 0.0f) body = soft(v->tone * body) * 1.4f;
    }
    return body * v->env + n * v->noise_amp;
}

void ss_synth_render(ss_synth_t *s, float *out, uint32_t frames)
{
    uint32_t i, f;
    if (!s || !out) return;
    for (i = 0; i < SS_SYNTH_VOICES; ++i) {
        ss_synth_voice_t *v = &s->voices[i];
        if (v->kind == K_FREE) continue;
        for (f = 0; f < frames; ++f) {
            float x = 0.0f;
            if (v->delay > 0u) {
                if (--v->delay == 0u && (v->kind == K_STRING || v->kind == K_BASSSTR)) string_start(s, v);
                continue;
            }
            switch (v->kind) {
            case K_STRING:
            case K_BASSSTR:
                x = render_string(s, v) * v->env;
                if (v->released) v->env *= v->rel_mul;
                v->age += 1.0f / s->sample_rate;
                if (v->env < SILENT || v->age > 6.0f) v->kind = K_FREE;
                break;
            case K_OSC:
                x = render_osc(v) * v->env * v->amp;
                /* Ataque lineal hasta 1, después caída; el apagado acelera. */
                if (v->released) {
                    v->env *= v->rel_mul;
                } else if (v->tone > 0.0f) {
                    v->env += 1.0f / v->tone;
                    if (v->env >= 1.0f) { v->env = 1.0f; v->tone = 0.0f; }
                } else {
                    v->env *= v->env_mul;
                }
                v->age += 1.0f / s->sample_rate;
                if ((v->released || v->tone == 0.0f) && v->env < SILENT) v->kind = K_FREE;
                break;
            case K_DRUM:
                x = render_drum(s, v) * v->amp;
                v->env *= v->env_mul;
                v->noise_amp *= v->noise_mul;
                v->age += 1.0f / s->sample_rate;
                if (v->env < SILENT && v->noise_amp < SILENT) v->kind = K_FREE;
                break;
            case K_CLICK: {
                const float n = filtered_noise(s, v);
                v->phase = wrap01(v->phase + v->inc);
                x = (n * v->noise_amp + 0.5f * fsin(v->phase) * v->env) * v->amp;
                v->env *= v->env_mul;
                v->noise_amp *= v->noise_mul;
                if (v->env < SILENT && v->noise_amp < SILENT) v->kind = K_FREE;
                break;
            }
            default:
                break;
            }
            out[f] += x;
            if (v->kind == K_FREE) break;
        }
    }
}
