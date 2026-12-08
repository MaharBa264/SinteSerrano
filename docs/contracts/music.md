# Contrato musical v1 — F1

Fecha: 2026-12-07. Responsable: music_engine. Base remota de trabajo: `ec752d6df3d3e39f9af0b8b81248f373670466cd`; referencia musical NACHTFAHRT v1.0.2 `5c3d69c4a04421cf4d06390e31eed0bf1271cf92`.

Estado: contrato semántico propuesto para F2, con acuerdo del coordinador sobre tiempos, PPQN, seis capas, note_id y recuperación de cola. No implementa headers, firmware, patrones finales ni aceptación musical. El gate F1 lo cierra el coordinador con baseline, contratos y extracción verificados. Fuentes de requisitos: [PRODUCT](../PRODUCT.md), [MUSIC](../MUSIC.md), [BASELINE](../BASELINE.md), [auditoría musical](../research/music.md). Las decisiones que siguen son diseño de SinteSerrano, no comportamiento ya demostrado del hardware.

## 1. Alcance y propiedad

El motor musical recibe comandos ya ordenados, transporte, snapshots de escala/acorde y semilla; produce eventos de notas con identidad y tiempo, límites de frase y estado consultable. No renderiza DSP, carga muestras, escribe flash, maneja HAL ni lee controles físicos directamente. No asigna memoria ni bloquea durante su trabajo en audio.

Rutas futuras exclusivas: `src/music/**` y `tests/music/**`, sujetas a extracción acordada al cerrar F1. El coordinador posee contratos compartidos, bridge, build, UI y cualquier cambio de `third_party/nachtfahrt/firmware/src/dsp/amb.c`; no habrá edición simultánea del monolito. `seq.c` heredado tampoco se modifica hasta asignación concreta. Audio mantiene su contrato separado. No se trasladan estructuras/buffers internos de un motor entero.

Este contrato preserva R02–R05 y suministra eventos a R03/R07–R10. No declara cumplido ninguno: F2 requiere pruebas y renders; F6 requiere escucha y hardware humanos.

## 2. Dominios de tiempo y resolución

Dos cantidades distintas, ambas enteras sin signo de 64 bits:

- `musical_tick`: posición monotónica del transporte musical, 96 ticks por negra (PPQN 96).
- `audio_frame`: índice monotónico de frame a la frecuencia de **salida** `Fs_out`, común a todos los canales. No son bytes, muestras por canal ni frames a la frecuencia original de un sample.

Ninguna API deduce el dominio por el nombre genérico `timestamp`; el nombre de campo lo declara. El origen común se establece al iniciar sesión: frame0 y tick0; un stop/start musical no rebobina el contador de frames ni reutiliza identidades. Un reposicionamiento explícito exige release de notas y nuevo anclaje; no ocurre por cambiar el compás. Un `uint64_t` semántico no implica lectura/escritura atómica en pi32v2, layout de red ni ABI binaria persistente.

### Alternativas de PPQN y prueba de la elección

| PPQN | Corchea | Seis corcheas | MIDI clock (24/negra) | Tresillo de corchea | Coste/tradeoff conceptual |
|---|---:|---:|---:|---:|---|
| 24 | 12 | 72 | 1 | 4 | Menos pasos, menor precisión para humanización y duraciones cortas. |
| 96, recomendado/acordado | 48 | 288 | 4 | 16 | Subdivisiones requeridas exactas sin adoptar una grilla especialmente densa. |
| 480 | 240 | 1440 | 20 | 80 | Quintillos exactos y más resolución; no exigidos por R02, aumenta la tasa lógica si se itera cada tick. |

