# ADR-0001 — Baseline NACHTFAHRT y reutilización por componentes

Fecha: 2026-12-07. Responsable: coordinador.
Estado: **aceptado para el baseline F1; fase 0 concluida**. Compilación, recursos y pruebas software verificados; gate F1 abierto por inmovilización operativa y contratos nuevos.
Es una decisión reversible de ingeniería dentro del encargo del propietario, no una aceptación 1.0.

## Contexto y evidencia
Producto: folklore ambiental autónomo con intervención manual, memoria de frase, seis capas y sample propio como melodía/drone/granular.
Auditorías: [música](../research/music.md), [audio](../research/audio.md), [hardware objetivo](../research/hardware.md), [licencias](../research/licenses.md), [presupuesto](../research/budget.md).
Los informes fijan commits completos y distinguen código, declaración upstream, prueba propia e historial informado.

## Alternativas comparadas
| Base | Ventaja comprobada en fuente | Brecha/costo para este producto |
|---|---|---|
| NACHTFAHRT v1.0.2, 5c3d69c4a04421cf4d06390e31eed0bf1271cf92 | Memoria de motivos, captura >=3 notas y respuesta; teclado por grados; cinco capas, FX, host/web; whitelist UC25HQ80 coincide con objetivo históricamente probado | Reloj global 4/4; falta percusión independiente y sampler importable; monolito música/DSP exige extracción o turnos exclusivos |
| AISLING, 93d5fe802a39735eff2aede6e5bab54177b97ff7 | Misma familia musical; cuerdas/ornamentos/aires y packs editables | Aires ternarios sobre 4/4; packs no son samples; cambios extensos de plataforma; plugin JUCE con licencia separada |
| ECHOFIELD, 005c76dad3ad19ce49c11f5e5d708f17d2d9565e | Granular real y codec IMA por bloques con seek, editor/USB y app MIT | Una fuente global; no motor de frase/armonía requerido; reemplazo puede perder muestra anterior; mapa propio |
| Felucca 1.8.4, a099e112dafc1654127ad5c9e560257dd0d31159 | Sampler por zonas/raíz, editor y YIN; granular con índice; soporte UC25HQ80 declarado | Adaptación musical amplia; slots no conservan anterior al reemplazar; presupuestos y arquitectura diferentes |

Construir plataforma y musicalidad desde cero agrega riesgo sin evidencia de una ventaja necesaria. Fusionar motores completos suma buffers, control y almacenamiento incompatibles por contrato; compartir el nombre FM-1 no resuelve esa integración.

## Decisión
1. Medir y validar **NACHTFAHRT v1.0.2 exacto** como baseline inicial de SinteSerrano; conservar plataforma/HAL y loader sin cambios.
2. Preservar experiencia de memoria, prioridad manual y teclado estable como regresiones, sin copiar la identidad de sus escenas.
3. Usar ECHOFIELD como referencia para codec/seek/lectura compartida; evaluar helpers de Felucca para editor/afinación. Solo importar archivos concretos tras cerrar licencia, tests y presupuesto.
4. No importar paquetes completos AISLING, plugins de escritorio, arte, grabaciones ambiguas ni mapas de flash de otros proyectos.
5. El firmware derivado de NACHTFAHRT deberá conservar GPL-3.0-only y los avisos de componentes. No se inventa una licencia permisiva para ese conjunto.
6. Registrar UC25HQ80 0xB36014 / 1 MiB como objetivo identificado por el propietario el 30/11. PCB pendiente no bloquea; pruebas propias del binario final siguen siendo humanas.

## Consecuencias y condiciones para avanzar
- R02 requiere reloj con compás/pulso/longitud de secuencia separados; no se acepta un patrón de 12 pasos como transporte 6/8 completo.
- R03 mantiene seis capas independientes; no se sacrifica percusión ni otra capa para ahorrar voces.
- R12 requiere conservar sample previo hasta publicación de un reemplazo válido, con capacidad de staging auditada. No se adopta el reemplazo destructivo de los referentes.
- F0 cierra con resultados actuales, presupuesto estático medido y decisión reproducible: host, app-only, paquete y WASM están separados en validation.md. CPU/stack en el dispositivo siguen pendientes; no se inventa margen medido.
- F1 exige baseline inmovilizado con fuentes/avisos, build completo y WASM, pruebas originales sin cambios funcionales y mapa/contratos. Un app-only DEV no sustituye paquete ni validación física.
- No congelar API ni repartir amb.c entre dos editores. Tras F1: extraer módulos pequeños bajo coordinación, asignar rutas y acordar interfaz antes de música/audio en paralelo.
- Cambiar de base si las mediciones muestran que cumplir todas las capas/sampler requiere una pérdida musical no autorizada o cambios de plataforma desproporcionados; dejar la evidencia y un ADR sucesor.

## Trabajo pendiente inmediato
Sondas concluidas con logs, fallos y skips preservados. F1 debe cerrar comando único y lock de dependencias, inicialización del submódulo y contratos; el mapa final de samples y procedencia de assets siguen sujetos a auditoría específica. No iniciar desarrollo funcional antes de cerrar F1.
