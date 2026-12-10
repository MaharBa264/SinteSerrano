# F3 — Transporte USB/Serial de tramas SSXF (adaptador de host)

Fecha: 2026-12-09. Responsable: coordinador. Rama `ss/f23-continue`, base `61769f5`.
Este informe conserva la primera validación del adaptador del navegador. El recorrido posterior incorpora el receptor del firmware en el banco DEV. [Endpoint USB de muestras](f3-usb-endpoint-dev.md).

## Qué se agregó

`web/editor/serial.mjs`:

- `createFrameReader({ maxFrame })`: reensambla tramas SSXF de un flujo de bytes. El largo total sale de `payload_len` (offset 12 LE) más 20 B de cabecera y CRC. Una trama mayor que `SERIAL_MAX_FRAME` (1060 B, igual que `SS_XFER_MAX_FRAME` del receptor C) es un error de enlace, no se descarta en silencio.
- `createSerialTransport({ reader, writer, timeoutMs })`: devuelve `transport(bytes) => Promise<Uint8Array>`, la misma forma que consume `sendSample` de `transfer.mjs`. Un lector en segundo plano encola tramas completas; si una petición vence, la respuesta tardía queda para el reintento y no hay lecturas colgadas. `close()` cancela el lector, libera los locks y rechaza llamadas posteriores.
- `openSerialTransport({ port, baudRate })`: abre un puerto Web Serial (115200 B/s por defecto) y devuelve el transporte.

`web/editor/app.mjs` e `index.html`: botón **Conectar USB** junto al envío de samples. Pide un puerto con `navigator.serial.requestPort()`, lo deja como transporte y habilita **Enviar**. Si el navegador no ofrece Web Serial, lo informa sin intentar alternativas implícitas.

## Pruebas (host, navegador simulado)

`node --test tests/web/serial.test.mjs`, seis casos:

1. reensambla una trama partida en dos lecturas y dos tramas consecutivas en una;
2. conserva el búfer cuando falta una trama y rechaza un largo imposible;
3. escribe la petición tal cual y devuelve la respuesta partida;
4. tras un timeout, la respuesta tardía sirve al reintento;
5. `close()` rechaza la petición pendiente y las llamadas posteriores;
6. `openSerialTransport` abre el puerto a 115200 B/s y valida un puerto ausente.

La suite web completa queda en **64 pruebas** (58 previas + 6). Windows, Node 24.19.0: 64/64, 0 omitidas.

## Límites

- **No hay endpoint de firmware.** El bucle de NACHTFAHRT revisado no expone transferencia de samples; el adaptador sólo prepara el host.
- **Sincronía de flujo.** El lector supone que el enlace empieza en el primer byte de una trama. No busca magic ni resincroniza; una pérdida de byte obliga a reconectar. Es coherente con el receptor estricto de SSXF, pero debe decidirse antes de habilitar hardware.
- **Velocidad y modo USB.** Quedan por medir el CDC real, la latencia y la desconexión en el FM‑1. Web Serial configura 115200 baudios como parámetro de línea. El caudal efectivo se mide en el bus.
- **Web Serial** sólo existe en navegadores Chromium sobre localhost o HTTPS; no cubre BLE MIDI ni otros navegadores.
- R06/R13 siguen abiertos hasta probar transferencia, reinicio y reproducción en el equipo.

## Siguiente paso

El [endpoint DEV](f3-usb-endpoint-dev.md) define el tamaño de bloque, el timeout y el presupuesto del banco RAM. Queda repetir el contrato con un puerto físico y medir latencia y recuperación ante desconexión.
