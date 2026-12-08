# Contrato F1 v1 — audio, fuente, manifest, almacenamiento y editor

Fecha: 2026-12-07. Responsable: sample_audio. Base de entrega: `ec752d6df3d3e39f9af0b8b81248f373670466cd`. Estado: contrato documental v1 para revisión y acuerdo del coordinador; no implementa headers, motor, firmware ni protocolo físico. F3 requiere cerrar los pendientes de integración de este documento y el gate F1 general.

## Alcance y evidencia que permanece válida

Este contrato cubre R03 y R06–R14 de [PRODUCT](../PRODUCT.md), condicionado por [SAMPLER](../SAMPLER.md), [BASELINE](../BASELINE.md) y la [auditoría A03](../research/audio.md). El baseline NACHTFAHRT permanece en `5c3d69c4a04421cf4d06390e31eed0bf1271cf92`. Los 54800 B de margen de pool publicados para F0 son margen calculado del baseline, no capacidad autorizada de nuevas voces, fuentes o granos. UC25HQ80 está identificada por evidencia histórica del propietario; este trabajo no repite identificación ni modifica mapa, loader, particiones o rescate.

ECHOFIELD/Felucca son referencias de componentes, no formatos ya adoptados ni prueba de compatibilidad. En ambos reemplazos auditados se invalida la muestra anterior antes de publicar la nueva: ese comportamiento queda excluido. No se promete cantidad de slots, duración, región física ni ejecución simultánea de transferencia y audio antes de medirlas. No se importan código ni muestras en esta entrega.

## Tiempo, notas y seis capas

- `audio_frame` es un contador `uint64_t` de frames de salida desde el inicio de la sesión de audio. Un frame contiene todos los canales simultáneos. Sólo el reloj de audio avanza ese contador usando `Fs_salida`; `Fs_fuente` interviene en la lectura/pitch. El bloque cubre `[first_audio_frame, first_audio_frame + frame_count)`; rechazar overflow antes de sumar.
- `musical_tick` es otro `uint64_t`, con PPQN 96. Tempo en milliBPM y unidad negra o negra con puntillo pertenecen al contrato musical. No convertir tick en frame mediante un cast ni hacer avanzar música usando frames de fuente. El coordinador posee el helper/bridge y su política de cambio de tempo/Fs. Cambiar Fs requiere barrera y nuevo epoch/reanclaje; no reinterpretar eventos ya comprometidos con otra Fs.
- La música conserva ticks futuros y compromete sólo la ventana acordada. Cada evento transferido al audio conserva `audio_frame`, `event_order`, `epoch` (`uint32_t`), `note_id` (`uint64_t`) y `layer_id`. `note_id` no cero identifica una instancia lógica, es único durante la sesión y no se reutiliza mientras puedan quedar eventos o releases. Reiniciar la sesión requiere reconciliar/limpiar notas y cambiar epoch.
- IDs de capa fijos: 0 drone, 1 cuerdas1, 2 cuerdas2, 3 percusión, 4 lead, 5 paisaje. Cada capa conserva fuente/asignación, mute, solo y volumen independientes. Las seis pueden referenciar la misma fuente sin duplicar sus datos. Percusión puede ser no tonal; no se elimina para ahorrar recursos.
- NOTE_OFF busca exclusivamente `(epoch, note_id, layer_id)`, jamás pitch o fuente. NOTE_OFF repetido o desconocido es inocuo y contable; un evento de epoch obsoleto no modifica la sesión actual. El cambio de escala o de fuente no impide apagar una nota anterior. Retrigger crea otra instancia.
- Orden por `audio_frame`, después prioridad de releases de transporte/seguridad, NOTE_OFF, NOTE_ON manual y NOTE_ON autónomo; dentro de cada prioridad usar `event_order` estable compartido. El coordinador fija el productor de ese ordinal, desempates y la representación común. Pitch MIDI 0–127 y cualquier extensión `pitch_cents` requieren el mismo contrato compartido: audio no inventa un layout incompatible.
- Cola SPSC de capacidad fija y eventos copiados completos antes de publicar índice `uint32_t` con las barreras de memoria de plataforma. No asumir acceso atómico a payloads de 64 bits. Productor y consumidor sólo modifican sus propios índices; no se vacía reseteando índices ajenos.
- Overflow no puede perder silenciosamente un apagado: mailbox ALL_OFF fuera de la cola, con epoch32 y ACK, detiene admisión de nuevos NOTE_ON y solicita apagado acotado de las voces previas. No se sobrescribe una petición pendiente. Tras ACK el consumidor descarta eventos obsoletos avanzando sólo sus índices y el bridge, reconcilia entradas manuales y vuelve a admitir eventos del nuevo epoch según contrato del coordinador. No esperar ACK en el callback. El wrap de epoch exige drenar/reiniciar sesión, nunca comparar epochs por resta con signo.

