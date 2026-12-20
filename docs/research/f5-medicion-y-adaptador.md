# F5: medición de los módulos F2 en la imagen DEV y plan del adaptador

Fecha: 2026-12-19. Rama `claude/perfiles-v3-ritmos`.

## 1. Enlace y tamaño (medido en CI)

Overlay `tools/firmware_overlay.py`, corrida
[50560440153](https://github.com/MaharBa264/SinteSerrano/actions/runs/50560440153),
toolchain JieLi pi32v2 fijado por hash, baseline NACHTFAHRT `5c3d69c4`.

- Imagen inerte idéntica byte a byte al baseline (429 508 B).
- Imagen retenida con **20 símbolos públicos**, ahora con
  `ss_music_form_at`, `ss_music_harmony_chord`, `ss_music_melody_bar`,
  `ss_sound_assign` y `ss_sound_step`: **455 184 B, +25 676 B**, el **16,9 %**
  del margen de imagen medido en F0 (152 056 B). Quedan unos 126 KB.
- Verificadores upstream: `.ram_text` sin llamadas, sin soft-double, RAM
  `.data+.bss` 80 052 de 98 304 B (los módulos F2 no agregan `.data` ni
  `.bss`: todo es código y tablas de sólo lectura), pool 289 264 de 344 064 B.

Tamaño por objeto antes de enlazar (`objdump -h`, bytes):

| Módulo | .text | .rodata |
|---|---:|---:|
| ss_music_melody | 3 540 | 174 |
| ss_music_profile | 1 188 | 1 127 |
| ss_music_harmony | 240 | 555 |
| ss_music_form | 342 | 85 |
| ss_sound_bank | 410 | 223 |

Las cuatro piezas nuevas de F2 (forma, armonía, melodía y banco) suman unos
5,6 KB.

## 2. Pila

`-fstack-usage` no produjo informes con el toolchain pi32v2 (la sección
`stack_top` del overlay quedó vacía). Como estimación se midió en host
(gcc x86-64, `-O2`): `ss_music_melody_bar` usaba 1 152 B; con el búfer de
sección reducido de 96 a 64 notas, 896 B. El resto de las funciones de
F2 está por debajo de 64 B. En pi32v2 (32 bits) debería ser menor. **No es
una medición en el aparato.**

Pilas de NACHTFAHRT (`firmware/app.ld`): usuario 24 320 B, sistema/ISR
7 936 B, con bandas de guarda de 256 B. La melodía se genera en el lazo
principal, nunca en la interrupción de audio.

## 3. Cómo suena hoy NACHTFAHRT (auditoría para el adaptador)

- `main_fm1.c`: la interrupción ALNK0 llama a `render_block`, que llama a
  `en_render` (motor `amb.c`) en bloques de 256 frames (5,8 ms a 44,1 kHz).
  Todo lo demás envía comandos que el render consume al comienzo del
  bloque.
- El render ya mide su carga: `audio_cpu_pct`, el pico de cada ~2 s y los
  cortes (`audio_xruns`, render que no terminó a tiempo). La vista **Setup**
  los muestra arriba a la derecha como `CPU actual/pico` y `!n` si hubo
  cortes. El motor descarta trabajo por encima del 80 %.

## 4. Diseño del adaptador (propuesta)

1. **Lazo principal (música):** reloj, perfil, forma, armonía y melodía
   generan eventos con el bridge y los publican en el anillo `ss_safety`,
   como en `tools/render_scene.c`.
2. **Interrupción (audio):** al comienzo de cada bloque se drenan los
   eventos del anillo y se mezclan voces `sample_voice` (punto fijo) con el
   sonido elegido de cada capa, a 44,1 kHz.
3. **Convivencia con NACHTFAHRT:** en el primer paso, SinteSerrano reemplaza
   a `en_render` en una imagen DEV separada; la UI de NACHTFAHRT sigue
   mostrando CPU, pico y cortes. Más adelante se puede evaluar reutilizar
   voces de NACHTFAHRT (FM, piano muestreado, sets de batería) en lugar de
   sumar PCM propios, lo que ahorraría flash.
4. **Sin tocar archivos versionados del upstream:** el overlay copia y
   sustituye en el árbol de salida, como hoy. Sin loader, particiones ni
   rescate nuevos. El paquete instalable se arma con el empaquetador del
   propio NACHTFAHRT; **nunca se flashea automáticamente**.

## 5. Protocolo de medición en el FM-1

**Fase A (posible ya, con NACHTFAHRT tal cual):** da la referencia de carga
del motor original en tu unidad (chip UC25HQ80).

1. Instalá NACHTFAHRT 1.x con tu método habitual.
2. Abrí la vista Setup y dejá correr el preset por defecto 5 minutos.
3. Anotá `CPU actual/pico` y si aparece `!n` (cortes), al minuto 1 y al 5.
4. Repetí con un preset pesado (eco y nube altos) y anotá lo mismo.

**Fase B (imagen del adaptador disponible, ver [docs/fm1-dev.md](../fm1-dev.md)):** los mismos pasos con
cada ritmo de SinteSerrano y con un juego de sonidos alternativo; además
arranque en frío, cambio de ritmo en marcha y apagado y encendido.
