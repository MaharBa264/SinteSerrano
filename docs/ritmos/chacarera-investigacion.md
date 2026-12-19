# Chacarera argentina como gramática para un motor musical generativo

## Alcance, fuentes y límites del análisis audiovisual

El video indicado corresponde a **“El origen de las especies. Chacarera”**, episodio de la serie de Canal Encuentro conducida por Juan Quintero. La copia de YouTube enlazada por vos fue publicada en 2015; Educ.ar conserva oficialmente el episodio dentro de la serie *El origen de las especies*, publicada originalmente en 2013. La serie recorre canto con caja, milonga surera, carnavalito, cueca, zamba, tonada cuyana, chacarera y chamamé. citeturn843519youtube3turn743158search1turn516280search0

**Límite importante:** en esta investigación pude acceder a la ficha, metadatos y descripción del video, y existe en la web una transcripción/resumen de terceros con marcas temporales. No tuve acceso instrumental directo al flujo de audio de YouTube ni a una reproducción fotograma por fotograma que me permita afirmar que escuché personalmente cada golpe, nota o rasgueo del episodio. Por eso no voy a presentar ninguna transcripción musical como si hubiera sido tomada directamente del audio del video. La página de terceros sitúa, por ejemplo, la explicación rítmica alrededor de 05:56, la danza alrededor de 09:59, la forma alrededor de 11:26 y la instrumentación alrededor de 13:10, pero esas marcas deben considerarse **referencia secundaria**, no mediciones realizadas aquí sobre el audiovisual. citeturn743158search0turn843519youtube3

Para la especificación musical conviene dar mucho más peso a fuentes argentinas que sí explicitan su metodología. Las dos más valiosas para SinteSerrano son el trabajo de María Alejandra Santillán sobre **105 chacareras santiagueñas**, elaborado como tesis de maestría en la UNLP, y el proyecto de Mola/Taján sobre un corpus de **150 chacareras de distintas épocas y regiones**, basado en audición, ejecución y transcripción. A eso se suma *Cajita de Música Argentina*, material pedagógico producido por organismos culturales y educativos argentinos y con aportes de músicos como Facundo Guevara y Juan Falú. citeturn714441view0turn945843view0turn782486view0turn675780view0

Esto obliga a una primera decisión de arquitectura conceptual para el firmware: **“chacarera” no debería ser un patrón MIDI único sino una familia de comportamientos con invariantes fuertes y zonas de variación**. Taján encuentra al menos cuatro modos de rasgueo con grooves diferentes; Mola clasifica la percusión en comportamientos básico, llamador, cantador y arreglado; y los materiales pedagógicos remarcan que la variante mostrada es una posibilidad arraigada, no “la única chacarera correcta”. citeturn359883view1turn359883view0turn675780view1

## Forma: simple, doble y trunca no son tres categorías equivalentes

La distinción más importante para programar correctamente el género es ésta: **simple/doble describe principalmente la extensión formal; trunca/no trunca describe principalmente la organización rítmico-cadencial**. Por lo tanto, los ejes son ortogonales: puede existir una chacarera simple trunca, simple no trunca, doble trunca o doble no trunca. El material de *Cajita de Música* define como simple la de segmentos temáticos de 8 compases y como doble la de 12; define la condición trunca, en cambio, por la rítmica interna de las frases. citeturn675780view1turn916100view6

Una plantilla musical pedagógica muy útil es:

| Segmento | Chacarera simple | Chacarera doble |
|---|---:|---:|
| Introducción | 6 u 8 compases | 6 u 8 |
| Estrofa / segmento temático | 8 | 12 |
| Interludio | 6 u 8 | 6 u 8 |
| Estrofa | 8 | 12 |
| Interludio | 6 u 8 | 6 u 8 |
| Estrofa | 8 | 12 |
| Estribillo / segmento final | 8 | 12 |

