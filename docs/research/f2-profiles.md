# F2 — Perfiles rítmicos folklóricos deterministas (A08-perfiles)

Estado: **implementación v1 con pruebas host; TODAS las tablas son propuesta pendiente de escucha humana.** Ningún perfil se declara estilo auténtico (contrato §3): son perfiles sintéticos 3/4, 6/8, binario y libre con nombres de trabajo, a validar por escucha y referencias en F4.

Código: `src/music/ss_music_profile.{h,c}`; pruebas: `tests/music/test_profile.c`; render textual: `tests/music/render_profiles.c`.

## Modelo

- Reloj común PPQN96. Corchea 48, semicorchea 24, compás 3/4 o 6/8 = 288 ticks. 4/4 = 384.
- Cada perfil declara `meter` global, `pulse` del BPM, BPM por defecto y largo de ancla (compás o ventana libre de 288).
- Capas con patrón: 1 Cuerdas 1 (rasguido), 2 Cuerdas 2 (bajo), 3 Percusión (bombo/caja). Capas 0, 4 y 5 (drone, lead, paisaje) no reciben patrón rítmico de perfil: `emit` devuelve OK con cero ataques.
- Cada capa tiene ciclo múltiplo del compás (288, 384 o 576), rejilla de acento propia (`accent_grid`) y tabla `(offset, gate, rel_pitch, rol, velocity, acento)`.
- Acentos cruzados (M04): la rejilla es por capa; el compás global no cambia. Zamba: rasguido en rejilla 6/8 (0/144), bajo y parche en 3/4 (0/96/192). Chacarera: bombo de dos compases 6/8 | 3/4 (ciclo 576) contra rasguido de 288 con el mismo ancla.
- Humanización v3 (M14/M16): desplazamiento firmado ≤ `humanize_ticks` (0..3) sobre ticks, y humanización de **velocity** (±3 sobre la tabla, cota `±2*humanize_ticks`, dominio propio sin correlación con el stream de ticks). Límite efectivo = mínimo de N, no mover ataques en el ancla de compás/ventana, no salir del compás, y < media brecha nominal con el vecino (orden estricto garantizado). Si el ataque se atrasa d ticks, el gate se acorta d (off nominal sin deriva; mínimo 1). `nominal_tick` se conserva para medir deriva. `SS_MUSIC_PROFILE_VERSION` sube a 3: la velocity humana altera renders con la misma semilla.
- PRNG: xorshift32 del contrato §6 (semilla cero → `0x6D2B79F5`, salts por capa §6), pero el estado inicial se deriva **por contador** `(seed^salt[capa], ciclo, índice)` con el mezclador lowbias32 (C. Wellons, hash-prospector, dominio público; sólo constantes). Motivo: el resultado no depende de la partición de bloques ni del historial de llamadas. Rango por rechazo; tras 16 rechazos (probabilidad < 2^-400) devuelve 0 determinista. **Decisión a ratificar por el coordinador**: difiere del modelo "stream secuencial por capa" del contrato, aunque cumple su requisito de independencia de bloques/mute.
- CAPACITY: escribe el prefijo correcto y devuelve `resume_tick` = tick del primer ataque no escrito; reanudar en `[resume_tick, to)` no pierde ni duplica eventos.
- Ticks cerca de `UINT64_MAX`: aritmética verificada; ataques no representables simplemente quedan fuera de `[from,to)`.

## Tablas v1 (ticks dentro del ciclo)

Velocity entre paréntesis; `*` = acento de la capa. Todo: **propuesta pendiente de escucha humana.**

