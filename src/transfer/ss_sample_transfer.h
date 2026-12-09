/* SPDX-License-Identifier: GPL-3.0-only */
/* Receptor del protocolo de transferencia de muestras SSXF v1.0 (propuesta F3).
 * Modelo de host: NO es ABI física adoptada ni mapeo SysEx/USB. Ver
 * docs/research/f3-transfer.md. Serialización little-endian explícita campo a
 * campo; nunca memcpy de structs. Sin heap, dueño único, sin reloj real. */
#ifndef SS_SAMPLE_TRANSFER_H
#define SS_SAMPLE_TRANSFER_H

#include <stddef.h>
#include <stdint.h>
#include "ss_sample_store.h"

#define SS_XFER_VERSION_MAJOR 1u
#define SS_XFER_VERSION_MINOR 0u
#define SS_XFER_HEADER_BYTES 16u
#define SS_XFER_TRAILER_BYTES 4u
#define SS_XFER_MAX_CHUNK_FRAMES 512u   /* techo de compilación; caps anuncia <= */
#define SS_XFER_MAX_NAME_BYTES 32u
#define SS_XFER_BEGIN_FIXED_BYTES 64u
#define SS_XFER_CHUNK_FIXED_BYTES 16u
#define SS_XFER_FINISH_BYTES 16u
#define SS_XFER_REPLY_BYTES 16u
#define SS_XFER_CAPS_BYTES 32u
#define SS_XFER_STATUS_BYTES 40u
#define SS_XFER_MAX_PAYLOAD (SS_XFER_CHUNK_FIXED_BYTES + 2u * SS_XFER_MAX_CHUNK_FRAMES)
#define SS_XFER_MAX_FRAME (SS_XFER_HEADER_BYTES + SS_XFER_MAX_PAYLOAD + SS_XFER_TRAILER_BYTES)
/* Respuesta más grande (STATUS): 16 + 40 + 4. */
#define SS_XFER_MAX_RESPONSE (SS_XFER_HEADER_BYTES + SS_XFER_STATUS_BYTES + SS_XFER_TRAILER_BYTES)
#define SS_XFER_FORMAT_PCM16_MONO 1u
#define SS_XFER_UNPITCHED_ROOT 0xFFu

typedef enum {
    SS_XFER_HELLO = 0x01, SS_XFER_BEGIN = 0x02, SS_XFER_CHUNK = 0x03,
    SS_XFER_FINISH = 0x04, SS_XFER_CANCEL = 0x05, SS_XFER_STATUS = 0x06,
    SS_XFER_ACK = 0x80, SS_XFER_NAK = 0x81, SS_XFER_CAPS = 0x82,
    SS_XFER_STATUS_REPLY = 0x83
} ss_xfer_type_t;

/* Códigos de ACK/NAK en el cable (uint8). */
typedef enum {
    SS_XFER_CODE_OK = 0, SS_XFER_CODE_DUPLICATE, SS_XFER_CODE_FRAME,
    SS_XFER_CODE_VERSION, SS_XFER_CODE_TYPE, SS_XFER_CODE_LENGTH,
    SS_XFER_CODE_STATE, SS_XFER_CODE_SESSION, SS_XFER_CODE_LIMIT,
    SS_XFER_CODE_NAME, SS_XFER_CODE_LOOP, SS_XFER_CODE_FORMAT,
    SS_XFER_CODE_CHUNK_CRC, SS_XFER_CODE_ORDER, SS_XFER_CODE_CONFLICT,
    SS_XFER_CODE_TOTAL_CRC, SS_XFER_CODE_NO_SPACE, SS_XFER_CODE_BUSY,
    SS_XFER_CODE_GENERATION, SS_XFER_CODE_STORE, SS_XFER_CODE_ABORTED,
    SS_XFER_CODE_TIMEOUT, SS_XFER_CODE_CANCELLED, SS_XFER_CODE_ALREADY_COMMITTED,
    SS_XFER_CODE_INCOMPLETE, SS_XFER_CODE_DISCONNECTED
} ss_xfer_code_t;

typedef enum {
    SS_XFER_STATE_IDLE = 0, SS_XFER_STATE_RECEIVING, SS_XFER_STATE_NEEDS_RECOVERY
} ss_xfer_state_t;

/* Resultado de la API C (no viaja por el cable). */
typedef enum {
    SS_XFER_OK = 0,      /* respuesta escrita en out */
    SS_XFER_INVALID,     /* argumentos/estado del objeto inválidos; nada cambia */
    SS_XFER_CUT,         /* el almacén simuló un corte: sin respuesta, llamar recover */
    SS_XFER_EVENT        /* tick/disconnect abortó la transferencia en curso */
} ss_xfer_result_t;