## Renderer y fuente compartida

El renderer recibe bloques de salida y eventos preordenados. Su inicialización reserva pools, voces, cachés, ventanas y colas fuera del callback. Durante render no se permite malloc/free, escribir o borrar flash, filesystem, USB, log bloqueante, locks con espera, sleep, construcción de índices, ni esperar a storage/decoder/otra tarea. Una lectura XIP preparada sólo es admisible si plataforma demuestra latencia acotada y compatibilidad con escrituras; hasta entonces la fuente se prepara/cacha fuera del callback. Una transferencia que pueda bloquear XIP no se admite simultáneamente sin medición y política acordada.

Cada source representa bytes inmutables de `(asset_id, generation)`, tasa, frame_count, codec y una vista validada del manifest. La apertura/preparación y adquisición de referencia son de control; las voces sólo usan handles ya preparados. Storage no libera/borra la generación antigua hasta que publicación y retirada de referencias de audio estén reconocidas. Publicar una generación nueva cambia futuras asignaciones en una frontera de bloque; voces existentes conservan su generación hasta terminar o transición explícita, sin punteros colgantes.

El contrato de codec exige acceso a un intervalo de frames fuente con trabajo y memoria acotados. Cada implementación declara `seek_preroll_max_frames`, `read_work_max_frames`, `cache_bytes` y límites de pitch/granos/lecturas por bloque. Los límites se comprueban antes de activar la fuente; no se escanea desde el comienzo en cada seek. Si requiere índice, éste se construye y valida fuera del callback y la fuente queda PREPARING, no READY. Lectura fuera de `[0, frame_count)` se rechaza; interpolación al borde usa una regla explícita de clamp o loop validado, nunca bytes siguientes del archivo.

PCM16 mono es fixture de referencia offline. IMA EFB1, SEA u otro codec sólo pueden anunciarse con ID/version propios y pruebas de decode, seek, costes y licencias; no asumir EFB1 adoptado, ni que WAV IMA equivale a su contenedor. Ganancia, filtros, pitch continuo y cambios de loop usan ramps acotadas en frames de salida; cada parámetro tendrá unidad, rango, valor inicial y duración de suavizado en pruebas F3. No leer valores UI mutables desde el DSP. Mute/solo usan transición suave y no dejan notas eternas; apagado de seguridad tiene duración máxima documentada. Interpolación no sustituye un filtro antialias; calidad y rango de transposición deben validarse. No prometer pitch independiente de duración/formantes.

Si falta una fuente, hay corrupción tardía o se agota presupuesto, se entrega silencio/rampa segura para esa voz y un contador fuera del callback. Los límites y prioridad de reducción de voces/granos se acuerdan y miden sin eliminar capas ni alterar teclado. No hay cifra nueva de polifonía aprobada en F1.

### Firmas C99 futuras mínimas, sólo contrato

