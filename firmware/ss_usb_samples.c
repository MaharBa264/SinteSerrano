/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_usb_samples.h"
#include "ss_mem.h"

#define USB_SAMPLES_MAGIC UINT32_C(0x53535542)

static int valid(const ss_usb_samples_t *ctx)
{
    return ctx != NULL && ctx->initialized == USB_SAMPLES_MAGIC;
}

static void clear_packets(ss_usb_samples_t *ctx)
{
    ctx->rx_bytes = 0;
    ctx->rx_target = 0;
    ctx->tx_bytes = 0;
    ctx->tx_offset = 0;
    ctx->partial_ms = 0;
}

/* Un largo imposible no permite averiguar dónde empieza la trama siguiente.
 * Se conserva el activo y se exige reset de enlace, no un scan de datos PCM. */
static ss_usb_samples_result_t fault(ss_usb_samples_t *ctx)
{
    (void)ss_sample_transfer_disconnect(&ctx->rx);
    clear_packets(ctx);
    ctx->link_fault = 1;
    return SS_USB_SAMPLES_FAULT;
}

ss_usb_samples_result_t ss_usb_samples_init(ss_usb_samples_t *ctx)
{
    ss_sample_store_backend_t backend;
    const ss_xfer_config_t config = {
        .max_frames = SS_USB_SAMPLES_MAX_FRAMES,
        .min_rate_hz = 8000u,
        .max_rate_hz = 192000u,
        .timeout_ticks = SS_USB_SAMPLES_TIMEOUT_MS,
        .max_chunk_frames = SS_XFER_MAX_CHUNK_FRAMES,
        .retry_limit = SS_USB_SAMPLES_RETRY_LIMIT,
        .max_name_bytes = SS_XFER_MAX_NAME_BYTES
    };
    if (ctx == NULL) return SS_USB_SAMPLES_INVALID;
    ss_mem_set(ctx, 0, sizeof *ctx);
    backend.pcm[0] = ctx->pcm[0];
    backend.pcm[1] = ctx->pcm[1];
    backend.capacity_frames[0] = SS_USB_SAMPLES_MAX_FRAMES;
    backend.capacity_frames[1] = SS_USB_SAMPLES_MAX_FRAMES;
    if (ss_sample_store_mount(&ctx->store, &ctx->persist, &backend, 1) != SS_STORE_OK ||
        ss_sample_transfer_init(&ctx->rx, &ctx->store, &config) != SS_XFER_OK) {
        return SS_USB_SAMPLES_INVALID;
    }
    ctx->initialized = USB_SAMPLES_MAGIC;
    return SS_USB_SAMPLES_OK;
}

ss_usb_samples_result_t ss_usb_samples_rx_push(ss_usb_samples_t *ctx,
    const uint8_t *bytes, size_t n, size_t *used)
{
    if (used == NULL) return SS_USB_SAMPLES_INVALID;
    *used = 0;
    if (!valid(ctx) || (bytes == NULL && n != 0)) return SS_USB_SAMPLES_INVALID;
    if (ctx->link_fault) return SS_USB_SAMPLES_FAULT;
    if (ctx->tx_offset < ctx->tx_bytes) return SS_USB_SAMPLES_BLOCKED;
    while (*used < n) {
        size_t target = ctx->rx_target ? ctx->rx_target : SS_XFER_HEADER_BYTES;
        size_t take = target - ctx->rx_bytes;
        if (take > n - *used) take = n - *used;
        ss_mem_copy(ctx->rx_frame + ctx->rx_bytes, bytes + *used, take);
        ctx->rx_bytes += take;
        *used += take;
        if (ctx->rx_target == 0 && ctx->rx_bytes == SS_XFER_HEADER_BYTES) {
            const uint8_t *p = ctx->rx_frame;
            size_t payload = (size_t)p[12] | (size_t)p[13] << 8;
            ctx->rx_target = SS_XFER_HEADER_BYTES + payload + SS_XFER_TRAILER_BYTES;
            if (ctx->rx_target > sizeof ctx->rx_frame) return fault(ctx);
        }
        if (ctx->rx_target != 0 && ctx->rx_bytes == ctx->rx_target) {
            size_t out_bytes = 0;
            ss_xfer_result_t result = ss_sample_transfer_process(&ctx->rx,
                ctx->rx_frame, ctx->rx_bytes, ctx->tx_frame, sizeof ctx->tx_frame,
                &out_bytes);
            ctx->rx_bytes = 0;
            ctx->rx_target = 0;
            ctx->partial_ms = 0;
            if (result != SS_XFER_OK || out_bytes == 0 ||
                out_bytes > sizeof ctx->tx_frame) return fault(ctx);
            ctx->tx_bytes = out_bytes;
            ctx->tx_offset = 0;
            return SS_USB_SAMPLES_OK;
        }
    }
    return SS_USB_SAMPLES_OK;
}

