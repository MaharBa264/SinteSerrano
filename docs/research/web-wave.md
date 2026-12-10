# Preparación WAV PCM16 para la app web

Fecha: 2026-12-08. Base develop `5f0cef36d79968d3e5f38f721913b66b1bd6742c`. Rama `codex/web-wave`. Área aislada `.local/f34-web-wave`. Diseño/API aprobado por coordinador. Rutas propias: `web/editor/wave.mjs`, `tests/web/wave.test.mjs`, este informe. Sin dependencias, Node/browser ESM; código original GPL-3.0-only y fixtures numéricos generados.

## API y límites explícitos

- `parseWave(input: ArrayBuffer | ArrayBufferView)` devuelve `{sampleRate:number, frameCount:number, pcm:Int16Array}` mono, con copia independiente y tasa original. Respeta byteOffset/byteLength, incluido Buffer de Node. No acepta SharedArrayBuffer ni vistas sobre él.
- `encodeWave({sampleRate, pcm:Int16Array})` devuelve ArrayBuffer WAV canónico PCM16 mono con cabecera44 bytes, sin mutar/retener PCM del llamador.
- `WaveError` tiene `code`: INVALID_INPUT, LIMIT, RIFF, TRUNCATED, FORMAT, DUPLICATE, MISSING o DATA; mensajes de diagnóstico en español.
- `WAVE_LIMITS` es Object.freeze con `maxFileBytes:16777216` (16 MiB), `maxFrames:4194304`, `minSampleRate:8000`, `maxSampleRate:192000`, `maxChunks:1024`. La UI puede rechazar Blob demasiado grande antes de leerlo. Son límites de esta preparación en memoria, no capacidad del FM-1 ni asignación de flash/slots.

El parser valida el contenedor y sus chunks completos antes de reservar PCM de salida. Sólo RIFF/WAVE little-endian, formato1 PCM entero16bits, canales1/2 y fmt de16 bytes o18 con cbSize0. blockAlign=canales*2 y byteRate=sampleRate*blockAlign deben coincidir. Data tiene frames completos y no vacíos. RIFF debe ocupar exactamente la vista recibida; se rechazan basura externa, tamaños falsos y prefijos truncados. fmt/data obligatorios y únicos; data puede preceder fmt. Chunks desconocidos se omiten tras validar tamaño/padding y contar límite; un chunk impar necesita byte de padding cuyo valor no se interpreta. No se infieren loops/afinación desde smpl/LIST ni se confían índices externos.

Estéreo se mezcla como `Math.trunc((L+R)/2)`: promedio con acumulador Number exacto para enteros16bits y truncamiento hacia cero. No clipea; canales en oposición pueden cancelarse y se pierde la imagen estéreo. No hay normalización ni resample. El formato descargado contiene el mono preparado, no preserva metadata original.

## Plan y cobertura

1. [x] Definir API y tests con fixtures RIFF independientes, antes de implementación.
2. [x] Ejecutar Node rojo real con stubs; conservar SHA/salida.
3. [x] Implementar parser acotado y encoder puro; ejecutar suite verde.
4. [x] Revisar tipos/rangos/copia; paquete de tres rutas propias para rama de entrega. Integración UI a cargo del coordinador.

Casos: mono/extremos/endianness, downmix incluyendo sumas impares negativas, vistas con offset y copia, chunks desconocidos/paridad/orden, todos los prefijos truncados, cabeceras y tamaños corruptos, chunks duplicados/ausentes, codecs/bits/canales/rates/align/byterate, data vacío/incompleto, tipos/memoria compartida, límites de bytes/frames/chunks, vector de encoding literal y roundtrip, tasa sin cambios. Fixtures sintéticos, sin audio privado.

## Comando y evidencia

~~~sh
node --test tests/web/wave.test.mjs
~~~

Entorno local observado: Windows/PowerShell, Node v24.19.0. Rojo observado con tests/stubs previos: comando anterior, exit1, tests23/pass2/fail21/skipped0; fallos por WaveError NOT_IMPLEMENTED en parseWave/encodeWave, por ejemplo el primer caso mono. Es fallo funcional esperado, no infraestructura. Commit previo preservado: 9173b24efce1571dc7c1cc9e5e310889beb992c8. Tras implementar, el mismo comando y tests sin cambios dieron exit0, tests23/pass23/fail0/skipped0. El SHA final se entrega al coordinador, sin referencia autorreferente inventada aquí. No hay conexión de red/dispositivo en el módulo ni tests. Resultados y commits se reportan tras ejecutar; ningún resultado se inventa.

## Alcance pendiente

No implementa MP3 (decoder del navegador sería otra ruta), grabación, resample, afinación/YIN, manifest físico, transferencia, MIDI/Bluetooth ni escritura de firmware/flash. El recorte y los cents viven en `edit.mjs` y se integran en la UI; ver [edición](web-edit.md). Nada se envía al FM-1; descargar WAV preparado no garantiza que su firmware lo importe. El coordinador posee UI/MIDI y la negociación final. Compatibilidad interactiva de navegador, aceptación musical y R01–R16 siguen pendientes. Siguiente acción: integrar el módulo con la UI tras pasar pruebas y mostrar explícitamente mono/tasa/límites.
