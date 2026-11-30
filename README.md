# o0ro Modpatcher – The I of the Dragon

Turns the o0ro mods in `TheIOfTheDragon.exe` on and off with simple checkboxes.

![Mod Patcher window](screenshots/modpatcher-menu.png)

## Mods
- **Dragon GFX** (graphics mod): loads `dragon_gfx.dll` instead of `d3d8.dll`
- **ROAR Trainer**: loads `roar.dll` instead of `DSOUND.dll`
- **Large Address Aware**: lets the game use up to 4 GB of RAM

The replaced DLLs are still used: each mod DLL works as a proxy and loads the original DLL itself.

```
Original:  TheIOfTheDragon.exe -> d3d8.dll + DSOUND.dll
Modded:    TheIOfTheDragon.exe -> dragon_gfx.dll -> d3d8.dll
                               -> roar.dll       -> dsound.dll
```

## Requirements
- **The I of the Dragon – English Steam version.** Other EXE versions are detected and left untouched.
- Windows PowerShell (included in Windows).

## Usage
1. Extract the release ZIP into the game folder (creates the folder `mod-patcher`).
2. Start `ModPatcher.bat`, tick the mods you want, apply.

- Checks the original bytes before writing; unknown EXE versions are left untouched.
- Creates a backup before every change. The game must not be running.
- Command line: `ModPatcher.ps1 -Status`, `-Set "grafikmod=on,trainer=off,laa=on"`, `-Exe <path>`, `-NoBackup`.

## Changelog

See [CHANGELOG.md](CHANGELOG.md).

## License

© 2026 [**o0ro**](https://github.com/o0ro) – [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/)

- You may share and modify this work **with credit to [o0ro](https://github.com/o0ro)** and a link to this repository.
- **No commercial use.**
- Modified versions must use the same license.

"The I of the Dragon" and all game files belong to their respective owners. This repository contains no original game files.
