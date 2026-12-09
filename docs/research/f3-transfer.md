# F3 — Transferencia de muestras por bloques: SSXF v1.0 (modelo de host)

Fecha: 2026-12-09. Responsable: sample_audio. Rama `ss/f23-audio`, base `e5332cc`. Estado: **propuesta F3 probada en host**, no ABI física adoptada. No asigna comandos SysEx/USB, empaquetado 7 bits ni endpoints: eso sigue siendo del coordinador ([contrato](../contracts/audio-storage-editor.md#transferencia-lógica-v1-y-límites-de-wire)). Cubre el requisito de [SAMPLER](../SAMPLER.md#persistencia-y-usb): bloques con ACK, CRC, cancelación, reintentos limitados, estado, verificación final y commit atómico que conserva la muestra anterior (R06/R12), sobre el almacén simulado de [f3-store](f3-store.md).

Implementación: receptor C11 [`src/transfer/ss_sample_transfer.{h,c}`](../../src/transfer/ss_sample_transfer.h), emisor JS [`web/editor/transfer.mjs`](../../web/editor/transfer.mjs), pruebas [`tests/transfer/test_sample_transfer.c`](../../tests/transfer/test_sample_transfer.c) y [`tests/web/transfer.test.mjs`](../../tests/web/transfer.test.mjs), vectores dorados [`tests/transfer/vectors.txt`](../../tests/transfer/vectors.txt).

## Diferencias con el envelope de 40 B del contrato F1

El contrato proponía un envelope de 40 B con `transaction_id` de 16 B y dos CRC. SSXF usa cabecera de 16 B + CRC final de 4 B: sesión `uint32` elegida por el host (no cero), un único CRC de marco que cubre cabecera y payload, y el CRC de bloque dentro del payload CHUNK. Motivo: menos sobrecarga en un transporte SysEx de 7 bits (≈20 B por marco frente a 40) y una sola regla de integridad del marco. El manifest viaja binario dentro de BEGIN; el JSON canónico del contrato sigue siendo la representación editorial. El coordinador decide cuál adopta; los vectores permiten comparar.

## Marco

Todos los enteros little-endian, escritos y leídos campo a campo; sin `memcpy` de structs, sin padding, sin endian nativo.

| Offset | Campo | Regla |
|---|---|---|
| 0 | version_major u8 | 1. Otro valor → NAK VERSION |
| 1 | version_minor u8 | 0. Mayor que el del receptor → NAK VERSION |
| 2 | type u8 | tabla de tipos; desconocido → NAK TYPE |
| 3 | flags u8 | 0; otro → NAK FRAME |
| 4 | session u32 | 0 sólo en HELLO/STATUS; BEGIN exige ≠ 0 |
| 8 | seq u32 | BEGIN=0, CHUNK 1..N, FINISH N+1; respuestas hacen eco |
| 12 | payload_len u16 | longitud total del marco = 16 + len + 4 |
| 14 | reserved u16 | 0; otro → NAK FRAME |
| 16 | payload | `payload_len` bytes |
| 16+len | frame_crc32 u32 | CRC-32/ISO-HDLC de bytes [0, 16+len) |

CRC: polinomio reflejado 0xEDB88320, init y xorout 0xFFFFFFFF; `"123456789"` → 0xCBF43926 (vector `crc.123456789`). El receptor valida longitud total (≤ `SS_XFER_MAX_FRAME` = 1060 B), coherencia `payload_len` y CRC **antes** de leer cualquier campo. Un marco dañado recibe NAK FRAME con sesión y seq en 0 (no se confía en el eco).

## Mensajes

| Tipo | Dirección | Payload |
|---|---|---|
| 0x01 HELLO | host→equipo | vacío → CAPS |
| 0x02 BEGIN | host→equipo | manifest, 64 B fijos + nombre |
| 0x03 CHUNK | host→equipo | offset u64, frames u16, reserved u16=0, crc32 u32 de los datos, datos PCM16 LE (2·frames B) |
| 0x04 FINISH | host→equipo | frame_count u64, total_crc32 u32, reserved u32=0 (16 B) |
| 0x05 CANCEL | host→equipo | vacío |
| 0x06 STATUS | host→equipo | vacío → STATUS_REPLY |
| 0x80 ACK / 0x81 NAK | equipo→host | 16 B: request_type u8, code u8, state u8, 0, next_seq u32, value u64 |
| 0x82 CAPS | equipo→host | 32 B: major u8, minor u8, formats u8 (bit0 PCM16 mono), max_name_bytes u8, max_chunk_frames u16, retry_limit u16, min_rate u32, max_rate u32, max_frames u64, timeout_ticks u32, reserved u32 |
| 0x83 STATUS_REPLY | equipo→host | 40 B: state u8, last_code u8, consecutive_failures u16, session u32, next_seq u32, reserved u32, written_frames u64, total_frames u64, active_generation u64 |

`value` de ACK/NAK: BEGIN/CHUNK → siguiente offset esperado en frames; FINISH → generación publicada; CANCEL → generación activa; NAK GENERATION → generación activa real.

BEGIN (offsets dentro del payload): asset_id 16 B en 0; expected_generation u64 en 16 (compare-and-swap; 0 = vacío); frame_count u64 en 24; loop_start u64 en 32; loop_end u64 en 40; sample_rate u32 en 48; total_crc32 u32 en 52 (CRC de los bytes PCM16 LE completos, igual que `ss_sample_store_crc_pcm16`); root_cents i16 en 56; format u8 en 58 (1 = PCM16 mono); tonal_mode u8 en 59 (0 pitched, 1 unpitched); loop_mode u8 en 60 (0 off, 1 forward); root_midi u8 en 61 (0..127, o 0xFF si unpitched); name_len u8 en 62; reserved u8 = 0 en 63; nombre UTF-8 desde 64. Longitud exacta = 64 + name_len.

Validación BEGIN, toda antes del primer efecto en el almacén: formato; `0 < frame_count ≤ max_frames`; tasa dentro de CAPS (y 8000..192000 del almacén); pitched exige raíz ≤127 y cents −99..99; unpitched exige raíz 0xFF y cents 0; loop off exige start=end=0; forward exige `start < end ≤ frame_count` y `end − start ≥ 2` (comparaciones por resta, sin overflow); nombre 1..max_name_bytes de UTF-8 válido sin controles C0/C1, sin overlongs ni surrogates. Luego `ss_sample_store_begin` decide NO_SPACE (candidato + anterior), BUSY (banco retenido por una voz) y GENERATION (CAS).

## Códigos

0 OK, 1 DUPLICATE, 2 FRAME, 3 VERSION, 4 TYPE, 5 LENGTH, 6 STATE, 7 SESSION, 8 LIMIT, 9 NAME, 10 LOOP, 11 FORMAT, 12 CHUNK_CRC, 13 ORDER, 14 CONFLICT, 15 TOTAL_CRC, 16 NO_SPACE, 17 BUSY, 18 GENERATION, 19 STORE, 20 ABORTED, 21 TIMEOUT, 22 CANCELLED, 23 ALREADY_COMMITTED, 24 INCOMPLETE, 25 DISCONNECTED. Los mensajes en español para la UI están en `CODE_MESSAGES` de `transfer.mjs`.

## Semántica del receptor

Estados: IDLE, RECEIVING, NEEDS_RECOVERY (sólo tras un corte simulado). Dueño único, sin heap, sin reloj: el tiempo llega por `ss_sample_transfer_tick(elapsed)`.

- **Orden**: stop-and-wait estricto. CHUNK exige `seq == next_seq` y `offset == written`; si no, NAK ORDER con el offset esperado. No se aceptan huecos ni bloques adelantados.
- **Duplicados**: el último CHUNK aceptado repetido con igual offset, frames y CRC → ACK DUPLICATE sin reescribir. Misma seq con otro contenido → NAK CONFLICT. BEGIN idéntico de la misma sesión → ACK DUPLICATE; BEGIN distinto → CONFLICT; BEGIN de otra sesión mientras recibe → NAK STATE. FINISH repetido de la sesión ya publicada → ACK DUPLICATE con la misma generación (ACK perdido).
- **Reintentos**: cada fallo recuperable en RECEIVING (FRAME, LENGTH, LIMIT de bloque, CHUNK_CRC, ORDER, CONFLICT, INCOMPLETE, VERSION/TYPE) y cada duplicado suma a `consecutive_failures`; el progreso lo pone en 0. Al superar `retry_limit` el receptor aborta, conserva la generación anterior y responde NAK ABORTED. NAK SESSION (otra sesión) no consume reintentos de la sesión dueña.
- **Timeout**: `tick` acumula ticks desde el último marco válido de la sesión; al alcanzar `timeout_ticks` aborta (last_code TIMEOUT, `SS_XFER_EVENT`).
- **CANCEL**: en RECEIVING aborta y responde ACK con la generación activa. Sin transferencia: ACK idempotente. Si la sesión ya publicó: NAK ALREADY_COMMITTED; nunca finge rollback.
- **Desconexión**: `ss_sample_transfer_disconnect` aborta lo no publicado (DISCONNECTED).
- **FINISH**: exige seq final, frame_count y CRC iguales a BEGIN (si no, CONFLICT) y todos los frames (si no, INCOMPLETE). Luego `verify` + `commit` del almacén. CRC total distinto → abort, NAK TOTAL_CRC. Sólo el ACK de FINISH (o STATUS con generación nueva) significa "guardado".
- **Corte durante commit**: si el almacén devuelve CUT, `process` devuelve `SS_XFER_CUT` sin respuesta (equivale a perder energía). Hasta `ss_sample_transfer_recover` sólo STATUS responde. `recover` llama `ss_sample_store_reset`: la generación activa es la anterior íntegra o, si el corte fue tras publicar, la nueva íntegra. El host reconcilia por STATUS (`active_generation` ≠ expected ⇒ publicada).
- **Muestras en uso**: el almacén rechaza escribir sobre un banco con lectores (BUSY); la voz sigue leyendo su generación intacta.

## Emisor web

`sendSample({ transport, wave, meta, session, maxChunkFrames, retryLimit, signal, onProgress })`: HELLO → CAPS; bloque = mín(pedido, CAPS, 512); reintentos = mín(pedido, CAPS). Reintenta ante excepción del transporte (timeout), respuesta dañada, NAK FRAME/CHUNK_CRC/LENGTH o respuesta de otra petición. Otros NAK se propagan como `TransferError` con código y mensaje. Cancelación por `AbortSignal` → CANCEL. Al fallar tras BEGIN envía CANCEL de cortesía. Si se agotan reintentos en FINISH consulta STATUS antes de afirmar nada. uint64 siempre BigInt. `manifestFromWave` arma el manifest desde la salida de `parseWave`.

## Vectores dorados y paridad

`tests/transfer/vectors.txt` se genera con `test_sample_transfer --write` (determinista: PCM `(i·5381 mod 65536) − 32768`, 12 frames, bloques de 8, sesión 0x53530001, nombre `Vidala ñ`, loop [2,12), raíz 69, −12 cents). Contiene pares petición/respuesta: hello, begin, chunk1 con CRC malo y su NAK, chunk1, chunk2, finish, status, cancel y el CRC de verificación. El test C regenera en memoria y exige igualdad exacta con el archivo; el test Node exige que el emisor produzca los mismos bytes, decodifica las respuestas del receptor C y ejecuta `sendSample` contra un transporte que sólo responde con esos bytes.

## Evidencia (host, no hardware)

Entorno: WSL Ubuntu-24.04, gcc 13.3.0; Windows, Node 24.19.0. Commits `e44a623` (receptor) y `be2cbd7` (emisor).

```
gcc -std=c11 -g -Wall -Wextra -Wpedantic -Werror -O2 -Isrc/storage -Isrc/transfer \
  src/storage/ss_sample_store.c src/transfer/ss_sample_transfer.c tests/transfer/test_sample_transfer.c -o test_sample_transfer
./test_sample_transfer
  fuzz: iterations=100000 malformed_replies=0 commits=483 seed=0x5353584600000001
  sizeof: ss_sample_transfer_t=1336 ss_xfer_manifest_t=96 ss_sample_store_t=336 max_frame=1060 max_response=60
  transfer: groups=14 checks=813 failures=0
mismo con -O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all: idéntico, rc=0
./test_sample_transfer --write /tmp/v.txt && cmp /tmp/v.txt tests/transfer/vectors.txt   → idénticos
node --test tests/web/transfer.test.mjs   → 14 pass, 0 fail
node --test tests/web/*.test.mjs          → 58 pass, 0 fail
```

Grupos C: crc, api, happy, crc-retry, retries, order, limits, version, cancel, disconnect (cada etapa + timeout), cuts (AFTER_BEGIN, AFTER_WRITE ×2, AFTER_VERIFY, AFTER_RECORD, AFTER_PUBLISH, AFTER_ABORT), in-use, vectors, fuzz (100k marcos mutados: bit flips, bytes, cabecera, truncado/extensión; la mitad con longitud y CRC rehechos para llegar al parser profundo; ticks/desconexión/subidas válidas intercaladas).

## Presupuesto

`sizeof(ss_sample_transfer_t)` = 1336 B en x86-64 host; 1024 B son el scratch PCM de `SS_XFER_MAX_CHUNK_FRAMES` = 512 frames (bajar el techo reduce el estado 2 B/frame). Respuesta máxima 60 B; marco máximo 1060 B (512 frames). No es medida del target pi32v2 (punteros de 4 B, alineación distinta): pendiente medir con el toolchain y mapa ELF. Bloque por defecto propuesto: 256 frames (512 B de datos, 548 B de marco) hasta medir el SysEx real.

## Riesgos y pendientes

- ~~El almacén persiste sólo generación, frames, tasa y CRC~~. Resuelto por A09-manifest: el registro v2 persiste asset_id, nombre, raíz/cents, loop y formato, y `ss_sample_transfer_committed` lo lee del almacén ([f3-manifest-v2](f3-manifest-v2.md)). El layout v2 es una propuesta y queda pendiente de adopción por el coordinador.
- Reconciliación por STATUS supone un único host; dos hosts podrían confundir una generación ajena con la propia. Agregar `committed_session` persistente o asset_id en STATUS si se admiten varios.
- La sesión `uint32` aleatoria puede repetirse tras reset; el receptor sólo recuerda la última publicada en RAM.
- `tests/transfer/vectors.txt` puede convertirse a CRLF en Windows (`.gitattributes` no lo cubre); ambos lectores toleran `\r`. Proponer `tests/transfer/*.txt text eol=lf`.
- Sin transporte real: falta mapear SSXF a SysEx 7 bits/USB, medir throughput, latencia y su interacción con el callback de audio y la flash (XIP). Sin backend flash real: el commit atómico sigue siendo del modelo simulado.
- No se agregó la suite a `tests/host/run.sh` ni a CI (rutas del coordinador).
