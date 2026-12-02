# Changelog – EmberSight (embersight.dll)

Shared overlay for the mods of "The I of the Dragon". Newest first.

## 0.08 – 2026-12-02
- The hub is off by default: `[Overlay] Mode` defaults to 0 (single mode – each mod opens its menu with its own key, EmberSight still draws all menus and panels). Set `Mode=1` to use the hub (Insert, start bar, pause, HUD off).

## 0.07 – 2026-12-02
- Single mode for players who do not want the hub: `[Overlay] Mode=0` in `embersight.ini` (default 1 = hub). Insert does nothing then, no start bar, no dimming, no pause, no HUD hiding; each mod opens its menu with its own key and EmberSight still draws it (one hook, one cursor, same look, shared language and zoom).
- New export `ES_Show(id, show)` (open/close/toggle a hub window) and `ES_STATE.hubmode`.

## 0.06 – 2026-12-01
- Panel return flag `ESP_SOLO`: a hub window that returns it is drawn alone (no dimming, no start bar, other windows hidden); HUD hiding and pause stay.

## 0.05 – 2026-12-01
- New optional exports `ES_DrawPass(on)` (a mod's own screen displays are never hidden as HUD while the hub is open) and `ES_KeepHud()` (keeps the game HUD visible while the hub is open, called every frame).

## 0.04 – 2026-12-01
- Start bar switches HUD OFF and PAUSE (lit = on): choose whether EmberSight hides the HUD and pauses the game while it is open. Saved in `[Overlay] HideHud` and `Pause` (default 1).

## 0.03 – 2026-12-01
- Pause and HUD hiding no longer need other mods: EmberSight pauses through the time speed call of the main loop (0x46D90A, returns 0 like the game pause; the game speed value is not touched, so a trainer speed setting returns unchanged) and hides the HUD itself (2D draws of the game UI, same rules as the dragon_gfx HUD key, plus the target circle). Only in game; no pause in a network game.

## 0.02 – 2026-12-01
- Hub: Insert (`[Overlay] HubKey`) opens EmberSight – transparent dimmed screen, start bar at the top (one button per mod window, DE/EN, ZOOM, X), the opened mod menus as movable windows (several at once; open state saved in `[Panels] <id>Open`).
- While the hub is open the game is paused (game speed held at 0, restored on close) – not in a network game – and dragon_gfx hides the HUD.
- API: flags `ESF_HUB` (hub window with start bar button) and `ESF_CHILD` (hub window without button); `ES_STATE` adds `hub`, `hudoff`, `frozen`.

## 0.01 – 2026-12-01
- First version. Panel interface `ES_Register` (`src/embersight.h`, size-prefixed structs, compatible with `DG_Register` of dragon_gfx 1.01): frame, header (title, version, own header buttons, DE/EN, ZOOM, X), tabs, footer, tooltips, row layout (line/button/toggle/slider/gap/section) and free drawing (rect/text/button/switch/slider at coordinates).
- Own overlay mouse (DirectInput), blocks the game mouse while a panel wants it; panels dragged by the header, positions in `embersight.ini` [Panels]; the panel under the cursor gets the mouse, a click brings it to the front.
- Shared settings in `embersight.ini` [Overlay]: Language, Zoom (40–200 %), Scale (0 = automatic), MouseSpeed.
- Draws in its own Present hook, or inside the overlay pass of dragon_gfx (`ES_Render`, native resolution).
- Loaded by the EXE instead of DINPUT8.dll (Mod Patcher entry EmberSight); forwards `DirectInput8Create` to the real dinput8.dll (InstallDir\dinput8.dll if present).
