#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Builds build-switch2/grr.nro, with the debug console. What did not change stays.
#   bash switch2/tools/build-dev.sh GAME_FOLDER WORK_FOLDER
# Once before: bash switch2/tools/fetch-build-deps.sh WORK_FOLDER
# GR2_BUILD_DEV=0 leaves out the debug console, into build-switch2/grr-release.nro.
set -euo pipefail

repo=$(cd "$(dirname "$0")/../.." && pwd)
game=$(realpath "${1:?Give the folder of your copy, CUSA01113}")
work=$(realpath -m "${2:?Give a work folder}")
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export DEVKITA64=${DEVKITA64:-$DEVKITPRO/devkitA64}
export SWITCH_ZYDIS=$work/zydis-a64 ZYDIS_SRC=$work/zydis-src GR2_GRR_AUDIO_ROOT=$work/grr-audio
export GRR_RENDERER_ARCHIVE=$work/grr-gpu/libgrr_switch2_renderer.a GR2_BUILD_DEV=${GR2_BUILD_DEV:-1}
if [[ $GR2_BUILD_DEV == 0 ]]; then out=$work/nro-release nro=grr-release.nro; else out=$work/nro-dev nro=grr.nro; fi

if [[ $repo/third_party/recompiler/tools/recomp/recompile.c -nt $work/build/gen/recomp.c ]]; then
    echo "The recompiler changed: translating the game again"
    python3 "$repo/switch2/cpu/generate-aot.py" --game "$game" --work "$work"
fi
if [[ -s $work/build/gen/recomp.not-compiled.tsv ]]; then
    echo "FAIL: recomp.not-compiled.tsv lists uncompiled instructions" >&2
    exit 1
fi
# The recompiled game code compiles against the runtime's headers: a change there means compiling
# all of it again (half an hour with 4 jobs).
if [[ ! -s $work/target/libSceFios2.o || $work/build/gen/recomp.c -nt $work/target/libSceFios2.o ||
      -n $(find "$repo/third_party/cpu-runtime/src/cpu" "$repo/third_party/cpu-runtime/src/recomp" \
           -name '*.h' -newer "$work/target/libSceFios2.o") ]]; then
    echo "Compiling the recompiled game code"
    JOBS=${JOBS:-4} bash "$repo/switch2/cpu/build-aot.sh" "$work/build/gen" "$work/tools/deps/include" "$work/target"
    echo "acquire loads: $("$DEVKITA64/bin/aarch64-none-elf-objdump" -d "$work/target/libSceFios2.o" |
        awk '$3 == "ldapr" || $3 == "ldar" { ++n[$3] } END { for (k in n) printf "%s=%d ", k, n[k] }')"
fi
# The shaders' headers, all of them again when a shader changed.
shaders=$(sed -n 's/^GRR_SWITCH2_SHADER_INCLUDE:[^=]*=//p' "$work/grr-gpu/CMakeCache.txt")
grr=$repo/src/graphics/grrport/grr
if [[ -n $(find "$grr/shaders" "$grr/grr.cmake" -type f -newer "$shaders/graphics/grrport/grr/shaders/grr_mesh_vert.h") ]]; then
    python3 "$repo/switch2/tools/build-shaders.py" --repo "$repo" --out "$shaders"
fi
cmake --build "$work/grr-gpu" -j"$(nproc)"
bash "$repo/switch2/cpu/build-switch2.sh" "$game" "$work" --link-only
mkdir -p "$repo/build-switch2"
cp -f "$out/grr.nro" "$repo/build-switch2/$nro"
if [[ $GR2_BUILD_DEV != 0 ]]; then
    "$DEVKITA64/bin/aarch64-none-elf-nm" -n "$out/grr.elf" > "$repo/build-switch2/symbols.txt" # for samples.py
fi
sha256sum "$repo/build-switch2/$nro"
