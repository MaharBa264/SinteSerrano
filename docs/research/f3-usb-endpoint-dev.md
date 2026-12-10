# Endpoint USB DEV para muestras

El recorrido probado usa el codificador WAV, Web Serial y el emisor SSXF de la app web. En el emulador, el receptor en C reensambla el flujo, negocia capacidades, valida CRC y publica una generación PCM16 en RAM al recibir FINISH.

## Formato y capacidad

- USB CDC-ACM transporta las tramas SSXF v1 directamente. Se conserva el handshake HELLO/CAPS, STATUS, BEGIN, CHUNK, FINISH y CANCEL. Hasta 1 060 B de RX y 60 B de respuesta. El anillo CDC puede ser menor que una trama porque el receptor consume fragmentos.
- PCM16 mono, de 8 a 192 kHz, hasta 4 096 frames por muestra. Equivale a 8 KiB de PCM y unos 93 ms a 44,1 kHz. Dos bancos RAM protegen la última generación completa mientras llega la candidata. El límite se anuncia en CAPS. La reserva de PCM es de 16 KiB.
- Ante desconexión se descartan el parser parcial, la respuesta en vuelo y la candidata. El activo permanece en RAM. Un largo de trama imposible exige reabrir el puerto; se conserva el activo. El timeout de 5 000 ms usa el reloj de la aplicación.

## Prueba en el emulador

Primera ejecución en `a6c056c7ff79230adab7a22595a89e2cab201570`. Node usó `openSerialTransport` y `sendSample` con un puerto simulado sobre el módulo de NACHTFAHRT compilado en Emscripten 6.0.13. Se enviaron 4 096 frames PCM16, con CRC `36595f41`, base MIDI 57, −7 cents y loop 15–4 080. El test comprobó tamaño máximo, CANCEL, un CRC de trama dañado, desconexión con RX parcial y nueva publicación. GCC y Clang con ASan/UBSan pasaron 11 grupos, 12 392 comprobaciones y un estado de 19 464 B en host. [CI del emulador y host](https://github.com/MaharBa264/SinteSerrano/actions/runs/48534978451).

## Enganche de la aplicación FM‑1

El adaptador conserva los descriptores y anillos EP3 del commit `5c3d69c4a04421cf4d06390e31eed0bf1271cf92`. TIMER5 conserva el control del SIE. El bucle principal recibe en tramos de hasta 64 B y publica respuestas de hasta 60 B. Las interrupciones se inhiben durante las copias acotadas de los anillos. SSXF, CRC y RAM se procesan fuera de la sección crítica y del callback de audio. Al perder disponibilidad se descartan los anillos, se pide purgar un paquete EP3 IN pendiente y se reinicia el parser por cambio de época. La app establece DTR al abrir y lo baja al cerrar cuando el puerto ofrece ese control. [Driver upstream](https://github.com/FartyPants/fm1-nachtfahrt/blob/5c3d69c4a04421cf4d06390e31eed0bf1271cf92/firmware/src/usb.c#L747) · [Control de señales Web Serial](https://developer.mozilla.org/en-US/docs/Web/API/SerialPort/setSignals).

Los archivos de plataforma modificados se generan bajo `build/ss_vertical` a partir de blobs fijados. CDC se activa en esa compilación de la aplicación DEV. Los verificadores siguen construyendo el baseline sin CDC.

En el candidato `4b832ce5c719e6846df4a35f692ff595557c9130`, el estado USB de muestras ocupa **19 360 B** en pi32v2. La aplicación DEV enlazada ocupa **390 424 B** y usa **75 940 de 98 304 B** de `.data+.bss`. El pool usa 157 328 de 344 064 B. La imagen inerte conserva los 429 508 B y el hash del baseline. Pasaron los verificadores upstream, incluidas MMIO, secciones y ausencia de soft-double. [CI pi32v2](https://github.com/MaharBa264/SinteSerrano/actions/runs/48536301148). [Extractos y hashes](evidence/usb-endpoint-dev.log).

El mismo candidato volvió a pasar el recorrido WASM y las pruebas C. También pasaron las 81 pruebas web en Windows y Ubuntu con Node 24.19.0. [CI host y WASM](https://github.com/MaharBa264/SinteSerrano/actions/runs/48536301199) · [CI web](https://github.com/MaharBa264/SinteSerrano/actions/runs/48536301354).

La regresión completa ejecutó 24 pruebas del orquestador y `python3 tools/baseline.py all` con resultado `pass`. El árbol de ejecución coincide con el checkout de CI `f956090743c56236a746bc02a637b4996e9ec963`. [CI del baseline](https://github.com/MaharBa264/SinteSerrano/actions/runs/48536301161).

El banco almacena la muestra en RAM y el teclado conserva su voz sintética. La reproducción de la muestra cargada requiere publicar una referencia segura al dueño de audio. Quedan la enumeración y la latencia USB físicas, la purga de un paquete EP3 en vuelo al bajar DTR, la persistencia del sample y las pruebas de stack y cortes de audio. El FM‑1 sigue intacto.
