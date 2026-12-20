<!--
  reG2-3D — the section to prepend at the top of the repository README.md (above the reG2 text).
  Screenshot placeholders use docs/images/3d/*.png: replace them with real screenshots or delete.
-->

# reG2-3D

**GTA2 in full 3D.** reG2-3D is a fork of reG2 that adds a third-person 3D view to Grand Theft Auto 2: a
camera behind the character, 3D models of the city, cars and people, modern lighting, shadows, sky and
water. The game itself is untouched — same missions, physics and timing. Press **V** to switch between the
classic top-down view and 3D at any time.

<!-- SCREENSHOT: hero — 3D view, car at dusk/night -->
![reG2-3D — the 3D view at dusk](docs/images/3d/01-hero.png)

## The 3D view

- **Camera** — GTA III / San Andreas style: mouse look, crosshair in the centre of the screen (shots land
  where you aim), keeps clear of walls and follows ramps. Works on foot and in vehicles.
- **Movement** — relative to the camera (forward, back, strafe). In a vehicle, **CHASE CAMERA** makes the
  camera turn with your car.
- **The city in 3D** — streets, facades, roofs, stairs, ramps, bridges and water built from the game's own map
  data, with the game's original tiles.
- **Cars, people, objects** — all 83 cars have their own model; pedestrians are animated (clothing colours
  from the game's sprites, weapons in hand); phone booths, traffic lights, trees, the crane and the crusher
  are 3D too, the remaining objects stay as the game's sprites.
- **Car damage** — dents, cracked windscreens, crushed wrecks, lamps that light up, sirens.
- **Light and atmosphere** — sun and moon on the game's day/night clock, soft shadows, street lamps,
  headlights and brake lights, light from fires, explosions and gunfire, ambient occlusion, fog, sky with
  stars and clouds, water with waves and reflections.
- **Effects** — muzzle flashes, smoke, casings, a flamethrower stream; god rays, lens flare, depth of field
  and motion blur.

<!-- SCREENSHOT: 3D view on foot in daylight -->
![The 3D view in daylight](docs/images/3d/02-day.png)

<!-- SCREENSHOT: night with street lamps and headlights -->
![Night in the 3D view](docs/images/3d/03-night.png)

## Top-down view on Vulkan

With **RENDERER = VULKAN** the classic top-down view is drawn by the same 3D renderer, from above: real
map geometry and shadows, with the game's original sprites in place of the models. Gameplay and HUD stay the
same. **RENDERER = OPENGL** keeps the classic renderer. Both switch live.

<!-- SCREENSHOT: top-down view rendered by Vulkan -->
![The top-down view on Vulkan](docs/images/3d/04-topdown-vulkan.png)

## The new pause menu

A full-screen menu with six tabs: **LOAD**, **BRIEF**, **MAP**, **STATS**, **OPTIONS**, **GAME**. It works
with keyboard, mouse, gamepad and touch — the hints follow the device you use, and the cursor works in 3D
too. **MAP** shows the city with districts, gangs, legend, zoom and your waypoint; **LOAD** opens your saves
behind a warning.

<!-- SCREENSHOT: pause menu — tabs, GTA2 logo, hints -->
![The new pause menu](docs/images/3d/05-pause-menu.png)

## New options

| Where | Option | What it does |
| --- | --- | --- |
| **GAME** | **3D VIEW** | Start in 3D (on by default). **V** switches at any time. |
| **GRAPHICS** | **SHADERS** | Modern lighting (sun and moon, shadows, highlights, water) or the classic look. |
| **GRAPHICS** | **RENDERER** | **VULKAN** (default where available) or **OPENGL** — draws the 3D view, the top-down view and the top-down shadows. Switches live. |
| **CONTROLS** | **CHASE CAMERA** | The 3D camera turns with your vehicle. |

## Controls in 3D

| Action | Control |
| --- | --- |
| Switch 2D / 3D | **V** |
| Look around / aim | Mouse — the crosshair stays in the centre |
| Move | Your movement keys, relative to the camera (forward, back, strafe) |
| Fire, change weapon, enter cars | Your usual keys |

Gamepad, twin stick and touch controls from reG2 all work in the 3D view as well. Technical details are in
[`docs-3d/`](docs-3d/).
