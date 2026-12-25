# Test API: controlling the running game from Python

`REG2_3D_API=<port>` opens a TCP socket in the game at `127.0.0.1:<port>`. One line = one command, one line =
reply (`ok ...` or `err ...`). Commands are executed by the 3D frame code (`ApiCommand` in `port/3D/frame3d.cpp`), the transport
is `port/3D/testapi.cpp` — thanks to this the script drives exactly what the player drives: the character, the camera and the view.

Thanks to this there is no longer any need to plan the test run in advance through environment variables (`REG2_3D_CAMAT`, `REG2_3D_YAW`,
`REG2_3D_FULLSHOT`...): a single game launch handles any number of places, shots and screenshots.

## Launching

```sh
REG2_3D_API=4599 ../reG2-3D/release/release-linux/reG23D &
```

On Windows (Git Bash), hidden and from a test game folder (see `README-3D.md`, "Moving the checkout"):

```sh
GTA2_DIR="$TEMP/reg2-test" SDL_AUDIODRIVER=dummy GTA2_NO_MESSAGEBOX=1 \
  REG2_3D_HIDDEN=1 REG2_3D_NOKEY=1 REG2_3D_API=4599 \
  /d/Games/GTA\ 2/reG2-3D/release/release-windows/reG23D.exe &
```

The game writes to the log `[testapi] listening on 127.0.0.1:4599`. The socket works independently of the view — also in classic
top-down (2D), so `view tpp` can be sent from any place.

## Python client

```python
import sys; sys.path.insert(0, 'tools/audit')
from gameapi import Game

with Game(4599) as g:
    g.tp(84.5, 243.4)          # character to the cell
    g.view('tpp')              # view from behind the back (no camera diving)
    g.cam(84, 243, 2)          # camera looks at the cell instead of the character
    g.yaw(4.33); g.pitch(0.05); g.dist(4.0)
    print(g.state())
    print(g.cmd('pick 0.45 0.50'))
    g.screenshot('/tmp/view.png')
    g.quit()
```

From the command line:

```sh
python3 tools/audit/gameapi.py state
python3 tools/audit/gameapi.py tp 84.5 243.4 view tpp shot /tmp/a.png
```

## Commands

