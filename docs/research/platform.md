# A01 — Entorno y coordinación

Fecha: 2026-12-07 (America/Argentina/Buenos_Aires). Base local: `ea492ac0f163447bcb17f793b82807378b35afde`.
Repositorio: https://github.com/MaharBa264/SinteSerrano . No se inspeccionó ni modificó el proyecto folklórico previo.

## Resultado comprobado
- Dos subagentes reales activos: music_engine y sample_audio; leen sus roles de agents/.
- Escritura exclusiva: music.md y evidence/music-*; audio.md y evidence/audio-*. Coordinador: resto de documentación y configuración CI.
- GitHub connector devolvió permisos push/admin. Se creó la rama remota codex/f0-coordination desde la base exacta.
- Checkout local permanece en main: no fue posible crear refs en .git. No afirmar que los commits remotos están en el historial local.
- No hay archivos de firmware en el proyecto inicial; no existe una suite de producto ejecutable.

## Comandos locales y resultados
Ver [salida resumida](evidence/platform-local.txt). Windows 11 build 26300; Git 2.55.0.windows.3; Python 3.12.10; Node v24.19.0.
No se encontraron en PATH gh, make, cmake, clang, gcc, arm-none-eabi-gcc ni emcc. Esto no prueba ausencia en todo el disco.
Pillow, mido y rtmidi no están importables en el Python consultado.

`git switch -c codex/f0-coordination` falló al crear .git/refs/heads/codex.
`Add-Content .git/info/exclude '/.local/'` fue denegado.
Dos intentos de clone local fallaron al inicializar sh (NtCreateDirectoryObject, 0xC0000022); no se crearon checkouts de especialistas.
`wsl --list --verbose`: Wsl/E_ACCESSDENIED.
`docker version --format '{{.Server.Version}}'`: no existe pipe dockerDesktopLinuxEngine.
`urllib.request.urlopen` a PyPI: getaddrinfo failed. Red de shell no utilizable; GitHub connector y web sí consultan fuentes.

## Alternativa ejecutada
Documentación en rutas exclusivas, revisión del coordinador y commits en ramas remotas mediante API. No hay git add/commit/push local, worktree creado, instalación global ni sandbox desactivado.
CI Linux es una sonda del baseline sin cambio funcional. Dependencias dentro de venv, acciones fijadas por SHA, permisos contents:read y sin acceso al dispositivo.

## Límites de reproducibilidad
Ubuntu-24.04 de GitHub es una imagen móvil: guardar ImageVersion y versiones reales en cada corrida.
Pillow se fija por versión para la sonda; antes del baseline distribuible fijar hashes de dependencias e imagen.
Las sondas CI app-only pi32v2, paquete de referencia y WASM compilaron y pasaron sus verificadores; ver [presupuesto](budget.md) y [verificación](validation.md). No se publicó paquete ni se ejecutó hardware. BASELINE.md upstream contiene mediciones históricas de DUB-1/BERLIN: no son mediciones de SinteSerrano ni del tag auditado.
