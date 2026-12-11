# Build reproducible del baseline

Perfil soportado y comprobado por CI: Linux amd64, Python host3.12 y Docker con contenedores Linux. El espacio de usuario del build se fija a imagen Emsdk6.0.13 por digest; dentro usa Python3.12.3, compilador host y Emscripten de esa imagen. Otros hosts/emulación no se declaran validados.

## Comando único

Desde un checkout escribible con Git/submódulos y daemon Docker disponibles:

~~~sh
git submodule update --init third_party/nachtfahrt
python3 tools/baseline.py check
python3 tools/baseline.py all
~~~

check verifica lock/requirements, gitlink, HEAD/árbol y limpieza upstream. all comprueba lo mismo y prepara dependencias con red; después ejecuta el build en otro contenedor con --network none. No cambia fuentes upstream ni desactiva FORTIFY. No instala software global en el host ni ejecuta flasher.

Para preparar una caché verificada sin ejecutar la suite:

~~~sh
python3 tools/baseline.py prepare
~~~

En el entorno Codex actual .git está protegido, el submódulo no se inicializó localmente y Docker no tiene daemon. Se puede comprobar sólo la configuración, sin confundirlo con un build:

~~~sh
python tools/baseline.py check --config-only
python -m unittest discover -s tests -p test_baseline.py -v
~~~

La CI inicializa realmente el submódulo y ejecuta el mismo all. No se requieren instalaciones globales ni elevar permisos del equipo local para continuar el trabajo en CI.

## Insumos fijados y límites

- upstreams.lock.json schema2: commit/árbol, imagen/digest, plataforma, toolchain/hash, SDK/commit y tres hashes, Pillow/rueda/hash y FriBidi/paquete/hash.
- requirements/baseline.txt debe coincidir con el lock. No hay fallback a otra rueda ni latest de imagen.
- La imagen carece de FriBidi para RAQM: se extrae el payload del paquete nativo verificado en .baseline/native y se usa LD_LIBRARY_PATH privado del proceso. No se instala el .deb ni se ejecutan postinst. Se mantiene la función tipográfica original.
- Archivos tar/zip se validan antes de extraer. Links internos legítimos se admiten; traversal, paths externos y tipos especiales se rechazan. La caché se vuelve a verificar y no se sobrescribe si fue alterada.
- Red sólo en prepare para descargar fuentes/dependencias verificadas; kernel, daemon y disponibilidad de servidores no son herméticos ni se presentan así. Si un origen cambia o desaparece, falla en vez de aceptar otro insumo.
- Descargas parciales/cachés incorrectas requieren inspección; el comando no borra trabajo para reparar una validación fallida.

## Cobertura exigida por all

1. Build de firmware/paquete de referencia y comparación de hashes con F0.
2. Suite original con emcc y SDK preparados: host, 32 escenarios, modelos OTA/loader/installer y pruebas WASM emu/app. El orquestador rechaza checks requeridos ausentes o skips dentro de esa cobertura.
3. Segundo build de app/loader/paquete y comparación byte a byte por SHA256. WASM se compara con los hashes de referencia, sin afirmar una segunda compilación de esos archivos.
4. Árbol upstream nuevamente intacto.

Siguen fuera del gate software: paquetes stock V15/V16 y sus pins/retorno, voz opcional fm1-reader, navegador interactivo, hardware/USB real, CPU/stack/underruns y escucha humana. Un PASS del comando no acepta R01–R16 de SinteSerrano ni autoriza flasheo/release.

## Salidas y errores

Cada invocación crea .baseline/evidence/<UTC-id> con comandos, cwd, stdout/stderr y exit codes. summary.json pertenece al contenedor; invocation.json al host, para no sobrescribir archivos de dueño distinto. Reportes sólo en un destino validado bajo .baseline/evidence; rutas rechazadas no crean ni pisan archivos.
El reporte conserva commit del proyecto/upstream, hash del lock, imagen, hashes de artefactos, checks y omisiones. Ante error devuelve código no cero e imprime el final del log relevante. No continuar una integración usando sólo un log parcial.
La CI del baseline sube evidencia de compilación. Antes de caducar los artefactos se conservan en Git los logs y resúmenes necesarios. Los binarios de build quedan en el directorio generado del submódulo.

## Pruebas de música y sampler en host

En Linux con GCC, Clang y Bash disponibles:

~~~sh
CC=gcc bash tests/host/run.sh
CC=clang bash tests/host/run.sh --sanitize
~~~

El script compila y ejecuta las pruebas C11 de reloj, escala y PCM, informa la revisión Git y la versión del compilador y usa un directorio temporal para los ejecutables. El segundo comando activa AddressSanitizer y UndefinedBehaviorSanitizer. El flujo `core-host.yml` ejecuta los dos perfiles. Para inferir compatibilidad con el firmware, aún se necesita un adaptador y una compilación pi32v2 con medición de memoria y audio.

Para conservar el render sintético de motivo y respuesta, pasá una ruta de salida con `SS_PHRASE_WAV=frase-y-respuesta.wav CC=gcc bash tests/host/run.sh`. El comando escribe el WAV en esa ruta. La CI publica una copia generada. [Evidencia y descarga](research/phrase-voice-validation.md).

Ver [validación F1](research/f1-validation.md), [baseline](BASELINE.md) y [contratos v1](contracts/README.md).

## Imagen DEV de teclado y voz

Con Linux, el submódulo inicializado y el toolchain preparado como en el [workflow del overlay](../.github/workflows/firmware-overlay.yml):

~~~sh
python3 tools/firmware_overlay.py --upstream third_party/nachtfahrt --out .overlay/out --vertical
~~~

El comando verifica el baseline, el overlay inerte, los módulos retenidos y el enlace de la aplicación DEV. Las fuentes adaptadas se generan bajo el directorio de build del submódulo. La salida es para validación de enlace, con los hashes, tamaños y verificadores en el resumen. El flujo termina antes de producir un paquete instalable.

El [workflow de host y WASM](../.github/workflows/dev-vertical.yml) contiene las invocaciones de GCC, Clang con sanitizadores, emcc y Node. El test WASM usa `web_keys` del tablero simulado y mide la salida estéreo. [Resultados y alcance](research/f5-dev-vertical.md).

Para incluir el endpoint de muestras por USB CDC en el enlace de la aplicación DEV:

~~~sh
python3 tools/firmware_overlay.py --upstream third_party/nachtfahrt --out .overlay/out --usb-samples
~~~

El gate WASM usa las funciones de Web Serial y SSXF del editor contra el receptor del firmware en memoria. La compilación pi32v2 prueba el enganche de CDC y el presupuesto de RAM. [Endpoint y límites](research/f3-usb-endpoint-dev.md).

El mismo flujo de host/WASM prueba la selección de una muestra recibida por el teclado DEV. `test_dev_sample_link` verifica leases, bloqueo de una tercera carga y liberación tras sustain/release/pánico. `dev_wasm.test.mjs` carga por Web Serial en dos instancias, compara el PCM de la nota anterior frame a frame al publicar un reemplazo y prueba que la siguiente nota usa el sample nuevo. El overlay `--usb-samples` enlaza el handoff con la aplicación pi32v2 y registra su memoria. [Prueba y alcance del teclado](research/f3-usb-keyboard-dev.md).
