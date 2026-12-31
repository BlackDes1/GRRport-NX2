<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Parts of others, their licenses and sources

GRRport-NX2 is under GPL-2.0-or-later. Together with PS4Recomp's modules, which are under GPL-2.0, the port as the builder
links it is under GPL-2.0. None of it is from Gravity Rush, its makers or a console maker. `switch2/tools/check-no-game.py`
compares each download with a copy of the game before it is packed.

## In this repository

| Part | Where | License |
|---|---|---|
| GRRport, 2026 GRRport and shadPS4 contributors | `src` | GPL-2.0-or-later |
| GR2port and GR2port-NX2, 2026 GR2port | `src/core/recompiled`, `src/graphics/grrport/switch2`, `switch2` | GPL-2.0-or-later |
| bbcpu, 2026 bbcpu contributors and GR2port | `third_party/cpu-runtime` | GPL-2.0-or-later |
| bloodborne-recomp's recompiler, with parts of bloodborne_pc | `third_party/recompiler` | GPL-2.0-or-later |
| OunceMTP, 2026 OunceMTP contributors | `switch2/usb/ouncemtp` | ISC |
| FidelityFX FSR 1, Advanced Micro Devices | `src/graphics/grrport/grr/shaders/fsr1` | MIT |
| stb, Sean Barrett | `externals/stb` | MIT or public domain |
| Files with another `SPDX-License-Identifier` | as they say | texts in `LICENSES` |

Submodules, not copied here: fmt, magic_enum, robin-map, json (MIT), VulkanMemoryAllocator (MIT), Vulkan-Headers
(Apache-2.0 or MIT), xxHash (BSD-2-Clause).

## In the builder's downloads

`builder/engine/engine.o` is the port without the game. Its complete source is this repository, at the tag of the release,
with these, which `switch2/tools/fetch-build-deps.sh` and the SDK's packages get:

| Part | Version | Source | License |
|---|---|---|---|
| PS4Recomp's audio modules | `46d91a0a4` | https://github.com/wie-project/PS4Recomp | GPL-2.0 |
| LibAtrac9 | `946e05a92` | https://github.com/shadps4-emu/ext-LibAtrac9 | MIT |
| FreeType | `b91f75bd0` | https://github.com/freetype/freetype | FreeType License or GPL-2.0 |
| Zydis with Zycore | 4.1, `a2278f1d2` | https://github.com/zyantific/zydis | MIT |
| Mesa 26.2.2 (NVK) as OunceVK | 20261123.1, `97d70925d` | https://github.com/ouncebrew/ouncevk | MIT and others in Mesa |
| libounce, with libnx and mimalloc | 20261127 | https://github.com/ouncebrew/libounce | ISC, MIT |
| FFmpeg, with `--enable-gpl` | 7.1 | https://ffmpeg.org/releases/ffmpeg-7.1.tar.xz | GPL-2.0-or-later |
| dav1d | 1.5.0 | https://code.videolan.org/videolan/dav1d | BSD-2-Clause |
| zlib, bzip2 | 1.3.1, 1.0.8 | https://zlib.net, https://sourceware.org/bzip2 | Zlib, bzip2 |
| newlib | 4.6.0 | https://sourceware.org/newlib | BSD and others |
| GCC's runtime libraries | 16.1.0 | https://gcc.gnu.org | GPL-3.0 with the runtime exception |

devkitPro's changes and build scripts for FFmpeg, dav1d, zlib, bzip2, newlib and GCC:
https://github.com/devkitPro/pacman-packages and https://github.com/devkitPro/buildscripts.

| Tool | Where | Source | License |
|---|---|---|---|
| Zig 0.13.0 with LLVM, clang and lld | `builder/tools/zig` | https://ziglang.org | MIT, Apache-2.0 with LLVM exceptions |
| Python 3.12.8 | `builder/tools/python` | https://github.com/astral-sh/python-build-standalone | PSF-2.0 and those in its folder |
| Pillow 11.0.0 | `builder/tools/python` | https://python-pillow.org | MIT-CMU |

The license texts are in `LICENSES`, in the tools' folders and in `builder/engine/licenses`.
