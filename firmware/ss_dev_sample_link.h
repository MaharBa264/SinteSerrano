/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_DEV_SAMPLE_LINK_H
#define SS_DEV_SAMPLE_LINK_H

#include "ss_sample_asset.h"

typedef enum {
    SS_DEV_SAMPLE_OK = 0, SS_DEV_SAMPLE_IGNORED, SS_DEV_SAMPLE_EMPTY,
    SS_DEV_SAMPLE_INVALID, SS_DEV_SAMPLE_STORE_ERROR,
    SS_DEV_SAMPLE_AUDIO_ERROR, SS_DEV_SAMPLE_OVERFLOW
} ss_dev_sample_result_t;

/* Descriptor inmutable, preparado en main. No contiene estado de reproducción.
 * El lease del link mantiene source.data vivo; bank_mask es 1 o 2. */
typedef struct {
    ss_pcm_source_t source;
    ss_sample_pitch_t pitch;
    ss_sample_voice_config_t config;
    uint64_t generation;
    uint32_t output_rate_hz;
    uint32_t bank_mask;
} ss_dev_sample_desc_t;

typedef struct {
    ss_dev_sample_desc_t desc;
    ss_sample_store_reader_t reader; /* sólo main */
    uint32_t token;
    uint32_t leased;                /* sólo main */
} ss_dev_sample_slot_t;

/* Un main y un consumidor audio que lo interrumpe en el mismo núcleo.
 * request_token: main publica DESPUÉS de completar slot+lease.
 * refs_mask: audio incluye selección futura y banco de la voz aún activa.
 * ack_token: audio publica DESPUÉS de refs_mask, sólo al adoptar la selección.
 * Main nunca libera selección solicitada ni un slot hasta ACK de esa solicitud
 * y máscara sin ese banco. Una nueva selección sólo añade referencias al banco
 * solicitado (que main siempre conserva); las restantes sólo pueden retirarse.
 * Por eso una interrupción entre lecturas ACK/máscara conserva la seguridad.
 * Palabras32 alineadas + barrera de compilador; no contrato SMP/C11 threads.
 * Inicializar una sola vez antes de publicar; reinit exige audio detenido.
 * Campos concretos para reserva estática/tests; no editar durante uso. */
typedef struct {
    volatile uint32_t request_token;
    volatile uint32_t ack_token;
    volatile uint32_t refs_mask;
    ss_dev_sample_slot_t slots[2];
    ss_sample_store_t *store;
    uint64_t published_generation;
    uint32_t output_rate_hz;
    uint32_t last_token;
    ss_store_result_t last_store_result;
    ss_audio_result_t last_audio_result;
    volatile uint32_t initialized;
} ss_dev_sample_link_t;

_Static_assert(offsetof(ss_dev_sample_link_t, request_token) % 4u == 0u &&
               offsetof(ss_dev_sample_link_t, ack_token) % 4u == 0u &&
               offsetof(ss_dev_sample_link_t, refs_mask) % 4u == 0u,
               "mailbox de muestras requiere palabras32 alineadas");
_Static_assert(sizeof(ss_dev_sample_link_t) <= 1024u,
               "handoff de dos bancos supera 1 KiB");

/* Singleton compartido por main y amb.c; cero/no listo antes del init. */
ss_dev_sample_link_t *ss_dev_sample_link_global(void);

/* MAIN únicamente. init no lee PCM ni adquiere lease. publish se llama al
 * inicio o tras procesar RX: EMPTY/IGNORED son rutas O(1) sin CRC ni leases.
 * Una generación nueva se valida con ss_sample_asset y store en main; adquiere
 * lease ANTES de publicarla. Error conserva solicitud previa y es reintentable;
 * last_store_result/last_audio_result detallan la causa. No promete que todos
 * los pitches sean reproducibles: el límite Q32.32 se verifica por nota.
 * Sin llamadas a generation() en sondeo. Token agotado => OVERFLOW sin wrap. */
ss_dev_sample_result_t ss_dev_sample_link_init(ss_dev_sample_link_t *link,
    ss_sample_store_t *store, uint32_t output_rate_hz);
ss_dev_sample_result_t ss_dev_sample_link_publish(ss_dev_sample_link_t *link);
/* MAIN cada vuelta, incluso con USB desconectado. Sin CRC ni espera/locks. */
ss_dev_sample_result_t ss_dev_sample_link_reclaim(ss_dev_sample_link_t *link);

struct ss_dev_voice;
/* AUDIO únicamente, voice ya inicializada. begin al INICIO del bloque, antes de eventos; end después
 * de render (también ante pánico/error). No llaman store/CRC. Link aún cero
 * devuelve IGNORED y conserva demo. No adoptar a mitad de una nota: cambia
 * sólo la selección de futuras notas; la voz actual conserva su source. */
ss_dev_sample_result_t ss_dev_sample_link_audio_begin(ss_dev_sample_link_t *link,
    struct ss_dev_voice *voice);
ss_dev_sample_result_t ss_dev_sample_link_audio_end(ss_dev_sample_link_t *link,
    const struct ss_dev_voice *voice);

#endif
