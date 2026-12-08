# Licencias y procedencia

El código de SinteSerrano que derive de NACHTFAHRT y sus cambios se distribuye bajo GPL-3.0-only; texto en LICENSE. No se convierte la licencia de los componentes o muestras a una licencia propia.

El baseline se referencia por submódulo third_party/nachtfahrt, commit 5c3d69c4a04421cf4d06390e31eed0bf1271cf92. Conservar íntegros su LICENSE, LICENSING.md, copyrights y avisos de archivos, incluidas porciones MIT, MPL-2.0, Apache-2.0 y fuentes OFL. La fuente correspondiente de cualquier distribución debe incluir esa revisión y los cambios/scripts realmente usados; un enlace móvil no basta.

El SDK JieLi no está vendorizado: origen/tag/commit y hashes en upstreams.lock.json; su LICENSE raíz Apache-2.0 se leyó en CI. El toolchain no se redistribuye; se registra hash y versión. Los jobs no publican binarios ni paquetes como artefactos de producto.

El perfil de build F1 usa imagen Emsdk por digest, rueda Pillow por SHA256 y payload libfribidi0 por versión/SHA256, sólo para generar fuentes preservando RAQM. No se enlaza FriBidi en firmware ni se redistribuye esa biblioteca; el paquete fijado incluye su copyright en usr/share/doc/libfribidi0/copyright. Se extrae en .baseline, sin instalación global/postinst. Orígenes e identidad exacta constan en el lock y evidencia del inventario.

AISLING, ECHOFIELD y Felucca son referencias auditadas, sin motores trasplantados a SinteSerrano. No se incluyen muestras privadas, bancos ni arte de esos proyectos como contenido propio. Las grabaciones con permisos ambiguos permanecen excluidas de la identidad de producto; cada asset que se seleccione requerirá origen, licencia, hash y transformación.

Inventario y límites: [research/licenses.md](docs/research/licenses.md), [música](docs/research/music.md), [audio](docs/research/audio.md) y [baseline](docs/BASELINE.md). SinteSerrano no está afiliado a M-VAVE, Hügelton ni los autores upstream.