96 = 2^5 × 3: negra96, blanca192, negra con puntillo144, corchea48, semicorchea24, fusa12, semifusa6, tresillo de negra32 y tresillo de corchea16 son enteros; 96/24=4 acepta MIDI clock sin fracción. La base común 3 negras = 6 corcheas = 288 ticks expresa 3/4 y 6/8 sin redondeo. No hace falta generar callbacks por cada tick: se puede avanzar entre próximos eventos. Quintillos de negra serían 96/5 y se rechazan en v1, nunca se redondean silenciosamente. PPQN es resolución, no obliga a igual métrica en todos los perfiles.

### Tempo y conversión exacta

Tempo = `bpm_milli` entero (BPM × 1000) más `pulse_unit`: `QUARTER` (96 ticks) o `DOTTED_QUARTER` (144 ticks). Propuesta validable v1: 20.000–300.000 milliBPM; fuera de rango se devuelve error, no clamp silencioso. Son límites de entrada de diseño, no prestaciones físicas medidas. `Fs_out` lo valida audio; música exige 8000–192000 Hz enteros para esta versión y debe aceptar el subconjunto negociado por el dispositivo.

Para un segmento de tempo constante iniciado en `(t0,f0)`, sea `N = Fs_out × 60 × 1000`, `D = bpm_milli × ticks_per_pulse`. El frame ideal del tick `t0+dt` es `f0 + dt × N / D`; se emite en el techo entero (nunca antes del instante ideal). Implementar acumulador cociente/resto o una operación comprobada, no `dt*N` sin detectar overflow. En el rango propuesto `N ≤ 11520000000` y `D ≤ 43200000`, ambos caben en uint64; los contadores absolutos y sumas igualmente se verifican. El resto se conserva entre bloques. Las fases fraccionarias se transportan entre segmentos de tempo mediante representación racional/phase accumulator comprobada; no se redondea un tick o un bloque para usarlo como siguiente origen. El error respecto de la fase ideal acumulada es menor de un frame; no debe crecer con la cantidad de bloques o cambios.

Ejemplo a 48000 Hz: 120 BPM negra da 250 frames/tick; el ciclo de seis corcheas dura 72000 frames = 1,5 s. A 80 BPM negra con puntillo, 144 ticks/pulso dan también 250 frames/tick: 288 ticks duran 1,5 s, con dos pulsos. A 120 BPM negra con puntillo, el ciclo dura 48000 frames = 1 s. BPM numéricamente igual no significa igual duración si cambia la unidad.

## 3. Métrica, perfiles, acentos y libre

El transporte conserva separados `meter`, `pulse_unit`, `bpm_milli`, longitud de patrón por capa y longitud de frase. No inferir métrica desde el largo del lead.

| Métrica | Largo | Índices de corchea fuertes | Ticks fuertes relativos | Pulsos métricos |
|---|---:|---|---|---|
| 3/4 | 288 ticks | 0, 2, 4 | 0, 96, 192 | Tres negras |
| 6/8 | 288 ticks | 0, 3 | 0, 144 | Dos negras con puntillo |

Los seis índices son `0..5`, con paso48. El tick288 inicia el siguiente compás y equivale a índice0 de ese compás. El acento es un dato de peso del perfil, no fuerza seis ataques ni define por sí solo una zamba/chacarera. Cruce métrico: dos capas pueden usar simultáneamente las máscaras anteriores con el mismo ancla y largo; no mueve el reloj ni suma compases extra. Tresillo se expresa por división ternaria de una duración; 6/8 no implica aplicar tresillos a toda nota.

`FREE` conserva tick y tempo para duraciones, sincronía y memoria; no publica eventos BAR/BEAT ni cuantiza automáticamente los ataques manuales a un compás. Tiene una ventana explícita de frase de 288 ticks para cierre/variación cuando un algoritmo necesite una referencia, denominada ventana y nunca compás. Su largo será configurable con validación. Volver desde libre a métrica se hace al comienzo de la próxima ventana y crea nuevo ancla de compás; no corta notas.

