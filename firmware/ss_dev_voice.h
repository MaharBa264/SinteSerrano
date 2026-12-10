/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_DEV_VOICE_H
#define SS_DEV_VOICE_H

#include <stdint.h>
#include "sample_voice.h"
#include "ss_bridge.h"
#include "ss_dev_sample_link.h"

#define SS_DEV_VOICE_CHUNK_FRAMES 64u
#define SS_DEV_VOICE_MAX_FRAMES 4096u
#define SS_DEV_VOICE_GAIN_ONE 4096u
#define SS_DEV_VOICE_BUS_LIMIT 2075000

typedef enum {
    SS_DEV_VOICE_OK=0, SS_DEV_VOICE_IGNORED, SS_DEV_VOICE_STALE,
    SS_DEV_VOICE_STOLEN, SS_DEV_VOICE_BUSY, SS_DEV_VOICE_INVALID,
    SS_DEV_VOICE_RANGE, SS_DEV_VOICE_AUDIO_ERROR
} ss_dev_voice_result_t;

/* Helper de un dueño para DEV. No seis capas ni mezclador de producción.
 * Sólo lead4; fixture propio PCM128 frames hasta recibir una selección RAM.
 * Fase Q32.32 y float simple heredados de sample_voice, sin runtime doble. */
typedef struct ss_dev_voice {
    ss_sample_voice_t voice;
    ss_dev_sample_desc_t sample;
    uint32_t sample_token;
    uint32_t active_bank_mask;
    uint32_t sample_rate_hz;
    uint32_t epoch;
    uint64_t note_id;
    uint8_t layer_id;
    ss_bridge_origin_t origin;
    uint64_t last_stolen_note_id;
    uint32_t last_stolen_epoch;
    uint8_t last_stolen_layer;
    uint32_t rejected_events; /* Saturan, no envuelven. */
    uint32_t stolen_events;
    uint32_t initialized;
} ss_dev_voice_t;

/* Init epoch1, tasa8000..192000. Error deja helper no iniciado/silencioso.
 * El integrador reserva el estado; no heap. No alias entre estado/entradas/out. */
ss_dev_voice_result_t ss_dev_voice_init(ss_dev_voice_t *voice,uint32_t sample_rate_hz);
/* AUDIO al inicio del bloque: descriptor validado/preparado en main y prestado
 * por un lease vivo. Sólo cambia futuras notas, nunca source de la voz actual.
 * El link mantiene el lease hasta ACK+refs, no se libera desde este helper. */
ss_dev_voice_result_t ss_dev_voice_select_sample(ss_dev_voice_t *voice,
    const ss_dev_sample_desc_t *sample, uint32_t token);
/* Máscara de selección futura y voz activa, incluida su cola de release. */
uint32_t ss_dev_voice_sample_refs(const ss_dev_voice_t *voice);
/* Aplicar antes del frame exacto del evento: el integrador divide bloques.
 * ON duplicado activo: IGNORED. Nueva manual: última gana (STOLEN si ocupada).
 * AUTO no roba MANUAL ni su release (BUSY); AUTO reemplaza AUTO explícitamente.
 * OFF sólo(epoch,note_id,layer), sin pitch/origin/velocity/cents.
 * Sólo lead4; otras capas IGNORED. Epoch distinto STALE; no ordena timestamps.
 * Rango inválido no pierde voz anterior. last_stolen_* sólo con STOLEN.
 * Bridge conserva identidad/ledger y registra rechazo/robo del helper mono. */
ss_dev_voice_result_t ss_dev_voice_event(ss_dev_voice_t *voice,const ss_bridge_event_t *event);
/* Reemplaza el bus estéreo int32 interleaved; no suma. Ganancia uint32 Q12:
 * clamp a4096 ANTES de convertir, salida limitada a±2075000 (25% de8300000).
 * PCM de escala completa queda al25%; la demo de amplitud0.5 al12.5%,
 * a velocidad127/gain4096.
 * Hasta4096 frames por llamada, chunks internos de64 floats y cero tras fin.
 * count0 admite outNULL; error de tamaño no escribe. Otro error pone silencio.
 * gain0 mantiene avance de fase/release. Sin heap, libc, libm o doble. */
ss_dev_voice_result_t ss_dev_voice_render(ss_dev_voice_t *voice,int32_t *out_stereo,
                                         uint32_t frames,uint32_t gain_q12);
/* Inmediato, sin release. Permite mismo epoch(pánico) o mayor no cero.
 * Sólo OK tras quedar sin voz; el integrador emite ACK después. No mailbox ni
 * barreras aquí: único dueño. STALE si epoch anterior, INVALID si0. */
ss_dev_voice_result_t ss_dev_voice_all_off(ss_dev_voice_t *voice,uint32_t next_epoch);
#endif
