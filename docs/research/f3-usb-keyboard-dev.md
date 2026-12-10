# Muestra USB en el teclado DEV

Estado de trabajo del 10/12/2026. Base de implementación: `codex/usb-samples-dev` en `4b832ce5c719e6846df4a35f692ff595557c9130`, sobre `develop` `c991797beb2ad66ff3949ab3f209896e528b36de`. Este documento distingue el diseño, los resultados ejecutados y la evidencia física pendiente.

## Recorrido y propiedad

La app envía WAV PCM16 mono y manifest mediante `sendSample` por SSXF. El endpoint C publica la generación completa en uno de dos bancos RAM. Main es dueño exclusivo de `ss_sample_store`, `acquire`, `view` y `release`; estas operaciones pueden recorrer el PCM para calcular CRC. Prepara descriptor de fuente, raíz, cents, loop y envolvente, adquiere lease y sólo entonces publica un token de 32 bits al dueño de audio. El render adopta el token al inicio de un bloque y usa la selección nueva para futuros NOTE_ON. La voz que ya estaba sonando conserva el banco anterior hasta finalizar o recibir pánico. Audio confirma token y máscara de bancos aún referenciados. Main libera un lease anterior sólo después de ese ACK y de que la máscara ya no lo incluya.

El banco viejo ocupado impide que una tercera carga lo sobrescriba: BEGIN responde BUSY y la app puede reintentar tras el fin de la nota. Una desconexión USB descarta la transferencia incompleta, mientras el descriptor, la voz y sus leases permanecen. La muestra sintética sigue siendo el sonido del banco DEV antes de la primera carga. Este banco toca sólo la voz lead monofónica; todavía no mezcla las seis capas del producto.

El enlace registra `last_store_result` y `last_audio_result` ante fallos de preparación. Si la adquisición de lease falla transitoriamente después de FINISH, main reintenta la publicación del descriptor cada 100 ms. El ACK de FINISH confirma que el almacén publicó la generación, no que audio ya la adoptó: una indicación editorial de esa segunda condición requiere ampliar STATUS/capacidades. Con los dos lectores actuales del enlace, el agotamiento de las ocho leases sólo aparece por consumidores adicionales o un estado anómalo.

El contrato se implementa en `firmware/ss_dev_sample_link.{h,c}` y `ss_dev_voice`/`ss_dev_vertical`. El staging `tools/dev_vertical.py` adjunta el link después de inicializar el renderer. El bucle CDC de `firmware/ss_dev_usb_cdc.inc` reclama leases en main y publica el descriptor tras completar una trama RX. `tests/firmware/usb_wasm_port.c` hace el mismo traspaso dentro del puerto serial simulado. El upstream fijado se conserva sin ediciones.

## Pruebas previstas y resultados

La prueba C cubre frontera de bloque, afinación desde manifest, sustain y release de A durante publicación de B, rechazo de C con A en uso, liberación, robo, fin natural, pánico, desconexión, ACK obsoleto y errores. La prueba WASM envía A desde la app a dos instancias del emulador, compara sus frames de audio durante una nota sostenida y publica B en sólo una instancia. El segmento posterior debe ser idéntico frame a frame. Al atacar de nuevo, B debe sonar con su propia raíz/cents y timbre. Una tercera carga debe recibir BUSY mientras A se oye y avanzar después del apagado.

**Pendiente de ejecutar:** compilación C con GCC/Clang y ASan/UBSan, WASM con Emscripten fijado, enlace pi32v2, presupuesto, regresión completa y hashes del candidato final. El entorno Windows de este turno tiene Node 24.19.0 y Python 3.12, pero no C/emcc; WSL devuelve `Wsl/E_ACCESSDENIED`. `node --test tests/web/*.test.mjs` pasó 81/81 y `python -m py_compile tools/dev_vertical.py tools/firmware_overlay.py tools/dev_usb_samples.py` terminó con código 0. Estas dos comprobaciones no validan el nuevo audio C.

## Límites

La prueba WASM comparte el motor y el endpoint C, pero simula el puerto serial con streams web: no prueba enumeración USB, latencia SIE, DTR físico, CPU/stack ni cortes I2S del FM-1. Los bancos contienen como máximo 4 096 frames cada uno; el backend sigue siendo RAM. Este trabajo no escribe flash, no instala firmware y no modifica bootloader, particiones ni rescate. Las pruebas físicas y la aceptación musical quedan para la fase correspondiente.
