/* SPDX-License-Identifier: GPL-3.0-only */
/* Endpoint SSXF sobre el flujo Web Serial existente: cabecera LE de 16 B,
 * payload_len en offset 12 y CRC final de 4 B. Sin prefijo ni SysEx adicional.
 * Un único dueño en el bucle principal; nunca invocar desde ISR/audio.
 * Sólo RAM: no usa flash, HAL, loader, heap ni libc hospedada.
 *
 * El adaptador CDC conserva los bytes no consumidos por rx_push y reintenta
 * después de drenar TX. No debe esperar una trama completa en su ring USB.
 * Plan de verificación: consultas/fragmentación -> backpressure -> publicación
 * y reintentos -> cancelación, timeout y desconexión -> límites y corrupción.
 */
#ifndef SS_USB_SAMPLES_H
#define SS_USB_SAMPLES_H

#include <stddef.h>
#include <stdint.h>
#include "ss_sample_transfer.h"

#define SS_USB_SAMPLES_MAX_FRAMES 4096u
#define SS_USB_SAMPLES_BANK_BYTES (2u * SS_USB_SAMPLES_MAX_FRAMES)
#define SS_USB_SAMPLES_MAX_STATE_BYTES (20u * 1024u)
#define SS_USB_SAMPLES_TIMEOUT_MS 5000u
#define SS_USB_SAMPLES_RETRY_LIMIT 4u

typedef enum {
    SS_USB_SAMPLES_OK = 0,
    SS_USB_SAMPLES_BLOCKED, /* TX pendiente: no se consumió entrada */
    SS_USB_SAMPLES_INVALID, /* argumentos inválidos */
    SS_USB_SAMPLES_FAULT,   /* enlace desalineado/corte: desconectar */
    SS_USB_SAMPLES_EVENT    /* timeout SSXF: candidato abortado, activo intacto */
} ss_usb_samples_result_t;

/* Estado opaco por contrato, concreto para reserva estática sin heap.
 * pcm son DOS bancos de 8 KiB; persist también es RAM, no memoria no volátil.
 * store/rx/persist pueden inspeccionarse en tests C/WASM para comprobar CRC y
 * manifest activos. No modificar campos durante el uso ni entregar pcm a
 * audio: el endpoint no conecta la reproducción de la muestra recibida.
 */
typedef struct {
    ss_sample_store_t store;
    ss_sample_transfer_t rx;
    ss_sample_store_persist_t persist;
    int16_t pcm[2][SS_USB_SAMPLES_MAX_FRAMES];
    uint8_t rx_frame[SS_XFER_MAX_FRAME];
    uint8_t tx_frame[SS_XFER_MAX_RESPONSE];
    size_t rx_bytes, rx_target;
    size_t tx_bytes, tx_offset;
    uint32_t partial_ms;
    uint32_t link_fault;
    uint32_t initialized;
} ss_usb_samples_t;

_Static_assert(sizeof(ss_usb_samples_t) <= SS_USB_SAMPLES_MAX_STATE_BYTES,
               "endpoint USB de muestras supera el presupuesto RAM de 20 KiB");

/* Arranque EN FRÍO: vacía ambos bancos, manifest, sesión y buffers.
 * Para DTR down/reset/suspend del transporte usar disconnect, NO init. */
ss_usb_samples_result_t ss_usb_samples_init(ss_usb_samples_t *ctx);

/* Acepta fragmentos arbitrarios, como máximo hasta completar UNA trama y
 * encolar UNA respuesta. *used indica el prefijo consumido incluso en FAULT;
 * el llamador retiene/reofrece el resto. Con TX pendiente devuelve BLOCKED,
 * *used=0. n=0 permite bytes=NULL. used no debe solapar ctx/bytes.
 * Header que anuncia >SS_XFER_MAX_FRAME: FAULT tras sus primeros 16 B,
 * aborta candidato; no intenta resincronizar buscando supuestos magics. */
ss_usb_samples_result_t ss_usb_samples_rx_push(ss_usb_samples_t *ctx,
    const uint8_t *bytes, size_t n, size_t *used);

/* Vista TX prestada hasta tx_consume/disconnect. Siempre NULL + *n=0 si
 * está vacío, ctx es inválido o el enlace falló. No copiar estado mutable.
 * La plataforma acepta 0..*n bytes y confirma sólo los realmente enviados. */
const uint8_t *ss_usb_samples_tx_peek(const ss_usb_samples_t *ctx, size_t *n);
ss_usb_samples_result_t ss_usb_samples_tx_consume(ss_usb_samples_t *ctx,
    size_t sent);

/* Tiempo de pared monotónico en ms, NO ticks musicales. Puede abortar la
 * sesión SSXF (EVENT) o un fragmento incompleto de 5 s (FAULT). No genera
 * respuestas espontáneas; el host reconcilia mediante STATUS. */
ss_usb_samples_result_t ss_usb_samples_tick(ss_usb_samples_t *ctx,
    uint32_t elapsed_ms);

/* Descarta RX/TX y cachés de la sesión de cable; aborta candidato sin cambiar
 * la generación activa ni invalidar leases. No llama store_reset y no borra
 * PCM. Un corte simulado del store devuelve FAULT: recuperación fuera de este
 * endpoint y con lectores detenidos. Reconectar no recupera un store cortado. */
ss_usb_samples_result_t ss_usb_samples_disconnect(ss_usb_samples_t *ctx);

#endif
