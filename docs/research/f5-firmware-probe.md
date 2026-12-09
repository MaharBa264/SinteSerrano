# Sonda pi32v2 de módulos propios (camino al firmware)

Primer gate hacia el firmware: compilar los módulos de `src/` con el toolchain real del FM‑1, sin tocar NACHTFAHRT ni producir firmware instalable. Herramienta `tools/firmware_probe.py` y flujo `.github/workflows/firmware-probe.yml`, que corre en `ss/**` y en `develop` cuando cambia `src/`.

## Método
- Toolchain JieLi 20260730.1 (clang 4.0.1, target pi32v2), descargado y verificado por SHA256 `a1545cdd…47bd`, el mismo del lock.
- Banderas de la aplicación NACHTFAHRT v1.0.2 (`tools/build.py`): `-Os -ffunction-sections -fno-builtin -Wall -Wno-unused-function -mcpu=r3 -mfprev1 -ffp-contract=off`, más `-std=c11 -Werror -Wno-missing-braces`. clang 4.0.1 marca el inicializador `{0}` como falso positivo.
- Por objeto mide `.text`, `.rodata`, `.data` y `.bss` (`objdump -h`) y lista los símbolos externos (`nm -u`): helpers soft-double, divisiones de 64 bits y libm. Falla si aparece soft-double, la misma regla que aplica el verificador upstream a la imagen.
- Los resultados se publican como anotaciones del run, que se ven sin iniciar sesión.

## Resultado (run [48293616805](https://github.com/MaharBa264/SinteSerrano/actions/runs/48293616805), commit `3f36a28`)
| Módulo | .text | .rodata | Helpers 64 bits |
|---|---|---|---|
| bridge/ss_bridge.c | 3426 | 0 | `__udivdi3` |
| bridge/ss_manual_session.c | 724 | 0 | — |
| bridge/ss_safety.c | 754 | 0 | — |
| music/ss_music_clock.c | 896 | 48 | `__udivdi3`, `__umoddi3` |
| music/ss_music_live.c | 1690 | 0 | — |
| music/ss_music_phrase.c | 906 | 16 | — |
| music/ss_music_profile.c | 1188 | 1172 | — |
| music/ss_music_scale.c | 310 | 72 | `__divdi3`, `__moddi3` |
| ui/ss_control.c | 1240 | 24 | — |
| ui/ss_serrana.c | 130 | 0 | — |
| **Subtotal compilado** | **11 264** | **1 332** | |

No hay `.data` ni `.bss`: los módulos no tienen estado global, y el integrador reserva la memoria de cada uno. Ningún módulo compilado usa soft-double ni libm.

**No compilan todavía** (`pcm_source.c`, `sample_cursor.c`, `sample_voice.c`, `ss_sample_store.c`, `ss_sample_transfer.c`). El entorno pi32v2 es freestanding: no existen `<math.h>` ni `<string.h>`. Además, el audio usa `double`, y la FPU del AC79 es de precisión simple. sample_audio lo corrige en `ss/f5-audio` con punto fijo y `src/platform/ss_mem.h`, utilidades de memoria sin libc agregadas por el coordinador.

## Overlay de enlace en la imagen DEV (run [48295800661](https://github.com/MaharBa264/SinteSerrano/actions/runs/48295800661), commit `85f6c5c`)
`tools/firmware_overlay.py` importa `tools/build.py` del submódulo, copia `src/` a `build/ss_src` (que el upstream ignora), compila con las banderas de la aplicación y agrega los objetos al enlace. El submódulo queda sin cambios (`git diff --exit-code`).

| Imagen | Bytes | Resultado |
|---|---|---|
| Baseline `build_app()` | 429 508 | sha256 `22ecdc8398adb324…`, igual a la medición de F0 |
| Inerte (objetos sin referencias, `--gc-sections`) | 429 508 | **idéntica byte a byte** al baseline |
| Retenida (`--undefined` de 12 símbolos públicos) | 440 892 | **+11 384 B**; verificadores upstream: `.ram_text` 1000 instrucciones sin llamadas, sin soft-double, RAM `.data+.bss` 80 052 de 98 304 B, pool 289 264 de 344 064 B |

