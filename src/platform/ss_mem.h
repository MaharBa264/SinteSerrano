/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_MEM_H
#define SS_MEM_H
/* El toolchain JieLi pi32v2 compila los módulos de SinteSerrano sin libc
 * hospedada: no hay <string.h> ni <math.h> (sonda pi32v2, 2026-12-09).
 * Estos reemplazos acotados evitan depender de memcpy/memset de la libc y
 * funcionan igual en host. No se usan en el callback de audio para bloques
 * grandes: son bucles de bytes simples, sin optimizaciones de alineación. */
#include <stddef.h>
#include <stdint.h>

static inline void ss_mem_copy(void *dst, const void *src, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n-- > 0) *d++ = *s++;
}

static inline void ss_mem_set(void *dst, uint8_t value, size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    while (n-- > 0) *d++ = value;
}

/* Devuelve 0 si son iguales; distinto de cero si difieren. */
static inline int ss_mem_compare(const void *a, const void *b, size_t n)
{
    const uint8_t *x = (const uint8_t *)a, *y = (const uint8_t *)b;
    for (; n > 0; --n, ++x, ++y) {
        if (*x != *y) return *x < *y ? -1 : 1;
    }
    return 0;
}

#endif
