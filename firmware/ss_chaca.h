/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_CHACA_H
#define SS_CHACA_H

#include <stdint.h>

#define SS_CHACA_LIMIT 1200000
#define SS_CHACA_STRINGS 6u
#define SS_CHACA_DELAY 512u

typedef struct {
    int16_t line[SS_CHACA_DELAY];
    uint32_t pending;
    uint16_t length, next_length, position, exciting;
    uint16_t strength, damping;
    uint8_t queued;
} ss_chaca_string_t;

/* Un dueño, estado provisto por el llamador. Prototipo musical DEV: seis
 * cuerdas sintetizadas, parche y aro; no muestra externa ni efecto global.
 * El patrón deriva de chacarera_strum/drum de ss_music_profile v3, con
 * cruce 6/8 | 3/4, forma de 16 compases y acordes Am/G/F/E. Pendiente de
 * escucha humana: no constituye un patrón folklórico aprobado. */
typedef struct {
    ss_chaca_string_t strings[SS_CHACA_STRINGS];
    uint32_t rate, synth_rate, tempo_bpm, clock_phase, guitar_phase;
    uint32_t music_rng, guitar_rng, drum_rng;
    uint32_t body_phase, body_step, sweep_step, rim_phase, rim_step;
    uint32_t body_decay, noise_decay, pitch_decay, rim_decay;
    int32_t body_env, pitch_env, body_noise_env, rim_env;
    int32_t scratch_env, guitar_dc, guitar_hold;
    uint8_t step, bar, chord, variation;
} ss_chaca_t;

/* rate 8000..192000 Hz; inválido deja salida silenciosa. Semilla0 tiene
 * sustituto fijo. Sin heap, libc, libm, double ni operaciones de división64.
 * La guitarra actualiza sus líneas como máximo a 48 kHz; a tasas mayores
 * mantiene el último valor (prototipo, sin promesa de antialias). */
void ss_chaca_init(ss_chaca_t *s, uint32_t rate, uint32_t seed);

/* Negra/min, clamp60..180, sin reiniciar reloj, compás ni voces. */
void ss_chaca_tempo(ss_chaca_t *s, uint32_t bpm);

/* Avanza exactamente UN frame de salida. Canales mono separados, limitados
 * a +/-1200000. out NULL permite avanzar una capa silenciada; no mezclar
 * los dos punteros entre sí ni con el estado. Estado NULL produce ceros. */
void ss_chaca_frame(ss_chaca_t *s, int32_t *bombo, int32_t *guitar);

#endif
