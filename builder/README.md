# GRRport builder for the Switch 2

Builds the Switch 2 port of Gravity Rush Remastered on Windows, macOS or Linux from your own copy of the game.
The builder holds no part of the game and no key. It takes one of these, version 01.00 without an update:

- the folder of your copy, CUSA01113, decrypted: `eboot.bin`, `sce_module`, `sce_sys` and `arc`
- a homebrew package (`.pkg`) that you made from your copy, with the usual passcode of 32 zeros

A package from the store stays closed. Its passcode is secret, and the builder does not try to get around that.

1. Get the download for your system from the releases page: `windows-x64`, `macos-arm64` (Apple chips), `macos-x64`
   (Intel), `linux-x64` or `linux-arm64`. "Source code" there is not the builder. Unpack all of it.
2. Start `Start-Windows.bat`, `Start-macOS.command` or `Start-Linux.sh`. A page opens in your browser.
   - Windows may warn about an unknown publisher: More info, Run anyway.
   - macOS blocks the first start: System Settings, Privacy & Security, Open Anyway. On older versions
     right-click the file, then Open.
3. Choose your copy or your `.pkg`, and a folder for the result, then Build. It takes about 15 to 60 minutes, by the computer.
   A stopped build goes on where it was.
4. Copy the folder `switch` to the root of the SD card, which has to be exFAT or FAT32. `PLAYER-GUIDE.md` tells the rest.

Nothing has to be installed, and the build needs no internet: Python and the compiler are in the download. It needs
2 GB of free space, and 10 GB more for the copied game files. Work files are in the user's cache folder
(`GRRport-builder`); delete it to start anew. Without the page, for example:
`Start-Linux.sh --game CUSA01113 --out OUT`.

**Do not share what you build.** `grr.nro`, `grr-boot.bin` and `prompts` hold the program and pictures of your copy.

## Reports

The port keeps a log of at most 8 MB per file on the SD card. "Collect the log" in the builder puts it into one file.
Collect it before you start the game again after a crash. It holds the port's version, the console's
firmware, frame rates and errors. To turn it off, write `0` into `/switch/grrport/log-enabled.txt`.

## What is inside

`THIRD-PARTY.md` lists each part, its license and its source, `CREDITS.md` whose work this is. The port is under
GPL-2.0-or-later. Its source: https://github.com/BlackDes1/GRRport-NX2, at the tag of this release. To make the
downloads from it: `docs/switch2/BUILDING.md` there.
