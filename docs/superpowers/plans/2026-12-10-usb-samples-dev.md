# Endpoint USB de muestras para el banco DEV

Base `c991797`. Se conservan Web Serial y SSXF v1. FINISH publica una generación íntegra en uno de dos bancos RAM de 4 096 frames PCM16. Una cancelación conserva la última generación activa.

1. Probar el receptor de flujo C con fragmentación, contrapresión y cierre. Procesar SSXF en el bucle principal y mantener la voz sintética del banco DEV.
2. Probar en el emulador el envío de un WAV con el código Web Serial de la app. Comparar CRC, metadata y generación, y cubrir límite, cancelación y reconexión.
3. Enlazar la aplicación con el CDC de NACHTFAHRT. Reutilizar descriptores e ISR, acotar las copias y descartar bytes viejos al cambiar de conexión.
4. Registrar pruebas y presupuesto. La enumeración real, el audio simultáneo, la reproducción del sample cargado y la persistencia física quedan fuera de este banco.