Este diseño aparece explícitamente en el material oficial de ensamble y coincide con la descripción formal de la bibliografía universitaria: introducción, estrofas, interludios y estribillo, repetidos en una “primera” y una “segunda” de la danza. La tesis de Santillán confirma además que la macroforma prototípica está fuertemente organizada por la alternancia de secciones instrumentales y temáticas, aunque su corpus también muestra desvíos y ampliaciones; es decir, el firmware debe manejar **modelos prototípicos con excepciones**, no reglas absolutas. citeturn675780view1turn843519search7turn133833view0

La chacarera **trunca** merece un estado propio en el generador. En el corpus de 150 piezas estudiado por Mola, 29 —19 %— fueron clasificadas como truncas. Su rasgo más consistente fue un grupo rítmico-melódico de **dos compases** que reaparece con pequeñas variaciones y termina en el **tercer tiempo del 3/4**; ese cierre debe ocurrir al final del último grupo de cada segmento para que la condición trunca resulte inequívoca. En el mismo análisis, los compases impares de ese patrón tienden a percibirse en 6/8 y los pares en 3/4, con síncopa entre ambos. citeturn945843view1turn916100view0

Eso significa que **“trunca” no debe implementarse como “mover la última nota un poquito”**. Debe afectar simultáneamente el fraseo melódico, el ritmo armónico y el comportamiento del bombo de cierre. Mola señala expresamente que las truncas presentan particularidades en los repiques finales y el ritmo armónico, aunque su rasgo distintivo más fuerte está en el estrato rítmico-melódico. Un material pedagógico oficial resume la idea diciendo que las semifrases suelen cerrar en el tercer pulso de negra. citeturn945843view1turn675780view1

Coreográficamente, la chacarera simple y la doble tampoco son idénticas. La forma simple tradicional articula avance y retroceso, giro, vuelta entera, zapateo/zarandeo, nueva vuelta, otro zapateo/zarandeo, media vuelta y giro final; la vuelta entera puede tener 6 u 8 compases según la versión. La doble incorpora mayor extensión coreográfica: fuentes pedagógicas argentinas señalan dos avances iniciales y giros adicionales después de zapateos/zarandeos. El Ballet Folklórico Nacional también distingue la doble por esos agregados y describe la trunca por su acento final característico, reforzando que son dimensiones distintas. citeturn283858search60turn283858search0

Para SinteSerrano conviene, por tanto, que la forma sea parametrizada así:

| Parámetro lógico | Valores |
|---|---|
| `length_class` | `simple`, `double` |
| `cadential_class` | `regular`, `trunca` |
| `intro_bars` | `6`, `8` |
| `coreographic_mode` | `dance_strict`, `concert_free` |
| `section_role` | `intro`, `verse`, `interlude`, `chorus`, `final` |

Así evitamos el error conceptual de codificar `simple`, `double` y `trunca` dentro de un único enum mutuamente excluyente.

## Matriz rítmica, guitarra y bombo legüero

La chacarera se sostiene en la convivencia de **6/8 y 3/4 equivalentes**, no simplemente en “un 6/8 con acentos raros”. Taján describe el acompañamiento como una superposición: los metros no se alternan ni se excluyen, sino que se entrelazan. El plano agudo —aro del bombo o chasquido de guitarra— referencia habitualmente el 6/8; el plano grave —parche o bordonas— se vincula con el 3/4. El denominado apoyo “dos-tres”, en las segunda y tercera negras del 3/4, es una de las claves del “latido” de la chacarera. citeturn782486view0turn675780view1

Una grilla mínima de **6 corcheas por compás** permite visualizar esa superposición. La siguiente no transcribe una canción concreta; es una abstracción original para implementación, derivada de los apoyos documentados:

| Corchea | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---:|---:|---:|---:|---:|---:|
| Pulso 6/8 | **X** |  |  | **X** |  |  |
| Pulso 3/4 | **X** |  | **X** |  | **X** |  |
| Aro base | **A** |  |  | **A** |  |  |
| Parche base |  |  | **P** |  | **P** |  |
| Guitarra aguda | **CH** |  |  | **CH** |  |  |
| Guitarra grave |  |  | **G** |  | **G** |  |

