# Chacarera (perfil 2)

Base: [chacarera-investigacion.md](chacarera-investigacion.md). Estado:
v3.1, pendiente de escucha del propietario.

## Invariantes

- 6/8 y 3/4 superpuestos, no alternados: los agudos (chasquido, aro)
  marcan las negras con punto del 6/8 y los graves (bordonas, parche) el
  "dos-tres" del 3/4.
- La primera negra del 3/4 queda vacía en el grave; el primer golpe del
  compás no es el más fuerte.
- El eje aro/parche del bombo no se altera; los adornos se agregan en
  posiciones candidatas sin desplazarlo.

## Qué hace el motor (v3.1)

Tempo por defecto: 108 negras con punto (medias de corpus de Mola:
102 a 110 según modalidad de bombo).

| Corchea | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| Guitarra | chasquido 90 | | bordonas ↑ 98 | chasquido 84 | bordonas ↓ 110 | |
| Bajo | | | raíz 100 | | quinta 110 | |
| Bombo (eje) | aro 92 | | parche 103 | aro 84 | parche 112 | |

- Guitarra en modo tético 1 de Taján: la segunda negra del 3/4 hacia
  arriba (de agudas a graves) y la tercera hacia abajo, la más fuerte.
- Bombo "llamador" de 8 compases: eje completo en todos; un golpe suave de
  parche al final del compás 4 y un repique de tres semicorcheas
  (corcheas 5½, 6 y 6½) en el 8, en crescendo, que anuncia la vuelta.

## Forma (v1)

`src/music/ss_music_form.c`: chacarera simple, 56 compases por vuelta,
que se repite (primera y segunda).

| Sección | Compases | Armonía (La menor) | Arreglo |
|---|---:|---|---|
| Introducción | 8 | Am Am E7 E7 · E7 E7 Am Am | bombo entra en el compás 5 |
| Estrofa | 8 | Am Am E7 Am · G7 C E7 Am | completo |
| Interludio | 8 | como la introducción | completo |
| Estrofa | 8 | como arriba | completo |
| Interludio | 8 | como la introducción | completo |
| Estrofa | 8 | como arriba | completo |
| Estribillo | 8 | G7 C G7 C · E7 Am E7 Am | completo |

Todas las secciones miden 8, el ciclo del bombo llamador: su repique del
compás 8 anuncia siempre un cambio de sección. Cada estrofa cierra
E7 → Am. Introducción de 8 fija para toda la pieza, como pide el informe.

## Melodía (v1)

`src/music/ss_music_melody.c`, capa 4 (lead), timbre de violín en el
render. Generativa por semilla y determinista. Reglas, todas verificadas por
`tests/music/test_melody.c`:

- (v2: el mismo generador sirve a zamba, gato y chamamé.) Grupos de cuatro compases: el 1 es el más denso, el 2 empieza con la
  síncopa ligada desde la 6.a corchea del 1, el 3 continúa y el 4 resuelve
  con una nota larga (Mola: densidad máxima en 1 y 5, síncopa entre 1–2 y
  5–6).
- Los compases 5 y 6 repiten el ritmo y el contorno de 1 y 2, reajustados
  a la armonía (repetición fragmentaria con cambio de cierre, Santillán).
- Anacrusa de dos corcheas por grados conjuntos hacia el inicio de la frase
  siguiente; la estrofa cierra en La.
- Movimiento por segundas, terceras y cuartas (96 % hasta una cuarta en 64
  semillas), saltos de hasta una sexta mayor, ámbito Re4–Fa5, apoyos en tonos
  del acorde (≥ 80 %), Sol# sobre E7.
- Las estrofas comparten melodía; introducción e interludios comparten tema;
  el estribillo tiene la suya.

## Pendiente (no implementado)

Requiere capas que el motor aún no tiene; ver la especificación del
informe.

- Melodía: ornamentos (Santillán), semicorcheas que imiten repiques al
  inicio o cierre de frase, y que el bombo "cantador" dialogue con sus huecos.
- Forma doble (12 compases) e introducción de 6; dominantes secundarias.
- Trunca como eje ortogonal a simple/doble: cierre de grupos de dos
  compases en el tercer pulso del 3/4, con remate y armonía en el mismo
  lugar.
- Bombo contextual: modalidades básico, llamador, cantador y arreglado;
  repiques condicionados por la posición formal.
- Variedad de chasquidos (seco, vibrado, abanico) y los otros tres modos de
  rasgueo (un tético y dos acéfalos).
- Humanización correlacionada por frase en lugar de desvío independiente
  por golpe.
