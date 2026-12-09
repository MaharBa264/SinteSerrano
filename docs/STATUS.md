# Estado — 2026-12-09

## Resultado
**Fases 0 y 1 concluidas. Captura manual y recuperación de muestras verificadas en host.**
El código conserva fase al cambiar tempo, retima apagados pendientes, genera una respuesta semillada y reproduce una voz PCM16 con fundido de bucle y release. La CI generó el primer WAV de motivo y respuesta. El adaptador de firmware y la aceptación de F2 y F3 siguen pendientes. [Resultados, límites y WAV](research/phrase-voice-validation.md).

F2 conserva la escala hasta cerrar la frase y entrega el lead al teclado. F3 publica muestras verificadas en un almacén simulado de dos bancos y conserva la generación que usa cada voz. La integración `fb5158a36d8f937210d56203b9ad3993e4427710` pasó con GCC y Clang con sanitizadores. Música entregó en `46604daaac04918c266d53a7705d91641fbd8fe8` y audio en `4bafcb4a4676d39da54e4825bcde21a8d0f0db5d`. [Prueba conjunta y recuperación](research/f23-capture-store-validation.md).

La animación **Pañuelo serrano** quedó integrada en la app web. Tiene vista previa de 3/4 y 6/8, pausa y movimiento reducido. La revisión `4de11c5112111c8d96d1e6dad56c60f416fa5a16` pasó 44 pruebas web y la CI C de host. La pantalla del FM‑1 queda pendiente de su adaptador visual. [Animación y comprobaciones](research/panuelo-serrano.md).

La aplicación web de F4 tiene teclado Web MIDI, preparación WAV y exportación JSON/MIDI desde archivo local o ejemplo. R17–R19 registran la lectura de composiciones del FM‑1, el teclado remoto y la interpretación BLE MIDI. El prototipo aún depende de que el sistema exponga un puerto MIDI, y el firmware necesita endpoints para envío de samples y lectura de composiciones. [Aplicación y requisitos](COMPANION.md).

La integración web `aa67b3811c60b331154c8f180b4ae929ca010b0b` pasó 41 pruebas Node en CI y en Windows. Audio entregó WAV en `c4b279882aea4738a661f0ccef6ea39056a16877` y música el formato y exportador MIDI en `4deae30ac763e23d3193f04daee0967fae39252e`. El coordinador integró la UI, el teclado y la corrección de reconexión. [CI web](https://github.com/MaharBa264/SinteSerrano/actions/runs/48164269156).
[ADR-0001](decisions/0001-base-y-limites-de-reutilizacion.md), [auditorías](research/README.md), [baseline F1](BASELINE.md), [validación](research/validation.md).

## Equipo y entorno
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
| A08 reloj, escalas y perfiles | captura manual, prioridad, cambio diferido y respuesta en host. Perfiles y UI pendientes | `codex/f2-live`, `codex/f23-capture-store` |
| A09 sampler offline y afinación | PCM16 afinado, bucle y archivo WAV. Reemplazo y recuperación en RAM simulada. Backend físico, antialias y otras opciones de importación pendientes | `codex/f3-voice`, `codex/f3-store` |
| A11 aplicación web y conexión | teclado, WAV y exportación local. Protocolo de archivos y validación física pendientes | `codex/web-companion` |

Continuación A08/A09 en `codex/f23-phrase-voice`. Música entregó motivo y respuesta en `8ef239588f56822db2cc8d0619340b5dba629a2c` y audio la voz con bucle en `f6129248b5d16bac77997d98f232be80de40c46d`. El puente pasó por separado en `acaa926e4355c13068b812824340278ed2042df6`. La [CI 48053064069](https://github.com/MaharBa264/SinteSerrano/actions/runs/48053064069) validó la integración `a13dc39aea2c2e00bf7a89aa9777e33cbcd08801` con GCC y con Clang bajo sanitizadores. El cierre documental conserva los archivos de ejecución probados.

Coordinación: primer commit e20853bce67d6e84c91f00f830fddaef03d21890; consolidación 47b0645047d06b79e63b5883db32a67772acf07b en codex/f0-coordination / develop. Verificados 48 cambios sin borrados, gitlink exacto, 14 blobs de especialistas y 21 documentos sin enlaces locales rotos. [PR borrador #1](https://github.com/MaharBa264/SinteSerrano/pull/1). El cierre documental posterior conserva fuentes/workflows; SHA final en esas refs, sin commit local ni SHA autorreferente inventado.

Entregas F1: music_engine, codex/f1-music en9fc9759058b2a813433a59103c4be794ca6a4262; sample_audio, codex/f1-audio en5308b6b2f09e3b304106318ef2f3b659707acab4. Coordinador concilió ACK/epochs, orden de eventos y origen manual/auto; ambos especialistas confirmaron el acuerdo semántico. Integración conserva esos commits como padres. Código probado: beafa4935977ef164c4cdb3295cc8b8fff0c4c2f; cierre posterior documental, sin cambiar sus blobs de ejecución. SHA final consultable en codex/f1-baseline y develop; main sigue protegido y no se publica release.

Integración F1:993b99a8d466165882e6b2d420e77d6076441ba5, publicada en codex/f1-baseline y develop, sin force push. Verificación remota: sin borrados, gitlink exacto y cinco blobs de ejecución iguales a beafa493;33 documentos/evidencias iguales a sus archivos revisados. [PR borrador #2](https://github.com/MaharBa264/SinteSerrano/pull/2), base codex/f0-coordination, deja sólo el diff F1. El commit posterior sólo registra este cierre y el checklist; no afirma una nueva ejecución CI. Comprobación local final:24 tests,22 pasan/2 symlinks omitidos en Windows (24 pasan en Linux); configuración y enlaces Markdown válidos, git diff --check sin errores.

## Decisiones y riesgos pendientes
Preservar seis capas (incluida percusión), teclado estable y memoria. Ambos motores musicales auditados siguen en transporte global4/4. Los packs AISLING no son samples. ECHOFIELD/Felucca no conservan la muestra previa en su reemplazo: diseñar transacción propia. No trasladar mapas o buffers entre motores completos.
Se excluyen arte y grabaciones de permiso ambiguo. El código derivado conserva GPL-3.0-only y avisos aplicables. La aceptación de producto incluye R01–R19 y la revisión de escenas originales.
Dependencias de userspace fijadas; no se afirma hermeticidad del kernel/daemon/red. El submódulo se inicializó y verificó en CI; inicialización local sigue bloqueada por protección de .git. Contratos semánticos acordados; ABI/puente y protocolo físico requieren implementación y pruebas posteriores. CPU/stack/underruns en unidad real requieren medición humana antes de aumentar carga. No declarar1.0 sin pruebas físicas y aprobación musical.

## Siguiente acción concreta
Durante el paso visual, los agentes alcanzaron su límite de uso antes de entregar el mailbox ALL_OFF/ACK y el registro de publicación. Sus borradores aislados se conservan para reanudar la revisión. El cierre de la animación incluye sólo los cambios verificados.

Continuar F2 conectando la sesión manual a la entrada de UI y modelar ALL_OFF/ACK y reanudación tras overflow. Para F3, definir operaciones de lectura y publicación del backend que correspondan al modelo validado, comprobar su presupuesto y preparar la transacción USB de muestras. La integración requiere fixtures de escalas personalizadas, compactación de segmentos y medidas en pi32v2. [Música](MUSIC.md) · [sampler](SAMPLER.md) · [aplicación web](COMPANION.md).