const uint8_t *ss_usb_samples_tx_peek(const ss_usb_samples_t *ctx, size_t *n)
{
    if (n == NULL) return NULL;
    *n = 0;
    if (!valid(ctx) || ctx->link_fault || ctx->tx_offset >= ctx->tx_bytes) return NULL;
    *n = ctx->tx_bytes - ctx->tx_offset;
    return ctx->tx_frame + ctx->tx_offset;
}

ss_usb_samples_result_t ss_usb_samples_tx_consume(ss_usb_samples_t *ctx,
    size_t sent)
{
    if (!valid(ctx)) return SS_USB_SAMPLES_INVALID;
    if (ctx->link_fault) return SS_USB_SAMPLES_FAULT;
    if (sent > ctx->tx_bytes - ctx->tx_offset) return SS_USB_SAMPLES_INVALID;
    ctx->tx_offset += sent;
    if (ctx->tx_offset == ctx->tx_bytes) ctx->tx_offset = ctx->tx_bytes = 0;
    return SS_USB_SAMPLES_OK;
}

ss_usb_samples_result_t ss_usb_samples_tick(ss_usb_samples_t *ctx,
    uint32_t elapsed_ms)
{
    ss_xfer_result_t result;
    if (!valid(ctx)) return SS_USB_SAMPLES_INVALID;
    if (ctx->link_fault) return SS_USB_SAMPLES_FAULT;
    result = ss_sample_transfer_tick(&ctx->rx, elapsed_ms);
    if (result != SS_XFER_OK && result != SS_XFER_EVENT) return fault(ctx);
    if (ctx->rx_bytes != 0) {
        ctx->partial_ms = elapsed_ms > UINT32_MAX - ctx->partial_ms ? UINT32_MAX :
            ctx->partial_ms + elapsed_ms;
        if (ctx->partial_ms >= SS_USB_SAMPLES_TIMEOUT_MS) return fault(ctx);
    }
    return result == SS_XFER_EVENT ? SS_USB_SAMPLES_EVENT : SS_USB_SAMPLES_OK;
}

ss_usb_samples_result_t ss_usb_samples_disconnect(ss_usb_samples_t *ctx)
{
    ss_xfer_config_t config;
    ss_xfer_result_t result;
    if (!valid(ctx)) return SS_USB_SAMPLES_INVALID;
    clear_packets(ctx);
    result = ss_sample_transfer_disconnect(&ctx->rx);
    if (result != SS_XFER_OK && result != SS_XFER_EVENT) {
        ctx->link_fault = 1;
        return SS_USB_SAMPLES_FAULT;
    }
    /* No resetear el store: sus leases siguen válidas. Sólo se pierde la
     * sesión del transporte y el cache idempotente de FINISH de ese enlace.
     * Copiar config antes del init: el init vacía rx, incluida su config. */
    config = ctx->rx.config;
    if (ctx->rx.state == SS_XFER_STATE_NEEDS_RECOVERY ||
        ss_sample_transfer_init(&ctx->rx, &ctx->store, &config) != SS_XFER_OK) {
        ctx->link_fault = 1;
        return SS_USB_SAMPLES_FAULT;
    }
    ctx->link_fault = 0;
    return SS_USB_SAMPLES_OK;
}
