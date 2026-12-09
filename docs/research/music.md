# A02 — Auditoría musical de NACHTFAHRT y AISLING

Fecha: 2026-12-07. Responsable: `music_engine`. Base SinteSerrano: `ea492ac0f163447bcb17f793b82807378b35afde`. Alcance: lectura de fuentes públicas y comparación estática; sin firmware implementado, compilación, ejecución de emulador, render, escucha ni hardware.

## Resultado para la elección de base

NACHTFAHRT v1.0.2 ofrece la referencia más directa para preservar la experiencia solicitada: cinco capas musicales, memoria de motivos con captura de tres notas o más, pregunta/respuesta, teclado por grados, efectos, piano integrado y simulación host/web. AISLING conserva esa familia de arquitectura y agrega cuerdas pulsadas, ornamentación, aires y paquetes de piezas transferibles; puede servir como referencia para síntesis y formato de contenido.

**Ninguno satisface R02 por inspección.** Ambos conservan un reloj global de 16 semicorcheas por compás y cuatro negras por compás. AISLING produce ciclos de 12/9 pasos y acentos ternarios por capa, y sus aires 3/4 se superponen al 4/4 global: no equivale a un transporte general 3/4 o 6/8. **Los paquetes de AISLING contienen parámetros, notas de aires y patches de 16 números, no audio importado:** no resuelven R06–R09.

Recomendación musical al coordinador: preferir NACHTFAHRT v1.0.2 como candidato a baseline funcional, condicionado a auditoría plataforma/audio y F1; estudiar los aportes de AISLING como cambios pequeños separados. No sustituir HAL/loader desde AISLING por analogía de plataforma. La decisión final de base corresponde al coordinador.

## Fuentes inmovilizadas y evidencia

