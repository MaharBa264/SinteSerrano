# Contrato de desarrollo
Misión: llevar SinteSerrano hasta 1.0 según docs/PRODUCT.md. Idioma de documentación e interfaz: español. Código y nombres técnicos pueden ser ingleses.
Antes de trabajar leer docs/STATUS.md, ROADMAP.md, ARCHITECTURE.md y el documento de especialidad. El coordinador mantiene STATUS y decisiones; los especialistas entregan evidencias y commits en ramas propias. Usar dos subagentes cuando estén disponibles; si no, hilos separados en worktrees, jamás edición concurrente del mismo archivo. No trabajar en el repositorio folklórico previo.
## Reglas
- No modificar bootloader, particiones ni procedimientos de rescate sin aprobación humana; nunca flashear el hardware automáticamente. No escribir flash fuera de regiones auditadas.
- No inventar resultados de pruebas, compatibilidad, cifras de memoria ni licencias. Registrar comando, SHA, salida, entorno y fallos.
- Preservar baseline reproducible; cambios pequeños, pruebas antes de integrar; no force push, no borrar trabajo ajeno ni publicar releases sin autorización.
- No secretos ni audio privado en Git. Verificar origen y licencia de código y muestras; conservar avisos GPL y fuentes correspondientes cuando aplique.
- No instalar software global, elevar privilegios o desactivar sandbox sin autorización. Preferir entorno reproducible local/WSL si upstream lo requiere.
- Avanzar sin pedir aprobación para decisiones reversibles dentro de requisitos. Si hay bloqueo, registrar evidencia, alternativa y seguir con tareas independientes.
- Antes de terminar un turno actualizar estado, tareas pendientes, commits y siguiente acción concreta. No declarar 1.0 sin pruebas físicas y aprobación musical humana.
## Coordinación
Coordinador: contratos, plataforma, integración, UI compartida, presupuesto y release. Música: reloj, armonía, frases, ritmos, presets. Audio: sampler, DSP, transferencia y editor. Asignar rutas reales tras auditoría; cambios de interfaz requieren acuerdo previo. El coordinador revisa diffs y corre pruebas integradas. No fusionar cambios sin verificar. Ver docs/CODEX.md.
