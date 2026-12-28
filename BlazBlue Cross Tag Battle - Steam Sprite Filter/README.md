# BlazBlue Cross Tag Battle - Steam Sprite Filter

![Fighter sprites before and after the filter](before-after.png)

Left: original. Right: filtered.

**[Download the zip](https://github.com/Nitch2024/GameMods/raw/main/BlazBlue%20Cross%20Tag%20Battle%20-%20Steam%20Sprite%20Filter/BBTAG-Steam-Sprite-Filter.zip)**

## Install

1. Close the game. Run Install.cmd. It finds the usual Steam folder or asks.
2. Launch the game from Steam.

Needs about 1.1 GB free on the game drive. Supports the BBTAG.exe build
dated 2022-08-04 (timestamp 62EB5311). On any other build the filter stays off.

## What it adds to the game folder

```text
dinput8.dll          The filter. The game loads it as its DirectInput library.
dinput8.ini          Settings, read at startup.
spritefilter.log     What the filter did in the last session.
spritefilter-install.json   Installation record used by Uninstall.
asset\ (180 files)   1x fighter archives built from your own game files.
No original file is changed. The executable is patched only in memory.
```

## Settings (dinput8.ini)

```text
[Filter]    Enabled   0 turns the sprite filter off.
            Archives  0 keeps the game's own 2x sprites. Not tested with
                      the filter on.
            Log       0 stops writing the log.
[Display]   FixFullscreen  1 corrects a bug in the game itself: it always
            starts in a window, and fullscreen then keeps that window's
            shrunken size (1920x1061 on a 1080p screen). Exclusive fullscreen
            also uses 1920x1080 when the display reports it as 59 Hz, where
            the game would pick a smaller mode. 0 = original.
[ChainLoad] Enabled   1 loads another DLL too, such as a second dinput8 mod.
            DLL       Its path, relative to the game folder or absolute.
If the chained DLL exports DirectInput8Create, input goes through it.
Otherwise the Windows dinput8.dll is used. It is loaded when the game first
creates Direct3D or DirectInput, not at process start.
```

## Removal

Close the game and run Uninstall.cmd. Edited settings and the log are kept.

## Building (from the repository's Source folder, with Python's ziglang package)

```text
python -m ziglang c++ -target x86-windows-gnu -std=c++17 -O2 -w -fno-strict-aliasing -fno-sanitize=undefined -static -shared -s sprite_pipeline.cpp dinput8.def -o ..\Filter\dinput8.dll
python -m ziglang c++ -target x86_64-windows-gnu -std=c++17 -O2 -w -static -s -municode builder.cpp -o ..\BuildSprites.exe
See LICENSE.txt for SMAA and FSR-LICENSE.txt for FidelityFX.
```
