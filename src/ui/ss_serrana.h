/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_SERRANA_H
#define SS_SERRANA_H

#include <stdbool.h>
#include "ss_music_clock.h"

#define SS_SERRANA_WIDTH 240u
#define SS_SERRANA_HEIGHT 112u

typedef struct {
    uint8_t eighth;  /* 0..5 */
    uint8_t pulse;   /* 0..18, intensidad del acento visual */
    int8_t sway;     /* -12..12, giro del pañuelo en grados */
} ss_serrana_frame_t;

/* Sólo métrica 3/4 o 6/8. Pausar con un tick constante. El modo de
 * movimiento reducido devuelve la pose neutra y apaga el brillo.
 * Es una vista para UI; no usa audio, HAL ni reloj de pared. */
ss_music_result_t ss_serrana_frame(ss_music_meter_t meter, uint64_t anchor_tick,
    uint64_t tick, bool reduced_motion, ss_serrana_frame_t *out);

#endif