Zamba, chacarera, vidala, baguala, huayno y libre tendrán identificadores estables. Cada perfil declara explícitamente métricas admitidas, unidad de tempo, patrones/acento y fraseo; un perfil puede admitir otro ciclo/métrica en versión posterior. V1 no asigna por conjetura la misma métrica ni una cifra de BPM a todos; la atribución estilística y los presets se aprueban por escucha y referencias musicales registradas en F2/F4. La infraestructura F2 puede probar perfiles sintéticos 3/4, 6/8 y libre sin rotularlos como estilos auténticos.

## 4. Cambios seguros y retiming

Música mantiene futuros eventos automáticos y gates en ticks; usa el mapa/helper temporal del bridge, propiedad del coordinador, para convertir y entregar únicamente los que caen en el bloque de audio `[first_frame, first_frame + frame_count)`. No hay dos conversiones temporales independientes. Ese bloque queda comprometido: no se edita, duplica, retrasa ni cancela desde el productor. Ningún cambio exige una cola de muchos compases precalculados en frames.

1. El bridge entrega comandos ordenados al comienzo del bloque con `command_seq` y `requested_tick`/cuantización explícitos. Música calcula `effective_tick` y lo devuelve para UI/log. Un comando tardío se difiere al primer límite permitido no comprometido y registra `late_command`, no reescribe el pasado.
2. Tempo se aplica en el próximo pulso de la unidad **actual**, o en un tick exacto solicitado si está fuera de lo comprometido y autorizado por el tipo de comando. Cambiar la unidad conservando duración de negra es una operación distinta de conservar el número BPM: el comando declara una de ambas políticas. Una operación de cambio normal recibe BPM y unidad nuevos explícitos.
3. Métrica se aplica al próximo comienzo de compás actual; desde libre, próxima ventana. Conserva tick absoluto, gates y notas activas; reinicia solo la fase de compás/patrones que declaren seguimiento métrico. Los patrones de largo independiente conservan su fase salvo reinicio explícito.
4. El futuro no comprometido se vuelve a convertir bajo el mapa de tempo nuevo. Los note-off pendientes en ticks de notas activas permanecen en su tick de gate, incluso al cambiar métrica; no se pierden al regenerar patrones. Sus frames cambian con el tempo nuevo. Un note-off ya comprometido conserva su frame. Notas manuales liberadas por el usuario producen off en el primer frame permitido y no esperan pulso ni compás.
5. El cambio de Fs_out es renegociación del bridge/audio: parar nuevas notas, liberar activas, vaciar con protocolo y establecer nueva sesión/anclaje. El sample rate original de una muestra no cambia el reloj musical ni sus timestamps.

Invariantes: no frame retrocede, no off antecede a su on, no cambio crea notas huérfanas; un gate positivo puede exigir `off_frame >= on_frame+1`. Desbordar tick/frame devuelve error y parada segura; nunca wrap. El sincronismo MIDI externo y pérdida de clock quedan como extensión versionada, no requisito ya implementado de F2.

## 5. Escalas, teclado y snapshot estable

Escala inmutable = `scale_id`, `revision`, raíz MIDI `0..127`, lista ascendente de clases relativas únicas `0..11`, cardinalidad `1..12`. Modos requeridos: mayor `[0,2,4,5,7,9,11]`; menor natural `[0,2,3,5,7,8,10]`; menor armónica `[0,2,3,5,7,8,11]`; dórica `[0,2,3,5,7,9,10]`; mixolidia `[0,2,4,5,7,9,10]`; frigia `[0,1,3,5,7,8,10]`; pentatónica mayor `[0,2,4,7,9]`; pentatónica menor `[0,3,5,7,10]`. No usar números de enum dependientes del orden de una tabla mutable.

Compatibilidad obligatoria: conservar también Lidia `[0,2,4,6,7,9,11]` y todo soporte de escalas existente en el baseline. Los IDs ya persistidos conservan exactamente su significado; menor armónica se agrega con un ID nuevo, sin renumerar Lidia ni ninguna escala/proyecto existente. La extracción/F2 incluye prueba de lectura de fixtures de proyectos del baseline y verificación de sus IDs antes de adoptar una tabla nueva. La lista de ocho modos requeridos por producto no autoriza quitar Lidia ni otra capacidad actual.

