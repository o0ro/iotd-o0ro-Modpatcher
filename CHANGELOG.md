# Changelog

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