El patrón de bombo documentado por Mola y por el material de Facundo Guevara mantiene precisamente ese diálogo de aro y parche, y las variaciones tienden a agregarse especialmente al comienzo o al final del compás sin destruir el eje estructural. Mola llega a llamar a los golpes fundamentales “eje estructural” o “latido”, y advierte que su alteración indiscriminada hace perder reconocibilidad al ritmo. citeturn916100view1turn675780view0turn916100view5

Para representar repiques conviene subir la resolución a **12 semicorcheas por compás**:

| Subdivisión | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Aro estructural | A |  |  |  |  |  | A |  |  |  |  |  |
| Parche estructural |  |  |  |  | P |  |  |  | P |  |  |  |
| Slots de adorno |  | ○ | ○ | ○ |  | ○ |  | ○ |  | ○ | ○ | ○ |

Los círculos no significan “tocar siempre”; representan **posiciones candidatas** para variaciones. La fuente pedagógica de percusión define el repique como un recurso que anuncia o antecede un comienzo, final o cambio de sección, y presenta repiques simples, dobles, internos y otros destinados al paso al estribillo. Mola observa igualmente que las variaciones frecuentes aparecen al comienzo o final del compás y distingue el comportamiento “llamador” precisamente por un repiqueteo de un compás que anuncia una nueva sección. citeturn675780view0turn359883view0

Eso permite modelar cuatro personalidades de bombo basadas directamente en la clasificación de Mola: **Básico** mantiene el ostinato con variación pequeña; **Llamador** conserva la base pero activa llamadas en límites formales; **Cantador** dialoga con los huecos melódicos, puede omitir golpes de la base y construir frases de dos o cuatro compases; **Arreglado** participa de cortes, breaks y apoyos de conjunto. En el corpus estudiado representaron aproximadamente 23 %, 36 %, 30 % y 11 %, respectivamente; además, el 76 % de las chacareras con percusión analizadas utilizaba alguna de las tres modalidades más libres y no sólo el patrón básico. citeturn359883view0turn916100view2

Para el firmware eso sugiere que el “repique” no sea una única fill pattern, sino una **gramática de transición** con probabilidades condicionadas por posición formal. Un repique al azar cada cuatro compases produciría muy rápido “bombo con síndrome de baterista ansioso”; lo musical es que el grado de libertad dependa de qué está haciendo la melodía y de si se aproxima un límite formal.

En guitarra hay una evidencia todavía más rica. *Cajita de Música Argentina* describe el **chasquido** como un ataque sobre las cuerdas agudas producido con movimiento descendente mientras parte de la mano apaga las graves; el apagado puede ser total o parcial y el contraste entre registro grave y agudo es estructural. La misma fuente afirma que las segunda y tercera negras del 3/4 deben destacarse y que el primer tiempo no necesariamente es el golpe más fuerte. citeturn675780view2

Taján estudió aproximadamente 150 registros y encontró cuatro grandes modos de rasgueo: dos téticos y dos acéfalos. También constató una diversidad real de chasquidos —secos, medio secos, vibrados, de abanico o silencios— y variaciones en su acentuación. En el plano grave, verificó la presencia constante del “dos-tres”; respecto del movimiento de la mano, encontró como opción claramente predominante que la **segunda negra del 3/4 se ejecute “hacia arriba”, de agudas a graves, y la tercera hacia abajo, de graves a agudas**, con una segunda alternativa menos frecuente en que ambas se hacen hacia abajo. citeturn359883view1turn916100view3turn916100view4

Una plantilla **original de implementación**, no una transcripción histórica, podría ser:

| Posición de corchea | Evento guitarra | Dirección | MIDI vel. inicial sugerida |
|---|---|---|---:|
| 1 | chasquido agudo | descendente | 88 |
| 3 | bordonas / rasgueo grave | agudas→graves | 96 |
| 4 | chasquido agudo | descendente | 84 |
| 5 | bordonas / rasgueo grave | graves→agudas | 108 |