| Perfil | Métrica / BPM por defecto | Cuerdas 1 (rasguido) | Cuerdas 2 (bajo) | Percusión |
|---|---|---|---|---|
| Zamba | 6/8, negra con puntillo 54 | 0↓(96)* 48↑ 96↓ 144 chasquido(110)* 192↑ 240↓ | 0 raíz* 192 quinta abajo* (rejilla 3/4) | parche 0*/96*/192*, aro 48/144/240 (rejilla 3/4) |
| Chacarera | 6/8, negra con puntillo 80 | 0↓* 48↓ 96↑ 144 chasquido* 192↓ 240↑ | 0 raíz* 144 quinta* | ciclo 576: c1 6/8 parche 0*/144*, aro resto; c2 3/4 parche 288*/384*/480*, aro 336/432/528 |
| Vidala | 3/4, negra 66 | 0↓* 192↑* | 0 raíz* (gate 270) | caja 0*/96*/192*, 240 suave |
| Baguala | 3/4, negra 60 | — | — | caja 0*/96*/192* (golpe regular) |
| Huayno | 4/4 (= dos compases 2/4), negra 100 | por negra: corchea + dos semicorcheas (0/48/72…); acento 0* y 192* | 0* 96 192* 288 | parche 0*/96/192*/288, aro 144/336 |
| Libre | FREE (ventana 288), negra 60 | 0↓ 120↑, sin acentos | 0 (gate 280) | — |

Huayno: es binario y el compás de seis corcheas no lo representa. No se forzó a 6/8 ni se agregó una métrica nueva (cambio de interfaz compartida): se usa `SS_MUSIC_4_4` existente (384 ticks) con dos compases 2/4 escritos dentro, acentos en 0 y 192. **Pendiente coordinador**: decidir si agregar `SS_MUSIC_2_4 = 4` (192 ticks, pulso negra) en el reloj; sería aditivo y no cambia IDs existentes. Con 4/4, `metric_at` marca BAR cada 384 y no en 192.

BPM: valores de trabajo para tener una cifra declarada con unidad; no son medidos ni de fuente. Requieren escucha.

## Referencias consultadas (búsqueda web 2026-12-09; lectura parcial vía resumen del buscador, no se copiaron partituras)

- Jornadas de Investigación en Disciplinas Artísticas y Proyectuales (JIDAP 2019), FBA-UNLP, eje 1, trabajo 07: describe en zamba/chacarera compases equivalentes 6/8–3/4 **superpuestos, no alternados**, y asocia el 6/8 al registro agudo (aro del bombo, chasquido de la guitarra) y el 3/4 al grave (parche). https://jornadassecyt.fba.unlp.edu.ar/JIDAP2019/jidap/eje1/eje1-07.pdf — base de la decisión zamba: rasguido/chasquido en rejilla 6/8, parche y bajo en 3/4.
- Mola, Jornadas SeCyT FBA-UNLP (eje 3): estructura rítmica común a muchos ritmos 3/4–6/8 del folklore argentino, en enseñanza de bombo legüero. https://jornadassecyt.fba.unlp.edu.ar/Jidap_pdf/eje_3/Mola.pdf
- Trabajos de la misma línea indican compases pares percibidos en 3/4 en la chacarera — base del ciclo de bombo 6/8 | 3/4 (576). Fuente exacta a confirmar por lectura completa: https://jornadassecyt.fba.unlp.edu.ar/Jidap_pdf/eje_3/Tajan.pdf
- EcuRed, "Zamba": registra el debate sobre la métrica (6/8 puro; mixto 3/4 base y 6/8 melodía, atribuido a Juan Falú; 3/4 puro según Ábalos y Herrera). https://www.ecured.cu/Zamba — motivo para no imponer una sola lectura y exponer rejilla por capa.
- Paredes, J. P., tesina (UNCuyo) sobre bombo legüero, con transcripciones de patrones (cap. 2.6.1 según el buscador; no leído). https://25.bdigital.uncu.edu.ar/objetos_digitales/21695/paredes-juan-pablo-tesina.pdf
- Huayno: repositorio PUCP, "Análisis del huayno moderno: la organización rítmica interpretada desde lo tradicional" https://repositorio.pucp.edu.pe/index/handle/123456789/184415 y Wikipedia "Wayno" https://www.wikipedia.com/wiki/Wayno — 2/4 predominante, primer tiempo acentuado seguido de dos breves. La célula "corchea + dos semicorcheas" es **interpretación propia** compatible con esa descripción, no una cita literal.
- Vidala y baguala: no se encontró en esta sesión una fuente pública con patrón de caja verificable. Las tablas (caja por negra; baguala sólo caja) son **aproximación propia** basada en conocimiento general (canto con caja), pendiente de fuente y escucha.

