<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Building from the source

For players the builder in the releases is enough. This is for working on the port, or for making the builder. It needs
Linux (WSL works), 8 GB of memory, 15 GB of space and your own copy of the game, as a decrypted folder `CUSA01113`, version 01.00.

## Once

1. Install [devkitPro's pacman](https://devkitpro.org/wiki/devkitPro_pacman), add [ouncebrew's](https://github.com/ouncebrew)
   packages, and install `devkitA64`, `libounce`, `ouncevk`, `switch-tools`, `switch-ffmpeg`, `switch-dav1d`, `switch-zlib`, `switch-bzip2`
   and `switch-freetype`. `THIRD-PARTY.md` has the versions of the release.
2. Install `git`, `cmake`, `python3` with Pillow, `clang` and `glslangValidator` (`glslang-tools`).
3. ```
   git clone https://github.com/BlackDes1/GRRport-NX2
   cd GRRport-NX2
   git submodule update --init
   bash switch2/tools/fetch-build-deps.sh ~/grr-work
   ```

## The port

```
bash switch2/tools/build-dev.sh /path/to/CUSA01113 ~/grr-work
```

The result is `build-switch2/grr.nro`. The first run translates the game into C and compiles it, which takes about 40
minutes; later ones take one. `JOBS=8` compiles more files at a time and needs more memory. This build has a debug
console on TCP port 2828 of the console, for your own network alone; `help` lists its commands.

## The release

```
bash switch2/tools/package-switch2-release.sh /path/to/CUSA01113 ~/grr-work test
```

makes in `build-switch2/`

- `release/`: the SD card's folder without the console. It holds the game: for you alone.
- `builder/`: the downloads for players. `check-no-game.py` has compared them with the game. With `test`, the Linux and,
  from WSL, the Windows one build the port as a player would.

## Where what is

| Folder | What |
|---|---|
| `builder/` | The players' builder |
| `src/graphics/grrport/` | GRRport's renderer; `switch2/` in it is the console's side |
| `switch2/cpu/`, `switch2/host/`, `switch2/media/` | The PS4's system functions on the console, files, memory, sound and movies |
| `switch2/tools/`, `switch2/tests/` | Build scripts, tests |
| `third_party/recompiler/`, `third_party/cpu-runtime/` | The translator from x86-64 to C, and what the C needs |
