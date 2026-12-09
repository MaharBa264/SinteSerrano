# A09-manifest: registro persistido schema v2

Estado: implementado en el almacén simulado host (`src/storage`). Es una propuesta F3 y no un formato de flash adoptado. ADR-0004 señalaba que asset_id, nombre, raíz, loop, modo y formato vivían sólo en RAM. Con este cambio se persisten en el registro de cada banco.

## Modelo
- `ss_sample_store_record_t` sigue siendo el registro lógico del modelo y no se vuelca como struct. Se agregan `previous_generation`, `manifest_present` y `ss_sample_store_manifest_t`.
- La forma persistida es `ss_sample_store_record_encode`: 112 bytes LE canónicos. `record_crc32` (CRC-32/ISO-HDLC) cubre los bytes 0..107.
- `committed` queda fuera del CRC, igual que en v1: es el marcador final atómico del modelo.

| Offset | Campo | Tipo |
|---|---|---|
| 0 | schema_version (=2) | u32 |
| 4 | generation | u64 |
| 12 | previous_generation (CAS esperado al publicar) | u64 |
| 20 | frame_count | u64 |
| 28 | sample_rate_hz | u32 |
| 32 | payload_crc32 | u32 |
| 36 | manifest_present (0/1) | u8 |
| 37 | format (1 = PCM16 mono) | u8 |
| 38 | tonal_mode (0 tonal, 1 sin tono) | u8 |
| 39 | loop_mode (0 off, 1 forward) | u8 |
| 40 | root_midi (0..127 o 0xFF) | u8 |
| 41 | name_len (1..32) | u8 |
| 42 | root_cents (−99..99) | i16 |
| 44 | asset_id | 16 B |
| 60 | loop_start | u64 |
| 68 | loop_end (exclusivo) | u64 |
| 76 | name (UTF-8, sin NUL, relleno a cero) | 32 B |
| 108 | record_crc32 | u32 |

## Validación
- `ss_sample_store_begin_manifest` valida el manifest contra `frame_count` antes de cualquier efecto persistente. Devuelve INVALID o RANGE sin tocar persist ni bancos; la prueba compara con memcmp.
  - INVALID: formato, modo tonal, raíz o cents fuera de rango, sin tono con raíz ≠ 0xFF o cents ≠ 0, nombre vacío o > 32, NUL interno o relleno ≠ 0, modo de loop inválido, loop off con start/end ≠ 0.
  - RANGE: loop fuera de `[0,frames]`, start ≥ end o longitud < 2.
- `commit` revalida la copia antes de escribir el registro.
- Al montar, el CRC correcto no alcanza:
  - un v2 exige schema 2, `previous < generation` y un manifest que cumpla los mismos límites;
  - con `manifest_present = 0`, todos los campos del manifest deben ser cero;
  - un registro que no verifica, con marcador `committed`, se trata como publicación dudosa: queda la generación anterior y `begin` devuelve CORRUPT, como en v1.
- El UTF-8 del nombre lo valida el receptor SSXF. El almacén sólo exige bytes no nulos.

## Migración v1
- Un registro `schema_version = 1` sigue verificando con el CRC v1 (campos v1).
- `ss_sample_store_active_asset` devuelve `SS_STORE_NO_MANIFEST` con generación, frames y tasa: el PCM se puede reproducir, pero no tiene raíz, loop ni nombre.
- Toda publicación nueva escribe v2. El v1 queda como generación anterior hasta que se recicle su banco.
- No hay reescritura in situ del v1, para no agregar una ventana de corte.
- `ss_sample_store_begin` (sin manifest, usado por F2/F3 y por los tests previos) publica v2 con `manifest_present = 0`.

## Transferencia
- `on_begin` convierte el manifest SSXF y llama a `ss_sample_store_begin_manifest`.
- `ss_sample_transfer_committed` ya no usa RAM: lee la generación activa del almacén (`expected_generation = previous_generation`, `total_crc32 = payload_crc32`). Funciona después de mount o reset.
- La idempotencia de FINISH repetido sigue en RAM (`committed_session/seq/generation`).
- Se eliminó `committed_manifest` del receptor.

## Evidencia (gcc 13.3, WSL; normal y ASan/UBSan)
- `store: groups=17 checks=1702 failures=0`. Antes eran 12/437; los 5 grupos nuevos:
  - `manifest_v2_persists_across_mount`: remount con session nueva, offsets y CRC del encode;
  - `manifest_validation_before_write`: 17 casos inválidos sin efectos;
  - `manifest_cuts_at_each_stage`: 6 checkpoints, WRITE ×2, con reset y con remount; queda A o B entero, nunca mezclado;
  - `torn_and_forged_v2_records`: 9 casos, entre ellos CRC roto y CRC re-sellado con límites inválidos, schema 3, previa ≥ generación, presencia 2 o 0 con datos;
  - `v1_record_is_read_and_superseded`.
- `transfer: groups=15 checks=845 failures=0`. El grupo nuevo `manifest_persisted` cubre:
  - transferir, reiniciar (almacén y receptor nuevos sobre el mismo persist) y leer un manifest idéntico campo a campo;
  - cortes BEGIN/WRITE/VERIFY/RECORD/PUBLISH con reinicio;
  - manifest corrupto que cae a la generación previa;
  - v2 sin manifest que devuelve INVALID.
- Vectores dorados SSXF sin cambios (el cable no cambia); fuzz 100k igual; `node --test tests/web/*.test.mjs` 58/58.
- Una mutación que desactiva la revalidación de límites al montar hace fallar `torn_and_forged_v2_records`.

## Presupuesto (host x86-64)
- `ss_sample_store_t` pasa de 336 a 416 B (manifest candidato).
- `ss_sample_store_persist_t` pasa de 80 a 256 B: 2 registros de 128 B en RAM; el formato persistido es de 112 B por registro.
- `ss_sample_transfer_t` pasa de 1336 a 1240 B (sin `committed_manifest`).
- `.text` aproximado con `-m32 -O2` freestanding: store 10667 B, transfer 10507 B, sin helpers.

## Pendientes
- Mapa físico, sectores y orden real de escritura del registro en flash: requieren auditoría del coordinador. El modelo sigue suponiendo un marcador atómico.
- Exponer el manifest al motor de voz (raíz, loop) en F2/F3 e integración: falta un acuerdo de interfaz con el coordinador.
