# A04 — Hardware objetivo y regiones

Fecha de registro: 2026-12-07. No hubo flasheo, borrado, cambio de bootloader ni acceso de escritura USB en esta sesión.

## Identificación aportada por el propietario
Datos comunicados el 2026-12-07 sobre pruebas realizadas el **2026-11-30**:

| Campo | Valor | Procedencia |
|---|---|---|
| Modelo | M-VAVE FM-1, nueva generación | propietario |
| Flash | UCUN UC25HQ80 | identificación previa del propietario |
| JEDEC / Flash ID | 0xB36014 | lectura previa informada; no repetida hoy |
| Capacidad total | 1 MiB / 8 Mbit | propietario |
| Chip Key | 0x980F | parámetro técnico informado; no credencial personal |
| Firmware original | V015 | propietario |
| M-Bootloader | 2.4-395e6cc | propietario |
| Identidad de build previa Felucca | FM-1_900 | identifica software, no geometría de flash |
| Revisión exacta de PCB | pendiente | no bloquea investigación ni desarrollo |

El propietario informa instalaciones y pruebas satisfactorias de firmwares alternativos, incluidas compilaciones propias de Felucca y NACHTFAHRT v1.0.2. Es evidencia histórica de compatibilidad del objetivo, sin logs, SHA de binarios ni métricas adjuntas. No equivale a probar un futuro binario SinteSerrano.

## Contraste con código fijado
NACHTFAHRT v1.0.2 = `5c3d69c4a04421cf4d06390e31eed0bf1271cf92`.

- [fm1_flash.h](https://github.com/FartyPants/fm1-nachtfahrt/blob/5c3d69c4a04421cf4d06390e31eed0bf1271cf92/firmware/hal/fm1_flash.h): FL_JEDEC_OK admite explícitamente 0xB36014 y 0x856014. El comentario identifica UC25HQ80 y P25Q80 como partes de 1 MiB. Es una allowlist en código, no nueva medición física.
- [main_fm1.c](https://github.com/FartyPants/fm1-nachtfahrt/blob/5c3d69c4a04421cf4d06390e31eed0bf1271cf92/firmware/src/app/main_fm1.c): al arrancar lee ID; flash_ok habilita persistencia solo para IDs admitidos.
- [fm1pkg_make.py](https://github.com/FartyPants/fm1-nachtfahrt/blob/5c3d69c4a04421cf4d06390e31eed0bf1271cf92/tools/fm1pkg_make.py): KEY = 0x980F coincide con el dato informado; UFW_CHIP = AC791N. No ejecutar instaladores para comprobarlo.
- No se verificaron hoy tiempos de borrado/programación de la UC25HQ80 ni comportamiento ante fallas de alimentación.

## Capacidad total frente a regiones declaradas
Estas son reservas del candidato NACHTFAHRT, **no un nuevo particionado SinteSerrano ni espacio libre disponible**.

| Región | Dirección / tamaño declarado | Interpretación |
|---|---|---|
| Cabecera/SPL | flash [0, 0x4000) según empaquetador | conservar; sin autorización para modificar |
| Imagen de app | APP_SLOT = 0x8DFBC = 581564 B | capacidad máxima de imagen, no tamaño usado |
| Imagen flash empaquetada | FLASH_SIZE = 0x93000 | longitud del contenedor upstream; no total del chip |
| Ventana principal de datos | flash [0x97000, 0xE0000), 299008 B | reserva compartida; requiere inventario de propietarios |
| Calibración del panel | dos sectores desde 0xDC000 | dentro de la ventana anterior; no disponible para samples |
| Staging de actualización | [0xE0000, 0xE5000) permitido por driver | conservar intacto; no asignar samples |
| Globales | [0xFC000, 0xFF000) permitido por driver | proyecto usa dos sectores desde 0xFC000 |
| Resto | no asignado por esta auditoría | no declarar libre ni escribir |

El store [storage.c](https://github.com/FartyPants/fm1-nachtfahrt/blob/5c3d69c4a04421cf4d06390e31eed0bf1271cf92/firmware/src/storage.c) usa copias A/B, CRC y cabecera final para objetos de hasta 3840 B. Eso no implementa todavía persistencia de samples grandes ni prueba transferencia simultánea con audio.

El driver permite operaciones de actualización además del store. Un futuro protocolo de samples deberá limitarse a regiones auditadas para datos; no heredar toda la allowlist del driver como permiso de importación.

## Criterios para el objetivo UC25HQ80
1. Conservar la HAL y la allowlist de IDs del upstream fijado.
2. Probar en host los límites/overflow antes de cualquier escritura futura.
3. Mantener explícitos sectores reservados, copias, tamaños y propietario de cada rango.
4. Medir el baseline en el FM-1 con intervención humana y procedimiento upstream antes de ampliar voces; la aceptación final del binario propio pertenece a F6. Nunca flashear automáticamente.
5. La revisión PCB pendiente no bloquea. El mapa final de samples, build reproducible y margen medido sí siguen pendientes.
