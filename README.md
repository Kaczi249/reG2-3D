# reG2-3D

**Grand Theft Auto 2 in full 3D.** reG2-3D is a fork of [reG2](https://github.com/reG2-project/reG2), the native port
of GTA2. It adds a third-person 3D view, modern lighting and weather, and optional gameplay extras. Missions, physics
and timing stay those of the original, and **V** switches between the classic top-down view and 3D at any time.

<!-- reG2-3D: the README is the fork's own page, in the place of upstream's; the notes like this one say which part is what -->
**[Download](#download)** · **[Features](#features)** · **[Controls](#controls)** · **[Building](#building)** ·
**[Credits](#credits)** · **[Licences](#licences)**

<!-- reG2-3D: the 3D view, not upstream's pictures -->
![The city from above in the 3D view](docs-3d/screenshots/screenshot-1.png)

<!-- reG2-3D: the same -->
![Driving a police car at night in the 3D view](docs-3d/screenshots/screenshot-2.png)

<!-- reG2-3D: upstream's own introduction and "Why reG2" are left to its page -->
> [!IMPORTANT]
> The game data is not included: you need your own copy of GTA2 for PC. The free 2004 release works.

## Download

Get the latest build from the **[releases page](https://github.com/Kaczi249/reG2-3D/releases/latest)**.

| System | File | How to start |
| --- | --- | --- |
| Windows 10 or later | `windows-x64.zip` | Unzip anywhere and run `reG23D.exe` |
| Linux (x86_64) | `linux-x86_64.AppImage` | Make it executable and run it |
| Linux (x86_64) | `linux-x86_64.tar.gz` | Unpack and run `./reG23D` |
| Android 8.0 or later | `android.apk` | Install it, allowing installs from that source |

<!-- reG2-3D: the systems the fork is built for -->
On the first start the game asks for your GTA2 files. It can copy an existing install, or install from the free
Rockstar Classics installer or the CD.

<!-- reG2-3D: what only upstream has -->
For macOS, the browser and other systems there is the original [reG2](https://github.com/reG2-project/reG2), without
the 3D view.

<!-- reG2-3D: upstream's list of community ports is left to its page -->
## Features

<!-- reG2-3D: what the fork adds, and what comes from reG2 -->
- **3D view:** a camera behind the character, on foot and in vehicles, with mouse look and a crosshair.
- **VR (experimental):** PC VR through OpenXR on Linux and Windows, with motion controllers: a steering wheel to turn by hand,
  car doors, a holster, magazines, a HUD on the wrists, and hands that touch and take things. It turns on when the game is started from a headset or one is connected (`--vr` and `--desktop` choose); the controls are in the [reference](docs-3d/REFERENCE-3D.md#virtual-reality-turn-1101).
- **3D models:** all 83 cars, animated pedestrians, weapons and props, in a city built from the game's own map.
- **Light and weather:** day and night, soft shadows, street lamps, headlights, neon, rain and thunderstorms. Optional
  path tracing with the Vulkan renderer, for graphics cards with ray tracing.
- **Sound:** spatial 3D sound, a radio dial, and MIXTAPE, which plays your own music as a radio station.
- **Gameplay extras:** save anywhere, sprint, jump assist, weapon wheel, punch, modern vehicle handling, a mod menu.
- **Interface:** a new pause menu, a city map, GPS routes on the radar, and a classic or San Andreas style HUD.
- **From reG2:** high frame rates, widescreen, gamepad, twin stick and touch controls, autosave, job retry and
  online multiplayer.

<!-- reG2-3D: CLASSIC and ENHANCED as the fork has them -->
The extras are set in **OPTIONS**, so you choose how close to the 1999 game you stay.

<!-- reG2-3D: the new menus -->
| City map | Options |
| --- | --- |
| ![The city map with districts and gang territories](docs-3d/screenshots/menu-map.png) | ![The camera options](docs-3d/screenshots/menu-settings.png) |

<!-- reG2-3D: instead of upstream's chapters on each extra -->
## Controls

<!-- reG2-3D: the controls the 3D view adds -->
These are the defaults in the 3D view. Keys can be changed in **OPTIONS > CONTROLS**.

<!-- reG2-3D: the same -->
| Action | Keyboard and mouse | Gamepad |
| --- | --- | --- |
| Switch between 2D and 3D | **V** | D-PAD Down |
| Look around and aim | Mouse | Right stick |
| Sprint | **Left Shift** | **L3** |
| Weapon wheel | **T** | **LB** |
| Punch, when PUNCH is on | **G** | **X** |
| City map | **M** | |
| Mod menu | **F11** | |

<!-- reG2-3D: the rest are the game's -->
Moving, shooting and getting into cars use your usual GTA2 keys.

## Where files go

<!-- reG2-3D: the fork's own folders -->
Settings (`gta2_registry.ini`) and saves (`player/`) are kept next to the game data, by default in:

| System | Folder |
| --- | --- |
| Windows | `%APPDATA%\reG2-3D\` |
| Linux | `~/.local/share/reG2-3D/` |
| Android | `Android/data/io.github.kaczi249.reg23d/files/game/` (removed with the app) |

The folder is separate from reG2's, so both can be installed side by side. If reG2-3D finds no files of its own on
Windows or Linux, it copies the game data, settings and saves once from the `reG2` folder, which versions up to 0.1.3
used. The `reG2` folder itself is not changed.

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
**Projects behind the features**

| Project | Used for | Licence |
| --- | --- | --- |
| [Grand-Theft-Auto-2-Recompiled](https://github.com/almost-drowned-rat/Grand-Theft-Auto-2-Recompiled) by almost-drowned-rat | Ported features: save anywhere, gore, sprint, jump assist, camera extras, weather, weapon wheel, mixtape, radio dial, analogue feel, punch | [MIT](docs-3d/reference/rat/LICENSE) |
| [gta2-seuko-mod](https://github.com/izawartka/gta2-seuko-mod) by izawartka | Feature set and keys of the mod menu; no code taken | Own terms: credit and link required, no selling |
| [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) by ThirteenAG | Idea of the plugin loader; no code taken | MIT |
| [classic-hud](https://github.com/gennariarmando/classic-hud) by gennariarmando | Layout of the San Andreas style HUD | MIT |
| [gta2-frontend-fix](https://github.com/gennariarmando/gta2-frontend-fix) by gennariarmando | Loading screen, mouse aim and menu details; no code taken | None stated |
| [hez-gta-re3](https://github.com/Hezkore/hez-gta-re3) by Hezkore | Study of the GTA III camera ([notes](docs-3d/RE3-NOTES.md)) | None stated |
| [GTA2 11.44](https://gtamp.com/gta2/) by Vike | Community crash fixes | None stated |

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
