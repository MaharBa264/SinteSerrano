# ADR-0010: forma y melodía para zamba, gato y chamamé

Fecha: 2026-12-19. Estado: aceptada.

## Contexto

El propietario pidió investigar de una vez los ritmos que faltaban y
llevarlos al nivel de la chacarera. También pidió poder cambiar el sonido de
cada capa y los sets de percusión, y aceptó que el timbre suene sintético.

## Decisión

- Informes propios en docs/ritmos (zamba, gato, chamamé), con fuentes y
  decisiones marcadas.
- `ss_music_form` v2: zamba 44 (intro 8 + 12 + 12 + 12), gato cuyano 48
  (intro 8 + 40 de figuras), chamamé 56.
- `ss_music_harmony` v3: una progresión por sección de la forma (no por
  rol), del mismo largo que la sección.
- `ss_music_melody` v2: secciones de 4, 8 o 12 (A; A A'; A B A'),
  tonalidad mayor o menor según el perfil, segunda voz en terceras para
  chamamé (campo `voice`, hasta 16 notas por compás).
- Render: la segunda voz comparte tick con su nota principal.

## Consecuencias

- Cambian los hashes de escena de zamba, gato y chamamé.
- Cambio de sonido por capa y sets de percusión: pendiente; el contrato ya
  prevé fuente, mute, solo y volumen independientes por capa
  (docs/contracts), falta la selección de timbre en el render y en audio.
