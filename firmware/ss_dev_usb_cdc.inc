/* SPDX-License-Identifier: GPL-3.0-only */
/* Incluido por el main DEV después del driver CDC. El ISR sigue siendo
 * dueño del SIE. El endpoint y los bancos RAM pertenecen al bucle principal. */
#include "ss_usb_samples.h"
#include "ss_dev_sample_link.h"
#include "dsp/amb.h"

#define SS_CDC_BLOCK 64u

static ss_usb_samples_t ss_dev_usb_samples;

static void cdc_task(void)
{
    static int initialized;
    static uint32_t last_epoch, last_ms, last_publish_ms;
    static int was_ready;
    if (!initialized) {
        if (ss_usb_samples_init(&ss_dev_usb_samples) != SS_USB_SAMPLES_OK)
            return;
        if (ss_dev_sample_link_init(ss_dev_sample_link_global(),
                &ss_dev_usb_samples.store, (uint32_t)EN_SR) != SS_DEV_SAMPLE_OK)
            return;
        initialized = 1;
    }

    /* Store y leases son propiedad exclusiva de main. Se retira un banco
     * sólo tras el ACK del bloque de audio que dejó de referenciarlo. */
    (void)ss_dev_sample_link_reclaim(ss_dev_sample_link_global());

    uint32_t irq = irq_save();
    uint32_t epoch = ss_cdc_epoch, now = fm1_ms;
    int ready = ss_cdc_ready && usb.up;
    irq_restore(irq);
    uint32_t elapsed = now - last_ms;
    last_ms = now;
    /* Un fallo transitorio de acquire no deja la generación sin selección
     * hasta otra carga. El fast path de publish no recalcula CRC; si sigue
     * pendiente se reintenta como máximo cada 100 ms en main. */
    if ((uint32_t)(now - last_publish_ms) >= 100u) {
        last_publish_ms = now;
        (void)ss_dev_sample_link_publish(ss_dev_sample_link_global());
    }
    if (epoch != last_epoch || ready != was_ready) {
        (void)ss_usb_samples_disconnect(&ss_dev_usb_samples);
        last_epoch = epoch;
        was_ready = ready;
        elapsed = 0;
    }
    if (!ready || ss_usb_samples_tick(&ss_dev_usb_samples, elapsed) == SS_USB_SAMPLES_FAULT)
        return;

    size_t tx_len;
    const uint8_t *tx = ss_usb_samples_tx_peek(&ss_dev_usb_samples, &tx_len);
    if (tx_len != 0) {
        irq = irq_save();
        if (ss_cdc_epoch != epoch || !ss_cdc_ready || !usb.up) {
            irq_restore(irq);
            return;
        }
        uint32_t room = CO_N - (co_w - co_r);
        uint32_t sent = tx_len < room ? (uint32_t)tx_len : room;
        uint32_t head = co_w;
        for (uint32_t i = 0; i < sent; ++i)
            cdc_out[(head + i) % CO_N] = tx[i];
        RING_PUBLISH();
        co_w = head + sent;
        irq_restore(irq);
        (void)ss_usb_samples_tx_consume(&ss_dev_usb_samples, sent);
        return;
    }

    uint8_t input[SS_CDC_BLOCK];
    irq = irq_save();
    if (ss_cdc_epoch != epoch || !ss_cdc_ready || !usb.up) {
        irq_restore(irq);
        return;
    }
    uint32_t tail = ci_r;
    uint32_t count = ci_w - tail;
    if (count > SS_CDC_BLOCK)
        count = SS_CDC_BLOCK;
    RING_PUBLISH();
    for (uint32_t i = 0; i < count; ++i)
        input[i] = cdc_in[(tail + i) % CI_N];
    irq_restore(irq);
    if (count == 0)
        return;

    size_t used;
    (void)ss_usb_samples_rx_push(&ss_dev_usb_samples, input, count, &used);
    /* FINISH puede haber publicado una generación. La preparación/CRC se
     * hacen en main antes de que el ACK salga por CDC en la vuelta siguiente. */
    (void)ss_dev_sample_link_publish(ss_dev_sample_link_global());
    irq = irq_save();
    if (ss_cdc_epoch == epoch)
        ci_r = tail + (uint32_t)used;
    irq_restore(irq);
}
