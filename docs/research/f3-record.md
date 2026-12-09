# F3 — codec candidato de registro de publicación PCM16

Fecha: 2026-12-08. Base develop `64c071c036c022f61392d0936f00e023d401e8e6`. Rama `codex/f3-record`. Área aislada `.local/f3-record`. Diseño y tamaño aprobados por coordinador; código original GPL-3.0-only. Rutas propias: `src/storage/ss_sample_record.h/.c`, `tests/storage/test_sample_record.c` y este informe. Rigen [contratos compartidos](../contracts/README.md) y [almacenamiento](../contracts/audio-storage-editor.md).

## Formato candidato host, no despliegue físico

| Offset | Bytes | Campo |
|---:|---:|---|
| 0 | 4 | ASCII SSMP |
| 4 | 2 | versión1, LE |
| 6 | 2 | tamaño48, LE |
| 8 | 8 | generation, uint64 LE no cero |
| 16 | 8 | frame_count, uint64 LE1..UINT64_MAX/2 |
| 24 | 4 | sample_rate_hz, uint32 LE8000..192000 |
| 28 | 4 | CRC32 del payload PCM16 canónico LE, sólo metadata aquí |
| 32 | 8 | reservados0, obligatorios en v1 |
| 40 | 4 | CRC-32/ISO-HDLC de bytes[0,40), LE |
| 44 | 4 | staging FFFFFFFF, publicado ASCII PUB1, invalidado00000000 |

El tamaño es siempre48 bytes, no sizeof(struct). Se procesan shifts/bytes explícitos, incluso buffer desalineado. El codec conserva gen/frame/rate/payloadCRC de la semántica RAM sin modificar ss_sample_store ni adoptar su CRC interno como este checksum de contenedor. El límite de frames evita overflow al derivar bytes PCM16, pero no promete capacidad real; backend/source validan la capacidad física o de RAM aparte.

encode genera una imagen RAM de staging completa. decode entrega campos sólo si marker completo y header/version/tamaño/reservados/CRC/campos son válidos; no recibe ni verifica el payload real. publish valida el staging y sólo después cambia sus últimos4 bytes; yaPUB1 es idempotente, marker parcial/invalidado da STATE. invalidate escribe únicamente marker0, incluso para buffer borrado/dañado; no cambia header ni revoca leases. Errores dejan buffers/salidas intactos. Longitud exacta48: cortaTRUNCATED, largaRANGE; sin punterosINVALID.

Son funciones sobre buffer prestado, sin heap, IO, HAL ni ranuras físicas. encode NO equivale a programar almacenamiento; volver a generar staging en RAM no autoriza reutilizar una ranura invalidada. El test usa backend de juguete borradoFF y programación AND que rechaza0→1. Prueba todos los cortes por prefijo y que desde el primer byte invalidado ya no se aceptaPUB1 ni puede republicarse encima sin borrar en el modelo. **No afirma atomicidad ni granularidad de programación del hardware.** Una implementación física necesita región auditada, write/read/erase real, readback y fault tests por unidad real antes de adoptarse. No se asignan sectores, particiones ni costes físicos.

CRC-32/ISO-HDLC usa polinomio reflejado0xEDB88320, init/xorout0xFFFFFFFF. Protege corrupción accidental, no autenticidad. El marker queda fuera del CRC para que publicar/invalidar no reescriba header. No se considera la mera presencia de marker una prueba de payload válido.

## Fixture regenerable y pruebas

Vector lógico: generation7, frames6, rate22050, payloadCRC0x47BA9380. Regenerar en Python estándar:

~~~python
import struct, zlib
header = struct.pack('<4sHHQQII8s', b'SSMP', 1, 48, 7, 6, 22050, 0x47BA9380, b'\0' * 8)
staged = header + struct.pack('<I', zlib.crc32(header)) + b'\xff' * 4
published = staged[:44] + b'PUB1'
print(hex(zlib.crc32(header)))  # 0x5b68caa8
print(staged.hex())
~~~

1. [x] API y ocho grupos de tests escritos antes de implementación, con stubs seguros.
2. [x] Conservar commit previo834364220e4cb0a9b00e81066f06a999dc78d427; rojo C pendiente CI. Intento local: cc no reconocido, exit1 de infraestructura.
3. [x] Implementar codec y conservar inmutabilidad en errores; ejecución estricto/sanitizers pendiente CI.
4. [ ] Coordinador revisa/adapta el modelo antes de integrar; no se modifica store actual.

Cobertura: vector dorado independiente y endian, buffers desalineados, longitudes0..47/>48, bits individuales en los48 bytes, campos/reservados inválidos con CRC recalculado, publicación sólo tras prefijo completo, cada prefijo de marcador e invalidación1..4 bytes, imposibilidad de republicar sin borrado simulado, límites uint64/rate/CRC y punteros inválidos. Fixtures propios, sin muestras privadas.

## Comandos y evidencia

~~~sh
mkdir -p build
cc -std=c11 -Wall -Wextra -Werror -pedantic -Isrc/storage src/storage/ss_sample_record.c tests/storage/test_sample_record.c -o build/test_sample_record
./build/test_sample_record
cc -std=c11 -Wall -Wextra -Werror -pedantic -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all -Isrc/storage src/storage/ss_sample_record.c tests/storage/test_sample_record.c -o build/test_sample_record_san
./build/test_sample_record_san
~~~

Python local3.12.10/Windows: generador del fixture ejecutado, CRC0x5B68CAA8 y48 bytes. C pendiente; no inventar PASS sin comando/entorno/SHA/salida. No se instala software ni eleva privilegios. Siguiente acción: entregar pruebas previas y candidato para CI; el coordinador decide adaptación y adopción con evidencia. R12 y demás aceptación física/musical siguen pendientes.
