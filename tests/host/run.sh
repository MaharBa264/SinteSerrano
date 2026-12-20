#!/usr/bin/env bash
set -euo pipefail

cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.."
output=$(mktemp -d)
trap 'rm -f -- "$output/test_div64" "$output/test_music" "$output/test_audio" "$output/test_core" "$output/test_bridge" "$output/test_safety" "$output/test_control" "$output/test_phrase" "$output/test_voice" "$output/test_sound_bank" "$output/test_live" "$output/test_sample_store" "$output/test_sample_transfer" "$output/test_f23" "$output/test_serrana" "$output/test_profile" "$output/test_harmony" "$output/test_melody" "$output/test_scene" "$output/test_engine" "$output/render_phrase" "$output/phrase.wav"; rmdir -- "$output"' EXIT

compiler=${CC:-cc}
flags=(-std=c11 -g -Wall -Wextra -Wpedantic -Werror -Isrc/platform)
case ${1:-} in
    '') flags+=(-O2) ;;
    --sanitize)
        flags+=(-O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all)
        ;;
    *) printf 'Uso: bash tests/host/run.sh [--sanitize]\n' >&2; exit 2 ;;
esac

git rev-parse HEAD 2>/dev/null || printf 'HEAD no disponible en este checkout: %s\n' "${SS_SHA:-sin SHA}"
"$compiler" --version
set -x
music=(src/music/ss_music_clock.c src/music/ss_music_scale.c)
audio=(src/audio/pcm_source.c src/audio/sample_cursor.c)
"$compiler" "${flags[@]}" tests/host/test_div64.c -o "$output/test_div64"
"$output/test_div64"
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
"$compiler" "${flags[@]}" -Isrc/music -Isrc/bridge src/music/ss_music_clock.c \
    src/bridge/ss_bridge.c src/bridge/ss_safety.c tests/bridge/test_safety.c -o "$output/test_safety"
"$output/test_safety"
"$compiler" "${flags[@]}" -Isrc/music -Isrc/bridge -Isrc/ui src/music/ss_music_clock.c \
    src/music/ss_music_scale.c src/music/ss_music_phrase.c src/music/ss_music_live.c \
    src/bridge/ss_bridge.c src/bridge/ss_safety.c src/bridge/ss_manual_session.c \
    src/ui/ss_control.c tests/host/test_control.c -o "$output/test_control"
"$output/test_control"
"$compiler" "${flags[@]}" -Isrc/music src/music/ss_music_scale.c \
    src/music/ss_music_phrase.c tests/music/test_phrase.c -o "$output/test_phrase"
"$output/test_phrase"
"$compiler" "${flags[@]}" -Isrc/audio "${audio[@]}" src/audio/sample_voice.c \
    tests/audio/test_voice.c -lm -o "$output/test_voice"
"$compiler" "${flags[@]}" -Isrc/audio src/audio/ss_sound_bank.c tests/audio/test_sound_bank.c \
    -o "$output/test_sound_bank"
"$output/test_sound_bank"
"$output/test_voice"
# La guardia aproxima pi32v2 con gcc -m32 -msoft-float; con clang no es equivalente.
# La verificación definitiva es la sonda pi32v2 (firmware-probe.yml).
CC=gcc bash tests/audio/check_single_precision.sh
live=(src/music/ss_music_scale.c src/music/ss_music_phrase.c src/music/ss_music_live.c)
store=src/storage/ss_sample_store.c
"$compiler" "${flags[@]}" -Isrc/music "${live[@]}" tests/music/test_live.c -o "$output/test_live"
"$output/test_live"
"$compiler" "${flags[@]}" -Isrc/storage "$store" tests/storage/test_sample_store.c -o "$output/test_sample_store"
"$output/test_sample_store"
"$compiler" "${flags[@]}" -Isrc/storage -Isrc/transfer "$store" src/transfer/ss_sample_transfer.c \
    tests/transfer/test_sample_transfer.c -o "$output/test_sample_transfer"
"$output/test_sample_transfer" tests/transfer/vectors.txt
"$compiler" "${flags[@]}" -Isrc/music -Isrc/bridge -Isrc/audio -Isrc/storage \
    "${live[@]}" src/music/ss_music_clock.c src/bridge/ss_bridge.c src/bridge/ss_manual_session.c \
    "${audio[@]}" src/audio/sample_voice.c "$store" tests/host/test_f23.c -lm -o "$output/test_f23"
"$output/test_f23"
"$compiler" "${flags[@]}" -Isrc/music -Isrc/ui src/music/ss_music_clock.c \
    src/ui/ss_serrana.c tests/music/test_serrana.c -o "$output/test_serrana"
"$output/test_serrana"
"$compiler" "${flags[@]}" -Isrc/music src/music/ss_music_clock.c \
    src/music/ss_music_profile.c tests/music/test_profile.c -o "$output/test_profile"
"$output/test_profile"
"$compiler" "${flags[@]}" -Isrc/music src/music/ss_music_clock.c \
    src/music/ss_music_form.c src/music/ss_music_harmony.c tests/music/test_harmony.c -o "$output/test_harmony"
"$compiler" "${flags[@]}" -Isrc/music src/music/ss_music_clock.c src/music/ss_music_form.c \
    src/music/ss_music_harmony.c src/music/ss_music_melody.c tests/music/test_melody.c \
    -o "$output/test_melody"
"$output/test_melody"
"$output/test_harmony"
scene_src=(src/music/ss_music_clock.c src/music/ss_music_profile.c src/music/ss_music_form.c \
    src/music/ss_music_harmony.c src/music/ss_music_melody.c \
    "${audio[@]}" src/audio/sample_voice.c src/audio/ss_sound_bank.c \
    src/bridge/ss_bridge.c src/bridge/ss_safety.c)
"$compiler" "${flags[@]}" -Isrc/music -Isrc/audio -Isrc/bridge "${scene_src[@]}" \
    tests/music/test_scene.c -lm -o "$output/test_scene"
scene_minutes=60
[ "${1:-}" = --sanitize ] && scene_minutes=5
"$output/test_scene" "$scene_minutes"
engine_src=(src/music/ss_music_clock.c src/music/ss_music_profile.c src/music/ss_music_form.c \
    src/music/ss_music_harmony.c src/music/ss_music_melody.c src/audio/ss_sound_bank.c src/audio/ss_synth.c \
    src/bridge/ss_bridge.c src/bridge/ss_safety.c src/engine/ss_engine.c)
"$compiler" "${flags[@]}" -Wdouble-promotion -Isrc/music -Isrc/audio -Isrc/bridge -Isrc/engine "${engine_src[@]}" \
    tests/engine/test_engine.c -o "$output/test_engine"
engine_seconds=180
[ "${1:-}" = --sanitize ] && engine_seconds=20
"$output/test_engine" "$engine_seconds"
"$compiler" "${flags[@]}" -Isrc/music -Isrc/audio -Isrc/bridge \
    "${music[@]}" "${audio[@]}" src/music/ss_music_phrase.c src/audio/sample_voice.c \
    src/bridge/ss_bridge.c tools/render_phrase.c -lm -o "$output/render_phrase"
preview=${SS_PHRASE_WAV:-"$output/phrase.wav"}
"$output/render_phrase" "$preview"
sha256sum -- "$preview"
