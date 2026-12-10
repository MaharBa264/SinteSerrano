/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_usb_samples.h"
#include "ss_dev_sample_link.h"

#define WEB_EXPORT __attribute__((used, visibility("default")))

static ss_usb_samples_t samples;
static int ready;
static uint8_t rx_packet[64];

WEB_EXPORT int web_ssusb_open(void)
{
    if (!ready && ss_usb_samples_init(&samples) == SS_USB_SAMPLES_OK)
        ready = ss_dev_sample_link_init(ss_dev_sample_link_global(),
            &samples.store, 44100u) == SS_DEV_SAMPLE_OK;
    return ready;
}

WEB_EXPORT void web_ssusb_close(void)
{
    if (ready)
        ss_usb_samples_disconnect(&samples);
}

WEB_EXPORT uint8_t *web_ssusb_rx_ptr(void)
{
    return rx_packet;
}

WEB_EXPORT int32_t web_ssusb_rx(uint32_t len)
{
    size_t used = 0;
    if (!ready || len > sizeof rx_packet)
        return -1;
    (void)ss_dev_sample_link_reclaim(ss_dev_sample_link_global());
    ss_usb_samples_result_t result = ss_usb_samples_rx_push(&samples, rx_packet, len, &used);
    if (result != SS_USB_SAMPLES_OK && result != SS_USB_SAMPLES_BLOCKED)
        return -1;
    if (used != 0)
        (void)ss_dev_sample_link_publish(ss_dev_sample_link_global());
    return (int32_t)used;
}

WEB_EXPORT const uint8_t *web_ssusb_tx_ptr(void)
{
    size_t length;
    return ss_usb_samples_tx_peek(&samples, &length);
}

WEB_EXPORT uint32_t web_ssusb_tx_len(void)
{
    size_t length;
    (void)ss_usb_samples_tx_peek(&samples, &length);
    return (uint32_t)length;
}

WEB_EXPORT void web_ssusb_tx_take(uint32_t sent)
{
    (void)ss_usb_samples_tx_consume(&samples, sent);
}

WEB_EXPORT uint32_t web_ssusb_active_frames(void)
{
    ss_sample_store_asset_t active;
    return ss_sample_store_active_asset(&samples.store, &active) == SS_STORE_OK ?
        (uint32_t)active.frame_count : 0u;
}

WEB_EXPORT uint32_t web_ssusb_active_crc(void)
{
    ss_sample_store_asset_t active;
    return ss_sample_store_active_asset(&samples.store, &active) == SS_STORE_OK ?
        active.payload_crc32 : 0u;
}

WEB_EXPORT uint32_t web_ssusb_active_root(void)
{
    ss_sample_store_asset_t active;
    if (ss_sample_store_active_asset(&samples.store, &active) != SS_STORE_OK)
        return UINT32_MAX;
    return (uint32_t)active.manifest.root_midi | ((uint32_t)(uint16_t)active.manifest.root_cents << 8);
}

WEB_EXPORT uint32_t web_ssusb_active_loop(void)
{
    ss_sample_store_asset_t active;
    if (ss_sample_store_active_asset(&samples.store, &active) != SS_STORE_OK)
        return UINT32_MAX;
    return ((uint32_t)active.manifest.loop_start << 16) | (uint32_t)active.manifest.loop_end;
}
