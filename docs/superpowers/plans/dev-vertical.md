# Imagen DEV con una voz de teclado

Base `61769f5`. El objetivo del tramo es demostrar el recorrido teclado → sesión → bridge → voz → apagado, con el mismo punto de entrada de NACHTFAHRT en la sonda pi32v2 y su emulador.

1. Probar adaptador C con ataque, silencio tras apagado, orden de dos teclas y pánico sin reataque. Compilar con GCC y sanitizadores.
2. Preparar una copia de `amb.c` con anclas exactas de la revisión fijada. La UI publica sus 16 teclas blancas en una palabra alineada. Audio lee una vez por llamada y es el único dueño de la cola, sesión, anillo y voz. La vista DEV usa Do mayor, tempo fijo y un timbre PCM sintético.
3. Enlazar esa copia en una sonda app-only que ejecuta verificadores upstream y mide secciones. La compilación inerte debe seguir idéntica al baseline. El gate WASM ejecuta el tablero simulado, mide salida y verifica silencio después de soltar.
4. Publicar evidencia del recorrido verificable. La instalación manual exige además medición de recursos y revisión del procedimiento de regreso para la variante objetivo.

Resultado del tramo de software en `82ab4e2`. [Pruebas, límites y próximo tramo](../../research/f5-dev-vertical.md).
