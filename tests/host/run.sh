#!/usr/bin/env bash
set -euo pipefail

cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.."
output=$(mktemp -d)
trap 'rm -f -- "$output/test_music" "$output/test_audio" "$output/test_core" "$output/test_bridge"; rmdir -- "$output"' EXIT

compiler=${CC:-cc}
flags=(-std=c11 -g -Wall -Wextra -Wpedantic -Werror)
case ${1:-} in
    '') flags+=(-O2) ;;
    --sanitize)
        flags+=(-O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all)
        ;;
    *) printf 'Uso: bash tests/host/run.sh [--sanitize]\n' >&2; exit 2 ;;
esac

git rev-parse HEAD
"$compiler" --version
set -x
music=(src/music/ss_music_clock.c src/music/ss_music_scale.c)
audio=(src/audio/pcm_source.c src/audio/sample_cursor.c)
"$compiler" "${flags[@]}" -Isrc/music "${music[@]}" \
    tests/music/test_music.c -o "$output/test_music"
"$output/test_music"
"$compiler" "${flags[@]}" -Isrc/audio "${audio[@]}" \
    tests/audio/test_audio.c -lm -o "$output/test_audio"
"$output/test_audio"
"$compiler" "${flags[@]}" -Isrc/music -Isrc/audio "${music[@]}" "${audio[@]}" \
    tests/host/test_core.c -lm -o "$output/test_core"
"$output/test_core"

"$compiler" "${flags[@]}" -Isrc/music -Isrc/bridge src/music/ss_music_clock.c \
    src/bridge/ss_bridge.c tests/bridge/test_bridge.c -o "$output/test_bridge"
"$output/test_bridge"
