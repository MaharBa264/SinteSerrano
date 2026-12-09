# SinteSerrano

Firmware de folklore ambiental generativo para M-VAVE FM-1. Música autónoma, improvisación en escala, paisajes de San Luis y muestras propias convertidas en instrumentos y drones.

Fases 0 y 1 concluidas con NACHTFAHRT v1.0.2 como baseline reproducible. F2 y F3 ya verifican en host captura de frases, respuesta musical, reproducción PCM con bucle y recuperación de muestras en un almacén simulado. El primer WAV está disponible desde la evidencia de CI. [Estado del desarrollo](docs/STATUS.md).

La aplicación web incluye teclado Web MIDI, preparación de WAV y exportación local de composiciones. [Cómo abrirla y alcance de la conexión](docs/COMPANION.md).

**Pañuelo serrano** anima un paisaje puntano con pañuelo y caja sobre los acentos de 3/4 o 6/8. [Vista y pruebas](docs/research/panuelo-serrano.md).

Build: [instrucciones y límites](docs/BUILD.md). Comando único: python3 tools/baseline.py all, con Docker Linux amd64 y submódulo inicializado. [Evidencia F1](docs/research/f1-validation.md).

Consultar [estado y siguiente acción](docs/STATUS.md), [auditorías](docs/research/README.md) y [decisión de base](docs/decisions/0001-base-y-limites-de-reutilizacion.md). Hardware objetivo identificado previamente por el propietario: UC25HQ80, JEDEC 0xB36014, 1 MiB; capacidad total y espacio utilizable se documentan por separado.

## Desarrollo
Leer [AGENTS.md](AGENTS.md), [visión y requisitos](docs/PRODUCT.md), [arquitectura y auditoría](docs/ARCHITECTURE.md), [motor musical](docs/MUSIC.md), [sampler](docs/SAMPLER.md), [plan y pruebas](docs/ROADMAP.md), [coordinación Codex](docs/CODEX.md) y [estado](docs/STATUS.md).

Proyecto independiente del firmware folklórico anterior. No modificar bootloader ni flashear automáticamente. El código derivado conserva GPL-3.0-only; [avisos y procedencia](THIRD_PARTY_NOTICES.md). Cada muestra que se incorpore requiere licencia y origen verificados.
