# Contratos compartidos v1 — cierre F1

Estado: semántica acordada entre coordinador, music_engine y sample_audio. No hay headers, protocolo de dispositivo ni nuevas voces implementados por este documento.
La aprobación de F1 exige además el baseline sin cambios funcionales y su CI. Requisitos de producto, pruebas físicas y escucha conservan sus gates.

## Jerarquía y alcance
Este archivo define los acuerdos comunes. [Música](music.md) detalla las reglas y pruebas M01–M15; [audio, almacenamiento y editor](audio-storage-editor.md) detalla fuente, manifest y pruebas F3. Ante una discrepancia, rige este contrato común y se corrige el documento subordinado antes de implementar.
F1 congela dominios, identidades, reglas de recuperación, propiedad de archivos y criterios. El layout C, buffers/capacidad medida, codec, formato persistido y transporte físico se concretan con tests en F2/F3 antes de activar cada interfaz. No son evidencia de compatibilidad de motores completos.

## Tiempo, identidad y orden
- musical_tick: uint64, PPQN96; audio_frame: uint64, frames completos a Fs_salida. No son bytes ni frames a Fs_fuente. El bridge convierte una sola vez entre dominios con cociente/resto, sin deriva acumulada ni overflow.
- Tempo: bpm_milli entero y unidad QUARTER o DOTTED_QUARTER. Seis corcheas son288 ticks: 3/4 acentos0/2/4 (0/96/192); 6/8 acentos0/3 (0/144). Libre no impone compás. Longitud de secuencia, frase y compás siguen separadas.
- Cada nota tiene note_id uint64 no cero, monotónico de dueño único, y epoch uint32 no cero. OFF busca exactamente (epoch,note_id,layer_id), sin pitch, asset ni procedencia. Duplicados/desconocidos son idempotentes y contables. No hay wrap silencioso.
- IDs de capa: 0 drone,1 cuerdas1,2 cuerdas2,3 percusión,4 lead,5 paisaje. Cada capa conserva mute/solo/volumen; ninguna se elimina como atajo de presupuesto.
- origin=MANUAL|AUTO indica procedencia musical; source_handle o (asset_id,generation) indica la fuente de audio. No usar el mismo nombre source para ambos conceptos.
- Campos lógicos de evento: audio_frame, epoch, note_id, layer_id, kind, origin, pitch_midi, velocity, pitch_cents y event_order. ON usa velocity1..127; OFF usa0. pitch_cents firmado suma al objetivo y vale0 por defecto; su rango efectivo se negocia y valida.
- Sólo el bridge asigna event_order. Resuelve empates como seguridad/transporte, OFF, ON manual, ON autónomo y orden de entrada estable dentro de cada clase. Audio consume (audio_frame,event_order) exactamente, sin volver a ordenar prioridades.
- Sólo se comprometen eventos del bloque [first_audio_frame,first_audio_frame+n). El generador retiene futuros en ticks; cambios de tempo/métrica retiman futuros sin perder OFF ni cambiar eventos ya comprometidos. Una nota manual conserva snapshot de escala e identidad hasta su apagado.
- Fs_salida cambia únicamente en barrera con audio/cola reconciliados y nuevo epoch/anclaje. No reinterpretar frames comprometidos con otra tasa. Fs_fuente sólo afecta al ratio de lectura.

## Ejecución y memoria
Arquitectura futura del contrato; no representa conexiones ya implementadas en el baseline:

```mermaid
flowchart LR
    UI[UI y entradas] -->|comandos acotados| MB[Musica y bridge: un dueño]
    MB -->|eventos ordenados del bloque| A[Audio]
    MB -.->|ALL_OFF y epoch / ACK| A
    E[Editor] -->|candidato validado| S[Storage y preparacion]
    S -.->|handle READY versionado| A
```

Un único dueño de ejecución procesa comandos, música y el bridge; UI/USB no llaman concurrentemente a sus objetos. Control publica comandos copiados por una cola acotada; el dueño produce el buffer ordenado de eventos del bloque y audio lo consume prestado durante esa llamada. La implementación puede usar un ring SPSC cuando haga falta, sin añadir productores.
Datos64 son payload, no índices atómicos. Para cualquier frontera concurrente, payload completo antes de publicar índice32; consumidor sólo avanza su índice. Las barreras y alineación se implementan/verifican para backend real, sin asumir que volatile provee sincronización.
Los futuros ss_music_state_requirements, ss_audio_state_requirements y ss_source_state_requirements devuelven bytes y alignment (potencia de2) mediante ss_memory_requirement_t. El integrador reserva fuera de audio y valida capacidad/alineación antes de init. No se inventan tamaños ni se usa heap desde callback.
Render no asigna/libera memoria, escribe flash, espera locks/ACK/USB, construye índices ni registra logs bloqueantes. Preparación/retirada de fuentes, persistencia y editor están fuera del callback.

