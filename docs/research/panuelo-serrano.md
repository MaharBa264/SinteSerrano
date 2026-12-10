# Pañuelo serrano

La animación original muestra un atardecer inspirado en las paredes rojas de las Sierras de las Quijadas, un pañuelo que ondea y una caja que marca el pulso visual. El pañuelo toma como referencia su uso en la zamba y la caja remite al canto folklórico. Los acentos representan la métrica de este ejemplo. [Sierras de las Quijadas](https://ambiente.sanluis.gov.ar/sierras-de-las-quijadas-un-lugar-para-conocer-y-aprender-sobre-nuestra-biodiversidad/) · [Danzas con pañuelo](https://www.argentina.gob.ar/noticias/agenda-de-cultura-para-el-fin-de-semana-83) · [Caja y canto](https://www.argentina.gob.ar/noticias/territorios-del-canto-una-caja-de-resonancia-para-las-voces-de-las-mujeres-de-nuestro-pais).

La app mantiene la escena quieta hasta pulsar **Animar**. En 3/4 y 6/8 las seis corcheas comparten un ciclo de 288 ticks; en 2/4 el ciclo es de 192 ticks (cuatro corcheas) y los dos puntos sobrantes quedan atenuados. La caja acentúa los pasos 1, 3 y 5 en 3/4, los pasos 1 y 4 en 6/8 y los pasos 1 y 3 en 2/4. La vista previa usa un reloj local equivalente a 120 negras por minuto. Se puede pausar y se detiene al ocultar la página. La preferencia de movimiento reducido presenta la pose neutra. La vista previa autónoma del SVG muestra el ciclo en 6/8. [Arte SVG](../../web/editor/serrana.svg) · [Cómo abrir la app](../COMPANION.md).

El modelo C calcula posición, intensidad y giro desde un tick musical. Reusa la métrica de F2 y mantiene el diseño en 240 × 112 unidades para la futura vista de pantalla. La integración física requiere dibujar la escena desde la UI del firmware con su propio presupuesto. La app web usa el modelo equivalente en JavaScript.

## Verificación

Se probó `4de11c5112111c8d96d1e6dad56c60f416fa5a16` el 9 de diciembre de 2026.

- Node 24.19.0 ejecutó 44 pruebas web en CI. Tres casos nuevos cubren los acentos y el ciclo, el movimiento reducido y los controles en un DOM simulado. [CI web](https://github.com/MaharBa264/SinteSerrano/actions/runs/48284081695).
- El 9 de diciembre se agregó 2/4: ciclo de 192 ticks, acentos 0 y 2, puntos 5 y 6 atenuados. Los vectores cubren 2/4/3/4/6/8, el reinicio de ciclo y el cambio de compás en el DOM simulado. La suite web local pasa 64/64 (incluye el transporte USB). Sin nueva ejecución de CI en este cierre.
- GCC 13.3.0 y Clang 18.1.3 bajo AddressSanitizer y UndefinedBehaviorSanitizer aprobaron los vectores C y las regresiones. El WAV de referencia conserva su SHA256. [CI host](https://github.com/MaharBa264/SinteSerrano/actions/runs/48284081571).
- Edge 158.0.4370.61 mostró el SVG standalone. En un HTML temporal con la misma escena, CSS y controlador incrustados, el DOM real pasó reproducir, cambiar compás, pausar y aplicar movimiento reducido. [Log de evidencia](evidence/serrana-ci.log).

El primer intento Node falló antes de la implementación porque faltaba el módulo. Los comandos para repetir el conjunto se conservan en [BUILD](../BUILD.md) y [COMPANION](../COMPANION.md).
