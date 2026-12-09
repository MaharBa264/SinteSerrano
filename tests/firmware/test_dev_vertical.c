/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_dev_vertical.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(EXIT_FAILURE); } } while (0)

static uint32_t peak(const int32_t *audio, uint32_t frames)
{
    uint32_t value = 0;
    for (uint32_t i = 0; i < frames; ++i) {
        CHECK(audio[2 * i] == audio[2 * i + 1]);
        CHECK(audio[2 * i] >= -8300000 && audio[2 * i] <= 8300000);
        uint32_t magnitude = (uint32_t)(audio[2 * i] < 0 ? -audio[2 * i] : audio[2 * i]);
        if (magnitude > value) value = magnitude;
    }
    return value;
}

int main(void)
{
    ss_dev_vertical_t dev;
    int32_t audio[512 * 2];
    CHECK(ss_dev_vertical_init(&dev, 44100));
    ss_dev_vertical_render(&dev, audio, 256, 4096, 0, 0);
    CHECK(peak(audio, 256) == 0);
    ss_dev_vertical_render(&dev, audio, 512, 4096, 1, 0);
    CHECK(peak(audio, 512) > 20000);
    CHECK(dev.report.notes_on == 1);
    CHECK(dev.control.session.live.keys[0].pitch_midi == 60);
    ss_dev_vertical_render(&dev, audio, 256, 4096, 3, 0);
    CHECK(peak(audio, 256) > 0 && dev.report.notes_on == 2);
    CHECK(dev.control.session.live.keys[2].pitch_midi == 62);
    /* Soltar la primera tecla no apaga la identidad de la segunda. */
    ss_dev_vertical_render(&dev, audio, 512, 4096, 2, 0);
    CHECK(peak(audio, 512) > 20000 && dev.report.notes_off == 1);
    for (unsigned i = 0; i < 10; ++i) ss_dev_vertical_render(&dev, audio, 256, 4096, 0, 0);
    CHECK(peak(audio, 256) == 0 && dev.report.notes_off == 2);

    ss_dev_vertical_render(&dev, audio, 512, 4096, 1, 0);
    CHECK(peak(audio, 512) > 20000);
    ss_dev_vertical_render(&dev, audio, 256, 4096, 1, 1);
    CHECK(peak(audio, 256) == 0 && dev.safety.all_off_count == 1);
    ss_dev_vertical_render(&dev, audio, 512, 4096, 1, 1);
    CHECK(peak(audio, 512) == 0);
    ss_dev_vertical_render(&dev, audio, 64, 4096, 0, 1);
    ss_dev_vertical_render(&dev, audio, 512, 4096, 1, 1);
    CHECK(peak(audio, 512) > 20000);
    CHECK(dev.bridge.epoch == 2 && dev.report.notes_on == 4);
    ss_dev_vertical_render(&dev, audio, 256, 4096, UINT16_MAX, 1);
    CHECK(peak(audio, 256) == 0 && dev.bridge.epoch == 3);
    CHECK(dev.safety.all_off_count == 2);
    ss_dev_vertical_render(&dev, audio, 256, 4096, UINT16_MAX, 1);
    CHECK(peak(audio, 256) == 0);
    ss_dev_vertical_render(&dev, audio, 256, 4096, 0, 1);
    ss_dev_vertical_render(&dev, audio, 512, 4096, 2, 1);
    CHECK(peak(audio, 512) > 20000 && dev.report.notes_on == 5);
    printf("vertical DEV: ataque, identidad, apagado, pánico y overflow de UI; estado host %zu B\n", sizeof dev);
    return 0;
}
