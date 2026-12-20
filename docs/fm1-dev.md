# SinteSerrano DEV en el FM-1

Imagen de desarrollo que corre el motor de SinteSerrano dentro de
NACHTFAHRT. **No está probada en hardware.** Instalarla es decisión tuya; nada
la flashea solo.

## Dónde está

GitHub Actions, workflow **Imagen DEV de SinteSerrano (adaptador)**, rama
`claude/perfiles-v3-ritmos`: artefacto `sinteserrano-dev` con
`sinteserrano-dev.fwsc` (paquete instalable), `.bin`, `.json` (informe y
SHA-256) y la tabla de símbolos.

Primera imagen: corrida
[50562630023](https://github.com/MaharBa264/SinteSerrano/actions/runs/50562630023),
paquete de 609 851 B, SHA-256 `7546c98efefbc9d4…`, identidad
`FM-1_197000000` (la de las imágenes de desarrollo de NACHTFAHRT).

## Cómo funciona

- Es NACHTFAHRT con su interfaz, su loader y su modo seguro intactos. Al
  enlazar, la llamada de la interrupción de audio a `en_render` se redirige
  al motor de SinteSerrano (`--wrap`); el motor de NACHTFAHRT no corre.
- La música (ritmo, forma, armonía, melodía) y las voces corren en la
  interrupción de audio, en bloques de 256 frames a 44,1 kHz. Los sonidos se
  sintetizan en tiempo real (cuerdas Karplus-Strong, osciladores,
  percusión); no usan muestras de la flash.
- El estado del motor (17 KB) vive en la RAM grande de NACHTFAHRT (`.pool`).

## Controles (interfaz de NACHTFAHRT)

| Control de NACHTFAHRT | En SinteSerrano |
|---|---|
| PLAY / STOP | arranca la pieza desde el compás 1 (cada PLAY, otra semilla) / para |
| Pieza | ritmo: 1.ª Zamba, 2.ª Chacarera, 3.ª Gato, 4.ª Chamamé, 5.ª Libre; la 6.ª vuelve a Zamba |
| Chord voice | sonido del rasguido (guitarra, charango, teclado) |
| Bass voice | sonido del bajo (bordón, eléctrico, sinte) |
| Drums kit | set de percusión (bombo legüero, electrónico, cajón) |
| Pings voice | sonido de la melodía (violín, quena, acordeón, sinte) |
| Perilla de volumen | volumen |

Las pantallas siguen mostrando los nombres de NACHTFAHRT; cambiar de pieza
mientras suena reinicia el ritmo nuevo desde el compás 1.

## Si algo sale mal

- Si se cuelga o se reinicia dos veces al arrancar, NACHTFAHRT entra en su
  **modo seguro** (sin sonido, USB encendido) para reinstalar.
- OCT- y OCT+ juntos 5 s: modo de actualización (el de Felucca).
- Volver a NACHTFAHRT o al firmware oficial: con tu método de siempre.

## Qué medir (fase B)

En la vista Setup, arriba a la derecha: `CPU actual/pico` y `!n` si hay
cortes.

1. Arranque en frío: ¿llega a la interfaz? ¿suena al apretar PLAY?
2. Cada ritmo 2 minutos: CPU actual y pico, cortes.
3. Chacarera con charango, bajo eléctrico, electrónico y quena: lo mismo.
4. Cambiar de pieza y de sonidos con la música andando.
5. STOP y PLAY varias veces; apagar y encender.
6. ¿Se oye el parche del bombo en el parlante del FM-1?

Como referencia, sirve la fase A (NACHTFAHRT original) de
[f5-medicion-y-adaptador.md](research/f5-medicion-y-adaptador.md).
