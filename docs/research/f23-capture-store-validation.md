# Validación de captura manual y publicación de muestras

Integración probada `fb5158a36d8f937210d56203b9ad3993e4427710`, base `89c7e4a4e4ef1139d984f52ccc6b8cfe531d1d3f`. Rama `codex/f23-capture-store`. Las dos entregas se probaron en host con el mismo comando y se preservó el gitlink del firmware de referencia. [CI 48188640356](https://github.com/MaharBa264/SinteSerrano/actions/runs/48188640356).

## F2 · Teclado, frase y lead manual

El adaptador `ss_manual_session` relaciona cada tecla sostenida con su ID de audio. Un cambio de escala queda pendiente durante la frase, incluida la pausa entre notas. El cierre llega tras 192 ticks desde la última tecla soltada. Una frase corta o truncada conserva el motivo anterior. La prueba conjunta captura tres notas en Do, pide cambiar a Re mientras suena la primera y confirma que la respuesta usa el motivo original en Do.

El bridge emite al primer frame libre y pone los apagados del lead automático antes de los ataques manuales. Las otras capas conservan sus eventos. El apagado usa epoch e ID, con capa lead implícita. En un toque dentro del mismo frame se reserva un frame de gate. Si se agota el cupo del bridge, el adaptador conserva la sesión y su salida, incluso cuando el comando habría cerrado una frase anterior. Una sesión de otro epoch debe reconciliarse desde audio antes de reiniciar. [Diseño y pruebas de captura](f2-live.md).

## F3 · Reemplazo en dos bancos simulados

El almacén escribe bloques PCM16 con CRC y verifica el contenido completo antes de publicar. Los cortes antes de publicar conservan la generación anterior. El corte después de publicar, antes de devolver confirmación, recupera la nueva. Las pruebas incluyen fallos tras distintas etapas y bloques, abortos, metadatos o contenido corrupto, límites y lectores fijados. La publicación atómica es una propiedad del modelo de RAM. El firmware necesita todavía un backend auditado que demuestre estas garantías.

La prueba conjunta publica una muestra nueva mientras una voz mantiene la anterior. La voz anterior continúa a 0,25 de amplitud y una voz nueva lee 0,5. El almacén impide reutilizar el primer banco hasta que se detenga su voz y se libere el lector. [Diseño y pruebas del almacén](f3-store.md).

## Resultados y límites

| Prueba | Evidencia |
|---|---|
| Bridge con stubs previos | Las pruebas compilaron y fallaron en la admisión manual prevista. [Rojo GCC](evidence/f23-manual-red.log). |
| GCC 13.3.0 en Ubuntu 24.04 | 513 comprobaciones de captura, 437 de almacén en 12 grupos y prueba conjunta aprobadas. [Log](evidence/f23-capture-gcc.log). |
| Clang 18.1.3 en Ubuntu 24.04 | Mismos resultados con AddressSanitizer y UndefinedBehaviorSanitizer. [Log](evidence/f23-capture-clang.log). |

```sh
CC=gcc bash tests/host/run.sh
CC=clang bash tests/host/run.sh --sanitize
```

Los stubs de música `6b7dfdb2de3f0aa83676fa59ae39df81b2e6f529` y almacén `97646b965a40e2e61c76c407e95019381e860c29` se conservaron como commits de pruebas previas. La ejecución verificada de esos dos módulos corresponde a sus implementaciones finales. El WAV de regresión conservó el SHA256 `529474d202310b17aa3ccea141705238824dcea357e821a3920b0329dc0f84ed`.

Memoria medida en host. Bridge 3112 B y evento 40 B. Sesión manual 1968 B. Control del almacén 336 B y metadatos 80 B, más los dos bancos de PCM de capacidad provista por el llamador. Quedan por medir las copias temporales y el coste en pi32v2. F2 conserva UI, perfiles, recuperación ALL_OFF/ACK y escucha pendientes. F3 conserva el backend físico, la transferencia USB, la persistencia y las medidas pendientes.
