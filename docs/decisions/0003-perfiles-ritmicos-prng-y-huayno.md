# ADR-0003 — Perfiles rítmicos: PRNG por contador, huayno y resultado CAPACITY

> **Reemplazada en parte (2026-12-19)** por [ADR-0006](0006-perfiles-v3-folklore.md): huayno se retiró en v3.

Fecha: 2026-12-09. Estado: aceptada y reversible. Afecta `src/music/ss_music_profile.*` y `ss_music_clock.h`.

## Contexto
music_engine entregó perfiles rítmicos deterministas en `ss/f23-music` (`8285d81`), con evidencia en [f2-profiles.md](../research/f2-profiles.md). Dejó tres puntos de interfaz para el coordinador.

## Decisiones
1. **Humanización por contador.** Se acepta derivar cada desplazamiento de `(seed ^ salt[capa], ciclo, índice)` mezclado con lowbias32 (dominio público) y xorshift32 del §6. El contrato pide streams independientes por capa y repetibles con la misma semilla. El esquema por contador lo cumple y agrega una propiedad que el stream secuencial no tiene: el resultado no depende de cómo se parte el tiempo en bloques (probado con bloques de 1/31/64/127/288 ticks). `SS_MUSIC_PROFILE_VERSION 1` identifica el algoritmo; cambiarlo exige subir la versión, porque altera renders con la misma semilla. La generación de frases (`ss_music_phrase`) conserva su PRNG.
2. **Huayno en 2/4** (actualizado el 2026-12-09 con `ss/f5-music` `e8280c2`). Se agrega `SS_MUSIC_2_4 = 4` al final de `ss_music_meter_t`, sin renumerar: 192 ticks y pulso de negra, con acentos en 0 y 96. Sigue el mismo criterio que 3/4 y 4/4: el acento del reloj marca el pulso métrico, y el peso del primer tiempo lo da el perfil. Lo cubre un caso M01 de 10000 compases. El huayno usa 2/4 con un ciclo de un compás y conserva la célula. `SS_MUSIC_PROFILE_VERSION` pasa a 2, porque con la misma semilla cambia el render del huayno. Reemplaza la solución provisional en 4/4.
3. **`SS_MUSIC_CAPACITY = 4`.** Se agrega al final de `ss_music_result_t`. `ss_manual_session` lo traduce a `INVALID` por su rama `default`. Nadie lo devuelve todavía por esa vía.

## Alternativas descartadas
Un stream secuencial por capa haría depender los ataques de la partición en bloques, lo que rompe M02/M09. Forzar el huayno a 6/8 contradice MUSIC.md («evitar imponer igual métrica a todos»).

## Pendiente
Todos los patrones son una propuesta y esperan escucha humana. Los BPM por defecto son cifras de trabajo. Falta leer completas las fuentes citadas.
