# ADR-0004: SSXF v1.0 como protocolo de transferencia de muestras en host (F3)

Fecha: 2026-12-09. Estado: aceptada para el modelo de host. **No es la ABI física**: no fija comandos SysEx/USB, empaquetado de 7 bits ni endpoints.

## Contexto
El contrato F1 proponía un envelope de 40 B con un `transaction_id` de 16 B y dos CRC, marcado como propuesta a probar en F3. sample_audio implementó SSXF v1.0 en `ss/f23-audio` (`d88b383`) con receptor C, emisor JS y vectores dorados compartidos. La evidencia está en [f3-transfer.md](../research/f3-transfer.md).

## Decisión
- Se adopta SSXF v1.0 como protocolo de referencia de F3: cabecera de 16 B y CRC‑32 final, little-endian campo a campo, stop-and-wait, BEGIN con compare-and-swap de generación, FINISH idempotente y CANCEL que no finge rollback después de publicar. Reemplaza al envelope de 40 B de la propuesta F1, que nunca llegó a implementarse.
- Integración `e12ede9`, suite conectada a la CI en `8754062`. 813 checks y 100 000 marcos mutados pasan sin fallos con ASan y UBSan. C y JS coinciden byte a byte con los vectores dorados.

## Consecuencias y pendientes
1. **Persistencia del manifest.** asset_id, nombre, raíz, cents y loop viven sólo en RAM, porque el registro del almacén no los guarda. Antes de F4 hay que extender el registro (schema v2) con su prueba de corte. Esto bloquea R06/R12 completos.
2. **Ids de sesión.** El id de sesión u32 puede repetirse después de un reset. Se acepta para un único host. Con varios hosts habrá que agregar un nonce de arranque.
3. **Transporte físico.** El mapeo a SysEx de 7 bits o a USB, el throughput, la convivencia con XIP/flash y el impacto en el callback de audio se miden en el target. No hay escritura de flash fuera de regiones auditadas.
4. **Lock de upstreams.** Se mantiene. ECHOFIELD avanzó sólo en MIDI (`5ad3e18`) y NACHTFAHRT sólo en README (`f2de0d6`). AISLING v1.8.2 cambia la UI, no la música. El `ref` de Felucca se corrige a `v1.8.4`, el tag real; el commit no cambia y `tools/baseline.py` no usa ese campo.

## Actualización 2026-12-09
El manifest ya se persiste. El registro del almacén v2 ocupa 112 B y tiene CRC; `mount` lo revalida, y `ss_sample_transfer_committed` lo lee del almacén después de un reinicio. Un registro v1 se monta como `SS_STORE_NO_MANIFEST`, sin perder el PCM. Ver [f3-manifest-v2.md](../research/f3-manifest-v2.md). Sigue pendiente el mapa físico de flash, que requiere auditoría humana.
