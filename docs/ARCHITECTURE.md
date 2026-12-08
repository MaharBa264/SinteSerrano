# Arquitectura preliminar / fase 0
Baseline F1 validado sin cambios funcionales: NACHTFAHRT v1.0.2, commit `5c3d69c4a04421cf4d06390e31eed0bf1271cf92`; ver [ADR-0001](decisions/0001-base-y-limites-de-reutilizacion.md), [build F1](BUILD.md) y [ADR-0002](decisions/0002-build-y-contratos-f1.md). Se compararon también AISLING, ECHOFIELD y Felucca; no se integraron motores completos. Los aires ternarios de AISLING no sustituyen su transporte global4/4. Codec/seek y herramientas de audio son referencias con presupuesto/licencia propios.

Evidencias: [índice de investigación](research/README.md), [hardware UC25HQ80 aportado por el propietario](research/hardware.md) y [presupuesto medido app-only](research/budget.md). No asumir que compartir plataforma implica compatibilidad. Priorizar preservar la experiencia musical, mantener las seis capas requeridas y comprobar reloj/samples por separado.
## Referencias
- https://github.com/FartyPants/fm1-nachtfahrt/tree/v1.0.2 (README y manual revisados: cinco capas, memoria melódica, piano SEA, efectos, emulador)
- https://github.com/stephencummins/fm1-aisling (confirmar URL y versión, ritmos ternarios y paquetes)
- https://github.com/Philip-Bos/echofield-fm1 (confirmar granular y transferencia)
- https://github.com/hugelton/Felucca (plataforma, síntesis, sample)
- PHREAK, April OS, SLOOP: antecedentes de importación; verificar repositorios y licencias antes de usar.
## Contratos conceptuales (no APIs finales)
F1 acuerda los [contratos compartidos v1](contracts/README.md), [música](contracts/music.md) y [audio/storage/editor](contracts/audio-storage-editor.md): PPQN96, dominios frame/tick separados, seis capas, identidad, orden y recuperación. Son semántica y mapa de propiedad; ABI, bridge y formatos físicos se implementan y prueban por etapas F2/F3. El baseline permanece intacto.

Clock: ticks enteros, eventos bar/beat/subdivision, MIDI clock opcional. Music: eventos note_on/off con pitch MIDI, velocity, layer, timestamp; chord/scale snapshots y semilla PRNG. Audio: render por bloque, voces limitadas, lectura sample por ID, parámetros suavizados; nunca asignar memoria ni escribir flash en callback. Storage: manifest versionado, CRC, límites de región y recuperación; UI: comandos a motor por cola segura, no acceder a audio internamente. Editor: protocolo versionado, negociación de capacidades y checksum.
## Auditoría obligatoria
Identificar dispositivo exacto con métodos no destructivos. La identidad FM-1_900 apareció en un build anterior de Felucca, no demuestra variante de flash. Confirmar UC25HQ80 u otra, capacidad y mapa real. Medir baseline build, secciones, pool, stack, peor tiempo de bloque, underruns y almacenamiento. Definir márgenes con evidencia antes de añadir voces. Medir también transferencia y decodificación simultánea. Proponer degradación: reducir polifonía/granos, compartir buffers, reducir duración/slots; no quitar requisitos sin autorización. Mantener HAL y loader upstream intactos. Documentar decisiones con alternativas, tradeoffs y SHA.

La [aplicación web](COMPANION.md) separa interpretación MIDI de transferencia de archivos. El navegador prepara el PCM y exporta el formato musical portable. El firmware negocia las operaciones de archivos, prepara snapshots de composiciones y valida la escritura de muestras en el backend de almacenamiento auditado. USB es la primera vía de archivos. BLE MIDI comparte el modelo de notas de interpretación y requiere una prueba física independiente.
