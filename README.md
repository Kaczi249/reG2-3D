# reG2-3D

**GTA2 in full 3D — with extras.** reG2-3D is a fork of reG2 that adds a third-person 3D view to Grand
Theft Auto 2: a camera behind the character, 3D models of the city, cars and people, modern lighting, shadows,
sky, weather and water. On top of that it brings features the original never had: a weather simulation with
rain and thunderstorms, save anywhere, a weapon wheel, sprint, your own music on the car radio, a GTA San
Andreas style HUD and more. The game itself is untouched — same missions, physics and timing. Press **V** to
switch between the classic top-down view and 3D at any time.

![Driving in the 3D view](docs-3d/screenshots/screenshot-1.png)

## The 3D view

- **Camera** — GTA III / San Andreas style: mouse look, crosshair in the centre of the screen (shots land
  where you aim), keeps clear of walls and follows ramps. Works on foot and in vehicles. **CAMERA DISTANCE**,
  **DISTANCE AT SPEED** and **LOOK AHEAD** tune the boom.
- **Movement** — relative to the camera (forward, back, strafe). In a vehicle, **CHASE CAMERA** makes the
  camera turn with your car.
- **The city in 3D** — streets, facades, roofs, stairs, ramps, bridges and water built from the game's own map
  data, with the game's original tiles.