Para índice de blanca firmado `k` respecto de la blanca raíz y cardinalidad `n`: `pitch = root_midi + 12 × floor(k/n) + intervals[mod_floor(k,n)]`. El módulo es `0..n-1`, incluso para k negativo. Si pitch no está en0..127, se devuelve RANGE y no hay note-on; no se clampa a una nota ajena a escala. Los generadores eligen entre candidatos válidos dentro del rango de capa; no envuelven octavas accidentalmente.

La frase manual toma snapshot de escala al primer key-down y lo conserva hasta cierre de frase, incluidas pausas breves. Cada key-down registra `key_id → note_id/pitch/snapshot`; key-up usa esa identidad, jamás recalcula según acorde o escala actual. Una nueva escala solicitada durante la frase queda pendiente para la siguiente; la UI debe mostrar el estado pendiente mediante el contrato del coordinador. La misma regla de snapshot por frase aplica al generador; una nota ya sonando no se reafina por cambiar acorde.

Las negras producen comandos FX identificados, sin eventos de pitch en modo escala. Cambiar a cromático es explícito y observable; se aplica al cerrar frase para no alterar el mapeo durante interpretación. En cromático se permiten las doce clases y se muestra el modo. La asistencia de acorde v1 afecta elecciones del acompañamiento/generador y resolución de tensiones; no remapea las blancas. Cambio de acorde no implica cambio de escala. Transposición y octava son comandos explícitos sujetos a snapshot/rango.

## 6. Frase, memoria, PRNG y prioridad manual

Unidad de memoria: secuencia ordenada de notas (intervalo/grado relativo, velocity, offset/gate en ticks) y descansos explícitos. V1 propone hasta16 entradas por motivo, cuatro slots (tema + tres ideas) y captura de hasta1536 ticks (16 negras, equivalente temporal al límite heredado de64 semicorcheas). Son límites algorítmicos de diseño, no mediciones de RAM ni presupuesto aprobado. Captura válida exige al menos tres note-on distintos aceptados y un silencio registrado; nota repetida cuenta como nota, duplicación del mismo comando no. No se inventa pausa si el usuario mantiene teclas. Sin tecla sostenida durante192 ticks (dos negras) se cierra frase por defecto; ese umbral es duración musical, no una constante del compás. Cierre manual explícito también es posible. Un motivo que excede límites se marca TRUNCATED y no reemplaza el tema válido sin una política visible; propuesta v1: descartarlo conservando el tema anterior.

El generador devuelve ritmo reconocible, respuesta compatible con escala snapshot y variación acotada; debe permitir reaparición del tema. Acabar en raíz/quinta puede ser regla del perfil, no garantía estética ni regla obligatoria para toda respuesta. R05 precisa escenarios y escucha: contar tres notas no prueba memoria musical satisfactoria.

La interpretación manual tiene prioridad sobre los nuevos ataques automáticos de lead desde el frame de su primer on. Se liberan voces automáticas de lead de forma controlada; los nuevos ataques automáticos de ese lead se suprimen mientras haya teclas sostenidas o no se cierre la frase manual. Las demás capas siguen acompañando salvo mute/solo. La respuesta puede comenzar tras el cierre y pausa correspondiente; nunca encima de una tecla sostenida por una decisión probabilística. Si faltan voces, audio admite manual antes que automática según su política medida, pero no roba identidad ni omite la liberación de una voz robada: debe comunicarla al ledger musical/bridge.

Determinismo: mismos versión de algoritmo/escena, seed, snapshots, comandos aceptados ordenados y anclajes temporales producen exactamente la misma lista canónica de eventos musicales, independiente del tamaño de bloque y del render host/WASM. Los frames coinciden al usar Fs_out/mapa de tempo iguales. El PRNG no usa tiempo de pared, float dependiente de plataforma ni memoria no inicializada.

