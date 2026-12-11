# Muestra USB en el teclado DEV

Estado de trabajo del 10/12/2026. Implementación en `codex/usb-samples-dev` `0dc4b7dbe160ed55f4ae83855aa479de3ced7c76`, árbol `5a7e0ace8c91495692e8c5c4ad8ca68e7785a65a`, sobre `develop` `c991797beb2ad66ff3949ab3f209896e528b36de`. El upstream NACHTFAHRT permanece en `5c3d69c4a04421cf4d06390e31eed0bf1271cf92`. Este documento distingue los resultados ejecutados de la evidencia física pendiente.

## Recorrido y propiedad

La app envía WAV PCM16 mono y manifest mediante `sendSample` por SSXF. El endpoint C publica la generación completa en uno de dos bancos RAM. Main es dueño exclusivo de `ss_sample_store`, `acquire`, `view` y `release`; estas operaciones pueden recorrer el PCM para calcular CRC. Prepara descriptor de fuente, raíz, cents, loop y envolvente, adquiere lease y sólo entonces publica un token de 32 bits al dueño de audio. El render adopta el token al inicio de un bloque y usa la selección nueva para futuros NOTE_ON. La voz que ya estaba sonando conserva el banco anterior hasta finalizar o recibir pánico. Audio confirma token y máscara de bancos aún referenciados. Main libera un lease anterior sólo después de ese ACK y de que la máscara ya no lo incluya.

El banco viejo ocupado impide que una tercera carga lo sobrescriba: BEGIN responde BUSY y la app puede reintentar tras el fin de la nota. Una desconexión USB descarta la transferencia incompleta, mientras el descriptor, la voz y sus leases permanecen. La muestra sintética sigue siendo el sonido del banco DEV antes de la primera carga. Este banco toca sólo la voz lead monofónica; todavía no mezcla las seis capas del producto.

El enlace registra `last_store_result` y `last_audio_result` ante fallos de preparación. Si la adquisición de lease falla transitoriamente después de FINISH, main reintenta la publicación del descriptor cada 100 ms. El ACK de FINISH confirma que el almacén publicó la generación, no que audio ya la adoptó: una indicación editorial de esa segunda condición requiere ampliar STATUS/capacidades. Con los dos lectores actuales del enlace, el agotamiento de las ocho leases sólo aparece por consumidores adicionales o un estado anómalo.

El contrato se implementa en `firmware/ss_dev_sample_link.{h,c}` y `ss_dev_voice`/`ss_dev_vertical`. El staging `tools/dev_vertical.py` adjunta el link después de inicializar el renderer. El bucle CDC de `firmware/ss_dev_usb_cdc.inc` reclama leases en main y publica el descriptor tras completar una trama RX. `tests/firmware/usb_wasm_port.c` hace el mismo traspaso dentro del puerto serial simulado. El upstream fijado se conserva sin ediciones.

## Pruebas ejecutadas

La prueba C cubre frontera de bloque, afinación desde manifest, sustain y release de A durante publicación de B, rechazo de C con A en uso, liberación, robo, fin natural, pánico, desconexión, ACK obsoleto y errores. En Ubuntu 24.04 pasaron **9 grupos y 403 checks** con GCC 13.3.0 y con Clang 18.1.3 bajo ASan/UBSan. El estado host del link mide 328 B, la voz 288 B y un descriptor 104 B. [CI host](https://github.com/MaharBa264/SinteSerrano/actions/runs/48548449417).

La prueba WASM usa el emisor real de la app para cargar A en dos instancias del emulador. Sólo una recibe B durante sustain. El audio de A permanece **idéntico frame a frame** en ambas, antes y después del reemplazo. Re4 en el siguiente ataque usa B y se midieron **293,661 Hz**; Do4 de A midió **261,629 Hz**. Una tercera carga recibe BUSY mientras A suena y se acepta al apagarla. C se distingue de B por su amplitud además de su afinación; pánico silencia y permite reataque. La regresión previa de una hora simulada conservó sus 4 043 ráfagas y 127 reataques. Emscripten 6.0.13. [CI WASM](https://github.com/MaharBa264/SinteSerrano/actions/runs/48548449417).

El overlay pi32v2 enlazó la aplicación DEV de **393 048 B**, con `.data+.bss` **76 296/98 304 B** y pool **157 328/344 064 B**. El estado USB mide 19 360 B en el objetivo, y el link suma aproximadamente 356 B de `.data+.bss` respecto del candidato USB anterior. Pasaron el chequeo de `.ram_text` y ausencia de rutinas soft-double. La imagen inerte sigue idéntica al baseline; SHA-256 de la aplicación DEV `6620d5d1b6908b46cd776c6e4de4c27b8368df4d41f083bb8c9717a87dfe7d88`. [CI pi32v2](https://github.com/MaharBa264/SinteSerrano/actions/runs/48548449501).

Las 81 pruebas web pasaron en Ubuntu, sin fallos ni skips. [CI web](https://github.com/MaharBa264/SinteSerrano/actions/runs/48548450075). En Windows pasaron `node --check` de ambos tests JS, las mismas 81 pruebas web y 24 pruebas del orquestador con 2 omisiones de symlink propias de Windows. `python -m py_compile tools/dev_vertical.py tools/firmware_overlay.py tools/dev_usb_samples.py` terminó con código 0. No hay C/emcc locales y WSL devolvió `Wsl/E_ACCESSDENIED`; las pruebas C y WASM citadas se ejecutaron en CI. [Extractos, comandos y hashes](evidence/usb-keyboard-dev.log).

Pasó la [regresión completa del baseline](https://github.com/MaharBa264/SinteSerrano/actions/runs/48548450234).

## Límites

La prueba WASM comparte el motor y el endpoint C, pero simula el puerto serial con streams web: no prueba enumeración USB, latencia SIE, DTR físico, CPU/stack ni cortes I2S del FM-1. Los bancos contienen como máximo 4 096 frames cada uno; el backend sigue siendo RAM. Este trabajo no escribe flash, no instala firmware y no modifica bootloader, particiones ni rescate. Las pruebas físicas y la aceptación musical quedan para la fase correspondiente.
