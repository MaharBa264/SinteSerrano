# A09-fixed: ruta de audio sin doble precisión

Estado: implementado en `ss/f5-audio` sobre `01a9ee5`. Prototipo host; no es ABI de firmware.

## Motivo
El AC79 (pi32v2) tiene FPU de precisión simple y el firmware upstream rechaza rutinas soft-double enlazadas. La sonda pi32v2 del coordinador (2026-12-09) muestra además un entorno freestanding: no hay `<math.h>` ni `<string.h>`, y `/` o `%` de `uint64_t` enlazan `__udivdi3`/`__umoddi3`.

## Diseño
- Posición del cursor: `source_frame` (`uint64_t`) + `fraction_q32` (`uint32_t`, Q0.32).
- Paso: `step_q32` (`uint64_t`, Q32.32) en `[2^26, 2^34]` = `[1/64, 4]`.
- Avance por muestra: `phase = fraction + step` (< 5·2^32), `whole = phase >> 32` (≤ 4), `fraction = (uint32_t)phase`. Sólo suma, desplazamiento y truncado.
- Retorno de loop: `overshoot ≤ 3` (porque `remaining ≥ 1`), así que restar el periodo a lo sumo 3 veces reemplaza `overshoot % period`.
- Interpolación: `ss_pcm_lerp` en float simple con los 24 bits altos de la fracción (`(int32_t)(frac >> 8) * 2^-24`, conversión exacta). El error por truncar la fracción es ≤ 2^-24·|b−a|, es decir ≤ 0,004 LSB16.
- Fundido de loop, ataque, release y ganancia: float simple. La envolvente pasa de `double` a `float`.
- Validación sin `isfinite`: los rangos cerrados escritos como `v >= 0.0f && v <= 1.0f` rechazan NaN e infinitos.

## Afinación (preparación, fuera del callback)
`ratio = 2^(cents/1200) · Fs_fuente / Fs_salida`, con cents enteros = `100·(target_midi−root_midi) + target_cents + user_cents − root_cents` (contrato §Fuente, afinación).

1. `octava = piso(cents/1200)`, `resto ∈ [0,1200)`; son divisiones de `int32`.
2. Tablas Q1.31: `semitone_q31[12] = round(2^(k/12)·2^31)` y `cent_q31[100] = round(2^(c/1200)·2^31)`. Se generaron con `decimal` de Python a 60 dígitos: `int((Decimal(2)**(Decimal(k)/12) * 2**31).to_integral_value())`.
3. Q31·Q31 → Q62 y se redondea a Q32.
4. El numerador de 128 bits (`ratio_q32 · Fs_fuente · 2^(octava+16)`) se divide por `Fs_salida` con división larga bit a bit: 128 iteraciones sin `/` de 64 bits. Después se redondea quitando los 16 bits de guarda.
5. Si el paso queda fuera de `[1/64,4]` devuelve `SS_AUDIO_RANGE`. Nunca se recorta.

Cota de error: 2^-31 por las tablas, 2^-33 por pasar de Q62 a Q32 y 0,5 ulp Q32 por el redondeo final. En el barrido exhaustivo el peor caso medido fue 0,4992·2^-30 relativo, más 0,5 ulp.

## Evidencia (gcc 13.3, WSL Ubuntu 24.04)
Las cifras salen de `tests/audio/test_audio.c` y `tests/audio/test_voice.c`. Mismas cifras con `-O2` y con ASan/UBSan.

| Prueba | Resultado |
|---|---|
| Seno 440 Hz @22050 → 24000/48000, ±12 st, ±1 st, ±7 cents, error de frecuencia medido por cruces | máx 0,000074 cents (límite 0,5) |
| Paso cuantizado vs 2^(c/1200)·Fs/Fs (12 casos) | máx 3,78e-7 cents |
| Barrido cents −15199..15199 × 6 pares de tasas (57602 en rango) | error ≤ 0,5 ulp + 0,4992·2^-30 rel.; deriva lineal en 10 min ≤ 0,047 frames |
| Render real del cursor (9,1 M frames @48 kHz) | posición == N·paso bit a bit; deriva vs 147/320 extrapolada a 10 min 0,0027 frames |
| Render real de la voz, 10 min @48 kHz, loop duro [0,4096) | posición == (N·paso) mod (P·2^32) bit a bit; deriva vs exacto: 0 cents 0,002682, +7 cents 0,001760, +1200 0,001341 frames |
| Costura del fixture rampa64 | hard 1,464843750 y smooth16 0,046522141, idénticos a 01a9ee5 |
| `check_single_precision.sh` | 3 objetos sin double/libm/div64; el control negativo detecta `__muldf3`, `__floatundidf` y `__udivdi3` |

Comparación con la versión anterior (`01a9ee5`), con un harness externo de la API pública sobre 120 casos: 4 tasas × 10 transposiciones × {one-shot, loop duro, loop con fundido + A/R}.
- 117 casos tienen el mismo número de frames, con diferencia máxima de 0,279 LSB16.
- 3 casos one-shot (paso exacto 147/320 o 147/640) terminan un frame antes: 48000/96000 en lugar de 48001/96001. El conteo exacto racional es 48000/96000, porque la posición 48000·147/320 = 22050 cae justo en el final. La versión en doble precisión acumulaba error hacia abajo. Lo fija `one_shot_rational_frame_count`.
- Preview de `run.sh`: el SHA-256 cambia de `529474d2…f84ed` a `985cc414ea7e7b1291406857fc96825363e83c685653a6b06b1b0de87e344855`. Hay los mismos 106334 frames, el mismo encabezado y el mismo pico 0,5534. Difieren 21 muestras PCM16, en 1 LSB como máximo; es la diferencia de redondeo entre interpolar en doble y en float.

## Riesgos y pendientes
- En one-shot, si el final cae exactamente sobre una posición racional y el paso Q32 redondea hacia abajo, puede emitirse un frame más que el conteo exacto (±1 frame). Es inaudible: cola de interpolación clampeada.
- `-m32 -msoft-float` en x86 aproxima el target, pero no es el toolchain JieLi. La sonda pi32v2 del coordinador queda como verificación definitiva (helpers, `.text/.rodata`).
- La división float del peso del fundido (`/ X`) corre por muestra dentro del fundido. Se podría precalcular `1/X` si el perfilado en hardware lo pide.
- Aliasing: la interpolación lineal sigue sin antialias (sin cambios respecto de 01a9ee5).