Propuesta PRNG F2: xorshift32 con operaciones uint32 definidas `(x ^= x<<13; x ^= x>>17; x ^= x<<5)`. Semilla cero se sustituye por `0x6D2B79F5`. Cada capa tiene stream separado: estado inicial `seed XOR salt[layer]`, cero sustituido igual; salts v1 `{0x9E3779B9,0x3C6EF372,0xDAA66D2B,0x78DDE6E4,0x1715609D,0xB54CDA56}` en orden de IDs. Registrar versión; esto no es PRNG criptográfico. La conversión a rango usa rechazo para evitar sesgo de módulo. Consumo de aleatoriedad depende de decisiones lógicas, no de número de bloques, mute ni admisión de voz; una capa muteada avanza su estado musical para conservar posición al volver. Mutear no consume eventos de otra capa.

Humanización propuesta: offset firmado máximo3 ticks en ataques automáticos, sin mover anclas métricas; límite efectivo = menor de3 y lo que impida cruzar el comienzo/fin de ventana o invertir ataques/off. Gate nunca ≤0 ni pitch fuera del rango. Se conserva la posición nominal para medir deriva. Valores y percepción son ajustables tras render/escucha; ninguna humanización afecta note-off manual o reloj maestro.

## 7. Seis capas, identidad y note-off

| ID estable | Nombre interfaz español | Función |
|---:|---|---|
| 0 | Drone | Sostenido/armonía, independiente |
| 1 | Cuerdas 1 | Secuencia/acompañamiento |
| 2 | Cuerdas 2 | Segunda secuencia independiente |
| 3 | Percusión | Percusión independiente de Cuerdas 2 |
| 4 | Lead | Melodía/manual/respuesta |
| 5 | Paisaje | Atmósfera/eventos sostenidos |

No son los bits heredados de EN_M_* ni una promesa de seis nuevas voces simultáneas. Timbres, patches/sample_id, polifonía física y asignación de buffers los acuerda audio/coordinador con evidencia. Todas las capas admiten volumen, mute y solo independientes. Ganancia normalizada entera0..65535; audio suaviza cambios. Volumen0 no sustituye mute: el ledger todavía libera las notas.

`audible(layer) = !mute[layer] && (solo_mask == 0 || bit(layer, solo_mask))`. Mutear o perder audibilidad por solo impide nuevos on y libera las notas de esa capa; no mata otras capas. Reabrir no resucita notas retenidas ni retrigger automático de teclas sostenidas: exige próximo ataque musical o nuevo key-down. Estado/PRNG de acompañamiento sigue avanzando. Panic global libera todo, cancela gates pendientes, preserva seed/escena salvo reset explícito.

Una instancia de voz **lógica** recibe `note_id` uint64 no cero, asignado por un único dueño del ledger musical/bridge, monotónico en la sesión y nunca reutilizado por pitch. Acorde de tres notas tiene tres note_id; dos on del mismo pitch tienen IDs distintos. Su off conserva los datos del on para diagnóstico, pero audio busca la voz únicamente por `(epoch, note_id, layer_id)`, nunca por pitch/source. Se procesa exactamente una vez; off duplicado o desconocido es diagnóstico idempotente, nunca libera otra voz con el mismo pitch. Instrumento percusivo también tiene off explícito de gate lógico aunque el audio sea one-shot. Rollover no se permite: parada segura antes de agotar IDs y nueva sesión con audio sin voces.

Evento de salida semántico mínimo: `{audio_frame, note_id, kind:ON|OFF, layer_id, source:MANUAL|AUTO, pitch_midi, velocity}`; ON exige velocity1..127, OFF lleva0. `epoch` y `event_order` pertenecen al sobre del bridge. Si el contrato compartido incluye `pitch_cents` firmado para afinación, música emite0 por defecto y audio aplica la afinación del timbre/sample por separado; no cambia la pertenencia a la escala ni el note_id. Ganancia, FX, escala/acorde y transporte viajan como comandos/snapshots separados, no sobrecarga de velocity/pitch. La representación C y la serialización se definirán una vez por coordinador; nunca memcpy de un struct al cable/flash.

