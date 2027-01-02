# reG2-3D

**Grand Theft Auto 2 in full 3D, on a screen or in a VR headset.** reG2-3D is a fork of
[reG2](https://github.com/reG2-project/reG2), the native port of GTA2. You play the original city and missions from
behind the character, through his eyes or from above, and press **V** to change the view at any time.

<!-- reG2-3D: the README is the fork's own page, in the place of upstream's; the notes like this one say which part is what -->
**[Download](#download)** · **[Features](#features)** · **[Controls](#controls)** · **[Settings](#settings)** ·
**[VR](#vr)** · **[Files](#where-files-go)** · **[Building](#building)** · **[Credits](#credits)** · **[Licences](#licences)**

<!-- reG2-3D: the 3D view, not upstream's pictures -->
![A police chase at night in the 3D view](docs-3d/screenshots/screenshot-1.png)

<!-- reG2-3D: the same -->
![An explosion in the street in the 3D view](docs-3d/screenshots/screenshot-2.png)

<!-- reG2-3D: upstream's own introduction and "Why reG2" are left to its page -->
> [!IMPORTANT]
> The game data is not included: you need your own copy of GTA2 for PC. The free 2004 release works.

## Download

Get the latest build from the **[releases page](https://github.com/Kaczi249/reG2-3D/releases/latest)**.

| System | File | How to start | VR |
| --- | --- | --- | --- |
| Windows 10 or later | `windows-x64.zip` | Unzip anywhere and run `reG23D.exe` | Yes |
| Linux (x86_64) | `linux-x86_64.AppImage` | Make it executable and run it | Yes |
| Linux (x86_64) | `linux-x86_64.tar.gz` | Unpack and run `./reG23D` | Yes |
| Android 8.0 or later | `android.apk` | Install it, allowing installs from that source | No |

<!-- reG2-3D: the systems the fork is built for -->
On the first start the game asks for your GTA2 files. It can copy an existing install, or install from the free
Rockstar Classics installer or the CD.

<!-- reG2-3D: what only upstream has -->
For macOS or the browser there is the original [reG2](https://github.com/reG2-project/reG2), without the 3D view.

<!-- reG2-3D: upstream's list of community ports is left to its page -->
## Features

<!-- reG2-3D: what the fork adds, and what comes from reG2 -->
- **Three views:** behind the character, first person with aiming through the gun's sights, and the classic view from above.
- **3D models:** all 83 cars with interiors and working dashboards, animated people, weapons and street props, in a
  city built from the game's own map.
- **VR:** motion controllers, real reloads, a steering wheel you turn by hand, and a cigarette. See [VR](#vr).
- **Light and weather:** day and night, shadows, street lamps, headlights, fog, rain and storms. Optional path tracing
  on graphics cards with ray tracing.
- **Photo mode:** stop the game, fly the camera and save a picture without the HUD.
- **Sound:** spatial 3D sound, a radio dial, and MIXTAPE, which plays your own music in the car.
- **Play:** save anywhere, sprint, weapon wheel, GPS routes on a city map, modern car handling, a mod menu.
- **From reG2:** high frame rates, widescreen, gamepad and touch controls, autosave, job retry, online multiplayer.

The missions are those of the original, and most extras can be switched off.

<!-- reG2-3D: the new menus -->
| City map | Options |
| --- | --- |
| ![The city map with districts and gang territories](docs-3d/screenshots/menu-map.png) | ![The options menu](docs-3d/screenshots/menu-settings.png) |

<!-- reG2-3D: instead of upstream's chapters on each extra -->
## Controls

These are the defaults. You can change them in **OPTIONS > CONTROLS**. Android has its own touch controls.
There, a car is steered with a slider or with two arrow buttons: **OPTIONS > CONTROLS > GENERAL > CAR STEERING**.

<!-- reG2-3D: the controls the 3D view adds -->
| Action | Keyboard and mouse | Gamepad |
| --- | --- | --- |
| Walk, drive | **WASD** or arrows | Left stick; in a car **RT** gas, **LT** brake |
| Look around | Mouse | Right stick |
| Attack | Left button or **Left Ctrl** | **RT** |
| Aim | Right button | **LT** |
| Get in or out | **F** or **Enter** | **Y** |
| Jump, handbrake | **Space** | **X** |
| Sprint | **Left Shift** | **A** |
| Previous, next weapon | Wheel or **Z**, **X** | D-Pad Left, Right |
| Weapon wheel (hold) | **T** | **LB** |
| Horn, taunt | **E** or **C** | **B** |
| Punch, when PUNCH is on | **G** | **B** |
| Previous, next radio station | **F1**, **F2** | D-Pad Left, Right |
| Radio dial (hold) | **F2** | D-Pad Right |
| Change the view | **V** | D-Pad Down |
| City map | **M** | Pause menu |
| Photo mode | **F8** | Pause > GAME |
| Mod menu, when MOD MENU is on | **F11** | D-Pad Up |
| Pause | **Esc** | **Start** |

<!-- reG2-3D: turn 1190 -->
**Photo mode:** fly with **WASD** and the mouse, **Q** / **E** go down and up, the wheel zooms, **Z** / **C** tilt,
**T** / **G** change the time of day in the picture. **Enter** takes the photo, **H** hides the help, **Esc** leaves.
Photos are saved in `photos/` beside your [settings](#where-files-go).

## Settings

Everything is in **OPTIONS**, in the main menu and in the pause menu. Start with these:

<!-- reG2-3D: the options of the fork that matter most -->
| Setting | Where | What it does |
| --- | --- | --- |
| MODE | GAME | Sets most options at once. CLASSIC is close to 1999, RE-G2 is the default, MODERN turns on nearly everything |
| QUALITY | GRAPHICS | AUTO picks a level for your graphics card. **Choose a lower one first if the game is slow** |
| RENDERER | GRAPHICS | VULKAN or OPENGL. The first start picks one; try the other if the picture is wrong |
| RENDER SCALE | GRAPHICS | A smaller 3D picture, brought to full size. Faster, a little softer |
| MODERN LIGHTING | GRAPHICS | Lamps, sun and shadows on everything. Off by default on Android, where it costs the most |
| PATH TRACING | GRAPHICS | Traced light and reflections. Needs VULKAN and a fast card with ray tracing; off by default |
| CONTROLS | CONTROLS > GENERAL | HYBRID (default) suits mouse and gamepad, CLASSIC has the 1999 steering of the character |
| VEHICLE HANDLING | CONTROLS > GENERAL | ORIGINAL (default), or MODERN with real grip and drifts |
| AIM ASSIST | CONTROLS > AIMING | Helps you aim in the 3D view |
| CHARACTER MODEL | GAME > PLAYER | The man of GTA2's cover, or the man of GTA2's film |
| TIME OF DAY, DYNAMIC WEATHER | GAME > WORLD | Day and night, changing weather, or one weather of your choice with its own fog |
| SAVING | GAME | CHURCH ONLY; AUTOSAVE after each job, with SAVE GAME (ten slots, in the pause menu under GAME) too; or SAVE ANYWHERE: SAVE GAME alone. SAVE GAME does not save while you are wanted, in a car or on a job |
| MOD MENU, CHEATS | GAME | Spawn cars and weapons, teleport and more. Both are off by default |

**MIXTAPE:** put a folder of MP3, FLAC, WAV or Ogg files in `media/` in the game's data folder. It comes after the last
radio station.

## VR

<!-- reG2-3D: turns 1101 to 1188 -->
PC VR on Windows and Linux through OpenXR, with motion controllers. It is part of the normal download.

| Driving | On foot |
| --- | --- |
| ![Hands on the steering wheel in VR](docs-3d/screenshots/vr-driving.png) | ![A pistol in the hand in VR](docs-3d/screenshots/vr-pistol.png) |

> [!NOTE]
> VR is experimental. It is played on a Quest 3 through WiVRn on Linux. Rift, Index, Vive and Windows Mixed Reality
> controllers have bindings too, but nobody has tried them yet, nor a headset on Windows. Reports are welcome.

### Starting

1. Connect the headset to the PC and start its software (SteamVR, WiVRn or another OpenXR runtime).
2. Start reG2-3D. It goes into the headset by itself when it is started from there, when SteamVR is running, or when a
   headset is connected to WiVRn.
3. If it stays on the screen, start it with `--vr`. `--desktop` keeps it on the screen.

**Hold the menu button** to put the view straight. The settings are in the pause menu, under **VR SETTINGS**.

### Controls

The names are those of the Quest's Touch controllers. The game shows a picture of your own in **Pause > CONTROLS**.

| | On foot | In a car |
| --- | --- | --- |
| **Left stick** | Walk; click to sprint | Steer, when no hand is on the wheel; click for the radio dial |
| **Right stick** | Turn; up / down: change weapon; click: weapon wheel | Left / right: radio; up / down: car weapon; click: horn |
| **Right trigger** | Shoot, strike | Gas |
| **Left trigger** | Aim | Brake, reverse |
| **Right grip** | Hold the gun, take things, throw | Hold the wheel |
| **Left grip** | Magazine, second hand on the gun, take things, car door | Hold the wheel, door handle |
| **A** / **B** | Jump / reload | Car weapon / handbrake |
| **X** / **Y** | Draw or put away / get in | Next station / get out |
| **X** / **Y** held | Pause / next view | The same |

With SteamVR, hold **X** to pause: it keeps the menu button for itself.

### What your hands can do

- **Guns:** squeeze the right grip behind your shoulder to draw, and keep it squeezed. Let go and the gun goes back.
  Put the left hand on a long gun to steady it.
- **Reload:** press **B** to drop the magazine, take a new one from your belt with the left grip, and push it into the
  gun. A rocket goes in from behind. For two pistols, lower both hands to the belt. Empty and in a hurry? Press **B**
  twice.
- **Throw:** hold the grip or trigger, swing, and let go.
- **Drive:** squeeze a grip at a car's door to get in. Hold the wheel with one or both hands. The horn, the radio, the
  handbrake lever and the door handle work by hand.
- **Phones:** take the receiver with the grip and hold it to your ear to answer.
- **People:** they wave back, raise their hands at a gun, and get angry when pushed.
- **Left wrist:** look at it for the radar, health, wanted level, money and messages. The right one shows your ammunition.

### How to smoke

1. Bring an **empty hand to your mouth** and **squeeze the grip**. The cigarette lights. Keep the grip squeezed.
2. Hold it at your mouth and **hold the trigger** to draw on it.
3. **Let go of the trigger**, or move the hand away, to breathe the smoke out. A longer draw gives more smoke.
4. **Let go of the grip** to throw it away.

It works on foot and in a car, in the view from the eyes, with a hand that is not on the wheel. The left hand can smoke
while the right one holds a gun. It is only for the look: it changes nothing in the game.

### VR settings worth knowing

| Setting | What it does |
| --- | --- |
| VR VIEW | From the eyes, behind the back, or the city below you like a model |
| VR COMFORT | Darkens the edge of the picture while you move. Use STRONG if you feel sick |
| VR TURN | Turn in steps of 30 or 45 degrees, or smoothly |
| EYE HEIGHT | Raises your eyes, for playing seated |
| GRIP BUTTON | HOLD keeps the gun while you squeeze; PRESS TO DRAW keeps it in the hand |
| VR RELOAD | BY HAND, BY BUTTON or AUTO (no reloading, as in the original) |
| STEERING WHEEL | By hand, or with the stick alone |
| WHEEL TURN, WHEEL DEAD ZONE | How far and how calmly the wheel turns the car |

On Linux VR always uses OpenGL. On Windows it follows RENDERER; under Proton only VULKAN reaches the headset.

## Where files go

<!-- reG2-3D: the fork's own folders -->
Settings (`gta2_registry.ini`), saves (`player/`), photos (`photos/`) and your music (`media/`) are kept with the game
data, by default in:

| System | Folder |
| --- | --- |
| Windows | `%APPDATA%\reG2-3D\` |
| Linux | `~/.local/share/reG2-3D/` |
| Android | `Android/data/io.github.kaczi249.reg23d/files/game/` (removed with the app) |

The folder is separate from reG2's, so both can be installed side by side.

## Building

<!-- reG2-3D: the fork's build scripts -->
```sh
tools/build.sh           # Linux, runs from release/release-linux
tools/build.sh windows   # or: linux-portable, android, all
```

More in [`docs-3d/README-3D.md`](docs-3d/README-3D.md) (the 3D layer), [`tools/README.md`](tools/README.md) (tools) and
[`port/README.md`](port/README.md) (the port).

## Credits

<!-- reG2-3D: the fork's credits, with upstream's and gta2_re's -->
**Thank you**

- **[Jochen Parmentier (@jochenparm)](https://github.com/jochenparm)**, for more than 50 merged pull requests to
  reG2-3D: fixes to the 3D view, Vulkan, camera, sound, controls and menus.
- **[The reG2 project](https://github.com/reG2-project/reG2)** and its contributors, for the port this fork is built on.
- **[CriminalRETeam](https://github.com/CriminalRETeam/gta2_re)**, for gta2_re, the decompiled GTA2 source.
- **DMA Design and Rockstar Games**, for the original game.

<!-- reG2-3D: what each part is under; the port's own licence is in the last lines -->
<details>
<summary><b>Projects behind the features</b></summary>

| Project | Used for | Licence |
| --- | --- | --- |
| [Grand-Theft-Auto-2-Recompiled](https://github.com/almost-drowned-rat/Grand-Theft-Auto-2-Recompiled) by almost-drowned-rat | Ported features: save anywhere, gore, sprint, jump assist, camera extras, weather, weapon wheel, mixtape, radio dial, analogue feel, punch | [MIT](docs-3d/reference/rat/LICENSE) |
| [gta2-seuko-mod](https://github.com/izawartka/gta2-seuko-mod) by izawartka | Feature set and keys of the mod menu; no code taken | Own terms: credit and link required, no selling |
| [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) by ThirteenAG | Idea of the plugin loader; no code taken | MIT |
| [classic-hud](https://github.com/gennariarmando/classic-hud) by gennariarmando | Layout of the San Andreas style HUD | MIT |
| [gta2-frontend-fix](https://github.com/gennariarmando/gta2-frontend-fix) by gennariarmando | Loading screen, mouse aim and menu details; no code taken | None stated |
| [hez-gta-re3](https://github.com/Hezkore/hez-gta-re3) by Hezkore | Study of the GTA III camera ([notes](docs-3d/RE3-NOTES.md)) | None stated |
| [GTA2 11.44](https://gtamp.com/gta2/) by Vike | Community crash fixes | None stated |

</details>

The code of reG2 and reG2-3D is written with AI coding tools, directed and checked by people.

## Licences

There is no single licence for the whole repository:

| Part | Licence |
| --- | --- |
| `port/` and `.github/` | [GNU AGPL 3.0 or later](port/LICENSE), with the additional terms in [`port/NOTICE`](port/NOTICE) |
| `Source/` and the rest of gta2_re | No licence. The decompiled game code is not ours to license |
| Third-party code and assets | Their own licences, listed below |

If you share or host a modified version of the AGPL code, you must offer its source and keep this attribution:
**Based on reG2, https://github.com/reG2-project/reG2**.

<details>
<summary><b>Libraries and code</b></summary>

| Component | Version | Licence | Used for |
| --- | --- | --- | --- |
| [SDL](https://libsdl.org) | 3.4.22 | zlib | Window, input and audio output |
| [OpenAL Soft](https://openal-soft.org) | 1.25.2 | LGPL 2.0 or later | 3D sound |
| [libbink](https://github.com/raynorpat/libbink) | `73d884f` | [LGPL 2.1 or later](port/3rdParty/libbink/LICENSE) | The game's movies |
| [ENet](http://enet.bespin.org) | 1.3.18 + `5aa1b68` | [MIT](port/net/enet/LICENSE) | Multiplayer |
| [naett](https://github.com/erkkah/naett) | `aa2a55c` | [MIT](port/3rdParty/naett/LICENSE) | HTTP requests |
| [dr_libs](https://github.com/mackron/dr_libs) | `dfbebc36` | Public domain or MIT-0 | MP3, FLAC and WAV in MIXTAPE |
| [stb_vorbis](https://github.com/nothings/stb) | 1.25 | Public domain or MIT | Ogg Vorbis in MIXTAPE |
| [stb_truetype](https://github.com/nothings/stb) | 1.26 | Public domain or MIT | Fonts |
| [libarchive](https://libarchive.org) | 3.8.12 | BSD | Reading the game's installer and disc images |
| [unshield](https://github.com/twogood/unshield) | 1.6.2 | MIT | Reading InstallShield archives |
| [zlib](https://zlib.net) | 1.4 | zlib | Decompression |
| [xz (liblzma)](https://tukaani.org/xz/) | 5.8.5 | 0BSD | Decompression |
| [ANGLE](https://chromium.googlesource.com/angle/angle) | 2026-12-20 | [BSD](port/packaging/windows/licenses/ANGLE.txt), with [Abseil](port/packaging/windows/licenses/abseil-cpp.txt) under Apache 2.0 | OpenGL ES on Direct3D 11 (Windows) |
| [Vulkan headers](https://github.com/KhronosGroup/Vulkan-Headers) | | Apache 2.0 or MIT | Vulkan renderer |
| [OpenXR headers](https://github.com/KhronosGroup/OpenXR-SDK) | | Apache 2.0 or MIT | Experimental VR (Linux, Windows) |
| [AppImage runtime](https://github.com/AppImage/type2-runtime) | 20251108 | MIT | The AppImage |
| [fflate](https://github.com/101arrowz/fflate) | | [MIT](port/web/site/vendor/fflate.LICENSE) | reG2's web version |
| [idb-keyval](https://github.com/jakearchibald/idb-keyval) | | [Apache 2.0](port/web/site/vendor/idb-keyval.LICENSE) | reG2's web version |

Pinned sources and checksums are in [`port/packaging/versions.sh`](port/packaging/versions.sh).

</details>

<details>
<summary><b>Sounds, models, fonts and pictures</b></summary>

| Asset | Author | Licence |
| --- | --- | --- |
| [Rain (loopable)](https://opengameart.org/content/rain-loopable) | Ylmir | CC0 |
| [AMB Rain Loop 2](https://opengameart.org/content/amb-rain-loop-2) | Kresiek The Furry | CC0 |
| [Rain in the Gutter Loop](https://opengameart.org/content/rain-gutter-loop) | Ogrebane | CC0 |
| [100 CC0 SFX #2](https://opengameart.org/content/100-cc0-sfx-2) (thunder) | rubberduck | CC0 |
| [Rain + Long Thunder](https://opengameart.org/content/rain-long-thunder) | Sara | CC0 |
| [Human Base Meshes](https://www.blender.org/download/demo-files/) (hands, faces, bodies) | Blender Studio | CC0 |
| [Controller Prompts Pack](https://greatdocbrown.itch.io/gamepad-ui) (key and button pictures) | greatdocbrown | CC0 |
| [Social Media Icon](https://megacrash.itch.io/social-media-icon-pixel-art) (Discord key) | megacrash | CC0 |
| [Michroma](https://github.com/googlefonts/Michroma-font) (logo font) | The Michroma project | SIL OFL 1.1 |
| [Simple Icons](https://simpleicons.org) (website) | Simple Icons | CC0 |
| [Lucide](https://lucide.dev) (website) | Lucide contributors | [ISC, some icons MIT](port/web/home/icons-licenses.txt) |

The fonts in `assets/fonts/` are traced from the bitmap fonts of GTA2. How each sound was edited is in
[`assets/audio/CREDITS.txt`](assets/audio/CREDITS.txt).

</details>

<details>
<summary><b>Development only</b></summary>

These are not part of the released game.

| Tool | Licence | Used for |
| --- | --- | --- |
| [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) 20261215 | ISC; LLVM under Apache 2.0 with exceptions | Windows builds |
| [Blender](https://www.blender.org) 5.3 | GPL | Making the 3D models |
| [Detours](https://github.com/MrSapps/Detours) | Microsoft Research licence, non-commercial use only | Matching build of gta2_re |
| [Manual-DLL-Loader](https://github.com/CriminalRETeam/Manual-DLL-Loader) | GPL 3.0 | Matching build of gta2_re |
| [cpp_permuter](https://github.com/CriminalRETeam/cpp_permuter) | MIT | Matching build of gta2_re |
| [GTA2Hax](https://github.com/CriminalRETeam/GTA2Hax), [gta2_re_compile_tools](https://github.com/CriminalRETeam/gta2_re_compile_tools) | None stated | Matching build of gta2_re |

</details>

---

Grand Theft Auto and GTA2 are trademarks of Take-Two Interactive. This project is not affiliated with or endorsed by
Rockstar Games or Take-Two, and includes no original game data.
