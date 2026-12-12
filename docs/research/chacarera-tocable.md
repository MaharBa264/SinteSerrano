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
## Ajuste de mezcla del 11 de diciembre

La pista de bombo (parche y aro) sube 1,94 dB, la guitarra baja 1,16 dB y el lead baja 2,50 dB dentro de la escena. Las ganancias son constantes para que el rasgueo y la nota sostenida conserven su envolvente. La semilla, el tempo y la ubicación de los ataques coinciden entre las dos versiones.

Se comparó el mezclador de 76fcb975 con c6bbe9f3 en emuladores WASM compilados con la misma cadena. El ensayo mantiene una digitación de teclado sobre ocho pares de compases por semilla. Compara la energía de la pista de bombo en los primeros 75 ms de los apoyos con la energía de guitarra y lead en la misma ventana. La suma de ambas señales se coteja contra la mezcla real. En la tabla, los valores están en dB relativos a guitarra más lead.

| Semilla | Dos apoyos, anterior → ajustado | Tres apoyos, anterior → ajustado | Pico ajustado (escala 0–1) |
|---|---:|---:|---:|
| 20903 | −6,05 → −1,63 | −6,45 → −2,03 | 0,181 |
| 314159 | −5,96 → −1,54 | −6,39 → −1,97 | 0,183 |
| 271828 | −5,98 → −1,56 | −6,40 → −1,98 | 0,178 |

La mejora de unos 4,4 dB se repite en ambos compases y en las tres semillas. El pico absoluto de la mezcla disminuyó en las tres. El test exige más de 3 dB de mejora por semilla y compás cuando recibe el WASM anterior. Pasaron las regresiones host GCC y Clang con sanitizadores, y el enlace pi32v2. [Log comparativo y regresiones](https://github.com/MaharBa264/SinteSerrano/actions/runs/48916612477) · [Enlace de aplicación](https://github.com/MaharBa264/SinteSerrano/actions/runs/48916610192).

**Guía del WAV A/B.** Cuatro pares sobre la interpretación original (semilla 20903, 120 negras/min). Los pares comienzan en 0:00, 0:30, 1:00 y 1:30. En cada uno, los primeros 15 s son la mezcla anterior y los siguientes 15 s repiten la misma frase con el ajuste. La primera pareja incluye la entrada del lead seis segundos después de cada arranque. La segunda permite comparar los apoyos con el lead presente desde el comienzo. Sólo se aplican fundidos de borde idénticos de 5 ms. El nivel de reproducción es común y conserva las diferencias reales de ganancia.

**Reproducción.** Generar anterior.wav y ajustado.wav con el render chaca_wav de cada revisión (misma receta GCC del workflow) y ejecutar `python tests/firmware/chaca_compare.py anterior.wav ajustado.wav comparacion.wav`. En Windows se usó MSVC 14.44 x64 /O2; el nuevo render dio pico de bus 1 522 997 frente a 1 613 869 en el anterior. El WAV comparativo tiene 5 292 000 frames a 44 100 Hz, PCM16 estéreo, SHA-256 a3623d0e3ee46952b2bba459d5338452a4e91976889ce275d506b2a16c325402. Se verificó cada fragmento contra su toma de origen, excluyendo los bordes. Pendientes la preferencia de escucha humana y la medición física de margen de audio.