```c
/* Tipos opacos: no fijan ABI ni structs de cola o wire. */
typedef struct ss_audio ss_audio_t;
typedef struct ss_source ss_source_t;
typedef struct ss_audio_config ss_audio_config_t;
typedef struct ss_audio_event ss_audio_event_t;
typedef struct ss_manifest ss_manifest_t;
typedef struct ss_source_limits ss_source_limits_t;
typedef struct ss_source_backend ss_source_backend_t;

typedef struct ss_memory_requirement {
    size_t bytes;
    size_t alignment;
} ss_memory_requirement_t;

/* Consulta de estado opaco; control, sin asignar memoria. */
int ss_audio_state_requirements(const ss_audio_config_t *config,
                                 ss_memory_requirement_t *out);
int ss_source_state_requirements(const ss_manifest_t *manifest,
                                  const ss_source_limits_t *limits,
                                  ss_memory_requirement_t *out);

/* Control, antes de render; memoria y backend provistos por plataforma. */
int ss_audio_init(ss_audio_t *audio, const ss_audio_config_t *config,
                  void *pool, size_t pool_bytes);
int ss_manifest_validate(const uint8_t *bytes, size_t byte_count,
                         const ss_source_limits_t *limits,
                         ss_manifest_t *out_manifest);
int ss_source_prepare(ss_source_t *source, const ss_manifest_t *manifest,
                      const ss_source_backend_t *backend,
                      void *cache, size_t cache_bytes);

/* READY, no espera ni asignación; output PCM16 mono de fuente. */
int ss_source_read(ss_source_t *source, uint64_t first_source_frame,
                   uint32_t frame_count, int16_t *dst,
                   uint32_t dst_capacity_frames);
/* Salida estéreo interleaved float, finita, frame_count * 2 elementos.
   Eventos prestados e inmutables durante la llamada, sólo de este bloque. */
void ss_audio_render(ss_audio_t *audio, uint64_t first_audio_frame,
                      uint32_t frame_count, const ss_audio_event_t *events,
                      uint32_t event_count, float *out_stereo);
```

Las consultas de requisitos devuelven bytes del estado opaco y alignment no cero potencia de2; el llamador verifica overflow y reserva/alinea almacenamiento fuera del audio sin malloc en callback. Pool de trabajo y cache tienen requisitos separados de configuración/codec, también conocidos antes de init/prepare; se rechaza memoria insuficiente o mal alineada antes de activar. Los tamaños dependen de implementación/configuración: F1 no inventa una cifra. La representación de `ss_manifest_t` y si su validador recibe bytes editoriales o una vista ya parseada quedan al contrato canónico del coordinador; esta firma expresa validación de límites, no wire/ABI v1.

Estas firmas requieren `<stdint.h>` y `<stddef.h>`; no son headers entregados ni autorización para editar `amb.c`. `ss_source_read` devuelve éxito sólo al llenar todo el intervalo solicitado; en error inicializa el destino válido a silencio y reporta error fuera de render. Preparación falla antes de READY si no puede garantizar el bound. `frame_count`, `event_count`, cache y capacidad de salida se limitan por configuración; el llamador comprueba multiplicaciones y el renderer siempre inicializa el bloque completo. Gain/mix no puede propagar NaN/Inf; el bridge baseline decide conversión final y headroom. Las funciones definitivas de pin/unpin, lifecycle y backend requieren acuerdo del coordinador, sin bloqueo en audio.

## Manifest lógico v1

Es un modelo lógico portable, no una struct C volcada ni un mapa de flash. La primera representación editorial será JSON UTF-8 estricto, sin claves duplicadas, NaN, Inf, NUL o números fraccionarios donde se exige entero. Los `uint64` se escriben como cadenas decimales canónicas (sin signo, espacios ni ceros iniciales salvo `"0"`); JavaScript usa BigInt o validación decimal, nunca Number para ellos. Los demás enteros son JSON exactos dentro del rango indicado. Los bytes exactos recibidos tienen longitud y CRC propio; no reserializar JSON para verificarlo. La serialización binaria persistente queda a plataforma con versión/migración explícitas.