Orden total para igual frame: control de release/panic primero, OFF antes de ON y ON manual antes de automático; luego `command_seq` y `note_id` ascendentes. El bridge asigna `event_order` para codificar ese orden total; audio consume `(audio_frame,event_order)`, sin volver a ordenar con un criterio distinto. Un evento no llega tarde por un orden distinto entre renderizadores. Audio mantiene ledger de voces físicas y notifica rechazo/robo; la nota lógica rechazada se marca inaudible y su off posterior es seguro/idempotente. El límite de notas lógicas activas será negociado y comprobado antes de admitir un on: no se ocupa memoria ilimitada ni se roba manual silenciosamente.

## 8. Colas, overflow y sincronización

No se fija capacidad de cola ni voces sin medida de tamaño de bloque, densidad, CPU/stack y memoria. El coordinador fijará una capacidad acotada y los tests la saturarán. El productor publica eventos de forma completa mediante bridge SPSC/snapshot acordado; no se asume atomicidad uint64, ni el productor modifica índices del consumidor. No se omite un off para hacer espacio a un on.

Protocolo acordado de recuperación:

1. Si no se puede publicar un evento necesario, detener publicaciones musicales de ese epoch, incrementar contador de overflow y solicitar ALL_OFF por mailbox de control32 fuera de la cola normal. El mailbox y ack usan primitivas32/memoria acordadas, no un uint64 atómico supuesto.
2. Consumidor detecta solicitud al límite de bloque, libera todas las voces, descarta por sus propios índices los eventos pendientes del epoch anterior y confirma ack. Ningún evento viejo puede volver a iniciar sonido.
3. Productor observa ack, limpia su ledger de notas comprometidas, cancela gates viejos y comienza nuevo epoch. Reconciliar teclas físicamente sostenidas mediante snapshot de entrada: política v1 sin reataque automático, marcar sueltas a efectos de audio y esperar key-up/key-down; no capturarlas como nuevo motivo. Si se desea reataque, será otro comando explícito de usuario y nueva identidad.
4. Mientras no haya ack, no se publican notas; se conserva estado de controles y el error es observable. Wrap del epoch exige cola/voces confirmadas vacías y reinicio de sesión; no comparar generations con aritmética ambigua ni volver a aceptar un epoch viejo.

Stop normal usa releases ordenados y detiene generación; panic/overflow usa el canal independiente aunque la cola esté llena. No se realizan esperas activas, malloc, IO ni logging bloqueante en callback. El tamaño/alineación/atomicidad exactos del mailbox, flags, acknowledgements y barreras de memoria son propiedad del coordinador; la seguridad semántica de esta sección es obligatoria para esa implementación.

## 9. Entradas, salidas y firmas C99 futuras

Entradas válidas: configuración versionada con Fs_out/capacidades; transporte; seed/algoritmo; escenas y snapshots acotados; comandos manuales key-down/up con identificador estable y secuencia; mute/solo/ganancia; tempo/métrica/escala pendientes. Se valida rango antes de alterar el estado. Salidas: eventos ON/OFF; cambios/bar/beat/subdivisión de métrica; comienzo/fin de frase; snapshot consultable con revisión, tick, mapa temporal y comandos efectivos; diagnósticos acotados de overflow, late, rango, truncamiento y rechazo.

