#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Guardia A09-fixed: el camino de audio no usa coma flotante de doble
# precisión, libm, <math.h>/<string.h> ni división/módulo de 64 bits.
# Aproxima el target pi32v2 (FPU sólo simple, freestanding) en host:
#   1. grep de la palabra double y de includes hospedados en src/audio;
#   2. compilación host con -Wdouble-promotion -Wfloat-conversion
#      -fsingle-precision-constant -Werror;
#   3. compilación -m32 -msoft-float freestanding (-nostdinc + headers de gcc):
#      cada operación double emitiría __adddf3/__muldf3/..., cada `/` o `%`
#      uint64 emitiría __udivdi3/__umoddi3. Se exige que los símbolos no
#      definidos estén en una lista permitida (helpers de float simple y
#      funciones del propio módulo). Un control negativo prueba el detector.
# Uso: bash tests/audio/check_single_precision.sh [directorio_temporal]
set -euo pipefail

cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.."
compiler=${CC:-cc}
work=${1:-$(mktemp -d)}
mkdir -p -- "$work"
sources=(src/audio/pcm_source.c src/audio/sample_cursor.c src/audio/sample_voice.c src/audio/ss_sample_asset.c)

if grep -nw 'double' src/audio/*.c src/audio/*.h; then
    printf 'fpu: FALLA, la palabra double aparece en src/audio\n' >&2
    exit 1
fi
if grep -nE '#[[:space:]]*include[[:space:]]*<(math|string)\.h>' src/audio/*.c src/audio/*.h; then
    printf 'fpu: FALLA, src/audio incluye math.h o string.h\n' >&2
    exit 1
fi

strict=(-std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -Wdouble-promotion
        -Wfloat-conversion -fsingle-precision-constant -Isrc/audio -Isrc/storage)
for source in "${sources[@]}"; do
    "$compiler" "${strict[@]}" -c "$source" -o "$work/host_$(basename "$source" .c).o"
done

include=$("$compiler" -print-file-name=include)
target=(-m32 -msoft-float -mno-sse -ffreestanding -nostdinc -isystem "$include")
allowed='^(_GLOBAL_OFFSET_TABLE_|__(add|sub|mul|div)sf3|__float(un)?sisf|__fix(uns)?sfsi|__(eq|ne|lt|le|gt|ge|unord)sf2|ss_[a-z0-9_]+)$'
printf '#include <stdint.h>\ndouble f(double a, uint64_t b, uint32_t c) { return a * (double)(b / c); }\n' \
    > "$work/negative.c"
"$compiler" "${target[@]}" -std=c11 -O2 -c "$work/negative.c" -o "$work/negative.o"
negative=$(nm -u "$work/negative.o" | awk '{print $2}' | grep -Ev "$allowed" | sort -u | tr '\n' ' ')
case $negative in
    *__muldf3*__udivdi3*|*__udivdi3*__muldf3*) ;;
    *) printf 'fpu: FALLA, el control negativo no detectó helpers: %s\n' "$negative" >&2; exit 1 ;;
esac

symbols=0
for source in "${sources[@]}"; do
    object="$work/m32_$(basename "$source" .c).o"
    "$compiler" "${target[@]}" "${strict[@]}" -c "$source" -o "$object"
    bad=$(nm -u "$object" | awk '{print $2}' | grep -Ev "$allowed" || true)
    if [ -n "$bad" ]; then
        printf 'fpu: FALLA, %s referencia símbolos no permitidos:\n%s\n' "$source" "$bad" >&2
        exit 1
    fi
    symbols=$((symbols + $(nm -u "$object" | wc -l)))
done
printf 'fpu: %u objetos sin double/libm/div64; símbolos externos=%u; control negativo=%s\n' \
    "${#sources[@]}" "$symbols" "$negative"
