# Presupuesto inicial — reservas y mediciones separadas

Referencia de diseño: NACHTFAHRT `5c3d69c4a04421cf4d06390e31eed0bf1271cf92`.
No usar cifras históricas de DUB-1/BERLIN como mediciones actuales.

## Límites estáticos comprobados en fuente
[app.ld](https://github.com/FartyPants/fm1-nachtfahrt/blob/5c3d69c4a04421cf4d06390e31eed0bf1271cf92/firmware/app.ld),
[build.py](https://github.com/FartyPants/fm1-nachtfahrt/blob/5c3d69c4a04421cf4d06390e31eed0bf1271cf92/tools/build.py),
[main_fm1.c](https://github.com/FartyPants/fm1-nachtfahrt/blob/5c3d69c4a04421cf4d06390e31eed0bf1271cf92/firmware/src/app/main_fm1.c).

| Recurso | Reserva o límite | Uso actual medido por SinteSerrano |
|---|---|---|
| Imagen XIP | 581564 B, origen virtual 0x02000120 | 429508 B; margen 152056 B |
| Código RAM de flash | 0x6000 B | pendiente |
| .data + .bss | 98304 B | 80052 B; margen 18252 B |
| Pool de buffers | 344064 B | 289264 B; margen 54800 B |
| Margen mínimo de pool en checker upstream | 8192 B | PASS; 46608 B por encima de ese piso |
| Stack usuario | 24320 B + guardia | high-water pendiente |
| Stack sistema | 7936 B + guardia | high-water pendiente |
| Audio DMA | 2 mitades x 256 frames x 2 canales x int32 = 4096 B | cálculo de declaración; ya incluido en secciones |
| Frecuencia de audio | 44100 Hz, estéreo | configuración fuente; no medición del DAC |
| Deadline por mitad | 256/44100 = 5804.989 µs | máximo real de render pendiente |

No sumar otra vez DMA o buffers ya incluidos en .bss/pool. La RAM total no es un único bloque disponible.
El checker upstream rechaza soft-double, overflow y llamadas desde código RAM a XIP; la sonda debe ejecutar esos checks sin omitir fallos.
La CPU es JieLi AC79/AC791N, target pi32v2 y FPU simple según código; no se usa toolchain ARM.

## Medición actual app-only

CI [47888276431](https://github.com/MaharBa264/SinteSerrano/actions/runs/47888276431), commit de sonda `0ae806be272cab015a8162c17fcfe363da0eee90`, job 146871224472: PASS, sin cambios en upstream. Log íntegro: [platform-app-success.log](evidence/platform-app-success.log). Ubuntu 24.04.5, imagen 20261129.29.1; toolchain JieLi 20260730.1, clang 4.0.1; SHA256 del archivo oficial verificado `a1545cddbc451a06bac43eb5cd96d831470c42a97c5c0b1f98879a20fc7647bd`.

Los verificadores originales aprobaron ausencia de soft-double, de llamadas desde .ram_text (1000 instrucciones), límites de imagen/RAM/pool y separación MMIO/HAL. Es build DEV app-only, sin loader, SDK ni paquete; no certifica CPU, stack, DAC ni variante física. RAMTEXT sigue sin desglose de bytes registrado; las instrucciones no son un tamaño en bytes.

## Samples: cálculos, no capacidades prometidas
- PCM16 mono 22050 Hz: 44100 B/s; 3 s requieren 132300 B.
- PCM16 estéreo 44100 Hz: 176400 B/s; 3 s requieren 529200 B.
- IMA/ADPCM4: aproximadamente 0.5 B por frame mono, más encabezados, alineación, metadata e índices.
- Un banco comprimido no elimina RAM para decoder, caché, voces/granos, cola USB y crossfade.
- Compartir fuente entre melodía/drone/paisaje evita duplicar el sample, pero cada voz requiere estado.
- No sumar bancos de ECHOFIELD y Felucca al mapa NACHTFAHRT: sus propietarios y reservas difieren.
- Los 132300 B de tres segundos PCM mono no caben en el margen pool medido de 54800 B; favorece evaluar fuente comprimida por XIP y cachés acotadas. Todavía no asigna región ni asegura CPU.

## Política de admisión propuesta
Conservar los límites upstream y no prometer polifonía, slots o duración hasta medir baseline.
Antes de ampliar voces: mapa de secciones propio, stack high-water, peor bloque y underruns en el UC25HQ80 objetivo.
Objetivo de ingeniería provisional: al menos 25% de margen temporal sobre el peor bloque de todos los escenarios (render <=4353 µs para este bloque), cero underruns durante >=60 min; debe confirmarse con medición y degradación musical acordada.
El 25% es una decisión de diseño del coordinador, no un resultado medido ni permiso para omitir capas R03.
Probar además importación/decodificación simultáneas, granular extremo, USB, cambio de escena y freeze.

## Sondas
- Host: workflow upstream-host-audit.yml. Sirve para corrección y renders; su CPU no se traduce a CPU del dispositivo.
- App pi32v2: upstream-app-audit.yml invoca generate/build_app/check/mmio_check del upstream sin alterar archivos; omite empaquetado, SDK y loader. Guarda símbolos y logs, no firmware instalable.
- El endpoint oficial de toolchain es mutable; la sonda ya exige el SHA256 observado y falla si cambia. F1 debe cerrar espejo/versionado y hashes de todas las dependencias.
- WASM: build y pruebas Node de emu/app PASS en [47888761527](https://github.com/MaharBa264/SinteSerrano/actions/runs/47888761527), Emsdk 6.0.13 fijado al commit 35659964bc2762fffec0d257997fb61475f765b7. [Log completo](evidence/platform-wasm-success.log). Lector de voz opcional ausente; no prueba USB/flash ni sesión interactiva de navegador.
- Paquete upstream DEV: build PASS en [47893074646](https://github.com/MaharBa264/SinteSerrano/actions/runs/47893074646), SDK resuelto y tres hashes coincidentes. [Log durable](evidence/platform-package-success.log). Imagen idéntica en tamaño al app-only; no se publicó instalador.
- Stack, CPU y pruebas físicas conservan gates propios; pruebas de actualización se registran separadas en validation.md.
