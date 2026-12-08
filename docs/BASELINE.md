# Baseline de SinteSerrano — entrada a F1

Fecha: 2026-12-07. **F0 y F1 concluidas**: baseline exacto, comando reproducible y contratos compartidos acordados; no hay cambios funcionales upstream ni aceptación física/musical del producto.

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
Comando de proyecto que prepara insumos verificados y ejecuta todo dentro del perfil fijado: python3 tools/baseline.py all. [Instrucciones](BUILD.md), [contratos](contracts/README.md), [validación F1](research/f1-validation.md). La CI inicializa realmente el gitlink; la ausencia de inicialización local queda registrada como limitación del sandbox.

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
| F1 comando único,24 tests del orquestador y49 checks requeridos | PASS,32 escenarios; hashes preservados | 47961116091 |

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

## Cierre F1 y continuidad
- Submódulo inicializado/verificado en CI; comando único consume lock schema2 e imagen/rueda/FriBidi por digest/hash, SDK por commit y archivos por hash. No afirmar hermeticidad del kernel/daemon.
- Contratos música/audio y [definición común](contracts/README.md) acordados por ambos especialistas; [ADR-0002](decisions/0002-build-y-contratos-f1.md) mantiene fuente intacta y difiere extracción/adaptadores a etapas F2/F3 con regresiones.
- Gate F1 no exige codec final, wire ABI ni nuevas voces implementadas. Esos contratos concretos se prueban antes de integrar cada funcionalidad, sin relajar R02/R03/R12.
- Inventario de assets continúa: grabaciones ambiguas y arte upstream no son identidad de producto.
- CPU/stack/underruns en UC25HQ80 antes de aumentar carga; pruebas físicas humanas y aceptación musical final en F6. Ningún R01–R16 se acepta sólo por pasar el baseline.
