/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_SYNTH_H
#define SS_SYNTH_H

/* Sintetizador en tiempo real para el FM-1, versión 1. Realiza los sonidos
 * del catálogo ss_sound_bank sin muestras grandes: cuerdas Karplus-Strong
 * (guitarra, charango, bordón, bajo eléctrico), osciladores con polyBLEP
 * (teclado, violín, acordeón, sinte, bajo sinte, quena) y percusión
 * sintetizada (bombo legüero, electrónico, cajón).
 *
 * Restricciones del firmware: float de precisión simple, sin libm, sin heap
 * ni IO; memoria fija dentro de ss_synth_t (líneas de retardo int16). Un
 * dueño: note_on/off y render se llaman desde el mismo contexto (en el
 * FM-1, la interrupción de audio). La afinación de las cuerdas usa retardo
 * entero (error de hasta ~17 cents en las cuerdas más agudas). */

#include <stdint.h>

#include "ss_music_harmony.h"
#include "ss_music_profile.h"

#define SS_SYNTH_VERSION 1u
#define SS_SYNTH_VOICES 16u
#define SS_SYNTH_STRINGS 5u        /* Líneas para rasguido (cinco cuerdas). */
#define SS_SYNTH_STRING_LEN 384u   /* Mínimo ~115 Hz a 44,1 kHz (Si2 = 123 Hz). */
#define SS_SYNTH_BASS_LEN 800u     /* Mínimo ~55 Hz a 44,1 kHz (nota más grave: 58 Hz). */

typedef struct {
    uint64_t note_id;   /* 0 = libre. */
    uint32_t delay;     /* Frames hasta empezar (escalonado del rasguido). */
    uint8_t kind;
    uint8_t line;       /* Línea de retardo (cuerdas). */
    uint8_t released;
    uint8_t param;      /* Variante de timbre. */
    uint16_t len, pos;  /* Cuerdas. */
    float amp, env, env_mul, rel_mul, damp, bright, lp;
    float phase, phase2, inc, inc2, vib_phase, vib_inc, age;
    float f_end, f_drop, drop_mul, noise_amp, noise_mul, tone;
} ss_synth_voice_t;

typedef struct {
    float sample_rate;
    uint32_t noise;
    uint64_t started;
    ss_synth_voice_t voices[SS_SYNTH_VOICES];
    uint64_t voice_start[SS_SYNTH_VOICES];
    int16_t strings[SS_SYNTH_STRINGS][SS_SYNTH_STRING_LEN];
    int16_t bass[SS_SYNTH_BASS_LEN];
    uint8_t next_string;
    uint32_t steals;
} ss_synth_t;

/* sample_rate: 8000..96000. */
int ss_synth_init(ss_synth_t *s, uint32_t sample_rate);

/* Una nota lógica. sound: ID de ss_sound_bank para la capa del evento;
 * chord: acorde del compás (rasguido). Devuelve 0 si la tomó. Un rasguido
 * de guitarra o charango corta las cuerdas del rasguido anterior. */
int ss_synth_note_on(ss_synth_t *s, uint64_t note_id, uint8_t role, uint8_t sound,
                     uint8_t pitch_midi, uint8_t velocity, ss_music_chord_t chord);
void ss_synth_note_off(ss_synth_t *s, uint64_t note_id);
void ss_synth_all_off(ss_synth_t *s);

/* Suma frames muestras mono (unidad ~1.0) en out. */
void ss_synth_render(ss_synth_t *s, float *out, uint32_t frames);

/* Voces activas (diagnóstico). */
uint32_t ss_synth_active(const ss_synth_t *s);

#endif