| Command | What it does |
|---|---|
| `state` | `frame`, `view`, `renderer` (`vulkan` or `opengl` — the effective RENDERER option, Turn 353), character position, `yaw`/`pitch`/`dist`, `camfree`, `topdown`, `rot` (the character's own facing, Ang16: 0 south, 360 east, 720 north, 1080 west — the MOUSE AIM checks); `view` is the view the frame is drawn in (turn 858: `2d` in a train ride though 3D VIEW is on) and `ride=1` while the camera-mode ped is in a train |
| `tp <x> <y> [z]` | places the character on the cell (the game camera follows it); `z` defaults to 2.0 |
| `view <2d\|tpp>` | classic top-down or view from behind the back — immediately, without camera diving |
| `cam <x> <y> <z>` / `cam off` | the camera looks at the cell instead of the character / returns to the character |
| `yaw <rad>` / `pitch <rad>` / `dist <cells>` | camera orbit held every frame (overrides mouse and env) |
| `camera auto` | gives the camera back to the game (removes `yaw`/`pitch`/`dist`) |
| `camfree <0\|1>` | `1` = the camera can pass through walls (no pull-in) |
| `topdown <on\|off> [dist]` | audit camera: straight down at the character, north up; with `dist` exactly vertical |
| `hour <h>` | hour of the day/night cycle that the lighting computes from (also top-down) |
| `key <scancode> <0\|1>` | key pressed/released for the game's controls (DirectInput code: `key 0xC8 1` = forward, `0x1D` = attack, `0x01` = Escape; turn 433: the key's held state is set as well, so holding it works) |
| `mouse <x> <y> <move\|down\|up\|click\|right\|wheel> [n]` | a mouse event at a point of the game's frame (its pixels: 2560x1440 at that resolution, as the menus take them): `move` points, `click` is a left click, `right` a right one, `wheel n` notches (turn 317) |
| `weapon <kind> [<ammo>]` | the weapon in the player's hands on foot (turn 835: `0` the pistol, `100` the weapon's own default count), for the aiming tests |
| `brief <key>` | a brief — the dialog in the HUD's bottom band — from the text table (turn 843: `brief 2962`), for the HUD layout tests |
| `trains [board]` | the level's train carriages as `model@x,y` (turn 858); `trains board` sets the Enter key's own objective (`enter_train_37`) on the nearest one (it has to be within the game's 4 cells, the reply says `near X`) — for the ride camera's tests |
| `pick <u> <v>` | what is under a frame point (`u` horizontal, `v` down, 0..1): point, cell, level, normal, tile, cut-out |
| `shot <file.png>` | the next composed frame; the reply comes after the file is written |
| `vksky <file.png>` | the next 3D sky rendered by the Vulkan backend with the same camera and sky values (turn 278, [VULKAN-3D.md](./VULKAN-3D.md)) — the GL sky in the frame stays as it is, so both can be compared |
| `vkworld <file.png>` | the next 3D world pass rendered by the Vulkan backend (V1, turn 280, [VULKAN-3D.md](./VULKAN-3D.md)) — sky, ground/ocean and the visible batches from the same camera/light values; needs the run started with `REG2_3D_VULKAN=1` |
| `glworld <file.png>` | the GL 3D target right after the world draw (before the models, post and HUD) — the reference picture `vkworld` is compared against |
| `vkmodels <file.png>` | the next 3D world + model pass rendered by the Vulkan backend (V2, turns 283–284: the model meshes and the sprite program's quads captured from the GL draw loops; turn 285: the models and sprite cards of the GL shadow passes as casters) — compare with `glmodels` without `REG2_3D_NOMODELSHADOW` |
| `glmodels <file.png>` | the GL 3D target right after the model draw (before the post pass and the HUD) — the reference picture `vkmodels` is compared against |
| `vkreflect <file.png>` | the water reflection target (`sWidth/2 × sHeight/2`) rendered by the Vulkan backend (turn 286: `WorldShot` in reflection mode with the GL reflection world cull and the reflection pass's model/sprite draws) — compare with the GL `REG2_3D_REFLECTIONSHOT` picture |
| `vkpost <file.png>` | the Vulkan world + models + post pass (V4, turn 288: depth of field, motion blur, god rays, lens flare over the colour and depth images) — compare with `glpost` (run without `REG2_3D_NOPOST`) |
| `glpost <file.png>` | the GL post-processed picture (the post draw repeated into a single-sample target) — the reference picture `vkpost` is compared against |
| `quit` | ends the process |

### `pick` — "what is this pixel"

`pick` reads the same function that the debug crosshair uses (`PortWorld3D::PickAt`), so a bot can check
a screenshot numerically: what is under a given point, in which cell and at which level:

```python
g.cmd('pick 0.45 0.50')   # ok pick 83.00 243.60 2.72 cell 83 243 lvl 2 normal 1.00 0.00 0.00 tile 461 cutout 0
```

A grid scan of `pick` across the whole frame gives a rough depth map — this way gaps (a jump from 3 to
10 cells) and holes in the geometry can be found automatically, without looking at screenshots.

### Model test switches added in turn 258

| switch | what it does |
|---|---|
| `REG2_3D_TESTPEDMODEL=<ped>` | the test stand shows a pedestrian model by its graphic type (`0` civilian, `158` the character, `316` the cop) instead of the model index `REG2_3D_TESTMODEL` |
| `REG2_3D_TESTCRANE=<angle>` | spawns one of the game's own dock cranes beside the player (not a script crane), jib at that angle |
| `REG2_3D_TESTCRANE=<x>,<y>[,<angle>]` | the same at a cell |
| `REG2_3D_DEFDBG=<ids>` | dumps the object table's entry for those object ids (sprite type, base index, frames, size) — the only way to find an object the level holds no instance of |
| `REG2_3D_CRANEDBG=1` | prints each crane part's sprite, position and rotation right after the test crane is created |
| `REG2_3D_TILTDBG=1` | prints what `CarSlopeTilt` sampled under a car (nose, tail, right, left) and the pitch/roll it eased to |

- reG2-3D (turn 779): `state` also reports `aim=` (0..1, the 3D view's aiming mode: LT on the pad, the right mouse
  button on the keyboard and mouse); `mouse <x> <y> rdown|rup` holds and releases the right button (the aim control's
  second key); `aim` answers `ok aim class <0 aggressor|1 armed|2 ordinary> pos x y z screen sx sy yaw <rad>` when the
  aim assist (pad only) has a body locked, `ok aim none yaw <rad>` otherwise (the heading every shot uses).
