#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Once before the first build: gets and builds what the port links, at fixed revisions, and sets up the renderer.
#   git submodule update --init
#   bash switch2/tools/fetch-build-deps.sh WORK_FOLDER
# Needs git, cmake, python3, glslangValidator and the SDK, see docs/switch2/BUILDING.md.
set -euo pipefail

repo=$(realpath "$(dirname "$0")/../..")
work=$(realpath -m "${1:?Give a work folder}")
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export DEVKITA64=${DEVKITA64:-$DEVKITPRO/devkitA64}
cc=${SWITCH_CC:-$DEVKITA64/bin/aarch64-none-elf-gcc}
root=$work/grr-audio
zydis=$work/zydis-a64

# Pinned revisions.
ps4recomp_sha=46d91a0a401afa1fbe67d7738522d0ac2023e09a
atrac9_sha=946e05a9212976626a9f5e52f29c0a7202871f29
freetype_sha=b91f75bd02db43b06d634591eb286d3eb0ce3b65
zydis_sha=a2278f1d254e492f6a6b39f6cb5d1f5d515659dc

fetch() { # url sha dir
    if [[ -d $3/.git ]] && [[ $(git -C "$3" rev-parse HEAD) == "$2" ]]; then return; fi
    rm -rf "$3"; mkdir -p "$3"
    git -C "$3" init -q
    git -C "$3" remote add origin "$1"
    git -C "$3" fetch -q --depth 1 origin "$2"
    git -C "$3" checkout -q FETCH_HEAD
}

fetch https://github.com/wie-project/PS4Recomp.git "$ps4recomp_sha" "$root/PS4Recomp"
fetch https://github.com/shadps4-emu/ext-LibAtrac9.git "$atrac9_sha" "$root/PS4Recomp/3rdparty/libatrac9"

arm_flags="-mcpu=cortex-a78c+crypto -mtp=soft -fPIE -O2"
toolchain=(-DCMAKE_SYSTEM_NAME=Generic -DCMAKE_SYSTEM_PROCESSOR=aarch64 -DCMAKE_C_COMPILER="$cc"
           -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY -DCMAKE_C_FLAGS="$arm_flags"
           -DBUILD_SHARED_LIBS=OFF)

# FreeType: build-switch2.sh looks for freetype-2.15.0/include and build-freetype-switch/{include,libfreetype.a}.
fetch https://github.com/freetype/freetype.git "$freetype_sha" "$root/freetype-2.15.0"
cmake -S "$root/freetype-2.15.0" -B "$root/build-freetype-switch" "${toolchain[@]}" -DCMAKE_BUILD_TYPE=Release \
    -DFT_DISABLE_ZLIB=ON -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_PNG=ON -DFT_DISABLE_HARFBUZZ=ON -DFT_DISABLE_BROTLI=ON
cmake --build "$root/build-freetype-switch" -j"$(nproc)"

# Zydis 4.1 + Zycore (submodule), for the guest CPU.
fetch https://github.com/zyantific/zydis.git "$zydis_sha" "$work/zydis-src"
git -C "$work/zydis-src" submodule update --init --depth 1 --recursive
cmake -S "$work/zydis-src" -B "$zydis" "${toolchain[@]}" -DCMAKE_BUILD_TYPE=Release \
    -DZYAN_NO_LIBC=ON -DZYDIS_NO_LIBC=ON \
    -DZYDIS_BUILD_EXAMPLES=OFF -DZYDIS_BUILD_TOOLS=OFF -DZYDIS_BUILD_SHARED_LIB=OFF -DZYCORE_BUILD_SHARED_LIB=OFF
cmake --build "$zydis" -j"$(nproc)"

# The renderer: its shaders' headers and its build folder.
python3 "$repo/switch2/tools/build-shaders.py" --repo "$repo" --out "$work/grr-shaders/include"
cmake -S "$repo/src/graphics/grrport/switch2" -B "$work/grr-gpu" -DCMAKE_SYSTEM_NAME=Generic -DCMAKE_SYSTEM_PROCESSOR=aarch64 \
    -DCMAKE_C_COMPILER="$cc" -DCMAKE_CXX_COMPILER="${cc%gcc}g++" -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY \
    -DGRR_SWITCH2_SHADER_INCLUDE="$work/grr-shaders/include"
echo "Ready: bash switch2/tools/build-dev.sh GAME_FOLDER $work"
