# Una voz desde el teclado del FM‑1

La aplicación DEV enlaza para pi32v2 y su emulador ejecuta el recorrido teclado → sesión → bridge → voz PCM → silencio al soltar. Es una prueba de integración en software del tramo 5. La revisión verificada fue `82ab4e20965308d511aa67ff734ca6a2ea561e4c` sobre `61769f5e2cc66a3c49f6e7f80dc8fb6388d2b1b5` y NACHTFAHRT `5c3d69c4a04421cf4d06390e31eed0bf1271cf92`.

## Recorrido

- El coordinador conectó el teclado y el callback de audio a [la sesión DEV](../../firmware/ss_dev_vertical.c). La UI publica las 16 teclas blancas y un contador de pánico en una palabra alineada de 32 bits. Audio lee la palabra al inicio del callback y controla la cola, la sesión, el anillo y la voz. Se procesan las liberaciones antes de los ataques y los eventos se aplican en su posición dentro del bloque. Pánico o saturación silencian e inhiben las teclas que siguen presionadas hasta que se detecte una nueva pulsación.
- `music_engine` auditó el flujo de teclado y render del upstream, su orden y la pérdida de eventos posible en la cola original, y revisó el adaptador. El banco mapea las teclas blancas en Do mayor con tempo fijo de 120 BPM. Su estado de entrada captura pulsaciones observables entre callbacks. Una pulsación completa entre dos lecturas puede perderse.
- `sample_audio` entregó [la voz y sus pruebas](f5-dev-voice.md) en `a5c7aba1bb27107a8d21490acced2b1fcfc4470b`. Se reutiliza el sampler en punto fijo con un fixture PCM16 sintético propio, afinado a La4. La misma señal se copia a ambos canales con ganancia acotada. El render DEV ocupa todo el bus de audio durante el banco.
- La copia de `amb.c` se genera bajo el directorio de build después de comprobar el blob y las anclas exactas del upstream. Los adaptadores usan los mismos puntos de entrada de teclado, inicialización, pánico y render en pi32v2 y WASM. Se preservaron el gitlink y los archivos del baseline.

## Verificación

| Entorno y comando | Observación |
| --- | --- |
| Ubuntu 24.04, GCC 13.3 y Clang 18.1 con AddressSanitizer y UndefinedBehaviorSanitizer | La voz pasó 5 797 comprobaciones en ambos. El test del adaptador verificó ataque, identidad de nota, apagado, pánico y saturación de cola. Estado del adaptador en host de 8 216 B. [CI 48308888237](https://github.com/MaharBa264/SinteSerrano/actions/runs/48308888237) |
| Emscripten 6.0.13 y Node, `node tests/firmware/dev_wasm.test.mjs <amb.wasm>` | `web_keys` accionó Do4 y Re4. La ventana de cruces por cero estimó 261,27 Hz y 292,85 Hz. La salida estéreo volvió a cero al soltar ambas notas. El test contó 35 actualizaciones de pantalla. [CI 48308888237](https://github.com/MaharBa264/SinteSerrano/actions/runs/48308888237) |
| Toolchain JieLi pi32v2, `python3 tools/firmware_overlay.py --upstream third_party/nachtfahrt --out .overlay/out --vertical` | Pasaron los verificadores upstream, incluidos MMIO, secciones y símbolos. `.ram_text` tiene 1 000 instrucciones sin llamadas y no se enlazó soft-double. La aplicación inerte es idéntica byte a byte a los 429 508 B del baseline. [CI 48308888039](https://github.com/MaharBa264/SinteSerrano/actions/runs/48308888039) |
| Windows, Node 24.19.0, `node --test tests/web/*.test.mjs` | Pasaron las 58 pruebas de la aplicación web existente. |

La aplicación DEV enlazada mide **380 332 B**, con **54 068 de 98 304 B** de `.data+.bss` y **157 328 de 344 064 B** de pool. El enlazador descarta código del sintetizador de referencia que el render de banco deja de usar. El presupuesto de una mezcla futura deberá medirse con esa mezcla enlazada. [Extractos de CI y hashes](evidence/dev-vertical.log). [Comandos de build](../BUILD.md).

## Antes del FM‑1

Quedan por validar ráfagas y ejecución sostenida en emulador, y el acceso alineado a la palabra compartida en el binario pi32v2. Preparar la instrumentación para medir en la unidad tiempo máximo por bloque, stack y underruns. Para la primera instalación manual, revisar las comprobaciones e insumos de regreso a un firmware conocido para la unidad con UC25HQ80, JEDEC `0xB36014` y M-Bootloader 2.4-395e6cc. [Identificación y límites de flash](hardware.md).

El overlay sólo compiló y enlazó la aplicación. El dispositivo físico, el bootloader, las particiones y el procedimiento de rescate quedaron intactos.