Los números de velocidad son **parámetros de diseño sugeridos**, no mediciones de guitarristas reales. Lo documentado es la jerarquía relativa: diferenciación agudo/grave, diversidad tímbrica de chasquidos y apoyo importante sobre el “dos-tres”, especialmente el tercer tiempo. citeturn675780view2turn359883view2

## Fraseo melódico, síncopa y cadencia

Para un generador melódico, el hallazgo más útil del corpus de Mola es que la chacarera tiene una **organización jerárquica de densidad**. En 127 chacareras simples, los compases 1 y 5 fueron con mucha diferencia los que más frecuentemente presentaron máxima densidad rítmico-melódica; en las dobles reaparece el mismo fenómeno en 1, 5 y 9. Los compases 4, 8 y 12 suelen funcionar como finales de grupos de cuatro compases, con menos movimiento y notas prolongadas o resoluciones provenientes de una síncopa anterior. citeturn945843view0

Esto es extremadamente útil para SinteSerrano: **no distribuir notas por compás con una densidad uniforme**. El motor debería generar “olas” de actividad:

| Posición dentro del bloque de 4 cc. | Rol generativo sugerido |
|---|---|
| compás 1 | mayor actividad / presentación |
| compás 2 | desarrollo / posible síncopa |
| compás 3 | continuación o preparación |
| compás 4 | reducción de densidad / resolución |

En la simple, esa curva se repite en 1–4 y 5–8; en la doble, también en 9–12. Esta regla propuesta reproduce una regularidad del corpus sin copiar ninguna melodía concreta. citeturn945843view0

Los comienzos tampoco son aleatorios. En el corpus de 150 chacareras de Mola, 86 tuvieron comienzo anacrúsico, 45 tético y 19 acéfalo; entre las 86 anacrúsicas, 57 comenzaban con dos corcheas. La chacarera trunca fue distinta: en ese corpus no se encontró ninguna trunca cuyo **comienzo global** fuera anacrúsico, aunque podían aparecer anacrusas internas durante la interpretación. citeturn945843view1turn916100view0

La síncopa es aún más central: 139 de las 150 piezas —92,5 %— presentaban síncopa entre compases en alguna parte del segmento temático A, concentrándose especialmente entre 1–2 y 5–6; en las dobles reaparece la tendencia al comenzar el grupo 9–12. Por tanto, un generador que coloque todas las notas “a tierra” puede acertar timbres y armonía y aun así sonar genéricamente folklórico, no específicamente chacarera. citeturn945843view1turn945843view2

Santillán llega a conclusiones complementarias a partir de 105 obras santiagueñas: predominan los movimientos por **segundas, terceras y cuartas**, y el ámbito melódico más habitual es aproximadamente una sexta, seguido de la octava. Su análisis formal trabaja con repetición total, repetición fragmentaria, cambio de cierre, transposición, expansión/contracción interválica y ornamentación como procedimientos para relacionar motivos. citeturn118313view3turn133833view1turn322376view0

Para el motor generativo conviene entonces construir frases a partir de **motivos de dos compases**, no nota por nota independientemente. Un motivo debería admitir transformación conservando identidad: repetición parcial, desplazamiento, cambio de las últimas dos o tres notas, ornamentación y síncopa añadida o retirada. *Cajita de Música* recomienda explícitamente experimentar con poner síncopas donde no las hay, quitarlas para tocar “a tierra” y cerrar con repiques; eso encaja muy bien con una gramática de transformaciones en vez de un generador puramente estocástico. citeturn675780view1

Para las truncas la restricción debe endurecerse. El bloque básico es de dos compases, con el primero generalmente más activo y el segundo dirigido al cierre en el tercer pulso del 3/4. La tesis de Santillán también identifica finales femeninos en ese tercer pulso como mecanismo de chacarera trunca y sugiere que los ritmos de semicorcheas pueden imitar repiques de bombo al inicio o cierre de frases. citeturn945843view1turn118313view1