typedef struct {
    uint64_t max_frames;        /* además el almacén puede devolver NO_SPACE */
    uint32_t min_rate_hz;       /* dentro de 8000..192000 del almacén */
    uint32_t max_rate_hz;
    uint32_t timeout_ticks;     /* > 0; unidades del llamador */
    uint16_t max_chunk_frames;  /* 1..SS_XFER_MAX_CHUNK_FRAMES */
    uint16_t retry_limit;       /* > 0; fallos consecutivos tolerados */
    uint8_t max_name_bytes;     /* 1..SS_XFER_MAX_NAME_BYTES */
} ss_xfer_config_t;

/* Manifest lógico validado. Durante la transferencia vive en RAM; al publicar
 * se persiste en el registro v2 del almacén (A09-manifest) y
 * ss_sample_transfer_committed lo relee de allí tras mount/reinicio. */
typedef struct {
    uint8_t asset_id[16];
    uint64_t expected_generation;
    uint64_t frame_count;
    uint64_t loop_start;
    uint64_t loop_end;
    uint32_t sample_rate_hz;
    uint32_t total_crc32;
    int16_t root_cents;
    uint8_t format;
    uint8_t tonal_mode;         /* 0 pitched, 1 unpitched */
    uint8_t loop_mode;          /* 0 off, 1 forward */
    uint8_t root_midi;          /* 0..127 o 0xFF si unpitched */
    uint8_t name_len;
    char name[SS_XFER_MAX_NAME_BYTES + 1u];
} ss_xfer_manifest_t;

typedef struct {
    ss_xfer_state_t state;
    ss_xfer_code_t last_code;
    uint16_t consecutive_failures;
    uint32_t session;
    uint32_t next_seq;
    uint64_t written_frames;
    uint64_t total_frames;
    uint64_t active_generation; /* 0 vacío; UINT64_MAX si el almacén no responde */
} ss_xfer_status_t;

typedef struct {
    ss_sample_store_t *store;
    ss_xfer_config_t config;
    ss_xfer_state_t state;
    ss_xfer_code_t last_code;
    uint16_t consecutive_failures;
    uint32_t session;
    uint32_t next_seq;
    uint64_t written_frames;
    uint32_t begin_crc32;       /* CRC del payload BEGIN para idempotencia */
    uint32_t last_chunk_crc32;
    uint64_t last_chunk_offset;
    uint32_t last_chunk_frames;
    uint32_t idle_ticks;
    ss_xfer_manifest_t manifest;
    /* Última publicación de esta sesión de RAM: FINISH repetido es idempotente. */
    uint32_t committed_session;
    uint32_t committed_seq;
    uint64_t committed_generation;
    int has_committed;
    uint32_t initialized;
    int16_t scratch[SS_XFER_MAX_CHUNK_FRAMES];
} ss_sample_transfer_t;

/* CRC-32/ISO-HDLC (0xEDB88320 reflejado, init/xorout 0xFFFFFFFF). */
uint32_t ss_xfer_crc32(const uint8_t *bytes, size_t length);
/* Construye un marco completo: cabecera, payload y CRC. out_len sólo en éxito. */
ss_xfer_result_t ss_xfer_encode_frame(uint8_t type, uint32_t session,
    uint32_t seq, const uint8_t *payload, uint16_t payload_len,
    uint8_t *out, size_t out_cap, size_t *out_len);

/* store ya montado y mantenido vivo por el dueño. Valida config. */
ss_xfer_result_t ss_sample_transfer_init(ss_sample_transfer_t *rx,
    ss_sample_store_t *store, const ss_xfer_config_t *config);
/* Procesa un marco recibido completo y escribe exactamente una respuesta
 * (out_cap >= SS_XFER_MAX_RESPONSE). Un marco corrupto también recibe NAK. */
ss_xfer_result_t ss_sample_transfer_process(ss_sample_transfer_t *rx,
    const uint8_t *in, size_t in_len, uint8_t *out, size_t out_cap,
    size_t *out_len);
/* Avanza el tiempo modelado. Si vence el timeout en RECEIVING aborta y
 * devuelve SS_XFER_EVENT conservando la generación anterior. */
ss_xfer_result_t ss_sample_transfer_tick(ss_sample_transfer_t *rx, uint32_t elapsed);
/* Desconexión del transporte: aborta lo no publicado (SS_XFER_EVENT). */
ss_xfer_result_t ss_sample_transfer_disconnect(ss_sample_transfer_t *rx);
/* Tras SS_XFER_CUT: ss_sample_store_reset y vuelta a IDLE. Las voces/lectores
 * deben estar detenidos (regla del almacén). */
ss_xfer_result_t ss_sample_transfer_recover(ss_sample_transfer_t *rx);
ss_xfer_result_t ss_sample_transfer_status(const ss_sample_transfer_t *rx,
    ss_xfer_status_t *out);
/* Manifest de la generación ACTIVA leído del registro persistido (v2), no de
 * RAM: sobrevive a mount/reset. expected_generation = generación previa
 * registrada; total_crc32 = CRC del payload. INVALID si no hay publicación,
 * el almacén no verifica o la generación es v1/sin manifest. */
ss_xfer_result_t ss_sample_transfer_committed(const ss_sample_transfer_t *rx,
    ss_xfer_manifest_t *out, uint64_t *generation);

#endif
