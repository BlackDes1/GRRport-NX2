# Gravity Rush Remastered on Switch 2: player guide

You need your own copy of the game (CUSA01113) and a Switch 2 that runs homebrew. The build contains the
game's code, recompiled, and parts of its files. It is for you alone: do not share `grr.nro`, `grr-boot.bin`,
the `prompts` folder or the game's files.

## Install

1. Build the port with the GRRport builder from your copy. Its result is the folder `switch`:

   ```
   switch/grrport/grr.nro          the port
   switch/grrport/prompts/         button symbols
   switch/grrport/app0/            your game files: arc, sce_module, sce_sys, eboot.bin and the rest
   switch/grrport/app0/grr-boot.bin
   ```
2. Copy `switch` to the root of the SD card.
3. Hold `R` while you start any installed game, so that the homebrew menu opens in its place. Start Gravity
   Rush Remastered there. Started from the album instead, the game has too little memory.

To update, build again without "Copy my game files too" and copy `switch` over the old one. Saves and settings stay.

## Controls

| Switch 2 | Game |
|---|---|
| `B` / `A` / `Y` / `X` | Cross / Circle / Square / Triangle |
| `L`, `R`, `ZL`, `ZR`, sticks | L1, R1, L2, R2, sticks |
| `Plus` | OPTIONS |
| `Minus`, touch screen | Touchpad |
| `Minus + Plus` | Performance display: off, simple, detailed |
| `Minus + A` | GRRport settings |

Motion aiming and vibration work as on the original. "Swap A and B" in the settings makes `A` Cross and `B`
Circle. The buttons change at once, their symbols after a restart.

## Settings

| Preset | What it does |
|---|---|
| Original | 1080p and every effect. The sharpest, with more drops in busy streets |
| Balanced (default) | Resolution between 1080p and 648p by the load, slightly lighter shadows and occlusion |
| Performance | 756p and lighter effects |

Below 1080p the picture is enlarged and sharpened with FSR 1. The settings are in
`/switch/grrport/settings.txt`. Without that file the game starts with Balanced.

The game takes the console's language. To force another, write its code alone, such as `en`, `de`, `fr` or `ja`,
into `/switch/grrport/lang.txt`.

## Saves

They are in `/switch/grrport/savedata/` on the SD card. Copy that folder to back them up. The game is offline:
online features and trophies on PSN do not exist.

## If something goes wrong

- **It closes at the start, with `no memory for the meshes` in the log:** start it as in step 3.
- **A crash:** before the next start, put the SD card into your computer and use "Collect the log" in the builder.
  By hand: `/switch/grrport/grrport-switch2-guest-stderr.log` and `/grrport-switch2-runtime.log`. The next start
  keeps them once more, as `-prev.log`.
- **Button symbols of the PlayStation:** the `prompts` folder is missing, or "Button symbols" is set to
  PlayStation.
