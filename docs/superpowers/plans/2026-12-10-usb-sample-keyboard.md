# Sample USB al teclado DEV — plan de implementación

> Trabajo coordinado en el snapshot aislado de `codex/usb-samples-dev`. Los especialistas son dueños de rutas distintas. Las pruebas deben preceder la integración.

**Objetivo:** Tocar desde las teclas la muestra cargada por la app y conservar la nota anterior cuando se publica su reemplazo.

**Arquitectura:** El bucle principal es el único dueño del almacén y de sus leases. Publica un descriptor inmutable de la generación activa en uno de dos bancos. Audio adopta la selección al comienzo de bloque; la voz en curso retiene el banco anterior hasta terminar, y el bucle principal libera su lease sólo tras recibir confirmación de audio. El banco retenido hace que una tercera carga reciba BUSY hasta que deje de usarse.

**Stack:** C11, Web Serial SSXF existente, NACHTFAHRT v1.0.2 fijado, emulador Emscripten 6.0.13, Node 24.

**Especificación:** `docs/PRODUCT.md`, `docs/SAMPLER.md`, `docs/contracts/audio-storage-editor.md`, `docs/research/f3-usb-endpoint-dev.md`.

## Restricciones

- `ss_sample_store_*` permanece fuera del callback de audio y del ISR; sus lecturas recalculan CRC de PCM.
- El renderer no escribe flash, no reserva heap y no invalida PCM de una nota activa.
- El upstream, bootloader, particiones y rescate quedan intactos. No se flashea el FM-1.
- Conservar baseline, muestra sintética previa si el banco está vacío, pánico y notas OFF.
- Documentar comandos, SHA, entorno, salidas y límites. No afirmar prueba física.

## Tareas y responsables

1. `sample_audio`: agregar prueba de handoff/lease/reemplazo, verificar fallo inicial y luego implementar `firmware/ss_dev_sample_link.{h,c}`, el uso en `ss_dev_voice` y `ss_dev_vertical`. Cubrir selección, sustain, release, nota nueva, pánico, desconexión y tercera publicación BUSY.
2. `music_engine`: ampliar el recorrido `tests/firmware/usb_wasm_port.mjs` y `dev_wasm.test.mjs` para cargar A desde la app, tocarlo en el teclado virtual, publicar B durante sustain, observar que A continúa y que una nota nueva usa B. Verificar rango de afinación y silencio posterior.
3. Coordinador: conectar el bucle CDC con el handoff, adaptar `tools/dev_vertical.py` y la compilación WASM, revisar diffs, ejecutar host y WASM, compilar pi32v2 con controles de memoria y ejecutar baseline. Publicar evidencia y actualizar `docs/STATUS.md` y roadmap.

## Gate

La prueba integrada debe usar el emisor real `sendSample`, el receptor C SSXF, el mismo estado RAM y las mismas entradas `web_keys`/`web_render` del banco DEV. A sostiene su PCM y pitch al entrar B. Después de apagar A, una nueva carga puede avanzar. El binario pi32v2 debe enlazar y conservar los verificadores del baseline; sus cifras sólo se reportarán cuando exista salida de CI. El resultado físico continúa pendiente.
