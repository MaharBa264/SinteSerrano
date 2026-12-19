# ADR-0006: perfiles rítmicos v3

Fecha: 2026-12-19. Estado: aceptada.

## Contexto

En la primera escucha de los renders de escena (v2), el propietario aprobó
el timbre de la guitarra y juzgó que los ritmos se acercaban sin llegar a
serlo. Pidió conservar zamba, chacarera y libre, quitar vidala, baguala y
huayno, y agregar gato y chamamé.

## Decisión

- `SS_MUSIC_PROFILE_VERSION` pasa a 3. IDs: 1 Zamba, 2 Chacarera, 3 Gato,
  4 Chamamé, 5 Libre. Se renumeran porque no hubo release ni datos
  persistidos con IDs v2; desde v3 vuelven a ser estables.
- Zamba, gato y chamamé quedan como en v3 tras la segunda escucha.
- La chacarera se reescribe (v3.1) a partir del informe
  [chacarera-investigacion.md](../ritmos/chacarera-investigacion.md): 108
  negras con punto, modo tético 1 de cuatro golpes con rejilla de acentos de
  3/4 y bombo llamador de 8 compases con el eje intacto.
- Las definiciones e investigaciones de cada ritmo viven en
  [docs/ritmos](../ritmos/README.md).
- El rol `CAJA` y la métrica 2/4 se conservan en el motor aunque ningún
  perfil v3 los use.

## Consecuencias

- Cambian los renders y hashes de escena de todos los perfiles respecto de
  v2. ADR-0003 queda reemplazado en lo referido a huayno.
- Lo que falta para que los géneros suenen completos (armonía, forma,
  trunca, bombo contextual) está listado en cada definición.
