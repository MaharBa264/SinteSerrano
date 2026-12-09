# A03 — auditoría de audio, sampler y transferencia (F0)

Fecha: 2026-12-07. Responsable: sample_audio. Base SinteSerrano: `ea492ac0f163447bcb17f793b82807378b35afde`. Alcance: lectura de fuentes públicas y dos comprobaciones de helpers en Windows; sin implementación de firmware, flasheo, cambios de loader/particiones ni integración en main. Rama de entrega: `codex/f0-audio`.

## Resultado para el coordinador

ECHOFIELD ofrece el conjunto de audio más cercano a R08–R10 y un formato IMA con acceso aleatorio explícito; es candidato a proveedor de motor/codec MIT, sobre fm1-base/felucca-bsp MPL. Felucca ofrece un sampler por zonas con raíz y un editor de importación/grabación más directo para R06/R07/R13, pero su aplicación es GPL-3.0-only. Ninguno satisface todavía todos los requisitos de SinteSerrano: falta el manifest solicitado, editor español, pruebas integradas con las capas musicales y conservación de la muestra anterior durante un reemplazo fallido. No se recomienda cambiar la base musical solo por tener granular.

La recomendación de audio es evaluar primero la base musical elegida por el coordinador con el **codec por bloques y lectura compartida de ECHOFIELD**, manteniendo su HAL existente y sin copiar su mapa de flash. Alternativa: una base completa Felucca si su experiencia musical y presupuesto se validan, aceptando GPL y adaptando sampler/editor. No mezclar los dos motores completos antes de medir sus buffers y costo por bloque. Esta es una propuesta de F0, no un contrato de implementación aprobado.

## Revisiones fijadas y trazabilidad

