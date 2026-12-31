#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Builds the NRO without the debug console and lays out the SD card's folder in
# build-switch2/release/. It holds the recompiled game and parts of its files: for the owner of the
# game copy alone, never to share.
# Then packs the builder for players into build-switch2/builder/. Those hold nothing of the game.
#   bash switch2/tools/package-switch2-release.sh GAME_FOLDER WORK_FOLDER [test]
# test: runs the packed builder too, see test-builder.sh.
set -euo pipefail

repo=$(cd "$(dirname "$0")/../.." && pwd)
game=$(realpath "${1:?Give the folder of your copy, CUSA01113}")
work=$(realpath -m "${2:?Give a work folder}")
card=$repo/build-switch2/release/switch/grrport

GR2_BUILD_DEV=0 bash "$repo/switch2/tools/build-dev.sh" "$game" "$work"
readelf=${DEVKITA64:-${DEVKITPRO:-/opt/devkitpro}/devkitA64}/bin/aarch64-none-elf-readelf
if "$readelf" -S -W "$work/nro-release/grr.elf" | grep -q '\.debug_'; then
    echo "FAIL: the release still has debug sections" >&2
    exit 1
fi
if ! grep -qa 'Horizon audio %s' "$work/nro-release/grr.nro"; then
    echo "FAIL: the release has no audio" >&2
    exit 1
fi
python3 "$repo/switch2/tools/make-engine.py" "$work/nro-release" "$work/target" "$repo/build-switch2/engine" \
    "${DEVKITA64:-${DEVKITPRO:-/opt/devkitpro}/devkitA64}"
cp -f "$work/nro-release/grr.elf" "$repo/build-switch2/grr-release.elf" # to check the builder's own tools
mkdir -p "$card/app0" "$card/prompts"
cp -f "$work/nro-release/grr.nro" "$card/grr.nro"
cp -f "$work/grr-boot.bin" "$card/app0/grr-boot.bin"
python3 "$repo/switch2/tools/make-prompts.py" "$game" "$card/prompts"
cp -f "$repo/docs/switch2/PLAYER-GUIDE.md" "$repo/build-switch2/release/"
(cd "$repo/build-switch2/release" && find switch -type f -exec sha256sum {} +)
python3 "$repo/switch2/tools/make-builder.py" "$game" "$work"
if [[ ${3:-} == test ]]; then
    bash "$repo/switch2/tools/test-builder.sh" "$game" "$work"
fi
