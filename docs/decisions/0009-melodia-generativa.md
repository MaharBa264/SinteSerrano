# ADR-0009: melodía generativa en la capa lead

Fecha: 2026-12-19. Estado: aceptada.

## Contexto

Con forma y armonía, estrofa e interludio de la chacarera se distinguían
sólo por los acordes. El informe (docs/ritmos/chacarera-investigacion.md)
describe la organización melódica del corpus.

## Decisión

- Nuevo módulo `ss_music_melody` (versión 1), puro y determinista: genera
  cada sección de 8 compases y entrega las notas de un compás. Sólo
  chacarera en v1.
- La melodía va en la capa 4 (lead) del contrato. Nuevo rol
  `SS_MUSIC_ROLE_LEAD = 8`; `rel_pitch` del lead es relativo a La3.
- Render: violín aditivo con vibrato, voz tonal transpuesta desde La4.
- `test_scene` acota la capa lead con el silencio global de 4 s.

## Consecuencias

- Cambia el hash de escena de la chacarera; los demás perfiles no cambian
  de eventos.
- Las reglas de estilo están cubiertas por pruebas con 64 semillas; la
  aprobación musical sigue siendo humana.
