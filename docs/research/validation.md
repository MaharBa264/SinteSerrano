# Verificación del coordinador — F0

Base del producto: ea492ac0f163447bcb17f793b82807378b35afde.
Upstream probado sin cambios funcionales: NACHTFAHRT v1.0.2, 5c3d69c4a04421cf4d06390e31eed0bf1271cf92.
Fecha: 2026-12-07. Los IDs de CI enlazan salida, commit, entorno y artefactos; se conservan logs durables en evidence/.

## Aplicación pi32v2: PASS acotado
[Run 47888276431](https://github.com/MaharBa264/SinteSerrano/actions/runs/47888276431), job 146871224472, commit de sonda 0ae806be272cab015a8162c17fcfe363da0eee90.
[Log completo](evidence/platform-app-success.log). Invocación: generate(), build_app(), check() y mmio_check() del tools/build.py upstream; no se invoca main(), SDK, build_loader(), empaquetado ni instalador.
Resultado: imagen 429508 B; .data+.bss 80052/98304 B; pool 289264/344064 B; checks de RAM/XIP/soft-double/MMIO aprobados.
Entorno: Ubuntu 24.04.5 imagen 20261129.29.1; toolchain 20260730.1 clang 4.0.1.
Archivo oficial verificado SHA256 a1545cddbc451a06bac43eb5cd96d831470c42a97c5c0b1f98879a20fc7647bd.
No es un paquete instalable, no mide CPU/stack ni prueba el dispositivo.

## WASM: PASS de build y smokes Node
[Run 47888761527](https://github.com/MaharBa264/SinteSerrano/actions/runs/47888761527), job 146872932285, commit de sonda 6fcce8006bf5e0eb21384d12c9f71a1956305f13.
[Log completo](evidence/platform-wasm-success.log).
Emsdk 6.0.13, checkout 35659964bc2762fffec0d257997fb61475f765b7.
Comandos: sh web/emu/build.sh; node tests/host/emu_test.mjs build/emu/amb.wasm; sh web/app/build.sh; node tests/host/app_test.mjs build/app/amb.wasm; sha256sum; git diff --exit-code.
- Emu: 458188 B, SHA256 729019241d04b7ac1685ce631f26741e22ac929d9ec339b231bac3bc116b28dd.
- App: 326130 B, SHA256 5177e2d6cdb9a175bc9aafadefd632283ea29536b2e2d36925a12db524367b84.
- Lector fm1-reader opcional ausente: el emulador usa texto vivo sin esa voz. No se declara paridad de lector, USB, flash ni prueba interactiva/auditiva en navegador.

## Paquete upstream: build PASS, sin distribución

[Run 47893074646](https://github.com/MaharBa264/SinteSerrano/actions/runs/47893074646), job 146888231142, commit 316926a19214eed1ed22e58256c7fb11137cd8dc. [Log](evidence/platform-package-success.log). Se leyó LICENSE Apache-2.0 del SDK oficial, commit d179b4484759423312073f5fbb232501aa491047, y coincidieron los hashes de uboot.boot/cfg_tool.bin/eq_cfg_hw.bin fijados por upstream. El objeto de tag anotado es b02c8c9354c077238ccbf764e36eff53782e1c16.

python3 tools/build.py PASS: app 429508 B, loader de referencia ota.bin 6695 B, paquete DEV 609851 B con identidad upstream FM-1_197000000. SHA256: app 22ecdc8398adb324d2d3551cf4b39ea4d535e827c619a468f9a9bc185d073a81; ota.bin fc0f11b78db561354c46ebee5aa756fb77a43879cabc5131d151d019aa1b8e7e; amb.fwsc 44352236e0da1a3467f7fcf645194332bd3d96aae2ce4fbad04ff66dbd566b32. Se compilaron fuentes originales del loader sin modificarlas; no se instalaron ni flashearon. Los binarios quedaron solo dentro del job y no se publicaron como artefacto ni release. El contenedor es mayor que su imagen de app: no confundir su tamaño con espacio libre de flash.

## Suite host final: PASS, 32 escenarios

[Run 47892734273](https://github.com/MaharBa264/SinteSerrano/actions/runs/47892734273), job 146887031232, commit 22e1b8ae980370c5f3f4e747ae2e7b305b74bba2. [Log completo](evidence/platform-host-success.log). La suite original terminó con all tests passed, incluidos los 32 escenarios y orphans (45 s de ejecución real en esta corrida). El árbol fuente no cambió; CC anticipó headers sin desactivar FORTIFY y el control nm confirmó que no hay read definido por el ejecutable.

El skip update-path de esta corrida se cubrió después en [47893877151](https://github.com/MaharBa264/SinteSerrano/actions/runs/47893877151): ota test passed, loader test passed e install tests passed. [Log completo](evidence/platform-update-success.log). Los hashes app/loader/paquete coinciden con el build anterior. No se usaron paquetes stock V15/V16: sus pins/retorno siguen pendientes. WASM se cubrió en su job separado.

F0 dispone de baseline software verificado. F1 sigue abierto por comando/lock hermético, inicialización operativa y contratos; ningún requisito de producto se da por aceptado solo por estas pruebas.

## Primera suite host: timeout preservado
[Run 47885992698](https://github.com/MaharBa264/SinteSerrano/actions/runs/47885992698), job 146863106648, commit e20853bce67d6e84c91f00f830fddaef03d21890.
[Log completo](evidence/platform-host-timeout.log).
Comando original: bash tests/run_tests.sh. El límite de job de 20 min canceló la operación.
- PASS: fastmath, encoder, uac, trs, amb, golden, seq, storage, flash-wait, ota-identity, rescue, host-build.
- PASS: escenarios blackkeys, choir, chords, crash, ddshift, effects, first, fmvoices, foreign, forget, homesel, layout, leadkeys, leadrelease, leadtheme, mainscreen, masters, midilead, motion, movedot, nudge, octsel (22).
- Sin resultado: orphans; no llegaron a ejecutarse pages, pattern, perform, pieces, pluck, reader, ring, s2oct, scale.
- SKIP: update-path por ausencia de amb.fwsc; web dentro de esta corrida por ausencia de emcc (cubierto después por la sonda WASM separada).
- La corrida duplicada push 47885930421 también canceló; no se contabiliza como una segunda cobertura.

Orphans ejecuta 184 renders para 91 controles y dos resets: 6890 bloques por render, 324546560 frames (~122,66 min de audio simulado), según host/amb_host.c y VIEW_KNOB. El timeout no demuestra por sí solo un bloqueo del motor ni autoriza aumentar el límite sin diagnóstico. Se abrió sonda aislada de CPU/procesos, sin alterar fuentes.
Esta primera corrida no aprobó la suite; la posterior corrida final sí la completó con la adaptación de entorno descrita a continuación.

### Causa del timeout confirmada y corrección de entorno en verificación

Las sondas aisladas [47890583112](https://github.com/MaharBa264/SinteSerrano/actions/runs/47890583112) y [47892184167](https://github.com/MaharBa264/SinteSerrano/actions/runs/47892184167) reprodujeron el bloqueo del arnés. El hijo terminó con exit 0 y el padre siguió al 99,9% CPU. El render directo de los 6890 bloques terminó en 0,24–0,29 s con hash cd8c6102.

El binario confirmó _FORTIFY_SOURCE=3 y un símbolo read propio (nm: 000000000001ac80 T read); objdump muestra jmp hacia read desde su propio cuerpo. El macro global __attribute__(x) de host/amb_host.c elimina atributos del wrapper inline de glibc al incluir unistd.h bajo C99. No fue un fallo de DSP ni un hijo que murió antes de escribir.

La suite original pasó con CC='cc -include unistd.h -include sys/wait.h': los headers se procesan antes del macro. Conserva FORTIFY y el árbol fuente intacto. La sonda comprobó además que el ejecutable no define read. El resultado final y su alcance se registran arriba.

Logs durables: [procesos](evidence/platform-orphans-timeout.log), [render directo](evidence/platform-orphans-direct.log), [macros y desensamblado](evidence/platform-orphans-fortify.log). Una hipótesis inicial sobre cierre de pipe fue descartada al releer la fuente: sí cierra el descriptor.

## Helpers y documentación: PASS acotado
El coordinador repitió:
- node docs/research/evidence/audio-codec-smoke.mjs .audit/efcodec.mjs
- python docs/research/evidence/audio-sampleio-smoke.py .audit/sampleio.py
- & .\docs\research\evidence\music-verify.ps1
- node --check docs/research/evidence/audio-codec-smoke.mjs
- JSON parse de los cinco manifiestos/extractos y git diff --check.

Fuentes temporales ignoradas de los helpers: blobs d5a62da373f475054a56b26f0804436f74e89261 y f0fd80094b19c8febe357cca29b4933fcedb6522; no se incorporan al producto.
Resultados de audio iguales a [audio-validation.md](evidence/audio-validation.md): CRC/WAV/IMA PASS; YIN 440 -> 440.085035 Hz, rechazo oversize. Esto no prueba afinación del motor C ni hardware.

## Incidencias y límites de la infraestructura
La primera sonda app no encontró clang porque pi32v2/bin/clang es un enlace simbólico y find -type f lo excluía. Una sonda diagnóstica tuvo un error propio de quoting Python, corregido. La inspección del tar probó el enlace ../../common/bin/clang; find -L resolvió la localización. Se corrigió además el salto de línea literal de la entrada SHA256 antes del run aprobado. Fallos preservados en historial codex/f0-platform y runs 47886804872, 47887431828, 47887801490, 47888129488; ninguno se presenta como build aprobado.
Orquestación documental: un intento de actualizar un objeto de textos omitió platform.md en ese objeto y falló antes de escribir; se aplicó después el diff explícito.

Las acciones fijadas checkout v4.2.2/upload-artifact v4.6.2 emiten deprecación de Node20 forzado a Node24. No afectó estas sondas; actualizar versión con verificación en el siguiente bloque de CI.
Runner Ubuntu es móvil; versión real registrada. Pillow se fija en 12.0.0, y sonda WASM conserva pip report con hashes; falta lock completo para distribución.
Artefactos CI caducan a 14 días; los logs esenciales se conservan en Git. No se subió firmware ni audio privado.
