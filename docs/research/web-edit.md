# Recorte y afinación en el editor web

Fecha: 2026-12-09. Rama `ss/f23-continue`. Rutas: `web/editor/edit.mjs`, `tests/web/edit.test.mjs`, integración en `web/editor/app.mjs`, `web/editor/index.html` y `web/editor/style.css`. Código original GPL-3.0-only; fixtures sintéticos, sin audio privado ni red.

## Alcance

`edit.mjs` es un módulo puro, sin DOM ni transporte, que prepara la muestra antes de exportarla o enviarla:

- `trimWave(wave, startFrame, endFrame)` devuelve una copia `{sampleRate, frameCount, pcm}` del rango `[inicio, fin)`. No muta la fuente ni conserva índices de loop; exige frames enteros no negativos, fin dentro de la muestra y al menos dos frames.
- `remapLoop(loop, trimStart, trimEnd)` desplaza el loop al nuevo origen y lo recorta al rango conservado; falla con código `LOOP` si quedan menos de dos frames. El editor actual envía el loop como muestra completa y lo recalcula al enviar, pero el helper deja cubierto el caso de un loop parcial futuro.
- `framesForSeconds(seconds, sampleRate)` redondea al frame más cercano y rechaza valores negativos, no finitos o que desbordan el rango seguro.
- `clampRootCents(value)` redondea y limita a `-99..99`, el rango del manifest v2. `rootCentsFromCorrection(correction)` documenta la inversión de signo: una corrección de reproducción positiva sube la altura y se guarda como `root_cents` negativo.
- `EditError` lleva `code`: `INVALID_INPUT`, `DATA`, `RATE`, `RANGE`, `LOOP` o `CENTS`, con mensajes en español.

La UI de Samples añade un bloque **Recortar muestra** con inicio/fin en segundos, **Recortar** y **Restaurar**, y un campo **Desviación de altura (cents)** junto a la nota raíz. El recorte trabaja sobre una copia en memoria: `Restaurar` recupera la muestra abierta mientras la página siga viva. El envío usa el PCM recortado y el `root_cents` indicado; en modo sin tono se fuerza 0. Nunca se declara guardado antes del ACK de FINISH.

## Pruebas

Comando:

~~~sh
node --test tests/web/edit.test.mjs tests/web/app.test.mjs
~~~

Cobertura nueva (`edit.test.mjs`, 6 casos): copia exacta e inmutabilidad de la fuente, rangos inválidos/invertidos/demasiado cortos, entrada que no es PCM16, conversión de segundos con redondeo y rechazos, remapeo de loop con recorte y fallo bajo dos frames, límites y redondeo de cents con inversión de signo. En `app.test.mjs` se verifica que el manifest enviado lleva `rootCents: 7`, que el recorte 4→2 frames se descarga correctamente, que un rango invertido muestra error y que **Restaurar** recupera los cuatro frames originales. El dispositivo SSXF simulado registra ahora `manifest` (frames, cents, modo tonal, loop y raíz) para comprobar lo transmitido.

Resultado local: Windows/PowerShell, Node v24.19.0, `node --test tests/web/*.test.mjs` → 70 tests, 70 pass, 0 fail.

## Límites

No implementa grabación por micrófono, resample, normalización, detección YIN, preescucha de la codificación exacta ni loops parciales en la UI. El recorte no reanaliza afinación ni conserva metadata del WAV original. La transferencia sigue condicionada al endpoint del firmware y a la prueba física; R06/R13 no se cierran con estas pruebas de host. Los índices de loop de un recorte futuro deben recalcularse con `remapLoop` y revalidarse, nunca reutilizarse sin más.
