# A09 — diseño y plan del prototipo offline PCM16

Fecha: 2026-12-08. Responsable sample_audio. Base remota develop: `f4f3c0baccd16eed26b7128231c1b44a07837de0`. Rama de entrega: `codex/a09-audio`. Estado: diseño y tests previos preservados, implementación C11 escrita; ejecución C pendiente de CI. No integrado en firmware. Rigen los [contratos compartidos](../contracts/README.md) y [audio](../contracts/audio-storage-editor.md).

## Diseño autorizado y alcance

El coordinador aprobó archivos/API y permitió avanzar la implementación sin esperar CI roja, conservando el paquete previo de tests/stubs para comparar ambos. No hay compilador C local visible; no se afirmará rojo o verde C sin ejecución real. Se conservará el SHA del paquete inicial y la evidencia CI del coordinador.

Fuente PCM16 mono prestada e inmutable, metadata copiada por valor y posiciones en frames fuente uint64. El propietario garantiza datos vivos/alineados y tamaño real suficiente. init/prepare invalidan explícitamente su salida en error. Datos PCM no se copian ni liberan. El acceso normalizado hace a lo sumo dos lecturas; interpolación lineal con clamp del vecino al último frame. No hay loop ni acceso a frames posteriores a la fuente.

Cursor one-shot con índice entero y fracción double separada: no convertir un contador64 completo a float/double. La preparación calcula ratio con tasas y cents; render sólo interpola y avanza, sin pow, heap, IO o locks. En fin natural completa salida con ceros. Campos públicos son API de prototipo offline, no el ABI opaco futuro ss_audio ni estructuras persistidas. Único dueño del cursor y sin acceso concurrente.

Fórmula: `step = Fs_fuente/Fs_salida * 2^((100*(target-root)+target_cents+user_cents-root_cents)/1200)`. Desviación positiva de fuente se resta; objetivo/usuario positivos se suman. Sin tono ignora pitch y usa razón de tasas. root_cents -99..99; target/user cents -1200..1200. Rango del paso de lectura del prototipo [1/64,4], error RANGE fuera sin clamp: decisión explícita de alcance, no capacidad física ni rango aprobado del producto. El limitador no demuestra antialias.

No hay motor de seis capas, note ledger, envelopes, smoothing, loops, granular, almacenamiento, USB, editor o adaptación upstream. Se prueba que seis cursores independientes comparten datos; no que seis voces nuevas entren en presupuesto. No se toca baseline, particiones, bootloader ni hardware. R01–R16 mantienen gates; tampoco se garantiza ausencia de clics/alias o calidad musical.

## Plan de implementación (TDD)

Archivos exclusivos:
- `src/audio/pcm_source.h/.c`: validación de vista, lectura y vecino interpolado.
- `src/audio/sample_cursor.h/.c`: pitch en preparación y cursor sin asignación.
- `tests/audio/test_audio.c`: diez grupos, fixtures sintéticos y oráculo de cruces positivos de salida.
- Este informe: diseño, comandos, estado y límites de evidencia.

1. [x] Escribir primero tests/API y stubs que devuelven error; conservar paquete previo.
2. [ ] Ejecutar rojo C cuando haya compilador (coordinador/CI); distinguir error de infraestructura de fallo esperado.
3. [x] Implementar mínima lectura validada, ratio de preparación y render one-shot.
4. [ ] Ejecutar comando estricto y sanitizers en CI, guardar SHA/entorno/salida; corregir fallos.
5. [ ] Revisar diff de rutas exclusivas y publicar rama propia; coordinador revisa e integra sin tocar main.

Foco de revisión: signo cents/tasas, final e interpolación al último frame, tamaños/overflow, rechazo sin estado parcial, invariancia por tamaño de bloque. Los tests ejercitan estos casos; sustitución de signo, división de tasas o falta de clamp deben producir fallos. Tonos440/880/220 Hz se miden con cruces interpolados en la señal producida, tolerancia0.1 Hz offline para estos fixtures; no es tolerancia física aprobada.

## Comandos y evidencia

Desde la raíz del árbol entregado, en Linux con compilador C11 existente:

~~~sh
mkdir -p build
cc -std=c11 -Wall -Wextra -Werror -pedantic -Isrc/audio src/audio/pcm_source.c src/audio/sample_cursor.c tests/audio/test_audio.c -lm -o build/test_audio
./build/test_audio
cc -std=c11 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer -g -Isrc/audio src/audio/pcm_source.c src/audio/sample_cursor.c tests/audio/test_audio.c -lm -o build/test_audio_san
./build/test_audio_san
~~~

Local Windows/PowerShell: `Get-Command cc,gcc,clang,cl,tcc,node,python -ErrorAction SilentlyContinue | Select-Object Name,Source` encontró sólo Node y Python (salida consultada 2026-12-08). No se instala software, eleva permisos ni usa WSL. Intento local del comando cc del prototipo: exit1, «The term 'cc' is not recognized». Es fallo de infraestructura, no rojo funcional. Los tests C todavía no fueron ejecutados en esta etapa. Paquete tests/API/stubs anterior a implementación: commit52476fc2d5ad2ff889b042bfa63b98683cbd9342 (padre base f4f3c0...); no se reescribió ese historial. El coordinador puede compilar el mismo test en ambos commits para demostrar rojo/verde. Entorno y resultados CI se registrarán tras recibirlos; ninguna cifra de CPU/RAM/stack del dispositivo fue medida.

Fixtures: seno y buffers numéricos originales generados en el propio test, sin muestras privadas o externas. Código original para SinteSerrano, SPDX GPL-3.0-only conforme al proyecto, sin copiar código upstream ni introducir dependencias aparte de libc/libm C11.

## Pendientes y siguiente acción

Tras verificar offline: revisión coordinador y regresión baseline. Futuro independiente: antialias, envelopes/note-off, fuente/codec preparada con límites medidos y loops suaves probados; no activarlos unilateralmente. Fuente física/manifest/transferencia permanecen propuestas y responsabilidad coordinada F3. Integración musical y memoria opaca final requieren acuerdo del coordinador. No declarar A09 completo hasta ejecutar tests C; el primer tramo sólo es prototipo offline.
