# A08-render — Render de escena M15, continuidad y huayno en 2/4

Fecha: 2026-12-09. Rama `ss/f5-music` (base `01a9ee5`). Responsable: music_engine. Todo lo de abajo es evidencia de host; **no hay escucha humana todavía** y nada se probó en hardware.

## Qué se agregó

- `SS_MUSIC_2_4 = 4` al final de `ss_music_meter_t`, sin renumerar. Compás de 192 ticks, pulso negra. `metric_at` marca BEAT y acento en 0 y 96. Es el mismo criterio que ya usan 3/4 (0/96/192) y 4/4: el acento métrico coincide con el pulso. El peso mayor del primer tiempo lo da el perfil con su campo `accent` y su velocidad, no el reloj. Caso M01: 10000 compases recorridos tick a tick desde el ancla 1234. Verifica continuidad de `tick_in_bar`, barras consecutivas, 20000 pulsos y acentos, y 40000 corcheas. También verifica que el tick 192 es barra en 2/4 y no en 4/4.
- Huayno pasa a 2/4: `anchor_ticks` 192 y ciclo 192 en las tres capas, con la misma célula de rasguido (corchea más dos semicorcheas por negra, 0/48/72/96/144/168). Como en v1 las dos mitades del ciclo de 384 ticks eran idénticas, no se pierde material. `SS_MUSIC_PROFILE_VERSION` sube a **2**. La humanización del ataque en 192, ahora barra, queda anclada y no se mueve. Por eso el render del huayno con la misma semilla cambia respecto de v1, y ADR-0003 punto 1 exige subir la versión en ese caso.
- `tools/render_scene.c` es el render de escena M15. Pipeline: `ss_music_profile_emit` (capa 1 rasguido, capa 2 bajo, capa 3 percusión) → `ss_bridge_submit` → `ss_bridge_publish` en el anillo de `ss_safety` → `ss_safety_begin_block`/`ss_safety_take` → voces `ss_sample_voice` → WAV PCM16 mono a 24000 Hz.
  - **Timbres sintéticos generados en código, sin samples externos.** El rasguido es Karplus-Strong sobre un acorde fijo de La menor (Mi3 La3 Do4 Mi4 La4). Hacia abajo va de grave a agudo con 7 ms entre cuerdas; hacia arriba, de agudo a grave con 5 ms y más brillo. El chasquido son cuerdas muy amortiguadas con un golpe de ruido de 6 ms. El bajo es Karplus-Strong en La2, afinado por `rel_pitch` con la voz tonal. El parche es un seno de 112 a 52 Hz con caída de 0,25 s y golpe de ruido grave. El aro es madera: parciales de 1650 y 930 Hz con un clic de ruido. La caja es un seno de 185 Hz con ruido filtrado (chirlera). El ruido sale de un xorshift con semilla fija, así que los timbres son deterministas.
  - Sin heap. Todo es estático o de pila con tamaño fijo: cola de 64 eventos por capa, 24 voces y bloques de 256 frames. El productor entrega al bridge sólo los ataques que caen en el bloque siguiente, para que el ledger de 16 notas no se llene.
  - Uso: `render_scene perfil(1..6) semilla segundos salida.wav [humanize 0..3, por defecto 2]`. Sale con código distinto de cero si hay huérfanas, LATE, regresiones de tick o frame, errores de voz u ON≠OFF.
- `tests/music/test_scene.c` incluye `tools/render_scene.c` con `SS_SCENE_NO_MAIN`, así que prueba exactamente el mismo código. Para cada perfil corre 60 minutos simulados con humanize 3 y sin WAV, dos veces con la misma semilla y una más sin voces. Verifica:
  - cero huérfanas ON y OFF, cero ALL_OFF, cero descartes, cero CAPACITY, LATE, robos de voz o clip;
  - ticks por capa estrictamente crecientes y frames de evento no decrecientes;
  - igualdad del hash FNV-1a de eventos y de audio entre corridas, e igualdad del hash de eventos con y sin voces;
  - que otra semilla cambia el hash;
  - RMS > 0,005 en cada minuto completo;
  - el hueco máximo entre ataques de cada capa activa.

## Silencio no previsto: N y cota por capa

