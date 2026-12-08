# SinteSerrano

Firmware de folklore ambiental generativo para M-VAVE FM-1. Música autónoma, improvisación en escala, paisajes de San Luis y muestras propias convertidas en instrumentos y drones.

Estado: fases 0 y 1 concluidas. NACHTFAHRT v1.0.2 fijado como baseline, comando reproducible y contratos música/audio acordados. CI verifica firmware/paquete pi32v2,49 checks con32 escenarios y WASM, sin cambiar comportamiento upstream. Sigue el motor musical de F2; todavía no hay firmware propio validado ni release.

Build: [instrucciones y límites](docs/BUILD.md). Comando único: python3 tools/baseline.py all, con Docker Linux amd64 y submódulo inicializado. [Evidencia F1](docs/research/f1-validation.md).

Consultar [estado y siguiente acción](docs/STATUS.md), [auditorías](docs/research/README.md) y [decisión de base](docs/decisions/0001-base-y-limites-de-reutilizacion.md). Hardware objetivo identificado previamente por el propietario: UC25HQ80, JEDEC 0xB36014, 1 MiB; capacidad total y espacio utilizable se documentan por separado.

## Desarrollo
Leer [AGENTS.md](AGENTS.md), [visión y requisitos](docs/PRODUCT.md), [arquitectura y auditoría](docs/ARCHITECTURE.md), [motor musical](docs/MUSIC.md), [sampler](docs/SAMPLER.md), [plan y pruebas](docs/ROADMAP.md), [coordinación Codex](docs/CODEX.md) y [estado](docs/STATUS.md).

Proyecto independiente del firmware folklórico anterior. No modificar bootloader ni flashear automáticamente. El código derivado conserva GPL-3.0-only; [avisos y procedencia](THIRD_PARTY_NOTICES.md). Cada muestra que se incorpore requiere licencia y origen verificados.
