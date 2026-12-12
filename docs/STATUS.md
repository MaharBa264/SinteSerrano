# Estado — 2026-12-11

## Resultado

**Balance de la chacarera.** En tres semillas WASM el bombo ganó unos 4,4 dB frente a guitarra y lead durante los apoyos de dos y tres. Comparación A/B de dos minutos verificada en host. [Mediciones, guía de escucha y reproducción](research/chacarera-tocable.md#ajuste-de-mezcla-del-11-de-diciembre).

**Primera chacarera generativa tocable.** Bombo, rasgueo de seis cuerdas y lead manual integrados. El emulador verificó repetibilidad por semilla, variación, partes aisladas y continuidad del lead. Hay un WAV de dos minutos y un emulador interactivo. [Escucha, controles y evidencia](research/chacarera-tocable.md).

**Sample USB al teclado DEV probado en CI.** Dos agentes implementaron por rutas separadas el handoff de bancos con leases y una prueba de Web Serial → SSXF → teclas virtuales → PCM. El test comparó dos emuladores frame a frame mientras sólo uno recibía B y confirmó continuidad de A, BUSY para una tercera carga, nuevo ataque, liberación y pánico. GCC y Clang con sanitizadores pasaron 9 grupos/403 checks del link; WASM, overlay pi32v2 y 81 pruebas web pasaron. La regresión completa del baseline pasó en CI. La prueba física sigue pendiente. [Diseño, resultados y límites](research/f3-usb-keyboard-dev.md). En Windows pasaron `node --check` de los dos tests JS, 81 pruebas web y 24 pruebas del orquestador con 2 omisiones de symlink propias de Windows. WSL devolvió `Wsl/E_ACCESSDENIED` y no hay compilador C/emcc local.

**Endpoint USB de muestras DEV.** La app transfirió un WAV PCM16 de 4 096 frames al firmware WASM. El receptor validó CRC y publicó dos generaciones al cerrar las transferencias. Cancelar y desconectar conservó la última generación completa. El enganche CDC pasó el enlace pi32v2 y sus verificadores con el almacén RAM. [Implementación, pruebas y límites](research/f3-usb-endpoint-dev.md).

**Integración de `ss/f23-continue`.** Se incorporaron perfiles v3 y variación de frase, escena con voz principal, adaptador de activos, empaquetado SysEx, Web Serial, recorte y afinación. Las suites combinadas pasaron en GCC y Clang con sanitizadores, 81 pruebas web y los gates pi32v2 y WASM. [Cambios y evidencia](research/f23-develop-integration.md).

**Tramo 5 en curso.** El banco DEV verificó una hora simulada de teclado, con 4 043 ráfagas y 127 reataques tras pánico. Soltar Do mientras Re sigue presionado conserva la segunda nota. El código generado para pi32v2 accede al estado de las teclas con una palabra de 32 bits alineada. La aplicación DEV sigue enlazando con los verificadores de NACHTFAHRT y el overlay inerte conserva el baseline. La prueba física sigue pendiente. [Estabilidad, mediciones pendientes y regreso a firmware conocido](research/f5-dev-stability.md).

El paquete V15 publicado por M-VAVE pasó la verificación de SHA-256 y CRC en CI. La coincidencia de la cabecera protegida de ese paquete con la de la UC25HQ80 se comprobará en la unidad. [Verificación del paquete](https://github.com/MaharBa264/SinteSerrano/actions/runs/48430051466).

La sonda anterior de los 15 módulos enlazados se conserva como referencia de integración. [Sonda y overlay](research/f5-firmware-probe.md) y [ADR-0005](decisions/0005-restricciones-pi32v2-y-articulacion.md).
- **Coordinador:**
  - CI pi32v2 con el toolchain real: sonda por objeto y overlay de enlace.
  - `ss_mem.h` y `ss_div64.h`, porque la imagen no trae libc ni runtime de división. Bridge, reloj y escalas ya no usan división nativa de 64 bits (4,2 M checks).
  - Campo `articulation` en el bridge.
- **music_engine** (`e8280c2`, `0963738`):
  - `SS_MUSIC_2_4` y huayno en 2/4.
  - Perfiles v3 con humanización de velocidad y variación diatónica de frase.
  - Render de escena M15 con pregunta, respuesta y variación de la voz principal.
  - Seis WAV de 2 min en `C:/Users/amedina/SinteSerrano-renders/`, fuera del repo. Ver [render](research/f2-render.md).
- **sample_audio** (`78542a3`, `7271466`):
  - Audio en punto fijo Q32.32 con float simple, sin `double`, libm ni libc. La guardia `check_single_precision.sh` corre en la suite.
  - Error de afinación ≤ 0,0001 cents.
  - Manifest v2 persistido en el almacén, que sobrevive al reinicio (store 1702 checks, transfer 845 checks).
  - Adaptador del manifest v2 a pitch, loop y voz. Empaquetado SysEx 7-en-8 en C y JS con vectores compartidos.
  - El hash del preview cambia a `985cc414…4855`: mismos frames y mismo pico, y 21 muestras difieren en 1 LSB. Ver [punto fijo](research/f3-fixed-point.md) y [manifest v2](research/f3-manifest-v2.md).
- **Bloqueos humanos:**
  - Escuchar los seis WAV de escena y el WAV de frase.
  - Medir en el FM‑1 cuando exista una imagen con enganches.
  - Auditar la región de flash para muestras.
  - No hay flasheo automático.

**Fases 0 y 1 concluidas. Tramo 4 de F2/F3 integrado en `ss/f23-continue`: perfiles rítmicos, teclado→sesión manual, ALL_OFF/ACK y transferencia SSXF verificados en host.**

Integración del tramo 4, verificada por el coordinador. La suite host completa pasa en WSL Ubuntu 24.04 con GCC 13.3.0, en modo normal y con ASan/UBSan, y las 58 pruebas web pasan en Node 24.19.0 sobre Windows. El render de frase conserva el hash `529474d2…f84ed`, de modo que no hay regresión de audio.
- **Coordinador.** Agregó el mailbox ALL_OFF/ACK y el anillo de eventos con recuperación por overflow (M12, 931 checks) en `05450ab`. Conectó la cola de UI con KEY_UP reservado (blancas a escala, negras a efectos), el pánico y la escala diferida (M07, 1232 checks) en `543c62d`. [Evidencia](research/f2-control-safety.md).
- **music_engine.** Entregó seis perfiles: zamba, chacarera, vidala, baguala, huayno y libre. Tienen acentos cruzados M04, modo libre M05, humanización M14 independiente de la partición y 777 556 checks. Entrega `8285d81`, integrada en `8cbebc2`. Todos los patrones esperan escucha humana. [Perfiles](research/f2-profiles.md) y [ADR-0003](decisions/0003-perfiles-ritmicos-prng-y-huayno.md).
- **sample_audio.** Entregó SSXF v1.0: receptor C sobre el almacén, emisor JS y vectores dorados idénticos en C y JS. Suma 813 checks y 100 000 marcos de fuzz, y ante un corte en cualquier etapa recupera una generación íntegra. Entrega `d88b383`, integrada en `e12ede9`. [Protocolo](research/f3-transfer.md) y [ADR-0004](decisions/0004-protocolo-ssxf-f3.md).
- **Auditoría delta de upstreams.** NACHTFAHRT sólo cambió el README; AISLING v1.8.2, la UI; ECHOFIELD, MIDI y clock. Ninguno cambia ritmo, transferencia ni licencia. El lock se mantiene; sólo se corrigió el `ref` de Felucca a `v1.8.4`.

Antecedentes:
El código conserva fase al cambiar tempo, retima apagados pendientes, genera una respuesta semillada y reproduce una voz PCM16 con fundido de bucle y release. La CI generó el primer WAV de motivo y respuesta. El adaptador de firmware y la aceptación de F2 y F3 siguen pendientes. [Resultados, límites y WAV](research/phrase-voice-validation.md).

F2 conserva la escala hasta cerrar la frase y entrega el lead al teclado. F3 publica muestras verificadas en un almacén simulado de dos bancos y conserva la generación que usa cada voz. La integración `fb5158a36d8f937210d56203b9ad3993e4427710` pasó con GCC y Clang con sanitizadores. Música entregó en `46604daaac04918c266d53a7705d91641fbd8fe8` y audio en `4bafcb4a4676d39da54e4825bcde21a8d0f0db5d`. [Prueba conjunta y recuperación](research/f23-capture-store-validation.md).

La animación **Pañuelo serrano** quedó integrada en la app web. Tiene vista previa de 3/4 y 6/8, pausa y movimiento reducido. La revisión `4de11c5112111c8d96d1e6dad56c60f416fa5a16` pasó 44 pruebas web y la CI C de host. La pantalla del FM‑1 queda pendiente de su adaptador visual. [Animación y comprobaciones](research/panuelo-serrano.md).

La aplicación web de F4 tiene teclado Web MIDI, preparación WAV, envío al endpoint de muestras DEV y exportación JSON/MIDI desde archivo local o ejemplo. R17–R19 registran la lectura de composiciones del FM‑1, el teclado remoto y la interpretación BLE MIDI. El prototipo depende de que el sistema exponga un puerto MIDI. Falta el endpoint para leer composiciones y la verificación USB y BLE en el equipo. [Aplicación y requisitos](COMPANION.md).

La integración web `aa67b3811c60b331154c8f180b4ae929ca010b0b` pasó 41 pruebas Node en CI y en Windows. Audio entregó WAV en `c4b279882aea4738a661f0ccef6ea39056a16877` y música el formato y exportador MIDI en `4deae30ac763e23d3193f04daee0967fae39252e`. El coordinador integró la UI, el teclado y la corrección de reconexión. [CI web](https://github.com/MaharBa264/SinteSerrano/actions/runs/48164269156).
[ADR-0001](decisions/0001-base-y-limites-de-reutilizacion.md), [auditorías](research/README.md), [baseline F1](BASELINE.md), [validación](research/validation.md).

## Equipo y entorno
Tramo 4 (2026-12-09): esta sesión tiene worktrees de Git, WSL Ubuntu 24.04 con GCC y push a GitHub; Docker sigue sin motor activo. Queda levantada la excepción operativa anterior. El coordinador trabaja en el worktree `SinteSerrano-wt/coord` (`ss/f23-continue`). music_engine trabajó en `SinteSerrano-wt/music` (`ss/f23-music`) y sample_audio en `SinteSerrano-wt/audio` (`ss/f23-audio`), ambos subagentes reales en paralelo sobre la base `e5332cc`. El checkout principal (main local `ea492ac` con copia sin commitear de develop) no se tocó. Hallazgo: `wsl -- bash -lc` expande `$?` en el shell externo y muestra códigos de salida falsos, así que se usa `wsl -e bash -c`. CI ahora también corre en ramas `ss/**`.

Dos especialistas implementaron en carpetas aisladas bajo `.local` y publicaron en ramas propias. El coordinador revisó sus cambios, agregó la prueba conjunta y verificó los doce blobs de las entregas al copiarlos a la raíz local. Detalles, comandos, resultados y límites en [verificación A08/A09](research/core-validation.md).

F1: rama codex/f1-baseline desde ec752d6. Orquestador tools/baseline.py y CI unificada verificados; contratos compartidos revisados por music_engine y sample_audio en carpetas aisladas. Los límites de uso interrumpieron entregas; tras restablecerse se reanudaron sin rehacer auditorías. Imagen Emsdk/Python/Pillow y FriBidi fijados por digest/hash; preparación con red y build sin red. CI47961116091 ejecutó beafa4935977ef164c4cdb3295cc8b8fff0c4c2f:24 pruebas Linux sin skips y49 checks requeridos, incluidos32 escenarios. Tres binarios repetidos idénticos; cinco hashes iguales a F0. Evidencia extraída y ZIP verificado en47963307788. Fallos iniciales y correcciones conservados. [Comando único](BUILD.md), [contratos](contracts/README.md), [ADR-0002](decisions/0002-build-y-contratos-f1.md), [evidencia F1](research/f1-validation.md).

Dos subagentes reales: music_engine (A02) y sample_audio (A03). Entregaron en ramas propias vía GitHub API; coordinador revisó informes, repitió smokes y ejecutó CI integrada. Revisiones cruzadas completadas; sin tareas de agentes dejadas corriendo al cerrar el bloque.
Sandbox permite archivos pero protege .git; crear ramas/checkouts locales falló. WSL denegado, Docker sin motor, sin C/emcc en PATH. Se usaron rutas documentales exclusivas y commits remotos; es una excepción operativa documentada, no worktrees simulados ni edición concurrente del mismo archivo. No iniciar edición paralela de firmware en este checkout.
Local: HEAD main permanece ea492ac0f163447bcb17f793b82807378b35afde; archivos de documentación actualizados sin commits locales. GitHub contiene las ramas y commits de entrega. No borrar/stashear/resetear cambios locales automáticamente para sincronizar.

## Hardware objetivo
Identificado por el propietario en pruebas del 30/11/2026: M-VAVE FM-1 nueva generación, UCUN UC25HQ80, JEDEC 0xB36014, 1 MiB, key0x980F, original V015, M-Bootloader2.4-395e6cc. Builds Felucca FM-1_900 y NACHTFAHRT v1.0.2 probados satisfactoriamente según su reporte.
PCB pendiente no bloquea. No se repitió identificación hoy; no hubo escritura USB, flasheo ni modificaciones de loader/particiones/rescate. [Mapa y procedencia](research/hardware.md).

## Pruebas y presupuesto actuales
- Host: PASS, 32 escenarios incluidos orphans, run47892734273. El primer run canceló a20min; se diagnosticó read recursivo por macro de atributos/glibc FORTIFY. Adaptación: preincluir unistd/syswait; hardening y fuentes intactos.
- App pi32v2: PASS, imagen429508B; .data+.bss80052/98304B; pool289264/344064B. Márgenes calculados:152056B imagen,18252B data,54800B pool. No son un presupuesto de nuevas voces aprobado.
- WASM emu/app: PASS con Emsdk6.0.13; sin lector opcional de voz ni prueba interactiva.
- Paquete upstream DEV: PASS y hashes repetidos en dos compilaciones; SDK oficial commitd179b4484759423312073f5fbb232501aa491047, LICENSE Apache2.0 y tres hashes verificados.
- Modelos OTA/loader/installer: PASS, run47893877151. Sin stock V15/V16: sus pins/retorno siguen pendientes.
- Helpers codec/afinación y verificación documental: PASS acotado. No equivalen a prueba DSP C/JS, CPU física, loop anticlic ni aceptación de producto.
[Presupuesto](research/budget.md) y [logs durables con comandos/entorno/SHA](research/validation.md).

## Tareas y commits
| Tarea | Estado | Entrega |
|---|---|---|
| A01 entorno/Git/roles | completada con límites registrados | platform.md y platform-local.txt |
| A02 música | completada | codex/f0-music, 457d8256de8009b370ec9c220d9b9361fbf8d24b |
| A03 audio | completada | codex/f0-audio, 97e3a94b424980221e233d340efdbcdaa1b4aba9 + fc9a95d4bd4dd229b9f6f60cf544eea2385483fe |
| A04 hardware/licencias/presupuesto | completada para F0 | hardware.md, licenses.md, budget.md, lock |
| A05 base y ADR | completada | ADR-0001; elección reversible basada en evidencia |
| A06 baseline/build/tests | completada para F1 | tools/baseline.py, lock schema2, BUILD.md; CI47961116091 |
| A07 contratos y mapa de extracción | completada para F1 | docs/contracts; extracción funcional incremental en F2/F3, sin refactor prematuro |
| A08 reloj, escalas y perfiles | Captura manual, prioridad, cambio diferido, perfiles y respuesta en host. Escucha y verificación física pendientes | `codex/f2-live`, `codex/f23-capture-store` |
| A09 sampler offline y afinación | PCM16 afinado, bucle y archivo WAV. Reemplazo y recuperación en RAM simulada. Backend físico, antialias y otras opciones de importación pendientes | `codex/f3-voice`, `codex/f3-store` |
| A08-perfiles | Seis perfiles deterministas, M04/M05/M14 y huayno en 2/4. Escucha pendiente | `ss/f23-music` `8285d81`, `ss/f5-music` `e8280c2` |
| A09-transfer | SSXF v1.0 host C/JS, cortes y fuzz. Manifest v2 persistido en modelo de almacén. Transporte físico pendiente | `ss/f23-audio` `d88b383`, `ss/f5-audio` `78542a3` |
| A08-perfiles v3 | Humanización de velocity, variación de frase y escena con voz principal. Escucha pendiente | `ss/f2-variation` `0963738` |
| A09-assets y SysEx | Adaptador de asset a configuración de voz y codec 7-en-8 con vectores C/JS. Endpoint físico pendiente | `ss/f3-asset` `7271466` |
| A10a control y seguridad | Una hora WASM con pánico y reataque, y accesos de palabra revisados en pi32v2. Verificación física pendiente | `codex/dev-vertical` `b334a6b`, `488df47` |
| A10b diagnóstico y regreso | V15 del fabricante verificado fuera del equipo. Identificadas telemetría y límites de I2S, USB y stacks. Captura física pendiente | `codex/dev-vertical` `d1439b2` |
| A10c sample al teclado DEV | Enlace de dos bancos y leases, raíz/cents, A→B sin corte, BUSY y pánico probados en host y WASM; baseline completo verificado y hardware pendiente | `codex/usb-samples-dev` `0dc4b7d` |
| A11 aplicación web y conexión | Teclado, edición WAV, exportación local y Pañuelo serrano en 2/4. Endpoint de muestras verificado en WASM. Validación física pendiente | `codex/usb-samples-dev` y `ss/f23-continue` |

Continuación A08/A09 en `codex/f23-phrase-voice`. Música entregó motivo y respuesta en `8ef239588f56822db2cc8d0619340b5dba629a2c` y audio la voz con bucle en `f6129248b5d16bac77997d98f232be80de40c46d`. El puente pasó por separado en `acaa926e4355c13068b812824340278ed2042df6`. La [CI 48053064069](https://github.com/MaharBa264/SinteSerrano/actions/runs/48053064069) validó la integración `a13dc39aea2c2e00bf7a89aa9777e33cbcd08801` con GCC y con Clang bajo sanitizadores. El cierre documental conserva los archivos de ejecución probados.

Coordinación: primer commit e20853bce67d6e84c91f00f830fddaef03d21890; consolidación 47b0645047d06b79e63b5883db32a67772acf07b en codex/f0-coordination / develop. Verificados 48 cambios sin borrados, gitlink exacto, 14 blobs de especialistas y 21 documentos sin enlaces locales rotos. [PR borrador #1](https://github.com/MaharBa264/SinteSerrano/pull/1). El cierre documental posterior conserva fuentes/workflows; SHA final en esas refs, sin commit local ni SHA autorreferente inventado.

Entregas F1: music_engine, codex/f1-music en9fc9759058b2a813433a59103c4be794ca6a4262; sample_audio, codex/f1-audio en5308b6b2f09e3b304106318ef2f3b659707acab4. Coordinador concilió ACK/epochs, orden de eventos y origen manual/auto; ambos especialistas confirmaron el acuerdo semántico. Integración conserva esos commits como padres. Código probado: beafa4935977ef164c4cdb3295cc8b8fff0c4c2f; cierre posterior documental, sin cambiar sus blobs de ejecución. SHA final consultable en codex/f1-baseline y develop; main sigue protegido y no se publica release.

Integración F1:993b99a8d466165882e6b2d420e77d6076441ba5, publicada en codex/f1-baseline y develop, sin force push. Verificación remota: sin borrados, gitlink exacto y cinco blobs de ejecución iguales a beafa493;33 documentos/evidencias iguales a sus archivos revisados. [PR borrador #2](https://github.com/MaharBa264/SinteSerrano/pull/2), base codex/f0-coordination, deja sólo el diff F1. El commit posterior sólo registra este cierre y el checklist; no afirma una nueva ejecución CI. Comprobación local final:24 tests,22 pasan/2 symlinks omitidos en Windows (24 pasan en Linux); configuración y enlaces Markdown válidos, git diff --check sin errores.

## Decisiones y riesgos pendientes
Preservar seis capas (incluida percusión), teclado estable y memoria. Ambos motores musicales auditados siguen en transporte global4/4. Los packs AISLING no son samples. ECHOFIELD/Felucca no conservan la muestra previa en su reemplazo: diseñar transacción propia. No trasladar mapas o buffers entre motores completos.
Se excluyen arte y grabaciones de permiso ambiguo. El código derivado conserva GPL-3.0-only y avisos aplicables. La aceptación de producto incluye R01–R19 y la revisión de escenas originales.
Dependencias de userspace fijadas; no se afirma hermeticidad del kernel/daemon/red. El submódulo se inicializó y verificó en CI; inicialización local sigue bloqueada por protección de .git. Contratos semánticos acordados; ABI/puente y protocolo físico requieren implementación y pruebas posteriores. CPU/stack/underruns en unidad real requieren medición humana antes de aumentar carga. No declarar1.0 sin pruebas físicas y aprobación musical.

## Siguiente acción concreta

Preparar una lectura acotada de los diagnósticos de aplicación y la medición del máximo de uso de ambos stacks. Para el primer banco físico, comparar tiempo máximo por bloque y diferencias de los contadores I2S y USB con la referencia. Sigue pendiente verificar la coincidencia de la cabecera protegida de la unidad UC25HQ80 con la del paquete de regreso antes de proponer una instalación manual.

La siguiente acción musical es escuchar los cuatro pares A/B y decidir si el balance ajustado permite seguir ambos compases con comodidad. [Alcance y criterios de la alfa](ROADMAP.md).