La armonía debería responder a la frase, no al revés. Santillán encontró como ritmo armónico frecuente **un acorde por compás**, con articulación en los acentos métricos y fuerte presencia de cadencias V–I; documenta además enlaces diatónicos y dominantes secundarias dentro del repertorio. Eso permite implementar primero una capa funcional sencilla y después introducir mayor variedad armónica sin perder la gramática rítmica. citeturn133833view1

## Introducciones, interludios, remates y relación con la danza

La introducción no es un “pre-roll” ornamental: fija la longitud de vuelta y prepara el comienzo coreográfico. Las fuentes pedagógicas argentinas documentan introducciones e interludios de **6 u 8 compases**; en danza, una vuelta entera puede corresponder también a 6 u 8 compases. Durante la introducción los bailarines permanecen fuera de la secuencia principal, habitualmente acompañando o esperando el comienzo del primer segmento. citeturn675780view1turn283858search60turn283858search61

Por eso el firmware debería conservar un `intro_bars` global por pieza y no elegir 6 u 8 independientemente cada vez. Si una pieza arranca con una lógica formal de seis compases y después el generador produce interludios arbitrarios de ocho sólo porque “también son legales”, puede romper la previsibilidad coreográfica. Esto es una **inferencia de diseño** basada en la asociación documentada entre forma musical y danza. citeturn283858search60turn283858search61

Los interludios cumplen una doble función: reestablecen la célula instrumental característica y preparan la próxima estrofa. En un motor generativo resulta útil distinguir entre `intro_theme` e `interlude_variation`: pueden compartir la misma identidad motívica pero el interludio puede reharmonizar, desplazar registros o incorporar más actividad de bombo. La documentación muestra que las secciones de introducción e interludio forman parte estable de la arquitectura aunque la ejecución instrumental concreta pueda variar considerablemente. citeturn675780view1turn843519search7

El **remate** debe entenderse como comportamiento cadencial de conjunto y no como un sample aislado. El material de percusión de Facundo Guevara establece que el repique puede anunciar un comienzo, un final o un cambio de sección; presenta uno específico para entrada de estrofa, otro como variación interna y otro para anunciar el estribillo. En las truncas, además, el remate tiene que respetar el desplazamiento cadencial hacia el tercer pulso del 3/4. citeturn675780view0turn945843view1

Una máquina de estados musical adecuada sería conceptualmente:

`INTRO → VERSE_A → INTERLUDE → VERSE_A' → INTERLUDE → VERSE_A'' → CHORUS/FINAL → turnaround → segunda`

En simple los segmentos temáticos duran normalmente ocho compases; en doble, doce. Para un modo estrictamente bailable, la máquina debería impedir expansiones arbitrarias dentro de esos segmentos. Para un modo concierto o experimental podría permitir extensiones, codas o breaks, porque el propio corpus académico contiene desviaciones respecto de la forma prototípica. citeturn916100view6turn133833view0

## Tiempo, dinámica y humanización sin inventar datos

Aquí hay que separar con especial cuidado **evidencia** de **ingeniería**. Mola sí midió los tempos promedio de su corpus y observó que muchas interpretaciones presentan oscilaciones por estar tocadas sin metrónomo. Según su clasificación de percusión, encontró medias aproximadas de **negra con puntillo = 110 BPM para “Básico”, 107 para “Llamador”, 102 para “Cantador” y 104 para “Arreglado”**. También observó que las modalidades más dialogantes tendían a ser más lentas que el ostinato básico. citeturn359883view0turn916100view2

Esto da una convención útil para el firmware: expresar el tempo principal en **negras con puntillo por minuto**, porque referencia directamente el pulso binario del 6/8. Es imprescindible guardar también la unidad: `104 BPM` sin especificar si significa negra o negra con puntillo es ambiguo. Los 102–110 BPM de negra con puntillo equivalen, matemáticamente, a aproximadamente 153–165 negras por minuto si un secuenciador externo interpreta BPM como negras; no es otro tempo, sino otra unidad de referencia. citeturn359883view0

