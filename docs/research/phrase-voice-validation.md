# Puente de tempo, frase y voz PCM en host

Fecha 2026-12-08. Base `5c4059a55482e1fefc13a8386c9f697e51cf6dc0`. La ejecución conjunta probó `a13dc39aea2c2e00bf7a89aa9777e33cbcd08801`, con los commits de los especialistas como padres. [CI integrada](https://github.com/MaharBa264/SinteSerrano/actions/runs/48053064069).

## Decisiones del prototipo

- El puente reserva cada ON/OFF como par. Conserva epoch, capa e ID y ordena los apagados antes de los ataques del mismo frame, con prioridad a ataques manuales. Compromete bloques semiabiertos y admite 16 notas y 16 segmentos por sesión. El llamador aporta ticks efectivos en orden para los cambios de tempo. Si el buffer de salida resulta insuficiente, el host síncrono puede reintentar el mismo bloque.
- El motivo admite de tres a dieciséis notas completas con pausa real. La respuesta preserva el ritmo, usa el snapshot de escala y transpone por grados según la semilla. Quedan pendientes captura de teclas en vivo, banco de motivos y UI. [Informe musical](f2-phrase.md).
- La voz aplica ataque y liberación por frames. El fundido lineal solapa cola y cabeza del bucle y deja un periodo de `longitud - crossfade`. La prueba mide la discontinuidad en un fixture controlado. La calidad perceptual, el antialias y el coste físico requieren pruebas adicionales. [Informe de audio](f3-voice.md).

Cada ancla guarda un frame entero y una fracción exacta. Para sumar `r/d` a `a/b` se calcula `(a*d + b*r)/(b*d)` y se extrae el acarreo. Los divisores son menores que 2^26. Con 16 segmentos bastan 14 palabras de 32 bits por lado de la fracción, incluido el margen para sumar numeradores. El techo se aplica al producir frames. Las consultas no consumen segmentos. GCC y Clang midieron 2848 B para el estado del puente y 40 B por evento en host. El oráculo racional independiente supera 256 bits de denominador reducido en el mapa completo. Otra prueba compara el orden con bloques de 1 y 256 frames. Faltan compactación de segmentos para sesiones largas, ALL_OFF/ACK en tiempo real y medición pi32v2.

## Pruebas

| Etapa | Resultado |
|---|---|
| Bridge previo a implementación, `bd9f5e869ad0cc7c64dc7d2a1c95734a4459732b` | C11 compiló y la prueba falló en la inicialización prevista. [Log](evidence/bridge-red-gcc.log). |
| Bridge implementado, `acaa926e4355c13068b812824340278ed2042df6` | Pasó con GCC y Clang. [CI](https://github.com/MaharBa264/SinteSerrano/actions/runs/48052332011). |
| Conjunto, GCC 13.3 en Ubuntu 24.04 | Regresiones anteriores, puente, 132 612 comprobaciones de frase, 513 comprobaciones de voz en 10 grupos y render aprobados. [Log](evidence/phrase-host-gcc.log). |
| Conjunto, Clang 18.1 en Ubuntu 24.04 | Mismos casos aprobados con AddressSanitizer y UndefinedBehaviorSanitizer. [Log](evidence/phrase-host-clang.log). |

Los especialistas conservaron los drivers con stubs en `e5fe6a941b5fb689ffca05f3ea2082a79143ac83` y `7ea8e9f20d2cb8228663dffc1cb2a428dd169404`. La ejecución de esos stubs especializados queda sin verificar. Las revisiones cruzadas comprobaron fase, límites, tiempos del render e identidad, sin encontrar problemas materiales. La ejecución C verificada fue en Linux CI. El entorno local sigue sin compilador visible.

## Render reproducible

```sh
SS_PHRASE_WAV=frase-y-respuesta.wav CC=gcc bash tests/host/run.sh
CC=clang bash tests/host/run.sh --sanitize
```

El render tiene 106 334 frames PCM16 mono a 24 kHz, aproximadamente 4,43 s. Usa un fixture sintético original, con seis ataques y seis apagados y pico de 0,5534. Al cambiar de 120 a 90 BPM negra en el tick 48, el primer apagado pendiente pasa del frame 7500 al 8000. El código comprueba silencio antes de la respuesta y después de su release. Ambos compiladores produjeron el mismo SHA256, `529474d202310b17aa3ccea141705238824dcea357e821a3920b0329dc0f84ed`. El WAV se puede regenerar con el comando y queda disponible como artefacto durante 14 días. La escucha humana y los renders de escenas completas siguen pendientes. [Descargar WAV en ZIP](https://github.com/MaharBa264/SinteSerrano/actions/runs/48053064069/artifacts/16164292339).