## Recuperación obligatoria por overflow
1. Ante CAPACITY o pérdida potencial de OFF, detener publicaciones normales del epoch actual. El bridge solicita el siguiente epoch por un mailbox32 de seguridad independiente y no sobrescribe una petición pendiente. Control no resetea índices ajenos.
2. Al comenzar un bloque, audio aplica ALL_OFF con apagado acotado; invalida notas/eventos del epoch anterior y descarta esos eventos avanzando sus propios índices. Nunca permite que un evento viejo vuelva a atacar.
3. **Sólo cuando el apagado y la invalidación efectiva estén completos publica ACK del epoch solicitado.** La limpieza física puede diferirse únicamente si lo antiguo ya no es ejecutable ni referenciable. ACK no precede a esa garantía.
4. El productor observa ACK y comienza el nuevo epoch con ledger consistente. Las teclas sostenidas no reatacan solas: esperar key-up/key-down o comando explícito con nueva identidad. No capturar recuperación como motivo.
Nadie espera ACK dentro del callback. Wrap de epoch/agotamiento note_id exige drenar y nueva sesión, sin reutilizar identidades mientras existan referencias.
El mailbox tiene dos campos32 de dueño único (request y ack); igualdad identifica la petición, sin restas con signo entre generations. Capacidad física y tiempos se miden en la implementación.

## Fuente, afinación y persistencia
Una fuente preparada es inmutable por (asset_id,generation). Cambiar asignación afecta a notas futuras; las voces existentes retienen su generación hasta terminar/transición explícita. No recolectar una generación aún referenciada.
root_midi + root_cents/100 describe la altura real de la fuente: root_cents positivo indica fuente aguda y se resta en lectura. Pitch/cents del objetivo o ajuste de usuario positivo se suma. Para material tonal:
ratio = 2^((target_midi-root_midi + (target_cents+user_cents-root_cents)/100)/12) * Fs_fuente/Fs_salida.
No confundir corrección con desviación medida. Sin tono permite percusión/ruido; la política de playback/ratio se declara, no se inventa raíz.
Los loops usan frames fuente [start,end), end exclusivo, límites/overflow comprobados antes de READY. Codec/seek/preroll/cache y suavizado tienen límites medidos; la interpolación no demuestra antialias.
Reemplazo sólo reserva candidato si caben anterior+nuevo+metadata/publicación. Verificar payload y publicación durable antes de COMMITTED; ante error/cancel/reset conserva anterior o nuevo íntegro, nunca mezcla. Garbage collection espera ausencia de lectores.
F1 no asigna sectores nuevos ni aprueba escrituras; el mapa físico requiere auditoría de regiones y revisión del coordinador sin tocar loader/particiones/rescate.
La estructura lógica del manifest, JSON canónico y envelope40B descritos por audio son propuestas para testear en F3, **no un wire ABI adoptado**. No usar memcpy de structs C. BigInt o decimal strings para uint64 en web; Number no conserva todo el rango.

## Propiedad y etapas
| Rutas | Dueño | Condición |
|---|---|---|
| src/music/** y tests/music/** | music_engine | F2, archivos concretos por tarea; contratos vigentes |
| src/audio/**, tests/audio/**, web/editor/** | sample_audio | F3, codec y límites probados antes de integrar |
| Contratos compartidos, bridge, build/CI y UI | coordinador | acuerdos de interfaz y revisión integrada |
| third_party/nachtfahrt, amb.c, proyecto/storage, HAL y loader | coordinador | baseline intacto; ningún editor concurrente del monolito |

F1 mantiene el submódulo intacto. La extracción mínima/adaptadores se harán por etapas con golden/regresiones al implementar F2/F3; no se exige una refactorización preventiva del motor para declarar el mapa/contratos.
Se preservan los IDs y Lidia del baseline. Menor armónica se añade sin renumerar proyectos ni alterar significado de datos existentes.
Cambiar estos acuerdos requiere versión/ADR y revisión de los especialistas afectados antes de modificar código. No se rebajan R02, R03, R12 ni las validaciones físicas/musicales.

## Evidencia y próximos tests
La revisión documental/matemática no es un test del motor. Los casos M01–M15 y matriz F3 deben implementarse y guardar SHA/comando/entorno/salida. Orden de eventos, recuperación ALL_OFF, afinación/loops y fallo de publicación son gates antes de integración, no promesas ya medidas.
El build de baseline no incluye estas futuras funciones; debe seguir produciendo hashes de referencia. R01–R16 de SinteSerrano conservan su aceptación independiente.
