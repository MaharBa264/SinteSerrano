# ADR-0008: forma por perfil y parche audible

Fecha: 2026-12-19. Estado: aceptada.

## Contexto

Con armonía por compás, el siguiente paso del informe de chacarera es la
forma: introducción, estrofas, interludios y estribillo. En la escucha, el
propietario no oía el parche del bombo en parlantes de notebook.

## Decisión

- Nuevo módulo `ss_music_form` (versión 1): por perfil, lista de secciones
  que se repite; `ss_music_form_at` da sección y compás dentro de ella;
  `ss_music_form_layer_active` decide qué capas suenan (arreglo).
- `ss_music_harmony` pasa a versión 2: progresión por sección.
- Chacarera simple: intro 8, estrofa, interludio, estrofa, interludio,
  estrofa, estribillo (56 compases). El bombo calla en los compases 1 a 4 de
  la introducción. Los demás perfiles: bucle de 8.
- `test_scene`: el límite de silencio por capa de 4 s se aplica a capas que
  la forma nunca silencia; las demás quedan acotadas por la tabla más el
  silencio de forma.
- Parche del render: fundamental de 82 Hz, modos de membrana, saturación
  suave y golpe de maza, para que se oiga en parlantes chicos (incluido el
  del FM-1, a verificar en el aparato).

## Consecuencias

- Cambian los hashes de escena de chacarera (forma) y de todos los perfiles
  con bombo (timbre de parche).
- La melodía es lo que falta para que estrofa e interludio se distingan.
