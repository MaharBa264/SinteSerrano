# Plan ejecutable
| Fase | Entregables | Gate |
|---|---|---|
| 0 | Auditorías upstream/hardware/licencias, comparación base, presupuesto y ADR | evidencia y decisión reproducible |
| 1 | Baseline exacto vendorizado/fork, build y emulador, tests, mapa de archivos/contratos | baseline pasa sin cambios funcionales |
| 2 | Reloj, escalas, perfiles, frases, UI base | tests deterministas, renders |
| 3 | Sampler melódico, loops, importador, almacenamiento | tests audio, límites, recuperación |
| 4 | Granular, percusión, escenas y aplicación web | presupuesto, pruebas integradas de transferencia, composiciones y control MIDI |
| 5 | RC, manual español, regresiones, emulador, instalador | CI verde y revisión de seguridad |
| 6 | Pruebas físicas guiadas por USB y BLE MIDI, escucha, correcciones, release | aprobación humana explícita |
Fases 2 y 3 pueden correr en paralelo tras congelar contratos. Si una falla, mantener baseline y seguir tareas independientes.
## Backlog inicial
A01 coordinador: comprobar herramientas Windows/WSL, permisos y Git; A02 música: auditar NACHTFAHRT/AISLING, ritmo/armonía/memoria; A03 audio: auditar ECHOFIELD/Felucca y samples; A04 coordinador: hardware, mapa flash, licencias; A05 comparar y elegir base; A06 build baseline y tests; A07 contratos y rutas por agente; A08 prototipo reloj; A09 sample afinado offline; A10 integrar y medir; A11 editor/USB; A12 granular; A13 presets; A14 manual y RC.

## Avance verificado — 2026-12-07
F0 concluida: A01–A05 y verificación software A06 con evidencias en [research/validation.md](research/validation.md). Baseline NACHTFAHRT v1.0.2 fijado por [ADR-0001](decisions/0001-base-y-limites-de-reutilizacion.md). Host/32 escenarios, firmware/paquete de referencia, modelos de actualización y WASM pasan en CI; sin flasheo ni aceptación física.
F1 concluido: [BASELINE.md](BASELINE.md), [BUILD.md](BUILD.md) y [contratos v1](contracts/README.md). Comando único/lock por digest/hash, fuente intacta,24 tests Linux y49 checks requeridos con32 escenarios pasan en [CI47961116091](https://github.com/MaharBa264/SinteSerrano/actions/runs/47961116091). A07 semántica/propiedad acordadas; extracción/adaptadores por etapas F2/F3. Siguiente A08 reloj y escalas; A09 fuente/pitch offline puede avanzar en paralelo bajo contratos. [STATUS](STATUS.md) mantiene commits, riesgos y acción concreta.
## Pruebas y aceptación

El banco DEV de integración pasó una hora simulada de teclado, voz PCM, liberación y recuperación tras pánico. La aplicación enlaza para pi32v2 y la prueba física sigue pendiente. [Estabilidad y diagnóstico del banco](research/f5-dev-stability.md).

La integración de F2/F3 reúne seis perfiles rítmicos, captura manual, ALL_OFF/ACK, perfiles v3, variaciones de frase y renders M15. La app incorpora recorte, afinación y transferencia SSXF hacia dos bancos RAM del firmware en el emulador. La reproducción de una muestra cargada en el teclado DEV pasó el recorrido integrado C/WASM y el enlace pi32v2; la regresión completa del baseline pasó. Quedan la escucha de perfiles, las pruebas de USB y BLE físicos y el backend auditado de flash. [Matriz de aceptación](research/f2-f3-acceptance.md). [Endpoint USB DEV](research/f3-usb-endpoint-dev.md) · [teclado DEV](research/f3-usb-keyboard-dev.md).

La UI cuenta con una primera escena animada de identidad serrana y folclórica. Se verificaron la vista previa web y el modelo de movimiento en host. La pantalla del instrumento forma parte de la integración física. [Pañuelo serrano](research/panuelo-serrano.md).

Tercer tramo F2/F3 verificado en host. La sesión manual conserva el snapshot de escala, toma el lead y cierra con una pausa de 192 ticks. El almacén simulado exige CRC, recupera una generación íntegra después de cortes y protege muestras en uso. Siguen pendientes UI y recuperación de audio en F2, y persistencia física y transferencia en F3. [Pruebas](research/f23-capture-store-validation.md).

Segundo tramo F2/F3 verificado en host. El puente conserva fase y retima apagados pendientes. La voz PCM añade fundido, ataque y release. La CI genera un WAV breve de motivo y respuesta. F2 requiere todavía captura en vivo, UI, perfiles y renders de escena. F3 requiere importación, persistencia y recuperación. [Evidencia](research/phrase-voice-validation.md).

Primer tramo F2/F3 verificado el 8 de diciembre de 2026. A08 aporta reloj de tempo fijo, acentos métricos y nueve escalas. A09 aporta una fuente PCM16 mono y reproducción afinada offline. La CI ejecuta ambas suites y una prueba de composición. El gate F2 conserva retiming, frases, UI y renders. El gate F3 conserva loops, importador y almacenamiento. [Resultados y límites](research/core-validation.md).

CI host + firmware + WASM donde proceda. Tests con semillas, límites, fuzz de parser, sanitizers host si disponibles. Guardar comandos y logs, medir mapa y tiempo de audio vs baseline; definir gate CPU con margen medido y cero underruns en prueba prolongada. Render escenas 2-5 min para revisión y prueba de estabilidad >=60 min. Hardware humano: modelo/flash confirmado, actualización por procedimiento upstream, arranque, sonido, controles, USB, BLE MIDI, persistencia, temperatura/estabilidad y recuperación documentada. Las pruebas de interrupción de datos se hacen primero en simulación. El release requiere R01–R19 y revisión humana.

## Prioridad de entrega — 11/12/2026

El informe técnico aportado por el propietario orienta la primera alfa tocable. Conservamos NACHTFAHRT fijado y el reloj de 96 PPQN. La primera escena será una chacarera con bombo de parche y aro, rasgueo de guitarra y lead manual. VNL‑1 aporta la idea de separar digitación y gesto; Tessera, la de variar según sección. Evaluar código, licencias y muestras por revisión antes de incorporarlos.

1. Conectar los eventos existentes de chacarera a un mezclador DEV con tres partes audibles. Proveer sonidos de fábrica originales para tocar desde el arranque. El panel debe permitir iniciar, detener, ajustar tempo y silenciar acompañamiento mientras se toca el lead.
2. Entregar un WAV de dos minutos con base, vuelta y cierre, además de la misma escena interactiva en WASM. Verificar que cada parte se oye y se silencia por separado, que cambiar tempo mantiene el pulso, que reemplazar el sample conserva la nota y que el bus no satura. Revisar musicalmente el rasgueo y el diálogo con el bombo.
3. Enlazar esa escena para pi32v2 y preparar una instalación manual para la UC25HQ80 tras verificar retorno V015 y cabecera protegida. Medir en la unidad tiempos de bloque, stacks y underruns durante interpretación y transferencia. La decisión de instalar corresponde al propietario.

Las seis capas siguen en el alcance de 1.0. Después de la primera escena vienen el banco persistente con mapa auditado, descarga de composiciones y control remoto por USB, luego BLE MIDI y granular según presupuesto medido. Evaluar fm1-base sólo ante una limitación reproducible de la base actual. La capacidad flash de otros firmwares y su calibración de radio no establecen regiones disponibles para SinteSerrano.
