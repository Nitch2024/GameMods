# BlazBlue Cross Tag Battle - Steam Sprite Filter

![Fighter sprites before and after the filter](before-after.png)

Left: original. Right: filtered.

**[Download the zip](https://github.com/Nitch2024/GameMods/raw/main/BlazBlue%20Cross%20Tag%20Battle%20-%20Steam%20Sprite%20Filter/BBTAG-Steam-Sprite-Filter.zip)**

## Install

1. Close the game and copy `dinput8.dll`, `dinput8.ini` and `BuildSprites.exe` into the game folder, next to `BBTAG.exe` (usually `Steam\steamapps\common\BBTAG`).
2. Double-click `BuildSprites.exe` there. It builds the 1x sprites from your own game files.
3. Launch the game from Steam.

Needs about 90 MB free on the game drive. Tested with the BBTAG.exe build dated
2022-08-04. After a game update, any part that no longer matches turns itself
off; Log=1 shows which. If an update changes sprites, delete the spritefilter
folder and run BuildSprites.exe again.

## What it adds to the game folder

```text
dinput8.dll          The filter. The game loads it as its DirectInput library.
dinput8.ini          Settings, read at startup.
spritefilter.log     What the filter did in the last session. Only with Log=1.
BuildSprites.exe     Builds the 1x sprites. Not needed afterwards.
spritefilter\        1x fighter sprites built from your own game files (90 MB).
No original file is changed. The executable is patched only in memory.
```

## Settings (dinput8.ini)

```text
1 = on, 0 = off.

[Filter]
Enabled=1        Filters the fighter sprites.
Log=0            Writes spritefilter.log.

[Display]
FixFullscreen=1  Fixes a bug in the game itself: it always starts in a window,
                 and fullscreen then keeps that window's shrunken size
                 (1920x1061 on a 1080p screen). Exclusive fullscreen also uses
                 1920x1080 when the display reports it as 59 Hz, where the
                 game would pick a smaller mode.

[ChainLoad]
Enabled=0        Loads another DLL too, such as a second dinput8 mod.
DLL=...          Its path, relative to the game folder or absolute.

If the chained DLL exports DirectInput8Create, input goes through it.
Otherwise the Windows dinput8.dll is used. It is loaded when the game first
creates Direct3D or DirectInput, not at process start.
```

## Removal

Close the game and delete `dinput8.dll`, `dinput8.ini`, `BuildSprites.exe`, the `spritefilter` folder and, if present, `spritefilter.log`.

## Building (from the repository's Source folder, with Python's ziglang package)

```text
python -m ziglang c++ -target x86-windows-gnu -std=c++17 -O2 -w -fno-strict-aliasing -fno-sanitize=undefined -static -shared -s sprite_pipeline.cpp dinput8.def -o ..\dinput8.dll
python -m ziglang c++ -target x86_64-windows-gnu -std=c++17 -O2 -w -static -s -municode builder.cpp -o ..\BuildSprites.exe
See LICENSE.txt for SMAA and FSR-LICENSE.txt for FidelityFX.
```
