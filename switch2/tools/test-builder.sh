#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Runs the packed builder as a player would, on Linux and on Windows (from WSL): unpacked in a folder
# with a name that breaks careless programs, without the system's programs on PATH and, on Linux,
# without a network. Results in build-switch2/builder-test/.
#   bash switch2/tools/test-builder.sh GAME_FOLDER WORK_FOLDER [windows]
set -euo pipefail

repo=$(cd "$(dirname "$0")/../.." && pwd)
game=$(realpath "$1") work=$2
packages=$repo/build-switch2/builder
out=$repo/build-switch2/builder-test
odd="Spiele (neu) & Größe 100%"
test="$work/builder-test/$odd"
# What the last run compiled stays, as after a stopped build. Without the folder it starts anew.
rm -rf "$work/builder-kept"
[[ ! -d "$test/work ß" ]] || mv "$test/work ß" "$work/builder-kept"
rm -rf "$work/builder-test"
mkdir -p "$test" "$out"
[[ ! -d "$work/builder-kept" ]] || mv "$work/builder-kept" "$test/work ß"

if [[ ${3:-all} != windows ]]; then
echo "== Linux"
tar -xzf "$packages/GRRport-Switch2-Builder-linux-x64.tar.gz" -C "$test"
# The copy of the game under another odd name, one level above eboot.bin.
mkdir -p "$test/Meine Kopie"
ln -s "$game" "$test/Meine Kopie/CUSA01113 [EU]"
SECONDS=0
(cd / && unshare -rn env -i HOME="$test" PATH=/nonexistent /bin/sh -c 'PATH=/bin:/usr/bin; export PATH; exec "$0" "$@"' \
    "$test/GRRport-Switch2-Builder/Start-Linux.sh" --game "$test/Meine Kopie" --out "$test/Ausgabe ü" --work "$test/work ß") | tee "$out/linux.log" | grep --line-buffered -v ' compiled$'
echo "Linux: $SECONDS s"
(cd "$test/Ausgabe ü/switch/grrport" && find . -type f ! -path './app0/arc/*' -exec sha256sum {} + | sort -k2) > "$out/linux.txt"
diff <(cd "$game" && find . -type f -printf '%s %p\n' | sort -k2) \
     <(cd "$test/Ausgabe ü/switch/grrport/app0" && find . -type f ! -name grr-boot.bin -printf '%s %p\n' | sort -k2) && echo "The game's files are all in the output"
cp -f "$test/Ausgabe ü/switch/grrport/grr.nro" "$out/grr-builder.nro"
# Code much larger than the release's (from GCC) is slow code: 181 to 146 MB ran at 44 instead of 60 FPS.
built=$(stat -c %s "$out/grr-builder.nro") release=$(stat -c %s "$repo/build-switch2/grr-release.nro")
echo "grr.nro: $((built / 1000000)) MB, the release $((release / 1000000)) MB"
((built * 10 <= release * 11)) || { echo "FAIL: the builder makes slow code"; exit 1; }
SECONDS=0
"$test/GRRport-Switch2-Builder/Start-Linux.sh" --game "$test/Meine Kopie" --out "$test/Ausgabe ü" --work "$test/work ß" | tail -3
echo "Linux again: $SECONDS s"
pkg=$(dirname "$game")/GravityRush.pkg
if [[ -f $pkg ]]; then
    SECONDS=0
    "$test/GRRport-Switch2-Builder/Start-Linux.sh" --game "$pkg" --out "$test/Aus dem Paket" --work "$test/work ß" | tail -3
    echo "Linux from the package: $SECONDS s"
    # Each file is as in the folder; the package has fewer: the store's own stay out.
    (cd "$test/Aus dem Paket/switch/grrport" && find . -type f -print0 | while IFS= read -r -d '' f; do cmp "$f" "$test/Ausgabe ü/switch/grrport/$f"; done)
    echo "$(find "$test/Aus dem Paket" -type f | wc -l) files from the package compared"
    rm -rf "$test/Aus dem Paket"
fi
rm -rf "$test/Ausgabe ü"
fi

[[ -x /mnt/c/Windows/System32/cmd.exe ]] || exit 0
echo "== Windows"
win="$out/$odd"
pkg=$(dirname "$game")/GravityRush.pkg
rm -rf "$win"
mkdir -p "$win"
python3 -m zipfile -e "$packages/GRRport-Switch2-Builder-windows-x64.zip" "$win"
cat > "$win/run.bat" <<'BAT'
@echo off
chcp 65001 >nul
set "PATH=C:\nothing"
set PYTHONHOME=C:\nothing
cd /d "%~dp0GRRport-Switch2-Builder"
call Start-Windows.bat --game "%~1" --out "..\Ausgabe" --work "..\work ß" --no-game-files
echo code %errorlevel%
BAT
sed -i 's/$/\r/' "$win/run.bat"
SECONDS=0
(cd "$win" && /mnt/c/Windows/System32/cmd.exe /c run.bat "$(wslpath -w "$([[ -f $pkg ]] && echo "$pkg" || echo "$game")")" < /dev/null) | tee "$out/windows.log" | grep --line-buffered -v ' compiled'
echo "Windows: $SECONDS s"
(cd "$win/Ausgabe/switch/grrport" && find . -type f -exec sha256sum {} + | sort -k2) > "$out/windows.txt"
cat "$out/windows.txt"
diff <(grep -E 'grr|prompts' "$out/linux.txt") "$out/windows.txt" && echo "Windows made the same files as Linux"
rm -rf "$win"
