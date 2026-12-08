/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_SAMPLE_STORE_H
#define SS_SAMPLE_STORE_H

#include <stddef.h>
#include <stdint.h>

#define SS_STORE_READER_LIMIT 8u
#define SS_STORE_MAX_BLOCK_FRAMES 4096u

typedef enum {
    SS_STORE_OK = 0, SS_STORE_INVALID, SS_STORE_RANGE, SS_STORE_NO_SPACE,
    SS_STORE_BUSY, SS_STORE_STATE, SS_STORE_CRC, SS_STORE_CORRUPT,
    SS_STORE_CONFLICT, SS_STORE_OVERFLOW, SS_STORE_STALE, SS_STORE_CUT,
    SS_STORE_EMPTY, SS_STORE_ALREADY_COMMITTED
} ss_store_result_t;

typedef enum {
    SS_STORE_IDLE = 0, SS_STORE_RECEIVING, SS_STORE_VERIFIED,
    SS_STORE_PUBLISHED, SS_STORE_ABORTED
} ss_store_phase_t;

typedef enum {
    SS_STORE_CUT_NONE = 0, SS_STORE_CUT_AFTER_BEGIN, SS_STORE_CUT_AFTER_WRITE,
    SS_STORE_CUT_AFTER_VERIFY, SS_STORE_CUT_AFTER_RECORD,
    SS_STORE_CUT_AFTER_PUBLISH, SS_STORE_CUT_AFTER_ABORT
} ss_store_cut_point_t;

/* Metadata lógica persistente SIMULADA. Nunca volcar este struct a flash.
 * committed es el marcador final atómico POR DEFINICIÓN DEL MODELO HOST.
 * record_crc32 cubre campos lógicos, no padding ni committed. */
typedef struct {
    uint32_t schema_version;
    uint64_t generation;
    uint64_t frame_count;
    uint32_t sample_rate_hz;
    uint32_t payload_crc32;
    uint32_t record_crc32;
    uint32_t committed;
} ss_sample_store_record_t;

typedef struct {
    ss_sample_store_record_t records[2];
} ss_sample_store_persist_t;

/* PCM persistente simulado, bancos separados/no solapados y alineados.
 * El propietario reserva capacidad real y mantiene buffers y persist vivos. */
typedef struct {
    int16_t *pcm[2];
    uint64_t capacity_frames[2];
} ss_sample_store_backend_t;

typedef struct {
    uint64_t id;
    uint64_t generation;
    unsigned bank;
} ss_sample_store_lease_t;

typedef struct ss_sample_store {
    ss_sample_store_persist_t *persist;
    ss_sample_store_backend_t backend;
    uint64_t session;
    uint64_t high_generation;
    int generation_uncertain;
    uint64_t last_reader_id;
    ss_sample_store_lease_t leases[SS_STORE_READER_LIMIT];
    int active_bank;
    int candidate_bank;
    uint64_t expected_generation;
    uint64_t candidate_generation;
    uint64_t candidate_frames;
    uint64_t written_frames;
    uint32_t candidate_rate_hz;
    uint32_t expected_crc32;
    ss_store_phase_t phase;
    ss_store_cut_point_t cut_point;
    uint32_t cut_occurrence;
    int needs_reset;
    uint32_t initialized;
} ss_sample_store_t;

typedef struct {
    const ss_sample_store_t *owner;
    uint64_t session;
    uint64_t id;
} ss_sample_store_reader_t;

typedef struct {
    const int16_t *pcm;
    uint64_t frame_count;
    uint64_t generation;
    uint32_t sample_rate_hz;
} ss_sample_store_view_t;

/* Un único dueño de control, sin acceso concurrente ni heap. Operaciones fuera
 * del callback de audio. Bancos, persist, store y salidas no se solapan.
 * En error ordinario no modifica estado ni salidas. CUT conserva los efectos
 * persistentes del checkpoint y requiere reset; no es un error atómico.
 * mount inicial: session no cero y nunca reutilizada con handles antiguos.
 * mount/reset exigen haber detenido voces/lecturas previas. Reset incrementa
 * session, invalida todos los lectores y aborta candidato sin borrar activo.
 * Persist y bancos iniciales vacíos se proveen a cero por el llamador. */
ss_store_result_t ss_sample_store_mount(ss_sample_store_t *store,
    ss_sample_store_persist_t *persist, const ss_sample_store_backend_t *backend,
    uint64_t session);
ss_store_result_t ss_sample_store_reset(ss_sample_store_t *store);
ss_store_result_t ss_sample_store_generation(const ss_sample_store_t *store,
                                             uint64_t *generation);
/* expected_generation es compare-and-swap; vacío usa0. Generación siguiente
 * asignada por store, sin wrap. Rechaza falta de espacio/lector antes de
 * invalidar el banco candidato. Tasa del perfil host:8000..192000 Hz. */
ss_store_result_t ss_sample_store_begin(ss_sample_store_t *store,
    uint64_t expected_generation, uint64_t frame_count,
    uint32_t sample_rate_hz, uint32_t payload_crc32);
ss_store_result_t ss_sample_store_write(ss_sample_store_t *store,
    uint64_t offset_frames, const int16_t *pcm, uint32_t frame_count,
    uint32_t block_crc32);
ss_store_result_t ss_sample_store_verify(ss_sample_store_t *store);
ss_store_result_t ss_sample_store_commit(ss_sample_store_t *store);
ss_store_result_t ss_sample_store_abort(ss_sample_store_t *store);
/* CRC-32/ISO-HDLC sobre bytes canónicos LE de PCM16, sin endian nativo.
 * frames0 permite pcmNULL y daCRC0. No escribe salida si argumentos inválidos. */
ss_store_result_t ss_sample_store_crc_pcm16(const int16_t *pcm,
    uint64_t frame_count, uint32_t *crc32);
/* acquire fija generación activa. view es prestada hasta release/reset:
 * construir ss_pcm_source_t desde view.pcm/frame_count/rate y mantener lease
 * hasta terminar la voz. No copiar handles como leases independientes.
 * release repetido/copias ya liberadas devuelven STALE sin desproteger banco. */
ss_store_result_t ss_sample_store_acquire(ss_sample_store_t *store,
                                         ss_sample_store_reader_t *reader);
ss_store_result_t ss_sample_store_view(const ss_sample_store_t *store,
    const ss_sample_store_reader_t *reader, ss_sample_store_view_t *view);
ss_store_result_t ss_sample_store_release(ss_sample_store_t *store,
                                          ss_sample_store_reader_t *reader);
/* Checkpoints de fallos de host, no inyección en hardware. occurrence>=1;
 * NONE/0 desarma. Tras AFTER_PUBLISH+reset se recupera nuevo íntegro aunque
 * commit haya devuelto CUT (confirmación perdida). */
ss_store_result_t ss_sample_store_arm_cut(ss_sample_store_t *store,
    ss_store_cut_point_t point, uint32_t occurrence);

#endif
