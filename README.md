# FAITH: The Unholy Trinity — unofficial PSP port

A small C runtime that runs the GameMaker bytecode of *FAITH: The Unholy Trinity* on the PSP,
plus converters that prepare the data from **your own copy of the game**.

**This repository contains no game assets or game data**, and no prebuilt EBOOT.
FAITH was made by Airdorf Games and published by New Blood Interactive. This project is not
affiliated with them. Buy the game, and do not share the converted files.

## Credits

- *FAITH: The Unholy Trinity* — Airdorf Games (Mason Smith), published by New Blood Interactive
- PSP port — ALTA187, made with Claude Code
- [SandstoneDev](https://github.com/SandstoneDev), whose [PS2RC](https://github.com/SandstoneDev/PS2RC) project inspired this port

None of them endorse this port.

## Status

| Part | Status |
|---|---|
| Chapter 1 | All five endings completed (by the bot, on PC) |
| Chapter 2 | All three endings completed (by the bot, on PC); prologue untested |
| Chapter 3 | Tested up to the middle of Day 3; Gary's compound through the endings is **untested** |
| Real PSP | Tried and runs smoothly |

The game runs at 15 FPS, which is its original speed.

## Requirements

- Windows with WSL: one distro with `gcc` and `zlib` (the scripts default to `Ubuntu`, override with `HOST_WSL`),
  and one with [PSPDEV](https://github.com/pspdev/pspdev) in `/opt/pspdev`
- Python 3 with `numpy` and `Pillow`
- `ffmpeg` on PATH (or set `FFMPEG`)
- A PSP with custom firmware

## Building

Replace `GAME` with the game's install folder (the one containing `data.win`). Run from the repository root.

```bash
# in WSL: conversion helpers
mkdir -p work out
gcc -O2 tools/qoidec.c -o work/qoidec
gcc -O2 tools/imaenc.c -o work/imaenc
```

```powershell
# in Windows: convert the data
python tools/conv_game.py GAME/data.win out/GAME.BIN src/gen_ops.h
python tools/conv_gfx.py GAME/data.win out 0 136
python tools/conv_gfx.py GAME/data.win out merge
python tools/conv_snd.py GAME out 0 100000
python tools/conv_snd.py GAME out merge
```

```bash
# in the WSL distro that has PSPDEV
bash tools/psp_build.sh
```

## Installing

Create `PSP/GAME/FAITH/` on the memory stick and put these in it:

- `work/psp/EBOOT.PBP`
- `GAME.BIN`, `MASK.PAK`, `GFX.PAK`, `FONT.BIN`, `SND.PAK` from `out/`
- a `TEXT/` folder: all `.csv` files plus the `BR` and `SP` folders from the game folder

## Controls

D-pad / analog to move, X for action, O to go back, L + R + SELECT to toggle the FPS counter.

## Testing

`src/bot*` holds a bot that plays the game using only button presses. It is part of the test builds
(`psp_build.sh test`, `host_build.sh`), not the release build.
