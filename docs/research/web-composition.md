# Composición web editable y exportación MIDI v1

Base develop: `5f0cef36d79968d3e5f38f721913b66b1bd6742c`. Rama propia: `codex/web-composition`. Fecha: 2026-12-08. Área exclusiva `.local/f2-web-composition`; sólo `web/editor/composition.mjs`, `tests/web/composition.test.mjs` y este informe. El coordinador posee UI y Web MIDI; audio posee WAV. No se implementa lectura, descarga o escritura del firmware ni un transporte BLE/USB.

## Diseño y API acordados

ESM JavaScript sin dependencias, utilizable en navegador y Node. Funciones: `validateComposition(value)` devuelve copia editable validada; `parseCompositionJSON(text)` analiza y valida; `compositionToJSON(value)` serializa copia validada; `compositionToMIDI(value)` devuelve `Uint8Array` SMF0; `createDemoComposition()` devuelve fixture independiente para UI. Funciones puras, sin DOM, red ni acceso a archivos/dispositivo.

Se exportan `MAX_COMPOSITION_JSON_BYTES` y `MAX_COMPOSITION_JSON_CHARACTERS`, ambos16777216. Bytes significa UTF-8; caracteres son unidades UTF-16 de JS. UI debe comprobar `Blob.size <= MAX_COMPOSITION_JSON_BYTES` **antes** de `Blob.text()`. El parser comprueba ambos límites antes de JSON.parse. `COMPOSITION_LIMITS` expone notas65536, cambios de tempo1024, cambios de métrica1024, título128 bytes UTF-8, ID64 caracteres ASCII y tick máximo268435455. Son límites del formato web, no capacidades FM-1 ni un volcado de uint64 de firmware.

Schema exacto v1, campos obligatorios y sin campos desconocidos:

```json
{
  "format": "sinteserrano-composition",
  "version": 1,
  "ppqn": 96,
  "title": "Motivo y respuesta",
  "lengthTicks": 576,
  "loop": {"startTick": 0, "endTick": 576},
  "tempo": [{"tick": 0, "bpmMilli": 120000, "pulse": "quarter"}],
  "meter": [{"tick": 0, "numerator": 3, "denominator": 4}],
  "notes": [
    {"id": "n1", "tick": 0, "gate": 60, "pitch": 57, "velocity": 100, "layer": 4},
    {"id": "n2", "tick": 72, "gate": 36, "pitch": 60, "velocity": 82, "layer": 4},
    {"id": "n3", "tick": 144, "gate": 48, "pitch": 64, "velocity": 91, "layer": 4},
    {"id": "n4", "tick": 288, "gate": 60, "pitch": 59, "velocity": 100, "layer": 4},
    {"id": "n5", "tick": 360, "gate": 36, "pitch": 62, "velocity": 82, "layer": 4},
    {"id": "n6", "tick": 432, "gate": 48, "pitch": 65, "velocity": 91, "layer": 4}
  ]
}
```

`loop` puede ser null; intervalo[startTick,endTick), 0<=start<end<=lengthTicks. Es metadata editable: no reproduce ni corta voces. `meter:[]` representa libre; si hay métricas, la primera está en tick0 y sólo se admiten3/4,6/8,4/4. Tempo y métrica admiten cambios estrictamente crecientes antes de lengthTicks, sin cuantización oculta ni sincronización automática a compás. Tempo inicial obligatorio tick0; rango20000..300000 milliBPM y pulse `quarter` o `dotted-quarter`. Notas con ID único `[A-Za-z0-9_-]{1,64}`, gate>0, pitch0..127, velocity1..127 y capa0..5; tick+gate<=lengthTicks. Los silencios permanecen en la línea temporal. No requiere notas ordenadas; el exportador ordena una copia de eventos.

`origin`, procedencia demo/FM-1, estado de conexión y cualquier indicación de lectura real pertenecen a UI y quedan **fuera** del schema. La demo es una composición original sintética del editor; no procede de un FM-1. JSON no contiene muestras, sectores, programaciones flash, timbres, efectos ni identidades de voces del bridge. IDs de nota son identidades de edición locales. El adapter futuro debe validar/convertir uint64 de firmware con decimal strings/BigInt y rechazar lo que no quepa en este subconjunto; nunca convertir silenciosamente a Number.

