# Sonidos por capa

Catálogo y asignación: `src/audio/ss_sound_bank.{h,c}` (versión 1). Cada
capa del contrato tiene su sonido independiente; los IDs son estables.

| Capa | ID | Sonido | Notas |
|---|---:|---|---|
| 1 rasguido | 1 | Guitarra (defecto) | cuerda pulsada, cinco cuerdas |
| | 2 | Charango | octava arriba, órdenes dobles, rasguido rápido |
| | 3 | Teclado | acorde de sierra con caída; chasquido como clic |
| 2 bajo | 10 | Bordón (defecto) | cuerda pulsada grave |
| | 11 | Bajo eléctrico | cuerda amortiguada más fundamental |
| | 12 | Bajo sinte | seno con armónicos saturados |
| 3 percusión | 20 | Bombo legüero (defecto) | parche, aro, caja |
| | 21 | Electrónico | bombo tipo 808, aplauso, caja |
| | 22 | Cajón | golpe grave, borde con bordona |
| 4 lead | 30 | Violín (defecto) | aditivo con vibrato |
| | 31 | Quena | casi seno, soplido, vibrato tardío |
| | 32 | Acordeón | dos lengüetas desafinadas |
| | 33 | Sinte | onda cuadrada con coro |

Un set de percusión da un timbre a cada rol (parche, aro, caja); el sonido
de rasguido incluye su chasquido. `ss_sound_step` recorre el menú de una
capa en forma circular, pensado para la perilla.

## Probar en el render

```
render_scene perfil semilla segundos salida.wav [humanize] [rasguido,bajo,percusion,lead]
render_scene 2 7 60 chacarera.wav 2 2,11,21,31   # charango, bajo eléctrico, electrónico, quena
```

`0` en una posición deja el sonido por defecto de esa capa.

## Pendiente

- En el FM-1: implementar cada sonido en audio (síntesis liviana o sample
  de la flash auditada) y elegirlo desde la interfaz; el catálogo y la
  asignación ya son código de firmware.
- Sonidos propios del usuario como fuente de una capa (sampler, F3).
- Capas 0 (drone) y 5 (paisaje): sin sonidos todavía.
