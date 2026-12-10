# Aplicación web para SinteSerrano

La aplicación acompaña al FM‑1. Las notas se reproducen en el instrumento. Los archivos y los datos se manejan localmente en el navegador. La app no requiere una cuenta ni un servidor para procesar archivos.

## Abrir el prototipo

Desde la raíz del repositorio:

```sh
python -m http.server 8765 --bind 127.0.0.1 --directory web/editor
```

Abrí [la aplicación en localhost](http://127.0.0.1:8765/). Para servirla en otro equipo, usá HTTPS en el navegador compatible con Web MIDI. El teclado usa un puerto MIDI que elijas manualmente. Para comprobar el equipo, conectalo por USB, habilitá MIDI y seleccioná su salida y el canal configurado en el instrumento. Si usás BLE MIDI, emparejá el equipo en el sistema y verificá si el navegador lo muestra como puerto. [Web MIDI API](https://developer.mozilla.org/en-US/docs/Web/API/Web_MIDI_API).

En **Pañuelo serrano**, elegí 3/4, 6/8 o 2/4 y pulsá **Animar**. La caja y el pañuelo siguen el pulso de la vista previa, que funciona con el FM‑1 desconectado. [Animación y validación](research/panuelo-serrano.md).

| Función | Estado |
|---|---|
| Tocar desde mouse, pantalla o teclado de la computadora | Web MIDI con Note On/Off. Cambiar de salida o canal suelta las notas activas. La pérdida física de la conexión necesita además una política de apagado del firmware. |
| Preparar samples | Abre WAV PCM16 mono o estéreo, genera PCM16 mono, permite recortar por segundos (con **Restaurar**), indicar la desviación de altura en cents y descargar el WAV. La tasa se conserva. **Conectar USB** abre un puerto Web Serial y envía la muestra como tramas SSXF con progreso y cancelación. Falta el endpoint del firmware y la prueba física. [Edición](research/web-edit.md) · [Transporte USB](research/f3-usb-serial.md). |
| Exportar composiciones | Abre una composición local SinteSerrano o el ejemplo y descarga JSON o MIDI estándar. Leer una composición guardada en el FM‑1 requiere un endpoint de firmware. La primera versión del formato portable cubre notas, tempos, métricas y rango de loop. |
| Bluetooth | El fabricante anuncia BLE MIDI. El prototipo usa el puerto que el sistema expone. Faltan pruebas con el FM‑1 físico, una compilación SinteSerrano con BLE y una matriz por plataforma. [Ficha M‑VAVE](https://www.cuvave.com/product?id=fm-1) · [Especificación BLE MIDI](https://midi.org/midi-over-bluetooth-low-energy-ble-midi). |

## Protocolo del firmware por definir

Se prioriza USB para archivos y BLE MIDI para interpretación. Las funciones de archivo se habilitarán al negociar versión, capacidades y límites específicos del dispositivo. El flujo de performance usa sólo notas MIDI comunes y no solicita acceso SysEx.

- **Muestras.** El firmware valida formato y presupuesto antes de reservar el candidato. Recibe bloques acotados con ACK, verificación y cancelación. El sample anterior sigue disponible hasta verificar y publicar el nuevo. Se miden latencia de audio y comportamiento ante desconexión antes de habilitarlo.
- **Composiciones.** La lectura requiere enumerar composiciones y pedir un snapshot consistente, con versión, longitud y checksum. La app permite descargar la parte musical en JSON o MIDI a partir de ese snapshot. Los marcadores de loop MIDI son informativos. Luego se definirá un respaldo de proyecto con semillas, parámetros y referencias de muestras para reabrir una escena con fidelidad. Los datos de flash y el ABI C permanecen internos.
- **BLE MIDI.** Se prueba conexión como periférico, canal, ataque/apagado, pérdida del enlace, reemparejado y coste de memoria y audio. Bluetooth MIDI transporta eventos, sin retorno del sonido del instrumento. Web Bluetooth directo se evalúa si el sistema no expone un puerto compatible. La transferencia de archivos por radio necesita su propia evaluación de consistencia y rendimiento.

## Referencias y evidencia

En la revisión fijada de NACHTFAHRT, `usb.c` expone USB MIDI, `ui.c` aplica las notas al lead y `project.c` carga y guarda proyectos localmente. El bucle del firmware pasa los SysEx restantes al servicio de actualización. El código revisado no aporta un endpoint de composición o samples para esta app. La ficha de M‑VAVE confirma la capacidad del hardware de referencia. El proyecto oficial FM1 Open documenta un workbench para proyectos y samples y soporte BLE en ese firmware. Los protocolos se evalúan por firmware. [USB](https://github.com/FartyPants/fm1-nachtfahrt/blob/5c3d69c4a04421cf4d06390e31eed0bf1271cf92/firmware/src/usb.c) · [Notas MIDI](https://github.com/FartyPants/fm1-nachtfahrt/blob/5c3d69c4a04421cf4d06390e31eed0bf1271cf92/firmware/src/app/ui.c#L1218) · [Bucle](https://github.com/FartyPants/fm1-nachtfahrt/blob/5c3d69c4a04421cf4d06390e31eed0bf1271cf92/firmware/src/app/main_fm1.c) · [Proyectos](https://github.com/FartyPants/fm1-nachtfahrt/blob/5c3d69c4a04421cf4d06390e31eed0bf1271cf92/firmware/src/app/project.c) · [FM1 Open](https://github.com/m-vave/fm1_open).

```sh
node --test tests/web/*.test.mjs
```

En Node 24.19.0 pasaron 76 pruebas en Windows y Ubuntu 24.04, sin omisiones (42 de la interfaz con DOM reducido y puerto MIDI simulado, más módulos de WAV, composición, edición `web/editor/edit.mjs` y SysEx web). Cubre carga y descarga de WAV, JSON y MIDI, recorte/loop/cents, soltar notas y reconexión. Antes de corregir la reconexión, reproducimos que soltar una tecla antes del aviso de desconexión dejaba el puerto seleccionado. La regresión ahora exige volver a elegirlo. El sandbox de Windows denegó la conexión al servidor local, por lo que queda pendiente probar la página en navegador y el FM‑1 físico por USB y BLE. También queda pendiente descargar una composición creada en el equipo. [CI](https://github.com/MaharBa264/SinteSerrano/actions/runs/48164269156) · [Log](research/evidence/companion-web.log) · [Contrato de audio y almacenamiento](contracts/audio-storage-editor.md).

El módulo WAV y el módulo de composición tienen informes de alcance y pruebas propios. [WAV](research/web-wave.md) · [JSON y MIDI](research/web-composition.md).