| Campo | Tipo y semántica normativa |
|---|---|
| schema_version | uint16, exactamente 1; major desconocido se rechaza |
| asset_id | 16 bytes opacos, 32 dígitos hex minúsculos en JSON; identidad lógica sin ruta física |
| generation | uint64 decimal, creciente por asset; no wrap ni colisión; host no decide publicación; la generación candidata se acuerda con dispositivo antes de formar el manifest final |
| name | UTF-8 válido sin controles; longitud máxima en bytes negociada antes de transferir |
| codec_id / codec_version | uint16 cada uno; sólo aceptados si anunciados; perfil especifica canales, packing y tamaño de bloque |
| channels | uint8; v1 inicial sólo mono (1), condicionado por capacidades |
| sample_rate_hz | uint32 > 0; valor admitido por capacidades, tasa de la fuente |
| frame_count | uint64 decimal > 0; frames decodificados de fuente, nunca bytes/nibbles/frames salida |
| payload_bytes | uint64 decimal > 0; bytes exactos del contenedor negociado, excluye manifest |
| payload_crc32 | uint32, CRC del payload exacto completo según algoritmo abajo |
| tonal_mode | enum textual `pitched` o `unpitched` |
| root_midi | uint8 0–127 en pitched; null en unpitched |
| root_cents | int16 en rango -99..99; desviación de la altura original frente a root_midi; 0 en unpitched |
| loop_mode | `off` o `forward`; no se aceptan modos desconocidos silenciosamente |
| loop_start_frame / loop_end_frame | uint64 decimal; inicio inclusivo, fin exclusivo en frames de fuente |
| loop_crossfade_frames | uint32 en frames fuente; no es tiempo de salida |
| pitch_method / pitch_confidence_ppm | `manual`, `yin` o `unpitched`; confianza entera 0..1000000 o null para manual/sin medición |

Sin loop: start=0, end=0, crossfade=0. Con loop: `0 <= start < end <= frame_count`, longitud al menos 2 frames y crossfade cero o `2 * crossfade <= end - start`; comprobar por división/resta para evitar overflow. Cero crossfade no demuestra ausencia de clics: el editor advierte y el render/escucha decide aceptación. Un loop posterior al recorte/remuestreo se recalcula en la fuente final y se revalida; jamás conservar índices de la grabación anterior. No admitir direcciones/rangos externos ni permitir un campo manifest que escoja una dirección física.

La razón de avance de posición es:

`step = (Fs_fuente / Fs_salida) * 2^((100 * (dest_midi - root_midi) + dest_cents - root_cents) / 1200)`

`dest_cents` incluye la afinación de usuario y, si existe, `pitch_cents` del evento: positivo sube la altura objetivo, por eso se suma. Es un concepto distinto de la desviación medida de la fuente. `root_cents > 0` significa muestra original más aguda que la raíz; por eso se resta para afinarla. Un control de corrección de reproducción positivo, si el editor lo muestra, debe convertirse al signo inverso al guardar root_cents. Ejemplos verificables: seno 440 Hz, root=69/cents=0, destino69 y Fs iguales da step=1; destino81 da2; destino57 da0.5. Fs_fuente22050/Fs_salida44100 añade factor0.5. Fuente 20 cents aguda en destino raíz requiere factor `2^(-20/1200)`. No sumar corrección dos veces. En unpitched se ignoran root/destino tonal y el paso natural es Fs_fuente/Fs_salida, salvo control de velocidad explícito separado.

Antes de reservar o escribir se validan tamaño de manifest, todos los tipos/rangos/enums, límites de la sesión, relación de payload/codec/frames, intervalos de loop y operaciones aritméticas. PCM16 mono exige payload útil=2*frame_count más cabecera si el perfil define una; cada contenedor define exactamente qué bytes cuentan. Headers/índices de codec no pueden afirmar offsets fuera del payload ni desbordar tamaño. Campos v1 desconocidos se rechazan en el perfil inicial; extenderlos requiere minor/version negociada, no reinterpretación silenciosa.

## Transferencia lógica v1 y límites de wire

El coordinador mantiene la asignación de comandos SysEx/USB, empaquetado 7 bits, integridad del transporte y protocolo final. Este contrato congela la semántica y tamaños de datos lógicos; no reutiliza IDs de ECHOFIELD/Felucca ni fija un endpoint USB. No enviar ningún mensaje binario hasta acordar ese mapeo.

