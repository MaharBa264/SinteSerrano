# F2 — sesión de captura por teclas y snapshot de frase

Fecha: 2026-12-08. Base develop `89c7e4a4e4ef1139d984f52ccc6b8cfe531d1d3f`. Rama propia `codex/f2-live`. Sólo archivos nuevos `src/music/ss_music_live.{h,c}`, `tests/music/test_live.c` y este informe, aislados en `.local/f2-live`. No se editan puente, audio, UI, formatos persistidos ni upstream.

## Diseño acordado

Sesión C11 de un único dueño, sin heap, IO ni dependencias externas. Teclas físicas0..31 reciben grado blanco int32, velocity y tick uint64. Cada ON aceptado recibe capture_id local monotónico no cero; NO es un ID de voz de audio. DOWN duplicado de una tecla sostenida y UP de una tecla suelta son idempotentes con acción NONE. Una tecla conserva token/pitch del DOWN hasta su UP: la escala pendiente no reafina ni cambia a qué nota corresponde el apagado.

Snapshot por valor al primer DOWN; toda la frase y sus pausas menores a192 ticks usan esa escala. `set_scale` durante frase guarda copia pendiente; último pedido válido gana. Se aplica al cierre; fuera de frase se aplica inmediatamente. Una nueva tecla justo en el cierre usa la escala aplicada al cerrar. No hay cuantización ni remapeo oculto.

Cierre: al transcurrir192 ticks desde el último UP que dejó cero teclas sostenidas. El cierre efectivo es ese deadline exacto, aunque poll llegue tarde. Ningún cierre ocurre con una tecla sostenida. Cada comando llama primero al avance/cierre debido. El motivo válido>=3 notas conserva tiempos exactos y pausa final192, usa como motif_id el capture_id del primer DOWN y delega validación/respuesta a `ss_music_phrase` existente. Una frase corta, inválida o truncada no sustituye el motivo válido anterior.

Captura limitada a16 notas/1536 ticks incluyendo pausa final. Sobrepasar el límite marca TRUNCATED, pero el ON/OFF manual sigue funcionando para las32 teclas: no se pierde un apagado por llenar el motivo. Un UP en el mismo tick devuelve OFF original y marca inválida la captura por gate0; no inventa duración ni retrasa el manual. Inputs/backwards time inválidos y agotamiento de capture_id son errores atómicos. No se permite wrap; reiniciar sesión exige reconciliar referencias en el integrador.

Cada comando se calcula en una copia temporal y sólo publica estado+update en OK. Si un comando inválido coincide con un cierre debido, **tampoco** se publica ese cierre: caller puede hacer poll separado para cerrar independientemente de una entrada inválida. El deadline no cambia al reintentar. Una transacción con bridge es responsabilidad del integrador; puede preparar una copia de sesión y reservar voces antes de publicar ambos estados.

API: `ss_music_live_init`, `ss_music_live_key_down`, `ss_music_live_key_up`, `ss_music_live_set_scale`, `ss_music_live_poll`, `ss_music_live_response`. Comandos devuelven `ss_music_result_t`; update tiene acción NONE/ON/OFF con capture_id/key_id/pitch_midi/velocity/tick, finish NONE/CAPTURED/SHORT/TRUNCATED/INVALID y closed_motif_id (sólo nuevo motivo aceptado). Errores dejan sesión/update/salida intactos. La respuesta es una función pura del último motivo válido y seed; retorna RANGE si aún hay frase abierta o no existe motivo. No inicia voces automáticamente.

## Plan TDD y pruebas

Diseño aprobado antes de implementar. Por instrucción del coordinador no se bloquea la implementación esperando compilador local: preservar RED y probar en CI.

- [x] Tests escritos antes de cuerpos funcionales: snapshot por tecla/frase, pendiente durante pausa, cierre exacto192 y poll tardío, DOWN/UP idempotentes, ON en el mismo evento de cierre y semilla repetible.
- [x] Casos escritos de32 teclas/16 notas/1536 ticks, gate0, respuesta bloqueada, preservación del tema anterior, errores atómicos al cierre, índices/tiempo inverso/uint64/agotamiento IDs.
- [x] Stubs RED conservados en `.local/f2-live-red` y commit `6b7dfdb2de3f0aa83676fa59ae39df81b2e6f529`, hijo directo de la base indicada. Implementación funcional preparada como hijo fast-forward. No se declara RED/GREEN ejecutado en C localmente.
- [ ] Coordinador ejecuta CI y revisión del módulo más `tests/host/test_f23.c` antes de integrar.

Comando desde el checkout de la rama:

```sh
cc -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -Isrc/music src/music/ss_music_scale.c src/music/ss_music_phrase.c src/music/ss_music_live.c tests/music/test_live.c -o test_live
./test_live
```

## Alcance y siguiente acción

Parte de R04/R05: captura por grado con identidad original, snapshot estable y cambio diferido, cierre real tras pausa, conservación de tema y respuesta reproducible. Falta supresión/liberación del lead autónomo en bridge, asociación capture_id→note_id/epoch, admisión/robo de voces, commit de ON/OFF al primer frame libre, mute/solo/panic, banco de cuatro motivos/reaparición del tema, UI, perfiles y escucha. El bridge procesa finish antes de un nuevo ON según acuerdo del coordinador.

La prueba propia tiene siete grupos. Comprueba tema242 ticks (primer DOWN10, último UP60, cierre252), cambio pendiente en pausa hasta332, tecla nueva en el cierre, 32 apagados trazables tras exceder16 entradas, conservación de tema por gate0/frase larga, poll tardío hastaUINT64_MAX y cierre exacto enUINT64_MAX, token localUINT64_MAX sin wrap y errores atómicos sobre un cierre debido. Las igualdades de motivo/respuesta comparan campos lógicos; el test de error toma una copia de representación con memcpy para comprobar que la operación fallida no escribió en el objeto original.

Revisión de oráculos del coordinador en `tests/host/test_f23.c`, función capture_and_respond: DOWN8/40/64 y UP20/52/80 producen cierre272, offsets0/32/56, gates12/12/16 y duración264; snapshotC60 del motivo aunque current_scale cambia aD62 al cerrar. La primera respuesta comienza en su offset0; bridge asigna identidades de audio distintas. Esta revisión no afirma ejecución C.

La copia transaccional de sesión y sus buffers tienen tamaño acotado pero no presupuesto físico aprobado; medir stack/CPU antes de conectarlo al callback real. No se modifica ABI compartida ni se afirma atomicidad64. Sin compilador C visible en preflight previo; ejecución RED/GREEN queda para CI del coordinador, con comando/SHA/entorno/salida. No hay hardware/flash ni aceptación musical. Siguiente acción: correr CI/revisión con el adaptador del coordinador; los cuatro blobs/SHAs se reportan tras publicar sin SHA autorreferente ficticio.