- **Cars, people, objects** — all 83 cars have their own model; pedestrians are animated (clothing colours
  from the game's sprites, weapons in hand); phone booths, traffic lights, trees, the crane, the crusher and
  the roadblock are 3D too, the remaining objects stay as the game's sprites.
- **Car damage** — dents, cracked windscreens, crushed wrecks, lamps that light up, sirens.
- **Light and atmosphere** — sun and moon on the game's day/night clock, soft shadows, street lamps,
  headlights and brake lights, light from fires, explosions and gunfire, neon signs lighting the street,
  ambient occlusion, bloom, fog, sky with stars and clouds, water with waves and reflections.
- **Weather** — a continuous weather simulation (GAME > WORLD > **WEATHER**): sun, clouds, overcast, light
  rain, rain, thunderstorms with lightning and thunder, and fog, blending into one another through the day in
  both views — rain drops and wet streaks in 3D, fog wisps and the lightning veil from above.
- **Effects** — muzzle flashes, smoke, casings, a flamethrower stream; explosions with scorch marks, flying
  debris and blast clouds; god rays, lens flare, depth of field, motion blur; a screen defocus that hides the
  sprite → model swap when you press **V**.
- **Sound** — true spatial 3D sound in the 3D view: the OpenAL listener sits at the camera, sounds fall off
  with distance and carry the height of their source above the street; the top-down view keeps the original's
  panning and volume.
- **Fonts and screens** — every letter drawn from smooth vector faces the engine builds itself (the game's
  own fonts and colours, rasterised at the screen's real resolution); the main menu and loading screen fill a
  widescreen, with the PlayStation release's loading pictures when the game data has them.

![On foot in the 3D view](docs-3d/screenshots/screenshot-2.png)

## Gameplay extras

- **SAVE ANYWHERE** — ten manual saves per profile from the pause menu's **GAME** tab (**SAVE GAME** row), next
  to the church and autosave slots; off in network games, and it also rescues a player who falls through the
  map.
- **SPRINT and JUMP ASSIST** — hold **Left Shift** (pad **L3**) on foot to run faster while the stamina bar
  lasts; JUMP ASSIST makes every jump go a little further.
- **WEAPON WHEEL** — hold **T** (pad **LB**) to pick your weapon from a pie, in slow motion in single player.
- **PUNCH** — fight with your fists while your weapon stays drawn (CONTROLS > PUNCH).
- **RADIO DIAL and MIXTAPE** — hold the next-station control in a radio car to tune a real dial with static;
  your own albums (MP3, FLAC, WAV, Ogg Vorbis in the game folder's `media/`) play as an extra station, with
  RADIO TUNING, REMEMBER RADIO STATION and TURN RADIO OFF.
- **GORE** — keep bodies, bigger and longer-lasting pools of blood, bloody footprints, longer blood tracks.
- **RADAR and HUD** — GPS routes to your mission target and waypoint on the minimap, a radar that turns with
  the 3D camera, and **HUD STYLE = NEW**: a GTA San Andreas style HUD built from the game's own sprites.
- **ANALOGUE FEEL** — dead zone and steering/pedal curves for gamepads (ORIGINAL, SMOOTH, SNAPPY, HEAVY,
  CUSTOM).
- **MOUSE AIM** — with CLASSIC controls the pointer turns the character and shoots toward it in the 2D view
  too.

## Top-down view on Vulkan

With **RENDERER = VULKAN** the classic top-down view is drawn by the same 3D renderer, from above: real
map geometry and shadows, with the game's original sprites in place of the models. Gameplay and HUD stay the
same. **RENDERER = OPENGL** keeps the classic renderer. Both switch live.

## The new pause menu

A full-screen menu with six tabs: **LOAD**, **BRIEF**, **MAP**, **STATS**, **OPTIONS**, **GAME**. It works
with keyboard, mouse, gamepad and touch — the hints follow the device you use, and the cursor works in 3D
too. **MAP** shows the city with districts, gangs, legend, zoom and your waypoint; **LOAD** opens your saves
behind a warning; **OPTIONS** is laid out in six pages — **GAME**, **GRAPHICS**, **CAMERA**, **DISPLAY**,
**SOUND**, **CONTROLS** — with **PLAYER**, **WORLD**, **EFFECTS** and **KEYBINDINGS** subpages, numbered
sliders and a binding table of keyboard, alternate key and gamepad per control.

![The MAP tab — districts, gang territories, legend and zoom](docs-3d/screenshots/menu-map.png)

## New options

| Where | Option | What it does |
| --- | --- | --- |
| **GAME** | **3D VIEW** | Start in 3D (on by default). **V** switches at any time. |
| **GAME** > **SAVES** | **AUTOSAVE**, **SAVE ANYWHERE** | Autosave after jobs and frenzies; ten manual save slots from the pause **GAME** tab. |
| **GAME** > **PLAYER** | **SPRINT**, **JUMP ASSIST**, **WEAPON WHEEL**, **WHEEL SLOW MOTION** | Sprint with a stamina bar, higher jumps, the weapon pie and its slow motion. |
| **GAME** > **PLAYER** | **BLOOD**, **KEEP BODIES**, **BIGGER POOLS**, **LONGER BLOOD**, **FOOTPRINTS** | The GORE group: blood and bodies as in the original or richer. |
| **GAME** > **WORLD** | **TIME OF DAY**, **CYCLE LENGTH**, **START TIME**, **CLOCK**, **WEATHER** | Day and night settings; **WEATHER** turns the whole weather simulation on or off. |
| **GRAPHICS** | **PRESET**, **RENDERER** | **CLASSIC** or **ENHANCED** graphics preset; **VULKAN** or **OPENGL** renderer, switching live. |
| **GRAPHICS** | **MODERN LIGHTING**, **SHADOWS**, **CAR HEADLIGHTS**, **LIGHT EFFECTS** | Sun and moon lighting, shadows, highlights and water, or the classic look. |
| **GRAPHICS** > **EFFECTS** | **AMBIENT OCCLUSION**, **BLOOM**, **MOTION BLUR**, **FIRE EFFECTS**, **GUN EFFECTS** | Post effects, including the camera motion blur. |
| **GRAPHICS** > **EFFECTS** | **SCORCH MARKS**, **DEBRIS**, **BLAST CLOUD** | Explosion extras: soot marks, flying debris and cloud shapes. |
| **CAMERA** | **CHASE CAMERA**, **CAMERA DISTANCE**, **DISTANCE AT SPEED**, **LOOK AHEAD** | The 3D camera: follows your heading, boom length in percent, pulls back and looks ahead with speed. |
| **DISPLAY** > **HUD** | **HUD STYLE** | **CLASSIC** (the original GTA2 HUD) or **NEW** (GTA San Andreas style). |
| **SOUND** | **3D SOUND**, **RADIO DIAL**, **RADIO TUNING**, **REMEMBER RADIO STATION**, **TURN RADIO OFF**, **MIXTAPE SOURCE**, **MIXTAPE ORDER** | Spatial sound, the car radio's dial, station memory and your own music. |
| **CONTROLS** | **MOUSE AIM**, **PUNCH**, **ANALOGUE FEEL**, **STEER DEAD ZONE**, **STEER CURVE**, **PEDAL CURVE** | Mouse aim with classic controls, fists with a weapon drawn, gamepad feel. |
| **CONTROLS** > **KEYBINDINGS** | **KEYBOARD**, **ALTERNATE**, **GAMEPAD** | One row per control, including SPRINT, WEAPON WHEEL, PUNCH and NEXT / PREVIOUS STATION. |

![OPTIONS > CAMERA — 3D VIEW, CHASE CAMERA and the 3D camera options](docs-3d/screenshots/menu-settings.png)

## Controls in 3D

| Action | Control |
| --- | --- |
| Switch 2D / 3D | **V** |
| Look around / aim | Mouse — the crosshair stays in the centre |
| Move | Your movement keys, relative to the camera (forward, back, strafe) |
| Sprint (on foot) | **Left Shift** (pad **L3**) |
| Weapon wheel | **T** (pad **LB**) |
| Punch (with PUNCH on) | **G** (pad **X**) |
| Radio dial | Hold the next-station control in a radio car |
| Fire, change weapon, enter cars | Your usual keys |

Gamepad, twin stick and touch controls from reG2 all work in the 3D view as well. Technical details are in
[`docs-3d/`](docs-3d/).

## Building reG2-3D

The fork builds its own binary, `reG23D`:

```sh
tools/build3d.sh                                  # Linux: build/build-linux, runtime release/release-linux
tools/build-release.sh linux|windows|android|all # release builds (Windows via llvm-mingw, Android via Gradle)
```

`tools/build-release.sh` fetches the pinned toolchains and libraries on demand; the build is described in
[`tools/README.md`](tools/README.md) and [`docs-3d/README-3D.md`](docs-3d/README-3D.md).

## Other repositories and credits

reG2-3D stands on other people's work. These are the repositories and projects it uses or takes ideas from;
their licences and credits stay with them.

**The base:**
- [reG2-project/reG2](https://github.com/reG2-project/reG2) — the reG2 port this fork is built on: `main` here is
  upstream `main` plus our commits, merged with newer upstream releases from time to time. Everything in the
  reG2 section below comes from it.
- [CriminalRETeam/gta2_re](https://github.com/CriminalRETeam/gta2_re) — the decompiled GTA2 source in `Source/`;
  the credit for the game code goes to the CriminalRETeam.
- [reG2-project/reG2-3DS](https://github.com/reG2-project/reG2-3DS) and
  [MrMilenko/reG2](https://github.com/MrMilenko/reG2) — the reG2 community ports for the Nintendo 3DS and the
  original Xbox.

**Features and ideas taken from:**
- [almost-drowned-rat/Grand-Theft-Auto-2-Recompiled](https://github.com/almost-drowned-rat/Grand-Theft-Auto-2-Recompiled)
  (MIT) — SAVE ANYWHERE, GORE, SPRINT / JUMP ASSIST, the 3D camera extras, the weather simulation, the
  explosion extras and neon signs, the weapon wheel, MIXTAPE and the radio dial, ANALOGUE FEEL and PUNCH are
  ports or re-implementations of its modules. Its documentation is copied, with its licence, under
  [`docs-3d/reference/rat/`](docs-3d/reference/rat/); the gamepad drawings (CC0) come from its `assets/ui/`
  (see [`port/resources/CREDITS-pads.md`](port/resources/CREDITS-pads.md)).
- [gennariarmando/gta2-frontend-fix](https://github.com/gennariarmando/gta2-frontend-fix) — the loading screen
  with the PlayStation pictures, MOUSE AIM and the menu slider/capture details were re-implemented from its
  behaviour (the repository has no licence, so no code or art was taken).
- [gennariarmando/classic-hud](https://github.com/gennariarmando/classic-hud) — the layout of **HUD STYLE = NEW**.
- [Hezkore/hez-gta-re3](https://github.com/Hezkore/hez-gta-re3) — a study of GTA III's camera compared with
  ours ([`docs-3d/RE3-NOTES.md`](docs-3d/RE3-NOTES.md)); no code taken.
- [Vike's GTA2 11.44](https://gtamp.com/gta2/) — some of the community crash fixes.
- [Michroma](https://github.com/googlefonts/Michroma-font) — the font of the reG2 logo (OFL).

**Libraries, tools and assets** (versions pinned in [`port/packaging/versions.sh`](port/packaging/versions.sh)):

| Project | Used for | Version |
| --- | --- | --- |
| [SDL3](https://github.com/libsdl-org/SDL) | window, input, audio, GL/Vulkan context | 3.4.22 |
| [OpenAL Soft](https://github.com/kcat/openal-soft) | 3D sound | 1.25.2 |
| [ENet](https://github.com/lsalzman/enet) | multiplayer transport (vendored in `port/net/enet/`) | 1.3.18 + master `5aa1b68` |
| [ANGLE](https://github.com/mmozeiko/build-angle) | OpenGL ES over Direct3D 11 on Windows | 2026-12-20 |
| [libarchive](https://github.com/libarchive/libarchive), [unshield](https://github.com/twogood/unshield) | first-start setup: archives and InstallShield cabinets | 3.8.11 / 1.6.2 |
| [zlib](https://github.com/madler/zlib), [xz](https://github.com/tukaani-project/xz) | PNG captures and libarchive's dependencies | 1.4 / 5.8.5 |
| [libbink](https://github.com/raynorpat/libbink) | Bink 1 movie decoder (LGPL 2.1+) | commit `73d884f` |
| [naett](https://github.com/hrydgard/ppsspp/tree/master/ext/naett-lib) (PPSSPP's copy of [erkkah/naett](https://github.com/erkkah/naett)) | update-check HTTP | commit `aa2a55c` |
| [dr_libs](https://github.com/mackron/dr_libs), [stb_vorbis](https://github.com/nothings/stb) | MIXTAPE decoders: MP3, FLAC, WAV, Ogg Vorbis | `dfbebc36` / v1.25 |
| [stb_truetype](https://github.com/nothings/stb) | rasterising the font faces (imgui copy in the GTA2Hax submodule) | — |
| [Khronos Vulkan headers](https://github.com/KhronosGroup/Vulkan-Headers) | Vulkan backend | — |
| [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) | Windows cross toolchain | 20261215 |
| [AppImage type2-runtime](https://github.com/AppImage/type2-runtime) | AppImage launcher | 20251108 |
| [Blender](https://www.blender.org/) | building the car, ped, prop and weapon models in `tools/models/blender/` (development only) | 5.3 |

**Submodules** (tools for the matching decompilation build in the root `CMakeLists.txt` only):
[GTA2Hax](https://github.com/CriminalRETeam/GTA2Hax),
[gta2_re_compile_tools](https://github.com/CriminalRETeam/gta2_re_compile_tools),
[cpp_permuter](https://github.com/CriminalRETeam/cpp_permuter),
[Manual-DLL-Loader](https://github.com/CriminalRETeam/Manual-DLL-Loader),
[Detours](https://github.com/MrSapps/Detours).

GTA2 itself — maps, sprites, sounds and the game data — is not included; you need your own copy (the free 2004
release works).

---

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/reg2_logo_black.svg">
    <img src="docs/images/reg2_logo_light.svg" width="160" alt="reG2">
  </picture>
</p>

# reG2

**reG2 is the definitive edition of GTA2 (Grand Theft Auto 2)**: the original 1999 game, rebuilt from its
decompiled source, running natively on Windows, Linux, macOS, Android, the Nintendo 3DS and
[in your browser](https://reg2-project.github.io/reG2/).

It plays like the original: the game logic is the same code, at its original 30 steps per second. Around
it, reG2 polishes everything you touch: smooth frames at your screen's refresh rate, widescreen up to 32:9, a real options menu,
full gamepad support, saves that don't punish you, modern online multiplayer, and extras like new lighting, day and night, twin stick
controls and more, each one optional and tuned to feel like it was always part of the game.

> [!WARNING]
> **reG2 is a beta.** Expect bugs, and please report them. Multiplayer is new and still rough around the edges.

You need your own copy of GTA2 for PC. The free 2004 release works.

**[▶ Watch the trailer (4K 60 fps)](https://youtu.be/Zov_DqJP3VU)**

[![Downtown at night](docs/images/pc_night_street.png)](https://youtu.be/Zov_DqJP3VU)

## Why reG2

reG2 approaches GTA2 the way a game designer would remaster it: keep what makes it fun, smooth out what
has aged, and make every addition fit. It respects DMA Design's original work and art style: new lighting,
effects and menus follow the game's own graphics, colours and rules, so they blend in. Each change, from the lighting to the saves, is played, compared
with the original and fine-tuned until it feels like it was always there. What changes how GTA2 plays
stays optional, so you choose your own balance between 1999 and today.

- **Faithful first.** CLASSIC is the 1999 game, exactly as it played.
- **Modern comfort.** Autosave, job retry and frenzy respawn spare you long replays.
- **Menus.** Every menu works with mouse, keyboard, gamepad or touch.
- **Sturdier than the original.** Crashes of the original are fixed, including some the community found.
- **Modern multiplayer.** A new netcode replaces the original's outdated DirectPlay game: players just join,
  with no ports to open, and the game stays responsive even with lag.

## Download

| System | Download |
|---|---|
| <img src="docs/images/icons/windows.svg" width="18" height="18" alt=""> Windows 10 or later | [reG2-windows-x64.zip](https://github.com/reG2-project/reG2/releases/latest/download/reG2-windows-x64.zip) |
| <img src="https://cdn.simpleicons.org/linux/8b949e" width="18" height="18" alt=""> Linux | [reG2-linux-x86_64.AppImage](https://github.com/reG2-project/reG2/releases/latest/download/reG2-linux-x86_64.AppImage), or [Flatpak](https://github.com/reG2-project/reG2/releases/latest/download/reG2-linux-x86_64.flatpak), or [tar.gz](https://github.com/reG2-project/reG2/releases/latest/download/reG2-linux-x86_64.tar.gz); 64-bit ARM: [reG2-linux-aarch64.tar.gz](https://github.com/reG2-project/reG2/releases/latest/download/reG2-linux-aarch64.tar.gz) |
| <img src="https://cdn.simpleicons.org/apple/8b949e" width="18" height="18" alt=""> macOS 11 or later (Apple Silicon and Intel) | [reG2-macos-universal.zip](https://github.com/reG2-project/reG2/releases/latest/download/reG2-macos-universal.zip) |
| <img src="https://cdn.simpleicons.org/android/8b949e" width="18" height="18" alt=""> Android 8.0 or later (ARM, 32 or 64-bit) | [reG2-android-universal.apk](https://github.com/reG2-project/reG2/releases/latest/download/reG2-android-universal.apk), or <a href="https://apps.obtainium.imranr.dev/redirect?r=obtainium://app/%7B%22id%22%3A%22io.github.reG2_project.reG2%22%2C%22url%22%3A%22https%3A%2F%2Fgithub.com%2FreG2-project%2FreG2%22%2C%22author%22%3A%22reG2-project%22%2C%22name%22%3A%22reG2%22%7D"><img src="docs/images/icons/obtainium_badge.png" height="40" alt="Get it on Obtainium" align="middle"></a> |
| Web browser | [Play in your browser](https://reg2-project.github.io/reG2/play/) with your own GTA2 folder |
| <img src="docs/images/icons/3ds.svg" width="18" height="18" alt=""> Nintendo 3DS (homebrew) | [reG2 3DS](https://github.com/reG2-project/reG2-3DS), its own repository |

All releases are on the [releases page](https://github.com/reG2-project/reG2/releases).

reG2-3D: the downloads above are the upstream reG2 builds, which do not include the 3D layer. reG2-3D is
built from source (see [Building reG2-3D](#building-reg2-3d)); its binary is named `reG23D`.

[![Get it on RecompLauncher](https://recomplauncher.com/assets/press/launcher/badge-dark.svg)](https://recomplauncher.com/game/reg2)

- **Windows:** unzip anywhere and run `reG23D.exe` (the reG2-3D build).
- **Linux:** the AppImage is the simplest: make it executable and run it. For the Flatpak,
  `flatpak install --user reG2-linux-x86_64.flatpak` (needs Flathub set up). The tarball runs with `./reG23D` (the reG2-3D build). On 64-bit ARM (a Raspberry Pi 4 or 5, Asahi Linux), take the aarch64 tarball.
  Nothing else to install: reG2 brings its own libraries and only uses the graphics, display and sound
  libraries every Linux desktop already has.
- **macOS:** the app isn't signed by Apple, so the first time, right-click it and choose Open.
- **Android:** install the APK and allow installs from that source when asked, or use Obtainium, which also keeps
  it up to date.

On first start reG2 asks for the game files: it can copy an existing GTA2 install, or install from the
free Rockstar Classics installer or the CD. Saves and settings go in your user folder: see [Where files go](#where-files-go).

### Community ports

Other people have taken reG2 to more systems. These ports are unofficial: they live in their own repositories,
so report their bugs there.

| System | Port |
|---|---|
| <img src="docs/images/icons/xbox.svg" width="18" height="18" alt=""> Original Xbox (homebrew) | [reG2 for the original Xbox](https://github.com/MrMilenko/reG2) by MrMilenko |

## Classic or enhanced

On first start, CHOOSE YOUR STYLE asks how you want to play. CLASSIC is the game as it was in 1999:
same lighting, same controls, saves at churches only. ENHANCED turns on refined lights and shadows, the
day and night cycle, twin stick controls, autosave, job retry and frenzy respawn. Nothing is forced: every extra below
can be turned on or off later in OPTIONS (start menu, or Escape in game), one by one.

![CHOOSE YOUR STYLE](docs/images/pc_welcome.png)

Whatever you pick, reG2 runs at your screen's resolution and refresh rate (a wide screen shows a bit more
on the sides), while the game keeps its original speed. The settings are in the game: OPTIONS replaces GTA2
Manager, the original's separate settings program, and Escape pauses a game and opens the same menu.

![The options menu](docs/images/pc_options_menu.png)

## Extras

**Graphics.** GRAPHICS > PRESET switches between CLASSIC and ENHANCED: true colour, per-pixel lighting,
car headlights, light from gunfire, explosions and fires, fire effects (heat haze, smoke and embers),
ambient occlusion, soft shadows, bloom, anti-aliasing.

![Classic and enhanced graphics](docs/images/pc_compare_graphics.png)

**Day and night.** GAME > LIGHTING > DAY-NIGHT CYCLE instead of the fixed dusk.

![A full day in 20 seconds](docs/images/pc_day_night.gif)

**Frame rate.** 60 fps by default, up to 240 or as fast as your screen (DISPLAY > FRAME LIMIT, where
30 ORIGINAL brings back the original's rate). The game still runs at its 30 steps per second and the
frames in between are interpolated, so it plays exactly the same, just smoother.

**Controls.** CONTROLS lets you change every key, in three columns: the original keys, a second set and
the gamepad.

- **Keyboard and mouse:** the second set is ready to use: WASD to move, F to get in and out of cars,
  left click to shoot, the wheel to change weapon.
- **Gamepad:** complete, beyond the original's basic joystick: any pad plugged in, analog driving, every
  menu, its own button pictures.
- **Twin stick** (CONTROLS > TWIN STICK), in the style of Hotline Miami: move with one stick or WASD, aim
  with the other or the mouse. Shots go where you aim and the camera leads a little ahead the way you aim;
  hold Shift (LT on a pad) to look out toward the cursor. The turrets of the fire truck, tank and gun jeep aim the same way.
- **Touch** (Android): a stick and buttons on foot, a steering bar with GAS and BRAKE in vehicles, two sticks with
  twin stick. They hide while a gamepad or keyboard is used.

![Twin stick](docs/images/pc_twin_stick.gif)

![Twin stick by touch on Android](docs/images/android_twin_stick.jpg)

**Minimap.** DISPLAY > MINIMAP (off by default) adds a small map of the streets around you in the bottom left
corner, with the gangs' icons, the job's targets, the places you have found, the gangs and peds out to get you and the
police around. It zooms out as the camera rises with speed. MINIMAP STYLE picks its frame: a police scanner drawn in
the HUD's style, or a round radar as in GTA3. The map is drawn in the level's colours, on an old monitor with a radar pulse in the scanner.

<p>
  <img src="docs/images/pc_minimap_scanner.png" width="49%" alt="The minimap as a police scanner">
  <img src="docs/images/pc_minimap_radar.png" width="49%" alt="The minimap as a round radar">
</p>

**City map.** MAP in the pause menu, or M in a game, shows the whole city with its districts and the gangs'
territories, and the church where you save. Garages, phones and other places appear on it once you have been near
them, and the streets you have yet to visit stay dark. Zoom in, look around and set a waypoint: an arrow then leads you there.

![The map of Residential, partly explored](docs/images/pc_city_map.png)

**More languages.** On top of GTA2's English, French, German, Italian, Spanish and Japanese, reG2 is translated
into Polish, Portuguese (Brazil and Portugal), Dutch, Russian, Ukrainian and Turkish.

**And also** 3D sound, camera zoom, HUD scale, a frame rate counter. The new menus follow the game's language, as far as your
copy of the game has it.

## Multiplayer

The original's network game was peer to peer over DirectPlay, which today's Windows barely supports: every player
had to open ports, and the whole game slowed down as soon as one player's connection did. reG2 replaces it with its
own netcode, built the modern way: a server runs the game, players join it from the menu, and it plays well even with
a high ping. Up to 10 players, with bots to fill in.

![Ten players on Residential](docs/images/pc_multiplayer.png)

Choose MULTIPLAYER in the start menu to join a server. To host one, see the
[dedicated server's guide](port/packaging/server/README.md).

## Saves

reG2 keeps the original church saves, one per city, and adds an optional autosave, job retry and frenzy respawn.

**Churches.** Church saves work exactly as before: same cost, and the same file the original reads. reG2
also keeps one per city, so you can go back to a city you left.

**Autosave.** GAME > AUTOSAVE saves after each job or kill frenzy and as you leave a city. A small SAVING
sign shows while it writes. When you quit from the pause menu, you choose: SAVE AND QUIT, or QUIT
without saving.

![The SAVING sign](docs/images/pc_saving.gif)

**Retry jobs.** GAME > RETRY JOBS: when a job or a kill frenzy fails, retry it from the pause menu, a few
steps from where it started, with the money you had then.

![RETRY in the pause menu](docs/images/pc_retry.png)

**Frenzy respawn.** GAME > FRENZY RESPAWN: a failed kill frenzy comes back on the map, like a job's phone after a
failure: its skull at once, or for a vehicle frenzy a new vehicle where the first one was parked, as soon as that spot
is clear and out of sight. A passed frenzy never comes back.

**Load game.** RESUME SAVED STATUS shows your saves with a tab per city: church save, autosave and retry,
each with its money, jobs passed and date.

![LOAD GAME](docs/images/pc_load_game.png)

AUTOSAVE, RETRY JOBS and FRENZY RESPAWN are off unless you turn them on, or pick ENHANCED. Purists can ignore all of it:
with CLASSIC, only churches save, as in the original.

## Where files go

reG2 looks for the game in `GTA2_DIR`, the current folder and its own folder, else in the per-user folder
below, where the first start copies it. Settings (`gta2_registry.ini`) and saves (`player/`) sit next to
the game data; `reG2.log` is written only after a crash or an error. Started from RecompLauncher, all of it
goes in the game's `recompdata` folder instead.

| System | Per-user folder |
|---|---|
| Windows | `%APPDATA%\reG2\` |
| Linux (AppImage, tar.gz) | `~/.local/share/reG2/` |
| Linux (Flatpak) | `~/.var/app/io.github.reG2_project.reG2/data/reG2/` |
| macOS | `~/Library/Application Support/reG2/` |
| Android | `Android/data/io.github.reG2_project.reG2/files/game/` (removed with the app) |

## Building

See [`port/README.md`](port/README.md). The matching build from gta2_re (MSVC 6, `build.py`) still works
as before.

## Credits

- reG2 is built on [gta2_re](https://github.com/CriminalRETeam/gta2_re) by the CriminalRETeam, and the
  credit for the game code goes to them: they rebuilt GTA2 (PC, version 10.5) function by function, in C++
  that compiles back to the original machine code.
- reG2's own code (port/) is written with AI coding tools (Claude), directed, played and checked by hand.
- [SDL3](https://libsdl.org), [OpenAL Soft](https://openal-soft.org).
- Some of the crash fixes come from the community, among them [Vike's GTA2 11.44](https://gtamp.com/gta2/) patch.
- The logo uses the [Michroma](https://github.com/googlefonts/Michroma-font) font (OFL).
- The rest of the third-party repositories, libraries and their versions — the reG2-3D fork's own credits — are
  listed in [Other repositories and credits](#other-repositories-and-credits).

## License

The port's own code (`port/`) and the workflows (`.github/`) are under the
[GNU AGPL 3.0 or later](port/LICENSE): if you share or host a modified version, share its source too, and
keep the "Based on reG2" attribution ([`port/NOTICE`](port/NOTICE)). The game code in `Source/` comes from
gta2_re, which has no license, and is not ours to license.

Grand Theft Auto and GTA2 are trademarks of Take-Two Interactive. Not affiliated with Rockstar Games or
Take-Two. No game data included.
