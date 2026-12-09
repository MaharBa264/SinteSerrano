# F5 — helper de voz mono para el primer recorrido DEV

Fecha: 2026-12-09. Base exacta `61769f5e2cc66a3c49f6e7f80dc8fb6388d2b1b5`; rama `codex/f5-dev-voice`. Área aislada `.local/f5-dev-voice`. Propiedad exclusiva `firmware/ss_dev_voice.h/.c`, `tests/firmware/test_dev_voice.c` y este informe. Diseño/API/escala aprobados por coordinador. El checkout coord se consulta sólo en lectura, sin modificar sus interfaces, CI, HAL, flash, loader o upstream.

## Contrato DEV y límites

Único dueño ejecuta init/event/render/all_off. Init tasa8000..192000, epoch inicial1. El integrador divide el bloque antes del frame exacto del evento y entrega eventos ya ordenados del bridge; el helper no traduce ticks ni reordena timestamps. Un solo lead(layer4); otras capas IGNORED. No demuestra las seis capas R03, no es un mezclador final.

ON activo duplicado por identidad es idempotente. Nueva nota manual roba la anterior (última gana); nueva AUTO sólo roba AUTO, nunca MANUAL ni su release. STOLEN informa last_stolen_note_id/epoch/layer para el ledger dueño del bridge; BUSY/rechazo debe registrarse como voz física no admitida. OFF busca sólo(epoch,note_id,layer); pitch/origin/velocity/cents no intervienen. OFF viejo, desconocido o duplicado no apaga otra nota igual. No deduplica todo el historial: el bridge conserva unicidad/admisión de eventos. Robo mono corta la voz anterior y puede producir clic: límite DEV explícito, no calidad musical aprobada.

Se reutiliza sample_voice actual: fase Q32.32, float simple y preparación sin libm ni runtime de división64. Fixture original de128 PCM16 (dos ciclos idénticos de64), raíz69, Fs_fuente28160 =>440Hz. Tabla generada offline con redondeo de16384*sin(2*pi*i/64), repetida exactamente para fase coincidente. Loop[0,128), crossfade64, periodo64. Ataque ceil(Fs/200)≈5ms; release ceil(3*Fs/100)≈30ms, en frames salida. Ambos usan operaciones32, con0 tras fin. No importa samples privados ni agrega codecs.

El coordinador confirmó bus upstream int32 estéreo interleaved normalizado a magnitud8300000 (amb.c6295–6296). Este helper REEMPLAZA el bus demo, nunca suma. gain_q12 uint32 se limita a4096 antes de conversión. Escala de salida±2075000 (25%del bus); fixture de amplitud0.5 y velocity127 produce hasta1037500 (12.5%). Se valida rango de muestra antes de convertir float→int32 y se limita la salida. gain0 sigue avanzando fase/release. No se afirma nivel acústico ni headroom de mezclas posteriores.

Render admite0..4096 frames; chunks internos64 floats, reserva fija local sin heap. Buffer estéreo debe tener2*frames int32 válidos y no solaparse con el estado. El código propio usa sólo enteros y float simple, helpers de memoria acotados de platform/ss_mem.h, sin libc/libm ni precisión doble. No hay almacenamiento ni referencias dinámicas. Tamaño de estado/stack/text y peor tiempo se medirán en CI/pi32v2; no se inventan aquí cifras físicas.

all_off(v,next_epoch) es inmediato, sin release, y sólo devuelve OK después de quedar sin voz/identidad. Epoch0 inválido, anterior STALE, mismo permite pánico; wrap no permitido. El integrador publica ACK sólo tras ese OK y su invalidación de eventos viejos. El helper no implementa mailbox/barreras ni concurrencia. Son límites DEV, sin validar hardware, R01–R19 ni flasheo.

## Plan de prueba y evidencia

1. [x] API y nueve grupos de tests escritos antes de implementación; conservar stubs.
2. [x] Stubs previos preservados en1b0b305d13a363fd0d45218678bf02ca0407581d e implementación escrita. Rojo/verde C estricto/sanitizers pendientes del coordinador.
3. [ ] Coordinador enlaza helper en overlay DEV, mide y comprueba imagen/loop/teclado sin modificar upstream versionado.

Tests: init/bounds/epoch, silencio al inicio/final/error/reset, tabla/afinación Q32, estéreo duplicado, pico calculado1037500, gainUINT32_MAX/8192 idénticos a4096, release exacto y durante ataque, mismo pitch con IDs diferentes, OFF con metadata diagnóstica irrelevante, robos/rechazos manual/AUTO, capas ignoradas, bloques partidos de31 y chunks64, ganancia0 conserva fase, NaN en voz detectado y error silencia.

Comando host desde la raíz del paquete con las dependencias sin cambios de la base:

~~~sh
mkdir -p build
cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic -Wdouble-promotion -Wfloat-conversion -ffreestanding -fno-builtin -Ifirmware -Isrc/audio -Isrc/bridge -Isrc/music -Isrc/platform firmware/ss_dev_voice.c src/audio/pcm_source.c src/audio/sample_cursor.c src/audio/sample_voice.c tests/firmware/test_dev_voice.c -o build/test_dev_voice
./build/test_dev_voice
~~~

Repetir con ASan/UBSan, -O1 -g -fno-omit-frame-pointer -fno-sanitize-recover=all. El coordinador tiene toolchain pi32v2 y sonda/overlay bloqueantes; esta entrega no toca CI ni ejecuta instalación.

Este agente intentó `wsl.exe -e bash -c 'command -v gcc'`: exit1, Wsl/E_ACCESSDENIED en su sandbox. No instaló software ni elevó permisos. Intento adicional del comando cc estricto: exit1, comando no reconocido. Código y tests C pendientes de ejecución por coordinador; no equivale a rojo funcional. Las nueve dependencias de coord copiadas para ensayar coinciden por blob Git (normalizando fin de línea) con la base61769f5e2cc66a3c49f6e7f80dc8fb6388d2b1b5: tres .c/tres .h de audio, ss_bridge.h, ss_music_clock.h y ss_mem.h. git -C coord fue denegado al agente, por eso se verificaron mediante GitHub API por SHA. La entrega publica únicamente cuatro rutas nuevas. SHA/outputs reales se reportan al completar, sin referencia autorreferente ficticia.

Siguiente acción: CI host+sonda pi32v2 y revisión del coordinador; después conexión control→bridge→safety→helper, medición de peor bloque y revisión musical/escucha. No flashear ni declarar firmware listo por enlazar símbolos.
