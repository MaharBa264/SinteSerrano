# Pañuelo serrano y recuperación

La animación usa un paisaje original de las sierras de San Luis, un pañuelo inspirado en la zamba y un pulso visual de caja. La escena vectorial se dibuja dentro de 240 × 112 unidades para dejar lugar a controles en una futura pantalla de 240 × 240. El arte se comparte entre la vista previa SVG y la aplicación web. El modelo C recibe ticks del transporte y devuelve parámetros visuales sin acceder al audio ni a la pantalla.

- Coordinación implementa la escena, el control web de reproducción y el reloj visual C. Las pruebas comprueban tres acentos en 3/4, dos en 6/8, vuelta de compás y movimiento reducido. La web usa un reloj local de vista previa.
- Música implementa el modelo de recuperación ALL_OFF/ACK con un canal independiente. La prueba rechaza eventos viejos y exige terminar los apagados antes de confirmar.
- Audio implementa un registro candidato de publicación de muestra, con endian y CRC explícitos y pruebas de escrituras parciales en un medio simulado.

Los tres cambios conservan la compilación de referencia. La pantalla, atomicidad y presupuesto físico se validan al conectar los adaptadores al FM‑1.

El 9 de diciembre cerró el paso de animación, con prueba web, modelo C y revisión en Edge. Los otros dos trabajos quedan abiertos al agotarse el tiempo de los agentes antes de una entrega verificable. [Resultados](../../research/panuelo-serrano.md).
