# F3 — voz PCM prestada, loop solapado y envolvente

Fecha: 2026-12-08. Base develop `5c4059a55482e1fefc13a8386c9f697e51cf6dc0`. Rama `codex/f3-voice`. Diseño aprobado por coordinador antes de implementar. Rigen [contratos compartidos](../contracts/README.md), [audio](../contracts/audio-storage-editor.md) y [SAMPLER](../SAMPLER.md). Código original GPL-3.0-only; fixtures numéricos/senos generados en tests.

## Alcance y diseño acordado

Rutas nuevas: `src/audio/sample_voice.h/.c`, `tests/audio/test_voice.c`, este documento. Dependencias PCM/source/cursor de A09 sin cambios. Copia aislada en `.local/f3-voice`; no se modifica checkout ajeno, upstream, bridge, firmware, HAL, flash, USB o editor. Sigue siendo prototipo host C11; R01–R16 no aceptados por esta entrega.

Fuente PCM16 mono prestada e inmutable con metadata copiada. Reusar ss_sample_cursor_prepare calcula el paso [1/64,4] y afinación target+user-root cents/tasas. El render no llama pow, asigna memoria, bloquea, escribe flash ni realiza IO. Uno solo modifica la voz; objetos/buffers/config no se solapan. No hay cambio dinámico de pitch/config.

Loop fuente [S,E), longitud L>=2, X=crossfade_frames<=L/2. Sin loop exige campos cero. Primera pasada empieza en0 y reproduce introducción; en [E-X,E) mezcla linealmente cola y cabeza[S,S+X) con peso `(position-(E-X))/X`. Al cruzar E retorna S+X conservando overshoot y fracción. El periodo estable pasa de L a L-X: los X frames de cabeza ya consumidos no se repiten. Crossfade no es time-stretch ni preservación general de tono/fase. Un loop mínimo L2/X1 puede volverse una señal constante de periodo1. X0 se admite para comparar el loop duro y usa interpolación hacia S en el último frame; X>0 clampa el vecino de la cola dentro del loop para no leer fuera de E.

Avance sin sumar al índice64 antes de comprobar el final: comparar salto entero con distancia hasta E; al cruzar, overshoot módulo (L-X), sumar a S+X y conservar fracción. Resuelve paso>1 y varios cruces con trabajo O(1), no while proporcional a cantidad de vueltas. Interpolación a lo sumo2 lecturas por rama y4 por frame en crossfade. Coste/stack/CPU físicos no medidos. No se convierte todo el índice64 a double; sólo diferencias acotadas por X.

Ataque A en frames de salida: A0 da ganancia1 al primer frame; A>0 da1/A,2/A,...,1 en los primeros A frames. Estado conserva última ganancia emitida, inicialmente0. note_off aplicado antes del frame debido congela esa ganancia g y release R produce g*(1-1/R),...,0 durante R frames; R0 o note_off antes de emitir audio terminan inmediatamente. Un OFF repetido no reinicia release. Release funciona durante ataque y sigue recorriendo el loop hasta apagarse. rendered cuenta frames activos, incluido el último frame de release con cero; al terminar, el resto del bloque y llamadas posteriores son silencio exacto. Final natural one-shot puede preceder a release y no aplica fade automático; aún puede producir clic. No se promete ausencia general de clics/alias, ni loudness constante: crossfade lineal puede cancelar material desfasado.

## Plan/test primero

1. [x] Crear API, diez grupos de tests y stubs seguros antes de producción; conservar commit previo.
2. [ ] Ejecutar rojo real contra stubs en CI; localmente no hay cc visible y coordinador autorizó continuar sin esperar.
3. [x] Implementar validación, crossfade/avance y ataque/release; no tocar A09.
4. [ ] Ejecutar modo estricto y ASan/UBSan; registrar SHA, entorno, stdout/stderr y fallos.
5. [ ] Revisar diff y publicar rama; coordinador integra sólo tras comprobar.

Oráculos: ganancias literales y silencio exacto para ataque/release; wrap manual con step3.5, S2/E10/X2; extremos de contador UINT32_MAX; loop parcial con centinela fuera de E; rampa64 de extremos opuestos comparando salto observado hard vs X16 y periodo48; seno de periodo50 a22000Hz, crossfade50 con fase coincidente, salida440/880/220Hz con tolerancia0.1Hz sólo para estos fixtures; igualdad exacta de bloques partidos y OFF en el mismo frame. La rampa no establece un límite general anticlic ni sustituye escucha. El seno evita atribuir al crossfade preservación de tono en material arbitrario.

## Comandos y evidencia

Desde la raíz del paquete, Linux con compilador existente:

~~~sh
mkdir -p build
cc -std=c11 -Wall -Wextra -Werror -pedantic -Isrc/audio src/audio/pcm_source.c src/audio/sample_cursor.c src/audio/sample_voice.c tests/audio/test_voice.c -lm -o build/test_voice
./build/test_voice
cc -std=c11 -Wall -Wextra -Werror -pedantic -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all -Isrc/audio src/audio/pcm_source.c src/audio/sample_cursor.c src/audio/sample_voice.c tests/audio/test_voice.c -lm -o build/test_voice_san
./build/test_voice_san
~~~

Local Windows/PowerShell: consulta Get-Command cc,gcc,clang no encuentra compilador en PATH (exit1). Sin instalación, elevación, WSL ni ejecución C local. Es infraestructura, no un test rojo/verde. Tests/implementación y resultados reales se identifican por SHA al publicarlos; no inventar SHA autorreferente. Tests/API/stubs previos preservados en commit7ea8e9f20d2cb8228663dffc1cb2a428dd169404. Implementación posterior escrita; C pendiente de CI. Intento local del comando estricto: exit1, cc no reconocido; es infraestructura, no rojo funcional.

Siguiente acción: entregar commit de pruebas previas y candidato al coordinador para CI/revisión. Antes de firmware: regresiones integradas, medición real de CPU/stack/underruns, afinación/antialias y escucha humana; importación/storage y protocolo físico siguen tareas separadas.