## Export MIDI y límites de fidelidad

SMF0, una pista, PPQN96, enteros big-endian y deltas VLQ de hasta4 bytes. Track name, tempo FF51, métrica FF58 y EOT se incluyen. El tempo SMF se expresa por negra: `60000000000/bpmMilli` para quarter y `40000000000/bpmMilli` para dotted-quarter, redondeado al microsegundo más próximo (máximo0,5us por negra de diferencia local). JSON conserva el tempo original exacto. No se afirma retiming de audio por esta exportación. [Especificación MIDI Association](https://midi.org/standard-midi-files), [estructura SMF de UCSB](https://w2.mat.ucsb.edu/240/C/notes/SMF.html).

`MIDI_CHANNEL_BY_LAYER=[0,1,2,9,3,4]` (numeración0..15) separa las seis capas; percusión usa canal10 convencional. No se exportan programas, bancos, samples o FX ni se promete el mismo timbre en un reproductor MIDI. Título codificado UTF-8 en metadata; reproductores antiguos pueden mostrar sus acentos de otra forma. En un tick: metadata, OFF, ON y EOT; empates de notas conservan orden de entrada. OFF siempre usa velocity0. Fin de pista en lengthTicks, sin recortar la cola silenciosa.

Loop produce marcadores textuales LOOP_START/LOOP_END. Algunos DAW no hacen loop automáticamente; no hay un comando universal de repetición aplicado aquí. JSON sí conserva su intervalo exacto.

JSON admite notas iguales superpuestas con IDs distintos. SMF MIDI1 no conserva una identidad de voz por nota: el exportador rechaza superposición de igual pitch/capa para evitar apagados ambiguos, aunque JSON siga siendo válido/exportable. Notas consecutivas con OFF/ON en el mismo tick son válidas; igual pitch en capas distintas también. No se emite una conversión con pérdidas silenciosas.

## Plan TDD y evidencia

Diseño aprobado por coordinador antes de implementar. Aplicar planificación y TDD: tests primero, stubs RED, ejecutar Node, implementar, repetir suite completa y publicar sólo rutas propias.

- [x] Roundtrip editable/límites, demo independiente y rechazo de procedencia/campos desconocidos.
- [x] Archivo SMF literal mínimo, parser de test independiente, headers/longitudes, PPQN, EOT, VLQ y OFF antes ON.
- [x] Tempo negra/puntillo, cambios, métrica/libre, loops y restricción MIDI de solapamientos.
- [x] Validación de límites/UTF-8/arrays/IDs/tiempos y no mutación; ejecución RED/GREEN y publicación limitada a rutas propias.

Comando: `node --test tests/web/composition.test.mjs` desde el checkout entregado. En el área aislada se ejecuta el mismo comando con cwd `.local/f2-web-composition`. Entorno inicial disponible: Node v24.19.0, PowerShell7.6.9/Windows. No se instala software.

Evidencia local del 2026-12-08, Windows10.0.26300.0 / PowerShell7.6.9 / Nodev24.19.0: mismo comando anterior con cwd aislado. RED: exit1,12 tests,2 pass/10 fail; los stubs de las cinco funciones lanzaban error de funcionalidad pendiente. Copia conservada en `.local/f2-web-composition-red`, sin publicarla como implementación. GREEN: exit0,12 tests,12 pass/0 fail/0 skipped, duración223.9531ms en esa ejecución. Se probaron las fórmulas de tempo, bytes del fixture, parseo y datos, no sólo coincidencias de texto de fuentes. Los SHAs de los tres archivos definitivos y del commit se reportan al coordinador tras publicación; no se inventa un SHA autorreferente.

No se ha probado importación en un DAW real, reproducción externa ni comunicación FM-1/BLE. Siguiente acción: integrar funciones en UI del coordinador mostrando procedencia demo de forma explícita y exportaciones sin afirmar lectura de firmware. Antes de agregar lectura real, diseñar el adapter/protocolo versionado y validar el origen por evidencia del dispositivo.
