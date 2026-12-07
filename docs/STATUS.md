# Estado — 2026-12-07

## Resultado
**Fase 0 concluida. Fase 1 iniciada; gate F1 aún abierto.**
Candidato elegido y fijado: NACHTFAHRT v1.0.2, 5c3d69c4a04421cf4d06390e31eed0bf1271cf92. Auditorías comparan AISLING, ECHOFIELD y Felucca por código, arquitectura, recursos, licencias y brechas; no se fusionaron motores ni se implementó firmware propio.
[ADR-0001](decisions/0001-base-y-limites-de-reutilizacion.md), [auditorías](research/README.md), [baseline F1](BASELINE.md), [validación](research/validation.md).

## Equipo y entorno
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
| A06 baseline/build/tests | software verificado; inmovilización F1 preparada | codex/f0-platform, hasta5bf3ab7f4c94be2cad3c16de167b4d5a40111ba8; BASELINE.md |
| A07 contratos y extracción | pendiente; mantiene gate F1 abierto | mapa de rutas y próximos contratos en BASELINE.md |

Coordinación: primer commit e20853bce67d6e84c91f00f830fddaef03d21890; consolidación 47b0645047d06b79e63b5883db32a67772acf07b en codex/f0-coordination / develop. Verificados 48 cambios sin borrados, gitlink exacto, 14 blobs de especialistas y 21 documentos sin enlaces locales rotos. [PR borrador #1](https://github.com/MaharBa264/SinteSerrano/pull/1). El cierre documental posterior conserva fuentes/workflows; SHA final en esas refs, sin commit local ni SHA autorreferente inventado.

## Decisiones y riesgos pendientes
Preservar seis capas (incluida percusión), teclado estable y memoria. Ambos motores musicales auditados siguen en transporte global4/4. Los packs AISLING no son samples. ECHOFIELD/Felucca no conservan la muestra previa en su reemplazo: diseñar transacción propia. No trasladar mapas o buffers entre motores completos.
Se excluyen arte/grabaciones de permiso ambiguo de la identidad de producto. Código derivado conserva GPL-3.0-only y avisos aplicables (LICENSE y THIRD_PARTY_NOTICES.md). No hay escenas originales aprobadas ni R01–R16 aceptados para SinteSerrano.
Falta lock hermético de dependencias, inicialización local del submódulo y contratos; CPU/stack/underruns en unidad real requieren medición humana antes de aumentar carga. No declarar1.0 sin pruebas físicas y aprobación musical.

## Siguiente acción concreta
Reanudar por A07: leer BASELINE.md y ADR-0001; consultar heads remotos y preservar cambios locales. Verificar el gitlink exacto; preparar el comando único de baseline que consuma upstreams.lock.json y cerrar dependencias. Acordar interfaces y rutas entre coordinador/music_engine/sample_audio, extraer lo mínimo sin alterar comportamiento y verificar todas las sondas. Solo al cerrar F1 iniciar A08 reloj/escala/perfiles y A09 sampler offline, en archivos separados.
