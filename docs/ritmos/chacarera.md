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

## Armonía (v1)

La menor, un acorde por compás (Santillán): Am | Am | E7 | Am | G7 | C |
E7 | Am (i i V7 i | VII7 III V7 i). El ciclo coincide con el del bombo:
el repique del compás 8 cae sobre el i y anuncia la vuelta.

## Pendiente (no implementado)

Requiere capas que el motor aún no tiene; ver la especificación del
informe.

- Armonía contextual: la v1 es una progresión fija; falta que responda a la
  forma (secciones, trunca) y sume dominantes secundarias.
- Forma: introducción e interludios de 6 u 8 compases (fijos por pieza),
  estrofas de 8 (simple) o 12 (doble), estribillo.
- Trunca como eje ortogonal a simple/doble: cierre de grupos de dos
  compases en el tercer pulso del 3/4, con remate y armonía en el mismo
  lugar.
- Bombo contextual: modalidades básico, llamador, cantador y arreglado;
  repiques condicionados por la posición formal.
- Variedad de chasquidos (seco, vibrado, abanico) y los otros tres modos de
  rasgueo (un tético y dos acéfalos).
- Humanización correlacionada por frase en lugar de desvío independiente
  por golpe.