Las fuentes de calidad desigual (wikis) sólo sostienen rasgos generales; ninguna tabla de ticks sale literalmente de una partitura.

## Evidencia

Entorno: WSL Ubuntu-24.04, gcc 13.3.0 (Ubuntu 13.3.0-6ubuntu2~24.04.1), base `e5332cc`. Ejecutado con script invocado como `wsl -d Ubuntu-24.04 -- bash <script>` (sin expansión externa de `$?`).

```
gcc -std=c11 -g -Wall -Wextra -Wpedantic -Werror -O2 -Isrc/music src/music/ss_music_clock.c src/music/ss_music_profile.c tests/music/test_profile.c -o /tmp/tp && /tmp/tp
profile: checks=1551155 failures=0   (rc=0)
mismo con -O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all
profile: checks=1551155 failures=0   (rc=0)
```

Cobertura: pertenencia de ticks al ciclo y orden; acentos exactos por perfil/capa y acento > no acento en velocity; M04 (zamba 6/8 vs 3/4, chacarera 288 vs 576, mismo ancla, compás global intacto vía `ss_music_metric_at`); M05 (libre: sin BAR/BEAT/acento); M14/M16 (±3 en 6 perfiles × 6 capas × 40 semillas: |d|≤3, anclas fijas, sin salir del compás, orden estricto, gate ≥1 y off nominal, alcanza ±3; velocity ±3 con cota ±2·humanize_ticks y dominio propio en `test_m16_velocity`); particiones 1/31/64/127/288 con capacidad 5 y reanudación; semilla 0 ≡ 0x6D2B79F5; CAPACITY y reanudación exacta; entradas inválidas con salidas intactas; anclas en `UINT64_MAX-2000`, `UINT64_MAX-5` y `UINT64_MAX`.

Render textual: `render_profiles [humanize] [seed]` emite CSV de 8 compases/ventanas por perfil y capa (504 ataques + cabecera). `render_profiles 0 1` sha256 `ac4cc64aa38f2ad229a29f153c61ddf61817eed3cc3a45101f3d2e27b68d13d3`; `render_profiles 3 1` sha256 `3a6df3694a9b6d02033bf4bb6559a27a31235072074238746965c3c86ba125d8`. `render_profiles 4` sale con 1. No es WAV ni aprobación musical.

## Pendientes

1. Escucha humana de los seis perfiles (render audible requiere integración bridge/audio).
2. Lectura completa de las fuentes y, si corresponde, ajuste de tablas citando página.
3. Decidir `SS_MUSIC_2_4` para huayno y la derivación por contador del PRNG.
4. Velocity sin humanizar; rel_pitch sólo en bajo (raíz/quinta abajo); armonía real la resuelve el generador con snapshot de acorde.
5. ~~Variación por frase (fills, silencios, cierres)~~: entregada con `ss_music_phrase_vary` (desplazamiento diatónico, ritmo acotado, adorno y inflexión de velocity) en la entrega `0963738` de music_engine (`ss/f2-variation`). El lead de escena incorpora pregunta, respuesta y variación (`SS_SCENE_LEAD`).

> **Actualización 2026-12-09.** El huayno usa `SS_MUSIC_2_4` (192 ticks) desde `e8280c2`. Las menciones anteriores a «4/4 (dos compases de 2/4)» y al 2/4 como pendiente quedan superadas. Ver [ADR-0003](../decisions/0003-perfiles-ritmicos-prng-y-huayno.md) y [render M15](f2-render.md).

> **Actualización 2026-12-09 (entrega `0963738`).** La variación por frase se incorporó con `ss_music_phrase_vary`; el punto 5 quedó cerrado por la entrega. El resto de pendientes (escucha humana, fuentes completas, rel_pitch/armonía) sigue abierto.

> **Actualización 2026-12-09.** El huayno usa `SS_MUSIC_2_4` (192 ticks) desde `e8280c2`. Las menciones anteriores a «4/4 (dos compases de 2/4)» y al 2/4 como pendiente quedan superadas. Ver [ADR-0003](../decisions/0003-perfiles-ritmicos-prng-y-huayno.md) y [render M15](f2-render.md).