El primer intento de enlace retenido falló con `__udivdi3`: la imagen no enlaza el runtime del compilador. Se corrigió con `ss_div64.h` ([ADR-0005](../decisions/0005-restricciones-pi32v2-y-articulacion.md)). Quedan fuera por ahora `ss_sample_store_mount`, `ss_sample_transfer_process` y `ss_sample_voice_render`, porque sus módulos todavía no compilan para pi32v2.

Alcance: en la imagen retenida nadie llama a nuestras funciones. No se instala, no cambia el comportamiento ni demuestra tiempos de CPU. La RAM de estado de los módulos (bridge, anillo, control) todavía no está reservada en el firmware; se medirá al conectar los enganches.

## Los 15 módulos en pi32v2 (runs [48296641617](https://github.com/MaharBa264/SinteSerrano/actions/runs/48296641617) y [48296641674](https://github.com/MaharBa264/SinteSerrano/actions/runs/48296641674), commit `2840ece`)
Con el audio en punto fijo y el manifest v2 de sample_audio (`78542a3`), la sonda compila los **15 módulos sin fallas**. Ninguno usa `double`, división de 64 bits ni libm, y no tienen `.data` ni `.bss`.

| Módulo | .text | .rodata |
|---|---:|---:|
| audio/pcm_source.c | 402 | 0 |
| audio/sample_cursor.c | 986 | 448 |
| audio/sample_voice.c | 1 306 | 0 |
| storage/ss_sample_store.c | 4 186 | 72 |
| transfer/ss_sample_transfer.c | 4 462 | 28 |
| bridge (3 módulos) | 5 094 | 0 |
| music (5 módulos) | 5 422 | 1 240 |
| ui (2 módulos) | 1 370 | 24 |
| **Total** | **23 228** | **1 812** |

Overlay: inerte idéntica al baseline. La imagen retenida, con **los 15 símbolos públicos**, pesa **449 872 B: +20 364 B** sobre 429 508 B. Se usa el 13 % del margen de imagen medido en F0 (152 056 B). Los verificadores upstream pasan: `.ram_text` sin llamadas, sin soft-double, RAM `.data+.bss` 80 052 de 98 304 B y pool 289 264 de 344 064 B.

Desde `aaf51cd`, ambos workflows son **bloqueantes**: falla si un módulo no compila, si falta un símbolo, si la imagen inerte difiere o si falla un verificador upstream. La guardia de precisión simple de host (`check_single_precision.sh`) corre siempre con gcc, porque su aproximación `-m32 -msoft-float` no es equivalente con clang. La verificación definitiva es esta sonda.

## Lectura de presupuesto
El margen de imagen medido en F0 es de 152 056 B ([budget.md](budget.md)). Lo compilado ocupa unos 12,6 KB antes de enlazar, con `-ffunction-sections`; el enlazador podrá descartar funciones no usadas. Esto no es la medida de la imagen final. Falta medir enlace, stack, tiempo por bloque y RAM de estado (`sizeof` en pi32v2) dentro del firmware real.

La imagen no enlaza los helpers de división de 64 bits del compilador. Desde `85f6c5c`, bridge, reloj y escalas usan `ss_div64.h` (desplazamiento y resta, hasta 64 iteraciones). Es aceptable en código de control, que corre por evento o por bloque, y queda prohibido en el camino por muestra.

## Camino al firmware (siguientes gates)
1. **Audio sin libc ni double** (cumplido en `2840ece`). Que la sonda compile los 15 módulos sin fallas y retirar `continue-on-error`.
2. **Overlay de aplicación** (enlace verificado; falta el adaptador). Crear `firmware/` con un adaptador que se enlace junto al `main.c` de NACHTFAHRT, compilado en CI con su `build.py`, sin modificar el submódulo, el loader ni las particiones. Primera meta: la imagen DEV enlaza, pasa los verificadores upstream (soft-double, `.ram_text`, MMIO, límites) y conserva el comportamiento del baseline con los módulos sin usar.
3. **Puntos de enganche.** Conectar el teclado del baseline a `ss_control`, el reloj de bloque a `ss_bridge_publish` y una capa de audio a `ss_safety_take` con `sample_voice`. Medir el peor tiempo de bloque con el contador del upstream.
4. **Emulador WASM** del upstream con los mismos módulos, para escuchar y para la paridad R14 antes de tocar el hardware.
5. **Prueba física humana.** El propietario instala la imagen DEV con el procedimiento upstream. No hay flasheo automático.
