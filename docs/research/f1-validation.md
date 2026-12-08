# Verificación F1 — comando y contratos

Fecha local: 2026-12-07. Base: ec752d6df3d3e39f9af0b8b81248f373670466cd.
Estado: **PASS y cierre F1 verificado**. [Ejecución integrada 47961116091](https://github.com/MaharBa264/SinteSerrano/actions/runs/47961116091), job147123447670, código beafa4935977ef164c4cdb3295cc8b8fff0c4c2f. Las24 pruebas Linux del orquestador pasan sin skips; el comando único finaliza exit0 con49 checks requeridos, incluidos32 escenarios, modelos de actualización y WASM. App/loader/paquete se repiten idénticos y los cinco hashes coinciden con F0. Las fuentes upstream quedan intactas.

El ZIP de evidencia16125180121 se verificó con SHA256609aa90906693e2c198fe04b449eb8ee23420c6d6aaf822951e7ec2217c68b53. Un intento de lectura Node devolvió fetch failed sin recuperar bytes; el [job de lectura 47963307788](https://github.com/MaharBa264/SinteSerrano/actions/runs/47963307788) leyó el mismo artefacto por API GitHub, comprobó el ZIP y publicó los archivos de texto, sin repetir el build. Se conservan [resumen](evidence/f1-summary.json), [invocación](evidence/f1-invocation.json), [suite](evidence/f1-suite.log), [primer build](evidence/f1-firmware-first.log), [repetición](evidence/f1-firmware-repeat.log), [log CI](evidence/f1-integration-success.log) y [lectura verificada](evidence/f1-evidence-read.log). Los textos extraídos se normalizaron retirando prefijos UTC de consola, sin afirmar identidad byte a byte de logs.

Memoria medida conserva imagen429508B, data+bss80052/98304B y pool289264/344064B. El lock SHA256 es df0525ac2dd71f87a2c6a8e0e69e5cfe858c65f0fc462863982759d8bc4c2cdf; cambiar insumos exige nueva verificación. [Versiones y RAQM=True](evidence/f1-versions-python.log) confirman la función tipográfica, sin fallback.

## Cambios verificables
- tools/baseline.py es el comando único; lee lock schema2, inicializa un workspace acotado y comprueba gitlink/HEAD/árbol y limpieza de la fuente ya inicializada. No cambia HAL, loader, particiones ni rescate.
- Imagen emscripten/emsdk6.0.13 fijada por digest fb7864e398acfda863dfcea78b8bc8adad359fa60c6a0bbeb845931de64aa68a; Linux amd64, Python3.12.3 y compiler/Emscripten registrados.
- Pillow12.0.0/rueda/hash y toolchain/SDK de F0 fijados. FriBidi1.0.13-3build1, SHA2566cd50259d39ce0dfafee2632c6268538e6a02590e77161a133e9683af346dd1d, se extrae en workspace; no se instala el paquete.
- prepare usa red para insumos verificados. El build se ejecuta en contenedor sin red, sin fallback de dependencias ni cambios funcionales.
- La suite debe ejecutar los checks host, 32 escenarios, modelos de actualización e instancias WASM. Un skip requerido impide PASS. Se compilan app/loader/paquete dos veces y se verifican los cinco artefactos contra F0 (WASM no se declara recompilado dos veces).

[Uso y límites](../BUILD.md), [ADR-0002](../decisions/0002-build-y-contratos-f1.md) y [contratos comunes](../contracts/README.md).

## Entorno e inventarios
El [inventario 47906528386](https://github.com/MaharBa264/SinteSerrano/actions/runs/47906528386) inicializó de verdad el submódulo desde el gitlink y comprobó el commit5c3d69c4a04421cf4d06390e31eed0bf1271cf92. [Log durable](evidence/f1-environment.log).
La imagen y rueda se observaron antes de fijarse: SHA256 Pillow b87843e225e74576437fd5b6a4c2205d422754f84a06942cfaf1dc32243e45a8. No se presume que una versión/tag identifica bytes inmutables.

[Inventario RAQM 47960303724](https://github.com/MaharBa264/SinteSerrano/actions/runs/47960303724): mismo contenedor/rueda, RAQM False antes y True después de extraer únicamente FriBidi y agregar su ruta al proceso. [Log durable](evidence/f1-native.log).
APT sólo se usó para resolver/descargar la dependencia en esa sonda; emitió aviso porque su usuario _apt no accedía a la carpeta montada y descargó como root dentro del contenedor efímero. No hubo instalación/elevación en el host ni desactivación del sandbox. El runner final usa HTTPS+hash y lectura del payload .deb, sin apt ni scripts postinst.
El copyright del paquete se conserva dentro de su payload fijado y en evidencia de la sonda; es una dependencia de generación de fuentes, no código enlazado en el firmware.

## TDD y regresiones
Comando local: python -m unittest discover -s tests -p test_baseline.py -v. Windows/PowerShell, Python3.12.10, sandbox original. [RED inicial](evidence/f1-tests-red.log): falla por ausencia del orquestador. Las sucesivas regresiones y fallos se preservan:
- [Reporte host/contenedor y hashes obligatorios](evidence/f1-tests-red-report.log).
- [Destino de reportes rechazado o no creable](evidence/f1-tests-red-path.log).
- [Payload nativo/lock completo](evidence/f1-tests-red-native.log).
- [GREEN local](evidence/f1-tests-local-green.log):24 casos,22 ejecutados y2 de symlinks omitidos por Windows; deben ejecutarse en CI Linux.

Cubren pins móviles/incompletos, fuente sucia, gitlink incorrecto, checksum erróneo sin sobrescritura, tar/zip traversal, links externos/tipos especiales, cache modificada, reporte que no pisa el del contenedor y comandos fallidos. Las pruebas de CLI usan checkout temporal/simulado en los casos de rutas; no se presentan como inicialización de submódulo real.

## Fallos de integración conservados
[47958592037](https://github.com/MaharBa264/SinteSerrano/actions/runs/47958592037), [log](evidence/f1-first-run-failed.log):15 tests Linux pasaron; build falló. El reporte exterior intentó escribir summary.json de dueño contenedor y ocultó parte del diagnóstico con PermissionError. Se separaron summary.json/invocation.json y se imprimen colas de logs ante fallo.
[47959329188](https://github.com/MaharBa264/SinteSerrano/actions/runs/47959329188), [log](evidence/f1-second-run-failed.log):19 tests Linux pasaron y diagnóstico mostró gen_font.py sin libraqm. Se verificó FriBidi, se fijó su paquete y se mantiene tipografía original; no usar EN_FONT_NORAQM para hacer pasar hashes diferentes.
La revisión de music_engine reprodujo escritura en un destino de evidencia rechazado: ahora el destino se asigna sólo después de validar confinamiento y mkdir. También se rechaza base symlink/junction que sale del workspace. Hay regresiones antes/después; no se borró trabajo ajeno.

## Revisión y acuerdo de interfaces
music_engine entregó contratos en f44fe6f9 y9fc9759058b2a813433a59103c4be794ca6a4262; sample_audio en61a85a01 y5308b6b2f09e3b304106318ef2f3b659707acab4, cada uno en su rama/carpeta exclusiva. El coordinador preserva esos commits e integra correcciones.
La revisión cruzada encontró y resolvió:
1. ACK de ALL_OFF debe ser posterior al apagado y la invalidación efectiva del epoch viejo.
2. Sólo bridge resuelve prioridades/asigna event_order; audio no reordena.
3. origin es procedencia, source_handle es fuente de audio.
4. F1 congela mapa y semántica. Extracción/bridge/ABI concreta se implementan por etapas F2/F3 con regresiones.
Ambos especialistas confirmaron acuerdo final en sólo lectura. Sus comprobaciones documentales/matemáticas no son tests del motor ni aceptación musical/física. JSON/manifest físico/envelope40B continúan propuestas F3 sin ABI activa.
Los límites de uso interrumpieron temporalmente a ambos agentes; se reanudaron sobre sus archivos existentes sin repetir auditorías ni simular entregas.

## Gates que permanecen separados
Sin paquetes stock V15/V16: no validar sus pins/retorno. Sin lector opcional de voz, navegador interactivo, USB/hardware real, CPU/stack/underruns ni escucha. No hay firmware propio ni release1.0 aceptado.
El kernel/daemon y disponibilidad de los orígenes no se fijan; el espacio de usuario y cada insumo del build sí se verifican. La reproducibilidad byte a byte se limita a artefactos declarados, no a logs con tiempos/IDs.
El checkout local conserva .git protegido: se verificó configuración y pruebas host Python; la inicialización/build real pertenecen a CI y deben citarse como tales.