- **N = 4 s global.** La capa más lenta por diseño es el bajo de libre: 288 ticks a 60 BPM negra, 3,000 s. La humanización de ±3 ticks (≤ 62,5 ms) y un bloque de 256 frames (10,7 ms) no llegan a 4 s. Un hueco mayor sólo puede venir de una pérdida del pipeline, no del patrón.
- **Cota estricta por capa.** Es la mayor distancia nominal entre ataques consecutivos del ciclo, más 2×humanize ticks, convertida a frames con techo, más un bloque. Se calcula desde las tablas del perfil, no a mano. El hueco cuenta también el inicio (frame 0) y el fin de la escena.

## Comandos y resultados (WSL Ubuntu 24.04, `cc (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0`, kernel 6.18.33.2-microsoft-standard-WSL2)

Fuentes comunes: `S="src/music/ss_music_clock.c src/music/ss_music_profile.c src/audio/pcm_source.c src/audio/sample_cursor.c src/audio/sample_voice.c src/bridge/ss_bridge.c src/bridge/ss_safety.c"`.

```
cc -std=c11 -g -Wall -Wextra -Wpedantic -Werror -O2 -Isrc/music -Isrc/audio -Isrc/bridge $S tests/music/test_scene.c -lm -o /tmp/test_scene
time /tmp/test_scene        # real 0m22.707s, rc=0
```

Salida de `test_scene` (60 min por perfil, humanize 3, semilla `0xA08+perfil`):

| Perfil | on = off | huérfanas | pico | hueco máx. capa 1 / 2 / 3 (s) | hash eventos |
|---|---:|---:|---:|---|---|
| Zamba | 22680 | 0 | 0,6198 | 0,417 / 1,505 / 0,417 | `349bf4e9027cac11` |
| Chacarera | 33600 | 0 | 0,7062 | 0,281 / 0,766 / 0,281 | `9ee6ebc0d143589c` |
| Vidala | 9240 | 0 | 0,4506 | 1,847 / 2,727 / 0,966 | `35c63628e0b15e4a` |
| Baguala | 3600 | 0 | 0,3167 | — / — / 1,062 | `bbcd889e14a992e0` |
| Huayno | 33000 | 0 | 0,5967 | 0,338 / 0,619 / 0,619 | `e470678f675c8747` |
| Libre | 3600 | 0 | 0,2738 | 1,781 / 3,000 / — | `1ebd4dce6b71ddb5` |

`scene: checks=2233 failures=0`; segunda corrida idéntica con `real 0m22.658s` (la primera, `0m22.707s`).

Con ASan/UBSan (`-O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all`), `test_scene 5` (5 min por perfil) tardó 8,8 s con rc=0. Por extrapolación, 60 min tardarían unos 100 s; por eso se propone 5 min en modo `--sanitize`, ver el reporte al coordinador.

## Renders de 2 minutos para escucha (fuera del repo; WAV no versionados)

