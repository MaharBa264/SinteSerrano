# Arquitectura preliminar / fase 0
No se ha elegido upstream. Comparar NACHTFAHRT v1.0.2, AISLING, ECHOFIELD y Felucca. No asumir que compartir plataforma implica compatibilidad. Registrar URL, commit, licencia, árbol, build, plataforma, sample rate, CPU, RAM, flash, particiones, variantes de chip, almacenamiento y emulador. Priorizar preservar la experiencia musical de NACHTFAHRT y aprovechar soporte ternario y samples si está probado.
## Referencias
- https://github.com/FartyPants/fm1-nachtfahrt/tree/v1.0.2 (README y manual revisados: cinco capas, memoria melódica, piano SEA, efectos, emulador)
- https://github.com/stephencummins/fm1-aisling (confirmar URL y versión, ritmos ternarios y paquetes)
- https://github.com/Philip-Bos/echofield-fm1 (confirmar granular y transferencia)
- https://github.com/hugelton/Felucca (plataforma, síntesis, sample)
- PHREAK, April OS, SLOOP: antecedentes de importación; verificar repositorios y licencias antes de usar.
## Contratos conceptuales (no APIs finales)
Clock: ticks enteros, eventos bar/beat/subdivision, MIDI clock opcional. Music: eventos note_on/off con pitch MIDI, velocity, layer, timestamp; chord/scale snapshots y semilla PRNG. Audio: render por bloque, voces limitadas, lectura sample por ID, parámetros suavizados; nunca asignar memoria ni escribir flash en callback. Storage: manifest versionado, CRC, límites de región y recuperación; UI: comandos a motor por cola segura, no acceder a audio internamente. Editor: protocolo versionado, negociación de capacidades y checksum.
## Auditoría obligatoria
Identificar dispositivo exacto con métodos no destructivos. La identidad FM-1_900 apareció en un build anterior de Felucca, no demuestra variante de flash. Confirmar UC25HQ80 u otra, capacidad y mapa real. Medir baseline build, secciones, pool, stack, peor tiempo de bloque, underruns y almacenamiento. Definir márgenes con evidencia antes de añadir voces. Medir también transferencia y decodificación simultánea. Proponer degradación: reducir polifonía/granos, compartir buffers, reducir duración/slots; no quitar requisitos sin autorización. Mantener HAL y loader upstream intactos. Documentar decisiones con alternativas, tradeoffs y SHA.
