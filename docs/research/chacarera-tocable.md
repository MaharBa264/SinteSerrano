# Primera chacarera tocable · 11 de diciembre de 2026

## Qué se puede tocar

El motor genera el acompañamiento en tiempo real. El parche del bombo acentúa dos pulsos en el primer compás y tres en el segundo. El aro ocupa subdivisiones débiles. Seis cuerdas de guía de ondas (Karplus–Strong) entran escalonadas para los rasgueos descendentes y ascendentes. Hay apagados y chasquidos. La semilla gobierna intensidad, golpes débiles, omisiones de rasgueo y excitación de las cuerdas. La forma de 16 compases y la armonía de esta primera escena permanecen fijas: Am–G–F–E, Am–F–G–E, dos compases por acorde. La melodía está a cargo del intérprete.

En el artefacto `chacarera-emulador` de Actions, extraer el ZIP y ejecutar `python -m http.server 8000 --bind 127.0.0.1` en el directorio que contiene index.html y amb.wasm. Abrir http://127.0.0.1:8000 y pulsar **Tocar**. Las letras A S D F G H J tocan Do–Si. Se puede elegir una semilla, generar otra, ajustar entre 60 y 180 negras/min, o silenciar bombo y guitarra por separado. Una semilla nueva reinicia el acompañamiento. Un cambio de máscara conserva la fase del acompañamiento y la nota sostenida.

## Toma de escucha y reproducción

El artefacto `chacarera-serrana` contiene el WAV del mezclador C del firmware DEV. La toma usa la semilla 20903, 120 negras/min, acompañamiento solo al inicio, digitación programada desde 0:06 y cierre instrumental desde 1:54. La digitación reproduce gestos de teclado exclusivamente para esta escucha. El emulador permite tocar una melodía propia.

En Windows, MSVC 14.44 x64 compiló las unidades con /std:c11 /O2. Se ejecutó `chaca.exe chacarera-serrana.wav`. Salida: 5 292 000 frames, pico de bus 1 613 869 sobre 8 300 000. La cabecera se releyó con wave de Python: 120,000 s, 44 100 Hz, dos canales, PCM16. SHA-256 del WAV local: fd6cd5ed83f62ecf0e559982a69b74315402c2c2979c812d793b965e5174780b. La receta Linux completa con GCC y la generación del emulador están en [.github/workflows/dev-vertical.yml](../../.github/workflows/dev-vertical.yml).

## Verificación

En c64bb2a el runner Node cargó el WASM compilado con Emscripten y ejercitó UI y audio. Comparó 1 412 096 frames por semilla; con la misma semilla el PCM coincidió muestra por muestra y con otra cambiaron 2 823 334 muestras estéreo individuales. Las dos partes aisladas dieron señal y su suma reprodujo la mezcla dentro de la tolerancia del test. Sostener una tecla mientras se activaba y silenciaba el acompañamiento conservó el lead; al soltarla la señal llegó a cero. Pasaron los tests host GCC y Clang ASan/UBSan. [Pruebas y artefactos](https://github.com/MaharBa264/SinteSerrano/actions/runs/48892017666). El overlay de aplicación enlazó en pi32v2. [Enlace y verificadores](https://github.com/MaharBa264/SinteSerrano/actions/runs/48892017546).

El cambio 4330435 verifica además las siete alturas de la interfaz contra el mapeo físico del emulador. [Ejecución sobre el teclado final](https://github.com/MaharBa264/SinteSerrano/actions/runs/48892444010).

## Próxima aceptación

Escuchar si se distingue el cruce entre dos y tres pulsos, si el apagado de las cuerdas resulta natural y si el lead deja oír los acentos del bombo. El banco físico sigue pendiente de medir tiempo máximo de bloque, stack y underruns con el acompañamiento activo. Esta entrega se probó en software y no escribió en el FM-1.
