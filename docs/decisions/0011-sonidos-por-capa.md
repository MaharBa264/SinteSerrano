# ADR-0011: sonidos por capa y sets de percusión

Fecha: 2026-12-19. Estado: aceptada.

## Contexto

El propietario pidió poder cambiar el sonido de cada capa y los sets de
percusión, y aceptó que suenen sintéticos. El contrato de audio ya exige
fuente/asignación independiente por capa.

## Decisión

- Nuevo módulo `ss_sound_bank` (versión 1) en `src/audio`: catálogo de
  sonidos internos con IDs estables por capa, asignación por capa con
  validación y paso circular para la interfaz. No sintetiza ni lee
  samples: describe y valida.
- Render: sintetiza los sonidos no predeterminados (rasguido por acorde
  para charango y teclado; ranuras de un PCM para bajos, sets y leads) y la
  voz elige la fuente según la asignación de la capa del evento.
  Argumento opcional `rasguido,bajo,percusion,lead`.
- La asignación no cambia el flujo de eventos (probado en `test_scene`).

## Consecuencias

- Con la asignación por defecto el audio no cambia.
- La realización en el FM-1 (síntesis o samples) y la selección desde la
  interfaz quedan pendientes; ver docs/sonidos.md.
