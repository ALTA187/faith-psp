# FAITH: The Unholy Trinity — unofficial PSP port

The 8-bit horror trilogy on a real PSP. A small runtime written in C runs the game's own
GameMaker bytecode, and Python converters prepare the data from **your own copy of the game**.

> **No game files are included.** There are no assets and no game data here, only this port's own program and tools.
> [Buy the game](https://store.steampowered.com/search/?term=FAITH+The+Unholy+Trinity), and do not share the converted files.

## Quick start (Windows)

1. Download `faith-psp-windows.zip` from the [latest release](https://github.com/ALTA187/faith-psp/releases/latest) and unzip it.
2. Install [Python 3](https://www.python.org/downloads/), then run `pip install numpy pillow`.
3. Get [ffmpeg](https://ffmpeg.org/download.html) (`ffmpeg.exe`).
4. Double-click **`FaithPSP-Converter.bat`**.
5. Choose your game folder, your memory stick and `ffmpeg.exe`, then press **Convert**.

The converter writes a ready-to-play `PSP/GAME/FAITH/` folder. No WSL or PSP toolchain is needed.

## Status

| Part | Status |
|---|---|
| Real PSP | Tried and runs smoothly |
| Chapter 1 | All five endings completed (test bot, on PC) |
| Chapter 2 | All three endings completed (test bot, on PC); prologue untested |
| Chapter 3 | Tested up to the middle of Day 3; Gary's compound through the endings is **untested** |

The game runs at **15 FPS**, which is its original speed, not a PSP limitation.

## How it works

- **The game logic is not rewritten.** A bytecode interpreter runs the original scripts.
- **Graphics** are converted on the PC into PSP-friendly textures (`GFX.PAK`, `FONT.BIN`).
- **Sound** is converted to IMA ADPCM and streamed from the memory stick (`SND.PAK`).
- **Data** (code, rooms, objects) is packed into `GAME.BIN`.

## Building from source

Only needed if you want to change the port.

### Requirements

- A PSP with custom firmware, and about 300 MB free on the memory stick
- Windows with WSL: one distro with `gcc` and `zlib` (the scripts default to `Ubuntu`, override with `HOST_WSL`),
  and one with [PSPDEV](https://github.com/pspdev/pspdev) in `/opt/pspdev`
- Python 3 with `numpy` and `Pillow`
- `ffmpeg` on PATH (or set `FFMPEG`)

### Building

Replace `GAME` with the game's install folder (the one containing `data.win`). Run from the repository root.

**1. Build the conversion helpers** (in WSL):

```bash
mkdir -p work out
gcc -O2 tools/qoidec.c -o work/qoidec
gcc -O2 tools/imaenc.c -o work/imaenc
```

**2. Convert the game data** (in Windows):

```powershell
python tools/conv_game.py GAME/data.win out/GAME.BIN src/gen_ops.h
python tools/conv_gfx.py GAME/data.win out 0 136
python tools/conv_gfx.py GAME/data.win out merge
python tools/conv_snd.py GAME out 0 100000
python tools/conv_snd.py GAME out merge
```

**3. Build the PSP program** (in the WSL distro that has PSPDEV):

```bash
bash tools/psp_build.sh
```

### Installing by hand

Create `PSP/GAME/FAITH/` on the memory stick and put these in it:

- `work/psp/EBOOT.PBP`
- `GAME.BIN`, `MASK.PAK`, `GFX.PAK`, `FONT.BIN` and `SND.PAK` from `out/`
- a `TEXT/` folder: all `.csv` files plus the `BR` and `SP` folders from the game folder

## Controls

| Button | Action |
|---|---|
| D-pad / analog stick | Move |
| X | Action / confirm |
| O | Back (hold to skip cutscenes) |
| L + R + SELECT | Show or hide the FPS counter |

Saves are stored in the `SAVE` folder next to the game.

The side artwork can be turned off in the game's menu: **Configuration → Background → None**.

## Reporting bugs

If the game stops, it writes `ERROR.TXT` in its folder. Please open an
[issue](https://github.com/ALTA187/faith-psp/issues) with that file, the chapter, and what you were doing.
Do not attach game files.

## Testing

`src/bot*` holds a bot that plays the game using only button presses. It is part of the test builds
(`psp_build.sh test`, `host_build.sh`), not the release build.

## Credits

- *FAITH: The Unholy Trinity* — Airdorf Games (Mason Smith), published by New Blood Interactive
- PSP port — [ALTA187](https://github.com/ALTA187), made with [Claude Code](https://claude.com/claude-code)
- Thanks to [SandstoneDev](https://github.com/SandstoneDev), whose [PS2RC](https://github.com/SandstoneDev/PS2RC) project inspired this port

This is a fan project. It is not affiliated with or endorsed by any of the above.
