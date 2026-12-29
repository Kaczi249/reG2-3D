# Port candidates from gta2-frontend-fix — separate plan (turn 429)

> **Closed on 2026-12-29 (the owner's decision).** Taken: P1.1 MOUSE AIM (t450), P1.2 the weapon-reach reticle
> (t558), P1.3 the loading screen (t443), P1.4 the `m.wav` line in `port/README.md` (2026-12-29) and P2.1's style
> details (t430). Not to be done: the rest of the PS1 skin (icons, the PSX pause window, the settings layout) and
> P2.2. Nothing of them was started in the code.

Source reviewed: https://github.com/gennariarmando/gta2-frontend-fix, default branch `main`, commit `aad146a`
(2023-03-21; 7 commits in all, last push 2023-12-27, 52 stars). It is a **Windows ASI plugin** for GTA2 9.6.0.0
(`FrontendFixII.asi`, 32-bit, MSVC 2019 / premake5, the Plugin SDK "II" + `injector`): ~4.9k lines of its own code
(`source/Main.cpp` 2 576 — almost the whole feature set; `GameSettings.cpp/.h` 286; `PsxSprites.h` 1 379 of embedded
32×32 RGBA icons; `GInputAPI.h` 335 interface to the separate GInputII mod; `Utility.h` 236; `ModuleList.hpp` 211;
`Settings.cpp/.h` 29; `Main.h` 86) plus vendored `pugixml`. It works by patching the 2004 freeware `gta2.exe` at fixed
addresses (`plugin::patch::Nop/Set`, `plugin::Events::*`, `injector::MakeCALL`, `RedirectJump`) and talks D3D8/9
render states and DirectInput8 directly.

This plan is **separate from the main task list** ([STATUS-3D.md](STATUS-3D.md), `Open items`) **and [PLAN-GTA2-RECOMPILED.md](PLAN-GTA2-RECOMPILED.md)**: it
lists what of that plugin is worth re-implementing in reG2-3D, in what order, and where it would land. It does not
change the task queue.

## 1. Licence and why no code can be copied

- The repository has **no licence file** (`gh repo view --json licenseInfo` → `null`), so it is all rights reserved:
  **no source code, no `PsxSprites.h` bitmaps, no assets** may be taken from it. Only the observed behaviour/design
  is a reference; every line we would add is written here from scratch.
- Its release archive ships `Data/frontend/Load00..03.tga` and `Data/GTAudio/M.wav` — PlayStation-release game art and
  music, not in the PC data and not ours to redistribute either. The four `Load0N.tga` are the original game's PS1
  loading pictures: **not committed here** — installed locally into the game data's `data\frontend` folder (turn 443)
  and read from there by `port/src/loading.cpp`; the repo carries none of them.
- Architecture differs completely: our fork is the **decompiled C++ source** (`Source/`) with SDL3 port layers
  (`port/`, `port/3D/`), where every frontend page, input and display mode is an ordinary function we own. Its
  `gta2.exe` addresses (`0x453020`, `0x4A7683`, `0x4CA080`, …) have no meaning for us — the features map to our own
  modules directly, mostly as smaller edits than the plugin's patches.

## 2. What reG2 / reG2-3D already has (do not re-port)

Checked against `port/src/settings.hpp` (`PortSettings::Id`), `port/src/menu.cpp`, `port/src/options_menu.cpp`,
`port/compat/src/pad.cpp`, `port/compat/src/mouse.cpp`, `port/compat/src/cursor.cpp`, `port/src/twin_stick.cpp` and
`docs-3d/REFERENCE-3D.md`. Most of the plugin is a 2022–23 predecessor of what reG2 already does, usually more fully:

| frontend-fix feature (source) | already in reG2 / reG2-3D |
| --- | --- |
| replaces `gta2manager.exe` + registry settings (`Main.cpp` 1888–1895, 2569–2574; `GameSettings.cpp`) | in-game options in the frontend on the unused page 12, reached from Options (`port/src/menu.cpp`, `options_menu.cpp`), settings `PortSettings::Id` in `settings.{hpp,cpp}`, stored in the per-user text file `gta2_registry.ini`; the pause menu's OPTIONS tab has the same pages |
| settings page: SFX/MUSIC sliders, resolution, screen type, lighting dusk/noon, language, mouse heading, restore defaults (`PopulateCustomMenu` 903, `DrawCustomPages` 1001, `ProcessCustomMenuOptions` 1221) | `kSfxVolume`, `kMusicVolume`, `kFullScreen` + `kDisplayMode` (SDL fullscreen modes: desktop or a listed size+refresh; runtime switch through `SetVideoModeFromSettings`/`OnVideoModeChanged`), `kAspectRatio` (to 21:9), `kLighting`, `kLanguage`, `kControls`, DEFAULT KEYS in `menu.cpp` |
| key rebinding page MENUPAGE_13: 11 actions + 5 mouse inputs, conflict unbind, Delete clears, Esc cancels (`DrawRedefineCtrlPage` 839, `ProcessCustomButtonPresses` 1350) | CONTROLS page in `menu.cpp`: 3 columns — keyboard, second key (`port/compat/src/pad.cpp`: key, mouse button 1–5, wheel notch — `kMouseCode`, `kWheelUpCode`/`kWheelDownCode`), gamepad — 15 controls, conflicting bindings swap, capture, DELETE clears, DEFAULT KEYS |
| mouse in every menu: pointer sprite, hover selects + sounds, click = Enter, wheel/arrows change values, drag on sliders, right button back, centre cursor on pause (`UpdateMouse` 670, `DrawMouse` 1519, `DrawSlider` 1582, `onProcessButtonPresses` 1981) | pointer on the original frontend pages (`PortOptionsMenu::PagePointer`), our own pages (`PortMenu::HandleMouse`, slider hit/click/drag, arrows, wheel), `options_menu.cpp` right-click back, pause tabs hover/click, city map drag/zoom/wheel (`city_map.cpp`), touch as pointer (`touch_controls.cpp`); custom cursor sprite built from the game's own `fstyle.sty` sprite (`cursor.cpp` `port_SetGameCursor`); cursor shown only when the mouse is the device in a menu and grabbed/hidden while aiming (`mouse.cpp` `port_MouseEndFrame`, `pad.cpp` `port_MouseMode`) |
| mouse controls the player's heading in top-down: ped turns to the cursor, crosshair drawn at the cursor, left/right turn disabled, off with a gamepad (`drawHudEvent` 1810, `onProcessPlayerKeys` 2282–2350) | `port/src/twin_stick.cpp` on foot: `Aim()`/`SetAim()` fire and turn the ped to the mouse in top-down and to the screen centre in TPP, reticle follows the pointer, keys strafe and turn to walk direction when the mouse is still; setting `kControls` TWIN STICK, `kCrosshair` (CONTROLS); reads the same mouse/gamepad mode switch (`port_PadMode`, `port_MouseMode`) |
| text speed Slow/Normal/Fast in the pause menu, initial speed Normal (`drawGamePaused` 2200s, `setInitialTextSpeed` 2484) | `kTextSpeed` on the GAME page: 5 levels (VERY FAST … VERY SLOW), default NORMAL |
| pause menu with SFX/MUSIC sliders, text speed, resume, quit confirm, help line; F3/F4/F6/F8/ESC legacy keys disabled (`drawGamePaused`, `patch::Nop` 2126–2152) | pause menu with tabs MAP / LOAD GAME / BRIEF / STATISTICS / OPTIONS / GAME (`menu.cpp`, `pause_menu_gta2.cpp`), OPTIONS tab = the full settings pages, quit confirm page, key hints; F3/F4/F6/F8 compiled out under `GTA2_PORT` (`Source/Player.cpp` 1012–1055) |
| runtime language switch without restart, `data\<code>.gxt` reloaded (`onTextLoad` 1880, `CText__Load` 609, `ProcessCustomMenuOptions` language case) | `Change(kLanguage)` frees and reloads `gText_0x14`, refreshes the zone name and HUD layout; e/f/g/i/s available when `data\<code>.gxt` exists (9.6 freeware ships only `e.gxt` and `s.gxt` — checked in the game data folder), plus the port's own 7 translations (`languages.cpp`); own text overlay system instead of the plugin's `bob_<lang>.gxt` |
| fullscreen / windowed / borderless windowed, 32-bit 60 Hz resolution list (`SetResolutionsList` 877, `resetVideoDevice` 2498) | SDL3 window + `kFullScreen`, `kDisplayMode` (all fullscreen modes of the primary display, native size and refresh), `kAspectRatio`, runtime change without restarting (`port/compat/src/video_port.cpp`, `window.cpp`) |
| Multi5 language support (e,f,g,i,s — the "j" entry is unreachable) | the 5 game languages above + our pl/nl/pt_BR/pt_PT/ru/tr/uk overlays |
| custom game-actions bound to mouse buttons and wheel; gamepad via GInputII (`ProcessCustomButtonPresses`, `GInputAPI.h`) | mouse buttons and wheel as the second key of every control, native SDL gamepad, analog driving, twin stick, rumble (`port/compat/src/pad.cpp`, `rumble.cpp`) |
| skip intro (`Set<BYTE>(0x4D145C + 2, 0)`), no demo, no credits on ESC, "fix enter key", `stateTwoKeys` (`Main.cpp` 1896–1920, 2479–2496) | intro gated by registry `do_play_movie` (`Source/Frontend.cpp` `do_play_movie` check), Bink intro skip with A/touch (`touch_controls.cpp`), all input through the port layer; no gta2manager to launch |

## 3. What is genuinely not in reG2-3D — candidates (ranked)

Effort: **S** ≤ 1 turn, **M** 1–3 turns, **L** 3+ turns. "Lands in" = our files.

### P1 — small, clearly useful

#### P1.1 MOUSE AIM as its own CONTROLS option (mouse heading without TWIN STICK)
- **Source:** `Main.cpp` `drawHudEvent` (1810–1835) and `onProcessPlayerKeys` (2282–2350): option
  `MouseControlledHeading` (in the settings page, default ON), ped rotated toward the cursor every step
  (`WorldToScreen2D` → screen delta → `atan2f` → `m_nRotation`, time-step scaled), turn keys cleared; also
  disabled while paused, replaying or in a car; cursor hidden while a pad is used.
- **Our base:** the same idea lives only under TWIN STICK — in the 2D top-down view the mouse turns the player
  **only when `TwinStick()` is on** (`PortTwinStick::PlayerPed()` = `TwinStick() || TppActive()`,
  `twin_stick.cpp`). A player who wants classic keyboard steering (A/D = turn, as the original) cannot face the
  cursor with the mouse at all.
- **What it gives:** a third CONTROLS choice next to CLASSIC / TWIN STICK — classic walking and aiming with the
  mouse pointer, the reticle at the pointer, while A/D keep turning as the original.
- **Lands in:** `port/src/twin_stick.cpp` (`PlayerPed()` / `PedControls()` gate: run `Aim()`/`DrawReticle()` with the
  new option while the twin-stick stick-move path stays off; clear the game's own turn input while the aim is live,
  as `SetAim` already does for twin stick), `port/src/settings.{hpp,cpp}` (new `Id`, GAME/CONTROLS page value and
  help, stored `REG2_3D_*`/`port_*` registry key), `port/src/menu.cpp` (CONTROLS page), `docs-3d/REFERENCE-3D.md`.
- **Gates:** single player only while aiming (the aim is not network-synced), off in replays; acts only on foot.
- **Effort:** S–M (1 turn). **Risk:** low–medium (input path shared by 2D, TPP, touch; verify TPP stays unchanged).
- **Status (turn 443): not implemented** — the settings confirmation (section 6) confirmed the mouse heading exists
  only under TWIN STICK (`port/src/twin_stick.cpp` `PedControls`); nothing added for this item yet.
- **Status (turn 450): done** — **MOUSE AIM** in OPTIONS → CONTROLS, right under CONTROLS, registry `port_mouse_aim`,
  off by default. With CONTROLS = **CLASSIC** the on-foot player in the 2D view faces the pointer and fires toward it
  (`twin_stick.cpp` `ClassicPed()` / `ClassicMouseAim()` / `AimFrom()` / `FreeAim()`); the rotation is written to
  `Char::mRotation` rather than `mTurnSpeed`, so the turn keys keep their own ramp — held, they turn him at the
  original's speed and the pointer takes over again on release; a jump turns at the original's jump turn speed; a stand
  at a car to get in does not turn. Nothing happens with CONTROLS = TWIN STICK (row greyed, `NEEDS CLASSIC`), in the
  3D view, in a car, in a network game or a replay, or while a gamepad gave the last input. See section 7.

#### P1.2 Weapon-reach crosshair: size from the selected weapon, pulse while firing
- **Source:** `Main.cpp` `drawHudEvent` (1810–1835): radius starts at `4.0 - weapon->m_nRange / 100.0`, grows by
  1 per step while attacking (until the weapon timer), eases back (`Interp`) when not; a small 4-arm cross is drawn
  at the pointer; nothing while unarmed or in a car.
- **Our base:** `DrawReticle()` in `twin_stick.cpp` draws `port_DrawReticle` at a fixed `18.0f * ToF(mUiScale)` —
  no relation to the weapon's reach and no fire feedback.
- **What it gives:** the reticle shows how far the gun reaches (pistol vs. rocket vs. flamethrower) and visibly
  opens while firing; purely visual, in both top-down and TPP.
- **Lands in:** `port/src/twin_stick.cpp` `DrawReticle()` (size = base × a reach factor from
  `Player`'s selected weapon type: the ped's weapon field, `Source/Weapon.hpp`, plus a small static table of
  per-type reach; pulse on `mNowAttackPressed` eased with a per-frame factor), `port/src/settings.cpp` only if the
  existing `kCrosshair` help text should mention it. No new setting needed.
- **Effort:** S (half a turn). **Risk:** low (drawing only; keep the TPP centre reticle as is).
- **Status (turn 558): done** — `DrawReticle()` (`port/src/twin_stick.cpp`) sizes the reticle by the on-foot selected
  weapon's reach (`WeaponReach(type)` in blocks: pistol/dual pistol/grenade 6, SMG/silent SMG/molotov 5, shotgun 2.5,
  flamethrower 1.5, rocket 14, shocker/electro-baton 1.0; factor against the pistol clamped 0.6–1.5) and opens it by
  35 % while attack is held (a pulse eased over 0.05 s up / 0.14 s down). Unarmed, PUNCH held and a car's roof gun
  keep the base size (the TPP centre reticle stays as before); no new setting. Measured (hidden GL run, 2560×1440,
  `REG2_3D_GIVEWEAPON=<type>`): pistol 40 px across, rocket 61 px, flamethrower 25 px, pistol while firing 54 px.