No encontré en estas fuentes argentinas una medición empírica publicada del tipo “el parche se atrasa 11,4 ms respecto de la grilla” o “el segundo chasquido se adelanta 7 ms”. Por tanto, **no sería correcto presentar offsets de milisegundos como propiedades científicamente establecidas de la chacarera**. Taján sí demuestra variabilidad dinámica y tímbrica en los chasquidos, y Mola documenta oscilación global del tempo sin metrónomo, pero ninguno de esos trabajos ofrece un mapa estadístico de microtiming por golpe. citeturn782486view0turn359883view0

Para una primera versión de SinteSerrano propongo, por tanto, parámetros explícitamente marcados como **hipótesis de implementación**, destinados a ensayo auditivo y posterior calibración con grabaciones:

| Parámetro | Punto inicial sugerido | Naturaleza |
|---|---:|---|
| variación de tempo lenta | ±1–2 % | hipótesis de ingeniería |
| offset de golpes estructurales | 0 a ±4 ms | hipótesis |
| offset de golpes secundarios | ±3–10 ms | hipótesis |
| adornos/repiques | hasta ±12 ms | hipótesis |
| variación velocity golpe estructural | ±3–6 | hipótesis |
| variación velocity adorno | ±6–12 | hipótesis |
| correlación temporal | 2–8 compases | hipótesis |
| random independiente por hit | evitar | recomendación de diseño |

El punto crucial no son esos números —deben poder modificarse— sino la **forma de la aleatoriedad**. La documentación describe una ejecución en que las variaciones tienen función: anuncian secciones, responden a la melodía, resaltan determinadas posiciones y modifican timbre y articulación. Por inferencia, conviene usar ruido correlacionado y reglas dependientes de frase, no `random(-10,+10)` independiente sobre cada evento. citeturn675780view0turn359883view0turn359883view1

La dinámica tampoco debe randomizarse alrededor de un valor uniforme. Taján encuentra chasquidos secos, vibrados y de abanico, así como diferentes jerarquías de acentuación; *Cajita de Música* insiste en que las segunda y tercera negras del 3/4 deben destacarse y que el primer golpe puede ser relativamente sutil. Por tanto la velocity debería derivarse de una **curva jerárquica de acentos** y después recibir una perturbación pequeña. citeturn675780view2turn359883view1

## Especificación generativa propuesta para SinteSerrano

La siguiente representación no reproduce ninguna chacarera existente. Es una plantilla original orientada a programación, construida a partir de los invariantes documentados.

```json
{
  "genre": "chacarera",
  "length_class": "simple",
  "cadential_class": "regular",
  "meter_model": {
    "primary_grid": "6_eighths",
    "fine_grid": "12_sixteenths",
    "simultaneous_meters": ["6/8", "3/4"]
  },
  "tempo": {
    "unit": "dotted_quarter_bpm",
    "nominal": 104,
    "provenance": "implementation_default_not_measurement"
  },
  "form": {
    "intro_bars": 8,
    "verse_bars": 8,
    "interlude_bars": 8,
    "chorus_bars": 8,
    "two_part_dance": true
  },
  "bombo": {
    "role": "llamador",
    "structural_events": [
      {"step12": 1, "sound": "aro",    "velocity": 92},
      {"step12": 5, "sound": "parche", "velocity": 103},
      {"step12": 7, "sound": "aro",    "velocity": 88},
      {"step12": 9, "sound": "parche", "velocity": 112}
    ],
    "fill_policy": {
      "allow_internal": true,
      "probability_increase_near_section_end": true,
      "preserve_structural_axis": true
    }
  },
  "guitar": {
    "mode": "tetica_1",
    "events": [
      {"step12": 1, "action": "chasquido", "register": "high",
       "direction": "down", "velocity": 88},
      {"step12": 5, "action": "rasgueo", "register": "low",
       "direction": "high_to_low_strings", "velocity": 96},
      {"step12": 7, "action": "chasquido", "register": "high",
       "direction": "down", "velocity": 84},
      {"step12": 9, "action": "rasgueo", "register": "low",
       "direction": "low_to_high_strings", "velocity": 108}
    ]
  },
  "melody": {
    "phrase_unit_bars": 2,
    "macro_group_bars": 4,
    "density_peaks": [1, 5],
    "preferred_intervals": ["2nd", "3rd", "4th"],
    "syncopation": "frequent",
    "transformations": [
      "partial_repeat",
      "change_ending",
      "intervallic_shift",
      "ornament",
      "remove_or_add_syncopation"
    ]
  },
  "humanization": {
    "status": "engineering_hypothesis",
    "tempo_wander_percent": 1.5,
    "structural_hit_max_offset_ms": 4,
    "secondary_hit_max_offset_ms": 10,
    "velocity_jitter": 5,
    "correlated_not_independent": true
  }
}
```

