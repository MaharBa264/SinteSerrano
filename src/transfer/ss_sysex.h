/* SPDX-License-Identifier: GPL-3.0-only */
/* Empaquetado 7-en-8 para transportar un marco SSXF dentro de un mensaje
 * SysEx. NO define el framing MIDI completo: F0, Manufacturer ID, etiqueta de
 * protocolo y F7 los pone el transporte del dispositivo. El ID de fabricante
 * NO está asignado en este proyecto; ver docs/research/f3-wire.md.
 * Sin heap, sin libc, sin división nativa de 64 bits. Apto para pi32v2. */
#ifndef SS_SYSEX_H
#define SS_SYSEX_H

#include <stddef.h>
#include <stdint.h>

/* Cada 7 bytes de datos producen 8 bytes de cable, todos 0..127. El primer
 * byte del grupo lleva el bit7 de cada dato (bit i => dato i); los otros 7
 * llevan los 7 bits bajos. Un grupo final incompleto se rellena con ceros. */
#define SS_SYSEX_DATA_PER_GROUP 7u
#define SS_SYSEX_WIRE_PER_GROUP 8u
/* Marco SSXF v1.0 máximo actual: 16 de cabecera + 1044 de payload CHUNK +
 * 4 de CRC. El test estático lo comprueba contra ss_sample_transfer.h. */
#define SS_SYSEX_MAX_RAW 1060u
#define SS_SYSEX_MAX_WIRE 1216u /* ceil(1060/7) * 8 */

typedef enum {
    SS_SYSEX_OK = 0,
    SS_SYSEX_INVALID = 1, /* argumento, byte no 7-bit o relleno no cero */
    SS_SYSEX_RANGE = 2    /* capacidad insuficiente o tamaño no representable */
} ss_sysex_result_t;

/* Bytes de cable de raw_bytes (múltiplo de 8) en *wire_bytes. 1 si cabe en
 * size_t; 0 si no. wire_bytes NULL se rechaza. */
int ss_sysex_encoded_size(size_t raw_bytes, size_t *wire_bytes);

/* raw_bytes 0 permite raw NULL. out debe tener capacidad >= encoded_size.
 * out_len sólo se escribe en éxito. */
ss_sysex_result_t ss_sysex_encode(const uint8_t *raw, size_t raw_bytes,
    uint8_t *out, size_t out_cap, size_t *out_len);

/* Decodifica exactamente raw_bytes. wire_bytes debe ser su encoded_size y todo
 * byte de cable 0..127. Los datos de relleno del último grupo deben ser cero,
 * incluidos los bits del byte de MSB. */
ss_sysex_result_t ss_sysex_decode(const uint8_t *wire, size_t wire_bytes,
    size_t raw_bytes, uint8_t *out, size_t out_cap, size_t *out_len);

/* Valida que el marco SSXF tenga longitud interna coherente y lo empaqueta. */
ss_sysex_result_t ss_sysex_encode_xfer(const uint8_t *frame, size_t frame_bytes,
    uint8_t *out, size_t out_cap, size_t *out_len);
/* Decodifica un mensaje completo y devuelve sólo el marco SSXF (sin relleno),
 * leyendo payload_len de la cabecera. Rechaza relleno no cero y longitudes
 * incoherentes. out_cap debe cubrir ceil(wire_bytes/8)*7, no sólo el marco. */
ss_sysex_result_t ss_sysex_decode_xfer(const uint8_t *wire, size_t wire_bytes,
    uint8_t *out, size_t out_cap, size_t *out_len);

#endif
