# o0ro Modpatcher – The I of the Dragon

Turns the o0ro mods in `TheIOfTheDragon.exe` on and off with simple checkboxes: **Dragon GFX**, **ROAR Trainer**, **ScaleUp**, **NetWing** and **Large Address Aware**. Also ships **EmberSight**, the shared overlay that draws the menus of all mods.

![Mod Patcher window](screenshots/modpatcher-menu.png)

## Contents

- [Mods](#mods)
- [Requirements](#requirements)
- [Usage](#usage)
- [EmberSight – shared overlay](#embersight--shared-overlay)
  - [Menu keys](#menu-keys)
  - [Settings (embersight.ini)](#settings-embersightini)
  - [For mod authors](#for-mod-authors)
- [How it is loaded](#how-it-is-loaded)
- [Changelog](#changelog)
- [License](#license)

## Mods

| Mod | DLL | Replaces import | Repository |
|---|---|---|---|
| **EmberSight** (shared overlay) | `embersight.dll` | `DINPUT8.dll` | this repository |
| **Dragon GFX** (graphics mod) | `dragon_gfx.dll` | `d3d8.dll` | [iotd-o0ro-Dragon-GFX](https://github.com/o0ro/iotd-o0ro-Dragon-GFX) |
| **ROAR Trainer** (cheats) | `roar.dll` | `DSOUND.dll` | [iotd-o0ro-ROAR-Trainer](https://github.com/o0ro/iotd-o0ro-ROAR-Trainer) |
| **ScaleUp** (quality of life) | `scaleup.dll` | `OLEAUT32.dll` | [iotd-o0ro-ScaleUp](https://github.com/o0ro/iotd-o0ro-ScaleUp) |
| **NetWing** (co-op multiplayer) | `netwing.dll` | `MSVFW32.dll` | [iotd-o0ro-NetWing](https://github.com/o0ro/iotd-o0ro-NetWing) |
| **Large Address Aware** | – | – | lets the game use up to 4 GB of RAM |
| **Engine Fixes** | – | – | fixes in the EXE itself (since 1.6): no hitches when textures/meshes are created, shorter frames while shadows are recalculated, no crash when saving or taking a screenshot with driver-forced antialiasing. Source: [`mod-patcher/src/enginefix.s`](mod-patcher/src/enginefix.s) |

- Enabling Dragon GFX, ROAR Trainer, ScaleUp or NetWing also enables EmberSight (their menus need it).
- The mod DLLs (except EmberSight) come from their own releases: extract them into the game folder first.
- ROAR Trainer and ScaleUp run together (trainer v0.79 or newer).

## Requirements
- **The I of the Dragon – English Steam version.** Other EXE versions are detected and left untouched.
- Windows PowerShell (included in Windows).

## Usage
1. Extract the release ZIP into the game folder (creates the folder `mod-patcher`).
2. Start `ModPatcher.bat` (restarts itself as administrator), tick the mods you want, apply.

- Checks the original bytes before writing; unknown EXE versions are left untouched.
- Creates a backup before every change. The game must not be running.
- If the EXE is not next to `mod-patcher`, a file dialog asks for it (remembered in `modpatcher.cfg`).
- Copies `embersight.dll` into the game folder when EmberSight is enabled (if missing or older).
- Command line: `ModPatcher.ps1 -Status`, `-Set "grafikmod=on,trainer=on,scaleup=on,laa=on"`, `-Exe <path>`, `-NoBackup`. Ids: `embersight`, `grafikmod`, `trainer`, `scaleup`, `netwing`, `laa`.

## EmberSight – shared overlay

One look, one mouse cursor, one language and zoom setting for the menus and panels of all mods. Without EmberSight the mods keep running, just without their menus.

- Each mod opens its menu with its own key (see below); EmberSight draws them all as movable windows (drag by the header, positions are saved).
- Header buttons **DE/EN** (language) and **ZOOM − / +** are shared by all menus.
- Optional **hub** (`Mode=1`, off by default): Insert dims the screen, pauses the game (not in network games), hides the HUD and shows a start bar at the top with one button per mod menu; several menus can be open at once. Switches **HUD OFF** and **PAUSE** in the start bar.

### Menu keys

| Mod | Default key | Setting |
|---|---|---|
| Dragon GFX | Insert | GFX menu |
| ROAR Trainer | Page Up | trainer tab EXTRA |
| ScaleUp | F11 | `scaleup.ini` `[ScaleUp] Key` |
| NetWing | F6 | `netwing.ini` `[Overlay] MenuKey` |
| EmberSight hub (`Mode=1`) | Insert | `[Overlay] HubKey` |

### Settings (embersight.ini)

`embersight-mod\embersight.ini`, created on first start:

| Key | Meaning |
|---|---|
| `[Overlay] Mode` | 0 = single (default, each mod opens its menu with its own key), 1 = hub |
| `Language` | 0 = German, 1 = English (all menus) |
| `Zoom` | 40–200 % (all menus) |
| `Scale` | font pixel size, 0 = automatic from the screen height |
| `MouseSpeed` | overlay cursor speed in percent |
| `HubKey` | virtual key of the hub (45 = Insert) |
| `HideHud`, `Pause` | hub switches HUD OFF / PAUSE |
| `[Panels]` | window positions and open state |

### For mod authors

Any mod can show its own panel through EmberSight. Include [`embersight/src/embersight.h`](embersight/src/embersight.h), then after process start:

```c
HMODULE m = GetModuleHandleA("embersight.dll");
ES_REGISTER reg = m ? (ES_REGISTER)GetProcAddress(m, "ES_Register") : 0;
if (reg) reg(&my_panel);   /* static ES_PANEL: id, title, version, flags, draw callback */
```

The draw callback runs once per frame and adds rows (line, button, toggle, slider, tabs, …) or draws freely at coordinates. Both structs start with their size, so mods and EmberSight can be updated independently. Further exports: `ES_GetState`, `ES_Show`, `ES_Render`, `ES_DrawPass`, `ES_KeepHud`. Details in the comment at the top of the header.

Build: `embersight/src/build.sh` (clang + lld, no SDK needed). Changelog: [embersight/CHANGELOG.md](embersight/CHANGELOG.md).

## How it is loaded

Each mod renames one DLL import of the EXE in place. The replaced DLLs are still used: each mod DLL loads the original itself and forwards to it.

```
Original:  TheIOfTheDragon.exe -> d3d8.dll, DSOUND.dll, DINPUT8.dll, OLEAUT32.dll, MSVFW32.dll
Modded:    TheIOfTheDragon.exe -> dragon_gfx.dll -> d3d8.dll
                               -> roar.dll       -> dsound.dll
                               -> embersight.dll -> dinput8.dll
                               -> scaleup.dll    -> oleaut32.dll
                               -> netwing.dll    -> msvfw32.dll
```

The patch definitions are in [`mod-patcher/mods.json`](mod-patcher/mods.json).

## Changelog

See [CHANGELOG.md](CHANGELOG.md) (Mod Patcher) and [embersight/CHANGELOG.md](embersight/CHANGELOG.md) (EmberSight).

## License

© 2026 [**o0ro**](https://github.com/o0ro) – [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/)

- You may share and modify this work **with credit to [o0ro](https://github.com/o0ro)** and a link to this repository.
- **No commercial use.**
- Modified versions must use the same license.

"The I of the Dragon" and all game files belong to their respective owners. This repository contains no original game files.
