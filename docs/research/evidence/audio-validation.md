# A03 — comprobaciones de helpers de audio

Fecha: 2026-12-07. Base SinteSerrano ea492ac0f163447bcb17f793b82807378b35afde. Entorno: Windows, PowerShell, cwd C:\Users\amedina\SinteSerrano, sandbox workspace-write. No build de firmware, flasheo ni instalación de dependencias.

## Herramientas

Comandos reales:

~~~powershell
Get-Command node, python, gcc, clang, cc, bash, emcc -ErrorAction SilentlyContinue | Select-Object Name,Source
node --version
python --version
~~~

Resultado: node.exe C:\Program Files\nodejs\node.exe; python.exe C:\Users\amedina\AppData\Local\Programs\Python\Python312\python.exe; bash.exe C:\WINDOWS\system32\bash.exe. Sin gcc/clang/cc/emcc encontrados en PATH. Get-Command terminó exit 1 por ausencias; consultas de versión exit 0: Node v24.19.0, Python 3.12.10. PowerShell imprime antes de cada comando: “Attempting to perform the InitializeDefaultDrives operation on the 'FileSystem' provider failed.” Los comandos Node/Python completaron aun con ese aviso.

## Fuentes ejecutadas y método

El conector GitHub leyó efcodec.js en ECHOFIELD 005c76dad3ad19ce49c11f5e5d708f17d2d9565e y sampleio.py en Felucca a099e112dafc1654127ad5c9e560257dd0d31159. Sus blobs/URLs están en [audio-inventory.json](audio-inventory.json). No se copiaron fuentes upstream al repositorio de SinteSerrano.

La sesión pasó el texto UTF-8 obtenido de fetch_file como literal de PowerShell (comillas simples duplicadas) a `node --input-type=module -e` y `python -c`, junto a un harness propio. JavaScript importó la fuente como módulo data:text/javascript; Python ejecutó el helper y luego el harness. El código de las comprobaciones está conservado en [audio-codec-smoke.mjs](audio-codec-smoke.mjs) y [audio-sampleio-smoke.py](audio-sampleio-smoke.py). Se generaron senos matemáticos; no se usó audio privado ni hardware.

Comandos equivalentes para reproducir tras obtener por separado los dos archivos exactos de upstream (sin ejecutarlos automáticamente al descargarlos):

~~~powershell
node docs/research/evidence/audio-codec-smoke.mjs C:/ruta/efcodec.js
python docs/research/evidence/audio-sampleio-smoke.py C:/ruta/sampleio.py
~~~

Estos son harnesses acotados, **no** la suite codec_test.mjs upstream, que requiere un decoder C compilado para comparar bit a bit. Tampoco prueban CPU, antialias, afinación del motor, loops, USB, reset ni persistencia física.

## ECHOFIELD efcodec

Comprobaciones: CRC32 del vector estándar 123456789; tamaño de payload por sector para 512, 7424, 7425 y 22050 frames; decode del tamaño correcto; WAV PCM16 exportado y vuelto a parsear a 22050 Hz. Se informa SNR del seno generado, sin usarlo como umbral general de calidad musical.

Salida real, exit 0 (1,37 s de wall time de herramienta, no benchmark):

~~~text
Attempting to perform the InitializeDefaultDrives operation on the 'FileSystem' provider failed.
frames=512 sectors=1 payload=3828 SNR=22.79dB
frames=7424 sectors=1 payload=3828 SNR=33.42dB
frames=7425 sectors=2 payload=7656 SNR=33.25dB
frames=22050 sectors=3 payload=11484 SNR=36.57dB
audio codec JS smoke: PASS (not C parity or firmware validation)
~~~

## Felucca sampleio

Comprobaciones: seno 440 Hz a 22050; detect_hz con error <1 Hz; user_slot de una zona MIDI 69, 1 s; tamaño de header/data y CRC32; rechazo de una muestra que supera la capacidad de datos del slot.

Salida real, exit 0 (1,35 s de wall time de herramienta, no benchmark):

~~~text
Attempting to perform the InitializeDefaultDrives operation on the 'FileSystem' provider failed.
YIN 440Hz -> 440.085035Hz; header=480B data=11025B CRC32=OK
oversize rejected
audio sampleio Python smoke: PASS (not C parity or firmware validation)
~~~

## Incidencias y pendientes

- Lectura inicial de ROADMAP.md en raíz falló; se leyó luego docs/ROADMAP.md.
- Una llamada de orquestación intentó usar btoa y falló con ReferenceError; se continuó con importación data: y literal PowerShell. No hubo escritura ni resultados de prueba atribuidos a esa llamada.
- Consulta de rama remota codex/f0-audio devolvió 404 antes de crearla; no se confundió con fallo del código.
- Restricciones Git/WSL recibidas del coordinador, no verificadas de nuevo por este especialista para evitar pruebas redundantes.
- Pendientes: C/JS parity, suites host completas, build JieLi y WASM, ELF/map/stack/CPU, tests prolongados con seis capas, transferencia y corrupción/reset de datos en regiones auditadas. El especialista no declara ningún requisito R06–R16 aceptado.

