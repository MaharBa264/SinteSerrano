# ADR-0002 — comando único y límites F1

Fecha local: 2026-12-07. Responsable: coordinador. Estado: aceptado; CI integrada47961116091 verde y evidencia verificada, sin cambios funcionales upstream.

## Decisión y alternativas
Se mantiene NACHTFAHRT exacto por gitlink. Entre conservar sondas con pins duplicados, modificar la base antes de desarrollar música o unificar el build sin cambios funcionales, se elige la última opción.
tools/baseline.py lee upstreams.lock.json: verifica gitlink/HEAD/árbol/fuentes limpias, dependencias por hash/commit y usuariospace por digest Docker Linux amd64. prepare puede descargar; el build se ejecuta sin red. No instala software global en el host ni controla hardware.
La imagen oficial Emsdk6.0.13 fue inspeccionada, no supuesta. Rueda Pillow/hash y dependencias tipográficas nativas se fijan antes de aprobar el perfil. Se conserva RAQM/tabular spacing, sin fallback que altere fuentes o layout.
Todos los pasos escriben logs y reportes separados host/contenedor; un fallo corta el proceso. No aceptar una suite verde que omitió modelos de actualización o WASM. El paquete se construye dos veces y se comparan hashes completos; no se publica binario/release.

## Contratos y fuentes
Se adoptan los [contratos compartidos v1](../contracts/README.md) revisados con ambos especialistas. Se acuerdan dominios de tiempo, identidad, seis capas, orden, memoria y recuperación antes de crear nuevas implementaciones.
El gate F1 pide mapa/contratos y baseline sin cambios funcionales; no pide trasladar todo amb.c a una arquitectura nueva. Esa extracción preventiva añadiría riesgo sin validar requisitos nuevos. Se difiere a cambios pequeños F2/F3 con regresiones, bajo dueño único del monolito.
Las firmas futuras no son un ABI persistido ni protocolo USB activo. Codec, mapa final, slots, polifonía y tiempos físicos deben medirse; no se trasladan reservas de otros upstream.

## Costes y límites
Docker requerido para el perfil reproducible; el checkout local actual no dispone de daemon y .git está protegido. CI inicializa realmente el submódulo y verifica el mismo comando. No simular una inicialización local.
Kernel/daemon/red de preparación no son herméticos; quedan registrados. El contenedor y cada insumo de build sí se fijan/verifican. No atribuir el rendimiento de CI a la UC25HQ80.
No hay flasheo, cambios de particiones/bootloader/rescate ni aprobación de1.0. La revisión PCB pendiente no bloquea; las pruebas físicas y musicales finales sí requieren intervención humana.
