/* SPDX-License-Identifier: GPL-3.0-only */
/* Adaptador DEV de SinteSerrano sobre NACHTFAHRT (fm1, versión 1).
 *
 * Se enlaza con --wrap=en_render --wrap=en_play (tools/firmware_adapter.py) sin
 * tocar archivos versionados del upstream:
 * - __wrap_en_render: la interrupción de audio de NACHTFAHRT (main_fm1.c,
 *   render_block, 256 frames a 44,1 kHz) llama a nuestro motor en lugar de
 *   en_render. El motor original no corre; su CPU queda libre.
 * - __wrap_en_play: PLAY y STOP de la interfaz arrancan y paran SinteSerrano.
 *   Como la cola de comandos de amb.c ya no se drena, el estado en_playing
 *   que la interfaz muestra lo actualiza este adaptador.
 * Controles (lectura en cada bloque de los parámetros que la UI escribe):
 * - pieza de NACHTFAHRT -> ritmo: 1 Zamba, 2 Chacarera, 3 Gato, 4 Chamamé,
 *   5 Libre, y se repite (pieza % 5);
 * - Chord voice -> rasguido, Bass voice -> bajo, Drums kit -> percusión,
 *   Pings voice -> lead, cada uno recorriendo los sonidos de su capa.
 * Cada PLAY empieza la pieza desde el compás 1 con otra semilla. El estado
 * del motor vive en la sección .pool (RAM grande de NACHTFAHRT). */
#include <stdint.h>

#include "app/app.h"
#include "ss_engine.h"

void __real_en_play(int on);
void __real_en_render(int32_t *out, uint32_t n, uint32_t gain_q12);

static ss_engine_t engine __attribute__((section(".pool")));
static volatile uint8_t play_req;      /* Escribe la UI; lee la interrupción. */
static uint8_t running, cur_profile, cur_sound[SS_SOUND_LAYERS];
static uint32_t seed_counter;

void __wrap_en_play(int on)
{
    play_req = (uint8_t)(on != 0);
    en_playing = (uint8_t)(on != 0);   /* La UI muestra el estado real. */
    __real_en_play(on);                /* Cola de amb.c: se llena y descarta, inocuo. */
}

static uint8_t sound_from(uint8_t layer, int16_t value)
{
    ss_sound_info_t si;
    const uint32_t n = (uint32_t)ss_sound_count(layer);
    if (n == 0u) return 0u;
    if (ss_sound_at(layer, (uint32_t)(value < 0 ? -value : value) % n, &si) != SS_AUDIO_OK) return 0u;
    return si.id;
}

static void read_controls(uint8_t *profile, uint8_t sounds[SS_SOUND_LAYERS])
{
    uint8_t l;
    *profile = (uint8_t)(1u + (uint32_t)proj.piece % 5u);
    for (l = 0u; l < SS_SOUND_LAYERS; ++l) sounds[l] = 0u;
    sounds[1] = sound_from(1u, proj.par[P_CVOICE]);
    sounds[2] = sound_from(2u, proj.par[P_LVOICE]);
    sounds[3] = sound_from(3u, proj.par[P_S2VOICE]);
    sounds[4] = sound_from(4u, proj.par[P_SVOICE]);
}

void __wrap_en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    uint8_t profile, sounds[SS_SOUND_LAYERS], l;
    uint32_t i;
    read_controls(&profile, sounds);
    if (play_req && (!running || profile != cur_profile)) {
        ss_sound_assignment_t a;
        ss_sound_assignment_default(&a);
        for (l = 1u; l < 5u; ++l)
            if (sounds[l]) (void)ss_sound_assign(&a, l, sounds[l]);
        running = ss_engine_init(&engine, (ss_music_profile_id_t)profile, ++seed_counter, &a, 44100u) == 0;
        cur_profile = profile;
        for (l = 0u; l < SS_SOUND_LAYERS; ++l) cur_sound[l] = a.id[l];
    }
    if (!play_req && running) {
        ss_engine_silence(&engine);
        running = 0u;
    }
    if (!running) {
        for (i = 0u; i < 2u * n; ++i) out[i] = 0;
        return;
    }
    for (l = 1u; l < 5u; ++l)
        if (sounds[l] && sounds[l] != cur_sound[l] && ss_engine_set_sound(&engine, l, sounds[l]) == 0)
            cur_sound[l] = sounds[l];
    ss_engine_render(&engine, out, n, (float)gain_q12 * (1.0f / 4096.0f));
}