Perfil lógico propuesto para ratificación del coordinador, aún sin asignación al transporte: enteros binarios lógicos son de tamaño fijo, unsigned salvo root_cents int16 en complemento a dos; orden little-endian. Texto UTF-8 va precedido de longitud uint32 en bytes y sin terminador. Enums codec/version uint16; longitudes, offsets y contadores de frames uint64; transaction_id opaco de16 bytes, sequence uint32. No usar sizeof(struct), punteros, padding, float nativo o endian del host como serialización. El envelope lógico propuesto tiene cabecera de40 bytes: version_major u16 en0, version_minor u16 en2, command u16 en4, status u16 en6, transaction_id16 en8, sequence u32 en24, payload_length u32 en28, payload_crc32 u32 en32, envelope_crc32 u32 en36. Payload comienza en40 y mide payload_length bytes; la longitud total se comprueba sin overflow. No hay padding. payload_crc32 cubre sólo payload; envelope_crc32 cubre bytes[0,36) concatenados con payload, excluye su propio campo, en bytes ya desempaquetados. El coordinador puede revisar este perfil antes de congelar el wire; la versión adoptada tendrá vectores C/JS con bytes y coberturas exactas.

Algoritmo obligatorio para CRC32 de bloque/manifest/payload completo: CRC-32/ISO-HDLC, polinomio reflejado0xEDB88320, init0xFFFFFFFF, refin/refout true, xorout0xFFFFFFFF; vector ASCII `123456789` →0xCBF43926. Representación de campo uint32 LE. CRC detecta corrupción accidental; no es autenticación. La verificación final incluye longitud exacta además de CRC.

| Operación lógica | Contrato de ida y respuesta |
|---|---|
| HELLO/CAPS | Negociar versiones, codec/version, tasas, mono, max_manifest_bytes u32, max_block_bytes u32, max_payload_bytes u64, max_frames u64, timeout_ms u32, retry_limit u16 y disponibilidad de reemplazo seguro; capacidades pueden ser cero/no disponible |
| LIST/STATUS | Identidad/generación activa y estado de transacción; no direcciones físicas. Permite reconciliar desconexión o ACK perdido |
| BEGIN | transaction_id, target asset/generación esperada, manifest_length u32, manifest_crc32, bytes del manifest y payload_bytes u64; validar manifest completo y reservar staging+publicación+retención antigua antes de ACK READY |
| WRITE | transaction_id, sequence u32, offset u64, length u32, CRC32 de datos y bytes; rango [offset,offset+length) dentro de payload, no gaps al finalizar; secuencias no hacen wrap |
| ACK/NACK | Eco transaction_id/sequence/offset/length y estado inequívoco. ACK WRITE sólo tras aceptación/verificación según política anunciada; no significa muestra activa. Duplicado idéntico es idempotente; mismo ID/seq con bytes distintos da conflicto, nunca escribe de nuevo silenciosamente |
| VERIFY | Verificar cobertura total, longitud, headers/índice/manifest y CRC de payload leídos del staging; devuelve VERIFIED con generación candidata, aún no activa |
| COMMIT | Publicar sólo VERIFIED usando generación esperada como compare-and-swap; responder COMMITTED con asset_id/generación/CRC activos tras leer y verificar publicación durable |
| CANCEL | Abortar antes de publicación; ACK ABORTED con generación anterior todavía activa. Si ya publicó, informar ALREADY_COMMITTED y generación, no fingir rollback |
| QUERY | Devuelve UNKNOWN, RECEIVING, VERIFIED, COMMITTED o ABORTED para transacción; resuelve ACK perdido sin reintento destructivo |

Política inicial stop-and-wait, una transacción mutadora por sesión. Timeout/retry_limit tienen límites no cero anunciados por dispositivo; host respeta max_block y un máximo finito de reintentos. Al agotar reintentos: detener envío, QUERY al reconectar o CANCEL cuando accesible; no iniciar reemplazo alternativo a ciegas. Reintentar COMMIT con mismo ID devuelve el resultado existente. Reset puede abortar RECEIVING/VERIFIED y conservar anterior; sólo se anuncia reanudación si existe bitácora comprobada. Session/transaction id antiguo no admite escritura en otra sesión sin negociación. CANCEL no borra una muestra publicada. Borrado voluntario será operación distinta con intención explícita y referencias resueltas; no usar ERASE como inicio del reemplazo.

## Almacenamiento: reemplazo y recuperación

Estados: IDLE → RESERVED → RECEIVING → VERIFIED → PUBLISHED; cualquier estado anterior a PUBLISHED puede pasar a ABORTED. `PUBLISHED` exige que tras reset la selección activa sea nueva completa o anterior completa; nunca mezcla. La secuencia obligatoria es:

1. Validar por completo y calcular con overflow checks el peor espacio requerido por datos, redondeo/alineación, manifest, índices y registro redundante de publicación. Retener datos y registro anterior. Si no cabe devolver NO_SPACE antes de invalidar o borrar cualquier parte activa. No transformar margen de RAM en espacio flash.
2. Reservar staging separado dentro de regiones previamente auditadas por coordinador. Escribir candidato con estado no publicado y verificar leyendo; nunca exponer un payload parcial como source READY.
3. Verificar todo el candidato; escribir un registro de publicación versionado con identidad, generación, referencias, tamaños y CRC. La estrategia concreta A/B, journal o copy-on-write debe probarse con garantías reales de programación/borrado, sin asumir un write multiword atómico.
4. Sólo después de verificar el registro durable anunciar COMMITTED y notificar el cambio a control/audio en frontera segura. Si el ACK se pierde, QUERY informa la generación efectivamente activa.
5. Garbage collection de candidato abortado o generación anterior ocurre fuera del callback, después de confirmar recuperación y ausencia de lectores. ABORT no borra la generación activa ni su metadata; cleanup diferido no participa de éxito del commit.

Arranque valida versiones/CRC/referencias y payload antes de admitir una generación. Selecciona una publicación completa válida de mayor generación sin wrap; si el candidato/registro es incompleto conserva la anterior. Si hay publicaciones contradictorias o ninguna válida, no reproduce bytes arbitrarios: fuente no disponible, error explícito, otras capas continúan. Las reglas de selección, retención, barreras, unidades de borrado y tests de fallo se documentan antes de tocar storage. Si el mapa físico no permite mantener candidato+anterior+publicación, la capacidad `safe_replace` es false y se rechaza reemplazo; no se degrada la garantía unilateralmente.

## Editor y afinación

UI en español: importar archivo o grabar micrófono con permiso, recortar, convertir mono/tasa, normalizar sin clipping, afinar, validar loop, preescuchar la codificación exacta y transferir con progreso/estado/cancelación. WAV tiene parser validado; MP3 y otros formatos dependen de `decodeAudioData` del navegador y se informa error si no están soportados. No hay requisito ni promesa de decoder MP3 en hardware. Denegar permiso o desconectar USB conserva el trabajo local; grabaciones privadas no van a Git ni a un servidor sin instrucción explícita.

YIN se ejecuta en navegador/offline sobre el recorte final, no en callback. Presenta Hz, nota candidata, cents con signo definido y confianza; la confianza no demuestra afinación. Umbral/rango/ventana se fijarán y probarán con fixtures; baja confianza ofrece ajuste manual o `sin tono`, nunca raíz inventada. Percusión/ruido admiten sin tono sin error. Edición manual conserva método manual y confianza null; material polifónico/ataque ruidoso requiere corrección humana. Cambios de trim, tasa o procesamiento invalidan el análisis previo y los índices de loop hasta revalidar. El uploader comprueba capacidades actuales y NO_SPACE antes de prometer guardado. Nunca muestra “guardado” por ACK de un bloque: sólo por COMMITTED o QUERY confirmado.

## Matriz de propiedad y gates

| Interfaz/ruta futura | Responsable | Acuerdo/gate previo |
|---|---|---|
| `src/audio/**`, `tests/audio/**` | sample_audio | renderer/source/codec offline, contratos compartidos y presupuesto aceptados; asignar archivos reales al extraer |
| `web/editor/**` | sample_audio | editor/afinación/serialización y fixtures C/JS; protocolo final aprobado por coordinador |
| Tiempo, notas, seis capas, escala/frases | music_engine | contrato musical; bridge compartido por coordinador |
| Headers compartidos, cola, tick→frame, `amb.c`, HAL, almacenamiento, mapa, protocolo final | coordinador | revisar interfaces con ambos especialistas; no editar concurrentemente |
| Integración baseline/host/WASM, presupuesto y licencias | coordinador con evidencias de especialistas | baseline sin cambios de comportamiento y diffs revisados |
| Pruebas físicas/escucha y aprobación1.0 | humano/coordinador | firmware exacto, mediciones reales y aceptación R01–R16 |