| Proyecto | Commit auditado | Dependencias fijadas por gitlink |
|---|---|---|
| [ECHOFIELD](https://github.com/Philip-Bos/echofield-fm1/tree/005c76dad3ad19ce49c11f5e5d708f17d2d9565e) | `005c76dad3ad19ce49c11f5e5d708f17d2d9565e` | fm1-base `35a034849a5551be08e5c7de45295295fb6abb74`; su BSP `41a6e86d921f842243bd01a48111832f7e55b4e2` |
| [Felucca 1.8.4](https://github.com/hugelton/Felucca/tree/a099e112dafc1654127ad5c9e560257dd0d31159) | `a099e112dafc1654127ad5c9e560257dd0d31159` | Felucca-Engines `9a304aac5b2c29b14f38b8c7777f2dea5531bb92`; BSP `9670b5d34082700d0a7413eb6264abe1756c0ece` |
| [PHREAK](https://github.com/dagnazty/phreak-fm1/tree/a5b32b3c1ed9b4618fc6dfc0089ddec3646a615d) | `a5b32b3c1ed9b4618fc6dfc0089ddec3646a615d` | Antecedente derivado de SLOOP/Felucca; no se verificó cierre transitivo |
| [SLOOP 2.8.5](https://github.com/isod89/sloop-fm1/tree/bac9c05ea7627449405aa10e48da21d75b6c8c56) | `bac9c05ea7627449405aa10e48da21d75b6c8c56` | Antecedente; no se verificó cierre transitivo |
| [April OS](https://github.com/beashoko/april-os/tree/6b65734fad087a114773fae5f7e6c11410b00f6c) | `6b65734fad087a114773fae5f7e6c11410b00f6c` | El árbol público auditado contiene web/README/licencia, sin árbol fuente de firmware |

Se consultaron `GET /repos/{owner}/{repo}/commits?per_page=1`, luego `GET /git/trees/{SHA}?recursive=1` y archivos por SHA mediante GitHub plugin. Los árboles de los dos candidatos principales no vinieron truncados. [audio-inventory.json](evidence/audio-inventory.json) conserva URLs, SHA de commits y blobs de archivos leídos; evita depender de main móvil. No se descargaron WAV privados ni paquetes de firmware. La auditoría de fuentes no prueba que un binario publicado corresponda a ese código.

## ECHOFIELD: fuente, reproducción y granular

Referencias: [ef_dsp.h](https://github.com/Philip-Bos/echofield-fm1/blob/005c76dad3ad19ce49c11f5e5d708f17d2d9565e/app/dsp/ef_dsp.h), [engine.c](https://github.com/Philip-Bos/echofield-fm1/blob/005c76dad3ad19ce49c11f5e5d708f17d2d9565e/app/dsp/engine.c), [app.c](https://github.com/Philip-Bos/echofield-fm1/blob/005c76dad3ad19ce49c11f5e5d708f17d2d9565e/app/app.c), [DESIGN.md](https://github.com/Philip-Bos/echofield-fm1/blob/005c76dad3ad19ce49c11f5e5d708f17d2d9565e/DESIGN.md).

- `EF_SR=44100`; subbloques `SUB=64`; fuente mono IMA ADPCM EFB1 a 8–48 kHz. El editor ofrece 32000/22050/16000/11025 Hz.
- Cada bloque guarda estado de decoder antes de 256 frames (predictor int16 LE, índice y reservado), seguido de 128 bytes de nibbles: 132 bytes. 29 bloques/sector dan 3828 bytes y 7424 frames. Un bloque se puede decodificar sin recorrer desde el inicio: adecuado para seek y granular. No es un contenedor WAV IMA estándar.
- `grain_t` guarda una caché de 257 PCM16 por grano; `grain_load`/decoder usan el estado del bloque. `EF_MAX_GRAINS=32`, `EF_MAX_NOTES=8`. Una fuente activa global y un pool de granos global: seis capas con fuentes simultáneas requieren adaptar el contrato; no basta asignar seis IDs.
- `spawn` calcula `step=2^(semitonos/12)*src->rate/44100`; posición Q20.12, ventanas Q15 e interpolación. Limita paso a 1/64..4 y carga agregada `LOAD_MAX=56`. Cambia duración y formantes; no es pitch shift independiente del tiempo. La interpolación y el control de tono no demuestran antialias de calidad para transposición ascendente.
- `app.c` convierte notas MIDI a desplazamiento respecto de 60 (líneas 705/710). C4 reproduce la altura original; el directorio `bank_slot_t` contiene nombre, frames, rate, flags, CRC y mapa de sectores, **sin raíz MIDI ni cents por muestra**. El usuario puede mover PITCH, pero eso no sustituye R07/manifest.
- Seis modos CLOUD/DUST/TAPE/BLOOM/PULSE/DRIFT; densidad, tamaño, centro, dispersión, dirección, ventanas y ganancia según solapamiento. LATCH sostiene acordes; las notas se distribuyen entre granos (`note_pitch`). Los granos permanecen dentro de START/END; esto no equivale a un loop PCM con crossfade persistido en frames.
- Tape, SVF/drive, delay, reverb FDN, shimmer y freeze existen. Delay/reverb/shimmer funcionan a media tasa (22050 Hz); granos y salida a 44100. Se ejecutan hot loops desde RAM, con tablas del decoder en RAM y trabajo repartido entre dos cores. La reducción automática de granos evita sobrecarga; su degradación debe acordarse para SinteSerrano.

## ECHOFIELD: banco, protocolo y editor

Referencias: [bank.c](https://github.com/Philip-Bos/echofield-fm1/blob/005c76dad3ad19ce49c11f5e5d708f17d2d9565e/app/bank.c), [proto.c](https://github.com/Philip-Bos/echofield-fm1/blob/005c76dad3ad19ce49c11f5e5d708f17d2d9565e/app/proto.c), [efproto.js](https://github.com/Philip-Bos/echofield-fm1/blob/005c76dad3ad19ce49c11f5e5d708f17d2d9565e/companion/lib/efproto.js), [efcodec.js](https://github.com/Philip-Bos/echofield-fm1/blob/005c76dad3ad19ce49c11f5e5d708f17d2d9565e/companion/lib/efcodec.js), [samples.js](https://github.com/Philip-Bos/echofield-fm1/blob/005c76dad3ad19ce49c11f5e5d708f17d2d9565e/companion/samples.js).

`BANK_NSEC=92`, sectores de 4096 bytes, `BANK_SLOTS=16`: 368 KiB físicos de banco, no 368 KiB de PCM. Máximo teórico de frames del banco 683008 (30,98 s a 22050 Hz), sujeto a redondeo de cada muestra y espacio ocupado. No extrapolar slots/duración a SinteSerrano. La fuente lee flash por XIP; no carga la muestra completa en RAM. Se excluyen bytes 0xF00–0xF07 para que un sector de audio no se confunda con un registro de actualización.

El directorio es un objeto store con versión/generación y copia segura del store; cada sector guarda trailer y CRC32, y el arranque verifica payloads. `bank_write` valida slot, tamaño mínimo 512 frames, rate y espacio; lee de vuelta los sectores escritos. **En un reemplazo borra primero la referencia de la muestra anterior y guarda el directorio** (líneas 283–287). Solo después escribe, verifica CRC y publica la nueva. Un fallo evita tocar audio parcial pero puede dejar el slot vacío. Por ello no cumple conservar la muestra anterior exigido en SAMPLER: hace falta copy-on-write con espacio reservado o dos slots con publicación atómica; requeriría presupuesto y contrato antes de implementar.

USB usa SysEx de fm1-base, protocolo ECHOFIELD versión 1, comandos 0x70–0x7F. HELLO negocia información, DIR enumera, UPLOAD hace que el dispositivo pida bloques de hasta 512 bytes, READ exporta, ERASE/RENAME y STATS completan operaciones. La trama lleva checksum de suma; el payload total y sectores CRC32. No confundir checksum de trama con CRC de bloque. `EfLink.exclusive` serializa intercambios; ask tiene 3 intentos/1500 ms. Upload reenvía cabecera hasta tres veces antes de la primera solicitud, detecta desconexión y 15 s sin datos; confirma final mediante UP_OK/UP_FAIL y ACK. No se observó comando explícito de cancelación de upload en ese API.

Editor estático: archivo vía parser WAV o `decodeAudioData` del navegador, mezcla a mono, recorte, normalización, cambio de tasa, preescucha del ADPCM exacto, transferencia, exportación WAV y backup. Grabación de entrada en navegador y resample interno presentes. No hay detección de fundamental/raíz/cents en el editor de samples inspeccionado; interfaz y manual en inglés, no español. MP3 depende del decoder del navegador, no de un codec MP3 en firmware. Emulador usa el mismo C compilado a WASM, pero hay que probar paridad de persistencia/USB y costos de la variante final.

## Felucca: sampler, granular, importador

Referencias: [eng_sample.c](https://github.com/hugelton/Felucca/blob/a099e112dafc1654127ad5c9e560257dd0d31159/firmware/src/eng_sample.c), [eng_grain.c](https://github.com/hugelton/Felucca/blob/a099e112dafc1654127ad5c9e560257dd0d31159/firmware/src/eng_grain.c), [sampleio.py](https://github.com/hugelton/Felucca/blob/a099e112dafc1654127ad5c9e560257dd0d31159/tools/sampleio.py), [editor.html](https://github.com/hugelton/Felucca/blob/a099e112dafc1654127ad5c9e560257dd0d31159/web/editor.html), [EDITOR_PROTOCOL.md](https://github.com/hugelton/Felucca/blob/a099e112dafc1654127ad5c9e560257dd0d31159/web/EDITOR_PROTOCOL.md).

`SAMPLE` usa IMA ADPCM continuo con zonas; cada zona lleva offset, frames, loop start/end, tasa Q16 relativa a 44100, raíz en 1/16 semitono, estado del decoder al loop, rango de teclas y flag loop. `sample_render` combina pitch de nota, tune y raíz, interpola linealmente y limita a +3 octavas para acotar decodificación. `sample_next` restaura predictor/índice al volver al inicio del loop: conserva estado de codec pero no crea por sí solo crossfade de la señal. El generador de samples de fábrica hace crossfade de sustain; no asumir igual suavidad en samples propios.

Tres slots `SMP_USER_SLOTS=3`, base 0xA0000, tamaño 0x14000 (80 KiB) cada uno; header publicado 480 bytes dentro de reserva de 512. Hasta 16 zonas por slot. `sampleio.user_slot` produce 22050 Hz, raíces enteras convertidas a root*16, CRC32 y datos IMA. Capacidad de datos 81408 bytes, unos 7,38 s agregados por slot a esa tasa. El uploader inspeccionado publica zonas one-shot, looped=0. Tener campos de loop en firmware no significa que este editor de upload resuelva loop de drone.

`sampleio.detect_hz` implementa YIN sobre 3000 frames a partir de 0,15 s, y permite raíces manuales por nombre/nota. El editor web graba con getUserMedia, desactiva procesados de micrófono, recorta formas de onda, normaliza y decodifica audio compatible con el navegador. Se observaron textos inglés/japonés; falta español y contrato explícito de confianza/sin tono/cents del manifest SinteSerrano.

GRAIN reutiliza SAMPLE/slots XIP sin copiar la fuente: `GR_SEG=256`, índice de predictor/step construido incrementalmente (1024 entradas/parte), ventanas reverse de 128 frames. `GR_POLY=3`, `GR_NG=12` por parte, SIZE 10–390 ms, DENS 1–98/s, Hann, normalización según solapamiento, lectura máxima 2 frames fuente/frame salida y presupuesto agregado de decodificación 8. Crear índice puede demorar la disponibilidad del material; el comentario upstream cita ~60 ms por zona de 1 s y ~0,7 s para 24 zonas, cifras no medidas aquí. Cuatro partes y presupuesto de voces compartido no equivalen a las seis capas requeridas sin diseño de asignación.

`eng_adpcm.c` es un motor distinto, BRR/SNES (snes_spc), no el IMA del sampler. Está desactivado por defecto (`FELUCCA_ADPCM=0`) y añade dependencia LGPL-2.1-or-later; no conviene activarlo para resolver R06/R09. SEA no aparece en los formatos de estas dos implementaciones: evaluar su seek/CPU separadamente, no asumir equivalencia con IMA.

### Transferencia y persistencia Felucca

[editor.c](https://github.com/hugelton/Felucca/blob/a099e112dafc1654127ad5c9e560257dd0d31159/firmware/src/editor.c) implementa SMP_BEGIN/WRITE/END/ERASE/INFO (11–15). BEGIN borra sector de header e invalida el slot; WRITE acepta bloques de hasta 256 bytes, offsets alineados y límites de slot; END comprueba header y CRC de datos antes de publicar. Las zonas se validan antes de permitir reproducción. Repetir END con header idéntico es idempotente. Hay respuestas de estado y el editor trabaja de a un intercambio; falta demostrar cancelación/reintentos y reset en cada punto con la variante final.

**SMP_BEGIN destruye la referencia anterior antes del commit**: el mismo gap R12 que ECHOFIELD. Settings/proyectos usan A/B y CRC, pero los slots de samples no heredan esa transacción. [slice_store.c](https://github.com/hugelton/Felucca/blob/a099e112dafc1654127ad5c9e560257dd0d31159/firmware/src/slice_store.c) guarda slices MAN en el último sector del slot solo si quedan <=77312 bytes ADPCM; un corte puede perder slices (CRC inválido), sin convertirlos en sample corrupto válido. Es un registro único, no una segunda copia.

## Plataforma, flash y RAM: presupuestos, no mediciones locales

Ambos son FM-1/JieLi AC791N pi32v2 (upstream describe 360 MHz), con BSP específico, display 240x240 y USB MIDI/audio. El propietario confirmó datos de sus pruebas del 2026-11-30: flash UCUN UC25HQ80, JEDEC 0xB36014, 1 MiB, Chip Key 0x980F, firmware original V015 y M-Bootloader 2.4-395e6cc, además de compilaciones e instalaciones satisfactorias de Felucca y NACHTFAHRT v1.0.2. [hardware.md](hardware.md) registra esa evidencia histórica aportada, sin logs ni SHA de binarios adjuntos; no es una identificación repetida ni una prueba nueva en esta sesión. La revisión PCB pendiente no bloquea. Felucca README documenta soporte UC25HQ80 a partir de 1.8.2; ECHOFIELD lo anuncia desde 0.2.10. Quedan el mapa final, el presupuesto medido y la validación del futuro binario SinteSerrano; estos antecedentes no autorizan escritura.

| Aspecto | ECHOFIELD (su versión) | Felucca 1.8.4 |
|---|---|---|
| Audio nominal | 44100 Hz; FX parte a 22050 | FS 44100 nominal; audio.c documenta DAC TIMER4 24 MHz/544 = 44117,6 Hz; USB 44100/48000 con SRC |
| Enlace RAM | fm1-base: .data/.bss 96 KiB, pool 336 KiB, .ram_text hasta 32 KiB | .data/.bss 72 KiB, pool 360 KiB, .ram_text 24 KiB |
| Banco muestras | 92 sectores/368 KiB, distribuidos por bitmap | 3*80 KiB en 0xA0000–0xDBFFF |
| App física declarada | 0x04000–0x93000, 585728 bytes físicos; límite linker XIP 581564 bytes | slot de app hasta 0x93000; linker XIP 0x8DFBC bytes |
| Store/otras regiones | store 0xD8000–0xDFFFF; settings desde 0xFC000 | proyectos 0x97000–0x9EFFF; patches 0x9F000/0xFE000; presets 0xDC000–0xDFFFF; settings desde 0xFC000 |
| Staging / regiones reservadas | 0xE0000–0xE4FFF; banco XDATA 0x93000–0x96FFF y 0xE5000–0xFBFFF | staging 0xE0000–0xE4FFF; autosave 0xE5000/0xE6000; voice bank 0xE7000 |

Rangos en tabla con extremos inclusivos donde se escribe FFF; no trasladar ninguno a otro upstream. [fm1-base app.ld](https://github.com/charlesvestal/fm1-base/blob/35a034849a5551be08e5c7de45295295fb6abb74/device/app.ld) permite una imagen XIP expandida mayor que el slot y comprueba el tamaño de carga empaquetada; el tamaño linker por sí solo no indica espacio físico libre. [Felucca app.ld](https://github.com/hugelton/Felucca/blob/a099e112dafc1654127ad5c9e560257dd0d31159/firmware/app.ld), [storage.c](https://github.com/hugelton/Felucca/blob/a099e112dafc1654127ad5c9e560257dd0d31159/firmware/src/storage.c) y [BSP flash.h](https://github.com/hugelton/felucca-bsp/blob/9670b5d34082700d0a7413eb6264abe1756c0ece/chip/fm1_flash.h) son las fuentes de los límites.

Estimación estática ECHOFIELD, suponiendo int16=2 y float=4: tape 8192 B, delay 88320 B, shimmer 8192 B, FDN 44480 B, allpass 2816 B, seed 30624 B y resample 57420 B = **240044 B**; 32 grain_t estimados a 572 B = 18304 B adicionales. Esos elementos del pool suman ~252,3 KiB; faltan canvases, buffers de plataforma, protocolos y otras estructuras. No es RAM libre ni medición de ELF/stack. Felucca gr_part_t calculado para punteros/enteros de 32 bits: ~7016 B por parte (~27,4 KiB para cuatro), dentro de memoria compartida de engines; no sumarlo dos veces sobre la unión de motores. Falta mapa ELF de ambos, watermarks y margen de peor caso.

[HARDWARE_TESTS.md ECHOFIELD](https://github.com/Philip-Bos/echofield-fm1/blob/005c76dad3ad19ce49c11f5e5d708f17d2d9565e/docs/HARDWARE_TESTS.md) registra resultados upstream en una unidad (2026-11-01): render pico 1674–2453 us/5805 us en seis modos y 3138 us (54%) con acorde de cuatro notas, sin xruns en esos escenarios. Son resultados del autor, de código 0.2, no benchmark local ni garantía del SHA actual. El mismo documento señala bloques USB de 256 frames empalmados en grabación y una limitación de amplitud estéreo con auriculares; mantener regresiones de DC, shimmer, USB y salida cargada.

## Licencias y origen de muestras

- [ECHOFIELD LICENSE](https://github.com/Philip-Bos/echofield-fm1/blob/005c76dad3ad19ce49c11f5e5d708f17d2d9565e/LICENSE): MIT, Philip Bos. [LICENSING](https://github.com/Philip-Bos/echofield-fm1/blob/005c76dad3ad19ce49c11f5e5d708f17d2d9565e/LICENSING.md): app/engine/codec/tools/companion MIT; factory CC0, sintetizados mediante generador ECHOFIELD R36S; fm1-base/BSP y archivos vendor/emulador MPL-2.0; SDK Apache-2.0; fuentes OFL. El generador R36S externo y binarios .efs no fueron comparados: la declaración de origen existe, queda cerrar hashes de assets elegidos.
- [Felucca LICENSING](https://github.com/hugelton/Felucca/blob/a099e112dafc1654127ad5c9e560257dd0d31159/LICENSING.md): aplicación GPL-3.0-only; engines MIT y BSP MPL; DaisySP/Rings MIT; msfa Apache-2.0; snes_spc LGPL-2.1-or-later opcional; Inter Tight/DotGothic16 OFL; Fukiai MIT; SDK Apache-2.0. Preservar avisos y fuentes correspondientes de todo componente realmente distribuido. No copiar un archivo GPL de Felucca dentro de una app pretendidamente MIT sin revisar la licencia resultante.
- [ATTRIBUTION Felucca](https://github.com/hugelton/Felucca/blob/a099e112dafc1654127ad5c9e560257dd0d31159/assets/samples-cc0/ATTRIBUTION.txt) identifica archivos piano Kawai C1–C5 y sax de VCSL, flautas de VSCO-2-CE; son recortes iniciales (~400 KB) obtenidos 2026-10-02. No son necesariamente byte a byte el WAV completo original.
- Se verificaron repos primarios: [VCSL LICENSE CC0](https://github.com/sgossner/VCSL/blob/c1ea7bcc3c7309650ab0da9d15c9cd1fbc4a4c7e/LICENSE) y [VSCO-2-CE LICENSE CC0](https://github.com/sgossner/VSCO-2-CE/blob/440300901dfe9275fd84e0b7763af1f8443ae62e/LICENSE). Árbol VCSL contiene Kawai C3 `2449d26c97873705e234ad85b94e0c651018d4a5` y C6 `38e2ea4d854e7ccb211981e664337d9ed551e95e` (blobs originales). Eso prueba existencia/procedencia documental, no igualdad con los recortes ni trazabilidad de un piano SEA de otro firmware.
- No se importó audio al repositorio. Para F1/F3 elegir fixtures generados o CC0 individuales con origen, hash y transformación registrada.

## Antecedentes de importación

**SLOOP:** [README](https://github.com/isod89/sloop-fm1/blob/bac9c05ea7627449405aa10e48da21d75b6c8c56/README.md) documenta editor con CHOP de grabaciones largas, loops/loop+tail, cruces por cero, WAV smpl, kits propios, backup y textura. Es referencia útil de UX para loops y fuente compartida. Su [LICENSING](https://github.com/isod89/sloop-fm1/blob/bac9c05ea7627449405aa10e48da21d75b6c8c56/LICENSING.md) conserva código GPL-3.0-only y textos de assets Hügelton con derechos reservados/condiciones pendientes, aunque declara no incluir su sample pack y sustituir samples por CC0. No heredar assets solo porque estén en el repo ni trasladar cambios posteriores de licencia de Felucca a este SHA.

**PHREAK:** [README](https://github.com/dagnazty/phreak-fm1/blob/a5b32b3c1ed9b4618fc6dfc0089ddec3646a615d/README.md), [smpedit_save.c](https://github.com/dagnazty/phreak-fm1/blob/a5b32b3c1ed9b4618fc6dfc0089ddec3646a615d/firmware/src/smpedit_save.c) y [usbstick.c](https://github.com/dagnazty/phreak-fm1/blob/a5b32b3c1ed9b4618fc6dfc0089ddec3646a615d/firmware/src/usbstick.c): editor local de muestras, reverse/trim/fades/loop/normalización, resample y grabación web; reutiliza RAM del delay como staging y suspende esa función mientras preescucha. Importador USB host lee FAT32/WAV PCM 8/16/24/32 mono/estéreo, remuestrea a 22050 e IMA. Los comentarios del importador todavía hablan de slots 80 KiB, mientras README describe seis slots y menor duración: no usar esa cifra como contrato. Su [LICENSING](https://github.com/dagnazty/phreak-fm1/blob/a5b32b3c1ed9b4618fc6dfc0089ddec3646a615d/LICENSING.md) conserva el mismo riesgo de assets que SLOOP. No se probó USB host ni disponibilidad de alimentación física.

**April OS:** [README](https://github.com/beashoko/april-os/blob/6b65734fad087a114773fae5f7e6c11410b00f6c/README.md) declara fork GPL de Felucca, 32 espacios de 3 s y puente micrófono del ordenador/teléfono. Su [LICENSE raíz](https://github.com/beashoko/april-os/blob/6b65734fad087a114773fae5f7e6c11410b00f6c/LICENSE) dice MIT: hay una contradicción de alcance con el README que debe resolverse antes de reutilizar. [index.html](https://github.com/beashoko/april-os/blob/6b65734fad087a114773fae5f7e6c11410b00f6c/index.html) contiene getUserMedia/AudioContext/setSinkId y decodeAudioData; no se verificó compatibilidad móvil. El árbol de 9 blobs no incluye fuentes C/H/build del firmware; no permite verificar esas capacidades, formato, presupuesto o construirlo. No candidato de baseline reproducible sin obtener fuentes correspondientes de la versión distribuida y aclarar licencias. La grabación vía navegador es antecedente de UX, no permiso para reutilizar un binario opaco.

## Cobertura y gaps R06–R16

“Existe” significa identificado en fuente, no aceptación del producto.

| Requisito | ECHOFIELD | Felucca | Gate SinteSerrano pendiente |
|---|---|---|---|
| R06 importar sin reflashear | Banco/UPLOAD | Slots/SMP_BEGIN/WRITE/END | Desconexión, reinicio y reproducción en variante real |
| R07 sampler afinado | C4 fija, pitch; sin raíz/cents por sample | Zonas con raíz 1/16 st; YIN y raíz manual | Manifest, confianza/sin tono, tonos patrón ±12 y antialias |
| R08 drone/loop/acorde | Granular/latch/acordes | SAMPLE loop y polifonía; upload one-shot | Crossfade de sample propio, continuidad de acordes, render/escucha |
| R09 granular | 32 granos compartidos, source global | 12 granos y 3 voces por parte, índice incremental | CPU/RAM con las seis capas, límites/ganancia |
| R10 efectos | Cadena completa identificada | Filtros/delay/reverb; no cadena R10 completa verificada | Shimmer/freeze y UI en motor elegido, clipping/DC |
| R11 escenas originales | Sus factory no son las escenas de producto | Sus presets no son las escenas de producto | Seis escenas y aprobación musical humana |
| R12 persistencia | CRC/store; reemplazo puede perder anterior | CRC/A-B ajustes; BEGIN pierde sample anterior | Copy-on-write, recuperación, corrupción/corte de commit |
| R13 editor español | Importar/grabar/trim/transferir; falta raíz | Importar/grabar/trim/raíz/transferir | Español, afinación fina/loop, protocolo versionado y cancelación |
| R14 emulador/manual | WASM del motor y manual inglés | WASM; no emula USB ni user slots según BUILDING | Paridad documentada, manual español |
| R15 hardware exacto | Soporte declarado de dos flash | UC25HQ80 reconocido >=1.8.2 | Objetivo UC25HQ80 y builds previos confirmados por propietario ([evidencia histórica](hardware.md)); faltan mapa/presupuesto final y validación del binario SinteSerrano. PCB pendiente no bloquea |
| R16 reproducción/licencias | Pins/build/tests publicados, MIT+MPL | Pins/build/tests, GPL+componentes | Build propio, hashes, cierre de fuentes/licencias/assets |

## Comprobaciones ejecutadas, límites y siguiente acción

[Audio smoke y registro](evidence/audio-validation.md) conserva entorno, comandos y salidas: Node 24.19.0, Python 3.12.10, Windows/PowerShell. ECHOFIELD efcodec pasó CRC32, encode/decode y roundtrip WAV para 512/7424/7425/22050 frames. Felucca sampleio pasó YIN del seno generado 440 Hz (resultado 440,085035 Hz), formato/CRC del slot y rechazo de oversize. Son pruebas de helpers JS/Python, **no** ejecución de las suites completas, comparación C/JS, motor en tiempo real ni prueba de afinación del hardware. No se generaron muestras privadas.

`Get-Command node, python, gcc, clang, cc, bash, emcc` encontró Node/Python y bash.exe de Windows, sin compilador C/emcc en PATH. El coordinador audita WSL/Git; se recibió su bloqueo de WSL y de mutaciones .git. No se elevó ni instaló software. No se ejecutó build firmware, host C ni emulador: quedan pendientes. Un error de lectura inicial buscó ROADMAP.md en raíz; se corrigió a docs/ROADMAP.md. Un intento de codificar base64 con btoa en functions falló; no afectó archivos y se reemplazó por ejecución inline con quoting literal PowerShell.

Comandos upstream a ejecutar en entorno local reproducible y autorizado, con repos/submódulos en los SHAs anteriores:

- ECHOFIELD: `tools/run_tests.sh`; `python3 tools/build.py app`; `python3 tools/build.py app --host`. El build/release requiere toolchain JieLi/SDK y dependencias Python/Node; no ejecutar release/flasher para medir baseline.
- Felucca: `./build.sh`; `tests/run_tests.sh`; `web/emu/build.sh`. Linux x86-64 nativo, macOS mediante Docker según BUILDING; Emscripten para WASM. El emulador omite USB/audio MIDI out/editor y slots propios, por lo que no cierra R06/R12/R13.
- Guardar SHA, versiones, stdout/stderr, ELF/map/secciones, tamaños de sample y CPU por bloque con transferencias; luego pruebas de 60 min y escucha/medición humana en F6. Primero obtener baseline sin modificar funciones.

Pendientes inmediatos del especialista para F1/F3: medir ELF y stack; acordar source/manifest con raíz/cents/loops; definir transacción de reemplazo que mantenga el sample anterior sin tocar regiones no auditadas; probar codec/seek con fixtures generados y límites; prototipo offline de afinación y loop antes de USB. La integración/selección de base y STATUS quedan al coordinador.


## Auditoría delta A09 de referencias (2026-12-09)

Clones temporales fuera del repo (WSL `~/upstream-audit/`), sin ejecutar scripts ni builds upstream y sin copiar código. Comandos: `git clone`, `git log 005c76d..HEAD`, `git diff --stat`, `git diff` de archivos tocados, `git rev-parse HEAD:<ruta>`, `git ls-remote --tags`.

**ECHOFIELD** ([repo](https://github.com/Philip-Bos/echofield-fm1)): lock `005c76dad3ad19ce49c11f5e5d708f17d2d9565e` (2026-11-17) → `main` `5ad3e187d47e012c4b947c89f769103f5edf5359` (2026-12-08). Delta: **un commit**, "MIDI: Bank Select (CC 0) changes nothing; the oracle follows a MIDI clock". 9 archivos, +112/−7: `CHANGELOG.md`, `app/app.c` (CC 0 deja de mapear parámetros sin CC propio; `app_expect` acepta `p.KEY`), `app/dsp/ef_dsp.h` (`meter.oracle_moves`), `app/dsp/engine.c` (el oráculo cuenta negras del clock MIDI externo y cae en compás desde 4 tiempos), tests `dsp_test.c`, `midi_cc.txt`, `recording_test.mjs`, `companion/manual.js`, `tools/run_tests.sh`. **Sin cambios** en transferencia ni almacenamiento (`app/proto.c` blob `2be2e8e25f0015aab5d83fe69d938e81359361db`, `companion/lib/efproto.js` blob `5d1a7a6b9275dc939cfd48866e63dcf43f511716`, último cambio en `27feb2d` 0.2.10), banco, codec ni granular; submódulo `base` sigue en `35a034849a5551be08e5c7de45295295fb6abb74`. `LICENSE` (MIT, Philip Bos) y `LICENSING.md` sin diff.

Reutilizable para F3/F4: nada nuevo de código de transferencia. Como ideas de diseño (no código): que CC 0 no toque parámetros es una regla útil para el mapeo MIDI de SinteSerrano (#8 upstream), y el oráculo cuantizado a negras/compases del clock externo es antecedente para que capas generativas sigan un clock entrante (compete a music_engine/coordinador). El código es MIT, compatible con GPL-3.0-only conservando aviso de copyright y permiso; no se importó nada. La lectura previa de `proto.c`/`efproto.js` (UPLOAD por pull de 512 B, checksum de suma por trama, sin CANCEL, invalidación antes de publicar) sigue vigente y motivó las diferencias de SSXF ([f3-transfer](f3-transfer.md)): CRC32 por marco y bloque, CANCEL explícito, reemplazo A/B que conserva la anterior.

**Felucca** ([repo](https://github.com/hugelton/Felucca)): sin tag nuevo. Tag más reciente `v1.8.4` (objeto `814e1bd5e57bc7e712f6dea42288f0d256a14916`) → commit `a099e112dafc1654127ad5c9e560257dd0d31159` (2026-11-27), que es también la punta de `main`. Delta nulo; licencia GPL-3.0 sin cambios.

Propuesta al coordinador para `upstreams.lock.json` (no aplicada): ECHOFIELD puede quedar en `005c76d…` porque el delta no afecta audio/transferencia; si se actualiza, usar `5ad3e187d47e012c4b947c89f769103f5edf5359` con nota "delta MIDI CC0/oráculo, sin cambios de transferencia". Felucca: el campo `ref` dice `1.8.4` pero el tag real es `v1.8.4`; corregir a `"ref": "v1.8.4"` manteniendo el commit.

## F3 transferencia SSXF v1.0 (A09-transfer)

Protocolo, receptor C, emisor web, vectores dorados, evidencia y riesgos en [f3-transfer.md](f3-transfer.md). Resultado host: `transfer: groups=14 checks=813 failures=0` normal y con ASan/UBSan; fuzz 100k marcos sin respuestas malformadas; Node 14/14 en transfer y 58/58 en la suite web. No hay prueba física ni transporte USB/SysEx real.

## F3 ruta de audio en punto fijo (A09-fixed)

El cursor y la voz ya no usan doble precisión, libm ni `math.h`/`string.h`. La fase es `source_frame` + fracción Q0.32, el paso es Q32.32 y se calcula con tablas enteras Q1.31 y división larga de 128 bits. Las muestras y la envolvente van en float simple. Detalle, cotas y evidencia en [f3-fixed-point.md](f3-fixed-point.md). Resultados host:
- error de frecuencia medido ≤ 0,000074 cents;
- deriva en 10 min ≤ 0,047 frames (aritmética) y ≤ 0,0027 frames (render real);
- costura de loop idéntica a 01a9ee5;
- `tests/audio/check_single_precision.sh` sin helpers `df`/`di3`.

El preview cambia a `985cc414…44855`: difieren 21 muestras, en 1 LSB como máximo. No hay prueba en hardware.

## F3 manifest persistido schema v2 (A09-manifest)

El registro del almacén simulado persiste ahora asset_id, nombre, raíz (MIDI y cents), modo tonal, loop, formato y generación previa. Usa un layout LE canónico de 112 B con CRC, lee registros v1 sin manifest y valida límites antes de escribir y al montar. `ss_sample_transfer_committed` lee del almacén, así que el manifest sobrevive a mount/reinicio. Detalle en [f3-manifest-v2.md](f3-manifest-v2.md). Resultados host:
- store 17/1702;
- transfer 15/845;
- web 58/58.

`src/storage` y `src/transfer` ya no incluyen `string.h`: usan `src/platform/ss_mem.h`, copiado de `3f36a28`.
