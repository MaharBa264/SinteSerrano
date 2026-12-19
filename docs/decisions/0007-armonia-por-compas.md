# ADR-0007: armonía por compás

Fecha: 2026-12-19. Estado: aceptada.

## Contexto

El render de escena tocaba siempre La menor. Sin movimiento armónico los
perfiles no terminan de sonar a su género. El informe de chacarera
(docs/ritmos) documenta un acorde por compás con cadencias V–I como ritmo
armónico más frecuente.

## Decisión

- Nuevo módulo `ss_music_harmony` (versión 1): por perfil, progresión de 8
  compases; `ss_music_harmony_chord(perfil, compás)` devuelve raíz (-6..+5
  semitonos desde la tónica) y calidad. Sin división nativa de 64 bits.
- Reparto: música decide la función armónica; audio decide voicing y
  timbre. El bajo suma la raíz del acorde a su `rel_pitch`.
- En `tools/render_scene.c` el rasguido se sintetiza por acorde (voicing de
  cinco cuerdas desde la raíz o quinta más grave en o sobre Si2) y se cachea.

## Consecuencias

- Cambian los hashes de escena de todos los perfiles. El WAV de frase no
  cambia (985cc414…).
- La armonía aún no responde a la forma (secciones, trunca); queda como
  pendiente en las definiciones de cada ritmo.
