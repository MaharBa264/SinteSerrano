/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_SAMPLE_RECORD_H
#define SS_SAMPLE_RECORD_H

#include <stddef.h>
#include <stdint.h>

#define SS_SAMPLE_RECORD_BYTES 48u
#define SS_SAMPLE_RECORD_MARKER_OFFSET 44u

typedef enum {
    SS_RECORD_OK = 0, SS_RECORD_INVALID, SS_RECORD_TRUNCATED,
    SS_RECORD_RANGE, SS_RECORD_FORMAT, SS_RECORD_CRC,
    SS_RECORD_UNPUBLISHED, SS_RECORD_STATE
} ss_record_result_t;

/* Campos lógicos, nunca serializar el struct ni su padding.
 * No incluye dirección física ni aprueba formato de firmware. */
typedef struct {
    uint64_t generation;
    uint64_t frame_count;
    uint32_t sample_rate_hz;
    uint32_t payload_crc32;
} ss_sample_record_t;

/* Candidato host v1,48bytes LE:
 * 0magicSSMP,4versionu16,6sizeu16,8generationu64,16framesu64,
 * 24rateu32,28payloadCRC32,32..39reservados0,40CRC32 sobre[0,40),
 * 44..47marker. Staging=FFFFFFFF; publicado=ASCII PUB1; inválido=00000000.
 * Las funciones no retienen buffers ni usan heap/IO. size debe ser EXACTO48.
 * Buffers/structs no se solapan. En error dejan salida/buffer intactos.
 *
 * encode produce un buffer RAM de staging, NO programa una ranura física.
 * El backend debe copiar los44bytes iniciales a una ranura borrada y verificar
 * datos+payload antes de programar el marcador final. CRC de payload aquí es
 * metadata: decode no recibe ni verifica los samples reales. */
ss_record_result_t ss_sample_record_encode(const ss_sample_record_t *record,
                                            uint8_t *bytes,size_t size);
/* Sólo OK si publicación completa, header/CRC/campos válidos.
 * Un marker incompleto/borrado/invalidado devuelve UNPUBLISHED sin salida. */
ss_record_result_t ss_sample_record_decode(const uint8_t *bytes,size_t size,
                                            ss_sample_record_t *record);
/* Modelo RAM: valida staging completo, luego cambia sólo últimos4bytes.
 * Admite marker borradoFF o yaPUB1 (idempotente); cualquier otro da STATE.
 * No modela atomicidad física. Tras invalidar no puede republicarse sin
 * borrado externo en el modelo que sólo permite1->0. */
ss_record_result_t ss_sample_record_publish(uint8_t *bytes,size_t size);
/* Invalida únicamente marker poniéndolo0, incluso en buffer borrado o dañado.
 * No borra header, no modifica payload ni revoca leases del store actual. */
ss_record_result_t ss_sample_record_invalidate(uint8_t *bytes,size_t size);
#endif
