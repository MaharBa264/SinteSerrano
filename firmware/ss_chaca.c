/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_chaca.h"
#include "ss_mem.h"

/* Frecuencias en mHz de seis cuerdas por voicing: Am, G, F, E. La afinación
 * del modelo KS es aproximada (periodos enteros), no afinador de muestras. */
static const uint32_t chord_hz[4][SS_CHACA_STRINGS] = {
    {164814u,220000u,261626u,329628u,440000u,523251u},
    {146832u,195998u,246942u,293665u,391995u,493883u},
    {130813u,174614u,220000u,261626u,349228u,440000u},
    {123471u,164814u,207652u,246942u,329628u,415305u}
};

static uint32_t random32(uint32_t *state)
{
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static int32_t noise16(uint32_t *state)
{
    return (int32_t)(random32(state) >> 16) - 32768;
}

static int32_t limited(int32_t x)
{
    if (x > SS_CHACA_LIMIT) return SS_CHACA_LIMIT;
    if (x < -SS_CHACA_LIMIT) return -SS_CHACA_LIMIT;
    return x;
}

/* Aproximación parabólica impar, fase32 y salida Q15. Todos los productos
 * con signo caben en int32 (tri entre0 y32768). No hay lookup/libm. */
static int32_t sine32(uint32_t phase)
{
    uint32_t p = phase >> 16;
    uint32_t half = p & 32767u;
    int32_t tri = (int32_t)(half < 16384u ? half : 32768u - half) * 2;
    int32_t y = tri * (65536 - tri) / 32768;
    return (p & 32768u) ? -y : y;
}

static int32_t decay(int32_t env, uint32_t coefficient)
{
    if (env <= 0) return 0;
    return env - (int32_t)(((uint32_t)env * coefficient + 32767u) / 32768u);
}

void ss_chaca_tempo(ss_chaca_t *s, uint32_t bpm)
{
    if (s == 0) return;
    s->tempo_bpm = bpm < 60u ? 60u : bpm > 180u ? 180u : bpm;
}

void ss_chaca_init(ss_chaca_t *s, uint32_t rate, uint32_t seed)
{
    if (s == 0) return;
    ss_mem_set(s, 0, sizeof *s);
    if (rate < 8000u || rate > 192000u) return;
    s->rate = rate;
    s->synth_rate = rate < 48000u ? rate : 48000u;
    s->music_rng = seed ? seed : UINT32_C(0x6D2B79F5);
    s->guitar_rng = s->music_rng ^ UINT32_C(0xA5A5F00D);
    s->drum_rng = s->music_rng ^ UINT32_C(0xB5297A4D);
    if (!s->guitar_rng) s->guitar_rng = 1u;
    if (!s->drum_rng) s->drum_rng = 1u;
    s->body_step = (55u * 65536u / rate) * 65536u;
    s->sweep_step = (70u * 65536u / rate) * 65536u;
    s->rim_step = (1350u * 65536u / rate) * 65536u;
    s->body_decay = (327680u + rate - 1u) / rate;
    s->noise_decay = (3276800u + rate - 1u) / rate;
    s->pitch_decay = (1310720u + rate - 1u) / rate;
    s->rim_decay = (1638400u + rate - 1u) / rate;
    s->step = 11u;
    s->bar = 15u;
    ss_chaca_tempo(s, 120u);
    s->clock_phase = rate * 60u - 2u * s->tempo_bpm;
    for (unsigned i = 0; i < SS_CHACA_STRINGS; ++i) {
        s->strings[i].length = 2u;
        s->strings[i].damping = 32720u;
    }
}

static void strum(ss_chaca_t *s, unsigned up, uint32_t velocity)
{
    for (unsigned i = 0; i < SS_CHACA_STRINGS; ++i) {
        ss_chaca_string_t *v = &s->strings[i];
        uint32_t hz = chord_hz[s->chord][i];
        uint32_t length = (s->synth_rate * 1000u + hz / 2u) / hz;
        unsigned order = up ? SS_CHACA_STRINGS - 1u - i : i;
        if (length < 2u) length = 2u;
        if (length > SS_CHACA_DELAY) length = SS_CHACA_DELAY;
        v->next_length = (uint16_t)length;
        v->pending = order * s->synth_rate / (up ? 250u : 180u);
        v->strength = (uint16_t)(velocity * (up ? 64u : 80u));
        v->queued = 1u;
    }
}

static void eighth(ss_chaca_t *s)
{
    static const uint8_t progression[8] = {0u,1u,2u,3u,0u,2u,1u,3u};
    static const uint8_t guitar_velocity[6] = {100u,70u,66u,112u,74u,66u};
    static const uint8_t drum_velocity[12] = {112u,56u,60u,100u,56u,60u,108u,56u,96u,60u,96u,56u};
    uint32_t r, velocity;
    unsigned cell, patch;
    if (++s->step == 12u) s->step = 0u;
    cell = s->step < 6u ? s->step : s->step - 6u;
    if (cell == 0u) {
        s->bar = (uint8_t)((s->bar + 1u) & 15u);
        s->chord = progression[s->bar >> 1];
        s->variation = (uint8_t)(random32(&s->music_rng) >> 24);
    }
    r = random32(&s->music_rng);
    /* Parche 0/3 en primer compás; 0/2/4 en segundo. El aro completa las
     * corcheas débiles, con omisiones sembradas: no se mueve el reloj. */
    patch = s->step == 0u || s->step == 3u || s->step == 6u ||
            s->step == 8u || s->step == 10u;
    velocity = drum_velocity[s->step] - 4u + (r & 7u);
    if (s->bar < 4u || s->bar == 12u || s->bar == 13u) velocity = velocity * 3u / 4u;
    if (patch) {
        s->body_env = (int32_t)(velocity * 250u);
        s->body_noise_env = (int32_t)(velocity * 120u);
        s->pitch_env = 32767;
        s->body_phase = 0u;
    } else if ((r & 0x30u) != 0u || s->bar >= 14u) {
        s->rim_env = (int32_t)(velocity * 250u);
        s->rim_phase = 0u;
    }
    velocity = guitar_velocity[cell] - 4u + ((r >> 8) & 7u);
    if (s->bar < 4u) velocity = velocity * 4u / 5u;
    if (cell == 3u) {
        for (unsigned i = 0; i < SS_CHACA_STRINGS; ++i) s->strings[i].damping = 28500u;
        s->scratch_env = (int32_t)(velocity * 150u);
    } else if ((s->bar != 12u && s->bar != 13u) || cell == 0u || cell == 4u) {
        /* Las omisiones sólo afectan un upstroke débil; los apoyos siguen. */
        if (cell != 5u || (s->variation & 3u) != 0u)
            strum(s, cell == 2u || cell == 5u, velocity);
    }
}

static int32_t guitar_tick(ss_chaca_t *s)
{
    int32_t sum = 0;
    for (unsigned i = 0; i < SS_CHACA_STRINGS; ++i) {
        ss_chaca_string_t *v = &s->strings[i];
        if (v->queued) {
            if (v->pending) --v->pending;
            else {
                v->queued = 0u;
                v->length = v->next_length;
                v->position = 0u;
                v->exciting = v->length;
                v->damping = (uint16_t)(32700u + 8u * i);
            }
        }
        if (v->exciting) {
            /* Excitación incremental: una celda/frame, nunca un fill del
             * delay entero dentro de un único frame de audio. */
            v->line[v->position] = (int16_t)(noise16(&s->guitar_rng) * v->strength / 32768);
            if (++v->position == v->length) v->position = 0u;
            --v->exciting;
        } else {
            uint32_t next = v->position + 1u;
            int32_t x = v->line[v->position];
            if (next == v->length) next = 0u;
            v->line[v->position] = (int16_t)(((x + v->line[next]) / 2) * v->damping / 32768);
            v->position = (uint16_t)next;
            sum += x;
        }
    }
    if (s->scratch_env > 0) {
        sum += noise16(&s->guitar_rng) * s->scratch_env / 32768;
        s->scratch_env -= (s->scratch_env + 127) / 128;
    }
    /* Quitar DC del ruido finito de excitación, antes de la ganancia. */
    s->guitar_dc += (sum - s->guitar_dc) / 512;
    return limited((sum - s->guitar_dc) * 16);
}

void ss_chaca_frame(ss_chaca_t *s, int32_t *bombo, int32_t *guitar)
{
    int32_t drum = 0;
    if (bombo) *bombo = 0;
    if (guitar) *guitar = 0;
    if (s == 0 || s->rate == 0u) return;
    /* Corcheas: bpm negras/min * 2 / 60. Umbral fijo: tempo no reinicia fase. */
    s->clock_phase += 2u * s->tempo_bpm;
    if (s->clock_phase >= s->rate * 60u) {
        s->clock_phase -= s->rate * 60u;
        eighth(s);
    }
    if (s->body_env > 0) {
        uint32_t sweep = (s->sweep_step / 32768u) * (uint32_t)s->pitch_env;
        s->body_phase += s->body_step + sweep;
        drum = sine32(s->body_phase) * s->body_env / 32768 * 24;
        drum += noise16(&s->drum_rng) * s->body_noise_env / 32768 * 6;
        s->body_env = decay(s->body_env, s->body_decay);
        s->body_noise_env = decay(s->body_noise_env, s->noise_decay);
        s->pitch_env = decay(s->pitch_env, s->pitch_decay);
    }
    if (s->rim_env > 0) {
        int32_t rim;
        s->rim_phase += s->rim_step;
        rim = sine32(s->rim_phase) / 2 + noise16(&s->drum_rng) / 2;
        drum += rim * s->rim_env / 32768 * 18;
        s->rim_env = decay(s->rim_env, s->rim_decay);
    }
    s->guitar_phase += s->synth_rate;
    if (s->guitar_phase >= s->rate) {
        s->guitar_phase -= s->rate;
        s->guitar_hold = guitar_tick(s);
    }
    if (bombo) *bombo = limited(drum);
    if (guitar) *guitar = s->guitar_hold;
}
