# ADR-0005: Restricciones de código para pi32v2 y articulación en el bridge

Fecha: 2026-12-09. Estado: aceptada. Evidencia: [sonda y overlay](../research/f5-firmware-probe.md).

## Contexto
La sonda compiló los módulos de `src/` con el toolchain JieLi real (clang 4.0.1, pi32v2) y las banderas de la aplicación NACHTFAHRT. El overlay los enlazó en la imagen DEV. El baseline mide 429 508 B y la imagen inerte, con nuestros objetos sin referencias, es idéntica byte a byte. El enlace retenido falló por `__udivdi3`.

## Decisiones
1. **Sin libc hospedada.** El código de `src/` no incluye `<string.h>` ni `<math.h>`; sólo `<stdint.h>`, `<stddef.h>` y `<stdbool.h>`. Para copiar y comparar memoria se usa `src/platform/ss_mem.h`. Las pruebas y herramientas de host pueden usar libc.
2. **Sin `double` ni libm en `src/`.** La FPU del AC79 es de precisión simple y el verificador upstream rechaza los helpers soft-double. El audio pasa a punto fijo (tarea A09-fixed).
3. **Sin división nativa de 64 bits.** La imagen se enlaza sin runtime del compilador. En `src/` se usa `src/platform/ss_div64.h` sólo en código de control y nunca en el camino por muestra. Lo prueban 4,2 millones de casos contra la división de host. El bridge, el reloj y las escalas ya están convertidos; las escalas usan aritmética de 32 bits.
4. **`articulation` en el bridge.** `ss_bridge_note_t` y `ss_bridge_event_t` llevan un `uint8_t articulation` (0 = ninguno), copiado sin cambios del ON al OFF. Reemplaza la tabla lateral `note_id → rol` del render de escena, que no era válida entre núcleos. El valor lo define el generador (`ss_music_role_t`); el audio sólo lo usa para elegir timbre.
5. **Gates de CI.** `firmware-probe.yml` y `firmware-overlay.yml` corren en `ss/**` y `develop`. Son informativos (`continue-on-error`) hasta que compilen los cinco módulos de audio, almacén y transferencia. Desde ese momento, una falla bloquea la integración.

## Consecuencias
El firmware conserva el loader, las particiones y el submódulo intactos. Cualquier módulo nuevo debe pasar la sonda antes de integrarse. Los inicializadores posicionales de `ss_bridge_note_t` en las pruebas incluyen el campo nuevo.