Carpeta `C:\Users\amedina\SinteSerrano-renders\`. Comando por perfil: `render_scene <p> 7 120 <wav>` (semilla 7, humanize 2), con binario `-O2`. Cada `.txt` vecino guarda la salida completa y `SHA256SUMS.txt` guarda las sumas. Se re-renderizaron huayno con `-O1`+ASan/UBSan y zamba con `-O2`, y dieron sha256 idéntico.

| Archivo | Frames (escena + cola) | on = off | huérfanas | ALL_OFF / CAPACITY | pico | RMS min 0 / 1 | sha256 |
|---|---|---:|---:|---|---:|---|---|
| `m15-zamba-s7-h2-120s.wav` | 2882560 (2880000 + 2560) | 756 | 0 | 0 / 0 | 0,7116 | 0,0883 / 0,0883 | `8eb0b01621e828f19ba8573dfac24a82e6cd4e4297d6551b72acb70fc75bec8e` |
| `m15-chacarera-s7-h2-120s.wav` | 2882560 (2880000 + 2560) | 1120 | 0 | 0 / 0 | 0,7070 | 0,1210 / 0,1215 | `4cd40d24b1142816bcd03da696f2650a9f164460276ea16f0d7cd051c8dca490` |
| `m15-vidala-s7-h2-120s.wav` | 2880000 (+ 0) | 308 | 0 | 0 / 0 | 0,5352 | 0,0505 / 0,0503 | `be3839e95dc61240c7da94844843145c9f688942a4eb3b49c278d7b3b1b45b37` |
| `m15-baguala-s7-h2-120s.wav` | 2880000 (+ 0) | 120 | 0 | 0 / 0 | 0,3289 | 0,0317 / 0,0315 | `db9d8d138b4a3289c46b50bc7d578beed41e5bf4d2dcac95349427a1330dbbc7` |
| `m15-huayno-s7-h2-120s.wav` | 2882816 (2880000 + 2816) | 1100 | 0 | 0 / 0 | 0,6690 | 0,1168 / 0,1174 | `1b6c003c84bf3b47785be69acf9899e0f603a04d66af48e6754aa0e7cb9894d8` |
| `m15-libre-s7-h2-120s.wav` | 2880000 (+ 0) | 120 | 0 | 0 / 0 | 0,2858 | 0,0302 / 0,0300 | `f673931aa44423869ce23253858c83dcad1926db21b5d5a1f846dbd5a534101e` |

En todos los renders: `submit_capacity=0`, `submit_late=0`, `descartados=0`, `robos=0`, `clip=0` y regresiones 0. El ledger usó como máximo 3 de 16 notas y hubo como máximo 6 voces simultáneas (huayno).

## Actualización 2026-12-09 — `SS_MUSIC_PROFILE_VERSION 3` y variación de frase

- La entrega `0963738` de `music_engine` (`ss/f2-variation`) subió `SS_MUSIC_PROFILE_VERSION` a **3**: la humanización de **velocity** (±3 sobre la tabla, cota `±2*humanize_ticks`, dominio propio sin correlación con el stream de ticks) y la variación progresiva de frase (`ss_music_phrase_vary`: desplazamiento diatónico, ritmo acotado, adorno y inflexión de velocity).
- El render de escena incorpora la capa de **lead** con pregunta, respuesta y variación (`SS_SCENE_LEAD`), ver `render_scene` v3.
- Los renders de 2 minutos se regeneraron con la semilla 7 y humanize 2 (binario `-O2`): los picos, los conteos de on/off, los RMS por minuto y los **sha256 son distintos** respecto de la versión 2 (p. ej. zamba pico 0,6195 → 0,7116 y sha256 `e47db306…` → `8eb0b016…`). Esa es la evidencia audible de la versión 3.
- Los renders de 60 minutos (`hash events` por perfil) también cambiaron respecto de la versión 2 en la entrega v3 (p. ej. zamba `349bf4e9027cac11` → `2080d334b5eed37c`).
- El render de **frase** no se ve afectado por velocity humana (eso vive en el perfil de escena) y conserva el hash `985cc414…4855`.

## Límites conocidos (no ocultar)

- **El evento del bridge no lleva rol ni articulación.** `ss_bridge_event_t` tiene capa, altura y velocidad, pero no dice si es abajo, arriba, chasquido, parche, aro o caja. El render usa una tabla lateral `note_id → rol` de 64 entradas, escrita por el productor al hacer `submit` y leída por el consumidor. En un solo hilo es correcto; entre núcleos sería un canal fuera del anillo, sin barreras. Propuesta de interfaz para el coordinador: un campo `articulation` (u8) en `ss_bridge_note_t` y `ss_bridge_event_t`.
- La armonía es fija: rasguido en La menor y bajo en La2 con `rel_pitch`. El render no ejerce progresiones; sirve para juzgar ritmo, peso y timbre relativo.
- Los timbres son sintéticos y aproximados. No pretenden sonar a guitarra ni a bombo legüero reales. Las ganancias por rol (rasguido 0,55, bajo 0,60, parche 0,75, aro 0,45, caja 0,65, master 0,7) son cifras de trabajo.
- Los BPM son los de las tablas del perfil, también cifras de trabajo. No hay cambios de tempo, de perfil ni de ALL_OFF en la escena. El camino ALL_OFF existe (`all_off_cb`) pero ninguna escena lo dispara, y las pruebas exigen que ocurra 0 veces.

## Pendiente de escucha humana

1. Huayno en 2/4 a 100 BPM: ¿la célula de corchea más dos semicorcheas y el parche en 0/96 con aro en 144 suenan a huayno, o el aro debería ir en 48?
2. Zamba y chacarera: el chasquido en la 4.ª corchea, el cruce 6/8 contra 3/4 del bombo en zamba y el ciclo de 576 de la chacarera.
3. Vidala, baguala y libre: la densidad es baja (huecos de hasta 3 s en el bajo de libre). Falta decidir si eso es «ambiental» o vacío.
4. Balance de capas, timbre del rasguido y del chasquido, y humanización 2 contra 3.
