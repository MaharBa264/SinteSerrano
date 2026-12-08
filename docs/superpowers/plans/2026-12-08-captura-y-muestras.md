# Captura en vivo y publicación de muestras

Base `89c7e4a4e4ef1139d984f52ccc6b8cfe531d1d3f`. F2 y F3 avanzan en paralelo en host. La aceptación física sigue en el roadmap.

1. Música implementa la sesión de teclado en `src/music/ss_music_live` con pruebas propias. Debe conservar el snapshot durante la frase y entregar un motivo únicamente después del silencio de cierre.
2. Coordinación agrega reserva por identidad para teclas manuales en `src/bridge` y conecta la captura mediante `ss_manual_session`. El primer ataque manual apaga el lead automático activo, cancela sus próximos ataques y conserva otras capas. Cuando la sesión musical rechaza una entrada o se completa el cupo del bridge, el adaptador conserva la sesión anterior. Las notas manuales usan el primer frame no comprometido y permanecen válidas al cambiar el tempo.
3. Audio implementa un almacén C11 para un slot lógico en `src/storage/ss_sample_store` con dos bancos de RAM prestados. El lector sólo ve una generación verificada. El backend host modela la publicación duradera. Un lector activo retiene su banco.
4. Coordinación compila con GCC y Clang bajo sanitizadores y reúne pruebas entre módulos. Los cambios de estado y sus evidencias se publican en un PR borrador antes de avanzar `develop`.

Los cuatro puntos se verificaron en host. El cierre registra la revisión probada y los resultados por compilador. [Evidencia](../../research/f23-capture-store-validation.md).
