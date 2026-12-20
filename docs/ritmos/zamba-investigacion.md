# Zamba: investigación para el motor generativo

Informe propio (2026-12-19), redactado a partir de las fuentes citadas; las
decisiones de implementación están marcadas como tales.

## Forma

- La forma estándar, ligada a la danza, es una introducción, dos estrofas y
  un estribillo, cada uno de doce compases; luego se repite todo con otra
  letra (primera y segunda). Así la describen un estudio sobre la zamba carpera
  publicado por la UNL (revista del ISM) y Villanueva sobre "Zamba de la
  cruz", que cita a Aguilar (2005) para la estructura "típica de 12
  compases".
- Cada sección de doce compases se divide en tres frases de cuatro (4+4+4).
  Alejandro Martínez (UNLP, "Zamba y Formenlehre") llama a las tres frases
  de la estrofa exposición, diferenciación y conclusión, y el estribillo
  arranca con una función de contraste.
- Existen variantes: un estribillo de 4+3+4 (Zamba de Lozano) y una
  introducción de nueve compases ("Zamba azul", artículo en *Huellas*, UNCuyo).
- **Decisión:** introducción de 8, estrofa 12, estrofa 12 (misma música),
  estribillo 12: 44 compases por vuelta. Las dos estrofas comparten
  melodía.

## Melodía

- Cada frase de cuatro compases de 6/8 lleva unos dieciséis ataques,
  agrupados como 7–5–4 o 5–5–6; en 7–5–4 los dos primeros grupos terminan en
  tiempo débil y el último en tiempo fuerte (estudio de la zamba carpera).
  La síncopa es parte de la melodía y las transcripciones que la omiten la
  empobrecen.
- Isabel Aretz (1952) señala el uso de los grados 6 y 7 de la escala menor,
  elevados o naturales, y la convivencia del modo menor con su relativo
  mayor (bimodalidad); distintas secciones evocan eólico, dórico o menor
  melódica.
- **Decisión:** las células de la chacarera ya suman unos quince ataques por
  frase con la síncopa ligada; se reutilizan. Frases de 12 compases: A,
  B (diferenciación, motivo nuevo) y A' (conclusión, retoma el motivo de A).
  Sol# sobre E7; el estribillo pasa por Do mayor.

## Ritmo y tempo

- La zamba es lenta, en 6/8 con hemiolia; el bombo legüero es central. Una
  referencia de divulgación da 60 a 80 negras con punto (Melodigging); se
  mantiene el tempo aprobado de 60.
- El rasguido y el bombo de la v3 ya fueron aprobados por el propietario.

## Armonía

- No se encontró una tabla de progresiones de corpus como la de Santillán
  para la chacarera. **Decisión** de diseño en La menor, un acorde por
  compás, respetando la bimodalidad documentada:
  - Introducción: Dm Am E7 Am · Dm Am E7 Am.
  - Estrofa: Am Am E7 Am · G7 C E7 Am · Dm Am E7 Am (exposición en la
    tónica, diferenciación por el relativo mayor, conclusión cadencial).
  - Estribillo: C G7 G7 C · C7 F E7 Am · Dm Am E7 Am (contraste en el
    relativo mayor y vuelta a la menor).

## Fuentes

- Estudio sobre la zamba carpera, revista del ISM (UNL): bibliotecavirtual.unl.edu.ar/publicaciones/index.php/ISM/article/download/13715/19121/50987
- Material de cátedra sobre la forma de la zamba, SEDICI-UNLP: sedici.unlp.edu.ar/handle/10915/197095
- Martínez, "Zamba y Formenlehre", SEDICI-UNLP: sedici.unlp.edu.ar/handle/10915/118697
- Villanueva, "Zamba de la cruz" para guitarra de siete cuerdas, *RIT* (SITB): rit.sitb.edu.ar/index.php/rit/article/download/24/23/48
- "Zamba Azul y la renovación de la canción", *Huellas* (UNCuyo): bdigital.uncu.edu.ar/objetos_digitales/2590/garciahuellas6-08.pdf
- Serie *El origen de las especies*, episodio "Zamba" (Canal Encuentro, educ.ar).
