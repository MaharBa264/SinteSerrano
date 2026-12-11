# Cobertura de aceptación F2/F3 (host)

Fecha: 2026-12-09. Rama `ss/f23-continue`. Este documento es una **matriz de cobertura**, no una aceptación de producto. Una fila «host» significa que existe una prueba C/JS ejecutada por la suite y revisada por el coordinador; no demuestra CPU, stack, underruns, flash ni comportamiento del FM‑1. R06, R13 y R19 siguen abiertos hasta la prueba física y la escucha humana.

Comandos de referencia:

~~~sh
# Linux/WSL, GCC 13.3.0 y Clang con ASan/UBSan
bash tests/host/run.sh
bash tests/host/run.sh --sanitize

# Windows, Node 24.19.0
node --test tests/web/*.test.mjs
~~~

Los recuentos concretos de la última ejecución viven en [STATUS](../STATUS.md) y en los informes enlazados; aquí se registra qué oráculo cubre cada caso y qué falta.

## Casos musicales M01–M15

| ID | Estado host | Evidencia y límite |
|---|---|---|
| M01 | Cubierto | `tests/music/test_music.c` (`metric_accents_and_free`, `metric_two_four_m01`) recorre 3/4, 6/8, 4/4 y 2/4, incluidos 10000 compases de 192 ticks desde ancla no cero. No sustituye escucha. |
| M02 | Cubierto | `clock_units_and_offsets`, `clock_fraction_has_no_step_drift` y `clock_rational_matrix` con 20/80/123,457/300 BPM, tasas 8000/44100/48000/192000 y unidades de pulso; `tests/bridge/test_bridge.c` compara particiones de bloque. |
| M03 | Parcial | `tests/bridge/test_bridge.c` (`retime_and_order`, `exact_phase`) cubre cambios de tempo, retimado de futuros y conservación de apagados comprometidos. Falta un caso explícito de cambio métrico a mitad de nota y de ida y vuelta libre↔métrica con ACK. |
| M04 | Cubierto | `tests/music/test_profile.c` (`test_m04_cross`): zamba 6/8 vs 3/4, chacarera 288 vs 576, ancla común y compás global intacto. |
| M05 | Parcial | `test_m05_free`: modo libre sin BAR/BEAT/acentos. Falta probar el retorno a métrica durante una nota y la conservación de gates y ACK en esa transición. |
| M06 | Parcial | `scale_ids_exhaustive_and_snapshots`, `scale_invalid_and_extreme_degrees` y `boundary_fallback_and_all_scales` cubren IDs, tónicas, grados negativos, límites MIDI y RANGE sin clamp. Falta reabrir proyectos reales del baseline para demostrar que conservan significado. |
| M07 | Cubierto | `tests/host/test_control.c` (`deferred_scale`, `panic_with_held_key`) y `tests/music/test_live.c` (`snapshot_pending_during_hold_and_pause`): snapshot estable, cambio diferido visible y key-up con la identidad original. |
| M08 | Cubierto host / escucha pendiente | `tests/music/test_phrase.c` y `tests/music/test_live.c` cubren captura, pausa explícita, cierre de 192 ticks, respuesta sembrada, tema y variación. La escucha humana sigue pendiente. |
| M09 | Parcial | `tests/music/test_profile.c` verifica determinismo, semilla 0, independencia de partición y anclas; `tests/music/test_scene.c` recorre el pipeline de escena. Falta paridad de render host/WASM con mutes y rechazos de audio. |
| M10 | Parcial | `tests/bridge/test_bridge.c` y `tests/bridge/test_safety.c` cubren identidades, off idempotente, saturación y epoch viejo; `tests/host/test_f23.c` conserva generaciones por voz. Falta reconciliación explícita de ledger físico completo y robo de voz en hardware. |
| M11 | Pendiente | No hay mezclador con mute/solo por capa implementado; seis capas existen en perfiles y bridge, pero la máscara audible no está probada. |
| M12 | Cubierto | `tests/bridge/test_safety.c` (y `tests/host/test_control.c` para la cola de UI) cubre ALL_OFF con anillo lleno, mailbox, ACK tardío, epoch viejo y teclas sostenidas sin reataque. |
| M13 | Parcial | `tests/bridge/test_bridge.c` (`limits`, anclas cerca de `UINT64_MAX`), `tests/music/test_live.c` (`late_poll_and_uint64_boundaries`) y `tests/bridge/test_safety.c` cubren rechazo observable, capacidad de 16 entradas y ausencia de wrap. La configuración desalineada/memoria insuficiente no aplica a estos módulos sin heap y queda para el adaptador de firmware. |
| M14 | Cubierto | `test_m14_humanize`: ±3 de humanización en seis perfiles × seis capas × 40 semillas, anclas fijas, orden estricto y gates válidos; con la entrega v3 se amplió con velocity (`test_m16_velocity`). |
| M15 | Cubierto host / escucha pendiente | `tools/render_scene.c` genera seis WAV de 2 min fuera del repo y `tests/music/test_scene.c` verifica continuidad de 60 min por perfil sin huérfanas. Los WAV esperan escucha humana; no hay medición física de CPU/underruns. |
| M16 | Cubierto host / escucha pendiente | `tests/music/test_profile.c` (`test_m16_velocity`) verifica la humanización de velocity v3 con cota ±2·`humanize_ticks` (hasta ±6) y un dominio pseudoaleatorio propio. La prueba recorre los seis perfiles, las capas rítmicas 1–3, particiones y semillas. `test_phrase.c` cubre la variación sembrada de la frase. [Render de escena](f2-render.md). |

## Familias F3

| Familia | Estado host | Evidencia y límite |
|---|---|---|
| Tiempo/notas | Cubierto | `tests/bridge/test_bridge.c`, `tests/bridge/test_safety.c`, `tests/host/test_f23.c`: off de notas superpuestas, cambio de fuente/escala, off duplicado/desconocido, epoch viejo, empate y borde de bloque, overflow con mailbox/ACK. |
| Audio/pitch | Cubierto host | `tests/audio/test_audio.c` y `tests/audio/test_voice.c`: seno generado, ±12 semitonos, tasas distintas, cents de ambos signos, unpitched, fuente de 2 frames, release/ramps, salida finita y deriva de 10 min. El error de afinación en punto fijo está documentado en [f3-fixed-point](f3-fixed-point.md); antialias y tolerancia subjetiva no están aceptados. |
| Loop/source | Parcial | `test_voice` cubre loop mínimo, crossfade máximo, costura, wrap fraccionario y one-shot; `test_audio` cubre límites de cursor. Falta seek al último frame y comparación decoder C/JS con preview exacta. |
| Parser/overflow | Parcial | `tests/transfer/test_sample_transfer.c` (25 grupos y fuzz), `tests/storage/test_sample_store.c`, `tests/web/wave.test.mjs`, `tests/web/transfer.test.mjs` y `tests/web/composition.test.mjs`: fórmulas, CRC, uint64, longitudes, truncados y entradas inválidas. Falta fuzz cruzado C/JS sobre el mismo corpus grande. |
| Transferencia | Cubierto host | `tests/transfer/test_sample_transfer.c` y `tests/web/transfer.test.mjs` comparten vectores dorados: CRC bueno/erróneo, bloque truncado/omitido/duplicado/reordenado, ACK perdido, retries, cancelación, desconexión y COMMIT repetido. El transporte físico USB/BLE sigue sin endpoint de firmware. |
| Persistencia | Cubierto host / backend físico pendiente | `tests/storage/test_sample_store.c` (23 grupos): NO_SPACE antes de invalidar, fallo de erase/program/verify/publicación, arranque que conserva anterior o nueva íntegra, generación/CRC corruptos y leases de lectores. El backend es simulado; la región de flash no está auditada. |
| Editor | Parcial | `tests/web/wave.test.mjs` (WAV truncado/oversize/formato), `tests/web/edit.test.mjs` (recorte, loop, cents), `tests/web/app.test.mjs` (manifest enviado, restauración, cancelación/estado confirmado) y `tests/web/serial.test.mjs` (tramas USB). Faltan grabación por micrófono, MP3, YIN/baja confianza, resample, preescucha exacta y prueba de navegador real. Ver [edición](web-edit.md). |
| Presupuesto/paridad | Pendiente | No hay medición física de RAM/cache/stack ni peor tiempo por bloque con seis capas, transferencia y GC. La imagen pi32v2 y el mapa de memoria son gates de CI, no una medición de audio en el FM‑1. Tampoco existe paridad host/WASM/hardware declarada para el render. |

## Lo que esta matriz no prueba

- No cierra R01–R19 ni autoriza un release.
- No demuestra bootloader, particiones, flash ni recuperación ante corte de energía real.
- No sustituye la escucha humana de perfiles, escenas y frase, ni la aprobación musical.
- No mide CPU, stack, latencia, underruns ni temperatura en el FM‑1.
- No convierte los vectores dorados C/JS en una prueba del endpoint USB del firmware, que todavía no existe.

El runner común ejecuta las pruebas C de asset y SysEx y activa la voz principal de la escena. El backend de flash y el endpoint USB siguen siendo las siguientes etapas del recorrido de muestras en el FM‑1.

## Actualización DEV — 10/12/2026

Las filas anteriores registran la cobertura del 9 de diciembre. El endpoint USB CDC para SSXF y dos bancos RAM se integró luego en la aplicación DEV. La app cargó un WAV en el emulador, y el teclado DEV tocó esa muestra con raíz y cents del manifest. Un segundo envío durante sustain conservó el PCM de la nota anterior frame a frame; un tercero recibió BUSY hasta liberar el banco. Pasaron GCC, Clang ASan/UBSan, WASM y el enlace pi32v2. [Prueba de transferencia](f3-usb-endpoint-dev.md) · [prueba de reproducción](f3-usb-keyboard-dev.md).

R06 y R07 tienen así una ruta de software verificada en el banco DEV. Permanecen abiertos para 1.0 porque la muestra aún reside sólo en RAM, la reproducción cubre sólo lead monofónico, falta el backend de flash auditado y no hay prueba física ni escucha aprobada. R03 y R08–R19 conservan sus pendientes propios.
