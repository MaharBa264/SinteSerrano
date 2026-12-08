# Verificación del reloj, las escalas y el sampler PCM

Primer tramo de F2 y F3, 8 de diciembre de 2026. Base `f4f3c0baccd16eed26b7128231c1b44a07837de0`. Integración `8f4e0e6493f2dd713390d12c029d6cd9200248b4`, con los commits de música y audio como padres. La rama de revisión es `codex/f2-core`. El cierre documental conserva el árbol de ejecución probado.

| Prueba | Entorno y resultado |
|---|---|
| Núcleos C11 y prueba conjunta | Ubuntu 24.04, GCC 13.3.0, optimización O2, warnings como errores. Pasaron 1 626 354 comprobaciones musicales y 215 de audio en 10 grupos, además del caso conjunto. [Log](evidence/core-gcc.log). |
| Mismos casos con sanitizers | Ubuntu 24.04, Clang 18.1.3, AddressSanitizer y UndefinedBehaviorSanitizer. Pasó con los mismos recuentos. [Log](evidence/core-clang.log). |
| Pruebas escritas antes de implementar | Los dos drivers compilaron en GCC y devolvieron 1 ante la inicialización pendiente. El flujo de diagnóstico verifica esa salida y el mensaje esperado. [Música](evidence/core-red-music.log), [audio](evidence/core-red-audio.log). |

La [CI del conjunto](https://github.com/MaharBa264/SinteSerrano/actions/runs/48041793655) ejecutó `CC=gcc bash tests/host/run.sh` y `CC=clang bash tests/host/run.sh --sanitize`. La [CI previa a la implementación](https://github.com/MaharBa264/SinteSerrano/actions/runs/48041885948) usó los commits `fe48886a250139fd3b04d1f254a137bc6578f2da` (música) y `52476fc2d5ad2ff889b042bfa63b98683cbd9342` (audio). La [primera ejecución de diagnóstico](https://github.com/MaharBa264/SinteSerrano/actions/runs/48041249260) mostró los fallos esperados de las pruebas y luego falló al buscar sus mensajes porque el runner no disponía de ripgrep. La repetición usa grep y pasó con los mismos stubs.

El caso conjunto prueba el paso de ticks a frames en un compás de seis corcheas. Usa el mismo PCM a 24 kHz en dos líneas reproducidas a 48 kHz, con ancla en el frame 37. Los ataques de 3/4 caen en 37, 24037 y 48037 y producen 8 frames en la raíz. Los de 6/8 caen en 37 y 36037 y producen 4 frames una octava arriba. La prueba comprueba posición, duración y silencio en el resto del bloque. El patrón es sintético y sirve como prueba de composición de las APIs.

En Windows, `cc` no estaba disponible y la comprobación de sintaxis con Bash de Git falló al crear su objeto MSYS con acceso denegado. La CI Linux ejecutó el script real. El orquestador de F1 pasó los 22 casos locales ejecutables y omitió los 2 casos de enlaces simbólicos que ya habían pasado en Linux. `python tools/baseline.py check --config-only` pasó. La verificación remota de esta entrega conserva gitlink y lock de F1.

Los resultados describen ejecución en host. Sigue pendiente portar el código al firmware, medir RAM, stack y tiempo de bloque en pi32v2, integrar la continuidad de fase al cambiar tempo, validar la lectura de proyectos y hacer renders de frases. La interpolación lineal verifica afinación y fin de muestra, con antialias y loops pendientes. [Detalle de música](a08-music.md) y [detalle de audio](a09-audio.md).
