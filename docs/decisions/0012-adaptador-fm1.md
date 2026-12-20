# ADR-0012: adaptador DEV sobre NACHTFAHRT

Fecha: 2026-12-19. Estado: aceptada.

## Contexto

Todo F2 corría sólo en host. Para escucharlo en el FM-1 hacía falta que la
interrupción de audio de NACHTFAHRT llamara al motor propio, sin modificar
archivos versionados del upstream ni loader, particiones o rescate.

## Decisión

- `src/audio/ss_synth` (v1): sintetizador en tiempo real (Karplus-Strong,
  polyBLEP, percusión), float simple, sin libm ni heap; líneas int16.
- `src/engine/ss_engine` (v1): el flujo de `render_scene` en bloques para
  la interrupción, con colas de 20 eventos.
- `fm1/ss_fm1_glue.c`: `--wrap=en_render` y `--wrap=en_play`; controles
  leídos de `proj`; estado en `.pool`.
- `tools/firmware_adapter.py` y workflow: imagen DEV y `.fwsc` con el loader
  y empaquetador de NACHTFAHRT, SDK y toolchain fijados por hash. Nunca
  flashea.
- Música y audio en el mismo contexto (interrupción) en v1, como en el
  render de host; separarlos con el mailbox de `ss_safety` queda para cuando
  haya medición de carga.

## Consecuencias

- Imagen 355 464 B (el motor de NACHTFAHRT queda fuera por
  `--gc-sections`), RAM `.data+.bss` +16 B, pool +16,7 KB (305 940 de
  344 064 B). Verificadores upstream en verde.
- Sin prueba en hardware: carga de CPU, cortes y arranque los mide el
  propietario (docs/fm1-dev.md).