Las siguientes firmas son **boceto para revisión**, no headers creados ni nombres ABI congelados. Los tipos opacos serán definidos por coordinador con audio. `MusicFrameBlock` usa uint64 first_frame y uint32 frame_count; todos los conteos/capacidades están explícitos. Contextos y buffers son provistos por el llamador, con tamaño/alineación obtenido de API acordada, sin heap del render. La consulta futura `ss_music_state_requirements` devuelve `bytes` y `alignment` para una configuración validada; alignment es positivo y potencia de2. El llamador reserva y alinea ese almacenamiento antes de iniciar audio y entrega el estado al inicializador. No hay malloc ni consulta de requisitos dentro del callback. El coordinador define el tipo compartido `ss_memory_requirement_t`, las reglas de lifetime y el error para configuración/tamaño/alineación inválidos; no se fijan cifras sin build y medición.

```c
/* Declaraciones conceptuales C99; no implementación ni struct on-wire. */
MusicResult ss_music_state_requirements(const MusicConfig *config,
                                       ss_memory_requirement_t *out);
MusicResult music_init(MusicContext *ctx, const MusicConfig *config);
MusicResult music_command(MusicContext *ctx, const MusicCommand *command,
                          MusicCommandAck *ack);
MusicResult music_process_block(MusicContext *ctx, const MusicFrameBlock *block,
                               MusicEventSink *bridge_sink);
MusicResult music_map_white(const MusicScaleSnapshot *scale, int32_t white_index,
                           uint8_t *pitch_midi);
MusicResult music_snapshot(const MusicContext *ctx, MusicSnapshot *out);
```

`music_command` y `music_process_block` son llamados por un único dueño en el mismo contexto de ejecución; UI no llama concurrentemente: encola vía bridge. `MusicEventSink` no ejecuta código arbitrario bloqueante: ofrece publicación acotada y canal de recuperación. `music_snapshot` se ejecuta por el dueño y publica copia consistente; no habilita lecturas concurrentes de campos64. `MusicResult` distingue OK, INVALID/RANGE, CAPACITY, LATE_DEFERRED, RESET_PENDING y COUNTER_EXHAUSTED; cada no-OK deja ack/diagnóstico definido, sin estado parcialmente publicado. Al fallar init queda no iniciable hasta configuración válida.

No se promete tamaño binario del contexto, latencia ni cantidad de eventos por bloque aquí. Antes de F2 el coordinador define tipos compartidos y límites de entrada exactos de escenas/capas; antes de integrar se mide memoria, tiempo de peor bloque y cero underruns con esa capacidad. Nuevas decisiones se versionan; no se cambia el significado de un ID existente.

## 10. Matriz de aceptación futura

Son pruebas **por implementar/ejecutar en F2**, no resultados. Registrar comando completo, SHA, entorno, salida y fallos; conservar eventos canónicos/renders y recursos medidos. Este contrato se puede revisar documentalmente sin toolchain C local.

