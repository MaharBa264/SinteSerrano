# Ritmos

Definiciones e investigaciones de cada perfil rítmico del motor
(`src/music/ss_music_profile.c`, tablas v3). Cada definición separa lo que
el motor ya hace de lo que todavía falta, y distingue lo documentado en las
fuentes de las decisiones de diseño.

| ID | Perfil | Compás | Tempo por defecto | Definición | Investigación |
|---:|---|---|---|---|---|
| 1 | Zamba | 6/8 sobre 3/4 | 60 negras con punto | [zamba.md](zamba.md) | — |
| 2 | Chacarera | 6/8 sobre 3/4 | 108 negras con punto | [chacarera.md](chacarera.md) | [chacarera-investigacion.md](chacarera-investigacion.md) |
| 3 | Gato | 6/8 sobre 3/4 | 92 negras con punto | [gato.md](gato.md) | — |
| 4 | Chamamé | 3/4 | 168 negras | [chamame.md](chamame.md) | — |
| 5 | Libre | sin compás | 60 negras (ventana) | sin acentos ni compás; rasguido y bajo lentos | — |

Vidala, baguala y huayno se retiraron en v3 tras la primera escucha del
propietario (2026-12-19); ver [ADR-0006](../decisions/0006-perfiles-v3-folklore.md).

## Armonía

`src/music/ss_music_harmony.c` (v1): un acorde por compás en progresiones
de 8 compases, alineadas con el ancla del perfil. El motor entrega raíz
relativa a la tónica y calidad (mayor, menor, séptima de dominante); el
voicing de guitarra y el registro los decide audio. Zamba, chacarera y
libre en La menor; gato y chamamé en La mayor. Libre es modal, sin
dominante. Las progresiones de cada ritmo están en su definición.

## Forma

`src/music/ss_music_form.c` (v1): la pieza es una lista de secciones que se
repite; decide la progresión de cada compás y qué capas suenan. Chacarera:
forma simple completa (ver su definición). Los demás perfiles: un bucle de
8 compases hasta tener su investigación.

## Melodía

`src/music/ss_music_melody.c` (v1): melodía generativa por sección en la
capa 4 (lead). Sólo chacarera; reglas en su definición.

## Convenciones

- Ticks PPQN 96: corchea 48, semicorchea 24, compás de 6/8 o 3/4 = 288.
- Corcheas numeradas 1 a 6 dentro del compás: corchea *n* = tick 48·(*n*−1).
- Los tempos se expresan siempre con su unidad (negra o negra con punto).
- Velocidades y gates son parámetros de diseño sujetos a escucha, no
  mediciones de intérpretes.

## Fuentes de referencia

- Serie *El origen de las especies* (Juan Quintero, Canal Encuentro;
  archivo en educ.ar): episodios de chacarera, zamba, chamamé, tonada
  cuyana, cueca, carnavalito, milonga surera y canto con caja. Referencia
  de escucha recomendada por el propietario.
- Taján y Mola, Jornadas de Investigación en Disciplinas Artísticas, UNLP
  (rasgueo y percusión de la chacarera).
- Troitiño, JIDAP 2022, UNLP (rasgueo del chamamé).
- *Cajita de Música Argentina* (educ.ar): material pedagógico de rasgueo y
  bombo.
