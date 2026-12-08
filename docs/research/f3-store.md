# F3 — almacén transaccional de un slot PCM16, backend RAM

Fecha: 2026-12-08. Base develop `89c7e4a4e4ef1139d984f52ccc6b8cfe531d1d3f`; rama `codex/f3-store`; área aislada `.local/f3-store`. Cesión explícita del coordinador sólo para `src/storage/ss_sample_store.h/.c`, `tests/storage/test_sample_store.c` y este informe. No se modifican HAL, flash, firmware, USB, UI ni otros módulos. Rigen [contratos](../contracts/README.md) y [almacenamiento](../contracts/audio-storage-editor.md).

## Diseño acordado

Un slot lógico, dos bancos PCM16 mono prestados, separados y con capacidad conocida. Backend describe pointers/capacidades; persist contiene únicamente dos registros lógicos y el PCM vive en los bancos. Todo scratch (offset secuencial, VERIFIED, candidato, lector/lease, sesión y fallos) está en store, fuera de persist. Las estructuras no son formato de dispositivo ni se serializan con memcpy. En este modelo host se comprueba alineación y rangos no solapados usando uintptr_t; el llamador garantiza memoria real suficiente y lifetime.

begin compara generación esperada, valida frames/tasa/espacio/banco sin lectores y reserva candidato en el otro banco antes de invalidarlo. write exige offset secuencial, bloque1..4096 frames y CRC válido antes de copiar, sin mutar en rechazo. verify exige cobertura exacta y CRC completo. commit vuelve a verificar payload, escribe metadata con marcador0 y publica un marcador32 final. **La publicación es atómica por definición del modelo RAM, no una propiedad medida o adoptada de flash real.** Se comprueba recuperación de anterior o nuevo íntegro; no mezcla.

CRC-32/ISO-HDLC: polinomio reflejado0xEDB88320, init/xorout0xFFFFFFFF. PCM se alimenta como bytes LE explícitos por muestra, no endian nativo. CRC metadata sobre campos lógicos/versionados y sin padding; no es un wire aprobado. Tasa admitida8000..192000 y límites son del modelo, no capacidades FM-1. CRC detecta corrupción accidental, no autenticidad.

Recuperación valida versión/tamaños/metadata/payload y elige generación publicada más nueva. Header válido con payload corrupto conserva high-water de generación para que una sustitución no reutilice su ID. Si un registro publicado tiene metadata indescifrable, puede leerse la generación anterior válida, pero nuevos reemplazos se rechazan con CORRUPT hasta reparación externa: no se inventa un contador seguro. Sin publicación válida y con corrupción publicada, mount/reset fallan explícitamente. Datos candidatos no publicados se ignoran y no se borran al reset.

Hasta8 leases con owner/sesión/id monotónico fijan el banco/generación. Una vista constPCM/frames/rate puede alimentar ss_pcm_source_init, pero **la lease debe permanecer viva hasta terminar todas las voces que usan esa fuente**. El banco anterior sigue legible byte a byte tras publicar el nuevo; el siguiente begin devuelve BUSY si reutilizarlo rompería lectores. release copiado/repetido es STALE, sin liberar otro lector. No hay GC que borre datos: reutilización sólo en begin tras retirar referencias.

mount/reset requieren voces/lecturas detenidas. Sesión no cero y no reutilizada con handles antiguos; reset incrementa sesión y hace obsoletos todos los handles. No es un reset concurrente con audio. Generación, sesión e id de lector no envuelven; overflow rechaza sin mutación. Un único dueño ejecuta operaciones de control, sin heap; verificar/recuperar CRC cuesta O(frames) y nunca va en callback.

Cortes simulados después de BEGIN, WRITE (ocurrencia elegible), VERIFY, RECORD, PUBLISH y ABORT. CUT conserva efectos anteriores y bloquea API hasta reset. AFTER_PUBLISH puede devolver CUT con el nuevo ya durable en el modelo: es confirmación perdida y reset recupera nuevo íntegro. El resto recupera anterior o vacío en primera importación. No se prueba corte físico ni programación parcial real; eso necesita backend auditado y fallo por unidad de escritura real.

## Plan y pruebas

1. [x] Definir API y doce grupos con stubs antes de implementar.
2. [ ] Ejecutar rojo C en CI; local sin cc, continuar autorizado conservando commit previo.
3. [x] Implementar candidato, CRC, publicación, recuperación y leases sin tocar fuentes existentes.
4. [ ] Verificar GCC/Clang/sanitizers e integración fuente/voz por coordinador antes de fusionar.

Tests: CRC dorado conocido, fuente anterior exacta mientras nueva activa, CRC de bloque sin cambios, offsets/extremos/rates/tamaños, abortar/verificar/reset, corrupción entre verify/commit, NO_SPACE/BUSY antes de invalidar, leases copiadas/límite/reclamación, cortes en cada checkpoint y en dos bloques distintos, primera carga cortada, fallback CRC/meta, generación máxima y sesión sin wrap, backend inválido/solapado.

## Comando y evidencia

~~~sh
mkdir -p build
cc -std=c11 -Wall -Wextra -Werror -pedantic -Isrc/storage src/storage/ss_sample_store.c tests/storage/test_sample_store.c -o build/test_sample_store
./build/test_sample_store
cc -std=c11 -Wall -Wextra -Werror -pedantic -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all -Isrc/storage src/storage/ss_sample_store.c tests/storage/test_sample_store.c -o build/test_sample_store_san
./build/test_sample_store_san
~~~

Tests/stubs previos conservados en commit97646b965a40e2e61c76c407e95019381e860c29. Implementación escrita; ejecución C pendiente del coordinador. Intento local del comando estricto: exit1 porque cc no está reconocido; no equivale a rojo funcional. Windows/PowerShell no tenía cc/gcc/clang en PATH en los tramos previos; no instalar ni elevar privilegios. Los SHA y resultados reales se entregan después, sin inventar aprobación física o R12. Fixtures numéricos propios y código original GPL-3.0-only, sin muestras privadas.

Siguiente acción: compilar candidato y comparar con stubs en CI; integrar lease→fuente→voz y liberar sólo tras fin. Mapa flash, journal real, codec, permisos y protocolo de transferencia siguen fuera de este modelo.