#### P1.3 Loading screen with a real progress bar and a rotating picture
- **Source:** `Main.cpp` `DrawLoadingBar` (1508), `drawLoadingBar` hook (2089–2125), `DrawBackground` random
  loading picture (1544–1575).
- **Our base:** the original loading page (`Frontend::DrawLoading()`, the `Loading_15` screen) still draws
  unchanged; reG2-3D's own load steps (map, bake, 3D models/atlases) can take a moment with no feedback.
- **What it gives:** a progress bar and a picture while loading, with progress reported from our own load phases
  (not the plugin's fixed 150-frame fake loop).
- **Lands in:** `Source/Frontend.cpp` `DrawLoading()` hook under `GTA2_PORT` + a new small
  `port/src/loading.{hpp,cpp}` (bar drawing in the menu's own rect style; progress from our own load phases:
  `LoadGameFiles`, `BootGame`, before the frame loop), with one of the original PS1 `data/frontend/Load00..03.tga`
  as the picture (the game's data files, as the plugin's release installs them; not in this repo).
- **Effort:** S–M (1 turn). **Risk:** low (a loading page must not deadlock the hidden test runs — verify with the
  normal start and `skip_frontend`).
- **Status (turn 443): done** — `port/src/loading.{hpp,cpp}`: random `Load00..03.tga` per boot from `data\frontend`
  (640×480 16-bit TGA; no files → the original loading page stays, one log line), the bar amber→red over a dark
  band; **turn 502: no text at all** — the `LOADING` label and the `%` (frontend fonts on the page, the level's
  message font during the boot — the face changed at the 35 % stage) are removed, the picture and the bar only;
  `Frontend::DrawLoading` page + `InitializeGame`
  frames (Begin / 35 % / 68 % / 78 % / Finish, 900 ms hold when started from the frontend, `REG2_3D_LOADINGHOLD`);
  `TopDownLighting` skips the loading frames (`PortLoading::Active()`), `kNumPictures` 13. Verified in hidden runs:
  frontend start (Loading: frontend page, art Load03 → stages → done hold 900 ms, pictures and bar in the frames),
  `skip_frontend` (Load00 picture + bar), and with the TGAs moved away (log line, normal boot).

#### P1.4 Menu music note: `data/GTAudio/m.wav` is already honoured
- **Source:** README "Restored console background music when returning to main menu"; the release ships `M.wav`.
- **Our base:** nothing to code — the decompiled `sound_obj::ProcessType2_Frontend_412490` already opens stream 0
  (`d.wav`) the first time the frontend runs and stream 1 (`m.wav`) after returning from a game; `OpenStream`
  falls back to `d.wav` when `m.wav` is missing. The 9.6 data ships only `D.wav` and `A.wav`, hence the fallback.
  On Linux the port's case-insensitive path resolver finds `D.wav`/`M.wav` written in any case.
- **What it gives:** users can drop any `m.wav` into `data/GTAudio` for a separate main-menu track; worth one README
  line. Optionally a short note that the PS1 track is not shipped by us.
- **Effort:** S (docs only). **Risk:** none.

### P2 — cosmetic, optional

#### P2.1 PS1-style skin for the frontend and pause menu
- **Source:** `Main.cpp` `DrawCustomPages`/`DrawSlider`/`SmoothRect`/`DoColorPulse` (the settings page with icons
  and 32-segment sliders, gradient selection, colour pulse), `drawGamePaused` (PSX pause window, help line, quit
  dialog), `PsxSprites.h` (7 icons), `DrawBackground` + random `Load00..03.tga`.
- **What it gives:** a PlayStation-era look of the menus as an alternative to our own design.
- **Constraints:** the plugin's look is built from PS1 art and its icons have no licence — any PS1 theme we build
  would need our own generated icons and windows (SVG/atlas, like `tools/models` UI work); the 640×480 layout
  values from `Main.cpp` are directly reusable only as geometry hints.
- **Lands in:** `port/src/menu.cpp` / `port/src/pause_menu_gta2.cpp` drawing helpers and a new `kTheme` option
  (or a `FRONTEND STYLE` setting), new `port/resources/` icons.
- **Effort:** L (3+ turns, mostly art and layout). **Risk:** low. Only worth it if the PS1 aesthetic is wanted.
- **Status (turn 430): partial, style details only** (the user: "menu pauzy mamy już własne, ale może część styli się
  przyda") — in our own menus, `port/src/menu.cpp` / `pause_menu_gta2.cpp`: 32-segment green→red level-meter
  sliders (`DrawSlider`), the moving rainbow scan on the row waiting for a binding (`DrawCaptureScan`), and the
  slow brightness pulse on the selected row's accent (`PulseColour` in `DrawSelectedRow`). Not taken: the PS1
  icons/bitmaps, the PSX pause window, the settings-page layout.

#### P2.2 Quick SFX/MUSIC/TEXT SPEED on the pause root (without entering OPTIONS)
- **Source:** `drawGamePaused` (main pause window: two sliders, text speed cycle, help text, resume/quit).
- **Our base:** all of it exists in the pause menu's OPTIONS tab (SOUND page, GAME page) and settings; the root
  pause page has the game's own menu plus tabs.
- **Value:** small — puts two sliders on the first pause screen. Optional; skip unless requested.
- **Effort:** S. **Risk:** low.

### P3 — checked and rejected

| idea | why not |
| --- | --- |
| XML settings file `ufiles/settings.xml` (pugixml) instead of the registry | our settings already live in a text file in the per-user folder (`gta2_registry.ini`); no pugixml needed, and the game's own keys stay compatible |
| deleting the `DMA Design Ltd\GTA2` registry keys (`Clear`) | Windows-only, and the port's registry file is already the single store |
| `resetVideoDevice` Win32 window juggling (`SetWindowLongPtr`, `SetWindowPos`) | SDL3 `video_port.cpp`/`window.cpp` already switch fullscreen mode and resolution at runtime |
| custom `CText__Load` GXT loader with `bob_<lang>.gxt` custom strings | `languages.cpp` overlay translations + `Translate` cover it with more languages |
| GInputII pad API, `ModuleList.hpp` | native SDL gamepad with analog driving, twin stick and rumble |
| copyright TGA/PS1 assets and `M.wav` | not ours to ship (section 1); `m.wav` is only a user-supplied optional file (P1.4) |
| absolute `gta2.exe` patches, `plugin::Events`, D3D render states, `g_pReplay->SetButton` input injection | different architecture (decompiled sources, SDL port layer) |
| credits/ESC/demo/intro/enter-key `Nop`s | covered or not applicable to the port's own frontend/input layer |

## 4. Proposed order

- **Turn A — P1.2** weapon-reach reticle (half a turn, no new setting) and **P1.4** README line for `m.wav`.
- **Turn B — P1.1** MOUSE AIM option in CONTROLS (one turn; hidden-game check in top-down + TPP + a car, and
  with a network game/replay excluded).
- **Turn C — P1.3** loading screen with progress (one turn; check hidden start and `skip_frontend`).
- **Optional later — P2.1** PS1 skin, only if the user wants the PlayStation look.

Verification for each: hidden Linux run with `tools/audit/gameapi.py` (`state`, `tp`, `shot`, `env`, `quit`),
A/B screenshots for visuals; no new `REG2_3D_*` switch without a line in `docs-3d/REFERENCE-3D.md`; any change to an
upstream file marked `reG2-3D` and checked with `python3 tools/repo/upstream_report.py --check`.

## 5. Open question for the user

Almost nothing of this plugin needs porting — reG2 already has its menu, mouse, display, language and rebinding
work, usually richer. The only real additions are **P1.1 MOUSE AIM without TWIN STICK** and **P1.2 the weapon-reach
reticle**; **P1.3** the loading bar and **P2.1** the PS1 skin are visual options. Which of them should be scheduled
first?


## 6. Settings confirmation (turn 443) — what is really implemented

The user asked to confirm that the settings options are actually implemented. Checked in the code
(`port/src/settings.cpp`: `Range`, `Value`, `Change`, `Help`; `port/src/menu.cpp`: pages, bindings, slots) and in a
running hidden game (`REG2_3D_HIDDEN=1`, test folder, `tools/audit/gameapi.py` mouse/key commands on the pause menu's
OPTIONS tab, registry read back after quitting):

| frontend-fix option (`source/Main.cpp`) | reG2-3D setting | where | confirmed |
| --- | --- | --- | --- |
| SFX volume slider (`sfxVolume` → `DMAudio.SetEffectsMasterVolume` / `SampleManager.SetStreamVolume(1, …)`) | `kSfxVolume`, SOUND page, slider 0..10 | `settings.cpp` `Range` 1811 / `Value` 1926 / `Change` 2180 (`gRoot_sound.SetSfxVol`, `[Sound] SFXVol`) | runtime: pause → OPTIONS → SOUND, click on the SFX track: 10 → **6**; after quit `SFXVol = 0x4C (76 = 6 × 127 / 10)` |
| MUSIC volume slider (`gameSettings.musicVolume`) | `kMusicVolume`, SOUND page, slider 0..10 | `Change` 2180 (`gRoot_sound.SetCDVol`, frontend stream volume, `[Sound] CDVol`) | runtime: click → **2**; after quit `CDVol = 0x19 (25 = 2 × 127 / 10)` |
| 3D SOUND toggle | `k3dSound`, SOUND page ON/OFF | `Change` `gRoot_sound.Set3DSound` + `[Sound] do_3d_sound` | runtime: the key `do_3d_sound` is written/changed by the click |
| TEXT SPEED slow / normal / fast (pause) | `kTextSpeed`, GAME page, 5 levels (VERY FAST … VERY SLOW) | `[Option] text_speed`; in game `gHud_2B00->GetTextSpeed()` | runtime: click NORMAL → **SLOW**; `text_speed` 3 → **4** |
| LIGHTING NOON / DUSK | `kLighting`, GAME page (TIME OF DAY): NOON / DUSK / DAY-NIGHT CYCLE | `Change` 2492 (`[Screen] lighting`, `Init_FrameRateLightingAndExplodingScores`) | runtime: click DAY-NIGHT CYCLE → **NOON**; `lighting` 2 → **0** |
| LANGUAGE (e/f/g/i/s, runtime reload of `data\<code>.gxt`) | `kLanguage`, GAME page | `Change` 2152 frees/reloads `gText_0x14`, refreshes HUD/frontend texts; e/f/g/i/s only where the `.gxt` exists (freeware ships e, s) + the port's own 7 translations (`languages.cpp`) | code: `kLanguage` handler compiles the reload path; menu shows only installed languages (`AnyLanguageInstalled`) |
| resolution list, screen type fullscreen / windowed / borderless (`SetResolutionsList`, `resetVideoDevice`) | `kFullScreen` (ON/OFF, windowed ↔ full screen = borderless desktop window), `kDisplayMode` (desktop borderless or a listed size+rate), `kAspectRatio`, DISPLAY page | `Change` 2322–2331 (`SetStartMode`, `SetVideoModeFromSettings`, `OnVideoModeChanged`); `port/compat/src/video_port.cpp` `FullscreenModes`, `Vid_SetMode` | code: all three switches present; no video-mode change in the hidden test (it runs a dummy wayland window) |
| restore defaults (`RESTORE DEFAULT` clears all settings + registry keys) | **partial**: only `DEFAULT KEYS` in CONTROLS resets the 15 bindings (`menu.cpp` `DefaultKeys`) — no all-settings reset button | — | not equivalent (bindings only) |
| mouse control of the player's heading (`MouseControlledHeading`, YES/NO) | **MOUSE AIM** in CONTROLS (P1.1, turn 450, off by default): with CONTROLS = CLASSIC the on-foot player in the 2D view faces the pointer, the turn keys still turn him; also CONTROLS = TWIN STICK (top-down `twin_stick.cpp` `PlayerPed()/Aim()`) and always in the 3D view | `port/src/twin_stick.cpp` `ClassicPed()/ClassicMouseAim()/AimFrom()/FreeAim()`, `settings.{hpp,cpp}` `kMouseAim` (`port_mouse_aim`), `menu.cpp` | runtime: hidden game, CLASSIC + `port_mouse_aim=1`: pointer right/left/up/down → `rot` 360/1080/720/0, right turn key held → rotates, released → back at the pointer, forward walks toward the pointer; `port_mouse_aim=0`: pointer leaves `rot` at 0; toggle in pause OPTIONS → CONTROLS takes effect at once; TWIN STICK greys the row (`NEEDS CLASSIC`); STATUS-3D turn 450 |
| key rebinding page (11 actions + 5 mouse inputs, conflict, Delete, Esc) | CONTROLS page: 15 controls in 3 columns — keyboard, second key (key / mouse button 1–5 / wheel notch, `kMouseCode`, `kWheelUpCode`/`kWheelDownCode` in `pad.cpp`), gamepad; conflicting bindings swap, DELETE clears, DEFAULT KEYS | `menu.cpp` `Bind`, `HandleInput`, `KeyName`, `AltName`, `PadName`; screenshot of the pause CONTROLS page | runtime: pause OPTIONS → CONTROLS showed the list; Enter on a row enters capture (`PRESS`), Escape cancels |
| mouse in menus (hover, click, wheel, drag sliders, right back, custom pointer, centre) | pointers on frontend pages (`PortOptionsMenu::PagePointer`), our pages (`PortMenu::HandleMouse`, `HandlePauseTab`), map drag/zoom (`city_map.cpp`); cursor sprite from `fstyle.sty` (`cursor.cpp`) | `port/compat/src/mouse.cpp` (`port_MouseEndFrame`), `cursor.cpp` | runtime: every click in this turn's checks was an API mouse event: tabs, pages, sliders, rows, wheel |
| PS1 pause menu with SFX/MUSIC sliders, text speed, resume, quit confirm | pause menu tabs MAP / LOAD / BRIEF / STATS / OPTIONS / GAME; OPTIONS = GAME, GRAPHICS, DISPLAY, SOUND, CONTROLS, WEATHER pages; QUIT page with confirm | `menu.cpp`, `pause_menu_gta2.cpp` | screenshots of the pause pages in this report |
| loading screen (picture + progress bar) | P1.3, now implemented (turn 443) | `port/src/loading.{hpp,cpp}` | runtime: see STATUS-3D turn 443 |
| skip intro (`Set<BYTE>(0x4D145C + 2, 0)`), no demo, no credits on ESC, enter key fix, `stateTwoKeys` | the port's own input/frontend layer: intro gated by registry `do_play_movie` (`Frontend.cpp`), Bink intro skippable with A/touch (`touch_controls.cpp`) | not patches on `gta2.exe` | not applicable as a 1:1 patch |
| console main-menu music `M.wav` | the decompiled game itself opens `m.wav` after returning from a game and falls back to `d.wav` (`sound_obj::ProcessType2_Frontend_412490`, `cSampleManager::OpenStream`) | REFERENCE-3D note only | code: present in `Source/sound_obj.cpp` |
| settings in `ufiles/settings.xml` (pugixml) | `gta2_registry.ini` text registry (per-user folder) | `port/compat/src/registry.cpp` | no XML needed |

## 7. P1.1 MOUSE AIM as its own option (turn 450) — what it is and what it touches

The user asked to check the mouse aim: we have it in game already, how would it affect things, and whether it
should be its own option. It is now a separate option, **MOUSE AIM** in OPTIONS → CONTROLS (off by default,
registry `port_mouse_aim`), so a player on the original's CLASSIC controls can point with the mouse without switching
to TWIN STICK's WASD movement.

| what | before (turn 448) | with MOUSE AIM on (CONTROLS = CLASSIC) |
| --- | --- | --- |
| on-foot heading in the 2D view | turn keys only | the pointer turns him each step (`Char::mRotation`), shots go where he faces |
| turn keys (LEFT / RIGHT) | turn at the original's ramp | still turn — for as long as a key is held the pointer keeps its heading; on release he faces the pointer again |
| forward / backward keys | along the facing | unchanged — now along the pointer's heading (walking is still the game's own) |
| reticle (CROSSHAIR on) | not drawn on foot with CLASSIC | drawn at the pointer, the window grabbed while aiming (`AimFrom` → `port_TwinStickAims`) |
| machine guns' lock | original lock on a nearby ped in the cone | free aim along the facing (`FreeAim`), as under TWIN STICK |
| a jump | turn keys with the jump's accel | pointer turns at the jump's turn speed (`kJumpTurnAccel` / `kMaxJumpTurn`); turn keys still turn him |
| a stand at a car to get in | none | no turn (`GoingToEnterCar`), as TWIN STICK's walk |
| CONTROLS = TWIN STICK | mouse aims on foot (WASD movement) | unchanged; the MOUSE AIM row is greyed and says `NEEDS CLASSIC` |
| 3D / TPP view | aim is the camera | unchanged (`TppActive()` skips it) |
| in a car | original driving and roof gun | unchanged — the ped in a car is not `ClassicPed()`, the roof gun keeps the original's SPECIAL turn |
| network game, replay, controls disabled | — | unchanged — `ControlledPed()` is NULL there (`mNumPlayers == 1`, `!bStartNetworkGame`, `!Replaying()`) |
| gamepad | — | the pad takes the aim over (`sMouse` false after any pad input), the turn keys work as the original |
| MOUSE AIM off (default) | — | nothing changes in CLASSIC (checked: the pointer leaves `rot` at 0) |

Checks (hidden Linux run, `REG2_3D_HIDDEN=1`, test folder, `tools/audit/gameapi.py`; the `state` reply gained
`rot=` — the player sprite's facing, Ang16 0 south / 360 east / 720 north / 1080 west):

- `port_controls=0`, `port_view_3d=0`, `port_mouse_aim=1`: pointer right → `rot=360`, left → `1080`, up → `720`,
  down → `0` (the ped faces the pointer); right turn key held with the pointer up → `rot` 720 → 485 → 182 → 1319 →
  1016, on release back at `720`; forward key held → position moved (44.50, 102.00) → (44.47, 100.19), toward the
  pointer.
- `port_mouse_aim=0`: pointer right/left/up leaves `rot=0`, the right turn key turns him (`908`).
- Pause → OPTIONS → CONTROLS: the row sits under `CONTROLS CLASSIC` and shows `MOUSE AIM OFF` with the help line
  `ON FOOT: ONLY THE TURN KEYS TURN THE PLAYER`; Enter → `ON`, help `ON FOOT: THE PLAYER FACES THE MOUSE POINTER; THE
  TURN KEYS STILL TURN HIM`; after resuming the pointer turns the ped at once (`rot=360`) and the registry gets
  `port_mouse_aim = dword:00000001` on quitting. With TWIN STICK the row is greyed, the value kept, and the line under
  the page reads `NEEDS CLASSIC`.
- TWIN STICK unchanged: pointer right → `rot=360`, forward key walks as before.