No se asigna `firmware/src/dsp/amb.c` a sample_audio. Las rutas futuras no existen como implementación en este contrato; su extracción y adapters pertenecen al coordinador. Las constantes PPQN, layers, identidad de nota, epoch y dominio temporal se acordaron con el coordinador y music_engine; el coordinador mantiene la definición común única. Este archivo no cambia UI ni commits ajenos.

## Plan de pruebas exigido para F3, no ejecutado en F1

| Familia | Casos y evidencia requerida |
|---|---|
| Tiempo/notas | Off de notas iguales superpuestas, cambio de fuente/escala, off duplicado/desconocido, epoch viejo, empate de eventos y borde exacto de bloque; overflow de cola preserva apagados mediante mailbox/ACK |
| Audio/pitch | Seno440 generado, ±12 semitonos, Fs distintas, cents de ambos signos, unpitched, sample de2 frames, fuente compartida por seis capas, note-off/release, ramps y salida finita; medir frecuencia/rango/alias sin inventar tolerancia aceptada |
| Loop/source | Start0/end=frame_count, loop mínimo, crossfade máximo, discontinuidad, índice fuera de rango, seek al último frame, índice truncado/corrupto, codec sin bound rechazado, preparación pendiente no usada; comparar decoder C/JS y preview exacta |
| Parser/overflow | JSON truncado/duplicado/UTF-8 inválido, versión/codec desconocidos, payload vacío, root/cents inválidos, uint64 >máximo, negativos, multiplicación2*N y offset+len desbordados, frame/byte confundidos, longitudes que exceden caps |
| Transferencia | CRC conocido y erróneo en manifest/bloque/payload/envelope; bloque truncado, omitido, duplicado, reordenado/conflictivo; ACK perdido, timeouts/retries agotados, cancel en cada estado, desconexión/reconexión, COMMIT repetido, transaction vieja |
| Persistencia | NO_SPACE antes de modificación; fallo/rotura/reset después de cada operación de erase/program/verify/publicación en backend simulado; arranque conserva anterior o nueva íntegra, nunca parcial; generación/registro/CRC corrupto y falta de lectores durante GC |
| Editor | WAV vacío/truncado/oversize, MP3 no soportado, permiso micrófono denegado, silencio/ruido/polifonía/YIN baja confianza, ajuste manual/sin tono, trim/remuestreo después de loop/afinación, cancelación y estado confirmado |
| Presupuesto/paridad | RAM/cache/stack y peor tiempo por bloque con seis capas, transferencia y GC donde se autoricen; cero underruns en escenario medido; host/WASM/hardware distinguidos, divergencias explícitas; escucha humana de clics y resultados musicales |

Fixtures generados (seno, ruido determinista, discontinuidad) o CC0 trazable con hash/origen/transformación; nunca audio privado. Cada prueba guarda comando, SHA exacto, entorno, salida, fallos y criterio. Los tests de reset son primero de backend simulado; F1 no ordena cortes de energía físicos ni actualización firmware. Pruebas físicas requieren procedimiento humano autorizado, sin automatizar flasheo.

## Estado de entrega y siguiente acción

En este bloque sólo se revisan referencias existentes y este documento: ninguna suite de audio/firmware fue ejecutada, ninguna cifra nueva fue medida. Se verifica existencia/UTF-8/alcance del archivo aislado y, si GitHub está disponible, diff de un único archivo añadido desde la base indicada. Los comandos/salidas de publicación y SHA se entregan al coordinador; no se inventa aquí un SHA autorreferente.

Pendientes antes de implementar: coordinador acepta contrato común y reconciliación mailbox; fija ABI/headers y bridge; decide perfil de codec tras prueba acotada y licencia; audita mapa/latencia y transacción física; concreta framing/opcodes/capacidades/timeout con vectores C/JS; mide presupuesto y asigna rutas exactas. Siguiente acción concreta: revisión cruzada del contrato con music_engine y coordinador, luego pruebas offline de fuente/pitch con fixtures generados cuando F1 esté cerrado. No iniciar motor F3, integración develop/main ni release desde esta entrega.
