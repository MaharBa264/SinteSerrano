/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_SAMPLE_STORE_H
#define SS_SAMPLE_STORE_H

#include <stddef.h>
#include <stdint.h>

#define SS_STORE_READER_LIMIT 8u
#define SS_STORE_MAX_BLOCK_FRAMES 4096u
/* Esquemas del registro lógico. v1: sólo PCM (lectura/migración). v2: PCM +
 * manifest de asset. Toda publicación nueva escribe v2. */
#define SS_STORE_SCHEMA_V1 1u
#define SS_STORE_SCHEMA_V2 2u
#define SS_STORE_NAME_MAX_BYTES 32u
#define SS_STORE_FORMAT_PCM16_MONO 1u
#define SS_STORE_UNPITCHED_ROOT 0xFFu
/* Serialización canónica LE del registro v2 (docs/research/f3-manifest-v2.md):
 * 108 bytes cubiertos por record_crc32 + 4 bytes de CRC. committed queda
 * fuera: es el marcador final atómico del modelo. */
#define SS_STORE_RECORD_V2_CRC_BYTES 108u
#define SS_STORE_RECORD_V2_BYTES 112u

typedef enum {
    SS_STORE_OK = 0, SS_STORE_INVALID, SS_STORE_RANGE, SS_STORE_NO_SPACE,
    SS_STORE_BUSY, SS_STORE_STATE, SS_STORE_CRC, SS_STORE_CORRUPT,
    SS_STORE_CONFLICT, SS_STORE_OVERFLOW, SS_STORE_STALE, SS_STORE_CUT,
    SS_STORE_EMPTY, SS_STORE_ALREADY_COMMITTED,
    SS_STORE_NO_MANIFEST /* generación activa v1 o publicada sin manifest */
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

/* Manifest de asset persistido en el registro v2 (antes sólo en RAM, ADR-0004).
 * Límites (ss_sample_store_manifest_check): formato PCM16 mono; tonal_mode 0
 * con root_midi 0..127 y root_cents -99..99, o 1 con root 0xFF y cents 0;
 * loop_mode 0 con start=end=0, o 1 con start<end<=frame_count y end-start>=2;
 * name_len 1..32 bytes sin NUL y relleno a cero (UTF-8 lo valida transfer). */
typedef struct {
    uint8_t asset_id[16];
    uint64_t loop_start;
    uint64_t loop_end;          /* exclusivo, frames fuente */
    int16_t root_cents;         /* positivo = fuente aguda */
    uint8_t format;
    uint8_t tonal_mode;         /* 0 tonal, 1 sin tono */
    uint8_t loop_mode;          /* 0 off, 1 forward */
    uint8_t root_midi;
    uint8_t name_len;
    uint8_t name[SS_STORE_NAME_MAX_BYTES]; /* sin terminador */
} ss_sample_store_manifest_t;

/* Metadata lógica persistente SIMULADA. Nunca volcar este struct a flash:
 * el formato persistido es ss_sample_store_record_encode (LE canónico).
 * committed es el marcador final atómico POR DEFINICIÓN DEL MODELO HOST.
 * record_crc32 cubre campos lógicos según schema_version, no padding ni
 * committed. v1 ignora previous_generation/manifest_present/manifest. */
typedef struct {
    uint32_t schema_version;
    uint64_t generation;
    uint64_t frame_count;
    uint32_t sample_rate_hz;
    uint32_t payload_crc32;
    uint32_t record_crc32;
    uint32_t committed;
    uint64_t previous_generation; /* v2: generación esperada (CAS) al publicar */
    uint32_t manifest_present;    /* v2: 0 o 1; 0 exige manifest a cero */
    ss_sample_store_manifest_t manifest;
} ss_sample_store_record_t;

/* Asset activo leído del registro persistido (tras mount/reset). */
typedef struct {
    uint64_t generation;
    uint64_t previous_generation; /* 0 si v1 */
    uint64_t frame_count;
    uint32_t sample_rate_hz;
    uint32_t payload_crc32;
    uint32_t schema_version;
    ss_sample_store_manifest_t manifest;
} ss_sample_store_asset_t;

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
    uint32_t candidate_has_manifest;
    ss_sample_store_manifest_t candidate_manifest;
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
/* Igual que begin, con manifest validado contra frame_count ANTES de
 * cualquier efecto persistente (INVALID/RANGE sin tocar el almacén). Se
 * copia y se persiste en el registro v2 al publicar. manifest NULL equivale
 * a begin (registro v2 sin manifest). */
ss_store_result_t ss_sample_store_begin_manifest(ss_sample_store_t *store,
    uint64_t expected_generation, uint64_t frame_count,
    uint32_t sample_rate_hz, uint32_t payload_crc32,
    const ss_sample_store_manifest_t *manifest);
/* OK, INVALID (NULL/formato/tono/nombre) o RANGE (loop fuera de frames). */
ss_store_result_t ss_sample_store_manifest_check(
    const ss_sample_store_manifest_t *manifest, uint64_t frame_count);
/* Lee la generación activa desde el registro persistido y revalida payload.
 * EMPTY sin publicación; NO_MANIFEST si es v1 o v2 sin manifest (out
 * igualmente completo con manifest a cero); CORRUPT si no verifica. */
ss_store_result_t ss_sample_store_active_asset(const ss_sample_store_t *store,
    ss_sample_store_asset_t *out);
/* CRC del registro según su schema_version (v1: campos v1; otro: layout v2).
 * Para herramientas/pruebas que forjan registros; no valida límites. */
uint32_t ss_sample_store_record_crc(const ss_sample_store_record_t *record);
/* Serialización canónica v2 (112 bytes LE, CRC incluido como se almacena). */
void ss_sample_store_record_encode(const ss_sample_store_record_t *record,
    uint8_t out[SS_STORE_RECORD_V2_BYTES]);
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
