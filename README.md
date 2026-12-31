<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# GRRport-NX2

A native port of *Gravity Rush Remastered* (PS4) to the Nintendo Switch 2, for homebrew. It is a fork of
[GRRport](https://github.com/junminlee2004/GRRport), the PC port by junminlee2004, whose Vulkan renderer it uses.

**You need your own copy of the game.** Nothing of the game is in this repository or in its downloads: no code, no
pictures, no sound, no keys. The builder makes the port on your computer, from your copy.

## Features

- 60 FPS on the Switch 2 (tested in handheld mode), with a resolution between 1080p and 648p by the load
- The game's program compiled for the console ahead of time: no emulator, no JIT
- GRRport's own Vulkan renderer with hand-written shaders, FSR 1 below 1080p
- Settings and a performance display inside the game, button symbols of the Switch, also for A and B swapped
- Motion aiming, touch, rumble, movies with 5.1 sound, saves on the SD card

## Play it

1. Download the **builder** for your system from the [releases](../../releases). Nothing has to be installed.
2. Start it and choose your copy of the game: the decrypted folder `CUSA01113` of version 01.00, or a homebrew `.pkg`
   made from it. Packages from the store stay closed.
3. Copy the folder `switch` that it makes to the SD card and start the port from the homebrew menu.

[builder/README.md](builder/README.md) has the details, [the player guide](docs/switch2/PLAYER-GUIDE.md) the controls,
settings and help. You need a Switch 2 that runs homebrew and about 10 GB on its SD card.

**Do not share what the builder makes.** `grr.nro`, `grr-boot.bin` and `prompts` hold parts of your copy of the game.

| Builder | State |
|---|---|
| Windows x64, Linux x64 | Built the port that runs at 60 FPS; both make the same files |
| Linux arm64 | Its tools ran in an emulator only |
| macOS, Apple and Intel | **Never run on a Mac yet**: please report |

For a report, use "Collect the log" in the builder and open an [issue](../../issues).

## Overlay and settings

| Press in the game | What opens |
|---|---|
| `Minus + Plus` | The performance display. Each press goes on: off, simple (FPS), detailed (GPU, clocks, temperature, battery, resolution) |
| `Minus + A` | The settings. Up and down choose, left and right change, `Minus + A` closes and saves |

There are presets, and options for resolution, shadows, ambient occlusion, effects, texture filtering, sharpening, button
symbols and swapping A and B: [all of them explained](docs/switch2/PLAYER-GUIDE.md#settings).

## Build it yourself

See [docs/switch2/BUILDING.md](docs/switch2/BUILDING.md). This repository holds what the Switch 2 port and its builder
need; for Windows and Linux on the PC, go to [GRRport](https://github.com/junminlee2004/GRRport).
[UPSTREAM-PATCHES.md](docs/switch2/UPSTREAM-PATCHES.md) lists what was changed in its files.

## Credits and license

The port stands on the work of many others: see [CREDITS.md](CREDITS.md). It is free software under the
[GNU General Public License, version 2 or later](LICENSE), without any warranty. The parts of others keep their licenses:
see [THIRD-PARTY.md](THIRD-PARTY.md).

This is a project by fans. It is not connected with, or approved by, Sony Interactive Entertainment or Nintendo.
*Gravity Rush* and *PlayStation* belong to Sony Interactive Entertainment, *Nintendo Switch* to Nintendo.
