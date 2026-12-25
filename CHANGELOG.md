# Changelog

## 1.6 – 2026-12-25
- New patch entry **Engine Fixes** (`enginefix`): fixes in the EXE itself, no DLL needed. Works alone or together with all other mods.
  - Hitches (up to several seconds) when textures/meshes are created: the built-in D3DX library reloaded `user32` and `advapi32` from disk for every object; the already loaded DLLs are used now.
  - While shadows are recalculated (time of day, terrain spells) every frame was filled up to 30 ms; now up to 16 ms, with at least 4 ms of work per frame so slow scenes still make progress.
  - Crash at 0x469B23 when saving or taking a screenshot with antialiasing forced by the graphics driver: the save gets a black thumbnail instead.
  - With Dragon GFX the first two points are already handled by that mod (its own settings stay in charge).
- Source of the patch code: `src/enginefix.s`, `src/enginefix_build.sh`.

## 1.5 – 2026-12-01
- New entry EmberSight (shared overlay for the menus and panels of all mods): renames the EXE import `DINPUT8.dll` to `embersight` (in place, 0x23354A).
- `embersight.dll` ships with the mod patcher and is copied into the game folder when EmberSight is enabled (missing or older there).
- New entry **ScaleUp** (quality of life mod, `scaleup.dll`): renames the EXE import `OLEAUT32.dll` to `scaleup.dll` (in place, 0x233F92). Runs together with the ROAR Trainer v0.79 or newer.
- New entry **NetWing** (co-op multiplayer mod, `netwing.dll`): renames the EXE import `MSVFW32.dll` to `netwing.dll` (in place, 0x23378C).
- Enabling Dragon GFX, ROAR Trainer, ScaleUp or NetWing also enables EmberSight (mods.json `uses`); in `-Set` only if EmberSight is not given explicitly.

## 1.4 – 2026-11-30
- Version number shown in the window title, in `-Status` output and in the log.

## 1.3 – 2026-11-30
- Fixed: the GUI crashed right after start (window flashed and closed).
- Double-click `ModPatcher.bat` (or "Run with PowerShell") now restarts itself as administrator (UAC prompt).
- Startup errors are shown in a message box instead of closing silently.
- If `TheIOfTheDragon.exe` is not next to the `mod-patcher` folder, a file dialog asks for it; the path is remembered in `modpatcher.cfg`. New button "Select EXE...".
- Tooltips with the description of each mod.
- Window title shows " (Admin)" when running elevated.

## 1.2 – 2026-11-30
- User interface, messages and command line output in English; mod states are now shown as `on` / `off` / `unknown`.
- `-Set` accepts `on`/`off` (German `an`/`aus` still work).

## 1.1 – 2026-11-30
- All code comments and patch descriptions in `mods.json` translated to English.
- Added this changelog.

## 1.0.1 – 2026-11-27
- New patch entry `laa`: sets the Large Address Aware flag (PE header offset 0x12E), so the game can use up to 4 GB of memory (useful for HD textures).

## 1.0 – 2026-11-26
- First version: GUI (`ModPatcher.bat`) with one checkbox per mod, plus command line mode (`-Status`, `-Set`, `-Exe`, `-NoBackup`).
- Mods: Dragon GFX (`dragon_gfx.dll` instead of `d3d8.dll`), Roar Trainer (`roar.dll` instead of `DSOUND.dll`).
- Patch definitions in `mods.json`; every patched byte is checked before writing, unknown EXE versions are left untouched.
- Backup of the EXE before every change, refuses to write while the game is running, warns if a mod's DLL is missing, log file `modpatcher.log`.