Para convertirlo en **trunca**, no bastaría con cambiar una bandera. El generador debería sustituir la lógica cadencial: frases rítmico-melódicas de dos compases, alternancia perceptiva 6/8→3/4, síncopa de enlace y resolución del último grupo en el tercer pulso del 3/4; el bombo debería activar un remate compatible y la armonía debería resolver en ese mismo lugar estructural. citeturn945843view1turn916100view0

Para convertirlo en **doble**, el cambio principal sería extender los segmentos de 8 a 12 compases y añadir un tercer grupo de cuatro; la curva de densidad debería entonces presentar zonas de alta actividad alrededor de los compases 1, 5 y 9, según el patrón estadístico observado por Mola. No corresponde cambiar automáticamente el carácter cadencial: una doble puede seguir siendo regular o trunca. citeturn945843view0turn675780view1

Los criterios de validación de una salida generada deberían ser musicales antes que informáticos. Una secuencia candidata puede considerarse convincente cuando mantiene simultáneamente la tensión 6/8–3/4, diferencia timbres agudos y graves, conserva el apoyo grave “dos-tres”, organiza la melodía por bloques de frase y no por eventos independientes, concentra actividad al comienzo de grupos de cuatro compases, emplea síncopas de manera estructural, utiliza repiques con función formal, y respeta correctamente la diferencia entre extensión simple/doble y cadencia regular/trunca. Todos esos elementos aparecen como rasgos recurrentes o jerarquizados en los estudios de UNLP y en *Cajita de Música Argentina*. citeturn782486view0turn945843view0turn945843view1turn359883view0turn675780view1

El criterio negativo es igualmente importante: si el motor genera siempre el mismo ostinato de bombo, todas las guitarras con idéntico chasquido, melodías de densidad constante, fills puramente aleatorios y cuantización perfecta, técnicamente podría conservar el “compás”, pero perdería varias de las propiedades que los estudios describen como constitutivas de la interpretación. Por eso la arquitectura más fiel para SinteSerrano es **un núcleo de invariantes rítmicos más capas de comportamiento contextual**, no una colección de loops. citeturn359883view1turn359883view0turn675780view2

Finalmente, las variantes regionales deben quedar abiertas como perfiles y no fijarse todavía a partir de estereotipos. Taján formula explícitamente la cuestión de por qué santiagueños y tucumanos rasguean de manera diferente y su corpus detecta múltiples modos de groove, pero el material aquí revisado no proporciona suficiente evidencia cuantitativa para convertir esas etiquetas regionales directamente en parámetros cerrados. Lo correcto para una futura etapa sería medir grabaciones de intérpretes identificados por procedencia y escuela —timing, dinámica, direcciones de rasgueo, densidad de repiques y balances 6/8–3/4— y recién entonces construir presets como `santiagueno`, `tucumano`, `salteno` u otros. Hasta contar con esos datos, el firmware debería hablar de **modos de ejecución** en vez de atribuirles una región de manera automática. citeturn782486view0turn359883view1