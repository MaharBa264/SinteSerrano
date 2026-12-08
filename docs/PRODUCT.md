# Visión y requisitos v0.1
SinteSerrano es un instrumento de bolsillo, no un DAW ni un reproductor de canciones. Inspirado en NACHTFAHRT y en paisajes puntanos. Encendido = música; intervención = diálogo. No exigir teoría musical. Mantener controles expresivos inmediatos.
## Requisitos de aceptación 1.0
| ID | Requisito | Evidencia |
|---|---|---|
| R01 | Música autónoma continua | 60 min sin bloqueo ni silencio no previsto |
| R02 | 3/4, 6/8 y acentos cruzados; modo libre | pruebas de ticks y acentos |
| R03 | Capas separadas: drone, cuerdas 1/2, percusión, lead, paisaje | mute/solo/volumen independientes; degradación solo acordada |
| R04 | Teclas blancas asignadas a escala estable; negras efectos | pruebas exhaustivas por tonalidad y modo |
| R05 | Frase de tres o más notas y pausa, respuesta y variación | escenario determinista y escucha |
| R06 | Sample propio importado sin reflashear firmware | transferencia, reinicio y reproducción |
| R07 | Sampler cromático interno con nota raíz y afinación | medir tonos de muestra patrón |
| R08 | Sample como drone sostenido, loop suave y acorde | render y escucha sin clics |
| R09 | Drone granular con controles de densidad, tamaño, posición | render y estabilidad |
| R10 | Filtros, eco, reverb, shimmer, freeze y control en vivo | escenarios de UI y audio |
| R11 | Seis escenas originales | presets reproducibles, escucha humana |
| R12 | Persistencia segura de muestras y ajustes | reinicio, interrupción, datos inválidos |
| R13 | Editor web español, importar/grabar, recortar, afinar y transferir | pruebas de navegador y USB |
| R14 | Emulador web y manual español | paridad funcional documentada |
| R15 | Firmware compatible con variante exacta del FM-1 | compilación, mapa, pruebas físicas humanas |
| R16 | Distribución reproducible y licencias | fuentes, avisos, hashes, instrucciones |
| R17 | Descargar desde el FM‑1 una composición hecha en el equipo | crear y guardar una composición, leerla por USB en la app y comprobar notas, tempo y duración en el JSON y en el MIDI exportado |
| R18 | Tocar el FM‑1 desde la aplicación web | probar ataque, nota sostenida y apagado por USB con teclado, mouse y pantalla táctil |
| R19 | Interpretación inalámbrica por Bluetooth LE MIDI | probar en el FM‑1 con una plataforma compatible y verificar desconexión, apagado de notas y reconexión |

La misma aplicación web reúne transferencia de samples, descarga de composiciones y control MIDI. USB es la primera vía de archivos y BLE MIDI la primera vía inalámbrica de interpretación. [Aplicación web](COMPANION.md).
## Escenas propuestas
Amanecer serrano (guitarra y quena), Quijadas (drone oscuro y viento), Camino de tierra (chacarera), La última vidala (caja y voz), El arroyo (charango y agua), Noche puntana (guitarra, coro y ecos). Tempos y tonalidades son decisiones creativas pendientes de escucha. Priorizar belleza, dinámica, espacio y silencios sobre cantidad de funciones. Escala es modo por defecto; asistencia acorde y cromático libre son opciones, no deben cambiar inesperadamente la asignación de teclas.