| Fuente | Ref consultada | Commit exacto | Árbol real del commit |
|---|---|---|---|
| [NACHTFAHRT](https://github.com/FartyPants/fm1-nachtfahrt/tree/5c3d69c4a04421cf4d06390e31eed0bf1271cf92) | tag v1.0.2, referencia directa a commit | `5c3d69c4a04421cf4d06390e31eed0bf1271cf92` | `a1721b1ea086c2b13ee4adb5de3d8281024b3e6b` |
| [AISLING](https://github.com/stephencummins/fm1-aisling/tree/93d5fe802a39735eff2aede6e5bab54177b97ff7) | main observado, no versión de release fijada | `93d5fe802a39735eff2aede6e5bab54177b97ff7` | `15904ae1347624f999bd4630256023e861dd6a6c` |

El HEAD de AISLING consultado tiene mensaje «Merge pull request #86 … The bar's switch: Lo-FM and Zodiac». Todas las lecturas posteriores usaron el SHA, no main móvil. NACHTFAHRT v1.0.2 añade `EN_LDIN_OFF=65`, que desactiva generación, respuestas y captura de tema cuando Lead in está en Off; no confundir con la configuración musical predeterminada.

Los árboles recursivos devolvieron `truncated=false`: NACHTFAHRT 268 entradas/246 blobs; AISLING 526 entradas/477 blobs. Comparación por ruta y SHA de blob: 128 iguales, 99 modificados, 250 añadidos en AISLING y 19 retirados. Esto es una comparación de snapshots, no una inferencia de genealogía Git.

- [Manifiesto completo de rutas y SHAs](evidence/music-upstream-manifest.json): consulta, commits, árboles, tamaños de blobs y diferencias.
- [Extractos con SHA, URL y líneas](evidence/music-source-excerpts.json): puntos de reloj, captura, teclado, recursos y paquetes.
- [Ruta de capas y percusión](evidence/music-layers.json): render, cinco medidores y Bodhrán dentro del secuenciador.
- [Observaciones de licencias externas](evidence/music-license-observations.json): VCSL, lector y JUCE, con límites de lo verificado.
- [Verificador estático](evidence/music-verify.ps1) y [salida](evidence/music-verification.log): inventario y consistencia, sin pruebas del instrumento.

Se usó GitHub conectado: `github_fetch` para `git/ref/tags/v1.0.2`, `commits/main`, `git/commits/<SHA>` y `git/trees/<SHA>?recursive=1`; `github_fetch_file(repository_full_name,path,ref=<SHA>)` para fuentes. El manifiesto permite repetir las consultas; no contiene audio ni copias de binarios.

## Árbol y separación de responsabilidades

| Ruta real en ambos | Función observada |
|---|---|
| `firmware/src/dsp/amb.c`, `amb.h` | Motor monolítico: transporte, armonía, motivos, voces, mezclador y efectos; API `en_*`. |
| `firmware/src/dsp/seq.c`, `seq.h` | Secuenciador puro; `seq_grow`, `seq_vary`, `seq_pitch`, historial de repeticiones y xorshift32. Ambos blobs son idénticos. |
| `firmware/src/app/ui.c` | Teclas/modos de interpretación, efectos, mezcla, pantallas y edición. No asignar edición concurrente con el coordinador. |
| `firmware/src/app/project.c`, `app.h` | Proyecto y serialización; fuera de la responsabilidad musical inicial. |
| `firmware/src/app/main_fm1.c`, `plat_fm1.c`, `firmware/hal` | Audio de dispositivo y plataforma; revisión coordinador/audio. |
| `host/amb_host.c`, `tests/host/amb_test.c`, `tests/scenarios` | Simulación, pruebas y escenarios existentes; no ejecutados aquí. |
| `web/emu`, `web/app` | Emulador completo y otra envoltura de motor web, construidos con Emscripten. |

AISLING agrega `firmware/src/app/{link,run4}.c`, `pack.h`, `master.h`, `firmware/src/run4ctl`, `web/{editor,packs,record,strudel,voxbox}` y `plugin`. El árbol también cambia HAL/loader/OTA: adoptar toda la base agrega superficie fuera del motor musical. En el snapshot AISLING faltan los archivos NACHTFAHRT `dsp/{fm,pianosamp,rainloop}.c` y herramientas de sus muestras; también `fm1_flash_wait.h` y sus tests asociados. La ausencia es un hecho del árbol, no prueba de defecto ni permiso para trasplantar infraestructura.

## Reloj, métrica y generación

Referencias principales: [NACHTFAHRT amb.c](https://github.com/FartyPants/fm1-nachtfahrt/blob/5c3d69c4a04421cf4d06390e31eed0bf1271cf92/firmware/src/dsp/amb.c), [AISLING amb.c](https://github.com/stephencummins/fm1-aisling/blob/93d5fe802a39735eff2aede6e5bab54177b97ff7/firmware/src/dsp/amb.c).

| Aspecto | NACHTFAHRT | AISLING | Implicación SinteSerrano |
|---|---|---|---|
| Reloj | `tempo_set` L3805: SR×60/(BPM×4); `tick` L3279–3296: compás con `sixteenth & 15u`. | Misma fórmula L4307 y compás L3777–3795. | BPM interno cuenta negras; definir explícitamente negra/negra con puntillo en interfaz y contrato nuevo. |
| MIDI clock | `en_clock`; seis pulsos por semicorchea, 24 por negra. | Igual subdivisión. | Un clock externo no cambia por sí solo los límites del compás. Probar Start/Stop/Continue y pérdida de clock. |
| Ternario | Longitudes variables de secuencias hasta 16 pasos; no parámetro de métrica general observado. | `PC_SKELLIG` L106–118: 12 semicorcheas, máscara `0x249`; `seq_pulse` fuerza acentos de receta en Auto. Longitudes 9 en otras piezas. | Un ciclo de 12 pasos puede sonar ternario mientras armonía/arco siguen en 16. Debe desacoplarse duración de compás de longitud de secuencia. |
| Aire/lead ternario | Motivos con duraciones enteras en semicorcheas. | Comentario AIRS L2302–2310 declara aires 3/4=12 y 2/4=8 sobre piezas 4/4. `LD_RHY3` L2514–2529 usa duraciones ternarias y se selecciona por longitudes 9/9 o 12/6 más grid de corcheas. | No hay selector explícito 3/4–6/8–libre. Elegir ritmo del lead a partir de longitudes es un acoplamiento a retirar. |
| Armonía | Pool bitmask de clases; `en_scale`, acordes por grados, ocho slots de progresión, voice leading, pedal y deriva. | Conserva mecanismo; recetas irlandesas usan doble tónica y aires. | Reutilizable como comportamiento; faltan progresiones/perfiles folklóricos originales revisados por oído. |
| Evolución | `seq_grow/vary`, semillas PRNG, gate/accent/octave/skip; arco y movimientos lentos por capa. | Conserva base y amplía evolución/gestos. | Mantener semilla y eventos observables para regresión; no importar identidad musical irlandesa como folklore argentino. |

`seq_pitch` documenta que modo paralelo puede salir de escala; modo por grado permanece dentro. No debe asumirse que todo generador es siempre diatónico solo porque exista un pool. Los ciclos ternarios deben probarse contra armonía, pausas, recuento de barras, eco sincronizado, humanización y cambios de tempo; cambiar únicamente `tick()` no cierra R02.

## Memoria, frase y prioridad manual

NACHTFAHRT `amb.c` L1896–1968 define cuatro `ld_motif_t`; slot 0 es tema y 1–3 ideas. Guardan grados relativos, duraciones y silencios `LD_REST`; el grado se vuelve a interpretar al iniciar frase, sin mover una nota que ya suena. Llamada termina abierta; respuesta cierra en raíz o quinta. Memory se captura al inicio de bloque y regula retención/variación; el tema reaparece en hitos del arco y tras bloques sin él. Hay aumentación rítmica, fragmentos, secuencia y cadencia.

`EN_LEAD_CPMAX=16` limita las entradas de captura (notas y silencios); `LD_MOTN` resulta 16. La captura conserva como máximo 64 semicorcheas y exige tres notas no-silencio (`ld_take`, L3044–3057). Tras ocho semicorcheas sin tecla sostenida se cierra la figura (`lead_tick`, L3176–3188); la ejecución manual detiene el inicio de frases propias. La respuesta usa el ritmo capturado con notas compatibles y puede devolver luego el tema entero. Estos números son límites del código, no memoria RAM medida.

AISLING conserva el esquema (`ld_bank[4]`, `ld_take` L3468–3500), agrega `LD_AIR` y tabla AIRS de hasta 16 notas por aire; un tema manual reemplaza ese aire. Los aires se mantienen en el marco de la escala, no del acorde. Los ornamentos `OR_*` se insertan dentro de la nota y contemplan cut/tap/roll/cran/slide/turn; son recursos expresivos, no perfiles argentinos aprobados.

R05 tiene una implementación de referencia considerable en ambos. Faltan ejecutar y adaptar pruebas deterministas de tres notas, silencio, respuesta, variación, cambio de acorde, escalas, notas fuera de rango, note-off y 60 minutos; la escucha humana sigue pendiente. NACHTFAHRT incluye tests `test_capture*`, `test_lead_off` y de descendencia del tema; AISLING añade tests de ornamentación y aires. Existencia de tests no significa que hayan pasado en esta auditoría.

## Teclado, capas y voces

[UI NACHTFAHRT](https://github.com/FartyPants/fm1-nachtfahrt/blob/5c3d69c4a04421cf4d06390e31eed0bf1271cf92/firmware/src/app/ui.c) L973–998/L1454–1490 y [UI AISLING](https://github.com/stephencummins/fm1-aisling/blob/93d5fe802a39735eff2aede6e5bab54177b97ff7/firmware/src/app/ui.c) L1217–1242/L2147–2171 tienen 16 teclas blancas por grado y 11 negras para efectos. `en_lead_key(degree,on)` no recibe el acorde como mapa de teclado: hay base útil para asignación estable al cambiar acordes. En vistas de patrón/performance las teclas adquieren otros comandos; R04 debe delimitar modo normal y salida clara de edición. No se verificó exhaustivamente cada tonalidad y modo.

NACHTFAHRT lista ocho escalas: mayor, dórica, frigia, lidia, mixolidia, menor natural y pentatónicas mayor/menor. AISLING añade hexatónicas y blues. Falta menor armónica predefinida de MUSIC.md. Pool editable podría expresarla, pero no sustituye un modo visible y sus pruebas.

Las cinco capas audibles son drone, secuencia 1, lead, secuencia 2 y atmósfera. Los nombres heredados de bits requieren cuidado: `EN_M_CHORD` drone, `EN_M_PINGS` secuencia 1, `EN_M_BASS` lead, combinación kick/hats para secuencia 2, `EN_M_NOISE` atmósfera. Hay niveles/mute/solo, pero R03 pide además percusión separada. En AISLING Bodhrán es una voz de secuencia 2: no aporta una sexta capa independiente sin reasignación o contrato acordado.

Comprobación de la ruta de audio: `render_chunk` de NACHTFAHRT L6211–6223 llama plucks, drone, lead, crash y atmósfera; no hay renderer de batería independiente en esa cadena. `layer_act` L6171–6186 calcula exactamente cinco índices; el enum heredado `EN_NDRUM=5` no prueba cinco instrumentos de percusión activos. AISLING L6498–6525 enruta Bodhrán dentro de `render_plucks` con ganancia `seq2_vol` y el mismo pool `NPLUCK`; `layer_act` L7306–7321 sigue teniendo cinco índices. La sexta capa de R03 falta como capa independiente, aunque ya existan timbres de percusión y un crash de transición.

| Banco | NACHTFAHRT | AISLING |
|---|---|---|
| Drone | 6 timbres: Organ, Strings, Horn, Saws, Glass, Choir | 7: reemplaza Horn/Saws por Pipes/Harmonium y añade Patch |
| Lead | 10: Odyssey, Mini, Flute, Theremin, Synthi, FM Lead/Reed/Brass, Choir, Piano | 10: primeros cinco, Chanter, Fiddle, Voice, Slide, Patch |
| Secuencia 1/2 | 17/18 selecciones; incluye Pluck, FM y Piano; Sub extra en 2 | 9/11; Harp, Bouzouki, Dulcimer; Bodhran extra en 2, Patch en ambas |
| Escenas de fábrica | 10 recetas | 8 recetas, ocho piezas más en un pack |

Conteos de timbres son selecciones, no voces simultáneas. Ambos usan `NDR=5` y dos bancos de drone para transición, `NPLUCK=6` y lead monofónico. NACHTFAHRT limita piano de secuencia a tres notas activas por secuencia y lead piano a cuatro activas/seis slots. No sumar estos conteos como polifonía disponible: los caminos de audio comparten recursos y tienen degradación bajo carga.

## Audio, recursos, build y emulador

Ambos declaran 44.1 kHz (`EN_SR`, `FS`) y render de dispositivo en llamadas de 256 frames (`REND_FRAMES`): 5.80 ms por llamada es cálculo nominal, no medición de deadline, DMA o CPU. Existen cola de comandos de 512 entradas, `post/drain`, `en_render`, buffers estáticos y secciones `.pool`; música y DSP están acoplados en `amb.c`. No hay presupuesto comprobado para sampler, granular importado, sexta capa o transferencia simultánea.

La nube Freeze existente usa buffer de mezcla `CL_LEN=8192` y `CL_NG=6`; no es un reproductor granular de sample del usuario con posición/densidad/tamaño. `en_render` activa shedding por media segundo nominal cuando `en_load>75` (N L6344; A L7508). Cualquier reducción automática de actividad debe medirse y acordarse frente a R03.

`tools/build.py` comprueba .data+.bss ≤98304 B y reserva de pool ≥8192 B sobre `0x54000` (344064 B), además de referencias RAM/XIP y soft-double. Son límites de build, no uso medido. `docs/BASELINE.md` tiene **el mismo SHA en ambos** y refiere DUB-1/BERLIN de octubre; sus cifras de RAM/CPU no son evidencia actual de NACHTFAHRT v1.0.2, AISLING HEAD ni SinteSerrano. No asignar margen de diseño con ellas.

[BUILDING NACHTFAHRT](https://github.com/FartyPants/fm1-nachtfahrt/blob/5c3d69c4a04421cf4d06390e31eed0bf1271cf92/BUILDING.md) y [AISLING](https://github.com/stephencummins/fm1-aisling/blob/93d5fe802a39735eff2aede6e5bab54177b97ff7/BUILDING.md) documentan toolchain JieLi Linux x86-64 clang 4.0.1/pi32v2, SDK AC79NN_SDK_V1.2.1_2023-12-13, Python/Pillow y Bash; macOS usa contenedor linux/amd64 y Linux puede ejecutar nativo. El empaquetado necesita tres archivos externos SDK. Hay texto heredado AMB-1 y ejemplos de release viejos: comprobar scripts, no ejecutar ejemplos de publicación.

Comandos upstream para F1, **no ejecutados aquí**:

```sh
sh host/build_host.sh
tests/run_tests.sh
sh web/emu/build.sh
./build.sh
```

El build web usa `-DEN_HOST -DEN_WEB`, Emscripten, stack de 1 MiB y memoria inicial 32 MiB: no es el presupuesto del dispositivo. El emulador comparte motor/UI, no demuestra HAL, USB físico, flash ni deadlines de dispositivo. `tests/run_tests.sh` puede omitir update-path sin paquete y web sin emcc; revisar log de skips antes de afirmar baseline completo. El coordinador reportó limitaciones Windows/WSL/Git del entorno; este agente no intentó instalar, elevar, flashear ni mutar Git local.

## Licencias y contenido

Fuentes principales: [LICENSING NACHTFAHRT](https://github.com/FartyPants/fm1-nachtfahrt/blob/5c3d69c4a04421cf4d06390e31eed0bf1271cf92/LICENSING.md), [LICENSING AISLING](https://github.com/stephencummins/fm1-aisling/blob/93d5fe802a39735eff2aede6e5bab54177b97ff7/LICENSING.md). Este inventario distingue declaración upstream de verificación propia; no cierra una auditoría legal completa de cada dependencia.

| Material | Evidencia/licencia declarada | Acción antes de distribuir |
|---|---|---|
| Firmware/app/DSP y plataforma heredada de AMB-1/DUB-1/Felucca | Ambos declaran GPL-3.0-only; `LICENSE` íntegro en árboles. | Conservar avisos y fuentes correspondientes de cada binario y cambios. |
| Pluck/Karplus-Strong | Adaptación fm1_open/DaisySP, MIT; aviso en `amb.c`. | Preservar copyright y texto MIT. |
| Plate, shimmer, choir, ruido y cloud | Orígenes FoMni/Felucca/Skiff/JIANT citados, GPL según avisos/readme. | Revisar avisos del código al extraer; no atribuir todo al autor del fork. |
| NACHTFAHRT flash-wait | LICENSING cita felucca-bsp/HYP1, MPL-2.0 con uso bajo GPL vía §3.3. | Mantener avisos MPL de archivos y origen exacto; coordinador audita plataforma. |
| SEA5 piano/lluvia de NACHTFAHRT | SEA/tabla: MIT, Daninet/sea-codec/M-VAVE según LICENSING. | Preservar avisos y validar derivación usada al reutilizar decoder. |
| Piano NACHTFAHRT | Tres notas sonoras C3/C5/C6 Kawai vía Felucca, declaradas VCSL CC0. Se leyó [LICENSE CC0 primario](https://github.com/sgossner/VCSL/blob/c1ea7bcc3c7309650ab0da9d15c9cd1fbc4a4c7e/LICENSE) y árbol VCSL del SHA `c1ea7bcc3c7309650ab0da9d15c9cd1fbc4a4c7e`. | `tools/make_piano.c` aclara que archivos Felucca C2/C4/C5 suenan C3/C5/C6. No equiparar nombres con altura sin medición; falta reproducir conversión y hashes de entradas, con especialista audio. |
| Lluvia y Water NACHTFAHRT | Grabación del autor; lluvia guardada en `rainloop.c`; Water ajusta filtros sin sample almacenado. | No existe una licencia individual explícita de grabación en la tabla: documentar alcance del permiso para redistribuir audio separado; no llamarla CC0. |
| AISLING | README y árbol indican síntesis sin muestras; aires en AIRS citan O'Neill 1903 y O'Carolan/tradición, sin arreglo moderno. | Registrar fuente de melodías al estudiar; SinteSerrano requiere seis escenas originales. Dominio público no verificado por jurisdicción. |
| Fuentes | Barlow/Terminus OFL; AISLING agrega IBM Plex Mono con archivo OFL. | Empaquetar avisos y revisar restricciones de nombres al modificar. |
| SDK JieLi externo | Declarado Apache-2.0, tres blobs empaquetados desde checkout externo. | Auditar licencia/NOTICE y hashes del checkout real; no se descargó ni compiló SDK. |
| AISLING RUN4 CTL | Vendorizado SDK 0.2.1 de Eugen Schott, MIT; README y LICENSE-MIT presentes. | Mantener aviso si se conserva integración. |
| Lector del emulador AISLING | `reader.pin` fija fm1-reader `15355a6c76858f3c8141ec7bb7efb39195073fe1` y checksums; LICENSE primario leído: MIT. eSpeak NG declarado GPL-3.0-or-later. | Conservar fuentes/avisos del lector y eSpeak si se empaquetan; verificar commit eSpeak del artefacto real. NACHTFAHRT no fija ese lector por SHA en build.sh. |
| Plugin AISLING/JUCE | `plugin/CMakeLists.txt` fija JUCE 8.0.15; [LICENSE primario del tag](https://github.com/juce-framework/JUCE/blob/8.0.15/LICENSE.md) leído: módulos AGPLv3 o comercial, con dependencias adicionales. | El plugin necesita inventario/condiciones propios; no asumir que el resumen GPL-only de firmware cubre su distribución. No requerido para baseline firmware. |

El intento de consultar `versilianstudios/VSCO-2-CE` vía API devolvió error y no se usa como prueba de licencia VCSL; son bibliotecas diferentes. Después, con referencia aportada por `sample_audio`, se consultó el repositorio correcto `sgossner/VCSL`: LICENSE CC0 y árbol recursivo completo, sin descargar WAV. La trazabilidad de la transformación sigue abierta por la diferencia de nombres/octavas. Los archivos multimedia de sitio/plugin no fueron descargados ni escuchados. La auditoría de derechos de todos los assets de marketing y dependencias transitivas del plugin queda pendiente si se decide distribuirlos; el manifiesto registra sus rutas.

## Gaps de aceptación R01–R16

Todos los requisitos siguen sin aceptación de SinteSerrano; «referencia» indica código reutilizable sujeto a F1, no prueba pasada.

| ID | Referencia existente y brecha |
|---|---|
| R01 | Generación autónoma en ambos; falta ejecución ≥60 min, silencios esperados definidos y medición de underruns. |
| R02 | Compás global fijo 4/4; falta transporte 3/4, 6/8, acentos cruzados y libre con BPM explícito. |
| R03 | Cinco capas de origen; falta resolver sexta capa percusión y contratos de voces/degradación. |
| R04 | Blancas por grado/negras FX presentes; faltan menor armónica visible, exhaustividad tonal/modos, estabilidad al cambiar acordes y modos opcionales claros. |
| R05 | Captura ≥3 notas, pausas y respuestas presentes; falta adaptar métrica, ejecutar escenarios y escucha humana. |
| R06 | NACHTFAHRT tiene muestras compiladas; AISLING instala packs de datos. Ninguno demuestra sample propio importable sin reflashear. |
| R07 | Piano afinado interno NACHTFAHRT es referencia parcial; falta sample arbitrario, raíz/afinación, medición con patrón y editor. |
| R08 | Drone sintético/choir existente; falta loop de sample propio sostenido, suave y en acorde con prueba anticlic. |
| R09 | Freeze granular del audio mezclado existente; falta motor granular de sample importado con controles pedidos y presupuesto. |
| R10 | Filtro/eco/reverb/shimmer/freeze y controles presentes; falta paridad y pruebas integradas de SinteSerrano. |
| R11 | Recetas upstream de otra identidad; faltan seis escenas originales y revisión musical argentina. |
| R12 | Persistencia de parámetros/pack existente; muestras y nueva estructura requieren límites, migraciones, interrupción/CRC y pruebas. |
| R13 | AISLING tiene editor/pack manager web en inglés; faltan importación/grabación, recorte, afinación y transferencia de audio en español. |
| R14 | Emuladores/manuales upstream disponibles; faltan build reproducible, español y matriz de paridad documentada. |
| R15 | El usuario aportó pruebas históricas del 30/11/2026: nueva generación, UCUN UC25HQ80, JEDEC 0xB36014, 1 MiB, key 0x980F, stock V015, M-Bootloader 2.4-395e6cc y builds Felucca FM-1_900/NACHTFAHRT v1.0.2 satisfactorios. Es identificación y compatibilidad históricas aportadas, sin repetirlas aquí. Faltan mapa auditado para SinteSerrano, build/recursos propios y validación física de cambios; PCB pendiente no bloquea la auditoría. |
| R16 | GPL y avisos existentes son punto de partida; faltan inventario cerrado, permisos de muestras, dependencias, hashes y build redistribuible. |

## Contratos a congelar después de F1

Propuesta para revisión del coordinador, sin implementación ni cambios de interfaz acordados:

1. Transportar posiciones en ticks enteros con denominador común de seis corcheas; 3/4 acentos 0/2/4 y 6/8 0/3, sin confundir subdivisión ternaria con tresillos. Mantener por separado compás, pulso de tempo y longitud de cada secuencia.
2. Publicar eventos musicales `timestamp, note_on/off, pitch MIDI, velocity, layer`, semilla y snapshots de escala/acorde. El teclado consulta escala estable; el generador puede resolver tensiones según acorde sin remapear blancas.
3. Separar memoria de frase de reloj fijo: reemplazar 16/32/64 semicorcheas implícitas por duraciones derivadas; registrar pausas e intervalos y prioridad manual. Preservar comportamiento de captura probado por upstream antes de extenderlo.
4. Acordar con audio las seis capas, presupuesto de voces, colas y note-off/mute/panic; ninguna ruta musical escribe flash o asigna memoria en render.
5. Reservar rutas de motor y pruebas recién después de elegir baseline: ambos concentran música/DSP en `amb.c`, por lo que dos especialistas no pueden editarlo en paralelo sin extracción o turnos coordinados.

## Estado de entrega y siguiente acción

A02 entrega documentación y evidencia estática. Este agente no ejecutó suites/builds upstream; el coordinador ejecuta el baseline host en CI Linux de GitHub y conserva su evidencia por separado. El gate F1 sigue abierto. El verificador documental terminó con exit 0 el 2026-12-07 18:08:44 UTC en PowerShell 7.6.9 / Windows 10.0.26300.0. Los dos intentos previos detectaron un delimitador de salto de línea literal del verificador y un rango de extracto que excedía una línea; fueron corregidos y se conservan sus salidas en `music-verification-failed*.log`. No fueron fallos del instrumento. Los controles del manifiesto no equivalen a aceptación funcional ni a compatibilidad física.

Commit/rama de entrega: se informan al coordinador tras publicación por API, sin integrar main. Si esa publicación falla, estos archivos locales y sus hashes son el entregable revisable; no hay autorización para elevar sandbox ni instalar toolchain global.

Siguiente acción concreta: coordinador consolida A02 con A03/A04 y elige baseline por ADR; revisa la CI host Linux en curso, compila el SHA exacto en un entorno reproducible permitido (local o CI), ejecuta tests web/firmware y mide RAM/pool/tiempo de bloque antes de congelar Clock/Music/Audio. Incorporar las pruebas físicas históricas aportadas por el usuario con procedencia y fecha, separadas de la validación de nuevos cambios. Mantener F1 bloqueado hasta la evidencia necesaria; no implementar firmware ni flashear.


## A08-perfiles — Auditoría delta de upstreams y perfiles F2 (2026-12-09)

Clones en WSL `~/upstream-audit/` (fuera del repo); sólo `git log/diff/show/grep`, ningún script ejecutado.

**NACHTFAHRT** (lock `v1.0.2` = `5c3d69c4a04421cf4d06390e31eed0bf1271cf92`) → `main` `f2de0d6f884d02ef29be58c010056224ef5dd98d`: 2 commits (`d3ce2dd` y `f2de0d6`, 2026-11-15), sólo `README.md` (+2 líneas, botón Ko-fi). Sin tag nuevo (último `v1.0.2`). `LICENSE` idéntico (sha256 `3972dc97…6986`, GPL-3.0 texto) y `LICENSING.md` declara GPL-3.0-only. Nada funcional: **no se propone mover el lock**.

**AISLING** (lock `93d5fe802a39735eff2aede6e5bab54177b97ff7` = `v1.8-26-g93d5fe8`) → `v1.8.2` `43b5ff9d89c44bce369a339c5a5a265836ccdadd` (2 commits: `8be8337` "AISLING 1.8.2: the screen is a harp" + merge). 40 archivos, +396/−116: `firmware/src/app/ui.c` (dibujo de pantalla), `host/amb_host.c`, `tools/make_pages.py`, `fmhub.json` e imágenes. El mensaje declara que sonido, piezas y guardado son los de 1.8; el diff de `ui.c` no toca ritmo/métrica/generación (sólo `draw_meters` gráfico). Tras `v1.8.2`, `main` = `c3f12f1` (+4 commits: tarjeta del hub, `fmhub.json`, `docs/hub-card.png`). `LICENSE` idéntico (mismo sha256) en lock, `v1.8.2` y `main`; `LICENSING.md` GPL-3.0-only, con "AISLING's changes … Copyright (C) 2026 Stephen Cummins, GPL-3.0-only". Compatible con SinteSerrano GPL-3.0-only conservando avisos. **Propuesta**: mantener el lock (delta sólo de UI/identidad visual); si el coordinador quiere seguir tags, actualizar a `v1.8.2` es inocuo para música.

**Reutilizable para ternario/folklore**: ambos tienen `en_euclid` (Bjorklund, cita a Toussaint) sobre rejilla binaria de semicorcheas y `swing` en `firmware/src/dsp/amb.c` (AISLING `v1.8.2` líneas ~377 y ~4621; NACHTFAHRT `main` ~366 y ~4106). Rejilla binaria de 16/32 pasos, no ternaria; el contrato excluye tablas creativas de AISLING como identidad argentina. No se copió código ni tablas; los perfiles F2 no usan Euclides. Idea eventualmente útil (no aplicada): ritmo euclidiano sobre 6 o 12 corcheas para variaciones de percusión, implementable desde el algoritmo publicado sin código upstream.

**Perfiles F2**: ver `docs/research/f2-profiles.md` (diseño, tablas, fuentes, evidencia y pendientes). Resultado: `profile: checks=777556 failures=0` normal y con ASan/UBSan; suite completa (con el workaround del coordinador para `git rev-parse` en worktree) sin fallos en ambos modos (`store: groups=12 checks=437 failures=0`, `preview: 106334 frames…`, wav sha256 `529474d2…84ed`).

## A08-render — Escena M15, continuidad y 2/4 (2026-12-09)

Rama `ss/f5-music`. Detalle, comandos, cifras y sha256 en [f2-render.md](f2-render.md).

- `SS_MUSIC_2_4 = 4`: compás de 192 ticks con acentos 0/96, más su caso M01 de 10000 compases. El huayno pasa a 2/4 con la misma célula y ciclo 192, y `SS_MUSIC_PROFILE_VERSION` sube a 2.
- `tools/render_scene.c` produce el render de escena: perfil → bridge → anillo `ss_safety` → `sample_voice`, con timbres sintéticos generados en código, sin heap y en PCM16 mono a 24 kHz. `tests/music/test_scene.c` corre 60 minutos simulados por perfil con 0 huérfanas, determinismo por hash y huecos acotados (N = 4 s). Tarda 22,7 s con `-O2`.
- Gap de interfaz detectado: el evento del bridge no lleva rol ni articulación. El render usa una tabla lateral `note_id → rol` y se propone un campo `articulation`.
- Los seis renders de 2 minutos para escucha humana quedan fuera del repo, en `C:\Users\amedina\SinteSerrano-renders\`. Todo sigue pendiente de escucha.
