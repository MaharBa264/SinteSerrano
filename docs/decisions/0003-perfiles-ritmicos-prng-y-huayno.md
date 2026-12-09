# ADR-0003 — Perfiles rítmicos: PRNG por contador, huayno y resultado CAPACITY

Fecha: 2026-12-09. Estado: aceptada y reversible. Afecta `src/music/ss_music_profile.*` y `ss_music_clock.h`.

## Contexto
music_engine entregó perfiles rítmicos deterministas en `ss/f23-music` (`8285d81`), con evidencia en [f2-profiles.md](../research/f2-profiles.md). Dejó tres puntos de interfaz para el coordinador.

## Decisiones
1. **Humanización por contador.** Se acepta derivar cada desplazamiento de `(seed ^ salt[capa], ciclo, índice)` mezclado con lowbias32 (dominio público) y xorshift32 del §6. El contrato pide streams independientes por capa y repetibles con la misma semilla. El esquema por contador lo cumple y agrega una propiedad que el stream secuencial no tiene: el resultado no depende de cómo se parte el tiempo en bloques (probado con bloques de 1/31/64/127/288 ticks). `SS_MUSIC_PROFILE_VERSION 1` identifica el algoritmo; cambiarlo exige subir la versión, porque altera renders con la misma semilla. La generación de frases (`ss_music_phrase`) conserva su PRNG.
2. **Huayno provisional en 4/4.** El huayno es binario y el reloj de seis corcheas no lo representa. Se acepta usar `SS_MUSIC_4_4` (384 ticks) con dos compases de 2/4 escritos adentro y acentos en 0 y 192. Límite conocido: `metric_at` marca BAR cada 384 ticks. Antes de que la UI o la pantalla muestren el compás del huayno, se agregará `SS_MUSIC_2_4` al final del enum sin renumerar, con su prueba M01.
3. **`SS_MUSIC_CAPACITY = 4`.** Se agrega al final de `ss_music_result_t`. `ss_manual_session` lo traduce a `INVALID` por su rama `default`. Nadie lo devuelve todavía por esa vía.

## Alternativas descartadas
Un stream secuencial por capa haría depender los ataques de la partición en bloques, lo que rompe M02/M09. Forzar el huayno a 6/8 contradice MUSIC.md («evitar imponer igual métrica a todos»).

## Pendiente
Todos los patrones son una propuesta y esperan escucha humana. Los BPM por defecto son cifras de trabajo. Falta leer completas las fuentes citadas.
