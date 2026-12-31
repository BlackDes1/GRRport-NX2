#!/usr/bin/env python3
"""Standalone GRRport Vulkan 1.2 shader header generator for Switch 2.
Parses upstream src/graphics/grrport/grr/grr.cmake directly so upstream shader
additions/changes stay automatically in sync!
"""
import argparse
import concurrent.futures
import hashlib
import os
import pathlib
import re
import subprocess
import sys


def parse_grr_cmake(cmake_path: pathlib.Path):
    text = cmake_path.read_text(encoding="utf-8")
    shaders = []
    # Standard grr_add_shader(FILENAME SHADER_NAME [DEFS...])
    for m in re.finditer(r"grr_add_shader\(([^)]+)\)", text):
        tokens = m.group(1).split()
        if not tokens or tokens[0].startswith("${") or "${BITS}" in m.group(1):
            continue
        shaders.append((tokens[0], tokens[1], tokens[2:]))
    # Detile loop (32, 64, 128 x micro/macro)
    for bits in (32, 64, 128):
        shaders.append(("detile.comp", f"grr_detile_micro_{bits}_comp",
                        [f"BITS_PER_PIXEL={bits}", "IS_MACRO_TILED=0"]))
        shaders.append(("detile.comp", f"grr_detile_macro_{bits}_comp",
                        [f"BITS_PER_PIXEL={bits}", "IS_MACRO_TILED=1"]))
    return shaders


def write_header(spv_path: pathlib.Path, hdr_path: pathlib.Path, symbol: str):
    data = spv_path.read_bytes()
    if len(data) % 4 != 0:
        raise RuntimeError(f"{spv_path}: SPIR-V size {len(data)} not multiple of 4")
    words = [int.from_bytes(data[i:i + 4], "little") for i in range(0, len(data), 4)]
    # Check no Int64 capability (OpCapability Int64 -> word 0x00020011, 11)
    i = 5
    while i < len(words):
        wc = words[i] >> 16
        op = words[i] & 0xFFFF
        if wc == 0:
            break
        if op == 17 and wc >= 2 and words[i + 1] == 11:
            raise RuntimeError(f"{hdr_path.name}: shader uses forbidden OpCapability Int64!")
        i += wc
    lines = [
        "#pragma once",
        "#include <cstdint>",
        f"const uint32_t {symbol}[] = {{",
    ]
    for j in range(0, len(words), 8):
        chunk = ", ".join(f"0x{w:08x}u" for w in words[j:j + 8])
        lines.append(f"    {chunk},")
    lines.append("};")
    hdr_path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", type=pathlib.Path, required=True)
    ap.add_argument("--out", type=pathlib.Path, required=True)
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    args = ap.parse_args()

    grr_dir = args.repo / "src/graphics/grrport/grr"
    shader_src = grr_dir / "shaders"
    out_dir = args.out / "graphics/grrport/grr/shaders"
    out_dir.mkdir(parents=True, exist_ok=True)

    shaders = parse_grr_cmake(grr_dir / "grr.cmake")
    print(f"Building {len(shaders)} GRRport Vulkan 1.2 shaders into {out_dir}...")

    def build_one(item):
        filename, name, defs = item
        spv = out_dir / f"{name}.spv"
        hdr = out_dir / f"{name}.h"
        symbol = name.upper()
        cmd = ["glslangValidator", "--target-env", "vulkan1.2", "-V",
               "-o", str(spv)] + [f"-D{d}" for d in defs] + [str(shader_src / filename)]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            return f"glslang failed on {name} ({filename}):\n{r.stdout}\n{r.stderr}"
        r2 = subprocess.run(["spirv-opt", "-O", str(spv), "-o", str(spv)],
                            capture_output=True, text=True)
        if r2.returncode != 0:
            return f"spirv-opt failed on {name}:\n{r2.stdout}\n{r2.stderr}"
        write_header(spv, hdr, symbol)
        return None

    errors = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for err in pool.map(build_one, shaders):
            if err:
                errors.append(err)
    if errors:
        for e in errors[:10]:
            print(e, file=sys.stderr)
        sys.exit(1)
    print(f"OK: built all {len(shaders)} GRRport shader headers (0 Int64 capabilities).")


if __name__ == "__main__":
    main()