| ID | Entrada/escenario | Oráculo exigido |
|---|---|---|
| M01 | Tablas PPQN, 3/4 y6/8 por10000 compases | Largo288; acentos exactos96/192 o144; seis índices0..5; ningún tick omitido/extra. |
| M02 | 20/120/300 BPM, ambas unidades; Fs_out8000/44100/48000/192000; bloques1/31/64/127/256 | Conversión racional de referencia; error <1 frame; eventos idénticos al cambiar bloques, duración de ejemplo exacta. |
| M03 | Tempo cambia repetidamente; cambio métrica a mitad de nota y libre↔métrica | Ack efectivo correcto; ningún off perdido; futuros retimados, comprometidos intactos; error de fase no acumulativo. |
| M04 | 3/4 y6/8 cruzados con secuencias de diferente largo | Ancla común, acentos por capa distintos; ninguna capa cambia el compás global. |
| M05 | FREE y vuelta a6/8 | No BAR/BEAT en libre; manual sin cuantización; vuelta en ventana declarada, gates preservados. |
| M06 | Ocho escalas requeridas + Lidia baseline ×12 tónicas × todas las blancas/rangos válidos, k negativo y límites MIDI; proyectos del baseline | Fórmula de grado exacta; pertenencia a escala; RANGE fuera0..127 sin clamp; negras sin pitch en modo escala. IDs heredados y significado de proyectos intactos; menor armónica usa ID nuevo. |
| M07 | Cambiar acorde/escala/octava/cromático durante frase manual y tecla sostenida | Snapshot estable; cambio diferido visible; key-up libera ID original; nueva frase usa nuevo snapshot. |
| M08 | Tres o más notas, descanso, cierre192 ticks, respuesta, tema y variación con seed fija | Captura válida y pausa explícita; respuesta no encima de tecla; tema reaparece según regla; intervalo/rango válidos. Escucha humana aparte. |
| M09 | Seed0 y seeds fijas; render host/WASM; variación de bloques/mutes/rechazos audio | Misma lista canónica con mismos comandos; streams independientes; mute no desplaza RNG de otras capas. |
| M10 | Dos notas iguales superpuestas, acorde, off duplicado, robo/rechazo y stop | Identidades únicas; off correcto/idempotente; ledger lógico/físico reconciliado; cero huérfanas. |
| M11 | Cada mute/solo/ganancia y combinaciones en seis capas | Máscara audible exacta; solo/mute liberan únicamente capas afectadas; unmute no resucita notas. Percusión realmente independiente. |
| M12 | Saturación con off debido, mailbox solicitado, ack tardío y epoch viejo | ALL_OFF funciona lleno; productor no toca índice consumidor; ningún ataque viejo tras ack; teclas sostenidas no reatacan. |
| M13 | Datos inválidos, límite de16 entradas/1536 ticks, contadores próximos a UINT64_MAX; consulta/reserva de estado | Error observable sin corrupción; tema previo conservado; sin wrap ni memoria ilimitada. Requisitos bytes/alignment reproducibles por configuración; alignment potencia de2; memoria insuficiente/desalineada rechazada antes del audio, sin heap en callback. |
| M14 | Humanización extrema ±3 y gate mínimo | Orden/gates válidos, anclas sin deriva, notas dentro de rango; resultado repetible. |
| M15 | Renders2–5 min de escenas aprobadas + continuidad60 min | Audio medible sin huérfanas/bloqueo/silencios no previstos; revisión musical humana explícita y presupuesto físico separado. |

M01–M14 pueden usar timbres sintéticos/fixtures originales sin incorporar grabaciones privadas ni assets de licencia ambigua. M15 no constituye aprobación hasta escuchar y documentar. No se incorporan a este contrato las tablas creativas/aires de AISLING como identidad argentina.

## 11. Registro de entrega y pendientes

Archivo propio: `docs/contracts/music.md`, copia aislada local `.local/f1-music/docs/contracts/music.md`. Rama de entrega: `codex/f1-music`, basada en el SHA remoto declarado arriba, sin merge a develop/main. El SHA del commit y verificación del diff se reportan al coordinador después de publicar; no se escribe un SHA autorreferente ficticio en este archivo.

Acuerdo previo de interfaz recibido del coordinador en esta tarea: PPQN96, dominios64 separados, milliBPM/unidad, IDs de capas, note_id de dueño único; mailbox32+ack y bloqueo de epoch viejo; Fs_out; escala estable durante frase; ningún off perdido al retimar. No se asume atomicidad64 ni capacidad presupuestada.

Pendientes de cierre F1: coordinador unifica tipos/ABI interna y bridge con audio, fija protocolo mailbox/capacidad tras presupuesto, asigna extracción mínima y prueba paridad sin cambio funcional. F2 implementa pruebas M01–M14 y el motor en rutas exclusivas; patrones folklóricos, presets y satisfacción R05 se revisan musicalmente. No se implementa F2 ni se flashea desde esta entrega.

Siguiente acción concreta: revisión cruzada del coordinador/sample_audio sobre este contrato y el de audio; registrar cualquier divergencia temporal/cola en el contrato compartido antes de crear headers o modificar amb.c. STATUS y decisiones compartidas los actualiza únicamente el coordinador.
