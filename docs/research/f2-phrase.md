# F2 — motivo y primera respuesta determinista

Fecha: 2026-12-08. Base: develop `5c4059a55482e1fefc13a8386c9f697e51cf6dc0`. Rama propia: `codex/f2-phrase`. Área exclusiva `.local/f2-phrase`; sólo archivos nuevos `src/music/ss_music_phrase.{h,c}`, `tests/music/test_phrase.c` y este informe. No modifica escala/reloj previos, puente, audio, UI, persistencia ni upstream.

## Diseño acordado con el coordinador

API C11 local de preparación sin dependencias externas ni heap. Usa los snapshots de `ss_music_scale.h` existentes y su resultado `ss_music_result_t`. Un motivo suministrado por el llamador tiene `motif_id` no cero, entre3 y16 notas aceptadas con `input_id` no cero/único, offsets/gates relativos enteros, pitch MIDI, velocity y duración explícita máxima1536 ticks. IDs de captura son trazabilidad, nunca note_id de audio. Las notas se ordenan por offset no decreciente; simultáneas/solapadas son válidas. No se cuantizan, recortan ni remapean notas manuales.

Una pausa real es un hueco positivo después del primer ataque sin ningún gate que lo cubra, o la cola explícita `duration > max(offset+gate)`. Se comprueba la unión de gates; ni una pausa aparente entre dos notas cortas bajo otra sostenida, ni un silencio anterior al primer ataque cuentan. Un tick descubierto cuenta como pausa en esta primitiva; detectar automáticamente192 ticks sin teclas y cerrar captura es función futura del bridge/capturador, no se simula aquí. La duración explícita no puede preceder a ningún apagado.

La captura copia snapshot y notas por valor, conserva intervalos en semitonos relativos a la primera y no reemplaza el motivo anterior si falla. El modo inicial acepta sólo notas de la escala snapshot; cromático/pools personalizados requieren otro adaptador acordado. Motivo completo y pausas ocupan una línea temporal de hasta16 entradas de nota; los silencios están codificados por offsets/gates y duración final, no por entradas REST adicionales ni memoria ilimitada.

Respuesta v1 conserva count, offsets, gates, velocity, pausas, snapshot y referencias a motivo/eventos de origen. Primero intenta transponer todo el contorno en grados por +1,-1,+2,-2, con orden de ensayo semillado. Si el motivo abarca ambos límites MIDI e impide todas las transposiciones, varía sólo la última nota al grado vecino válido. No devuelve copia idéntica ni sale de escala/rango. Los intervalos originales permanecen inmutables en el motivo; los de la respuesta cambian de manera explícita como variación diatónica. No se promete consonancia con acordes ni aceptación estética.

PRNG local por llamada: seed0 sustituida por0x6D2B79F5, XOR salt de lead0x1715609D, estado0 sustituido igual; xorshift32(13,17,5). Una extracción de dos bits selecciona el comienzo de los cuatro candidatos, sin sesgo porque4 divide2^32. No hay estado global ni consumo dependiente de bloques/audio/mutes. La respuesta registra seed original y versión1 del algoritmo. Futuros note_id y timestamp de inicio los asigna el bridge cuando programe la respuesta y resuelva prioridad manual.

Firmas acordables:

```c
ss_music_result_t ss_music_motif_capture(ss_music_motif_t *out, uint64_t motif_id,
    const ss_music_scale_snapshot_t *scale, const ss_music_phrase_note_t *notes,
    uint32_t count, uint32_t duration_ticks);
ss_music_result_t ss_music_motif_validate(const ss_music_motif_t *motif);
ss_music_result_t ss_music_phrase_respond(ss_music_response_t *out,
    const ss_music_motif_t *motif, uint32_t seed);
```

No alias entre salidas y entradas. Error deja salidas intactas. INVALID cubre punteros/identidades duplicadas/orden/ausencia de pausa/snapshot corrupto; RANGE cubre cantidades/tiempos/pitches/velocity fuera de límite y notas ajenas a escala. No se reutilizan errores del bridge ni se implementa un ledger.

## Plan y pruebas primero

Se aplican planificación, ejecución propia y TDD sobre el diseño acordado con coordinador. No se detiene la implementación esperando CI RED, por instrucción explícita; se conserva RED verificable.

- [x] Tests escritos antes de implementar: tres notas y pausa interna/final; rechazo de legato sin pausa y de pausas cubiertas por notas sostenidas; límites16/1536, duplicados, desorden, gates y errores atómicos.
- [x] Stubs RED preservados con la misma entrada de tests en `.local/f2-phrase-red` y commit `e5fe6a941b5fb689ffca05f3ea2082a79143ac83`, hijo directo de la base exacta. No se afirma ejecución RED todavía.
- [x] Captura/validación implementadas por unión de gates y snapshot inmutable; pruebas de intervalos y metadatos escritas.
- [x] Respuesta semillada original implementada, con rango/escala, temporización idéntica, seed1 frente a seed2 y fallback de última nota MIDI127 y0. La repetición se compara por campos, no por padding C.
- [ ] Coordinador ejecuta CI RED/GREEN, revisa diff y publica integración sólo tras verificar.

Comando Linux desde el checkout de la rama:

```sh
cc -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -Isrc/music src/music/ss_music_scale.c src/music/ss_music_phrase.c tests/music/test_phrase.c -o test_phrase
./test_phrase
```

## Cobertura y pendientes

Esta primitiva cubre la representación comprobada de frase>=3 con pausa real y una primera respuesta/variación reproducible en escala. No implementa banco de cuatro motivos, reaparición programada del tema, captura realtime key-down/up, cierre192 ticks, arbitraje manual/automático, mute/solo, armonía por acorde, render ni escucha. No declara R05 completo. El motivo original queda disponible sin modificación para que el siguiente planificador lo retome.

El diseño/API fue aprobado antes de implementar. La entrada C además barre9 modos ×128 raíces ×8 semillas =9216 respuestas, cada una repetida, con pertenencia a escala contrastada contra máscaras literales independientes y comparación de offsets/gates. El máximo de16 notas y1536 ticks se prueba aparte. Estas cifras describen casos escritos, no una ejecución pasada.

Sin compilador C visible localmente en el preflight del bloque anterior. CI coordinador debe registrar comando, SHA, entorno y salida RED/GREEN; no se afirma ejecución C por inspección. Publicación GREEN será un hijo fast-forward de RED; SHA y comprobación de los cuatro blobs se reportan después de publicar, sin SHA autorreferente inventado. No hay medición de firmware/CPU/stack ni hardware. Siguiente acción: ejecutar CI y revisión conjunta con bridge/audio antes de integrar; STATUS compartido lo mantiene coordinador.
