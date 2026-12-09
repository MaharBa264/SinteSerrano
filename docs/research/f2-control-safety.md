# F2 — Entrada de UI, ALL_OFF/ACK y recuperación por overflow

Tarea del coordinador, tramo 4 de F2/F3. Rama `ss/f23-continue`, base `d6c48fc` (develop).

## Qué se agregó
- `src/bridge/ss_safety.{h,c}`: mailbox de seguridad de dos campos de 32 bits con un escritor cada uno (`request` productor, `ack` audio) y anillo SPSC de 32 eventos con índices libres. `ss_bridge_publish` compromete un bloque y lo publica todo o nada; si no cabe, pide ALL_OFF con el epoch siguiente en lugar de perder un OFF. Mientras falta el ACK, el tiempo avanza sin publicar y `submit`/`manual_on` devuelven `BUSY`. El consumidor aplica el apagado, descarta lo publicado e incorpora el epoch pedido. Sólo después publica el ACK. Al observarlo, el productor adopta el epoch con el ledger vacío.
- `src/ui/ss_control.{h,c}`: cola acotada de comandos UI→dueño (KEY_DOWN, KEY_UP, SCALE, PANIC). Teclas blancas → grado de la escala vigente con octavas; negras → cinco efectos sin altura (R04). La cola reserva el KEY_UP de cada tecla sostenida, así que nunca se pierde un apagado por falta de lugar. Tras cualquier cambio de epoch, por pánico u overflow, la sesión manual se renueva: las teclas sostenidas no reatacan y su KEY_UP no tiene efecto.
- `tests/host/run.sh` tolera checkouts donde `git` no está disponible (worktree de Windows leído desde WSL) y CI corre también en ramas `ss/**`. `.gitattributes` fija LF para `.sh`, `.c` y `.h`.

## Pruebas (casos M07 y M12)
| Suite | Casos | Resultado |
|---|---|---|
| `tests/bridge/test_safety.c` | anillo cerca del wrap de 32 bits; consumidor atrasado con 16 OFF debidos y 15 lugares; ACK tardío durante tres bloques sin repetir pedido; ALL_OFF con anillo lleno; evento viejo inyectado tras ACK; tecla sostenida sin reataque; epoch `UINT32_MAX` | 931 checks PASS |
| `tests/host/test_control.c` | 32 teclas exhaustivas (19 blancas, 13 negras); frase Do‑Mi‑Sol cierra tema tras 192 ticks; efectos sin notas; reserva de KEY_UP (8 DOWN + 8 UP llenan la cola, PANIC rechazado); pánico con tecla sostenida; escala diferida hasta cerrar la frase; overflow que renueva la sesión | 1232 checks PASS |

Tamaños en host x86‑64: anillo 1288 B, mailbox 8 B, consumidor 16 B, bridge 3112 B, cola de control 272 B, dueño de control 1992 B. No son medidas de pi32v2.

Comandos, en WSL Ubuntu 24.04 con GCC 13.3.0:
```
SS_SHA=work bash tests/host/run.sh             # rc=0
SS_SHA=work bash tests/host/run.sh --sanitize  # rc=0, ASan+UBSan
```
La suite completa sigue pasando: el almacén conserva 437 checks y el render de frase mantiene su hash de referencia `529474d202310b17aa3ccea141705238824dcea357e821a3920b0329dc0f84ed`, sin regresión de audio. GitHub Actions: [run 48288574933](https://github.com/MaharBa264/SinteSerrano/actions/runs/48288574933) (host, `05450ab`) y [48288574957](https://github.com/MaharBa264/SinteSerrano/actions/runs/48288574957) (web) en verde.

## Hallazgos de entorno
- `wsl -- bash -lc '…'` vuelve a interpretar la línea en un shell externo y expande `$?` antes de ejecutar: los códigos de salida mostrados así son falsos. Usar `wsl -e bash -c '…'`. Los logs de este tramo se verificaron también por las líneas finales de cada suite.
- Esta sesión dispone de worktrees de Git, WSL con GCC y push a GitHub. Docker no tiene motor activo. Se levanta la excepción operativa anterior, que sólo permitía commits remotos.

## Límites
Modelo de un hilo. No demuestra barreras entre núcleos o interrupciones, latencia de teclado, apagado audible sin clic ni tiempos en pi32v2. Los efectos de teclas negras sólo se registran: el motor FX y su mapeo a R10 siguen pendientes. Falta el adaptador físico del teclado FM‑1 (lectura de matriz/eventos del baseline).
