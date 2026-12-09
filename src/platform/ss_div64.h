/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_DIV64_H
#define SS_DIV64_H
/* La imagen de NACHTFAHRT se enlaza sin runtime del compilador: `/` y `%`
 * sobre enteros de 64 bits dejan __udivdi3/__umoddi3/__divdi3/__moddi3 sin
 * resolver (overlay pi32v2, 2026-12-09). Estas funciones los reemplazan.
 * Son divisiones por desplazamiento y resta: hasta 64 iteraciones. Usarlas
 * sólo en código de control (por evento o por bloque), nunca por muestra. */
#include <stdint.h>

/* Cociente y resto sin signo. El divisor debe ser distinto de cero. */
static inline uint64_t ss_udivmod64(uint64_t n, uint64_t d, uint64_t *rem)
{
    if (d <= UINT32_MAX && n <= UINT32_MAX) { /* Rápido sin helpers 64 bits. */
        uint32_t q = (uint32_t)n / (uint32_t)d;
        if (rem) *rem = (uint32_t)n - q * (uint32_t)d;
        return q;
    }
    uint64_t q = 0, r = 0;
    for (int bit = 63; bit >= 0; --bit) {
        r = (r << 1) | ((n >> bit) & 1u);
        if (r >= d) {
            r -= d;
            q |= (uint64_t)1 << bit;
        }
    }
    if (rem) *rem = r;
    return q;
}

static inline uint64_t ss_udiv64(uint64_t n, uint64_t d) { return ss_udivmod64(n, d, 0); }

static inline uint64_t ss_umod64(uint64_t n, uint64_t d)
{
    uint64_t r;
    (void)ss_udivmod64(n, d, &r);
    return r;
}

/* División con piso y módulo no negativo para divisor positivo. */
static inline int64_t ss_floordiv64(int64_t n, int64_t d, int64_t *mod)
{
    uint64_t ud = (uint64_t)d;
    uint64_t un = n < 0 ? (uint64_t)0 - (uint64_t)n : (uint64_t)n;
    uint64_t r;
    uint64_t q = ss_udivmod64(un, ud, &r);
    if (n < 0) {
        if (r != 0) {
            q += 1;
            r = ud - r;
        }
        if (mod) *mod = (int64_t)r;
        return -(int64_t)q;
    }
    if (mod) *mod = (int64_t)r;
    return (int64_t)q;
}

#endif
