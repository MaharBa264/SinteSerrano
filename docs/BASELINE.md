# Baseline de SinteSerrano — entrada a F1

Fecha: 2026-12-07. F0 concluida con decisión y evidencias; F1 tiene baseline software verificado, pero contratos nuevos y cierre reproducible aún pendientes.

## Fuentes
Submódulo third_party/nachtfahrt: NACHTFAHRT v1.0.2, commit 5c3d69c4a04421cf4d06390e31eed0bf1271cf92, árbol a1721b1ea086c2b13ee4adb5de3d8281024b3e6b.
El gitlink fija el commit; no seguir una rama móvil. La referencia preserva LICENSE/LICENSING y los avisos de cada archivo.
[Lock de fuentes y herramientas](../upstreams.lock.json), [ADR](decisions/0001-base-y-limites-de-reutilizacion.md), [evidencias](research/validation.md).

En un checkout con Git escribible:
~~~sh
git submodule update --init third_party/nachtfahrt
git -C third_party/nachtfahrt rev-parse HEAD
~~~
Esperado: SHA exacto anterior. No se ejecutó este comando en el checkout local porque .git está protegido por sandbox. Los jobs CI obtuvieron y verificaron ese mismo commit por checkout separado; no simular una inicialización local.

## Reproducir host en Linux
Con Python/Pillow local y compilador C disponibles, desde el submódulo:
~~~sh
CC='cc -include unistd.h -include sys/wait.h' bash tests/run_tests.sh
~~~
La anticipación de headers evita que el macro __attribute__ del arnés altere wrappers glibc con FORTIFY=3. No se desactiva hardening ni se altera código upstream. El build original sin esa adaptación en Ubuntu24 quedó en read recursivo; causa, rojo y corrección están documentados.

## Evidencia fresca
| Comprobación | Resultado | Run |
|---|---|---|
| Suite host y 32 escenarios, incluido orphans | PASS | 47892734273 |
| App pi32v2, RAM/XIP/pool/MMIO | PASS | 47888276431 |
| WASM emu/app y smokes Node | PASS | 47888761527 |
| Paquete DEV, SDK y hashes | PASS, dos builds con hashes iguales | 47893074646 / 47893877151 |
| Modelos OTA, loader e instalador | PASS | 47893877151 |
| Codec JS / sampleio Python, fixtures generados | PASS acotado | evidencia local A03 repetida por coordinador |

No todas esas pruebas viven en el mismo job. La suite host omite update-path/WASM, cubiertos por sondas separadas. Sin paquetes stock V15/V16 no se verificaron sus pins/retorno; pendiente antes de RC/uso físico de esos caminos.
No se ejecutó un navegador interactivo ni escucha humana. El lector web opcional de voz no se empaquetó.
Los binarios solo existieron dentro de CI; se conservaron logs/hashes, sin release, instalador publicado ni flasheo.

## Mapa de trabajo
| Ruta real upstream | Contrato actual | Responsable de cualquier cambio futuro |
|---|---|---|
| firmware/src/dsp/amb.c y amb.h | en_render por bloque, cola post/drain, control en_*; música, voces y FX acoplados | coordinador, hasta extraer módulos |
| firmware/src/dsp/seq.c y seq.h | generación/variación por semilla, grados y longitudes | music_engine tras acuerdo de interfaz |
| firmware/src/app/ui.c | lectura de controles, modos y parámetros | coordinador |
| firmware/src/app/project.c, app.h | serialización y estado de proyecto | coordinador |
| firmware/src/storage.c, hal/, loader/ | plataforma y persistencia baseline | conservar; sin cambios no autorizados |
| host/amb_host.c y tests/ | emulación host, scripts y regresiones | coordinador integra pruebas de especialistas |
| web/emu y web/app | envolturas del mismo motor/UI en WASM | coordinador; muestras/editor nuevo asignados luego |

No repartir amb.c entre dos editores. Antes de F2/F3: congelar Clock/Music/Audio/Storage/Editor; extraer módulos con pruebas que preserven baseline; asignar archivos exactos en cada tarea. Las APIs conceptuales de ARCHITECTURE no se presentan como código ya implementado.

## Pendientes de F1
- Verificar inicialización del submódulo en checkout permitido y cerrar un único comando de build/CI que consuma el lock.
- Fijar hashes de dependencias Python e imagen de build para distribución; el runner de las sondas es móvil y queda identificado.
- Congelar contratos nuevos y propiedad de rutas; decidir extracción mínima del monolito, sin cambios de UI no acordados.
- Mantener inventario de assets: grabaciones ambiguas y arte upstream no forman parte de la identidad de SinteSerrano.
- CPU/stack/underruns en UC25HQ80 antes de aumentar carga; pruebas físicas humanas y aceptación musical final en F6.
