BLADE STRANGERS  /  STEAM SPRITE FILTER

INSTALL
1. Close the game. Run Install.cmd. It finds the usual Steam folder or asks.
2. Launch the game from Steam.
Needs a graphics driver with OpenGL 3.3 compatibility support. Tested with
the Steam version showing PLAY ver 2.0.3 / APP ver 1.0.4.

WHAT IT DOES
Each fighter pose is colored at its original size and smoothed with SMAA.
FSR 1 then scales and sharpens it as the game draws it. Backgrounds, menus,
effects and the game's own motion blur are left alone.
The game draws fights at 1280x720 and stretches that to the screen in
fullscreen. The filter does not change this.

WHAT IT ADDS TO THE GAME FOLDER
winmm.dll            The filter. The game loads it as its Windows sound and
                     joystick library, and those calls are passed through.
winmm.ini            Settings, read at startup.
spritefilter.log     What the filter did in the last session.
spritefilter-install.json   Installation record used by Uninstall.
No original file is changed.

SETTINGS (winmm.ini)
[Filter]    Enabled   0 turns the sprite filter off.
            Log       0 stops writing the log.
[ChainLoad] Enabled   1 loads another DLL too, such as a second winmm mod.
            DLL       Its path, relative to the game folder or absolute.
Winmm functions exported by the chained DLL are used in place of the Windows
ones. It is loaded when the game creates its window.

REMOVAL
Close the game and run Uninstall.cmd. Edited settings and the log are kept.

BUILDING (from the repository's Source folder, with Python's ziglang and pefile packages)
python build.py
See LICENSE.txt for SMAA and FSR-LICENSE.txt for FidelityFX.
