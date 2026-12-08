# A08 — plan y evidencia del primer tramo musical

Base de trabajo: develop `f4f3c0baccd16eed26b7128231c1b44a07837de0`. Rama propia: `codex/a08-music`. Área aislada: `.local/f2-music`, sin editar upstream ni el checkout compartido. Fecha: 2026-12-08.

## Diseño acordado

Objetivo: primitivas C11 portables de reloj racional PPQN96, posición métrica y mapeo de escala estable. No renderizan audio ni generan frases. No hay dependencias, heap, floats ni extensiones uint128. El coordinador acordó este diseño antes de implementar y autorizó conservar RED para CI sin detener la implementación por ausencia de compilador local.

Alternativas: acumular frames redondeados por bloque produciría deriva y se descarta; usar float/uint128 limitaría portabilidad y se descarta. Se calcula siempre desde ancla de segmento con división cociente/resto y multiplicaciones comprobadas. Este tramo no ofrece cambio de tempo/reanclaje que pierda fase fraccional: el mapa multisegmento y retiming del bridge son un tramo posterior, sin afirmar implementado todo M03.

Archivos nuevos, propiedad de music_engine:

- `src/music/ss_music_clock.h` y `.c`: resultado común local a estas primitivas, configuración de tempo explícita, reloj por segmento, avance y búsqueda absoluta, posición3/4,6/8,4/4 y libre.
- `src/music/ss_music_scale.h` y `.c`: IDs baseline0..7 más menor armónica8, snapshot por valor, mapeo de blanca y pertenencia.
- `tests/music/test_music.c`: pruebas de comportamiento sin arnés externo; retorna fallo incluso con NDEBUG.
- Este informe; no headers compartidos del bridge, ni cambios de build/CI ajenos.

Un segmento define Fs_salida8000..192000, bpm_milli20000..300000, unidad negra96 o negra con puntillo144, tick/frame de ancla y tick actual. Para `dt=tick-anchor`, N=Fs*60000 y D=bpm_milli*ticks_pulso. Se calcula ceil(dt*N/D) sin multiplicar dt*N: separar N=qD+r, dt=kD+s; resultado=dt*q+k*r+floor(s*r/D)+(s*r%D!=0). Cada producto/suma se verifica; s*r<D²<=43200000² cabe en uint64. Se suma frame_ancla con comprobación. Se mantiene error inferior a1 frame respecto de ese segmento, sin depender de pasos/bloques. Errors no cambian estado ni salidas.

El snapshot contiene modo, raíz y revisión por valor; modificar el snapshot siguiente no afecta al vigente. `white_index` es int32; se calcula floor/mod con intermedios int64, y se rechaza pitch fuera0..127. IDs confirmados en evidencia F0 `music-source-excerpts.json`: Ionian0, Dorian1, Phrygian2, Lydian3, Mixolydian4, Aeolian5, pentatónica mayor6, menor7. Menor armónica se agrega como8. No cambia formatos de proyecto ni conecta persistencia.

No hay patrones folklóricos inventados. Los acentos métricos son infraestructura, no perfiles musicales aprobados. 4/4 conserva una capacidad del baseline sin imponerla a3/4,6/8 o libre. Libre no genera BAR/BEAT/SUBDIVISION.

## Plan de implementación y TDD

Spec: `docs/contracts/README.md`, `docs/contracts/music.md` y `docs/MUSIC.md`. Ejecución propia autorizada, coordinador revisa y corre CI. Se aplican writing-plans, executing-plans y test-driven-development.

- [ ] Reloj: escribir casos de unidades, anclas, avance fraccionario vs salto, límites, overflow y estado/salida intactos; conservar implementación RED; implementar cociente/resto seguro; ejecutar CI.
- [ ] Métricas: probar seis corcheas3/4 y6/8,4/4, cruce/ancla tardía, libre y errores; implementar consulta pura.
- [ ] Escalas: probar IDs auditados mediante pitches esperados, las nueve tablas en128 raíces e índices negativos/positivos, INT32_MIN/MAX, datos inválidos y copia de snapshot; implementar tabla y floor/mod.
- [ ] Revisar tipos, punteros, alias/lifetime documentados y límites; verificar archivos/rama; publicar solo rutas propias y evidencia verificable.

Revisión focal: pulse_unit inválido sin mutación; ancla cerca UINT64_MAX; resultado que cabe aunque dt*N no quepa; rango de grado negativo sin truncamiento C; snapshot anterior intacto al cambiar raíz/modo. Todos tienen casos en la entrada C.

Comando Linux desde raíz del árbol entregado:

```sh
cc -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -Isrc/music src/music/ss_music_clock.c src/music/ss_music_scale.c tests/music/test_music.c -o test_music
./test_music
```

Sanitizers host opcionales para revisión: añadir `-fsanitize=address,undefined -fno-omit-frame-pointer -g` y repetir la misma entrada. No se crea binario en Git.

## Evidencia y límites

Preflight Windows/PowerShell7.6.9: `Get-Command cc,gcc,clang,cl,emcc -ErrorAction SilentlyContinue` no encontró compilador visible. No se instala globalmente ni se eleva sandbox. Por instrucción del coordinador se preservará árbol RED para CI independiente; su compilación/fallo y GREEN se registran cuando realmente ocurran. No se declara prueba C pasada por inspección ni por ejecutar una traducción Python.

Pendiente: completar implementación y publicar SHAs para CI coordinador. No se midió firmware/CPU/stack ni se conectó hardware. R01–R16 conservan sus gates. Estado, integración y siguiente acción compartida los registra coordinador.
