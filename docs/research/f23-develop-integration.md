# Integración de música, samples y editor en develop

Fecha: 2026-12-10. Se reunieron `develop` (`17a738a2ec69149a4ad329cd192e467dd0cffe71`) y `ss/f23-continue` (`178c104c728b2a00b468ce74acc7687dfed5a752`) con ambos padres en el commit de integración. La resolución de STATUS y ROADMAP conserva el estado del banco DEV y los avances de la otra rama. [PR #9](https://github.com/MaharBa264/SinteSerrano/pull/9).

## Qué se incorporó

- **Música.** Perfil v3 con humanización de velocity, variación de frase semillada y voz principal en los renders de escena. `0963738` conserva la procedencia del especialista. El runner compila la escena con `SS_SCENE_LEAD` para probar pregunta, respuesta, variación y apagados.
- **Audio y transferencia.** El adaptador convierte el manifest v2 de un activo en pitch, loop y configuración de voz. Se incorporó el empaquetado SysEx 7-en-8 de tramas SSXF con los mismos vectores en C y JavaScript. `7271466` conserva la entrega del especialista. El runner GCC y Clang ejecuta ambas suites C y la guardia de precisión simple incluye el adaptador.
- **App web.** Web Serial con transporte SSXF, recorte, restauración, afinación en cents y Pañuelo serrano con compás 2/4. Las regresiones cubren el bloqueo de la edición y la captura de PCM y metadatos durante el envío, el cierre idempotente del puerto, la reapertura, el fallo al preparar el transporte y los mensajes de error al reconectar.
- **Firmware.** La sonda pi32v2 compila los módulos propios. El overlay retiene puntos de entrada de variación, activo y SysEx para probar su enlace. El banco DEV continúa verificando el teclado y una voz con las fuentes conjuntas en host y WASM.

## Pruebas conjuntas

Los jobs de PR usaron el checkout `d2d8ff7566b556130514bf6b77fbc8c79a9f5138`, cuyo árbol coincide con el candidato `b76d0f40950f2242642fd645ec0c4b08cf8ecb6a`. La publicación documental conserva ese código. [Extractos y comandos](evidence/f23-develop-integration.log).

| Área | Resultado |
| --- | --- |
| Música | GCC y Clang con ASan/UBSan pasaron 1 551 155 comprobaciones de perfiles y 292 386 de frase por compilador. La escena con voz principal corrió 60 minutos por perfil con GCC y 5 con sanitizadores, sin notas huérfanas. [CI host](https://github.com/MaharBa264/SinteSerrano/actions/runs/48530770575) |
| Audio y transporte | En ambos compiladores pasaron 125 066 comprobaciones de audio, 18 528 de voz, 1 702 de almacén, 173 de asset, 845 de SSXF y 56 354 de SysEx. La guardia aprobó cuatro objetos. [CI host](https://github.com/MaharBa264/SinteSerrano/actions/runs/48530770575) |
| Aplicación web | 81 pruebas en Windows y CI Ubuntu con Node 24.19.0, sin fallos ni omisiones. Cinco regresiones fallaron al ejecutar las pruebas nuevas contra la app y el transporte de `178c104` y pasaron con el cambio. [CI web](https://github.com/MaharBa264/SinteSerrano/actions/runs/48530770574) |
| Firmware | Sonda pi32v2 y overlay aprobados. Imagen inerte idéntica al baseline, enlace retenido de 19 símbolos en 453 904 B y aplicación DEV de 380 332 B. [Sonda](https://github.com/MaharBa264/SinteSerrano/actions/runs/48530770566) · [Overlay y V15](https://github.com/MaharBa264/SinteSerrano/actions/runs/48530770576) |
| Banco DEV | Voz y recorrido probados en GCC y Clang con sanitizadores. En WASM pasaron una hora simulada, 4 043 ráfagas y 127 reataques tras pánico. [CI DEV](https://github.com/MaharBa264/SinteSerrano/actions/runs/48530770595) |
| Baseline completo | 24 pruebas del orquestador y `python3 tools/baseline.py all` con resultado `pass`. [CI del baseline](https://github.com/MaharBa264/SinteSerrano/actions/runs/48530770565) |

## Alcance físico

El USB Serial web y el codec tienen pruebas de software. El endpoint de transferencia del firmware, la lectura de composiciones desde el equipo, BLE, el backend físico de flash y las mediciones de CPU, stack y cortes siguen pendientes. El FM‑1, las particiones y el bootloader quedaron intactos. [Matriz de aceptación](f2-f3-acceptance.md). [Banco DEV y recuperación](f5-dev-stability.md).
