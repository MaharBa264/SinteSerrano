# A04 — Licencias y procedencia

Fecha: 2026-12-07. Esta auditoría distingue la licencia del motor, archivos heredados, herramientas y assets. El código derivado del baseline conserva GPL-3.0-only (LICENSE raíz); la referencia de fuente exacta es el submódulo. No se distribuyeron binarios ni muestras como contenido propio.

| Componente | Evidencia | Reutilización prevista |
|---|---|---|
| NACHTFAHRT v1.0.2 | LICENSE y LICENSING.md en 5c3d69c4a04421cf4d06390e31eed0bf1271cf92: GPL-3.0-only | candidato; derivado conserva GPL y fuente correspondiente |
| Flash-wait y handshake NACHT | fm1_flash_wait.h, tests y cambios procedentes de felucca-bsp/HYP1: MPL-2.0, incorporados al conjunto GPL según LICENSING.md | conservar notices MPL, autoría y procedencia por archivo |
| AISLING | auditoría music.md, commit exacto | estudiar música; no importar plugin JUCE ni assets por suposiciones |
| ECHOFIELD | auditoría audio.md: motor MIT y BSP separado MPL | candidato de referencia para sampler; respetar avisos de cada archivo |
| Felucca | auditoría audio.md: GPL-3.0-only y dependencias diferenciadas | referencia de HAL, sampleio/editor y persistencia |
| Pluck / SEA / MSFA derivados en NACHT | LICENSING.md identifica MIT / MIT / Apache-2.0 respectivamente | conservar notices dentro del conjunto GPL |
| Piano NACHT | VCSL Kawai CC0 según LICENSING.md y cabeceras del asset | verificar trazabilidad de notas transformadas al vendorizar |
| Rain NACHT | grabación propia del autor, permiso específico no suficientemente delimitado en la tabla | no usar como sample SinteSerrano por ahora |
| Water NACHT | espectro ajustado con filtros, sin grabación almacenada según fuente | revisar código GPL y procedencia al importar |
| Barlow y Terminus | archivos de licencia SIL OFL 1.1 en assets/fonts | conservar textos, nombres y condiciones |
| SDK JieLi | CI resolvió el tag al commit d179b4484759423312073f5fbb232501aa491047; leyó LICENSE Apache-2.0 y verificó hashes de los tres binarios usados | conservar licencia/avisos; no se publicó SDK ni paquete |
| Toolchain JieLi | endpoint oficial upstream; archivo 20260730.1 y hash comprobados en CI; términos de redistribución pendientes | uso de compilación en sonda; no redistribuir herramienta |
| PHREAK / SLOOP / April | detalles y SHA en audio.md | no importar bancos/web/arte con permisos ambiguos |

Fuente principal de la cadena NACHT: [LICENSING.md fijado](https://github.com/FartyPants/fm1-nachtfahrt/blob/5c3d69c4a04421cf4d06390e31eed0bf1271cf92/LICENSING.md).
No basta la etiqueta de licencia de la API de GitHub para autorizar todos los assets.

## Obligaciones para F1 y distribución
- Inventario por archivo importado, origen/SHA/hash, licencia y transformaciones.
- Conservar LICENSE, LICENSING y avisos GPL/MIT/MPL/Apache/OFL/CC0 aplicables; no borrar historial de autoría.
- Publicar fuentes correspondientes y scripts de compilación cuando se distribuyan binarios derivados GPL.
- No incluir grabaciones privadas, samples con derechos reservados ni marca/arte upstream como identidad propia.
- Fixtures de pruebas generados o CC0 con evidencia.
- El plugin JUCE de AISLING se audita aparte: no es dependencia necesaria del firmware y su licencia no se deduce de la de AISLING.

## Fuentes no alcanzables en esta sesión
GitHub mirror Jieli-Tech/fw-AC79_AIoT_SDK consultado: 404 para tag/licencia. Gitee y pkgman no fueron accesibles por la herramienta web, pero CI accedió al origen oficial: [run 47893074646](https://github.com/MaharBa264/SinteSerrano/actions/runs/47893074646). [Log durable](evidence/platform-package-success.log) conserva licencia y hashes. El tag es anotado: objeto b02c8c9354c077238ccbf764e36eff53782e1c16, commit resuelto d179b4484759423312073f5fbb232501aa491047. El workflow exige ahora ese commit antes del build. Esto cierra la comprobación raíz del SDK; no sustituye el inventario de todos los assets de un futuro producto.
