# Blade Strangers - Steam Sprite Filter

![Fighter sprites before and after the filter](before-after.png)

Left: original. Right: filtered.

**[Download the zip](https://github.com/Nitch2024/GameMods/raw/main/Blade%20Strangers%20-%20Steam%20Sprite%20Filter/Blade-Strangers-Steam-Sprite-Filter.zip)**

## Install

1. Close the game and copy `winmm.dll` and `winmm.ini` into the game folder, next to `game.exe` (usually `Steam\steamapps\common\Blade Strangers`).
2. Launch the game from Steam.

Needs a graphics driver with OpenGL 3.3 compatibility support. Tested with
the Steam version showing PLAY ver 2.0.3 / APP ver 1.0.4.

## What it does

Each fighter pose is colored at its original size and smoothed with SMAA.
FSR 1 then scales and sharpens it as the game draws it. Backgrounds, menus,
effects and the game's own motion blur are left alone.
The game draws fights at 1280x720 and stretches that to the screen in
fullscreen. The filter does not change this.

## What it adds to the game folder

```text
winmm.dll            The filter. The game loads it as its Windows sound and
                     joystick library, and those calls are passed through.
winmm.ini            Settings, read at startup.
spritefilter.log     What the filter did in the last session. Only with Log=1.
No original file is changed.
```

## Settings (winmm.ini)

```text
1 = on, 0 = off.

[Filter]
Enabled=1        Filters the fighter sprites.
Log=0            Writes spritefilter.log.

[ChainLoad]
Enabled=0        Loads another DLL too, such as a second winmm mod.
DLL=...          Its path, relative to the game folder or absolute.

Winmm functions exported by the chained DLL are used in place of the Windows
ones. It is loaded when the game creates its window.
```

## Removal

Close the game and delete `winmm.dll`, `winmm.ini` and, if present, `spritefilter.log`.

## Building (from the repository's Source folder, with Python's ziglang and pefile packages)

```text
python build.py
See LICENSE.txt for SMAA and FSR-LICENSE.txt for FidelityFX.
```
