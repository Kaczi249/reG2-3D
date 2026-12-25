# reG2-3D

reG2 with 3D models, a directional crosshair and dynamic lighting: a presentation layer (TPP) over the game that
reads its state and does not duplicate systems. All 3D-layer source files live in one folder, **`port/3D/`**
(moved there from `Source/3D/` in turn 721, so `Source/` holds only gta2_re; the build lists them in
`port/cmake3d.cmake`). The pause-menu header is the separate UI layer in
`port/src/pause_menu_gta2.cpp`.
Upstream's code stays practically untouched — a few hooks marked `reG2-3D`, so the fork can be merged with a newer
upstream.

Documentation (the [`docs-3d/`](.) folder, the same one this file lives in):

| file | what it contains |
| --- | --- |
| `README-3D.md` | **how** — modules, `REG2_3D_*` switches, model pipeline, shaders |
| `STATUS-3D.md` | **what and when** — turn log with numbers and verification |
| `CARS-PLAN.md` | **the car models** — separate plan (goal, pipeline, measured state, open points P1–P8, gate commands) and the whole journal of the car-model workstream (every car-model turn copied from STATUS-3D.md, t43–t828) |
| `UPSTREAM-3D.md` + `upstream/*.diff` | **register of changes in upstream files** and the version bump procedure |
| `PLAN-GTA2-RECOMPILED.md` | **separate plan** — what is worth porting from `almost-drowned-rat/Grand-Theft-Auto-2-Recompiled` (turn 421) |
| `PLAN-GTA2-FRONTEND-FIX.md` | **separate plan** — what is worth taking from `gennariarmando/gta2-frontend-fix` (turn 429) |

The repository [`README.md`](../README.md) opens with the user-facing reG2-3D section (the 3D view, the pause
menu, the new options, screenshots in `screenshots/`); the reG2 text follows below it.

## Hooks: what reG2-3D changes in existing upstream files

The full register (80 modified upstream files at turn 325 — `python3 tools/repo/upstream_report.py` prints the current list — every hunk with a `reG2-3D` comment, diffs in `upstream/*.diff`) is in
[`UPSTREAM-3D.md`](UPSTREAM-3D.md); it is guarded by `python3 tools/repo/upstream_report.py --check`. The rule: **new
code = a file in `port/3D/`**; we touch an upstream file only where a hook must be in the middle (and then the
change is usually 1–4 lines). A full tour of GTA III's camera (hez-gta-re3) and what of it would fit here is in
[`RE3-NOTES.md`](RE3-NOTES.md).

Summary by area:

| area | upstream files | what was added |
| --- | --- | --- |
| game code (`Source/`) | `Game.cpp`, `Hud.cpp`, `sprite.cpp`, `Light.hpp`, `MapRenderer.hpp`, `MapRenderer.cpp`, `Ped.cpp`, `TileAnimManager.hpp`, `Weapon.cpp`, `sound_obj.cpp` | a call in `Game::Draw` (the 3D frame) and one in `Hud::DrawGui` (agent panel), `HideSprite` in `Sprite::Draw`, **declarations only** of `CollectLightsInArea` and `PortBeginLayer` (implementations in `port/3D/lights3d.cpp`, `maprenderer3d.cpp`), water flag in `DrawLeftSide`, `PortFrame3D::SkipsWorld2D`, aim angle from `PortTwinStick` (guarded by `GTA2_PORT`, so the upstream decompilation build still compiles), `gTileAnimPool` declaration and 2D/3D sound volume sync |
| build + packaging | `port/CMakeLists.txt`, `port/packaging/{linux_packages,windows_zip,appimage,macos_app}.sh`, `port/packaging/flatpak/io.github.reG2_project.reG2.yml` | `include(port/cmake3d.cmake)` for the 3D build, both platform source lists for `pause_menu_gta2.cpp`, and every package copies the `assets/` tree (models + runtime sheets) beside the binary |
| renderer | `gbh_api.cpp`, `gl_renderer.hpp/.cpp`, `gl_funcs.hpp` | capture of bake triangles and the frame light list, 4 accessors + 2 `PortPass3D` calls, 10 GL entry points at the end of the list |
| port | `day_night.cpp/.hpp`, `lights.cpp/.hpp`, `settings.cpp/.hpp`, `menu.cpp`, `twin_stick.cpp` | source of time-of-day numbers for 3D (`Hour`, `AmbientLevel`, `DaylightAt`, `Lighting*` in `day_night3d.cpp`), `LampPixel`, CHASE CAMERA option, crosshair/movement in 3D |
| compatibility layer | `main.cpp`, `dinput.cpp`, `pad.cpp`, `port_platform.hpp`, `window.cpp` | Windows crash filter (`crash_report.cpp`), heap-allocated device list + control swap, `REG2_3D_HIDDEN` |

Game logic is not touched: the bake **reads** blocks (`RenderBlockAt` with capture enabled, drawing nothing), and
the game still draws its own frames in its own projection. The 3D view replaces the image only in TPP.

The gameplay pause menu replaces the old panel with a full-screen layout and six tabs in a 3×2 grid packed to
their labels (`MeasureTabs`, the block centred on the 640-wide canvas, bottom rows y 392/414): `LOAD`, `BRIEF`, `MAP`,
`STATS`, `OPTIONS`, and `GAME`. The pages use the main menu's own fonts (`gFrontendNormalFont`, selected
`gFrontendSelectedFont` — its red art, no palette remap) drawn at `kMenuFontScale` 16/21 so the rows, line steps and
column widths stay where they were; the header and tabs have no surrounding frames or decorative rules. The small GTA2 logo sits in the header's top-right corner (canvas x 546..630,
y 19..41, right edge on the hints' 630): its art is the game's own, cut from the frontend background
`data/frontend/LevelComplete.tga` (the same region `menu.cpp` keys the frontend logo pad on), its black keyed out; drawn
through `port_DrawPicture` slot 7, loaded once and skipped when the file is missing. The full-screen pages draw the
embedded backdrop art (`port/resources/pause_backdrop.png`, 851×400) filling the screen, centred and aspect-preserving
(`DrawBackdrop`, `port_DrawPicture` slot 8, the overflow cropped), at 19 % brightness (`kBackdropShade` 0x30) so the
art is barely visible and the text stays clear; the picture scales with the resolution. The pause has two focus levels: the **tab bar** takes all four arrows over
the grid (left/right move within a row, up/down switch rows, Enter enters the selected tab's page) and Escape resumes
the game; inside a **page** up/down picks its rows, left/right changes a setting's value (or the
saves' city), Enter selects, and Escape goes back one level (a subpage to its tab's page, that page to the tab bar). All
pages are centred on the 640-wide canvas: a list centres each row, an options/saves/controls page centres its columns
as one block with the group titles' rules ending at the block's right edge, and every page is centred vertically
between the header (y 66) and the tab grid (y 376). A bottom-right legend follows the focus and the last input device,
showing keyboard keys, controller glyphs, or touch controls: the tab bar has the four arrows in one row before a
single `TABS` label (then Enter/Open, Escape/Resume), the map its own
controls (`WASD` move, `Q`/`E` zoom, Enter waypoint, Space centre, `L` legend, Escape tabs; pad sticks/A/X/Y/B), and a
page its item/change/select/back keys; the up/down and left/right directions use key or d-pad arrow pictures (the
prompt atlas has cells for all four arms, the up/down ones turned from the left one; `Hint::mMoreGlyphs` carries the
second pair). The footer legend is drawn at
0.55 of the canvas scale (`DrawPauseHints`: pictures, text and gaps) in horizontal rows in the bottom strip under the
tabs — one row when the hints fit (the tab bar's, the page hints' and the map's six), wrapping upwards otherwise —
right-aligned at canvas x 630 with the bottom line at y 452, below the tab grid (row 2 ink ends at y 436). `BRIEF`,
`MAP`, `STATS` and the
`LOAD` warning show their content directly when their tab is selected — the `LOAD` tab opens the "PROGRESS SINCE YOUR
LAST SAVE WILL BE LOST" page with CONTINUE/CANCEL, with no intermediate `LOAD GAME` row in the pause tabs. The `MAP`
page is part of the pause menu (`pause_menu_gta2.cpp`): the city map fills the page above the controls row, its zoom
in/out/centre metal buttons and a separate `LEGEND` button sit under it (click the button, press `L`, or pad `Y`), and
the map's picture is built at **8 texels a block** (2048×2048, `kTexelsPerBlock` in `minimap_internal.hpp`; 4 on
Android, 2 on the 3DS) — turn 783 halved it from 16 (4096×4096): the two 4096² pictures (the map and its tinted
copy) took 134 MB of RAM, the 2048² ones 34 MB, and the world-map build 517 → 167 ms (it is 16 MB a picture: the MAP
is softest at the closest zoom, 20 blocks across); the picture comes from the **world the 3D view bakes**
(`PortMinimap::BuildWorldMap` in
`minimap_data.cpp`, after `BakeWorld`), i.e. the captured triangles seen straight from above: lids, slopes, diagonal
and partial blocks and the bake's fills (so a quarter-block crane mast is a quarter-block, a cut-out tile's
see-through texels show the face under it), lowest face first; before that bake (or with classic lighting and no
3D view) the picture is the lid map built at level load (`BuildMap`: each column's top lid tile, composited with the
lid under it and shaded by height with a soft diagonal cast shadow) — the HUD minimap's drawn map stays at 4 texels a
block (`kScreenTexelsPerBlock`), and the gang territory edge is a quarter block (`kTurfEdge`); the legend opens while
that button is on as a translucent panel centred over the map (`DrawShadeAlpha`,
0.02/0.03/0.06 at alpha 0.74): two columns of icon and name in the menu font under a `LEGEND` heading, every column
and the text scale measured in that font (`MeasureLegend`) so the longest name and the row count still fit inside the
map area (nothing leaves the frame); the map stays full width behind the panel and a click, drag or wheel over the
panel leaves the map and the waypoint alone (`PortMinimap::SetCityMapPanel`); a light grey
2-unit frame (`kMapFrameColour` 0xC0C0C0, opaque ARGB) surrounds the whole map area (`DrawMapBase`); the map's
navigation hints are the pause menu's bottom-right legend instead of a text column on the map page, and the held
keys/sticks move the map only while the map page has the input (`PortMinimap::SetCityMapKeys`). Mouse and touch (touch taps are synthetic mouse events, the same paths): pointing over the
tab bar moves its highlight while the bar has the input, a click on a tab opens that tab's page with the input in it
and a tab with nothing to show keeps the input on the bar; on a page a row takes the click on its letters (the row
nearest the pointer), a slider takes a click and a drag, the wheel changes a setting, the right button goes back a
level; on the map the pointer drags and the wheel zooms, the zoom/centre and `LEGEND` buttons are clickable and a
click on the map sets the waypoint. The cursor works in the 3D view too: while the pause is open `PollMouse` leaves
SDL's relative mouse mode, so the window's cursor shows and moves over the menu as in the frontend (the mouse look
takes the window back on RESUME, with the switch's own warp discarded). After quitting, `port_MouseEndFrame`
(`port/compat/src/mouse.cpp`) leaves relative mode whenever a menu owns the mouse or the game is not running, so the
results screen and the main menu keep a working cursor even though the 3D frame hook (`PresentTpp`/`PollMouse`) no
longer runs there (turn 420); so does `V` back to the top-down view. The 640×480 layout scales with the viewport and safe area. The menu uses reG2's own
pages and actions, without an overlapping selection-details card. Unavailable content (such as `LOAD` with no saved
games) is shown disabled. Existing options pages, including `SHADERS` and `3D VIEW`, remain intact.

The menus borrow three PS1-style details from `gta2-frontend-fix` (turn 430, [PLAN-GTA2-FRONTEND-FIX.md](PLAN-GTA2-FRONTEND-FIX.md) P2.1): the numeric settings' sliders are a 32-segment level meter (`DrawSlider` in `menu.cpp`, `kSliderSegments`) filled from green through yellow to red up to the value — unselected rows at 55 % brightness, a setting whose requirement is off at 40 %, the empty segments dark grey; a binding waiting for a key gets a moving rainbow scan behind its row and a bright strip along its foot (`DrawCaptureScan`); and the selected row's accent and top rule on the frontend options page breathe between 62 % and 100 % brightness (`PulseColour` in `DrawSelectedRow`, `pause_menu_gta2.cpp`). No icons or bitmaps were taken from the plugin (it has no licence).


### Widescreen main menu and loading screen (turn 516, logo and text at their own shape turn 533)

`Frontend::Render` calls `port_FrontendFrame(!PortWelcome::Shown())` (`port/compat/src/video_port.cpp`) before the
page is drawn: the frontend's frame becomes as wide as the screen's shape at 480 lines (`port_SetFrameWidth(true)`,
the ASPECT RATIO setting applied, never narrower than 640 — 852×480 in a 1706×960 window, 2560×1440 in full screen)
with the 640×480 design in it (`GLRenderer::SetDesignSize`, `mDesignW/mDesignH`). The page fills a 16:9 screen instead
of sitting in 4:3 pillarbox bars, and only its **background art is stretched**: the renderer maps the design over the
whole logical frame for `DrawBackground` (and the loading picture), then the fixed pixels of the frame, its design
centred (`GLRenderer::SetDesignPage(true)`: `uScale` of the logical frame, the centring added to the shader's
`uOffset`, `ApplyState`). `PortFrontend::Page()` (`port/src/frontend_page.cpp`), called right after `DrawBackground`
in `Frontend::Render`, (a) draws the game logo over the stretched art at its **own pixels** — the pad is 147..494 ×
53..144 of the art (`menu.cpp`'s `kGta2Logo*`); the badge's 347×91 pixels are read from the art of the page on the
screen (the screen's 640×480 picture, or its 278- and 362-wide tiles, through `GetTgaIdxsForMenuScreen` and the game's
`tgaArray` names) and drawn with a stadium mask (ends of radius 45.5, mask out by 48), so the 1.33×-wider stretched
copy of it is covered by the badge at its own size while the rounded corners stay transparent and the stretched
photo shows through them; what the stretched pad has right of the badge is blacked (the black panel lies there),
and a strip on the left of the pad is blacked too on the pages that hide the logo (the settings pages,
`PortOptionsMenu::HidesLogo` → `PortMenu::LogoHidden`, art black there) — the R.I.P. page's own badge comes from
its own art; (b) switches the frame to the page mapping, so the text, the menu rows and the port's panels draw at
their own pixels, the 640-wide layout centred in the frame. The design is cleared by `SetLogicalSize`, which every
`Vid_SetMode` goes through, so the game's own frame, the HUD, the pause menu and the 3D view are untouched. The
pointer is read in the page: `port_MousePos` (`port/compat/src/mouse.cpp`) maps the window through the logical
frame's aspect-fitted rect (`port_FrameScreenSize` is the logical frame, `port_FrameSize` the drawing space) less
the page's centring — the click at window (1001, 570) entered START PLAY IN AREA (hidden run). The style page keeps
its own wide layout (`PortWelcome::Shown()` → design off). A 4:3 screen keeps the 640×480 frame exactly as before
(design = frame: no cover, no shift). The bottom corner icons (the map pin and the Rockstar badge) are part of the
background art and stretch with it. The loading picture (`port_FrontendStretch(true)` around `Compose` in
`loading.cpp`) fills the whole frame, stretched with the frame's shape.

### Loading screen (turn 443, `PLAN-GTA2-FRONTEND-FIX.md` P1.3)

`port/src/loading.{hpp,cpp}`: the PlayStation release's loading pictures drawn with a progress bar, as in
`gta2-frontend-fix`. The pictures are the four 640×480 16-bit TGAs of the original game's PlayStation data,
`data\frontend\Load00.tga` … `Load03.tga` (the plugin's release installs the same four files); **the repository ships
none** — they are read from the game's `data\frontend` folder (with the files absent the code logs
`Loading: no data\frontend\Load00..03.tga ...` once and the original loading page with its "loading" text stays).
One picture is picked per boot (`SDL_GetTicks() / 101 % 4`), the same for the frontend page and for the level boot
that follows; it fills the frame (turn 533): the 640×480 art stretched with the frame's shape, so nothing of it is
cropped — the GTA2 logo in the picture's top stays whole on a widescreen (turn 516's cover scale had cut it) — with a
dark band under the bar and a white-framed bar filled amber → red up to the progress. **No text** (turn 502): the
picture and the bar only,
as the original's page is the picture alone — the `LOADING` label and the percentage that stood above the bar were
drawn in the frontend's fonts on the page and in the level's message font (`gStyleMessageFont`) once `LoadGameFiles`
had swapped the level's 7-font style in (`Begin`'s frame → the 35 % frame), so the same line changed face and size
halfway through the boot.
Hooks: `Frontend::DrawLoading` draws the page inside the frontend's scene (`DrawPage`, false when there is no
picture); `InitializeGame` runs `Begin` (first frame), `Progress` 35 % after `LoadGameFiles`, 68 % after `BootGame`,
78 % before the frame loop, and `Finish` eases the bar to 100 % with a 900 ms hold when the level was started from
the frontend (no hold in a `skip_frontend` run; `REG2_3D_LOADINGHOLD=<ms>` overrides it). Each boot frame is drawn
and flipped like the frontend's own; `TopDownLighting` stays out of them while `PortLoading::Active()` (its level
bake crashed when called from the frame between `BootGame` and the first game frame). `kNumPictures` is 13:
`port_DrawPicture` slots 9..12 belong to the four loading pictures.

`data\GTAudio\m.wav` (the console's main-menu track) is played by the game itself when it is present: the frontend
opens `d.wav` on first entry and `m.wav` on returning from a game, falling back to `d.wav` when it is missing.

### MOUSE AIM with CLASSIC controls (turn 450, `PLAN-GTA2-FRONTEND-FIX.md` P1.1)

The plugin's `MouseControlledHeading` is its own option here: **MOUSE AIM** in OPTIONS → CONTROLS, right under CONTROLS
(registry `port_mouse_aim`, **off by default**). With CONTROLS = **CLASSIC** the player on foot in the 2D top-down view
turns to the mouse pointer and fires toward it, as TWIN STICK's mouse aim does, while his walk stays the original's:
the forward and backward keys walk along his facing and the turn keys still turn him at the original's speed for as
long as they are held (the pointer takes him over again when they are released). The crosshair (CROSSHAIR on) is drawn
at the pointer and the window is grabbed while he aims, as under TWIN STICK.

Where it does nothing: CONTROLS = TWIN STICK (the mouse aims there already; the row is greyed and reads
`NEEDS CLASSIC`), the 3D view (its aim is the camera's), a car (the original's driving and roof gun), a network game or
a replay, and any time a gamepad is the device that gave the last input (`sMouse` from `port_TwinStickInput`).

`port/src/twin_stick.cpp`: `ClassicPed()` is the player the pointer turns (on foot in the 2D view, CLASSIC controls,
MOUSE AIM on, `ControlledPed()` — single player, not a replay, controls not disabled);
`ClassicMouseAim()` runs from `PedControls` whenever the ped is not the TWIN STICK one: it reads the mouse, `Aim()`
takes the aim from the pointer, and the rotation is written straight to `Char::mRotation` — not through `mTurnSpeed`,
which the original's turn keys build their ramp in and a value from the pointer would have slammed that ramp against
its limit. A jump turns as the original's jump turn keys do there (`kJumpTurnAccel`, `kMaxJumpTurn`), a stand at a car
to get in (`GoingToEnterCar`) does not turn. `AimFrom()` falls back to `ClassicPed()` (reticle at the pointer,
`port_TwinStickAims`) and `FreeAim()` includes it, so the machine guns fire along the facing rather than on the
original's lock on a nearby ped, exactly as TWIN STICK does.

### High-resolution font glyphs (turn 471)

The game's text is drawn from the styles' 8-bit bitmap fonts (`fstyle.sty` 14 fonts in the frontend, the level's
`bil/ste/wil.sty` 7 fonts in game): 11-64 px glyphs magnified 2-3x on a 1080p-1440p screen, which used to show as
blocks of texels (in game the text carries the 0x20000 flag, which the port's `gbh_api.cpp` maps to
`FLAG_NO_FILTER`; the frontend's `SmoothSample` only softened the edges of the native glyph). Every font glyph the
game draws now gets a copy built from its own pixels at the scale the draw shows it on screen
(`port/renderer/gbh_api.cpp`):

- **Marking**: `Source/TextureCache.cpp` `PortMarkFontGlyph` calls `port_MarkFontTexture` for the style font glyph
  textures (both the default-palette copies and the `font_remaps_8` remap set; the kanji fonts' placeholders are
  skipped — `KanjiFont` writes their pixels at each use), and `port/src/glyphs.cpp` marks the letters `PortGlyphs`
  builds at run time. The texture keeps a `mFont` flag and the scale each palette variant was built at.
- **Scale**: in `RenderVerts`, a marked glyph's draw magnification is `quadW * PixelScale / texW` (logical quad
  width times the output's pixels per logical pixel — `IRenderer::PixelScale()`, the `GLRenderer`'s
  `TargetHeight / LogicalHeight`), and the glyph is built at `N = clamp(ceil(mag * 1.5), 2, 6)`; `Resolve` builds
  it on the first draw that wants it (and rebuilds when a bigger draw asks for more).
- **Build** (`BuildHdGlyph`): Catmull-Rom cubic on the premultiplied palette colours with each channel clamped to its
  four taps (no ringing at hard edges), the alpha interpolated the same way and its 0.5 contour mapped through a
  smoothstep band (`0.5 / N`, clamped 0.07..0.16) — the font's own outline with an anti-aliased edge. The texture
  is uploaded tight at `w*N x h*N`, so `RenderVerts` maps the glyph's UVs `0..w`/`0..h` at `1/texW`/`1/texH` and
  forces `RS_FILTER_LINEAR` (the high-resolution glyph is sampled with filtering in game and in the frontend's
  smooth magnification path alike).
- **Switch**: `REG2_3D_FONTHD` — unset: automatic (the draw's magnification, off for the PIXELATED texture filter and
  at 1:1 output, and the FONTS option decides — NEW the rebuilt faces, ORIGINAL the game's pixel text, turn 540
  below), `0`: off (original pixels), `1`: original pixels (no marking), `2..6`: a fixed glyph scale.

### Font glyphs drawn from the rebuilt .ttf faces, in the original colours (turn 478)

`tools/fonts/sty_to_ttf.py` reconstructs the styles' fonts as TrueType faces (turn 475). With a face installed the
renderer takes the style glyph's **outline** from that face and its **colours** from the style's own palette-index
art, so the text is the font's and still looks like the original — gradients, dark outline, shadow layer and the
`font_remaps_8` palette remaps included (the fleet names in the mission transcript, the red selected menu item):

- **Installing the faces**: `python3 tools/fonts/sty_to_ttf.py --style <bil|wil|ste|fstyle> --all --install`
  writes `<style>_f<N>.ttf` into `<game folder>/data/fonts/`. Since turn 550 the 27 faces also ship in the repo,
  `assets/fonts/` (copied to `<runtime>/assets/fonts` by the build; `reg2_assets` copies `fonts` like `models` and
  `atlases`). `gtx_0x106C::LoadSty` notes the style file
  (`PortGlyphs::NoteStyleFile`); `port/src/glyphs.cpp` looks for the faces there, in the style file's own folder,
  in `$REG2_3D_FONTDIR`, in `assets/fonts` of the working folder and next to the executable — once per style font,
  at the first glyph marked — and hands the bytes to the renderer (`port_SetFontFace`). No face: the turn 471 build
  from the .sty art is used and the log says so once per style.
- **Marking** (`Source/TextureCache.cpp` `PortMarkFontGlyph`, `PortGlyphs::MarkStyleFontGlyph`): the glyph's code in
  the style font table (`rel_idx - font base + 33`) goes through `PortGlyphs::UnicodeFromGlyphCode` (the inverse of
  `Source/TextTable.cpp`'s extended Western map) to the Unicode character the face knows it by, and
  `port_MarkFontTexture` records the face and the character on the texture. Letters built at run time (Polish,
  Cyrillic, …) have no glyph in the faces and keep the art build.
- **Build** (`RasterGlyphCoverage` + `BuildHdGlyph`): stb_truetype (`port/include/3rdParty/`, static) rasterises the glyph's
  outline over the art cell scaled by `N` — the cell's left edge is the pen's start, its bottom edge the baseline —
  and that coverage replaces the silhouette (`BuildHdGlyph` still interpolates the colour from the palette art).
  At whole-number scales the pixel-square outlines land on the art's grid: verified pixel-identical to the .sty
  masks (`bil_f1` and `bil_f0`, 0 mismatched texels at 2×/3×). A character the face maps to another glyph (the
  upper-case fallback of a font without lower case) has no art in its slot and draws nothing, as the original did.

- **Not on the faces (turn 478 state)**: the letters built at run time (Polish, Cyrillic, Turkish — no glyph in
  any face, they keep the art build) and the Japanese kanji placeholder fonts; and the faces come only from files —
  a machine without `<style folder>/fonts/<style>_f<N>.ttf` gets the turn 471 art build for every glyph (one `[font]`
  log line per style says so). A fresh profile therefore shows the bitmap path until `sty_to_ttf.py --install` is
  run; the plan to build the faces in the engine is in STATUS-3D.md, turn 501.

### Fonts written by the engine, smooth outlines, rasterised at the screen's own scale (turn 520)

Continues the two sections above: the faces no longer need an installed file, their outlines are smooth, and a
glyph's texture is rasterised at the exact screen scale the draw asks for.

- **The engine writes the face** (`port/src/font_face.cpp`, `port/src/glyphs.cpp` `BuildEngineFace`): a TrueType
  writer (cmap 4, glyf/loca long, head, hhea, hmtx, maxp, name, OS/2 v0, post v3; unitsPerEm = the font's cell
  height x 64, ascent = the cell height, space = `GetSpaceCharWidth`, advance = the cell's width) turns the style
  font's slots and the letters `PortGlyphs` builds at run time (their glyph code U+E000 + code point) into a face
  the renderer loads with `port_SetFontFace`. `EnsureFace` still prefers `<style>_f<N>.ttf` found in `data/fonts`,
  `$REG2_3D_FONTDIR`, the style folder, `assets/fonts` or beside the executable (the shipped faces are in
  `assets/fonts`, turn 550); where there is none the engine builds it and the log says
  `[font] <key>: written by the engine (N glyphs, B bytes)`. A run-time letter makes the
  engine write that font's face again with it (a file of the game's slots cannot hold the composed glyphs).
  `REG2_3D_FONTDUMP=<folder>` writes each face out as `<key>.ttf` (fontTools can read it).
- **Smooth outlines** (`tools/fonts/sty_to_ttf.py` `--corners` 0.9, `--simplify` 1.1 since turn 544 — 0.42 / 0.6
  before; the same algorithm in `font_face.cpp`): the ink's pixel boundary is traced exactly (one loop per connected
  region, diagonal contacts merged), simplified with Douglas-Peucker so stair steps become straight lines, and every
  corner is rounded with a quadratic curve (radius 0.9 art px, the corner as control point, capped at 0.45 of the
  shorter edge); `--corners 0` gives the turn 475 pixel squares.
  The tool and the engine produce the same outlines (the frontend frames of both are bit-identical).
- **Real-scale rasterisation** (`port/renderer/gbh_api.cpp`): `TexData::mFontScale` (thousandths) replaces the
  integer scale; `RenderVerts` asks for the draw's magnification `quadW . PixelScale / texW` (3.0 at 2560x1440),
  `Resolve` builds the glyph at `round(w.s) x round(h.s)` with 6 % headroom, `RasterGlyphCoverage` scales from the
  face's own metrics and `BuildHdGlyph` keeps the palette-art colour. The texture is 1:1 with the screen (36x75
  instead of 60x125 for the level font at 3x): no minification blur and a quarter of the texels. `REG2_3D_FONTHD`:
  0 off, 1 native pixels, 2..8 a fixed scale, unset automatic.

### The HUD's digits on the digit strip's face (turn 532)

The digit strips (`user_6` sprite 158, eleven 11x20 cells: row 0 a copy of `0`, rows 1..10 the digits 9..0) are the
game's own counter art: `RollingDigitCounter` registers them (`TextureCache::RegisterDigits`) and hands out the cells
through `TextureCache::GetDigitTexture`. They are now faces as well:

- `PortGlyphs::NoteDigitStrip` (from `RegisterDigits`) records the strip under the face key `digits_<sprite>`;
  `PortGlyphs::MarkDigitTexture` (from `GetDigitTexture`, when the cell changes) marks the texture with that face and
  the cell's digit (`port_MarkFontTexture(texture, face, unicode)`), and any other slice — a rolling digit, the
  classic clock's colon dot — is unmarked again (`port_UnmarkFontTexture`); `BuildDigitFace` writes the ten glyphs with
  `port/src/font_face.cpp`.
- So the classic HUD's clock, cash and player stats, and the SA HUD's clock (its own four cells), cash (eight cells)
  and the lives / multiplier counters all draw from the vector face at the screen's scale, in their palettes: the
  classic HUD keeps the strip's own gold, the SA HUD its white clock and green cash (two palettes the port registers,
  `RecolourPaletteId` ids 16000+, the sprite's colours through the old white / green recolour) and the SA ammo count
  is font text (`font_remaps_8` remap 6, as the classic HUD's `DrawAmmo`).
- **Not on the font path**: the Japanese kanji placeholder fonts. The SA HUD's RGBA digit atlas is gone (turn 532 in
  STATUS-3D.md).

### FONTS in the menu: the rebuilt faces or the original pixel text (turn 540)

**FONTS** on the DISPLAY page, HUD group (after HUD STYLE, since turn 542; registry `port_font_style`): **NEW** (default)
draws every text from the game's fonts rebuilt as smooth outline faces — dialog transcript and pager texts, the HUD
and its digits, the menus and the frontend — and **ORIGINAL** draws the game's own pixel text. `PortSettings::FontFaces()`
(`port/src/settings.cpp`, `kFontStyle`) is read by the renderer every draw (`FontHdMode()` in
`port/renderer/gbh_api.cpp`): ORIGINAL hands `wantHd = kFontOff` to `Resolve`, which drops a built high-resolution
glyph (`mFontScale` back to 1000) and uploads the game's own art in the slot layout again, in both directions, without
a reload. `REG2_3D_FONTHD` still overrides the option for automated runs (`0`/`1` original pixels, `2..8` a fixed
scale, unset the option). The option is not one of PRESET's values. Texts `r2_501`..`r2_503`.

## Where the geometry comes from (and why hand-built meshes did not work)

`MapRenderer` computes, for every visible block and every wall, a triangle whose corners have **world
coordinates** (`gTileVerts[4..7]`), and the UVs are already rotated by `TransformTriangleUVs`. That is exactly the
3D mesh data.

An earlier version derived the geometry itself ("lid + 4 walls per level") and took `mTileTextures[idx]`
directly, without `Gtx::GetTile()`. The result looked the way it looked: **wrong tiles** (no district style
remap) and **wrong shapes** (missing partial blocks, diagonals, slopes). Now the geometry and UVs come from the
game, so there is nothing to reconstruct.

Modules of the new pipeline:

| file | role |
| --- | --- |
| `port/3D/pass3d.{hpp,cpp}` | camera, sun, off-screen target with depth and composition into the game frame (`uFlipY = -1`) |
| `port/3D/world3d.{hpp,cpp}` | captured triangles → per-tile batches + tile textures from the level palette |
| `port/3D/models3d_draw.{hpp,cpp}` | models (cars, peds) from `addons/models` in the same camera |
| `port/3D/frame3d.{hpp,cpp}` | behind-the-back camera, sun from the clock, selftest harness, hooks |
| `port/3D/world3d_bake.cpp` | a pass over all blocks and levels (`world3d_bake.cpp` is the only file that may combine `MapRenderer` headers with renderer headers) |

**A level change (turn 545).** `InitializeGame` calls `PortFrame3D::ResetLevel()` (`frame3d.cpp`) before a new
level loads: `PortWorld3D::Reset()` drops the previous bake's VBO, tile textures and ocean and clears the captured
mesh, `sWorldBaked`/`sWorldFailed` clear so `BakeWorld()` captures the new map, the lamp-shadow tiles, the top-down
sun shadow and (through the world generation) the near sun shadow redraw, and `PortModels3DDraw::ResetLevel()`
forgets the sprite textures keyed by the old level's `STexture` objects. Without it the 3D view kept the first
level's world (geometry, tiles, solid-cell collision) for the whole process after selecting another level, RETRY or
a loaded save.

### Weather (new)

`pass3d` has a weather state layered on top of the level clock: sun and ambient multipliers, fog density and two
sky colours (zenith and horizon). The sky is a **gradient**, not a flat colour, so the fog has something to
converge to. Presets:

| preset | sun | fog | cloud cover | rain | storm | sky |
| --- | --- | --- | --- | --- | --- | --- |
| `clear` | 1.00 | 0.0024 | 0.22 | 0 | 0 | blue |
| `overcast` | 0.45 | 0.0060 | 0.85 | 0 | 0 | grey |
| `fog` | 0.30 | 0.0200 | 0.60 | 0 | 0 | milky, bright horizon |
| `rain` | 0.20 | 0.0100 | 1.00 | 0.65 | 0 | leaden, dark zenith |
| `storm` | 0.12 | 0.0140 | 1.00 | 1.00 | 1.00 | dark blue-grey, lightning |

Transitions are interpolated (≈2.5 s; cloud cover, rain and storm blend with the rest — since turn 477 the cloud
cover follows the preset, before it kept the clear value); `auto` changes the preset every 3 minutes through all
five. **Rain and lightning (turn 477):** the `rain`/`storm` presets give `mRain` (3D streak billboards — effect slot
8, a thin tapered line — in a box around the view, the count following the intensity, plus the rain loop's volume)
and `mStorm` (a lightning strike every 4–12 s: a flash of 0.45–1 s with a fast attack, a decay and a second return
stroke that lights the sky, the cloud deck and the street, a jagged bolt on the dome for the first 0.26 s — a
seeded polyline at a random azimuth, `LightningBolt` in `sky.frag.glsl` — and a thunder clap after a distance
delay). Both views show the flash (`EffectiveSun` adds a cool ambient; the top-down view, whose tile shader does not
take the weather's sun, gets a cool veil over the frame) and the rain (the 3D billboards; the 2D view draws slanted
streaks over the frame). The weather owns its **sounds** from `assets/audio/` (CC0, see `assets/audio/CREDITS.txt`):
`rain_loop.wav` loops at a volume that follows the rain, `thunder_1..3.wav` are one-shot claps; the mixer owns the
voices across the driver's close/reopen (3D SOUND). The Vulkan top-down frame does not draw the 2D weather overlay
(same as the fog wisps), so rain streaks and the lightning veil show in the GL top-down view; the Vulkan 3D view
has them (the sky shader is shared). Wet roads and splashes on the street came in turn 552 (the paragraph below); still open: lightning shadows.

**Unified continuous simulation (turn 505, run and verified in turn 515).** `port/src/weather.cpp` now runs the whole weather
as one simulation instead of the old separate fog / rain / preset switches: a single state vector `WeatherVec`
(sun, ambient, 3D haze, 2D fog-wisp density, cloud cover, rain, storm, sky zenith and horizon) that moves through
a graph of eight stages — `clear`, `partly cloudy`, `overcast`, `drizzle`, `light rain`, `rain`, `storm`, `fog` —
giving one consistent picture at every moment (no sun shining through rain, rain only after the sky has clouded
over, thunder only in a storm). `PickNext` only walks to neighbours, weighted by the clock (fog at night and dawn,
storms in the afternoon and evening); `BeginChange` blends the whole vector with a smoothstep over 18–110 s (never
under 20 s, longer the more changes at once) and every stage then holds 35–300 s (`kStages`, `StageVec`: the fog
stage draws its own thickness 0.9–2.6 per visit, the rain stages their own rain intensity — see "Drizzle to
storm" below). With the WEATHER setting off the sky simply fades back to clear over
~16–80 s and no stage is chosen. The shared world fog also breathes slowly (`Current`: cloud cover ±0.04 and the
fog wisps ±16 % around the blended value).
The simulation hands the 3D pass its state directly: `PortPass3D::SetWeatherState` (`pass3d.cpp`) makes
`UpdateWeather` take the external state as-is (no preset blending and no 3-minute auto cycle) and
`PortWeather::PushPass3D` calls it from both `DrawTopDown` and `Add3D`; `REG2_3D_WEATHER=<preset>` still overrides
the pass, and `EffectiveVec` then reads the pass's state back so the 2D wisps, rain and flash follow it too.
`REG2_3D_FOG` and `REG2_3D_WET` override the vector for measurements (a fixed fog density or rain/storm stage, the
rest of the vector pulled along). In the sky shader a closed deck now hides the sun disc entirely
(`sunClear *= 1 − 0.95·smoothstep(0.50, 0.80, uClouds)`), on top of the cloud directly at the sun's spot.
**One switch (turn 515).** The WEATHER group of the WORLD page holds a single **WEATHER** row, ON/OFF
(`port_weather`, default OFF): on runs the whole simulation (sun, clouds, rain, thunderstorms and fog are chosen,
blended and timed by `weather.cpp` itself), off fades the sky back to clear over ~16-80 s and nothing new is chosen.
The old **WEATHER MODE** and **FOG STRENGTH** rows are gone (`kWeatherMode` / `kFogStrength` in `settings.hpp`,
their names, arrays, branches, `WeatherMode()` / `FogStrength()` and the texts `r2_374`..`r2_388` in `settings.cpp`);
the help line is "THE WEATHER RUNS BY ITSELF: SUN, CLOUDS, RAIN, THUNDERSTORMS AND FOG CHANGE SMOOTHLY THROUGH THE
DAY" (`r2_382`, with FR/DE/IT/ES), and the old registry keys `port_weather_mode` / `port_fog_strength` are ignored.
Run in hidden games (`REG2_3D_WEATHERDBG=1`, GTA2_SPEED=6, OpenGL and Vulkan): only legal neighbour transitions
with blends 35-84 s and holds inside their ranges — e.g. clear -> fog (blend 68 s, holds 219 s) -> clear (59/177) ->
partly cloudy (42/206) -> clear (35/230) -> partly cloudy (40/144) -> clear (36/123) -> partly cloudy (44/105) ->
overcast (53/168) -> light rain (48/72) -> storm (74/61) -> rain (74/143) -> storm (84/54) -> rain (73/97) ->
storm (84/55) -> rain (83/70) -> storm (76/96) ...; an 8x run went partly cloudy -> fog -> overcast -> light rain ->
overcast -> light rain -> overcast -> light rain -> storm -> rain; every storm logged `lightning: peak .. dur .. seed`
and `thunder thunder_N.wav strength ..` lines. `REG2_3D_WEATHER=clear|storm` still overrides the pass (blue sky with
the sun disc / dark storm sky with the bolt), `REG2_3D_WET=storm` and `REG2_3D_FOG=2` still override the vector, and
with WEATHER OFF (`port_weather = 0`) the run logs `off: starts clear` and stays clear.

**Wet streets, splashes and a wet spell that dries out (turn 552).**
- **Wet streets** (`pass3d.cpp`, `core.glsl`, `world_frame.glsl`, `world_frag_main.glsl`): `sWet` (0..1) soaks in
  quickly (τ 8 s, target `min(1, rain × 1.4)`) and dries slowly (τ 70 s), so a street glistens through a shower and
  keeps its sheen for a minute after. It is `uWet` in the world shader (a plain GL uniform in `core.glsl`, row 20 w
  of the Vulkan `WorldFrame`, `pRows[20][3]`), read by `world_frag_main.glsl` in the modern lighting mode only and
  not on water tiles: the art darkens (up-facing 0.62, walls 0.80), the specular map strengthens (×2.3 + 0.05) and an
  up-facing surface takes a film of standing water — a puddle mask from a slow world-space sine pattern
  (0.43/0.37/0.29/0.11 cycles a cell) reflecting the sky at grazing angles (`0.04 + 0.96·(1 − n·v)⁴` of
  `uSkyColour` × 0.75) plus a flat 0.035 sheen. `WeatherWet()` returns the value. Measured TPP at hour 12, clear sky
  (wet right after a `REG2_3D_WET=storm` override vs the dry street 100 s later): roadside paving −21 %, the road
  −12 % (the sky sheen gives part of it back), a wall −8 %.
- **Rain splashes** (`models3d_draw.cpp` slot 9, `weather.cpp`): effect slot 9 is a ripple ring (a soft thin annulus
  with a fainter inner ripple; `kEffectSlots` 10). In `AdvanceRain` a drop that reaches the ground spawns a splash
  22 % of the time (at most 120, life 0.26–0.40 s, size 0.34–0.60 cells, spreading to 2× while its alpha falls as
  (1 − u)²; additive, flat on the street; the last ones fade out after the rain stops). `DrawTopDownRain` (the 2D
  overlay) draws the same with 26 hash-placed rings on the atlas's ripple cell (`kRippleCell` 13).
- **Wind** (`Wind()` in `weather.cpp`): a slow breeze — direction ±0.42 rad, strength ×0.52..1.48 from the weather
  clock — shared by the drops' drift and their screen slant, so the streaks lean the way the drops travel.
- **A wet spell ends**: `sWetClock` counts the seconds the blended state has `mRain > 0.15`; `WetFatigue()` =
  `clamp((sWetClock − 90) / 150, 0, 1)` tilts `PickNext`: light rain → overcast 0.32 + 0.30·tired, → rain
  0.50·(1 − 0.45·tired), → storm 0.18·storm·(1 − 0.60·tired); rain → overcast 0.28 + 0.50·tired, → storm
  0.42·storm·(1 − 0.85·tired), → light rain 0.28. So the afternoon rain/storm ping-pong of turn 515 now ends: a
  speed-8 hidden run went overcast → light rain → rain → light rain → overcast → partly cloudy → clear, and later
  storm → overcast (77 s) and storm → rain → overcast (61 s).
- **The classic top-down view's weather** (`frame3d.{hpp,cpp}`, `weather.cpp`): since turn 486 the 2D view is drawn by
  the 3D pipeline (`sTopDown3D`) — the 2D overlay of `MapRenderer::Draw` (`DrawTopDown`: veil, wisps, streaks,
  rings, flash) landed in the gbh 2D layer under the 3D picture, and `PortWeather::Add3D` returned early on
  `!TppActive()` — no streaks, splashes or wisps in the top-down view. New `PortFrame3D::TopDown3D()` (returns
  `sTopDown3D`): `Add3D` now runs for it and `DrawTopDown` returns for it (the 2D overlay is only for the classic 2D
  frame, `REG2_3D_TD2D`). `MakeAtlas` also no longer fails when a style carries no cloud frames (it returned false
  and nothing 2D drew in `bil`): a missing frame cell gets a soft procedural puff (`sAtlasProcedural`), so the fog
  wisps and the 2D rain draw in every style. Verified: `view 2d` with `REG2_3D_WET=storm` shows rain streaks and ring
  splashes on the street, `REG2_3D_FOG=2` brings the fog wisps back.

**Drizzle to storm, small splash rings (turn 580).**
- **A drizzle stage** (`weather.cpp`): `kDrizzle` sits between `overcast` and `light rain` — a grey, low-contrast sky
  (sun 0.36, ambient 0.76, cloud 0.93), light haze (0.0066), a fine rain (`kStages`: 0.15, drawn 0.09–0.22 per
  visit) that barely wets the street, no thunder. `PickNext`: overcast → drizzle 0.30 / light rain 0.30 / partly
  cloudy 0.28 / fog 0.26·fog; drizzle → overcast 0.46 + 0.30·tired, light rain 0.42·(1 − 0.55·tired), fog
  0.10·fog; light rain → drizzle 0.22 (plus overcast, rain, storm as before). `REG2_3D_WET=drizzle` and
  `REG2_3D_WET=light` show the two stages for a still.
- **Rain intensity is drawn per visit** (`StageVec`): drizzle 0.09–0.22, light rain 0.24–0.44, rain 0.56–0.84,
  storm 0.86–1.00 (its `mStorm` 0.80–1.00 scales how often it strikes), so wet visits run the whole scale from a
  thin mizzle to a full squall; a heavier draw darkens the sun a little (×1 − 0.22 of the range), raises the cloud
  cover (+0.05) and in the storm lowers the sun to 0.08. `Current` also lets the rain itself breathe ±10 %
  (`sin(t·0.041 + 1.1)`), so a stage's rain comes in waves. `WetFatigue` now counts from `mRain > 0.05`, so a long
  drizzle also counts as a wet spell.
- **The rain follows the intensity** (`AdvanceRain`, `DrawTopDownRain`, `Wind`): drop count `280·rain^0.62` (86
  drops in a drizzle, 146 in light rain, 228 in rain, 280 in a storm) and the same curve for the 2D overlay's 150
  quads and 26 rings; each drop is spawned with speed 13 + 9·rain + 8·rnd, length (0.62 + 0.72·rain)·(0.7 + 0.6·rnd)
  cells and width (0.040 + 0.045·rain)·(0.8 + 0.5·rnd), its streak alpha ×(0.52 + 0.48·rain); the wind strength is
  ×(0.30 + 1.00·rain), so a drizzle falls nearly straight down and a storm drives across the street; the rain loop's
  volume is `rain^0.9 × 112` (6..118) times the SOUND EFFECTS setting, half of that in the pause, a hiss for a drizzle
  and a roar for a storm; the splashes' chance is 0.06 + 0.26·rain.
- **Smaller splash rings**: the 3D ripple (effect slot 9) went from 0.34–0.60 cells (spreading to 2×) to
  0.12–0.21 cells × (0.75 + 0.35·rain) and spreads only to 1.6× (`0.50 + 1.10·u`), i.e. a ring about a third of the
  old size (0.14–0.24 cells across at storm, a pinprick in a drizzle), with a shorter life (0.22–0.34 s); the 2D
  overlay's rings shrank from 6–19 px half-size (at 1080p) to 2.4–6.6 px × (0.70 + 0.40·rain), i.e. also about 3×
  smaller, and its streaks shortened to `(14 + 50·rain)` × (0.6 + 0.6·rnd) px with a thinner pen.
- **Verified** (`REG2_3D_WEATHERDBG=1`, hidden): a speed-8 run went fog → overcast → **drizzle** (blend 36 s, holds
  77 s) → light rain (65 s) → overcast → light rain → overcast → light rain → storm → rain → overcast — every
  transition a neighbour, the drizzle right between cloud and light rain. Stills with `REG2_3D_WET=drizzle|light|
  rain|storm` in the 3D top-down and third-person views: the grey drizzly sky with a few fine streaks and one
  small ring, light rain a few more, rain many, the storm dark with long wind-slanted streaks and the small rings
  on the wet street.

**Top-down rain falls from the camera onto the street (turn 583).** In the top-down view the camera looks straight down,
and a camera-facing effect billboard lies in the camera's own right/up axes — which there are the screen's axes: every
streak stood upright in the screen plane and moved across it, reading as a dash sliding over the picture rather than
rain falling onto the road.
- **The streak as the real drop projects** (`DrawDropFromAbove` in `weather.cpp`): a quad on the street plane between
  the points where the eye's rays through the drop's two ends meet the street — `G = eye.xy + k·(P.xy − eye.xy)` with
  `k = h / (h − z')`, h the eye's height over the street (7 cells in the top-down frame: eye z 9, street z 2). The
  quad is flat (`AddEffect(8, …, flat = true, noDepth = true)`), its long axis along the projected drop velocity (wind
  included), so a slanted drop draws a slanted streak; its width is `mWidth·k` (capped at 0.40 cells) and the drop
  fades as it passes right under the eye (`clamp((eyeZ − z − 0.45)/2.2)`), where the projection would stretch the
  streak across the whole picture. A drop therefore appears at the picture's edge near the camera (long, far out) and
  slides along its own line inward to the spot it lands on, shrinking — the splash ring is at its inner end.
- **The rain volume follows the lens** (`RainVolume`, `AdvanceRain`): in the top-down view the drops live in the
  street rectangle the lens sees — half-height `h·tanHalfFov·1.10` (3.25 cells at h 7 and tanHalfFov 0.4225), times
  the aspect across (5.8 cells at 16:9) — around the eye, and start just under it (`h − 0.6` = 6.4 cells): a drop
  above the eye is behind the camera. Before, the ±11-cell box of the 3D view was used with drops up to 11 cells
  high, so most of them never entered the top-down picture. The 3D view keeps its ±11 box around the point ahead of
  the camera and `kDropTop` 11; `Add3D` now takes the camera's lens (`tanHalfFov`, `aspect`) from `PresentTpp`
  (`frame3d.cpp`), and `mFromAbove` is `pFwd[2] < −0.95` (the top-down view and the audit camera alike; during the
  swoop the billboards return once the camera tilts up).
- **The classic 2D frame too** (`DrawTopDownRain`, `REG2_3D_TD2D`): the game's own straight-down projection in screen
  pixels — a hash-placed landing point on the screen, the drop's height z' from its fall phase (0.34–0.54 s), the
  projected position scaled from the screen centre by `h/(h − z')` with `h = mCurPos.mZ + 6` (the game's eye
  `mCurPos.mZ + 8` over the street at z = 2), the streak between the head and the tail projected so, the width ×k
  and the same near-eye fade. Previously the streaks slid down the screen unturned.
- **Verified** (hidden runs, `REG2_3D_WET=storm|rain|light|drizzle`, GL and `REG2_3D_VULKAN=1`, and `REG2_3D_TD2D=1`
  for the classic overlay): the streaks' long axis runs along the radius from the screen centre (a crop of the
  top-right quadrant shows them parallel to the radial line), a drizzle has a few fine short ones, a storm many long
  ones, and the splash rings sit at their inner ends; the third-person view is unchanged (vertical falling streaks).

#### Sky (skybox) — turn 241

`kSkyFS` in `pass3d.cpp`: horizon→zenith gradient (`uHorizon`/`uTop` from weather × clock), a low glow on the
horizon toward the sun/moon, the sun's disc by day and the moon's by night (a clean disc + tight halo + wide glow
— brightness is controlled by `uDay`, because the night tint `uSunColour` is ≈ 1), stars after dusk (hash on sky
direction, twinkling, covered by the cloud march through transmittance) and volumetric clouds lit according to
`uDay`: by day `mix(uHorizon, 1, 0.35)·1.12 + uSunColour·0.06` (white in `clear`, grey in `rain`/`overcast`), at
night dimmed `mix(nightLit, dayLit, day)` with a barely visible moonlit edge. Previously `day` was computed from
the luminance of `uSunColour` (the tint itself) and was ≈ 1 all night long, and the clouds glowed white over the
dark city. `uDay = 1 − Night()` (set by `SetNight` in `UpdateLighting`).

**Dynamic clouds and lightning (turn 477).** The cloud field (`CloudDensity` in `sky.frag.glsl`, `SceneCloudDensity`
in `core.glsl` — the same formula, so the shadow on a roof lies under its cloud) drifts faster (`wind = time *
(0.85, 0.28)`) and its warp turns with time and with the field itself (`sin(time·0.11 + q.y·1.7)`, `cos(time·0.09 +
q.x·1.6)`), so masses change shape as they cross the sky. A cloud in front of the sun is sampled at the sun's spot
on the cloud deck (`CloudDensity` at `uEye.xy + uSunDir.xy · 120/uSunDir.z`) and dims the disc, halo and glare
(`sunClear = 1 − 0.92·sunCloud`) on top of the cloud march's own transmittance. The flash is `uFlash` (0..1) and the
bolt's seed `uBoltSeed` (0 = none): in Vulkan both ride in the sky push block (`k[29]`, `k[30]`; `k[31]` packs the
march steps, octaves, hole view and target height — still 128 bytes), in GL as plain uniforms. The bolt has a hard
core (`smoothstep(0.16, 0.025, dmin)`) and a soft halo, white with a blue cast, drawn after the cloud composite; the
flash lights the cloud deck from inside (`c += vec3(0.52, 0.60, 0.82)·uFlash·(0.16 + 0.26·lit)`) and the dome
(`+ vec3(0.14, 0.17, 0.26)·uFlash`).

**The deck rebuilt (turn 748).** Supersedes the field and march numbers of turn 477. `sky.frag.glsl` and `core.glsl`
(`SceneCloud*` — the same numbers, so a shadow still lies under its cloud): the noise is a sine-free multiply hash
(equal on GL and Vulkan, where the old `sin(dot(p, ...))` hash could round differently) with a quintic fade;
`CloudBaseField` drifts at 2.8/0.92 cells/s with a slow and a fast warp, wind shear per octave (the detail octaves
move faster than the masses) and a rotation per octave. The slab is 120..175 cells above the ground (55 deep);
`CloudSample` adds one detail noise that moves with the height (`kCloudDetailBase` 30 cells) and shapes each column
(soft base, a top that thins with the field). The march (default **16** steps, `SkySteps`, Android still 2 / 2;
5 octaves) jitters with interleaved gradient noise (`SkyJitter`), takes two sun probes per dense sample (7 and 28
cells, `Oct - 2` octaves) for Beer's law plus a wide multiple-scatter lobe, a silver lining scaled by `uDay`, aerial
perspective to the horizon, and a horizon fade over 0.02..0.18. The cumulus palette follows the weather's sky luma
(a storm deck no longer glows white) and the sun-occlusion test reads `CloudBaseDensity`. Above it `CirrusAlpha`
draws a thin 4-octave veil on a 235-cell plane, stretched along a faster wind. The dome gradient is
`mix(uHorizon, uTop, up^0.62)` with a deeper zenith, a horizon haze that goes through `uHorizon` (the fog colour
stays exact at the horizon), a tighter sun lobe, a warm band toward a low sun (`4·day·(1−day)`), a tighter disc and
a ±0.5/255 dither. GL and Vulkan sky (`vksky`) agree in structure (per-channel correlation 0.99 / 0.99 / 0.97 at
the same camera); the full-screen march costs ~2.5 ms more than 2 steps at 2560x1440 (47 fps against 52-55 fps in
the hidden GL run).

**Clock-tinted sky and smoother changes (turn 768).** The weather's palette is tinted by the clock now, not only
scaled by it. `WeatherSky()` (port/3D/pass3d.cpp) reads the clock's own sky `sSun.mSky` (frame3d's `SunForState`
curve: blue-white by day, warm brown at the half-light, navy at night), divides it by its brightness and by the
full-day hue so the tint is exactly 1 at noon, and multiplies the weather's horizon by the whole tint and the zenith
by 30 % of it — a sunset runs from a warm horizon up to a cooler zenith. The tint fades with the weather's cloud
cover (`1 − 0.55·cover`: a closed deck hides the sunset). `EffectiveSun` (the fog's `uSkyColour`, the water's sky
reflection), the GL sky draw and `CurrentSkyParams` (Vulkan) all call `WeatherSky()`, so the dome, the fog and the
water reflection agree. The clock's brightness is measured against its full-day value (0.5433; it was divided by
0.42 and clamped, which held the dome at full brightness through the start of the dusk and then dropped it fast),
so the sky fades evenly from 18:00. `sky.frag.glsl`: at the half-light the horizon turns across the sky — warm on the
sun's side, a cooler violet opposite (`mix(uHorizon·(0.74, 0.78, 1.06), uHorizon, 1 − 0.60·dusk + 0.60·dusk·toward^1.5)`)
— the zenith deepens after dark (`0.45·day + 0.25·dusk + 0.40·(1 − day)²`), the cloud palette turns warm gold toward
the sun and cool violet away from it (`duskLit` on `sunLit`, cooler `shade`), the sun disc and its glow redden
(amber at dusk) and the silver lining is boosted at dusk. **Transitions:** the `REG2_3D_WEATHER` preset blend is a
smoothstep over 3 s — the share blended each frame is the step that takes the curve from its value a frame ago to its
value now, so it is frame-rate independent and lands exactly on the target (was a fixed 12 % a frame); auto mode
restarts the ramp when it changes preset. `UpdateLighting` (frame3d.cpp) eases the sun at a fixed rate per second
(`1 − exp(−dt/0.067)`, a quarter per 60 Hz frame as before, but the same wall-clock time at any frame rate).
`FogLikelihood` / `StormLikelihood` (`port/src/weather.cpp`) are smooth bells of the hour (`HourDistance`, fog peaked
at 02:00, storm at 18:00) instead of steps at 8:00 / 17:00 / 21:00 / 04:30. Measured (hidden run, 2560x1440, GL):
clear→overcast at noon eases with frame steps peaking at ~10/255 per 0.4 s and settling in ~4 s (was a jolt in the
first second); the clear palette at noon is unchanged (tint 1, dayness 1); the GL vs Vulkan dusk sky (`vksky` vs the
NOPOST shot) matches at gain 0.998, correlation 0.988 / 0.990 / 0.987.

### Sprite layer → models (NPCs, cars, player)

**TPP = 3D models, top-down = the game.** When there are no models, the 3D view **still works**, but draws
billboards from the game's sprites instead of models (nothing disappears, no 2D shadow leaks out). Sprites in
the 3D pipeline can also be forced even with models present: `REG2_3D_SPRITES=1` (or `REG2_3D_TOPDOWN3D=1`).

`addons` and the runtime `assets` directory are **searched recursively** (up to 3 levels) from: `REG2_3D_ADDONS`, `.`,
the game directory, the `.exe` directory, `..` and `../..`, in that order: the directories above may hold another copy
of the game with older models. The first hit wins and is logged: `addons found from <root>`,
`models: N from <directory>; sprite stand-ins no/yes`, plus `reG2-3D build <date> <time>` — the last tells you,
**which** binary is running.

Tiles: the game draws some tiles with a **cut-out** (street lamps, fences, scaffolds — pixels with index 0 are a
hole). The bake records that fact from the drawing flags (`FLAG_BLEND_ALPHA/FLAG_COLOUR_KEY/FLAG_BLEND_ADD`),
batches are split into "opaque" and "cut-out", and the shader tests alpha only for the latter — previously such
tiles came out **black**.

In TPP the game draws **no** world sprite at all: `Sprite::Draw` returns on its first line, and the model gets
its position, angle and identifier from the same call that would have drawn the sprite. Thanks to this:

- game logic is **shared** between both views (positions, movement, animations, collisions are computed by the
  game — nothing is duplicated); only the drawing method differs,
- the sprite shadow (`pgbh_DrawQuad(8576, …)` with `diff = 0xA0000000`) is not produced, so there are no black
  blotches that used to remain on the 3D frame (blended quads went to the queue and were flushed **after**
  composition, as the only remnant of the 2D layer),
- **objects, pickups and decorations** (street lamps, street lights, crates) are drawn as a **billboard from the
  game's sprite** — they stand upright, facing the camera, and the art is always upright-correct (turn 164: the
  quad's vertex has `v=0`, because sprites are stored top-of-page first). The object's angle (`mRotation`) is a
  rotation in the **map plane** — just like in the original `Sprite::Draw` (`UpdateRotatedBoundingBox`,
  `RotateByAngle`, y grows southward), so the billboard rotates the art only when the camera looks almost straight
  down (3D top-down / audit, `-uFwd.z` ≥ 0.95); in a side view the art stands upright. Previously the angle was
  rolled into the screen plane, which at 90° on the map gave an image rotated 180° relative to the original (and
  mirrored vertically — missing `v` rotation), and the phone looked knocked over. Ground decals (`mFlat`) and
  shadow cards in the depth pass compute the rotation in the map plane just like the original (`x' = x·cos a −
  y·sin a`, `y' = −x·sin a − y·cos a` in world coordinates);
- **the phone booth** (all states and gang phone colours, objects 163–191) is now the 3D model `obj_0.glb`
  instead of a billboard (turn 164);
- **traffic lights** (turn 240; pole removed and lenses enlarged in turn 247): `traffic_light_hull_170` →
  `obj_170.glb` (the housing with its three lenses — no post: the signal hangs on the gantry) and
  `traffic_light_lighting_255` → `obj_255.glb` (the lit lens, colour from sprite 549/550/551, placed by offset
  0/1/2 = red/green/amber); `light_165` is a light object (invisible), not a signal;
- **the car crusher and the stair roadblock** (turn 268): `crusher_piston_142` → `obj_142.glb` (the press: two
  guide rails, the ram face and the yellow hazard chevron the sprite paints), `crusher_piston_base_150` →
  `obj_150.glb` (the arched housing with its warning-bar plate and a foot at each side), `roadblock_21` →
  `obj_21.glb` (the red/white striped bar on two legs). Top-down art only, one fixed shape each, so the sprite is
  replaced outright rather than stood up as a billboard;
- **the concrete wall block by the stairs** (turn 271): `bollard_2` → `obj_2.glb`, a low concrete barrier (0.56 ×
  0.19 × 0.30 cells): light top course, grey face, dark base course, exactly the three bands its 36 × 12 px sprite
  paints;
- **trees from the map** (turn 172): GTA2 builds a tree from block volumes — 2×2 cells of flat "caps" with
  cut-out branch art (e.g. `bil` tiles 219/220, `wil` 856/849) and sloped crown blocks above them.
  The bake recognises those blocks (`tileIsFoliage` from the pixels alone: dark olive green, less than half of
  opaque pixels), **discards all their geometry** (`TruncateCapture`) and places one `tree_0` model in its place
  per 2×2 cells — at the crown height (max block level), with the base on the highest surface below. Tree models
  enter the shadow passes (including the top-down shadow map in `TopDownLit`) and do not fade out via `FadeAt`
  (it is scenery, not a character sprite). The 2D top-down view stays untouched;
- **range of the static props** (turn 419): every modelled static prop — traffic lights (170 + 255), the gang
  phones, the shrubs, the crusher pistons/housings (142/150), the roadblock, the bollard — is drawn straight from
  the live `gObject_2C_Pool` every frame (`AddStaticObjectModels` in `frame3d.cpp`), not only while the game's own
  sprite grid draws its sprite: `HideSprite` is only called for sprites inside the game's view box (12 × 7 cells at
  the spawn zoom), so these models used to pop in and out down the street while the trees and the crane stood to the
  far plane. The pool carries their live state (phone state and ringing glow, traffic lamp colour and lens, a hit
  shrub's `moving_bush_123`, a destroyed prop gone) and the model pass culls them by the view frustum and far plane.
  Cars and pedestrians are unchanged: they are drawn only while the game holds them in memory and hands them to the
  sprite hook. `REG2_3D_STATICDBG=1` prints the pool prop counts and the game's sprite view box;
- **smooth spawn/despawn fade for cars and bodies** (turn 556): a car or a body model dissolves in when the game
  starts handing its sprite to the 3D pass and fades out as a ghost at its last pose when the game stops handing it in
  (the game dropped it from memory or its sprite left the sprite grid's view box). `SetLastFadeKey` tags each car/ped
  instance with its `Sprite*` in `HideSprite`, `UpdateModelFades(dt)` runs once a frame in `PresentTpp` after the
  static props, and `uFade` is `nearFade × mFade × mSmoothFade` (smoothstep over `REG2_3D_MODELFADE` seconds, default
  0.35; 0 turns it off). The records keep the last full `Instance` so the ghost is drawn in every pass (colour,
  shadow, reflection); `ShadowCasterHash` includes both fades so the near/lamp shadow maps keep up. The player's own
  body is never tagged (a warp keeps him solid), and the top-down 3D view / the view swoop call `ResetModelFades` so
  the sprites there never get model ghosts; the models of the first frame after a reset count as already there, as the
  swoop has faded them in. `REG2_3D_MODELFADEBG=1` logs each in/out with the sprite key;
- a vehicle or character **without** a model also gets a billboard instead of a hole.
- A model that fades, for whatever reason, is drawn after the solid ones and twice: its depth first (`uFade` 0), then
  itself, so that its far side does not show through its near side. `nearFade` takes a body out of the way that the
  camera gets too close to: a person by the distance to it, a vehicle by the distance to the box around it.

Instances accumulate while the game draws a frame, and `PortModels3DDraw::Clear()` is called **after** drawing
the models in `PresentTpp` — the next frame starts with an empty list.

### Peds: size and colours from the sprite

- **scale** = height of the drawn sprite (`mpVisualShape->mHeight`, in cells) / (0.422 · 0.70). The rig has
  0.422 units of height, and the sprite is a character seen **from above at ~45°**, so its height is the height
  multiplied by the cosine of that angle. Dividing by 0.422 alone gave a character ~40% too short (0.25 cells
  instead of ~0.4, i.e. 1.1 m instead of 1.8 m).
- **colours** of six materials (`ped_shirt/pants/skin/hair/shoes/sleeve`) are sampled from **that sprite's
  texture** (`GetSpriteTexture` + palette). Bands are computed relative to the sprite's **silhouette** (the
  bounding outline of opaque pixels), not its rectangle: top = hair, below it the face, middle = torso, sides =
  sleeves, bottom = legs and shoes. Three modes: dominant (clothing), "warmest" (skin — a red shirt must not
  pass for a face), "darkest readable" (hair). Channels are read as **BGRA** (that is how the palette goes to GL).
- each instance has its **own** palette, so several different NPCs can stand on one screen.

### Ped skeletal animation (new)

The rig is in `.glb` files (27 bones since turn 230: Root, Pelvis, Spine, Spine2, Spine3, Chest, Neck, Neck2, Head,
Shoulder/UpperArm/ForeArm/Hand .L/.R, Hip/Thigh/Calf/Foot/Toe .L/.R).
The loader reads `skins[0]` (bone list, `inverseBindMatrices`, node positions/rotations/scales) and, for each
vertex, `JOINTS_0`/`WEIGHTS_0`; the renderer computes the `pose × inverseBind` palette (`uBones`, up to 32 bones),
and the shader blends position and normal with it. The walk cycle is procedural and **speed-dependent** (turn
230): `PedGait` in `frame3d.cpp` computes speed from distance travelled (smoothed), derives from it the stride
length (`swing`, 0 standing … 1 full step), the run share (`run`, smoothstep between a full walk and a run) and
the **phase from distance travelled**: `phase += distance / stride · 2π`, where the stride length grows
with `run` (0.30 → 0.56 → 1.00 cells per cycle; numbers measured in the game: characters walk at 0.47 / 0.94,
run at 1.89 cells/s, `REG2_3D_GAITDBG=1` logs the speed of every drawn character). Thanks to this the foot does
not slide on the road, and a character accelerating passes through intermediate steps instead of jumping from a
walk frame to a run frame. When the game keeps the body in a walk/run cycle while it stands in place (walking
into a wall, turning in place, pushing through a crowd), the distance does not grow and the cycle would have
nothing to tick on — then `PedGait` takes the game's animation state (`Char_Anim_state::Walking_0`/`Running_1`):
the step runs in place, at the same cadence as the sprite frames (walk: 8 frames × 0.1 s, run: 8 × 1/15 s), and
`swing` is 0.45 (walk) / 0.80 (run) — the body does not freeze half a step when the player holds a direction
into a wall (turn 246). **Knees bend only one way** (`max(0, sin)`), elbows have a fixed bend + swing, the torso
and head sway slightly; `run` adds a longer swing, higher knees, lean (pelvis + three spine joints = ~19°) and
bent elbows. The `Hip` bone splits the leg swing (0.7 hip / 0.3 thigh), `Spine3` splits the torso twist and lean,
`Neck2` stabilises the head. Each character has an offset phase, so NPCs do not walk in one rhythm. Pose test:
`REG2_3D_TESTMODEL=<ped> REG2_3D_TESTWALK=<phase>[,<run>]`.

### Flamethrower stream in TPP (turn 171)

Particle_4C in state 31 (flamethrower: `ParticleManager::EmitFlameStreamSegment`) cycles through frames
`mDef112BaseSpriteIdx + 73..88` — in top-down these are tall, narrow flames drawn as screen sprites. In TPP
`HideSprite` recognises them (`IsFlameStreamSprite`) and, instead of a lit billboard (black cards obscuring the
shooter), hands them to `PortModels3DDraw::AddFlame`: **additive, without lighting or fog**, width `0.45·h`,
height `0.62·h` (successive particles lie every ~0.1 cells, so they overlap into one continuous stream). The
flame pass (`uEmissive = 1`, `GL_SRC_ALPHA, GL_ONE`, depth test on, depth write off) draws **after the models**,
so the player occludes the rear part of the stream and the flames do not occlude each other. Positions, frames
and particle count stay with the game — the 3D layer changes only the presentation. Bullets/explosions and
particles of states 3–6, 18–20, 36 have their own paths (unchanged).

Every other sprite that the game draws additively (`Sprite::GetBlendMode() == 2`: a rocket's trail, electric arcs, a
molotov's flames) goes through `AddFlame` as well, in the game's own size and with the game's own alpha. Bullets,
rockets with their trail and electric arcs (`IsShot`) lie flat, turned as the game turns them, 0.30 over the layer
the game draws them on: the height of a gun.

**Weapon, punch, throw, recoil and jump (turn 156).** `JointAnim` now has weapon classes: `1` pistol (one hand),
`2` two-handed weapon (SMG, shotgun, rocket, flamethrower, dual pistols — the left hand supports the front), `3`
thrown (molotov, grenade). Without a weapon the hands go into guard, and `punch` (frame progression
`Char_Anim_state::Punching_4`, 0..7) drives the fist punch; the same `Punching_4` state is played by the game
when throwing, and then the right hand winds up behind the head (`pWind`) and throws out over the shoulder
(`pExt`). Recoil (`recoil`) bends the elbows and pulls the shoulder back: `frame3d` derives it from a jump in
`Weapon::mReloadTimer` (a shot is a sudden rise of the counter), while the flamethrower and shocker jitter as
long as the trigger is held. `attack` is `Ped::mBf21C.bAttacking` (aiming/shooting), and while charging a throw
`Player::GetThrowCharge() > 0` raises the hand. Jump is `Char_Anim_state::Jumping_5` (frames 0..8, `t =
(frame+1)/9`), and a jump over a car is recognised by `mForceTopLayer` or a collision with a car
(`mCollidedEntityType == 1`) — not `mJumpOverTimer`, which also triggers an ordinary jump against a wall.

**Weapons rebuilt (turns 246, 447).** Armed characters had an empty raised hand — now the weapon is a 3D model
attached to the hand bone. `tools/models/blender/build_weapon.py` built four solids in the pedestrian rig's rest pose
in turn 246 (eleven shaped guns since 447, the second paragraph below)
(hand `Hand.R` at `(-0.062, 0, 0.164, 0)`, barrel along `-Y`, `-Z` is the character's front):
`assets/models/weapons/wpn_0.glb` pistol, `wpn_1.glb` long weapon (SMG/shotgun/rocket/flamethrower), `wpn_2.glb`
bottle (molotov), `wpn_3.glb` grenade; materials `wpn_metal` (glossy), `wpn_dark`, `wpn_grip`, `wpn_wood`,
`wpn_bottle`, `wpn_rag`, `wpn_grenade`. The loader tags `wpn_` as `mKind = 6`, `PortModels3D::FindWeapon(variant)`;
`frame3d.cpp` picks the variant from `Ped::mSelectedWeapon->GetWeaponType()`
(pistol/shocker/silence/dual → 0, SMG/shotgun/rocket/flamethrower/bat → 1, molotov → 2, grenade → 3) and passes
it as the new argument `AddPed(..., int weaponModel)`.

**Turn 447: one weapon model per `weapon_type`, drawn from the game's own weapon icons.** The four boxy solids
became eleven guns, `wpn_<type>.glb` for `weapon_type` 0..10 (pistol, machine pistol/smg, rocket launcher,
shocker, molotov, grenade, shotgun, electro baton, flamethrower, silenced smg, dual pistol): `frame3d.cpp` now
passes `weaponModel = type` (a type with no hand shape stays 0) and the loader's `wpn_<N>` rule picks the file, so
nothing else in the pipeline changed. The shapes follow the game's HUD art — the sprites `user_085..user_095` of
the sprite atlas (the icons `DrawAmmo` draws): the SMG's magazine stands in front of the trigger guard and a wire
stock folds over the top, the shotgun has a pump fore-end and a wooden stock, the launcher is a tube with a scope
and two grips, the flamethrower carries two fuel tanks with a hose and a pilot flame, the shocker has a live coil
(`wpn_coil`), the silenced SMG a long can, the baton a ribbed handle and a live collar. Sizes are real
(1 model unit ≈ 4.2 m of a 1.75 m body: the pistol is 0.057 long, the shotgun 0.177, the launcher 0.25) instead
of the old roughly double-size boxes; `build_weapon.py` builds chamfered blocks (`slab`), elliptical tubes
(`tube`), tapered blocks (`wedge`), and every gun wraps the same slab in the fist (`hand_grip`) at
`Hand.R = (-0.062, 0.164, 0)` with the barrel along `-Y`, the gun's top on `-Z`. Materials extended to
`wpn_blued`, `wpn_metal`, `wpn_dark`, `wpn_grip`, `wpn_wood`, `wpn_brass`, `wpn_bottle`, `wpn_rag`, `wpn_flame`,
`wpn_coil`, `wpn_grenade`, `wpn_tank`, `wpn_hose`; the weapon draw loop picks a specular per material name
(brass/coil 0.70, metal/blued 0.55, bottle 0.80, dark 0.26, the rest 0.14) so wood no longer shines like a slide.
The long guns all carry the part the left hand holds at the same place, `SUPPORT = (HX+6 mm, HY−58 mm, HZ+8 mm)`
in `build_weapon.py`, because one solved pair of arm poses holds every one of them. Default output folder fixed
(it wrote to `tools/assets/` because of a stale `tools/blender/` path in the docstring). Drawing (`models3d_draw.cpp`): the shader has `uAttach`
and `uAttachMatrix` — the `uAttach` branch places weapon vertices with the hand bone matrix (`BuildBones` returns
`out[Hand.R]`, i.e. `pose × inverseBind`, rest → pose in model space) instead of skinning, so the weapon sits in
the fist and moves with the arm (carry, aiming, recoil, throw). The same path draws the weapon in shadows and in
the lamp pass; prone pedestrians do not get weapons. Colours from the model materials (no textures,
`uHasTexture = 0`), `wpn_metal` with boosted `uSpecStrength`. Test: `REG2_3D_GIVEWEAPON=<type>` (0 pistol,
1 SMG, 4 molotov, 5 grenade) and TPP screenshots from the side/aim.

**Turn 454: the eleven weapons slimmed to a 700-triangle budget.** `build_weapon.py` grew a `BUDGET = 700` and
`finish()` prints tris, verts, material slots, warns when a file is over budget or leaves a slot unused, and the run
ends with one `@@SUMMARY@@` JSON line. The guns went from 7650 triangles to **3872** (max 526, the launcher) with the
same silhouettes: `slab(chamfer)` is an octagonal-section prism (28 tris) rather than a beveled box (56 with 0.3 mm
corner triangles), micro-detail uses `plain_box` (12 tris), `tube` defaults to `cap=(False, True)` (the end that
enters the receiver is open) with radial side normals and caps oriented from the station direction, `coil` builds a
coil as one corrugated tube (the shocker and baton no longer stack tyre-like rings), `wedge_z` makes a forward-leaning
hanging magazine, and `weapon_frame` / `magazine_hanging` / `sights` share the grip, the trigger and the sights
between the guns. Shape changes: slide nose bevel and hammer/beavertail on the pistols, a stock crossbar and butt
plate on the smg, an ogive warhead and scope rings on the launcher, three flame tongues on the molotov, a tapered
spoon and a 4-bar pin ring on the grenade, a neck-to-butt shotgun stock with two `wpn_wood` ribs, the flamethrower's
two tanks moved off the sight line onto the flanks, one flared suppressor tube on the silenced smg. `wpn_brass` is no
longer declared by the molotov and the flamethrower (4 and 7 material slots). `sides` is 8 everywhere except the fat
bodies (10). No switch, renderer or pose-table change.

**Turn 458: the shapes re-cut from the game's own HUD icons.** `REG2_3D_DUMPATLAS` gives `atlas_user` sprites
`user_085..user_095` (palette `p2`) — the HUD art of `weapon_type` 0..10 — and every weapon is now measured off its
icon: one scale per gun (1.51 mm/px the pistol … 2.82 the launcher) and the icon's own rows and columns for the slide,
receiver, magazine, barrel, scope and stock, anchored so the hand frames (`HY`, `SUPPORT`) do not move. The pistol is
a full-length squared slide with its rear 1.5 mm higher, a short dust cover, a hammer spur, a beavertail and a recessed
muzzle (`bore()`, no protruding barrel); the smg and the silenced smg have the icon's 21.6 mm tall receiver with a
raised rear top, a 73 mm magazine in front of the trigger guard and (silenced) a 22 mm can; the launcher is a 33.6 mm
tube with a 22.6 mm scope over the middle, two mounts and the long vertical fore grip; the shocker a boxy body with a
ribbed cone emitter and two live bands; the molotov a 27 mm bottle with a 22 mm flame; the grenade a 25 mm ribbed
pineapple forward of the palm; the shotgun 14.4/13 mm barrel and magazine tube, a ribbed pump and the icon's
neck-then-drop stock; the baton a 14.8 mm handle and a 4-bump coil over 36 mm; the flamethrower a 122 mm body with
the tank on top, the belly tank, the nozzle's pilot flame and twin hoses. The dual pistol is the icon's pair drawn as
one gun with the forward magazine the left hand holds (the rig carries one model in `Hand.R`). `flank()` puts side
details on both flanks, the ports that belong to the top stay on top (the camera looks down on a turning body).
3594 triangles in total, max 388, no unused slots. No switch, renderer or pose-table change.

**Turn 459: the grips drawn from their side outlines.** `build_weapon.py` had one grip for every gun — `hand_grip()`,
an 8×12 mm bar that sat entirely inside the ped's mitten, so no handle showed at all (and the icons draw the handle
*below* the frame). A new `profile_x(profile, material, half_x, chamfer, inset, panel)` extrudes a convex (y, z)
outline — the side silhouette the icon draws — across x in four rings, the two outer ones pulled `inset` towards the
centre and set `chamfer` in, so the long edges are bevelled and catch the light; `panel` lays the grip's plate on
both flanks 0.35 mm proud of the bevel. A convexity check raises at build time if an outline has a dent. Each grip is
that outline read off `user_085..095` at the icon's own scale and placed so its upper third is inside the fist
(y 0.150..0.180, z ±8 mm): pistol 19 mm below the frame with the backstrap swell and a rounded butt, smg and
silenced smg and dual the long slanted handle 34 mm down, launcher 40 mm down from the housing, shocker 24 mm,
flamethrower the short stub; the shotgun's is the wooden wrist of the stock as one `profile_x` solid from the
receiver's rear underside to the butt (the two `wedge()` blocks are gone). The trigger guards' bows were extended to
meet the front straps (smg to HY−16 mm, silenced to HY−15.5, dual to HY−17.5, shotgun HY−7, launcher HY−18) and the
triggers moved to sit in the opening. `hand_grip()` and `mag_base()` are removed; `weapon_frame()` takes
`grip_profile` / `grip_panel` / `grip_thick` and asserts a profile. 3998 triangles in total (was 3594), max 428, no
unused slots. No switch, renderer or pose-table change.

**Turn 462: the paired pistols are a pair.** The `user_095` icon is two long-slide automatics held crossed, so
`wpn_10.glb` is one of them — the 83 mm slide with its top rib, the frame rail, the guard against the grip, the
hammer, the beavertail and the slanted handle, **no forward magazine** (the block earlier turns took for one was the
second pistol's frame); 310 triangles. The renderer now draws that model in **both hands**: `BuildBones` returns the
`Hand.L` joint's skinning matrix as well as `Hand.R`'s, and the weapon draw block loops over the hands when
`weaponModel == 10` — the right hand with its own matrix, the left with the left matrix mirrored about the body's
centre line (first basis column negated; the shader's `mat3` keeps the normals right and nothing in the model pass is
culled). The pose is a new **weapon class 4** (`frame3d.cpp`: `dual_pistol` passes 4 instead of 2; `JointPose` and
`tools/models/pedpose.py`): `throwable` is `2.5 < weapon < 3.5`, `paired = weapon > 3.5`, and for class 4 both arms
take the one-handed pistol pose — the left arm with its roll negated (the left axis points the other way) and the
same elbow fold; the wrist lag, the chest squaring and the shoulder sway follow the one-handed path. The muzzle
table still records the right hand's muzzle. `pedpose.py`'s CLI picks class 4 for `--weapon-model 10` and
`pose_triangles(..., paired=True)` attaches the model to both hands. No switch changed; `REG2_3D_TESTWEAPON=4` with
`REG2_3D_TESTWEAPONMODEL=10` poses the test body akimbo, `REG2_3D_GIVEWEAPON=10` gives the player the pair.

**Turn 464: the weapon geometry pass.** `profile_x` now accepts **concave** outlines (a receiver with a dust-cover
step, a slide with its rear step) and bevels them with a **mitred** inward offset (`_outline_offset`: the outline is
wound counter-clockwise in (y, z), each edge's outward normal is `(dz, −dy)`, four rings with the outer two offset
inwards) instead of the old convex-only centroid shrink. `slab(chamfer)` stays the bevelled block along the barrel,
`plain_box` the 12-tri micro-detail. `build_weapon.py` books triangles per kind (`PARTS` + the `part(kind)`
decorator on the helpers: the outermost helper of a call owns them, so `slab` → slab and `coil` → coil): `finish()`
prints `@@PARTS@@ <file> kind count …`, verifies that the parts add up to the mesh and warns when `profile` or
`coil` exceeds 60 % of a gun. A **SUPPORT check** measures the left palm's support point against the nearest
triangle for the two-handed guns (`DIMx["support"] = 0.058`) and warns above 8 mm; the measured gaps are wpn_1
1.0 mm, wpn_2 1.0, wpn_9 1.8, wpn_8 2.6, wpn_6 6.0. Each gun declares a `DIM` dict (`muzzle`, `width`, `support`)
that the block uses for the bore, the body half-width and the check, and that goes into the JSON line.
`tools/models/weapon_sheet.py` renders a contact sheet — every model from the side, the top and a three-quarter
view, beside its HUD icon when `--atlas <dump folder>` is given. Shapes: pistol frame rail + slide step as one
outline each with the nose cut; smg chamfered magazine well and lipped muzzle collar; launcher 2.6 mm collars and
29 mm scope bells with a lens; shocker glowing core inside a four-ring steel cage; molotov four-step shoulder,
knotted rag and a flame that curves; grenade spoon as a strap over the cap and down the flank with a wider pin
ring; shotgun barrel/magazine clamps and deeper pump grooves; baton 3-bump coil framed by two rings; flamethrower
one hose arc and a stepped flange nozzle; silenced smg an 18.4 mm can (receiver 24.8) with a bright joint ring and
a taper; dual pistol a 12 mm compensator and a 45 mm handle. 4330 triangles in total (was 3946), max 488.

**Turn 466: the weapons brought down to life size (0.72) and the left arm re-solved.** The models were authored in
the HUD icons' own millimetres, which is life size for a body 4.2 m tall: in the ped's hand the pistol was 28 cm
with a 6 cm slide and the SMG 55 × 45 cm. `build_weapon.py` keeps that **design space** (every outline, `muzzle`
and bore position is still the icon's) and scales the mesh that leaves the builder about the fist by `SCALE = 0.72`
(`posed()` / `SUPPORT_POSED`, applied in `finish()` about `to_blender((HX, HY, HZ))`, so the grip stays in the
hand): pistol 20.4 × 14.1 × 3.0 cm, smg 39.4 × 32.4, launcher 75.9 × 38.9, shotgun 54.3 × 22.1, silenced 53.6,
dual 31.0, shocker 28.7, molotov 29.8, grenade 10.5, baton 35.7, flamethrower 39.1. **SUPPORT scales with it** —
`SUPPORT_POSED = (HX+4.3 mm, HY−41.8 mm, HZ+5.8 mm)`, 4.2 cm down the barrel — so the left arm's four numbers were
re-solved (damped least squares on the palm-to-target residual against `pedpose.build_bones`): `kTwoHandCarry[1]`
→ (0.692, −0.771, 0.262, 0.849), `kTwoHandAim[1]` → (0.524, −1.251, 0.520, 0.370), in both
`port/3D/models3d_draw.cpp` and `tools/models/pedpose.py`; residual 0.04/0.06 mm, the right arm unchanged. The
`finish()` SUPPORT gap follows the scale (wpn_1 0.72, wpn_2 0.72, wpn_6 4.34, wpn_8 1.87, wpn_9 1.30 mm). Shapes:
the shotgun's stock `WRIST6` 39 → 27 mm deep at the butt (11.3 → 7.7 cm at life size) with a 19.7 mm butt plate
instead of the flared wedge; the flamethrower's handle `GRIP8` hangs off the belly tank's underside (−0.0067)
instead of floating 2.7 mm under it, its guard 10.7 mm deep instead of 23; the trigger guards of wpn_1/9/10 14 mm
deep instead of 17–18 mm, each bow meeting the grip's front strap at its own height. 4330 triangles, max 488.

**Turn 473: the flamethrower rebuilt from the icon.** `wpn_8` is no longer a box with tubes on it; every part is
placed at its own span of the HUD icon `user_093_p2_r0` (70×34 px, 1.743 mm/px, the turn-458 anchors `y = 0.0610 +
col · 0.001743`, `z = −0.0472 + row · 0.001743`): a 10-sided **shroud** tube 20.9 mm tall × 16.4 mm across (cols
1..46, rows 4..15) with a bevelled nose and four dark **vent slots** per flank; a Ø5.6 mm **nozzle** under the
shroud's nose at row 11..13 / col 0 (the muzzle, `DIM8["muzzle"] = HY − 103 mm`); a **belly tank** rows 16..21 whose
nose is a wedge under the shroud (frames 16..17 at cols 5..10); the icon's **dome** (rows 22..25, cols 22..36) as
the **fore grip**, a 15 mm-wide vertical grip carried down to z +0.0185 (design space) — the left palm's SUPPORT
sits on it (gap 0.72 mm); a chamfered **receiver** `slab` (cols 45..69, rows 4..15) with the flank **band** in the tank
colour; a Ø3.8 mm **gas pipe** on the top rail (cols 45..65, rows 1..3) with the **valve block** (row 0, cols
54..61); the **hose** as one straight diagonal tube on the right flank (x = HX − 7.8 mm) from col 46, row 5 down to
the fore grip's neck (col 31, row 24); the **trigger guard** cols 48..56, rows 16..22 and the slanted **rear grip**
(cols 55..69, rows 23..33) carried down to z +22.5 mm so 14 mm of it shows below the fist. The pilot flame and its
`wpn_flame` slot are gone. 674 triangles (budget 700), 6 materials all used, 36.4 × 21.7 × 5.5 cm at life size
(was 39.1 × 18.8 × 5.7), silhouette within 1–2 mm of the icon per column except the carried-down grips.

**Turn 578: grips fitted to the palm channel, thicker and brighter slides, watertight rings.** The ped's fist is a
grip channel `|x| 0.0578..0.0646`, `y 0.1549..0.1690`, `z −0.0030..+0.0125` (rest space). `wpn_4`/`wpn_5` bodies are
13 mm across on design `z +0.004` (were 17.6–19.6 mm on `HZ = 0`, through thumb and back of hand); `wpn_7` axis is
`HZ + 0.0055`; `wpn_8` is shifted +0.021 design z with `GRIP8` −0.006 y; `wpn_6` receiver/barrel −0.004 z with a
thicker `WRIST6` butt and pump (+z) → SUPPORT gap 4.34 → 1.95 mm. Slide/receiver widths ×1.35–1.45 in posed mm
(pistol 8.5, SMG / shotgun / silenced 10.1–10.7, flamethrower 12.4); `wpn_blued` 0.11/0.12/0.145, `wpn_metal`
0.32/0.34/0.37 and METAL ejection ports/knobs for contrast under the top-down camera. `profile_x` clamps the inset to
30 % of `_outline_min_thickness` and ear-clips its caps; launcher collars, shocker rings, molotov label and baton
rings are capped solids; the launcher has a dark rear bore disc and its main tube ends under the collars. 4724 tris
total, max 674 (wpn_8). **Turn 590:** the shotgun's grip (`WRIST6`) straightened — a compact grip with a vertical
backstrap at HY + 30 mm (flush with the receiver's rear face) and a 24.5 mm drop instead of the 29.5 mm wedge that
reached back to HY + 42 mm; the front strap still closes the trigger guard's bow and the butt plate moved with the
backstrap; wpn_6 stays 428 triangles (11.9 cm long at life size, was 12.8).

### Cars: sprite from game memory projected onto the model in the renderer

Car models in `.glb` **contain no UVs or sprite layout at all** (`TEXCOORD_0` is just `-1`s, i.e. "no sheet"):
geometry and material names (`car_paint`, `car_glass`, `car_trim`, `car_chrome`, `car_lamp`, `car_lamp_rear`, …),
nothing more. Materials with the same shader state are already merged in `build_car.py` (turn 171):
`car_underbody` → `car_trim` (dark slot); `car_rim` stayed merged into `car_chrome` until turn 330, when it got its
own steel colour slot. The 83 cars have **828** primitives (average 10, max 14) — the original assets are not copied
into the model files.

Rendering (`models3d_draw.cpp`):

- **shader** (`PlanUv`) computes UVs at draw time from position and normal in model space: the top reads the
  sprite as a plan (roof/bonnet/boot), the sides take half the sprite's width from the sill to the roof line, and
  the front and rear take the sprite's edge band. Sprites get the `*paint*` material **and `*glass*`**: the glass
  reads its own glass pixels from the sprite, but pulled 55% toward the dark glass colour (`uColour`), because the
  model's glass is longer than the band the artist drew for it — stretched over the mask it must read as glass,
  not as paint. Tyres, rims, chrome and lamps stay on their own materials. Since turn 183 the glass on top no
  longer depends on a rectangular band: the shader reads the sprite's **per-pixel class map** (`uClassTex`, unit
  10; R = glass, G = paint — the soft material weights since turn 384), so glass is where the art drew glass — also on
  split windows and on Schmidt's glass roof.
- **texture** is the sprite fetched straight from the game (`GetSpriteTexture` with the instance's
  `mPaletteType`/`mRemap`, i.e. with the colour from game memory — every instance has its own remap), and the
  art rectangle and background are computed by `SpriteTexture()` from the sprite's pixels (alpha bounds + 0.75 px
  padding); the car footprint (w/h in cells) comes from the game table (`car_info.w/h`), the height from the model
  bounds.
- **per-pixel paint analysis (turn 180)**: car sprites have baked-in reflections, so the dominant colour of the
  body rectangle was often white/beige instead of paint. `AnalyzeCarSpritePaint` in `models3d_draw.cpp` (and the
  matching tool `tools/cars/carparts.py map`) splits pixels into k-means k=5 (initialised with luminance quantiles),
  picks the median of the paint cluster and normalises the plan/side/front texture to the paint base with detail
  high-pass preserved; `CarPaintSample` gives the same colour to `ReadCarLook`. **Turn 183**: the per-pixel
  classification (also in `tools/cars/spritescan.py` `paint_layers`) additionally requires at least 60% paint saturation, so
  dark, neutral glass is no longer confused with paint and does not get repainted to the body colour; the same
  analysis builds the class map (R = glass, G = paint) uploaded as a `GL_NEAREST` texture at the art's original
  resolution. `REG2_3D_CARPAINT=0` leaves the raw pixels for A/B, `REG2_3D_CARPAINTDBG=1` logs `[carpaint]` (size,
  base, normalisation). The normalised paint is drawn at `REG2_3D_PAINTSHADE` (0.80 by default, turn 271): the 3D
  body under the sun and the sky's sheen came out brighter than the sprite the top-down view draws. **Turn 330**
  (item 29): the sprite's own shading is kept closer to the art (`detail` gain 0.62 → 0.85, local detail 0.10 →
  0.22, clamp 0.55–1.55) and the lacquer's metallic sheen (models.frag.glsl, `uMetal`) is pigment-tinted and
  Fresnel-weighted for paint (`albedo * 1.45 + 0.035`, `0.07 + 0.93 * mfres`) instead of adding a third of its
  reflection plain white at a 0.30 base — that was lifting a sunlit bonnet by a quarter and washing the copper to
  pale salmon. Chrome and the rims keep the old metal response (`0.30 + 0.70 * mfres`); `REG2_3D_NOMETAL=1` turns
  the sheen off for an A/B. **Turn 384**: the paint base and the class map come from the eight-material pixel model
  of `tools/cars/spriteanalysis.py` (`BuildCarMaterialMap` in `models3d_draw.cpp`): paint, glass, chrome, trim, dark
  and the three lens colours (white / warm / cool) scored per pixel (luminance ratio, saturation, chroma distance,
  9x9 contrast and texture, cabin/screen/end-zone priors, the silhouette ring barred from glass and lamps) and
  relaxed by four bilateral mean-field passes (5x5 window, colour sigma 0.16, spatial sigma 1.15, beta 2.2). The
  k-means cluster only seeds the model; the base is then re-sampled as the paint-class weight-median. The class map
  carries the soft weights (R = glass, G = paint, B = dominant material id * 36) and `models.frag.glsl` blends the
  lacquer by `smoothstep(0.35, 0.65, G)` (mix 0.90 * paintMask). The roof colour is the paint-class weight-median
  of the roof band patch (paint + glass on a canopy). **Turn 388**: the roof band is found by the chroma rule and,
  where that leaves nothing usable (a remap whose glass reads "not glass" on the canopy's highlight rows, so the
  band between the screens collapses to one row), re-read from the model's own glass labels — a gap of fewer than
  `max(3, length/12)` rows is not a roof, two model runs whose gap is at least half paint labels give the band, one
  continuous run of 7+ rows is a canopy (middle 44 % of its span). **Turn 564**: when the classifier sees no glass
  row at all (the Cop Car's white roof: the chroma rule reads the whole light cabin as glass and the painted light
  bar splits the run in two, leaving a one-row band), the inner 72 % of the chroma span becomes the roof band
  (`model.mCount == 0 && found.mCount >= 1 && span >= 7`, `mRoofTop = start + 0.28 span`, `mRoofBottom = end − 0.28
  span`, `mCanopy = false`). A sampled roof in the paint's own chroma
  (distance < 0.075) and a plausible brightness ratio (0.62..2.60 of the paint's luminance) wears the lacquer —
  the same colour as the body; a roof painted another colour or a glass canopy keeps its sampled colour.
  **Turn 765**: the flank panel of the car sheet (u .75..1, the sprite's rim strip stretched round the whole side)
  now wears the flat lacquer too: a flank texel whose own hue is the body paint's (`CarChroma` distance < 0.055,
  faded out to 0.105) is mixed to `paintRgb` scaled by its clamped brightness (0.84..1.16), so the artist's broad
  shading stays as a narrow band while the magnified top-down paint no longer reads as a blurred photograph; a
  stripe, a trim line, a lamp or a shut line — another colour — keeps its own art pixels. `REG2_3D_CARFLANK=0`
  turns it off for an A/B. Measured on the dumped sheets (`REG2_3D_CARSHEETDBG=1`, 60 sprites): 467 texels of
  sprite 44 (50 El Bananero) cleaned, 0 elsewhere — most flanks already sat on the lacquer colour.
  **Turn 777**: the plan region (u 0..0.75, v 0..0.75 — every up-facing face: bonnet, boot, roof, armour) is
  lacquered the same way: a texel the class map calls body paint (its G weight, sampled bilinearly by
  `SheetBilinearChannel` so the edge fades over the art texel instead of stepping in 4x4 blocks) is mixed to
  `paintRgb` scaled by its luminance ratio clamped to 0.84..1.16, by `SheetSmooth(0.35, 0.65, weight/255)`; the
  details (stripes, glass edges, chrome, lamps, shut lines) keep the sprite's crisp pixels. `REG2_3D_CARPLANLAC=0`
  restores the old glint-only lift. Measured: 37.4 % of the plan texels change (735 906 of 1 967 780 over 67
  sheets), plan roughness 4.32 → 4.21; in-game A/B on the Stinger and the Cop Car 1.66 mean |diff| on the body.
- **material colours** when the sprite does not cover a fragment: nine colours from the same sprite, sampled per
  material by the pixel model (`CarPartColours` / `SampleCarPartColours`, exposed as `PortModels3DDraw::
  CarPartSamples`) — 0 paint (paint median * shade) / 1 trim, dark (trim + dark classes) / 2 chrome (lit paint when
  the sprite draws no chrome) / 3 tail-lamp lens (a warm lens at the rear end of the art first, white only when the
  rear has no warm one, a warm lens from anywhere last) / 4 tyre rubber (neutral dark on the silhouette sides) /
  5 rim steel (derived from the chrome slot) / 6 headlamp lens (white or warm at the front, a white lens anywhere;
  the emergency bar's blue and a rear warm lens never pass for a headlamp) / 7 bumper bars (trim + chrome in the end
  zones) / 8 glass (turn 385: the glass class's weight-median — the canopy colour the art drew, which the remap
  recolours; needs `max(16, canvas/60)` glass pixels and has its luminance capped at 0.40 so a bright windscreen
  reflection does not turn the flat glass face into a slab; the windows wore a fixed smoked tint 0.045/0.058/0.075
  before). Slots 4 and 5 are turn 330, 6–7 turn 384, 8 turn 388; the colour arrays are `[9][3]` (`ReadCarLook`,
  `AddCar`, `Instance::mCarColours`). Mapping by material name (`CarSlot`): `lamp_rear` → 3, `tyre` → 4, `rim` → 5,
  `lamp` → 6, `chrome` → 2, `bumper` → 7, `glass` → 8, trim / underbody → 1, everything else → 0. Where the sprite has
  no pixel of a slot's material `ReadCarLook` keeps the legacy sample (`kReddest` of the rear band, `kBrightest`,
  `kRubber`) or the smoked glass default; the `kRear` band is the art's first rows (row 0 is the car's rear — it
  sat at y 0.70..0.98, the front, until turn 384). **Turn 345**: slot 4 is rubber-black — the sprite's
  neutral grey (`kRubber`, about 0.17) is sampled for its tint only and scaled down to `kRubberBlack = 0.050`
  (`colours[4] = kRubberBlack * (0.30 + 0.70 * tint)`; the no-sprite default is 0.050/0.050/0.053) — the art's
  wheel grey read as dusty concrete in 3D and as brown on a brown van. **Turn 360**: `CarSlot` tested `"rim"`
  before `"trim"`, and `"car_trim"` contains `"rim"` — the arch liners, wipers, grille and door seams wore the rim's
  steel (a bright ring round every wheel); the trim/underbody/glass/bumper test now runs first. Geometry:
  `build_car.py` `PROFILE_TOLERANCE` 0.0025 (was 0.0055), barrel section arcs 8 / boxy 6, cabin 7 stations per
  screen and per roof arc, tyres 16 sides, wheel-well drums 18, fender lips 12 segments, bumpers 7×8, lamp domes 10
  (83 models, 587 533 triangles, avg 7 079).
- **on-the-fly texture scaling** (`CarTextureExact` / `CarTextureTier` + `UploadSpriteTextures`, turn 168,
  reworked in turn 171): a car sprite is 64 texels per cell, while a car one and a half cells long takes up
  several hundred screen pixels — one fixed scale suits neither a small buggy up close nor a bus in the distance.
  `SpriteTex` keeps the original art pixels (and the rim/end bands cut from them), and `EnsureSpriteEntry` creates
  an entry without uploading; before the model loop, the colour pass picks **one** scale per sprite per frame
  from the largest demand (`px/cell · planHeight / art_size`, from eye distance, `mTanHalfFov`, viewport height
  and `mPlanHeight`) among **all** instances carrying that sprite — **2× / 4× / 8×** threshold with hysteresis
  (2→4 > 2.4; 4→2 < 1.45; 4→8 > 4.8; 8→4 < 3.2) and a 2048 px limit on the longer edge. **Turn 185**: the
  thresholds are half a step earlier than the previous 3.3/6.6 (a car 300 px tall previously got 4× from a
  56-pixel sprite, i.e. was linearly magnified and blurry), and the upscaled texture has `GL_TEXTURE_LOD_BIAS =
  −0.5` so trilinear does not pull in half a mip level when the car is only slightly smaller than the upload.
  Previously the decision was per instance on a shared entry and the base thresholds overwrote the hysteresis:
  two cars of the same type at different distances could rebuild the texture back and forth every frame. Shadow
  passes do not touch textures (the shader does not sample in them). `UpscaleLanczos` has **precomputed
  per-phase weights** (total scale = `scale` weight patterns) and the source row in premultiplied floats — zero
  `sin()` in the loop (turn 171: 4× ~8 ms instead of ~27 ms, 8× ~29 ms instead of ~107 ms for a 124×128 sprite).
  `UploadSpriteTextures` replaces the plan, rim and end texture under the same key;
  `PlanUv`/`uPlanRect`/`uPlanTexel` stay in original art units. `REG2_3D_CARTEXSCALE=<1..8>` forces a fixed scale,
  `REG2_3D_SPRITEUPSCALE=<1..4>` disables on-the-fly selection (A/B), `REG2_3D_CARTEXDBG=1` logs changes.

**Billboards sample that upscaled texture as the art drew it — no paint blur (turn 514).**
`UploadSpriteTextures` (`port/3D/models3d_draw.cpp`) builds a sprite's billboard texture as `UpscaleLanczos` ×
`SpriteUpscale()` (default 4×) only: the 2D ↔ 3D dissolve, the top-down view's billboards (turn 355/486), the depth
pass's sprite cards and every stand-in sprite sample that copy (`mId`), and they must look like the classic 2D frame's
sprite, which samples the game's own texture untouched. Until turn 514 the upload also ran `BlurPaintTexture`
(Gaussian, `PaintBlurSigma()` = 0.55 source texels × scale, `REG2_3D_CARBLUR`) — the lacquer blur written for the 3D
car models' paint (turn 260), which mixes a sprite's dark outline into its body and so greyed and dulled every
billboard: measured on the parked car in the top-down 3D view (2560×1440, hour 12), mean chroma 19.3 with the blur
against 22.5 without and 19.5 in the classic 2D frame, the crop's bright orange roof lamp 100 → 129 → 108. The blur
now lives only on the car sheet (`UploadCarSheet`), the texture the 3D models' paint samples (`REG2_3D_CARBLUR` sets
its sigma; the old billboard A/B `REG2_3D_CARBLUR=0` no longer changes the billboard).

- **instance culling in the colour pass (turn 171)**: `GpuModel` holds the model's bounding sphere (in level
  local axes); an instance whose sphere is behind the eye or outside the camera frustum, or which falls out of
  the game's range (`FadeAt = 0`, ≥ 10.6 cells), does not go to the driver at all (shadow passes still draw all
  of them so the shadow does not disappear). The loop also reads `getenv` once (static cache) instead of per
  instance/material.
- at startup the log says whether every car from the game table has a model: `car models: 83 vehicles in the
  table, 0 without a model`; a missing model at runtime also stays in the log (`car model N has no 3D model`).

What this pipeline **does not have yet**: shadows under models (shadow-map shading), water, rain particles,
models for objects and pickups. The top-down view is untouched — the game draws it as before (verified: 0
compositions, 0 instances, sprites in place).

### Cars in TPP: sirens, door windows, turrets (turn 190)

* **Sirens only when switched on.** `Car::AreEmergencyLightsOn()` goes through `AddCar(..., bool siren)` to
  `Instance::mSiren`; beacons (`car_beacon_red/blue/amber`) without an active siren are a dark lens, flashing
  and glowing only when the vehicle turns its siren on. Privileged cars parked on the street no longer flash
  without reason.
* **Door windows.** In `tools/models/blender/build_car.py`, `loft()` computes the `extra_levels` band from its own wall
  height (the middle of the wall between levels), so the `belt..win_top` band works independently of curve
  samples (vans/buses/trucks/tractors got their side glass back); the `build_threebox` greenhouse has
  `extra_levels=(belt, roof_rail)` and the side glass is the entire greenhouse wall between pillars — the door
  window is no longer a 1 cm strip.
* **Turrets.** Tank (dome + barrel), Fire Truck (water cannon on a ladder) and Armed Land Roamer (MG on the roof)
  have geometry in the materials `car_paint_turret` (base = pivot), `car_trim_turret`, `car_chrome_turret`. The
  renderer (`models3d_draw.cpp`: `uTurretAngle`/`uTurretPivot` in the vertex shader, `GpuMesh::mTurret`) rotates
  those meshes around the pivot by the angle from `Instance::mTurretAngle`; `frame3d.cpp` reads it from
  `mOffsetRot` of the attached game sprite (`tank_cannon_148`, `water_cannon_114`, `248` —
  `Car::HandleRoofTurretRotation` / `PortTwinStick::AimTurret`; the water cannon's sprite points backwards and gets
  half a turn more) and hides that sprite so no second billboard hangs over the roof. Test hook:
  `REG2_3D_TESTTURRET=<rad>`.

### Soft moon shadows and night ambient (turn 190)

`frame3d.cpp` keeps the directional map enabled at night too (`SetSunShadowsEnabled(true)` and
`SetNight(1 - sSunDayWeightEased)`); `uShadowSoft = 1 + 3*night` widens the PCF kernel `ShadowTaps`, and the
night `uShadeLo` (0.82) keeps the shadow shallow — the moon casts a diffuse shadow, while street lamps still have
their own crisp perspective maps. `uNight` is handed to the shaders: it weights the face shade (`mix(shade, 1, uNight)`)
and, since turn 329, was the weight of the global ambient hemisphere (the old `SceneAmbient` was removed in turn 293
because by day it darkened walls against the top-down view). Since turn 549 that hemisphere is a full **ambient global
illumination**: `uAmbientHemi` is the GI weight (1.0 all day, not a night factor) and the two colours are sky and ground
irradiance weighted by the baked sky visibility — see the level-ambient row of the shading table below.

### Shadow passes without the lighting shader, map lights in top-down, V animation (turn 193)

* **Depth-only in shadow passes.** `world3d.cpp` has a separate VS/FS program pair (`kDepthVS`/`kDepthFS`,
  `sDepthProgram`, `uDepthShadowPass`, `uDepthAlphaTest`): vertices only project (`ProjectLight`/`ProjectLamp`),
  and the fragment does only the alpha test of cut-out tiles (fence, scaffolding). `PortWorld3D::Draw` selects
  it when `PortPass3D::ShadowPass()` or `LampShadowPass()` (its own batch loop with sphere culling), instead of
  running the full world shader (128 dynamic lights, water, reflection, PCF) with an early `return` — in that
  pass the GPU hung (`amdgpu ring gfx_0.0.0 timeout`, abort in Mesa).
* **Map lights in top-down.** The top-down light grid (`uLightCell`/`uLightIndex`) sits on texture units 5 and 6
  (`kLightCellUnit`/`kLightIndexUnit`), while the 3D model shader bound its sprite class texture (`uClassTex`) on
  unit 5 — after the 3D pass `LightSum` read someone else's texture: map lights gave zero, and when a car's
  sprite class stayed on the unit (TPP, tiles drawn under the 3D image), `range.y` from random bytes looped
  `LightSum` for billions of iterations and hung the GPU (`amdgpu ring gfx_0.0.0 timeout`). Now `uClassTex` is on
  unit **10**, `GLRenderer::Flush` binds `mLightCellTex`/`mLightIndexTex` on every scene state rebuild (also in
  TPP), and `LightSum` has a guard: `range.y > MAX_LIGHTS` or end beyond the index texture → zero. At night in
  top-down you can see the coloured circles of map lights with lamp shadows. **Turn 243**: the same thing came
  back after the top-down renderer was rewritten — the model shader placed the detail texture (`uDetail`,
  `sDetailTex` 128×64) on unit **5**, so `LightSum` read it as `uLightCell` and hung the GPU at the first
  primitive with 9 lights (transition to the grid, with the `REG2_3D_TDLIGHTDBG` knob you can see `bound5=16`
  while `mLightCellTex=1`); units **5 and 6 are reserved for the light grid** (`uClassTex` 10, `uDetail` 11),
  `Flush` binds 5/6 in the state rebuild, and the `LightSum` guard (define `LIGHT_INDEX_HEIGHT`) is back in the
  shader.
* **Schmidt roof (car_036)** — quarter sphere (windscreen, rows 15..34 of the 48 × 110 art) → half cylinder (to the
  rear window, row 74) → half cone **to the end of the car**, with proportions measured from the sprite (greenhouse
  body 0.82 of half the body width): `arch_section()` + `loft_dome(..., section_of=...)` in
  `tools/models/blender/build_car.py` (`teardrop` block + `tail_sink()`). The canopy is all paint (the sprite's
  texture goes on it); **the glass is a separate layer of panes** laid over it by `add_canopy_glass_panel()`:
  two side strips either side of the body-colour roof stripe (stripe 0.10 of the canopy plan half width — turn 344,
  was 0.15 —, glass out to the dome's widest point 0.995, i.e. down to the belt) from row 15 to row 75, then the
  full-width rear window (rows 75..86, split at the centre line into the two rear-door panes with a straight seam).
  The strips are cut along the door spans: inside a door each pane is `car_glass_door_<n>` and the canopy faces over
  the door are that door's paint, so a lifting door carries its glass and its half of the roof. Only the strip's real
  outer ends are rounded (`add_canopy_glass_panel(..., round_front, round_rear)` + `add_glass_panel(..., bevel=...)`):
  the cuts at the door edges and the rear-window seam stay square, so the side glass is one long window split by a
  thin seam. Lift doors (`DOOR_SWINGS`) do not take their range from art frames (the panel above the bonnet is
  visible there) — from the game table, so the handles sit on the doors, not on the wing.
* **Glass is a separate layer on every car** — the cabin/dome/cab body is always paint (it wears the sprite
  texture); every window is its own sheet (`add_screen_glass_panel`, `add_side_glass_panel`,
  `add_canopy_glass_panel`, `add_flat_glass_pane`, the one-box `box(... GLASS)` panes) with a `car_glass` /
  `car_glass_door_<n>` material, so the shader tints it and reads no sprite texture on it (`uGlass`). Converted
  off face-painted glass: the Stinger bubble (46) and the Beetle/Big Bug dome (8, 38) — `wide=True` /
  `add_canopy_glass_panel` read the section's widest point as the pane edge (the arch/egg dome has no flat lid
  edge); the Truck Cab (63, 64) and the cab-box cabs (7, 17, 21, 41, 58, 69, 76, 79) — side windows as
  `add_side_glass_panel` panes, door panes as `car_glass_door_<n>`.
  A split screen's plan width is measured from the glass mask's blobs ≥ 10 % of the band's biggest
  (`spritescan._glass_band`, was 25 %): a highlight cutting each pane's outer corner off made the Jefferson (31)
  windscreen measure 0.318 of the body half (a narrow oval with the post through its middle) — it is 0.682 now, the
  Box Car (2) 0.467 → 0.667; no other car changes.
* **Screen geometry on the one-box / cab / tractor bodies** — `wall_polyline()` returns the wall's right side up to
  the lid centre (not the spare positive-x floor closing point `rounded_section()` appends at the end of its ring),
  so `pts[-2]` is the lid edge every `add_screen_glass_panel()` caller reads; a bonneted van (Medicar) measures its
  windscreen span from the cowl, `lerp(bonnet, cab_rake, 0.10/0.74)`, instead of `cab_rake * 0.74` which fell in
  front of the bonnet and inverted the pane.
* **Bonnet wings** (`wing_top_section`, Medicar 34 and Cop Car 12) — the top of the section over the bonnet is
  sculpted into a domed bonnet with a catwalk valley either side and the fender crests *below* the bonnet's centre
  line. The profile is a fixed waypoint list over u ∈ [0, 1] and every ring's j-th point above the shoulder takes
  u = (j + 1) / (n + 1), so the same feature sits on the same vertex index ring to ring (turn 865; the arc-length
  resampling of turns 821-823 slid the points across the crest and the valley and wrinkled the bonnet). The wing
  fades back into the plain section at the cowl over `WING_FADE = 0.22` of the bonnet (`MEDICAR_WING_FADE = 0.36`
  for the van), with station rows every `WING_FADE_PITCH = 0.022` from `wing_fade_rows()` — a folded profile
  cannot spring open in one quad. **The paint follows the sprite** (turn 870): the sprites draw the bonnet's outer
  band in the body's second colour (the Medicar's red wings either side of the cream bonnet, the Cop Car's navy
  either side of the pale one), so `bake_plan_uv()` gives a top face outboard of the valley (the lid edge the
  valley sets) the **flank** role — the side's lacquer — and keeps **roof** for the bonnet's lid and the valley
  wall beside it (the wall is the bonnet's paint, not the flank). The zone comes from `BodyState.wing_zone`,
  recorded by `build_onebox` (Medicar) and `build_threebox` (police), and the two x landmarks from `wing_edges()`.
* **Model self-shadowing** — sun/moon shadow passes draw models with `glCullFace(GL_FRONT)` (the map keeps the
  far side), like the lamp passes: a model no longer casts a shadow on itself (at night the wide PCF turned that
  into blotches).
* **V transition animation.** `BuildCameraBasis()` (split out of `BuildCamera`) + `SwoopCamera()` in
  `frame3d.cpp`: the camera starts in the top-down view pose (looking down, north at the top — 2D orientation) and
  in 0.60 s dives to the TPP camera. Since turn 294 that pose is the game's own top-down camera (`CurrentTopDownPose`):
  `mCurPos.mZ + 8` cells above the ground and the focal `mScreenScale.x` (the 2D's projection in `Camera.cpp`
  ProjectVert is a pinhole at that height with that focal), so the dive starts at the very picture the 2D view left —
  height and lens both, not just a guessed 4.8-cell distance at the 3D lens (which made walls lean ~3x more than the
  2D frame: see the turn 294 note in STATUS-3D.md). Rotation takes the short way together with the rest of the
  movement, on the same eased clock; yaw/pitch/distance/FOV blend, double smoothstep, slight FOV pulse.
  Return: the 3D camera first moves up, and only then does the view switch to top-down. Switches:
  `REG2_3D_NOSWOOP=1` (no animation), `REG2_3D_VKEYAT=<frame>[,...]` (scripted V press),
  `REG2_3D_SWOOPDBG=1` (camera of every frame in the log).
  **Screen veil (turn 468).** `ViewTransitionVeil()` in `frame3d.cpp` drives a full-screen effect drawn by the
  renderer's final pass (`gl_renderer.cpp` `kVeilFS`, prepended to `kPresentFS` and `kComposeFS`): a radial zoom
  blur toward the screen centre, a chromatic fringe, a lens vignette and a warm light burst (softened in turn 513 —
  the warm mix is 0.26 of the veil², the defocus below does the hiding). It peaks on the frame the picture swaps —
  a V press into 3D (`sVeilAfter = 1`, over the first 3D frame), the end of the climb back into 2D (the last 0.30
  of the swoop builds it up, then the swap starts the fade) or the GAME menu's 3D VIEW switch — and fades over
  `kVeilAfterSeconds` = 0.45 s, continuing on the 2D frames. Being in the final present pass it covers the 2D frame
  and the 3D picture alike (GL or Vulkan, shadows/bloom on or off). Switches: `REG2_3D_VEIL=0` turns it off,
  `REG2_3D_VEIL=<0..1>` holds it at that strength for a still, `REG2_3D_VEILDBG=1` logs `[veildbg]` (frame, view,
  swoop, veil, blur) every frame.
  **Screen defocus (turn 513).** `ViewTransitionBlur()` in `frame3d.cpp` is a bell over the swoop centred on the
  gap between the sprite card leaving and the model arriving (`kSwapBlurCentre` = 0.335, `kBlurSpan` = 0.25,
  `1 − |sSwoop − kSwapBlurCentre| / kBlurSpan` smoothstepped): 0 → 1 → 0, at its widest on the frames neither body
  is drawn, in both directions. The renderer multiplies it by `kVeilBlurHeight` = 0.016 of the target's height and
  feeds it to `kVeilFS` as `uVeilBlur` (`gl_renderer.cpp`): a 12-tap golden-angle disc blur over the whole frame
  ahead of the veil's zoom smear, round through `uVeilAspect`, so the same part of the picture is blurred at any
  resolution. Uniforms `mUniVeilBlur` / `mUniComposeVeilBlur` set in `Present` / `Compose`, zeroed in
  `PresentImage` / `CompositeSurface`, composed by `ReadLogical` when either clock is non-zero (`GTA2GL_CAPTURE`
  shows it). Switch: `REG2_3D_BLUR=<0..1>` holds the defocus at a strength for a still.
  **Staggered sprite → model change (turn 483, turn 513, turn 603).** `ViewTransitionSpriteFade()` and
  `ViewTransitionModelBlend()` in `frame3d.cpp` pick the picture for a car, pedestrian or modelled prop. The card
  goes first: the game-sprite billboard's own alpha fades 1 → 0 over swoop 0.22..0.32 (`kSwapSpriteOutStart` /
  `kSwapSpriteOutEnd`) while the cards still lie flat in the map plane (`models_sprite.vert.glsl`'s `lying`, on
  until the dive's eased clock reaches e = 0.21, swoop 0.33). Then a short gap (0.32..0.35) with neither drawn —
  the defocus above peaks on it — and the 3D model fades 0 → 1 over 0.35..0.45 (`kSwapModelInStart` /
  `kSwapModelInEnd`). Never both at once, so no body is drawn twice (the turn 483 cross-fade was a ghost: a card
  and a model in one place at complementary alpha) and no one-frame cut either (turn 513): the body dissolves away
  and then arrives. `HideSprite` adds the billboard at `spriteFade` while `modelBlend` is 0 (the card's fade-out),
  and adds the model at `modelBlend` once the card is gone (the billboard only when `spriteFade` > 0.001, i.e. the
  still override); `AddStaticPropModel` adds the prop model at `modelBlend` (skipped while 0) and `HideSprite` the
  prop's card at `spriteFade`. The fades use the turn 483 renderer path: the model shader multiplies
  `uFade = nearFade * mFade` (`PortModels3DDraw::SetLastFade`) and the sprite billboards fade through
  `uSpriteTint.a` (GL and Vulkan, blended with depth writes off). Both directions use the same curves (on the climb
  the model leaves first, then the card returns). `REG2_3D_MODELBLEND=<0..1>` holds the old cross-fade at one value
  (model = v, card = 1 − v) for a still. `REG2_3D_API view` snaps; the GAME menu 3D VIEW switch lands the swoop
  clock on the chosen view's end pose.
  **Dive from the game's 2D camera (turn 504).** `SwoopCamera` starts the dive at the game's own 2D camera place
  (`gViewCamera->mCurPos`, the eye the top-down picture is drawn from) and glides its pivot to the character's
  `focus` on the eased clock — the top-down view leads a driving car (`Camera::ApplyCarVelocityCameraOffset`,
  180–240 units), lags a runner and stops at the map edge, so the old dive straight above `focus` snapped the whole
  picture sideways on the first 3D frame (0.50 cell measured) and did it again on the way back. The 3D camera's
  own height/lift residual is carried in with the clock, the FOV pulse is `sin²(πt)` (starts and ends at the 2D
  picture's focal) and the aspect is always the screen's (`ViewAspect`). The swoop only runs while the view is the
  3D one (`sSwoop < 1 && sTppOn`), so the top-down 3D frame after a finished climb keeps the game's 2D camera pose
  instead of a t = 0 dive pose above the character. `REG2_3D_SWOOPDBG=1` logs eye and focus every frame.
  Measured in a driving car (turn 507): the 2D camera leads the car by 0.45 cell, and the dive's first 3D frame
  moves the eye (−0.0080, +0.0014, −0.0012) against the 2D frames' own (−0.0081, −0.0006, 0) — the lead is taken
  up by the pivot glide, the dive's speed is one bell (0 → 26.7 → 0 cells/s) and the climb's handover to the 2D
  frame is a 0.0066 step, the same as an ordinary frame.
  **Basis at vertical (turn 199):** `BuildCameraBasis` names `right` for a camera looking straight down as the
  **limit** of `worldUp × fwd` as pitch → −π/2 from above, i.e. `(−cos yaw, sin yaw, 0)` (and `up = (sin yaw, cos
  yaw, 0)`) — the previous sign was reversed, so leaving vertical rotated the image by 180° (a jolt in the first
  frame after `V`). North at the top in this convention is `kTopDownYaw = π`; `SwoopCamera` starts from that angle
  and blends `delta = wrap(yaw − kTopDownYaw)`, and `REG2_3D_TOPDOWN3D` sets `sYaw = kTopDownYaw` (both audits
  show the map just like the 2D image).

## Build (Linux, clang)


```sh
sudo pacman -S unshield            # required by gta2setup
tools/build3d.sh                   # CMake -> reG2-3D/build/build-linux, runtime -> reG2-3D/release/release-linux
./release/release-linux/reG23D     # first start asks for the game files and installs them into the per-user folder
```

`tools/build3d.sh` derives paths from its own location (portable checkout), configures `port/` in a separate
CMake directory (`build/build-linux`: cache, generated headers, static libraries, objects) and builds `gta2` (output `reG23D`) and
`reg2_assets`.

The 3D view's Vulkan backend (`port/3D/vk3d.cpp`, [VULKAN-3D.md](./VULKAN-3D.md)) is built when the configure
finds two things: the Khronos Vulkan headers and a shader compiler (`glslc`, else `glslangValidator`). The headers
come from the system, from the NDK on Android, or from `build/tools/vulkan-headers` — `port/cmake3d.cmake` stages
that copy from the NDK (`build/tools/android-sdk/ndk/*`) when nothing else is found. Nothing links against a Vulkan
library (the entry points are loaded through SDL at run time, so the same sources build for Windows with llvm-mingw
and for Android). Without the headers or the compiler the configure prints
`reG2-3D: Vulkan 3D backend off (...)` and the tree builds the GL path alone; `CONFIGURE_DEPENDS`/re-running cmake
picks the backend up once the tools are there. On a Windows host there is no `glslc` on `PATH` by default: a
Windows-host one is staged in `build/tools/glslc/bin` (`glslc.exe` with `glslang.dll`/SPIRV-Tools and the mingw
runtime DLLs, unpacked from the msys2 packages `mingw-w64-x86_64-shaderc/glslang/spirv-tools/cc-libs`), and
`tools/build-release.sh` plus the `windows` preset put that directory on `PATH` — no Vulkan SDK is needed (turn 331).
Each shot configuration keeps its Vulkan objects in a small cache (`WorldShotEntry`), so a repeated shot only
re-uploads the frame's buffers and re-records its command buffer (turn 331: build 2.1–2.7 ms on Windows).
The desktop binary is **`reG23D`** (`reG23D.exe` on Windows, `reG23D.app` in the macOS build); Android keeps
`libmain.so` for SDLActivity and the web build keeps `reg2.js`/`reg2.wasm` for the page. The runtime `release/release-linux` directory contains only the minimum: `reG23D`, runtime libraries
(if the build copies them alongside) and `assets/` (`models/`, `atlases/`). Both live in `reG2-3D/` and the folder
above the fork is not needed. The build writes nothing outside `reG2-3D/`; the game reads the game folder selected by
`--data` / `$GTA2_DIR` / `$RECOMPLAUNCHER_DATA` or its per-user folder (the first start's setup copies the data there;
see "Game data folder" below) and never edits the source copy. The same change for a manual CMake:

```sh
cmake -S port -B build/build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/port/toolchain-linux64-clang.cmake -DGTA2_UPDATE_CHECK=OFF \
      -DCMAKE_RUNTIME_OUTPUT_DIRECTORY=$PWD/release/release-linux \
      -DCMAKE_LIBRARY_OUTPUT_DIRECTORY=$PWD/release/release-linux \
      -DREG2_RUNTIME_DIR=$PWD/release/release-linux
cmake --build build/build-linux -j$(nproc)
```

### Releases for Linux, Windows and Android

The fork keeps its build trees in `build/` and its runnable outputs in `release/` (both ignored by git):

| folder | what |
|---|---|
| `build/build-linux`, `build/build-windows`, `build/build-android` | the CMake / Gradle build trees |
| `release/release-linux` | `reG23D` + `assets/` |
| `release/release-windows` | `reG23D.exe` (debug stripped) + `OpenAL32.dll` + ANGLE's `libEGL.dll`/`libGLESv2.dll` + `assets/` + `README.md`, `recomplauncher.json`, `licenses/` |
| `release/release-android` | `reG2-android-debug.apk` and `reG2-android-release-unsigned.apk` (the 3D models and atlases are inside the APK, under `assets/assets/`) |
| `build/tools/` | the toolchains and libraries used for them: `llvm-mingw-linux`, `llvm-mingw-win`, `deps-mingw64`, `android-sdk`, `deps-android`, `jdk21`, `gradle-home`, `vulkan-headers`, `glslc` (the Windows-host Vulkan shader compiler, `bin/`), `dl` (the downloaded sources) |

```sh
tools/build-release.sh linux      # tools/build3d.sh
tools/build-release.sh windows    # llvm-mingw cross build (port/toolchain-mingw64-clang.cmake)
tools/build-release.sh android    # Gradle: -Preg2.deps=build/tools/deps-android
tools/build-release.sh all
```

- **Windows**: the [reG2 packaging scripts](../port/packaging/) pin the toolchain and the libraries:
  `port/packaging/fetch.sh` downloads llvm-mingw 20261215 (UCRT), SDL3 3.4.22, zlib 1.4, xz 5.8.5, unshield, libarchive and
  ANGLE into `build/tools/dl`; `port/packaging/deps.sh mingw64 <dl> build/tools/deps-mingw64 <build dir>` builds the
  libraries (SDL3 static, OpenAL Soft DLL); `port/packaging/build.sh mingw64` is the equivalent of what
  `tools/build-release.sh windows` does (the reverse: it checks `-Wshorten-64-to-32` for 64-bit values narrowed into
  a `long`; the same gate passes on this tree). OpenAL Soft needs GCC (`x86_64-w64-mingw32-gcc`, Arch's mingw-w64);
  the rest builds with llvm-mingw. **A checkout under a path with a space (`GTA 2`) broke the packaging shell scripts**
  (`$C` expanded unquoted, `-ffile-prefix-map` in `CMAKE_C_FLAGS`): the deps were built from a space-free temp path
  and copied into `build/tools/deps-mingw64`, and the Android Gradle file's prefix-map flags were quoted (see below).
- **Windows host (no WSL, no MSYS shell needed for the build)**: `cmake` and `ninja` come from `pip` (both land in
  the Python `Scripts` folder on `PATH`); `build/tools/deps-mingw64` is reused unchanged (its libraries target mingw);
  the llvm-mingw directory carries the host in its name — `llvm-mingw-win` (Windows-host `.zip` from
  `port/packaging/versions.sh`) or `llvm-mingw-linux` (Linux-host `.tar.xz`) — and `tools/build-release.sh windows`
  picks the one for the running host and unpacks it from `build/tools/dl` when it is missing. Run the shell scripts
  from Git Bash: `"C:\Program Files\Git\bin\sh.exe" tools/build-release.sh windows` (on a Windows host `all` builds
  just the Windows target; `linux`/`android` refuse). The build itself is plain CMake/Ninja — a checkout with a
  space in the path (`D:\Games\GTA 2\reG2-3D`) configures and builds. The result is
  `release/release-windows/reG23D.exe`, stripped, with the symbols in `build/build-windows/reG23D-x64-symbols.exe`.
- **One checkout for both systems**: `build/build-linux` and `build/build-windows`, `release/release-linux` and
  `release/release-windows`, the per-host llvm-mingw directories and `deps-mingw64` sit side by side, so the same
  clone is built from Linux and from Windows in turn without deleting anything. VS Code reads the same
  `.vscode/settings.json` on both: it only says `"cmake.useCMakePresets": "always"` and
  [`port/CMakePresets.json`](../port/CMakePresets.json) has a `windows` and a `linux` configure/build preset, each
  guarded by `condition` on `${hostSystemName}`, with its own binaryDir, toolchain and runtime directory (the
  Windows preset puts `build/tools/llvm-mingw-win/bin` on `PATH`). The CMake line in `tools/build-release.sh`
  (`build_windows`) stays the same variables as the preset.
- **Android** (turn 775): the SDK (platform 37.2, build-tools 37.0.0, NDK 30.0.16248370, cmake 4.4.5) sits in
  `build/tools/android-sdk` (installed with `sdkmanager` from `cmdline-tools`), AGP 9.5.3 with Gradle 9.9.4 and
  JDK 21 in `build/tools/jdk21` (Gradle 9.9.4 also runs on the system's JDK 27), the per-ABI libraries in
  `build/tools/deps-android` (`port/android/deps.sh`, built from a space-free temp prefix). compileSdk 37 (minor 2),
  buildToolsVersion 37.0.0, targetSdk 36 (kept for runtime compatibility), minSdk 26. `unset ANDROID_SDK_ROOT` is needed when it points at
  another SDK. Gradle's build tree is redirected out of `port/android/app/build` by `tools/android-build-dir.gradle`
  (`REG2_ANDROID_BUILD_DIR`), and `port/android/app/.cxx` is a link to `build/build-android/cxx`.

Our part of the build (3D sources, `find_package(ZLIB)`, asset copying) is in `port/cmake3d.cmake`, pulled in by
one line from `port/CMakeLists.txt` — the upstream file stays unchanged apart from that line.

Build **only** from `port/CMakeLists.txt` — the root `CMakeLists.txt` is the matching build for MSVC. The
toolchain must be clang: gcc does not know `-fasm-blocks` / `-fno-autolink`.

**The toolchain from the repository is mandatory.** `-Wl,--no-dependent-libraries` and `-Wl,--error-limit=0`
(options when linking non-Windows) are **lld** options, and `port/toolchain-linux64-clang.cmake` adds
`-fuse-ld=lld`. Without it, linking with the system `ld` ends at `unrecognized option
'--no-dependent-libraries'`.

**3D assets (models, runtime sheets and specs) live in `reG2-3D/assets/`** — models in
`assets/models/{cars,peds,objects,vegetation,weapons}/*.glb`, the runtime sheets `assets/atlases/{details,veg}.rgba`
and specs in `assets/specs/{cars,peds}/`. This is the only place where they are edited and (for models, runtime
sheets and specs) they are tracked by git; `cmake --build` (`reg2_assets`) copies what changed to `<runtime>/assets`
(next to the `reG23D` binary; `assets/models` and `assets/atlases`). The loader reads `assets/models` next to the
binary, or `<game folder>/addons/models` (and `<data folder>/addons/models` / `assets/models`) recursively, so
category subdirectories are transparent; copying `assets/` to `<game>/addons` is optional, the release packages
already carry it beside the binary.
The runtime sheets the game actually needs are `details.rgba` (`tools/atlas/detail_textures.py`, bumpers), the four
`ped_skin.rgba` / `ped_cloth.rgba` / `ped_hair.rgba` / `ped_leather.rgba` tiles the same script writes (the
pedestrians' tiling detail textures, turn 426), the three `car_paint.rgba` / `car_tyre.rgba` / `car_trim.rgba` tiles
it writes too (the cars' tiling detail textures, turn 599) and `veg.rgba` (`tools/atlas/veg_atlas.py`, leaf cards). `models3d_draw.cpp` still probes `car.rgba` and `ped.rgba` if
present, but neither is shipped: cars and peds take their art from the game's own sprite cache (turn 238). The
remaining authoring atlas pages (`car_body*`, `ped_stand*`, `*_lie*`, `code_obj*`, `map_obj*`, `font*`, `user*`,
`damage*`) are needed only by measurement tools and are regenerated from game data (`REG2_3D_DUMPATLAS` →
`tools/atlas/build_atlases.py --out <folder>`; on a reG2 install the game data lives in the per-user `reG2/data`
folder). The `dumped/` directory is a local working directory (ignored by git).

**All models (cars, peds, trees/bushes) are built by Blender** from measurement data in `assets/specs/`:

```sh
python3 tools/models/build_models.py --atlases "$GTA2_DIR/addons/atlases" --cars assets/specs/cars/cars.json
```

`assets/specs/cars/car_spec_NNN.json`, `assets/specs/peds/ped_spec.json` and `assets/specs/cars/cars.json` are in
the repo, so a single model can be rebuilt directly with Blender (`build_car.py`/`build_ped.py`/`build_tree.py`),
while `build_models.py` is for recomputing specifications from sprites (requires previously generated atlas
pages).

**Turn 388 note — `build_models.py` also re-dumps the specs, and that dump is not a no-op.** With an atlas folder
that carries the car door frames (`car_door.json`, `REG2_3D_DUMPATLAS` → `tools/atlas/build_atlases.py`) the dump
fills `door_art` in 68 specs (measured door spans, `spritescan.py doors`), which were empty in the committed specs —
so a plain `build_models.py` run rewrites 68 spec files and the models then use the measured doorways instead of the
table's spacing. To rebuild the models *without* touching the specs (what turn 388 did), call Blender on each spec
directly:

```sh
for s in assets/specs/cars/car_spec_*.json; do
  n=$(basename "$s" .json | sed 's/car_spec_/car_/')
  blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_car.py -- "$s" "assets/models/cars/$n.glb"
done
```

**Turn 428 — `REG2_BUILD_STATS=1` and the builder's own checks.** With `REG2_BUILD_STATS=1` the car builder prints
the wall time of each stage after the build line (`stats Wellard: spec 0.000, build 0.096, details 0.001, uv 0.050,
check 0.003, export 0.065 (total 0.21 s)`: spec load/validate, the body build, the measured details, the atlas uv
bake, the mesh check, the glTF export). `tools/models/blender/test_build_car.py` is a committed check of the geometry
helpers and of one built model, run inside Blender:

```sh
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/test_build_car.py
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/test_build_car.py -- \
    assets/specs/cars/car_spec_013.json
```

It builds the given spec (the Wellard by default) with the builder's own entry point and checks: `lerp`/`clamp`, the
measured-contour helpers (`mirror_profile` twice is the outline, `symmetrize_profile` rows), every `PLAN_UV_REGIONS`
rectangle against `plan_uv`, `rounded_section`/`greenhouse_section` (inside the half width and the height, mirror
symmetric, unit normals, the flat roof of `top_scale`), `glass_round_allow`, `band_half_at`, the `car_wheel_radius`
sprite-trim caps, the mesh counts (faces, zero-area, non-manifold), the `.glb` on disk and — when the car's doors are
symmetric in the game's table — the model's own mirror symmetry through `audit_car_models.symmetry`.

The model builders are plain Python + Blender (no Windows-only code); the runtime changes of turn 388
(`models3d_draw.cpp`/`frame3d.cpp`) are standard C++, so a Linux checkout needs only `tools/build3d.sh` — the
rebuilt `.glb` files are committed and are not rebuilt per host.

The driver does, in order: `tools/models/peds.py --dump-spec` → `assets/specs/peds/ped_spec.json` (pose, builds),
`tools/cars/cars.py --dump-spec assets/specs/cars` (a spec for each of the 83 cars from the sprite; the tool writes
no `.glb` at all since turn 419 — the simple path is gone), then in parallel
`tools/models/blender/build_ped.py`, `build_car.py`, `build_tree.py` → `assets/models/{cars,peds,vegetation}/` (91
builds), plus the hand-authored street props of `assets/models/objects/` (`build_phone.py`, `build_traffic_light.py`,
`build_crane_mast.py`, `build_props.py` — these take no spec, the art is in the script; `--only obj_142` or `--only
props` picks one of them out). `tools/models/modelsheet.py` measures the IoU of a model's silhouette against its
sprite; `tools/trees.py`
and `tools/lamps.py` no longer exist — tree and bush shapes live in `build_tree.py`, and street lamps are game
sprites (they have no models). Cut-out object lids (wall lamps, awnings, signs, cables) are in 3D **flat like in
top-down** (turn 174 removed `StandUpObjectLids`; the earlier rule stood them upright on the wall and rotated them
by 90°).

**Dependencies:** SDL3 ≥ 3.4, libarchive, unshield, **zlib** (`pass3d.cpp` writes PNG: `compress2`; CMake does
`find_package(ZLIB)` for `NOT WIN32` and links `ZLIB::ZLIB` into `gta2gl`), Mesa/GL driver.

**ASAN variant** (UAF, crashes on exit; turn 42 found the cause of the `exit()` crash there, turn 55 —
`sLights` overflow). The directory is built **on demand** and is not kept on disk: in turn 57 all old builds were
removed and only `build` remained (~24 MB). Commands to reproduce ASAN:

```sh
cmake -S port -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/port/toolchain-linux64-clang.cmake -DGTA2_UPDATE_CHECK=OFF \
      -DCMAKE_CXX_FLAGS="-fsanitize=address -fsanitize-recover=address -fno-omit-frame-pointer" \
      -DCMAKE_C_FLAGS="-fsanitize=address -fsanitize-recover=address -fno-omit-frame-pointer"
cmake --build build-asan -j$(nproc)      # ~184 MB, on demand: rm -rf build-asan
# ASAN_OPTIONS=detect_leaks=0:alloc_dealloc_mismatch=0:halt_on_error=0
```

**ASAN on Windows:** AddressSanitizer is supported (MSVC x64 `/fsanitize=address`, clang-cl with
`libclang_rt.asan`), but **not in this setup**: the Windows build is an `i686-w64-windows-gnu` cross-compile
(`toolchain-mingw32-clang.cmake`, 32-bit), for which there is no ASAN runtime in the toolchain. A native x64
MSVC/clang-cl version should build with `/fsanitize=address` (requires the `/MD` CRT, no `/RTC`). On Windows
without ASAN, catching crashes uses a `RelWithDebInfo` build + `llvm-symbolizer` (the `build-3d-dbg` folder on the
Windows machine).

`alloc_dealloc_mismatch=0` is necessary (`crt_stubs.cpp` replaces `operator new` with `crt::malloc`), and so is
`-fsanitize-recover=address` — without it the first report in the game code (`KeyboardLayout::GetLayout`,
`DrawTextureScaled` — matching the original) terminates the process before exit.

### Build on Windows (MSYS2 clang64, alongside the Linux one)

```sh
pacman -S --needed mingw-w64-clang-x86_64-toolchain mingw-w64-clang-x86_64-cmake \
    mingw-w64-clang-x86_64-ninja mingw-w64-clang-x86_64-sdl3 mingw-w64-clang-x86_64-libarchive
cmake -S port -B build-3d-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DSDL3_DIR=/clang64/lib/cmake/SDL3 \
      -DGTA2_UPDATE_CHECK=OFF "-DCMAKE_CXX_STANDARD_LIBRARIES=-lz -luuid -lole32"
cmake --build build-3d-win -j8
```

Still needed is a static `unshield` (MD5 renamed to `unshield_MD5*`, as in `port/packaging/deps.sh`).
`GTA2_UPDATE_CHECK=OFF` — the vendored `naett_win.c` does not compile on clang 23; `-lz -luuid` — missing
dependencies `libunshield.a` and `IID_IUnknown`. Running and results: `STATUS-3D.md`.

**You build the `port/` directory, not the repository root.** The main `CMakeLists.txt` is the decompilation
project for Visual Studio (`add_subdirectory(3rdParty/GTA2Hax)`, MSVC targets, `ENABLE_LANGUAGE(ASM_MASM)`) —
configured with clang it will fail on `3rdParty/GTA2Hax` and on `${MSVC_VERSION}`, and **does not contain this
port**. A symptom of the mistake: `reG23D.exe` unchanged in behaviour despite the rebuild.

The distribution set (what is in `build-3d-win` after cleanup): `reG23D.exe`, `SDL3.dll`, `libarchive-13.dll` and
its dependencies (`libb2-1`, `libbz2-1`, `libiconv-2`, `liblz4`, `liblzma-5`, `libz-1`, `libzstd`) and
`NOTES.txt` with the rebuild command. The directory contains no intermediate files — after copying `reG23D.exe`
the project must be configured from scratch.

### Moving the checkout to another system / fresh clone

- `.gitattributes` keeps LF line endings for scripts, sources and docs; `.gitignore` no longer hides the tracked
  runtime sheets. `build/`, `release/` and `.codegraph/` are local build/index trees and are not tracked.
- A tree shared by Windows and Linux keeps both sides: `build/build-<target>`, `release/release-<target>`,
  `build/tools/llvm-mingw-linux` and `build/tools/llvm-mingw-win` are separate, and the toolchain for the running
  host is unpacked on demand. Delete `build/` and `release/` only when moving to another machine/folder: CMake caches
  contain absolute paths. `tools/build3d.sh` and `tools/build-release.sh` notice a CMake cache configured for
  another checkout (or a cached compiler that is gone) and reconfigure from scratch. `deps-mingw64` target libraries
  do not depend on the host.
- Required tools: `cmake`, `ninja`, `clang`/`lld` (the repo toolchain), SDL3 ≥ 3.4, `zlib`, `libarchive`, `unshield`,
  Python 3 with Pillow (and PyYAML for the workflow check), Blender 5.x for model builds, optionally `codegraph`.
  On a Windows host `python -m pip install cmake ninja` provides both build tools and the `.sh` scripts run from
  Git Bash (`sh` is `C:\Program Files\Git\bin\sh.exe`, not on `PATH`); `blender.exe` is not on `PATH` by default
  either. `codegraph` and `glslc` (Vulkan backend) are separate optional installs — without `glslc` CMake prints
  `Vulkan 3D backend off` and the GL path is used. On this Windows checkout `glslc.exe` sits in
  `build/tools/glslc/bin` and is put on `PATH` by the build script and the `windows` preset (turn 331), so the
  backend builds on both hosts.
- **Hidden test run on Windows**: the game `chdir`s into the game folder, so the test profile is the folder passed
  as `GTA2_DIR` (or `RECOMPLAUNCHER_DATA`): junctions `data` and `player` to `%APPDATA%\reG2`, its own
  `gta2_registry.ini` with `[HKLM\SOFTWARE\DMA Design Ltd\GTA2\Debug]` = `skip_frontend = dword:00000001`,
  `mapname = sz:bil.gmp`, `scriptname = sz:bil.scr`, `stylename = sz:bil.sty` (the data has no `style.sty`).
- After cloning run `sh tools/repo/setup_checkout.sh`: it sets `core.hooksPath tools/repo/git-hooks` (the auto-push
  hook is not copied by git), adds the `upstream`/`gta2re` remotes and fetches them. It also prints a reminder when
  `user.name`/`user.email` still have to be set locally (GitHub auth is per machine too).
- **Game data** is not in git and a `GTA2 DATA` folder next to the checkout is not assumed. On first start reG2
  asks for the game folder or installer and copies the data into its own per-user folder (`~/.local/share/reG2/data`
  on Linux, `%APPDATA%\reG2\data` on Windows, `~/Library/Application Support/reG2/data` on macOS). `--data <folder>`,
  `$GTA2_DIR` and `$RECOMPLAUNCHER_DATA` override that; the audit tools and the model viewer read the same variables
  (`tools/_gamedata.py`).
- VS Code: `.vscode/settings.json`, `.vscode/mcp.json` (CodeGraph server), `.vscode/extensions.json` and
  `.github/copilot-instructions.md` travel with the repository; paths in the settings are `${workspaceFolder}`
  relative and the CMake configuration is OS-neutral (`"cmake.useCMakePresets": "always"` → `port/CMakePresets.json`,
  one unconditioned preset per host). The per-user VS Code profile (extensions, Copilot login) is not part of the
  repo and has to be installed on the other machine.

## Game data folder

The repository contains no GTA2 game data and does not assume a `GTA2 DATA` folder next to it. On the first start
the game shows its setup, asks for your GTA2 folder (or installer / disc image) and copies the files into its own
per-user folder, which differs per system:

| system | game folder (contains `data/`) | data folder |
| --- | --- | --- |
| Linux | `~/.local/share/reG2/` (or `$XDG_DATA_HOME/reG2/`) | `~/.local/share/reG2/data/` |
| Windows | `%APPDATA%\reG2\` | `%APPDATA%\reG2\data\` |
| macOS | `~/Library/Application Support/reG2/` | `~/Library/Application Support/reG2/data/` |
| Android | the app's own storage (`.../files/game/`) | `.../files/game/data/` |

The port resolves the game folder in this order (`port/setup/setup.cpp`, `GameFolder`): `--data <folder>`, `$GTA2_DIR`,
`$RECOMPLAUNCHER_DATA`, the current or executable folder when it holds `data/fstyle.sty`, else the per-user folder
above. The tools (`tools/audit/`, `tools/models/modelviewer.py`) read the same variables and per-user folder through
`tools/_gamedata.py`. `--data` accepts either the game folder or its `data` folder. A separate test profile can use
`RECOMPLAUNCHER_DATA=/tmp/adump` with its own registry and data copy.

## Resources (addons)

```
reG2-3D/assets/models/cars/              83 cars (car_NNN.glb) + index.json (tool mapping)
reG2-3D/assets/models/peds/              3 peds (ped_000/158/316.glb) + ped_index.json
reG2-3D/assets/models/objects/           obj_0.glb (phone booth), obj_2.glb (concrete wall block), obj_21.glb (roadblock),
                                         obj_137.glb (crane mast), obj_142.glb + obj_150.glb (crusher),
                                         obj_170.glb + obj_255.glb (traffic lights) and the prop models built by build_props.py
reG2-3D/assets/models/vegetation/        3 trees (tree_0..2.glb), 2 bushes (bush_0..1.glb)
reG2-3D/assets/models/weapons/           11 weapon models (wpn_0..10, one per weapon_type), tools/models/blender/build_weapon.py
reG2-3D/assets/atlases/details.rgba      generated detail textures (bumpers), read by the 3D renderer
reG2-3D/assets/atlases/ped_*.rgba        4 pedestrians' detail tiles (skin, cloth, hair, leather; GL_REPEAT), turn 426
reG2-3D/assets/atlases/veg.rgba          leaf-card sheet, read by the 3D renderer
reG2-3D/assets/specs/cars/               cars.json, car_spec_NNN.json, car_anatomy.json, doors.json, sections_prior.json
reG2-3D/assets/specs/peds/               ped_spec.json
release/release-<target>/assets/         result of `reg2_assets`: models/ (with subdirectories) and atlases/ next to reG23D
<game folder>/addons/                    optional copy of models/ and atlases/ next to the game's data/ folder
```

The loader reads `assets/` next to the binary, or `addons/` next to `data/`; absent = the game works as before
(2D sprites). Authoring atlas pages (`car_body*`, `ped_stand*`, `*_lie*`, `car_door*`, `damage*`, `code_obj*`,
`map_obj*`, `font*`, `user*`) and rectangle manifests are generated from game data via `REG2_3D_DUMPATLAS` +
`tools/atlas/build_atlases.py` and are not kept in the repository (`assets/atlases` ignores everything except the two
tracked `.rgba` runtime sheets). A reG2 installation keeps its game data in its own `data` folder, so run the dump
from there (`reg2 --data <reG2>/data`).

The **player** frame sheet (for viewing / model visualisation, not loaded by the game) is made by
`python3 tools/atlas/player_atlas.py --sty ste.sty --scale 8` — sprites and the ped remap palette straight from the
style file (`ste.wil.bil.sty` share the sprite pages, only the district palettes differ; a bare name is looked up in
the game data folder), or `--dump /tmp/gta2-atlas` (pixels straight from `REG2_3D_DUMPATLAS`), or
`--atlases "$GTA2_DIR/addons/atlases"` → `assets/player-atlas/` (`player_native.png`, `player_labelled.png`,
`player_anims.png`, `manifest.json`; the committed sheets are the ×8 run): 158 frames of the `character_1` block
(`ped` indices 158..315) **in remap 25 (`ped_remap_player`) — the player's outfit, black T-shirt with bare arms**;
remap 0 is the same character in long sleeves (`--remap -1` keeps each sprite's own palette), and the `user` sprites
are the HUD. The block's patches are animations (`offset` = start, `mAnimationFrame` = frame), direction is rotated
by the engine (`Sprite::mRotation`) — there is no 8-direction grid.

**Every pedestrian: `tools/atlas/ped_atlas.py --sty ste.sty --out <dir>`** (turns 729-731). It writes:
- `atlas_ped_all.png` — the **one common atlas**: the top strip is all 53 looks (remap 0..52, standing frame +53)
  for the three bodies (`civilian_0` 0, `character_1` 158, `cop_2` 316, remap 25 framed in yellow = the player);
  below it the states/animations grouped from `Char::UpdateAnimState` (`ATLAS_SECTIONS`), every row shown for the
  three bodies side by side with the offset over each frame (`+N`); `atlas_ped_all.md` is its description (blocks,
  the state table with code references, notes, look names).
- `hero/` — `character_1` in remap 25 (`ped_remap_player`) at ×8: `hero_native.png` (pixel-equal to
  `assets/player-atlas/player_native.png`), `hero_labelled.png`, `hero_anims.png`, `manifest.json`.
- one folder per body block — `civilian/`, `character/`, `cop/` — with `*_native.png`, `*_labelled.png` (×4),
  `*_anims.png` (×4: one row per run of `ANIMATIONS` plus `unused_runs()` — 98..114, 131..134, 141..142, 149..150,
  25 frames no state references), `manifest.json` (`frames`, `nativeFrames`, `animCells`, `unusedRuns`, `looks`),
  `looks/remap_00..52.png` (all 158 frames in every one of the 53 ped remap palettes: `PALB` set 3 holds 53, 0..26
  the named `ped_remap_enum` looks and 27..52 the block palettes the game hands out as `mRemap`) and
  `looks_sheet.png` (the standing frame of every look, labelled).
- The animation table (`ANIMATIONS` in `player_atlas.py`) was rewritten from `Char::UpdateAnimState`
  (`Source/char.cpp:701-1666`) in turn 731: `Walking_0` 0..7 (weapon 37..44, `mCharState == 0` 143..148), `Running_1`
  8..15 (weapon 45..52, `mCharState == 0` 135..140), `Standing_2` 53..56 (attacking / `Unknown_3` 139, smoking
  57..64), `Punching_4` 115..122 / 123..130, `Jumping_5` 16..24 (frame 8 lands on +23), carjacking 24..27 (frames
  0..3), 32..35 (4..7), 28..31 (9..12, pulling the driver out; and exit 4..7), `Exiting_Car_7` 33..36 played
  36, 35, 34, 33, `Getting_pulled_out_of_car_8` 36, knocked down 65..72 / 73..80, falling 81..97, lying +72 / +80 /
  +156 / +157, `Charred_Corpse_21` 155, `Electrocuted_17` 151..155; reusing `bDoorOffsetLarge` plays the walking
  frames 0..7. The earlier list (19..26 "carjacking A", 24..31 "carjacking B") was wrong about those runs and
  counted 32 as unused. `assets/player-atlas` was regenerated with the new list and `player_atlas.py`'s default
  `--out` now points at the repository's `assets/player-atlas` (it resolved to `tools/assets/...` before).
- `player_atlas.py`'s `load_style` / `build_sheet` / `build_anim_sheet` take a `base=` block argument (default
  `PLAYER_BASE`); the generator reads the sprite pages with numpy (`SPRG` index array -> 256-entry LUT per palette)
  and runs in ~3.5 s.

**Weapons and pickups: `tools/atlas/weapon_atlas.py --dump <dir> --out <dir>`** (turn 736). One atlas of the HUD
icons beside the animated pickup sprites, from `REG2_3D_DUMPATLAS` (`atlas_user`, `atlas_code_obj1`, palette `p2`):
`atlas_bron_pickupy.png` (1432×3628) + `atlas_bron_pickupy.md` (tables with code references) + `.json` (every placed
rectangle and the mappings). Weapon HUD icons `user_<85+ammo_idx>` (`DrawAmmo`, `Source/Hud.cpp:3258`) for
`weapon_type` 0..10 and the car weapons 15..23; pickup sprites `code_obj1` objects 200..210 (`weapon_type` 0..10)
and 215..218 (15..18), 8 frames each, `mNextFrameMax` 4; powerup HUD icons `user_<141+powerup_idx>`
(`DrawPlayerStatsHelper`, `Hud.cpp:3308`) for the art that exists (3, 4, 6, 7, 8, 9, 11); pickup sprites 228..240
(`power_up_indices` 0..12), 8 frames, `mNextFrameMax` 3. The base sprite of every object is the running sum of
`mNumSprites` over `gCodeObjectTemplates` (`Source/ObjectDefinitions.cpp:827`, 126 templates / 552 sprites);
`HandlePickupCollision` (`Ped.cpp:2390`) maps `model - 200` to `weapon_type` and `model - 228` to `power_up_indices`.
The placeholder letters in the sprite banks (weapon types 11..14 / 24..27 = `user_096..099` L M N O and
`user_109..112` J K L M; HUD icons of Multiplier/ExtraLife/Health/CopBribe/Respect/InstantGang = A B C F K M and
`Unused_13..16` = N O P Q; pickup objects 211..214, 219..227, 241..244 = L M N O / E..M / N O P Q) are the original
DMA placeholder art for slots that never got real art; the engine draws whatever sprite sits under the index, so
they appear only when a script or debug reaches those slots (`Unused_13..16` = one-tick timer from
`CollectPowerUp`'s `default`; `SelectNextOrPrevWeapon` stops the on-foot list at `car_bomb` 15). The atlas skips
them by default; `--placeholders` draws them (1432×4172) and the description has the note "Litery-placeholdery —
ciekawostka".

## Model textures: game sprites through plan UVs

A model carries no textures or images in `.glb`: the top surfaces of cars and characters sample the original game
sprite through plan UVs (the car's sprite sheet built from the game's own sprite texture; the shipped runtime sheets are
`veg.rgba` for leaves and `details.rgba` for bumpers), while the sides, wheels, glass and steel parts get
material colours from the specification table (the same slots the game uses to paint sprites). Rebuilding a model
from an existing spec does not require atlases; to re-measure sprites (`tools/cars/cars.py`, `tools/models/modelsheet.py`)
you need to generate the authoring pages with the command:

```sh
REG2_3D_DUMPATLAS=/tmp/gta2-atlas ./reG23D          # dump the pages from the game
python3 tools/atlas/build_atlases.py --dump /tmp/gta2-atlas --out "$GTA2_DIR/addons/atlases"
```

### Ped clothing: layers and looks

The pedestrian model (`tools/models/blender/build_ped.py`) has **all clothing layers at once** — the renderer draws
only those that the given look's outfit wears (`Instance::mOutfit`, `PedOutfitBits` bits in `models3d_draw.hpp`;
filter `PedWears`):

| material (layer) | outfit bit | colour slot |
| --- | --- | --- |
| `ped_sleeve_long` / `ped_sleeve_short` / `ped_skin_arm` | no `kPedShortSleeves`+`kPedBareArms`+`kPedJacket`+`kPedRolledSleeves` / `kPedShortSleeves` / always | `sleeve` / `sleeve` / `skin` |
| `ped_sleeve_jacket` | `kPedJacket`, hidden by `kPedRolledSleeves` | `vest` (outerwear) |
| `ped_sleeve_rolled` | `kPedRolledSleeves` (jacket sleeves rolled below the elbow, forearms bare) | `vest` (outerwear) |
| `ped_jacket` | `kPedJacket` (shell + collar + lapels + back yoke, turn 728) | `vest` (outerwear) |
| `ped_zip` | `kPedJacket` (front zip, pull, chest zip pocket) | `gear` |
| `ped_vest`, `ped_vest_strap`, `ped_vest_pouch` | `kPedVest` | `vest` (outerwear) |
| `ped_collar`, `ped_placket`, `ped_button` | no `kPedShortSleeves`+`kPedBareArms`+`kPedJacket` (a button shirt's collar, placket and buttons) | `shirt` / `shirt` / `gear` |
| `ped_collar_crew` | any of `kPedShortSleeves`, `kPedBareArms`, `kPedJacket` (the T-shirt's crew neck) | `shirt` |
| `ped_watch`, `ped_watch_face` | `kPedWatch` (left wrist) | fixed (`gear` strap / steel dial) |
| `ped_belt`, `ped_pouch`, `ped_holster`, `ped_gloves` | `ped_belt` always; the rest `kPedDutyBelt` / `kPedGloves` (rear pouches, pistol grip and lower thigh strap, turn 728) | `gear` (new) |
| `ped_shoes_low` / `ped_shoes_boot` | no `kPedBoots` / `kPedBoots` (boot laces are in `ped_shoes_boot`) | `shoes` |
| `ped_pants_pocket` | `kPedCargoPants` (bellows pocket + flap) | `pants` |
| `ped_helmet` | `kPedHelmet` (and it hides `ped_hair_0..8`) | `vest` (the shirt in dark leather) |
| `ped_cig`, `ped_ember` | `Instance::mSmoke > 0.01` (a smoking body, turn 451) | fixed: white paper, orange ember |

Outfit and palette are chosen by `port/3D/ped_looks.hpp` (`PortPedLooks::Of(blockBase, remap)` — body block
0/158/316 + look `ped_remap_enum`): player (block 158, look 25) = the leather-jacket look of the reference sheet and
render (`docs-3d/reference/hero-leather-jacket.png`, `hero-leather-render.png`, turn 728): `kPedJacket |
kPedRolledSleeves | kPedDutyBelt | kPedBoots | kPedCargoPants | kPedWatch | kPedAuthoredColours` (black leather
jacket zipped to the chest and open in a V over the white T-shirt, sleeves rolled below the elbow, dark cargo
trousers, duty belt with pouches and drop-leg holster, black boots, watch on the left wrist; palette
`kPlayerColours`), police (looks 0..3) and army (4) = duty belt, boots, vest, helmet, "short sleeve" looks = short
sleeve (with the crew neck and without the placket/buttons), and the civilian jacket looks — zaibatsu (8), russian
(10), yakuza (13), mugger (17) = `kPedJacket | kPedBoots` (long jacket sleeves), redneck (5, 6), fireman (14, duty
belt), medic (16) and prison uniform (22) = boots. Colours of the other looks are sampled by `ReadPedLook` from frame
0 of the sprite **of its own block** (not sprite 0 of the type); when the sleeve band is pure skin, the sleeve gets
the skin colour (`kPedBareArms`). The helmet is the steel-pot dome the model carries (turn 422) — a helmet hides the
hair styles (their shells would come out through the dome), the brows stay. Preview of one solid without the game:
`tools/models/render_model.py assets/models/peds/ped_158.glb`, and in the game
`REG2_3D_TESTMODEL=0 REG2_3D_TESTPEDMODEL=316 REG2_3D_TESTPED=<remap>` (`TESTMODEL` picks by addons index, the index
of `ped_316.glb` is 93; `TESTPEDMODEL` picks the ped model by its number; `REG2_3D_TESTHAIR/TESTBEARD/TESTFACE` pick
the variant on the test body).

**Cloth, skeleton and prone poses (turn 225).** The model shader has a new uniform `uCloth` — the detail of the
pedestrian's garments, skin and hair; since turn 426 the patterns are the renderer's own tiling textures (see below),
`uCloth` only says how strongly the sampled texel modulates the palette colour (1 for shirt/pants/sleeve/vest/gear,
0.6 for shoes, 0 where no tile is bound). The skeleton has **27 bones** (turn 230: `Spine3` between `Spine2` and `Chest`, `Neck2` above `Neck`,
`Hip.L/.R` between `Pelvis` and `Thigh`; the torso split into four lofts, the thigh's upper ring on `Hip`, the
neck's upper ring on `Neck2`), and the shader takes `uBones[32]`. A fall has direction and pose: `Instance::mProneDir`
(0 face down, 1 on the back) and `mPronePose` (0 symmetrical spread, 1 twisted), `ProneAnim` raises the arms above
the head with elbows out and spreads the legs the way the `+72`/`+80`/`+156`/`+157` sprites draw them;
`frame3d.cpp` reads the direction from the ped's **own sprite** (offset in the block), and during fall frames from
`mAnimationState` (`Knocked_Down_Hit_Front_15` → backward, `Hit_Behind_16` → forward), with progress from the game
frames. Test: `REG2_3D_TESTPRONE=<fall>[,<0|1 back>[,<0|1 twist>]]`.

**Armed walk/run and the fall (turn 413).** The two-handed gun hold is two solved poses (`kTwoHandCarry` /
`kTwoHandAim` in `JointAnim`, blended with `attack`): the right arm crosses to the body's centre and the left palm
sits on `wpn_1`'s fore-end (~1.3 cm), the barrel -17..-21° carry and level when aiming. The shoulders rotate back by
the chest's forward lean (`0.09·amp + 0.45·run + 0.11·attack`) — both shoulders share one axis, so the whole arms +
gun assembly rotates rigidly and the pitch no longer drops into the pavement during a run. The shader's prone block
runs for `abs(uProne) > 0.001` (negative `uProne` = on the back used to skip the turn entirely, leaving the body
standing), the lift is per direction (face down over the toes, on the back over the heels then the back) and
`ProneAnim(name, t, pose, dir)` leans the limbs to the ground side (all four lying poses rest within 1.2 mm).
`build_ped.py` puts a ball on the UpperArm joint (weighted to the arm bone) so a sprawled arm stays attached to the
shoulder cap. `pedpose.py` has `walk1/run1/walk2/run2/prone` and `--weapon-model`.

**Turn 447: the hold re-solved, and the gait made less mechanical.** The two-handed hold grew a fifth key per arm
— `{twist, roll, lean, elbow, wrist}`, `kTwoHandCarry` / `kTwoHandAim` in `JointAnim`, applied through the new
`MatArm(twist, roll, lean)` (`Rz·Rx·Ry`: the twist about the limb's own axis first, then the swing). Without it
the weapon came up canted 45° in the carry and 63° in the aim (its sights on their side); `kTwoHandCarry` /
`kTwoHandAim` are re-solved with `tools/models/pedpose.py` against the rig's own reach so the left palm sits on
every long gun's `SUPPORT` point (error 5 mm), the barrel is level to 1.5° when aiming and the gun top to 12–16° of
vertical, the fist at chest height for the aim and lower and closer in the carry. The one-handed pistol hold is
unchanged (its aim was already level to 2° and upright to 8°).

The walk was a set of pure sines: `stride = sin(leg)` spends half the cycle on each leg, so the legs read
metronomic. Now `SkewStride(leg) = sin(leg + 0.22·sin(leg))` — the swing (the leg coming back round) is quicker
than the stance, as a real step is — the arm swing trails its own leg by 0.16 rad
(`armStride = -SkewStride(legPhase - 0.16)`, which is what separates a body that walks from a puppet that
ticks), the pelvis roll and the spine/chest counter-roll are a quarter cycle out of phase with the old code (they
were a plain `sin`, so the hip hiked at the heel strike instead of dropping during the swing: the pelvis roll is
now `-0.055·amp·cos(phase)`, the spine joints counter-roll `0.04/0.04/0.07·amp·cos` and the chest `-0.12·amp·cos`,
neck2/neck/head `0.015/0.03/0.05·amp·cos`), and the pelvis gains a lateral sway (`-0.0042·amp·cos(phase)` — the
body drifting over the foot that carries it).

**Turn 451: the barrel on the crosshair, the shot out of the barrel.** Two things the look of a firefight came down
to — where the gun points, and where the flash appears.
- *Aim.* The two-handed hold gained a sixth key per arm, `wrist_yaw` (the `Hand` joint's own `Rz`: it swings the
  muzzle left and right without moving the arm), and `kTwoHandCarry`/`kTwoHandAim` were re-solved so the aim pose
  points the barrel **straight along the body's facing — at the crosshair**: pitch +0.2°, yaw +1.5°, the gun upright
  to 2.6° (was pitch +1.5°, **yaw +13.8°**, cant 12.4°), the left palm 12 mm from the grip point with the fist one
  centimetre clear of the vest. The carry holds it low, muzzle 19° down. Three gait terms were what swung the
  barrel off the target while walking: the **chest** now takes back the yaw and the roll the hips and the three
  spine joints put on it at the aim (`gunAim = attack` for a gun: `yaw += 0.07·amp·stride`,
  `roll += 0.025·amp·cos(phase)` — a twisting chest swept the barrel ±5° per step), the step's sway at the
  **shoulder** is cut to 40 % when aiming (`0.03·amp·sin(...)·(1 − 0.6·gunAim)`), the **pistol** arm's carry height
  and bob go out as it comes up (`0.05·amp·(1 − attack)`, `bob·(1 − gunAim)`) and the **wrist lag** fades
  (`(1 − gunAim)`). Measured: two-hand aim standing 0.2/1.5 (pitch/yaw), walking 0.7/1.6, running 0.7/1.9; pistol
  aim standing −2.3/+0.3, walking −1.6/+0.4 (was **+10.4/−4.3** — the wrist lag was 5.6° of it and the arm bob the
  rest).
- *Muzzle.* The shot's flash sprite (`HideSprite`, particle frames 197..204) is again placed at the gun's own
  muzzle instead of a guessed spot 7 cm off the body's centre (`-0.07, 0.02, +0.16` above the floor). The renderer
  now records where each drawn body's weapon ends: `Instance::mSource` (the game `Sprite*`, passed as the new
  `AddPed(..., pSource)`), the muzzle point of a weapon model = the centre of its furthest vertices along −Y (cached
  per model, `WeaponMuzzlePoint`), carried by the hand matrix and the instance transform in `PedMuzzleRecord`, kept
  in a 64-slot ring for 3 frames. `PortModels3DDraw::PedMuzzle(pSource, xyz)` looks it up; `frame3d.cpp` finds the
  shooter of a flash by its particle (`gParticle_4C_Pool`: `mpOwnSprite == p` → `mpSprite`) and places the star at
  the muzzle (15 % larger there), falling back to the old offset when a sprite stands in for the body. The gun
  smoke and the casings (`port/src/gun_fx.cpp`, `Muzzles()`/`EmitPuffs`) start at the same muzzle
  (`Muzzle::mHeight`), so the puff rises from the barrel and not from the shooter's belly. `REG2_3D_TESTMUZZLE=1`
  draws the shot flash at the test body's recorded muzzle (the same call the real branch makes).

**Cigarette and the smoking hand (turn 451).** `Char_B4_state::Smoking_35` has always driven an arm raise, but the
hand stopped **8 cm short of the face** and there was nothing in it. `build_ped.py` now carries a cigarette in the
right hand — `ped_cig` (a 26 mm paper tube, 1 mm radius, 16 mm of it out past the knuckles) and `ped_ember` (its
lit 2.5 mm end) weighted to `Hand.R`; `PedWears` draws them only while `Instance::mSmoke > 0.01` (the renderer's
smooth smoke value), so a non-smoker carries none. The drag pose is a solved table, `kSmoke` (in `JointPose`, the
same `{twist, roll, lean, elbow, wrist, wrist_yaw}` layout as the two-hand hold), bringing the **tip** of the
cigarette onto the mouth to 0.1 mm with the elbow out and clear of the chest (the old pose was the guess
`roll 0.44 / lean 0.30 / elbow 2.05 / wrist 0.30`). The game's eight frames hand the arm a triangle 0..1..0; a new
per-body `PedAnimState::mSmoke` eases it at 10/s so the hand comes up to the lips and drops again instead of
stepping through stills. `REG2_3D_TESTSMOKE=<0..1>` poses the test body smoking (at 1 the cigarette is at the
lips). Peds 11 844 tris (45 materials).

**Standing bodies breathe (turn 447).** `JointAnim` takes `idle` (seconds, the wall clock offset per body from the
sprite address) and `still = clamp(1 − 2.2·amp − run)`: chest and spine lean ±0.014 rad at ~0.2 Hz, the pelvis
rolls ±0.014 and shifts ±1.6 mm at ~0.14 Hz, the neck and head look about ±0.05 rad at ~0.05 Hz, the hanging arms
drift ±0.02 rad and the forearms ±0.03 with the breath. A standing pedestrian used to be a statue.

**Aim, guard and punch ease in (turn 447).** `frame3d.cpp` keeps a small per-body state (`PedAnimState`, 64
slots, keyed by the sprite, recycled after 120 frames — it replaces the 32-slot `RecoilState`): `mAttack` (the
game's `bAttacking` is on or off; the pose rises to the aim in ~0.1 s and drops in ~0.15), `mGuard` (0..1, the
fighting pose raised and lowered — it is 1 for the whole of `Punching_4` and settles after it), `mPunch` (the
game's eight still frames carried into each other at 16/s). `JointAnim` is now a wrapper: `JointPose(...)` is the
ordinary body (or the fighting pose when `punch >= 0`) and the wrapper blends the fighting pose over it by `guard`
with `MatBlend` (element-wise mix of the rotations, Gram-Schmidt back to a rotation, translation mixed straight —
an nlerp). Before this the arms snapped from the walk into the guard in one frame and the punch stepped through
eight discrete poses. `AddPed(..., float idle, float guard)` carries both; `REG2_3D_TESTPUNCH` sets guard 1 so the
pose test still shows a punch.

**Skin weights (turn 409).** `build_ped.py` no longer pins each vertex to one bone: `chain_weights` blends adjacent
bones over a band around each joint (`torso_weights` ±7 mm through Pelvis→Spine→Spine2→Spine3→Chest, `neck_weights`
±10 mm, `arm_weights` ±24 mm UpperArm→ForeArm→Hand, `leg_weights` ±20 mm Hip→Thigh→Calf→Foot), and the shirt,
placket, vest, pouches and webbing all read `torso_weights(y)` so the layers move together. The GLBs export 2–3
influences per vertex (the shader blends 4); rest-coincident rings stay together through walk/run/punch/jump
(worst separation 26.1 mm → ~0). Hidden fan caps at joined loft ends are not built (8168 → 7902 tris per ped).
`tools/models/pedpose.py` filters the model like the renderer (`--hair/--beard/--face/--outfit/--all`, default is the
plain body) and shades with posed vertex normals (`modelsheet.render_view(..., vertex_normals=...)`).

**Shoulder ball (turns 413, 414).** Each arm carries one ball centred on the UpperArm joint and weighted to
`UpperArm` (`skin_arm` 0.0126·girth, both sleeves 0.0138·girth, scale (1.00, 0.88, 0.98)): a rotation about the
joint leaves it in place, so the shoulder and the swinging arm never open a gap — the 60° lying sprawl used to show
11.6 mm of it. Since turn 414 it is the only sphere there: the old chest-bone `Shoulder` cap (three variants × two
arms) read as a second puff and split from the arm ball when the arm swung, and the sleeve's top ring (0.0128·girth)
now matches the ball so the deltoid blends into the sleeve.

**Shoulders and hands (turn 481).** The ball on the `UpperArm` joint is gone: each arm is **one loft** whose first
rings sit inside the shirt's shoulder shelf and swell over the joint into the arm's own ring 18 mm below it
(`deltoid(scale)` in `build_ped.py`; rings inboard of the joint / below it / half thickness / z half breadth:
(0.0215, 0.0022, 0.0040, 0.0052) → (0.0172, 0.0030, 0.0076, 0.0092) → (0.0110, 0.0064, 0.0108, 0.0118) → (0.0055,
0.0104, 0.0128, 0.0132) → (0.0020, 0.0146, 0.0140, 0.0136), then 0.0145·girth at −18 mm; the skin arm is the same
loft at 0.905). The old ball stood 10 mm above the shelf (top 0.3171 vs 0.3076) with a 7 mm gap to the torso
(shelf 0.0420, ball's inner edge 0.0489). The upper rings carry blended weights — `Chest`/`Shoulder`/`UpperArm`
0.70/0.30/0, 0.40/0.40/0.20, 0.10/0.35/0.55, 0/0.15/0.85, then `UpperArm` 1.0 (the **Shoulder** bone now deforms
the mesh) — so the shoulder rolls over the joint; the first ring is at y 0.3034 ± 3.7 mm, under the shelf, and
capped. `SHIRT_PROFILE`'s top two rings widened 0.0480 → 0.0500 (`torso + 0.062`) and 0.0442 → 0.0474 (`+0.072`) so
the shelf reaches the arm. Hand rings are `(point, half thickness, 1.0, z half / thickness)` because a tilted
ring is scaled by its radius in its own plane and by `depth` along z.

The hand is a flattened **palm** (half thickness 0.0034 = 2.9 cm, half breadth 0.0088 = 7.4 cm, from the forearm's
end ring down to the knuckle row at wrist − 20.4 mm, skin at |x| 0.0646 — inside the grip's outboard face), **four
fingers** (8-station lofts, roots in the knuckle end, round the grip's underside at y 0.1531 and up its inboard
face at |x| 0.0565, tips curling onto the grip's top corner; z centres 0.0046 + (k − 1.5)·0.0042) and a **thumb**
(5 stations, palm's front edge over the grip's front-top corner to its inboard side). The grip channel every weapon
uses is |x| 0.0584..0.0656, y 0.154..0.170, z −0.002..0.014 (`build_weapon.py`). The fingerless gloves are now a
shell with the palm's rings +1 mm. The old hand was a cone 18.6 mm thick in x and 14.8 mm across z with a box for
a thumb. 11844 → 13140 tris per ped.

**Finger bones (turn 489).** Each hand has ten more joints — `Index1/2`, `Middle1/2`, `Ring1/2`, `Little1/2`,
`Thumb1` and `Thumb2` (proximal and distal), chained off `Hand.L`/`Hand.R`: 27 → **47 bones** (`tools/models/peds.py`
`_finger_bones`, `spec["bones"]`, `ped_spec.json` re-dumped). They sit on the rest pose's grip curl at the finger
lofts' own ring centres — knuckles at |x| 0.0674, y 0.1574, middle joints at |x| 0.0578, y 0.1548, fz = 0.0046 +
(k − 1.5)·0.0042, thumb from (0.0680, 0.1740, −0.0028) to (0.0632, 0.1700, −0.0050). `build_ped.py` weights each
finger ring (Hand → `<Finger>1` → `<Finger>2`, blending around the knuckle and the middle joint; the thumb likewise
through `Thumb1`/`Thumb2`). The skinning palette grew 32 → **48**: `uBones[48]` in `models.vert.glsl`,
`kMaxBones = 48` (`vk_models.hpp`), `mBones[48]` in `vulkan3d/model_frame.glsl`, `uBoneLocs[48]`, `bones[48 * 16]`
and `BuildBones`'s `global[48][16]`; 64 was rejected because the vertex shader already uses ~48 vec4 of uniforms and
64 mat4 is the entire 256-vec4 floor. `JointPose` computes `fingerOpen` (0 shut … 1 flat hand): 0 on a gun, 0 at a
punch, `0.10 + 0.95·pExt` for the releasing throw hand (shut while carried), `0.55·(1 − smoke) + 0.16·smoke` on the
cigarette hand, 0.55 on a bare hand. Fingers rotate about **z** — proximal `1.35·open`, distal `1.75·√open` (the
distal sheds its ~104° rest curl first), negated on the left hand; the thumb opens about **x** (`0.85·open` /
`0.55·open`). `ProneAnim` adds 0.30 rad of slack, `JumpAnim` uses the 0.5-open angle; `tools/models/pedpose.py`
mirrors the same numbers. 1128 vertices carry finger weights, 13140 tris per ped. **Turn 600 (pedpose only):**
`pedpose.py` opens the four fingers per finger (`FINGER_OPEN`: index 1.00, middle 0.94, ring 0.84, little 0.70 of
`finger_open`) and opposes the thumb across the palm about z (`THUMB_OPPOSE` 0.30 rad, sign mirrored on the left
hand); its new `smoke` action shows the cigarette drag (the tip measures 2.6 mm from the mouth seam in `SMOKE_POSE`).
The engine's `JointPose` mirrors the same values since turn 606: per-finger opening shares 1.00 / 0.94 / 0.84 /
0.70 before the proximal/distal curl, and the thumb's x opening `fingerOpen·(distal ? 0.55 : 0.85)` composed with
its opposition about z (`0.30·fingerOpen`, sign mirrored on the left hand, `MatMultiply(rx, rz, out)`).

**Hair detail and the rebuilt hand (turn 547).** `hair_cap` takes `comb` (ridges round the head:
`1 + comb·(0.72·cos(n·a + φ) + 0.28·cos((2n + 1)·a + 1.3 + φ))`) and `rip` (a ragged hairline) with `skull_pt` as the
shared point; `hair_tuft` (a 12-tri pointed blade) and `hair_lock` (a tapered loft) build the mohawk crest (11
spikes over a low ridge), the ponytail's three locks, the mop's 9 hanging fringe locks and two side locks, the
face-framing locks of the long style; the flat cap gets a `hood()`-swept curved visor and a button, the afro 14 lobes
in metres round the crown, the beanie a separate 3-row ribbed cuff band rolled to the skull and a top knob, the short
crop sideburns. Per ped `ped_hair*` 2632 → 5178 tris. The hand: 8-ring `PALM` (sides 12, cap at the knuckle row) with
four knuckle bumps and a thenar pad on the `Hand` bone, fingers a **15-station** loft (the knuckle on station 2 and
the PIP on station 8, the joints `peds.py` `_finger_bones` uses), the thumb 9 stations, the glove shell the palm's
first six rings + 0.9 mm. The finger weights are graded over four rings each side of each joint
(`FINGER_WEIGHTS`, (hand, `<Name>1`, `<Name>2`): 1/0/0, 0.85/0.15/0, 0.55/0.45/0, 0.15/0.85/0, 1, 1, 1, 0.80/0.20,
0.50/0.50, 0.20/0.80, then `<Name>2`) — one 50/50 ring at the joint pinched the open finger into a diamond
(`cos(θ/2)` wide). `ped_skin` 1956 → 3600 tris, `ped_gloves` 200 → 288, finger-weighted vertices 1128 → 1998; whole
ped 13140 → 17418 tris.

**Lips (turn 415).** A loft's `depth` squashes the section across the path and `width` front to back, so the
turn-414 lips (`depth=0.34`) were two 0.8 mm tall ridges standing 1.2 mm off the face, and their column paths stayed
4.8 mm apart all the way out: the upper and lower lip never touched and the mouth corners were an open gap. Now each
lip's path climbs/falls to the seam line at the corners (`seam_y + dy·(1 - t**1.8)`, `seam_y = -0.0182`, upper
`dy +0.0015`, lower `-0.0016`), the radius is the lip's own height (upper `0.048 s`, lower `0.056 s`) with
`width=0.55` giving only the protrusion, so the two tubes touch along the whole seam and meet in a corner; the seam is
one tube in the crease. The seam is **per face shape** — `ped_seam_f0..2` (the renderer's `PedPartOf` reads the
`_f<N>` suffix, `modelsheet` colours it `ped_seam`) — because the shared `ped_hair` seam of all three shapes left the
widest shape's seam sticking out past the narrower shape's lip corners as a dark whisker.

**Vest, straps and the rolled sleeve (turn 416).** The vest's chest edge sits at `torso + 0.052` (just under the
sleeve balls) and the carrier is the shirt plus `VEST_SLACK = 0.0026` at every ring; both edges roll in onto the
shirt (`0.0004` slack, `0.980`/`0.970` shrink) instead of tucking rings inside it — the old hem ring and collar line
were hidden in the shirt and the straight top ring crossed the shirt's shoulder shelf. The shirt's placket now lies
`1 mm` proud (inset `0.0020`) and the buttons `~2.1 mm` (z scale 0.22), both under the vest's 2.6 mm, so neither turns
up through the carrier. The shoulder straps are `shoulder_strap()`: a band wrapped column by column on the shirt's
own surface (`shirt_surface` / `shirt_normal` — the ellipse section and its gradient), up the chest, over the shirt's
shoulder shelf (its top ring at `torso + 0.072`), down the back; 3 columns, `lift` `0.0036·girth` on the centre and
`0.0028·girth` on the edges, both ends stop inside the vest 2 mm below its chest edge so they come out from under
it. Centre `0.0358·girth`, half width `0.0054·girth`: beside the collar (`0.0268·girth` at its base, tightened from
`0.0298`, now standing on the shelf instead of 2.5 mm under it) and inside the shelf's rim (`0.0442·girth`, 0.0474
since turn 481). Pouches
and the back webbing (now at 0.242 / 0.258 / 0.274) read `VEST_SLACK`. The short sleeve's turned hem is a fold that
starts 2 mm **above** the sleeve's end and `0.8·girth` mm wider (`cuff_y + 0.010`, `0.0150→0.0158→0.0150→0.0134`
girth, sleeve end `cap=(True, False)`), wrapping the sleeve's end: before, the hem began 2 mm below the sleeve's end
and only 0.4 mm wider and the slot left all round the arm showed the skin.

**Trousers, waistband and belt (turn 425).** The waist was two independent ellipses: `SHIRT_PROFILE` (a hem at
`pelvis - 0.005`) and a single `PANTS_PROFILE` loft from `pelvis - 0.045` to `+0.022`, and the trousers' ellipse
(0.0452 half width) was **narrower than the thigh tubes at the sides** (hip ± 0.0259 + 0.0248 → 0.0507) while its
bottom disc lay below them and wider than the crotch — the surfaces crossed. The belt's rings (0.0435 / 0.0424) sat
inside the trousers (0.0454) at the lower ring and exactly on its top ring (0.0445) at the upper one.
Now: the shirt is **tucked** — `SHIRT_PROFILE` starts at `pelvis + 0.012` inside the waistband (0.0374, hidden) and
its first visible ring is at `pelvis + 0.022` (0.0392). The trousers are `trouser_shell()`: below the hip line every
ring is the **union of the hip ellipse and the two thighs' own sections** (`thigh_radius` — the same 0.0248 / 0.0236 /
0.0200 rings the leg lofts use, 0.94 depth, `TROUSER_MARGIN 0.0018·girth`) sampled at 14 angles, with the crotch a web
ellipse narrowing to `CROTCH_HALF (0.0220, 0.0205)` at `pelvis - 0.045`; above the thigh's top ring the leg sections
shrink into the hip ellipse over 20 mm (`thigh_shrink`), so the side of the hip is one surface. The waistband's top
edge stands 2.5 mm proud of the shirt and rolls back under it (`PANTS_PROFILE` 0.0416 at `pelvis + 0.022` → 0.0372
at `+0.024`, open top). The weights blend from `leg_weights(side)(y)` (the thigh loft's own weights at that height,
so a trouser leg and the thigh inside it move as one) to `torso_weights(y)` at the waistband over `THIGH_TOP_Y` ..
`WAISTBAND_Y` (4 influences on the 12 centre-line crotch vertices). The belt is `belt_ring(y) = pants_section(y) +
2.2 mm` at `pelvis + 0.006 / + 0.019` (2.3 mm proud at both rings), and the buckle, the duty-belt pouches, the cargo
pockets and the holster are placed on `trouser_half_width(y)`. Ped GLBs 11566 → 11804 tris.

**Detail textures on the renderer's side (turn 426).** The skin pores, cloth weave, hair strands and leather grain
used to be calculated in the fragment shader from the vertex's model-space position. They are real textures now, made
by `tools/atlas/detail_textures.py` next to the bumper sheet and loaded by the renderer:
`assets/atlases/ped_skin.rgba`, `ped_cloth.rgba`, `ped_hair.rgba`, `ped_leather.rgba` — 4 tiles, a grey multiplier
around 1, tileable (periodic value-noise lattice) and loaded with **GL_REPEAT**
(`PortMipTexture::Load(gl, path, repeat)`; Vulkan: `PortVkModels::kDetailRepeat` + `mModelRepeatSampler`). The ped
model carries the uv that addresses them: `build_ped.py` writes a `UVMap` layer by box mapping each face from its
dominant normal axis at one density, `UV_DENSITY = 16` tiles per metre, **256×256** since turn 547 (one tile = 6.25 cm of the body, about 26 cm of a
1.75 m ped, so a texel is a millimetre; the 64-texel tiles of turn 426 stayed inside 0.86–0.996 and read as flat
colour): cloth is a plain weave of 4-texel yarn with the top yarn's crown lit (0.796–1.0, mean 0.903), hair is
strands every 4 texels in clumps 32 texels across (0.663–1.0), leather is 4-texel pebbles on a jittered lattice
(0.765–1.0), skin pores over creases and mottling (0.929–1.0). Hair faces (`ped_hair`, `ped_hair_0..8`) take the
tile's `v` along the model's up axis and `u` across the face, so the strands fall down the head on the crown and the
fringe too. `models3d_draw.cpp` (`sPedDetail`, `PedDetailTile`) binds the tile per draw range to `uDetail` (unit 11) by
`PedSlot`: 0/1/5 shirt-pants-sleeve → cloth (uCloth 1), 6/7 vest-gear → leather (1), 4 shoes → leather (0.6),
2 skin → skin (1), 3 hair → hair (1); a missing tile leaves `uCloth = 0`. The shader is one line —
`if (uCloth > 0.001) albedo *= mix(vec3(1.0), texture(uDetail, vUv).rgb, uCloth)` — and the three procedural
branches (hair strands, skin folds/veins, cloth weave/panels/stitches) are gone. The car bumper bar keeps the same
`uDetail` sampler and the `details.rgba` sheet. Ped GLBs 11804 tris, `uv_spread` true in the modelsheet audit.

**Detail textures for the cars (turn 599).** The same unit 11 (`uDetail`) carries three more tiles from
`tools/atlas/detail_textures.py`, 256×256, GL_REPEAT (`kDetailRepeat`): `assets/atlases/car_paint.rgba`,
`car_tyre.rgba`, `car_trim.rgba`. They store a **grey delta around 0.5** (means 125.9 / 127.6 / 127.4 of 255) and the
shader does `albedo *= 1 + (texel - 0.5) * swing`, `uCloth` carrying the swing the runtime picks per material:
paint (`uMatKind` 5) 0.22, tyre (1) 0.40, trim/underbody (4) 0.20. Paint is single-texel flake glints over a
two-texel grain and a slow mottle; the tyre is eight tread blocks per tile with a groove, a 1.5-block chevron shift
across the tread width, a sipe and rubber grain; trim is fine grain over a per-row brushed streak. Paint and trim
faces have no uv to spare (theirs is the sprite atlas), so their tile uv is a planar projection of `vPaintLocal`
along `vLocalNrm`'s dominant axis — paint at ×16 (a tile = 1/16 unit = 6.25 cm, about a millimetre a texel), trim at
×32. The tyre carries its own tread uv from `build_car.py` (u round the wheel, 5 integers' worth of tiles to the
revolution so the wrap is seamless, v across the tyre width; each `car_tyre` face takes the nearest `BODY.wheels`
record in 3D) and the shader masks the sidewall off (`1 - smoothstep(0.35, 0.65, |n.x|)`); the tyre material is
excluded from the sprite-sheet branch now that its uv is not a sheet uv, and a tyre with no uv at all (the Tank's
track rollers) keeps the procedural tread. In `Draw()` a range with no tile **re-binds `sDetailTex`** (the bumper
sheet): the materials run paint, trim, tyre … bumper and `bumperFace` samples `uDetail` with its own uv. Without a
loaded tile the shader keeps the procedural fallback of turns 587/594; `REG2_3D_NOCARDETAIL=1` forces that path.

**Skin and cloth shading, colours from the sprite (turn 425; the procedural detail was replaced by textures in turn
426).** The "every character is dirty" look was the shader's skin branch: `(0.92 + 0.08·pore) · mix(0.88, 1.0, fold) ·
(0.95 + 0.05·vein)` with `uCloth = 0.40` darkened a face by up to **23 %** in broad blotches — that branch was cut to
max 6 % in this turn and then removed altogether in turn 426 (the pore tile's range is 0.949-1.0). The cloth branch
went from `0.90 · tone · soil` (darkest 0.52) to `0.97 · tone · soil` (0.75) and is a texture now (0.886-0.996). The
mutes in `models3d_draw.cpp` (PedSlot colour block): shirt/pants/sleeve 0.42 → **0.80**, shoes 0.50 → 0.84, skin
0.82 → **1.00**, vest 0.35 → 0.75, gear 0.45 → 0.78, hair 0.90 → 1.00, lift 0.94 → 1.00 — blue police shirt, sprite
lit `(0.14, 0.34, 0.42)`, worn `(0.213, 0.292, 0.324)` before and `(0.170, 0.330, 0.394)` now. `REG2_3D_PEDMUTE`
still overrides the mute for an A/B against the sprites.

**Helmet (turn 422).** `build_ped.py` carries a steel-pot helmet as its own layer, `ped_helmet`: `helmet()` builds
it from the skull's own sections (the widest of the three faces, like the hair), 24 angles × 7 rows — the rim lip at
`t = -0.22` down to **1.19 / 1.23** of the section plus 4.6-5.6 mm (the widest part is the rim), the dome 1.19-1.32 up
to the crown at `+0.0392`, a short peak over the brow (`0.0090·cos(a)**5` on the rim rows, only at the front) and an
under-ring closing the lip in to the skull so the helmet is not two skins seen from below. The renderer draws it for
the looks with `kPedHelmet` (`port/3D/models3d_draw.hpp`) and leaves the hair styles `ped_hair_0..8` out while it
is on (`PedWears`); `PedSlot("ped_helmet")` returns the vest slot (6), i.e. the shirt at 0.45 — a dark navy helmet on
the blue police, dark green on the army. `PortPedLooks::Of(316, 0..3)` (police) and `4` (army) now wear
`kPedDutyBelt | kPedBoots | kPedVest | kPedHelmet` (outfit `0xB4`); before they had belt/boots and boots only.
`pedpose.py` has the matching `HELMET = 1 << 7` filter. Ped GLBs 11206 → 11566 tris (360 for the helmet in each file).

**Eyes in sockets, lids, brows and cheeks (turn 419).** The eyes were flat white almonds lying on the face: the
socket was 1 mm deep and the lens was an ellipsoid whose rim sank into the floor on the nose side. `sculpt_offset`
now cuts a **deep orbital recess** — `wy = g(Y, 0.10, 0.13)` keeps it to the eye ring, the `orbit` term is applied
over the eye's whole width (no `max(0, …)` clamp) so the floor is level in x both towards the nose and towards the
temple — and a **brow ridge over the eyes** (`g(Y, 0.32, 0.16) · (0.45 + 0.55·g(|X|, 0.34, 0.24))`, `0.060 s`)
replaces the old bump centred on the nose bridge: the eye ring lies 3.3 mm behind the brow ring and 2.1 mm behind
the under-eye ring. The white is now a **lens lofted along the floor** (7 stations from canthus to canthus,
`0.016`–`0.060 s` tall, z half 0.016 s, `0.010 s` behind the front) whose path follows `skull_front(x, 0.0040)`, so
it stands 0.6 mm proud of the floor everywhere and shows the same white on both sides of the iris; iris `0.053 s`,
pupil `0.024 s`. Two **eyelids in skin** (`SKIN`, a tube per eye, 7 stations, `0.017`/`0.015 s` mid, `0.010 s` at
the canthus, `depth 0.80`) crop the white to an almond ~0.089 s tall: their inner edge follows `(1 − |t|^1.35)` down
to the corner and their z is `min(skin − 0.004 s, eye_front + 0.8 r)` so they sit in front of both the socket wall
and the white they crop. The brows are five-station strips on the brow ridge, `0.011/0.016/0.018/0.015/0.008 s` at
`x 0.13/0.27/0.40/0.53/0.61 s`, `0.0060/0.0078/0.0086/0.0078/0.0062` above the head joint (arched, the tail dropping
to the temple) — the old three fat columns at `0.0104/0.0124/0.0098` sloped steeply into the nose and read as a
scowl. Cheekbones out and forward `0.030 s` / `0.038 s` at `(X 0.50, Y −0.16)` and the hollow under them `0.034 s` at
`(0.40, −0.50)`; the square face's hairline ring dropped from `0.75` to `0.69` wide (it was wider than the cranium
ring above it at `0.70`, which pinched the face at the temples and ballooned the cheeks). Ped GLBs 10638 → 11206
tris.

**Faces, hair and the silhouette (turn 414).** The "cross-eyed" face was the socket, not the eye: the skull's
ellipse curves forward towards the nose, so an eye set into a Gaussian/curved recess had its inner half buried in
skin and the pupil read as looking inwards. `sculpt_offset` now cuts a **flat-bottomed orbital recess** (an `orbit`
term cancels the ellipse's own forward curve across the eye, wide towards the nose). (The eye lens, lids and brows
of that turn were replaced in turn 419, below.) Lips are seven columns (`lip_loft`; joined at the corners since
turn 415, below). Hair: the nine styles are
built by `hair_cap()` from `hairline(front, temple, side, nape)` — one hairline height per angle column, so no cut
has the old V (high at the centre, low at the temples) — and the mohawk by `hair_crest()`, a fin that tapers to a
ridge on shared vertices. Full-beard sideburns run up to `+0.0005` so no skin strip shows under the hair. Body:
`SHIRT_PROFILE` / `PANTS_PROFILE` and `torso_section(y)` hold the torso silhouette once, and the girth values drop
(`tools/models/peds.py`, builds `[0.95, 1.05, 1.00]`, `ped_spec.json` re-dumped): chest half 0.0632 → 0.0523,
waist 0.0478 → 0.0401, hips 0.0561 → 0.0475, model depth 0.1158 → 0.0973. The vest is no longer its own table:
every ring is `torso_section(y) + 1.2 mm` (hem -2.0 mm, collar -4.8 mm tucked into the shirt), so it can never
stand wider than the sleeve and stop wrapping the shoulders (max half 0.0682 → 0.0534); its straps, pouches and
back webbing, the belt, buckle, duty-belt pouches, placket and buttons all read the same tables. The shirt's top
ring is now a flat shoulder shelf (half width 0.0330 → 0.0442) out to the sleeve. Ped GLBs 11054 → 10522 tris.

**Faces (turn 410).** The 2D ped sprites carry no face detail, so the faces are modelled: `head_shell` has 24 sides
and 14 rings per shape, with `sculpt_offset` pushing a brow ridge, eye sockets, cheekbones, a cheek hollow, a muzzle
and a chin into the front half (the back stays an ellipse for the hair). `skull_front` reads the sculpted surface so
the nose (`nose_shell`, horizontal sections with ala spheres and nostril openings; `nose_w` 1.58/1.75/1.38), the
five-column curved lips (`mouth_w` 0.34/0.40/0.29), the brow and the eye centres sit on it (the eyes were redone in
turns 414 and 419). Hair hoods use 20 sides and closed crown rings; the moustache and full
beard are positioned from `skull_front_widest`. Three face shapes (`ped_skin_f0..2`, `ped_lip_f0..2`) differ in jaw,
chin, nose and mouth width; `modelsheet.py` reports 0 inverted faces.

## Authoring models in Blender (the only way for objects and pickups)

Models are created in Blender and **dropped into a category in `assets/models/`** (and the runtime copy lands in
`addons/models/` or `assets/models/`; `cars/`, `peds/`, `objects/`, `vegetation/`) — the loader does not generate
them, only reads them.

| rule | why |
| --- | --- |
| naming `wpn_N.glb` (turns 246, 447) | weapon in a pedestrian's hand, `N` = game `weapon_type` 0..10 (0 pistol, 1 smg, 2 rocket launcher, 3 shocker, 4 molotov, 5 grenade, 6 shotgun, 7 electro baton, 8 flamethrower, 9 silenced smg, 10 dual pistol), authored in the rig's rest pose (`tools/models/blender/build_weapon.py`); the loader tags `wpn_` as `mKind = 6`, `frame3d.cpp` passes the type as `weaponModel` |
| naming `obj_NNN.glb` | `NNN` = object slot the sprite hook in `frame3d.cpp` asks for (`obj_0` = phone booth, `obj_170`/`obj_255` = traffic lights). The loader tags by name: `car_` = car, `ped_` = pedestrian, `obj_` = object, `tree_`/`bush_` = vegetation |
| units: **1 cell = 1.0**, Z up | the game has X/Y on the ground, Z up; the booth is **0.453 wide × 0.39 deep × 0.446** cells (turn 172: rotating the phone by 90° swaps the sides of the art) — the outline of the sprite's opaque art (25 × 29 px of a 32 × 30 canvas = 0.50 × 0.47), and a pedestrian in 3D is 0.36 cells tall; the booth is ~1/4 taller than the character and fits within the object's collision |
| origin at the centre of the base | the model stands where the sprite is, so the pivot = the ground contact point (bottom vertices at `y = 0`) |
| normals recalculated | culling follows winding, so an inverted island = an invisible wall |
| named materials, `baseColorFactor` set | the shader takes the colour from the material; `booth_frame`/`booth_handset` (slot 0/3) and `traffic_lamp` (slot 2) get their colour from the sprite on the fly (`AddObject`, `ObjSlot` in `models3d_draw.cpp`) |
| export: **glTF Binary (.glb)**, `export_apply=True` | the loader reads only `.glb` with a single BIN chunk |

**Traffic lights** (turn 240, reshaped in turn 247): `tools/models/blender/build_traffic_light.py` — `obj_170.glb`
(276 tri: the housing 0.344 × 0.312 × 0.14 with a visor, a lighter inset face panel, a bottom lip and a back
mounting plate; materials `traffic_body`, `traffic_panel`, `traffic_dark`, `traffic_steel`, `traffic_steel_dark`,
`traffic_lens_red|amber|green`) and `obj_255.glb` (120 tri: the lit lens, material `traffic_lamp`, colour from the
instance and emission `uGlow`/`uGlowColour`). Both game objects sit at `zpos + 2`, the sprite's own base, so the
housing's origin is that base and the head stands `y = 0…0.32`. **No post**: the game's signal hangs on the
overhead gantry, and the pole the model used to carry (two cells down to the street plus a plinth) stood in the
middle of the road under every gantry signal — turn 247 dropped it. The three lenses sit at `y = 0.0625` in slots
`x = −0.09375 / 0 / +0.09375` (red / amber / green from the driver's left) with radius **0.042** instead of the
sprite's 4-px bars (0.030): at two cells up the old discs read as bare dots. `obj_255` sits 0.09375 cells in front
of the housing (as the game places it) and the hook shifts it in `x` to the lens the sprite offset names (0 red,
1 green, 2 amber); its two discs are 0.86 R and 1.02 R (the latter slightly larger than the bezel, so the lit
lamp reads from across the street). The colour comes from the most saturated pixel of the texture
(`ReadTrafficLampLook`). Turn 578: unused `traffic_steel` dropped, lenses 10 segments with no hidden back caps —
obj_170 180 tris (was 276), obj_255 56 tris (was 120).

**Turn 578 props:** the RoadBlock legs are slanted A-frames (`add_slanted_leg`) that meet the striped bar at
z ±0.032 with a ground foot each side (obj_21 144 tris); the CrusherRam sill is inset 4 mm from the plinth/rail
planes (no z-fighting); `export()` writes only the materials a prop uses and the unused `add_cyl()` is gone.

Reference script: `tools/models/blender/build_phone.py` — an **open** alcove booth, **1104 tri**, 9 materials
(`booth_frame`, `booth_dark`, `booth_steel`, `booth_sign`, `booth_handset`, `booth_label`, `booth_ink`,
`booth_steel_dark`, `booth_key`), saved as `assets/models/objects/obj_0.glb`: a **U**-shaped wing — a full rear
wall (0.45 high, 0.07 thick = the thick frame band in the sprite), two side walls (0.036 thick, 0.39 high) to the
front edge, **no roof over the whole interior and no plinth** (the interior is visible from above and from the
front, as in the sprite). Turn 174 added details from the public payphone reference: a canopy strip over the rear
wall (does not cover the handset from above), reinforced corners, external side panels with screws, two steel
mounting brackets on top; the phone on the wall: a dark frame, a brushed steel faceplate with 4 screws, a 4×3
keypad with light keys in a dark recess, a coin mechanism plate with a slot, name plates (`booth_label` +
`booth_ink` lines), a steel coin return box with a recess, a lock panel, a steel shelf with brackets; the handset
is a stepped handle with two ends (cups + caps), dark cradle forks and a coiled cable with 6 links. Scale (turn
171 → fixed in 172): the old solid 0.48 wide × 0.455 deep × 0.62 high was too big relative to NPCs (a pedestrian
model is 0.36 cells); `add_box` scales the authored dimensions by (depth 0.8585, height 0.72, width 0.9440),
which gives **0.453 wide × 0.39 deep × 0.446** — the outline of the sprite art rotated by 90° (25 px deep and
29 px wide) and ~1.25 of the pedestrian's height; turn 171 had those two axes swapped (0.39 wide × 0.455 deep).
The frame and handset take colours from the sprite frame (`ReadPhoneLook`: dominant colour = frame, reddest =
handset). **Orientation like the sprite:** authoring space = glTF (x = depth, y = up, z = width), the open front
is on **-x**; the phone in the map has rot 360 (90°), and the shader rotates `(x·c + y·s, −x·s + y·c)`, so -x
lands on **+y (south)** — where the sprite in top-down has the dark opening (the wall with the phone and handset
is on the north). The earlier model (front on -z) was rotated by 90° relative to the sprite. **Only the handset
glows, and only when the phone rings**: ringing states (164/177/179/181) get `mGlow` (pulse 0.72–1.0 on the frame
clock), and the shader (`uGlow`, set only for the `booth_handset` material) adds warm emission; the background,
frame, sign and housing remain ordinary surfaces. The old model (1008 tri, 1.9 cells, origin at mid-height) and
`make_phonebooth.py` were removed. The game loads: `[models3d] 92 models, 148280 triangles, 0 failed`.
**Phone booth re-cut from the phone sprite (turn 496).** `tools/models/blender/build_phone.py` (1936 tri, 15
materials): the sprite (`code_obj1` 510..512) read at rotation 90 is a U with dark inner wall faces, a wide cream
payphone console across the alcove (dark keypad pad with 12 keys, pale cyan lit display, chrome coin plate/slot,
coin return scoop, instruction plate, stainless shelf), the handset above it (two octagonal cups with rubber
grilles, a bowed handle, a coiled cord down to the console, a bolted cradle plate) and a ribbed dark floor. New
materials `booth_cream`, `booth_display`, `booth_chrome`, `booth_rubber`, `booth_floor`, `booth_inner`; the frame
and handset base colours are the sprite's blue (66, 132, 206) and idle-handset beige (206, 189, 173). The hood sign
is a cream plate in a dark bezel with ink blocks, the side caps have corner bolts. `ReadPhoneLook`
(`port/3D/frame3d.cpp`) now samples the handset colour from the receiver's grip column (`kHandsetGrip`,
0.88..0.89 x 0.40..0.60 of the sprite box) instead of the whole box, so the red and yellow gang remaps keep the
art's beige idle handset and orange ringing handset instead of taking the frame colour.
**Turn 578:** the booth is six materials (`booth_frame`, `booth_dark`, `booth_steel`, `booth_cream`,
`booth_handset`, `booth_display` — the `frame` and `handset` names the sprite colour slots key on stay), with one ink
band for the lettering, one key plaque, no ink-text boxes and a 5-point cord arc instead of the 30-ring helix: 1276
tris (was 1876), same footprint.

## Running and testing without a window

```sh
GAME="${GTA2_DIR:-$HOME/.local/share/reG2}"   # or --data <game folder>; first start fills the per-user folder

# normally, in a window
./release/release-linux/reG23D

# dump a 3D frame to a file (RGBA, convert to PNG in tools/audit/rgba_to_png.py)
REG2_3D_SHOT=/tmp/frame.rgba REG2_3D_SHOT_FRAME=8 ./release/release-linux/reG23D --data "$GAME"
python3 tools/audit/rgba_to_png.py /tmp/frame.rgba /tmp/frame.png

# in the background: no window and no sound, with a test script (exits by itself and writes a report)
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy \
REG2_3D_SELFTEST=/tmp/selftest.txt \
./release/release-linux/reG23D --data "$GAME"
```

`SDL_AUDIODRIVER=dummy` is necessary — without it SDL keeps pipewire and the game tries to play to the speakers.
Test script: `x y [z] [frames]` per line, result in `/tmp/selftest.txt.report.txt`.

## Shaders, lighting and water

> The 3D view is being moved to its own Vulkan backend (the top-down view stays on OpenGL): see
> [VULKAN-3D.md](./VULKAN-3D.md) for the plan, the stages and what is already there (turn 278).

### The light tables are uniform blocks, not plain uniforms (turn 276)

A GLES 3.0 fragment stage guarantees only **224 uniform vectors**; a desktop GL 3.3 one has 1024 to 4096. The 3D
world/model shaders had their two light tables as *plain uniform arrays*:

* `uDynPosRange/uDynColourCeil/uDynDir/uDynShadowSlot[256]` (256 dynamic lights) — that alone is 1024 vectors,
* `uLampIndexA/uLampPosA/uLampShadowPosA/uLampRightA/uLampUpA/uLampFwdA/uLampTanA/uLampNearFarA[16]` (lamp shadow
  slots of the shared core) — another 128.

On the phone the world and model programs therefore **did not link** (the 3D view drew sky and HUD only, which is the
"TPP is glitched" report), while the top-down view kept working because its own light table has been a std140 block for
longer. Both tables are std140 blocks now:

| block | declared in | layout (16 bytes an element, std140) | filled by |
|---|---|---|---|
| `DynLights` | `port/3D/shader/lighting.glsl` (turn 280; was `shader_common.cpp`) | 3 vec4 per light (pos+reach, colour+ceiling, beam) , then `int uDynShadowSlot[]`, then one `vec4` group sphere per 16 lights, then `int uDynCount` | `UploadDynLights` in `pass3d.cpp`, one `glBufferData` instead of ~1000 `glUniform` calls a pass |
| `LampSlots` | `port/3D/shader/core.glsl` (turn 280; was `scene_shader.cpp`) | 8 rows per slot: index, pos, shadowPos, right, up, fwd, tan, nearFar (the buffer carries a 9th row array with the slot's cull reach, `LampSlot::mReach` — CPU only, turn 332) | `UploadLampSlots` in `pass3d.cpp` |

Both are bound per program in `PortPass3D::LookUpLight` (binding 1 and 2; the top-down renderer's own `Lights` block
stays at 0) and are **skipped when the table did not change** since the last upload — a frame uploads its lights once
per program, and the same content went to every pass before. The block index is found with
`glGetUniformBlockIndex`, so a program without the block (a depth pass) simply uploads nothing.

The count of dynamic lights is therefore a **device** number, not a constant: `PortPass3D::DynLightCount()` computes
it in `ProbeLightBudget` from `GL_MAX_UNIFORM_BLOCK_SIZE` ((block − 16) / 65 lights, rounded down to a group of 16,
capped at 256), the platform default (256 desktop, **16** Android since turn 694) and `REG2_3D_DYNLIGHTS`. The count is baked into the
shader source (`REG2_DYN_LIGHT_COUNT` marker, `PortPass3D::LightingGlsl()`), so CPU and GLSL cannot disagree, and
`SetDynamicLights` only keeps that many lights. `LampSlotCount()` does the same for the lamp slots (16 desktop, 2
Android since turn 694, `REG2_3D_LAMPSLOTS`): every active slot is a depth pass over the world and the models, so a
phone fills two. `[render3d] light budget: N dynamic lights (block B bytes, V fragment uniform vectors), M lamp slots` is
printed once at startup — the first line to read from a phone's `adb logcat` when the 3D view misbehaves.

Also fixed there: the GLES header now declares `precision highp int`. The fragment stage's default int precision is
mediump (16 bits) on phones, and the lighting indexes its arrays with ints.

Verified on Linux (same GLES 3.2 path Mesa exposes): the night TPP frame with 16 lamp shadows is **pixel-identical**
to the build before the change (max 8/255 on the fence, mean 0.02) and the frame changes when the light count does
(`REG2_3D_DYNLIGHTS=16` vs 256: the lit ground differs, so the block is really read).

### Shadow diffusion: Vogel disk and a dynamic penumbra (turn 452)

The 3D view's shadow maps are sampled with a bounded **Vogel disk** turned per pixel by **interleaved gradient
noise** and graded with a smooth ramp (`ShadowTaps` / `ShadowLampSlot` in `port/3D/shader/core.glsl`): **12**
taps on the desktop kernel (`REG2_PCF_RADIUS` 2), **6** on a phone's (`REG2_3D_PCF=1`; the top-down view keeps the
old 5x5 hard-step grid and 3x3 lamp grid — the new path is behind `uShadowNearTexel > 0.0`, which is zero there, so
the 2D picture is unchanged). The penumbra radius grows with the sun's lowness (`uSunDir.z`: crisp at noon, wider
toward dusk), with the moon (`uShadowSoft`) and with the distance from the eye on the far box (`widen`); a lamp tile's
radius grows from the centre of its pool outward (`0.75 + 0.9·|uv*2−1|`, sharp contact under the lamp) and a little
at night (`1 + 0.25·uNight`). A lamp's shadow strength is lifted by the saturation of its own colour
(`0.78·(1 − 0.22·sat)` in `lighting.glsl` `Shade`), so a saturated sodium/neon lamp keeps more of its light through
its own shadow; white lamps keep the turn-387 0.78 (the Vulkan programs still use 1.0 and their own
`kLampShadowFill` bounce). The shared core is compiled by both backends, so Vulkan gets the same 3D diffusion; the
depth/penumbra of the new sampler can be inspected with the existing `REG2_3D_SHADOWVIEW=1` and
`REG2_3D_LAMPSHADOWVIEW=1` debug views.

### Android quality profile (turn 277)

The phone frame was fill-rate bound long before its shaders were even linking (turn 276). The 3D pass now has a set
of device-sized knobs, all with the desktop value unchanged and every one overridable by a switch (table above):

| knob | desktop | Android | why |
|---|---|---|---|
| 3D target scale | 1.0 | 0.5 | 1440x1080 -> 720x540: a quarter of the world/model/post fragments |
| sun far shadow map | 8192 | 2048 | 16.7M depth texels a redraw -> 4.2M; 67 MB -> 17 MB |
| far box snap | 4 cells | 8 cells | half the redraws while running or driving |
| near cascade map | 8192 | 1024 | drawn every frame |
| lamp shadow tile | 1024 | 512 | 8 active slots: 8.4M depth texels -> 2.1M, atlas 67 MB -> 17 MB |
| lamp slots | 16 | 8 | each active slot is a depth pass over the world and the models (turn 276) |
| dynamic lights | 256 | 96 | the per-pixel light loop (turn 276) |
| sun PCF kernel | 5x5 | 3x3 | twice per pixel (far + near cascade) |
| cloud shadow | on | off | 3 octaves of noise (12 hashes) per sunlit pixel |
| sky cloud march | 16 steps x 5 octaves | 4 x 3 | ~6 noise a step (5 field + 1 detail) and two 3-octave sun probes on dense samples (turn 748: was 10 steps) |
| post pass | on | off | a second full-frame pass, ~35 texture taps a pixel |
| water reflection | on | off | the whole scene a second time from the mirrored camera |

Measured on this machine (Linux, GLES 3.2 through Mesa, same code path, night TPP at 100,240 with 10 lamp shadow
tiles, vsync off, 2560x1440): desktop defaults **270 fps**, the Android profile with the same switches set by hand
**1085 fps** — 4x less GPU time. The desktop defaults were verified pixel-identical before and after (night and day
TPP shots, 0 pixels differing by more than 8/255).

### Shared GLSL files and the Vulkan world pass (turn 280)

The lighting core, the camera and light projections, the lighting/`Shade` and the world program's vertex/fragment
`main` live in `port/3D/shader/*.glsl` and are compiled twice: as GLSL embedded in the binary through
`tools/vulkan/text-to-header.cmake` (`reg2_shaders_text.hpp`) for the GL path, and as SPIR-V for the Vulkan backend
(`port/cmake3d.cmake`, `-I port/3D`). The marker composition of the GL path (`SCENE_CORE`, `CAMERA_GLSL`,
`LIGHT_GLSL`, `LIGHTING_GLSL`) is unchanged; the uniform declarations in the shared files are skipped on Vulkan
(`#ifndef REG2_VK_UNIFORMS`) where `vulkan3d/world_frame.glsl` aliases the same names to its `WorldFrame` std140
block. Models, tdsprites, the sky, the depth pair and the post/present programs are still C++ strings (see
[VULKAN-3D.md](./VULKAN-3D.md)).

Every GL 3D program (models, model sprites, tdsprites, sky, world depth, post, present) is a file in
`port/3D/shader/` since turn 281; the Vulkan sky wrappers `vulkan3d/sky.*.glsl` include the shared sky body (the
model/sprite/depth/post files keep their GL declarations and get their Vulkan wrappers with V2–V4).

The world pass (V1) is reachable through the API: `vkworld <png>` renders the world (sky + ground/ocean + batches) by
Vulkan from the next frame's camera and lighting, `glworld <png>` dumps the GL 3D target right after the world draw —
the two agree to 0.002/255 mean on the world geometry (see VULKAN-3D.md for the details, the cloud-hash note and the
remaining V2–V5 work). The CPU geometry is retained by default since turn 341 (`REG2_3D_VULKAN=0` turns it off on a
desktop; a phone opts in with `REG2_3D_VULKAN=1`), and for the comparison run
`REG2_3D_NOSHADOWMAPS=1 REG2_3D_NOWATERREFLECT=1 REG2_3D_NOPOST=1`.

Since turn 282 the Vulkan world pass also renders the sun far/near shadow maps and the 4x4 lamp shadow atlas (V3,
world casters only — the models become casters with V2) and samples them in its colour pass, so `vkworld` compared with
`glworld` now runs with the shadow maps ON: the two agree to 0.15/255 mean by day and 0.08/255 at night with all 16
lamp slots active (the remaining differences are the cloud-hash rounding and cut-out edge pixels).
`REG2_3D_NOMODELSHADOW=1` makes the GL depth passes skip the models, so the GL maps hold the same world-only casters
and the comparison is like for like. The shadow maps are rendered with GL's own Y orientation (only the clip Z is
remapped to Vulkan's [0, 1]): the projections in `shader/light.glsl` address the map rows as GL does.

V2 part 1 (turn 283) adds the model meshes to the Vulkan pass behind `vkmodels <png>` / `glmodels <png>`: with a
`vkmodels` request pending the GL model draw loop snapshots each draw (its mesh, the program's uniform values read
back with `glGetUniformfv`, and the five texture units' bound images) into `vk_models.cpp`; the Vulkan shot then
draws the same meshes through `vulkan3d/model.vert.glsl` / `model.frag.glsl`, which include the shared
`shader/models.*.glsl` with a per-draw `ModelFrame` block (`vulkan3d/model_frame.glsl`). V2 part 2 (turn 284) adds
the sprite program's quads the same way — the game's sprite cards, the flame particles and the port's effect quads
(`vulkan3d/sprite.vert/frag.glsl` + `sprite_frame.glsl`, one pipeline per blend/depth state, every draw sequenced
into the GL frame's own order: cards → models → flames → effects). Measured: ped 0.19/255 mean, car 0.13/255,
`REG2_3D_TESTFX=1` effect quads 0.083/255. Turn 285 adds the models and sprite cards to the Vulkan **shadow depth
passes** (the casters are captured from the GL shadow passes on the capture frame — `mPass` tags far/near/lamp slot;
`vkmodels`/`glmodels` are then compared *without* `REG2_3D_NOMODELSHADOW`, while `vkworld`/`glworld` still need it;
`vkreflect <png>` (turn 286) renders the water reflection target alone and is compared with the GL
`REG2_3D_REFLECTIONSHOT=<png>`; since turn 287 the `vkmodels` shot renders that mirror target first and its colour
pass samples it at binding 6, so compare with `REG2_3D_WATERREFLECT=1` and no `REG2_3D_NOWATERREFLECT`;
`vkpost <png>` / `glpost <png>` (turn 288) compare the Vulkan post-processed picture — depth of field, motion blur,
god rays, lens flare — with the GL post draw, so run those without `REG2_3D_NOPOST`; since turn 340 the Vulkan post
pass reads the scene depth from a second colour attachment (`R32_SFLOAT`, the world/model/sprite shaders write
`gl_FragCoord.z` there through the `REG2_OUT_COLOUR` macro), never from the `D32_SFLOAT` depth image, and the world
colour image carries `VK_IMAGE_USAGE_SAMPLED_BIT` — that pair is what fixed the Windows `vkpost` noise;
`REG2_3D_VULKANFRAME=1`
(turn 289, with `REG2_3D_VULKAN=1`; the default on a desktop in turns 341–365, **OPENGL the default again since turn
366** — `REG2_3D_VULKANFRAME=0` or
`REG2_3D_VULKAN=0` restores the GL 3D passes) renders the Vulkan picture every frame and composites it into the game's target in
place of the GL 3D picture — the composed `shot` then shows the Vulkan frame, and `REG2_3D_VULKANFRAMEDBG=1` logs
each frame's result and each shot's time (`shot WxH … ms (build …, gpu …, readback …)`, plus the build's steps — the
readback now lives in cached host memory, turn 309, and the picture is uploaded without a flipped copy). Since turn 306
that path is **one
renderer at a time**: the GL 3D passes still walk the world, models and sprites to feed the capture, but nothing is
rasterised on GL — no world, no model or sprite cards, no sky, no GL post pass and no Compose (`VulkanOnly()`), and
the GL shadow maps are not cleared; `REG2_3D_VULKANBOTH=1` restores the both-renderers mode for an A/B):
ped 0.13/255, bubble car 0.085/255, night with 16 lamp slots (2391 caster models) 0.13/255.

**The capture walk's GL calls are skipped in Vulkan-only mode (turn 531).** In `VulkanOnly()` frames the model and
sprite draw loops rasterise nothing (every `glDraw*` is guarded), but they still walk the frame's instances to feed
the Vulkan capture — and set the GL program's ~30 uniforms and ~12 vertex-attribute calls per draw on the way, three
passes a frame. `PortModels3DDraw::Draw` now raises `sModelSkipGl` for the length of the walk: the `ModelUniform*`
wrappers and the per-mesh `glBindVertexArray` skip the driver call (the wrappers still
record the values `CaptureModelDraw` copies — `KeepUniform`). The texture binds (`ModelActiveTexture`,
`ModelBindTexture`) stay: the same loop uploads a sprite's upscaled texture when its tier changes, and skipping the
bind made `glTexImage2D` write into whatever texture was bound before (measured: the phone booth and the cars came out
with another texture, shack zone diff 2.1/255 against 0.04). Measured interleaved A/B under load (hidden TPP,
2560×1440, hour 12): the three capture walks — `REG2_3D_PROF` near shadow + reflection + models — 2.22–2.25 →
1.86–1.92 ms a frame (−0.35 ms, −16 %); per pass near 0.93 → 0.79, reflection 0.67 → 0.55, models 0.68 → 0.56; the
picture is unchanged (street zone diff 0.001; the static phone booth 0.041 against a 0.40 base-vs-base noise floor
from the animated hand). `CompositeVulkanFrame` now names `glActiveTexture(GL_TEXTURE0)` before it binds its frame
texture (it relied on the unit the model pass happened to leave active). Two things measured and rejected: leaving a
shot's readback mapped so the composite uploads straight from it (7.6 ms a frame against 1.3 ms copy + 0.85 ms upload
from the vector — the GL driver reads host memory much slower than `memcpy` does; the note stays in `vk3d.cpp`), and
reusing the shot build's scratch vectors between shots (the `buffers` step 0.24–0.28 ms either way).
`REG2_3D_VULKANFRAMEDBG=1` now also prints the build steps `ubos`, `cull`, `modelblocks`, `spriteblocks`.

**The Vulkan shaders as files, next to the binary (turn 364).** Every compiled module is copied to
`<runtime>/shaders/<stage>.spv` (`world.frag.spv`, `model.frag.spv`, `sprite.frag.spv`, `sky.*`, `post.*`), and
`vk3d.cpp` (`LoadShaderFile`, `ShaderModule`) loads the file when it exists instead of the copy embedded in the
binary — so a recompiled shader drops into a build without relinking, and a missing or truncated file falls back to
the embedded module (logged once: `[vk3d] shaders loaded from <dir> (embedded copies are the fallback)`;
`REG2_3D_VKSHADERS=<dir>` names another folder). The numbers both backends compile are one source in
`port/cmake3d.cmake`: `REG2_SHADER_PCF_RADIUS` (2), `REG2_SHADER_CLOUD_SHADOW` (1), `REG2_SHADER_DYN_LIGHTS` (256)
go to glslc as `-D` and to the C++ side as the generated `reg2_shader_defaults.hpp` (`REG2_SHADER_*` macros;
`scene_shader.cpp` and `pass3d.hpp` `kMaxDynLights`).

**The two backends' shading — one model since turn 767.** These were `#ifdef REG2_VK_UNIFORMS` only (turn 364), so the
OPENGL look stayed at turns 293/363/371: the shadow taps graded across one map texel (soft penumbra instead of a hard
step, `ShadowTaps` in `core.glsl`), `daySoft` twice the disk by day (turn 657) and the far cascade's soft sampling,
`ShadowLampSlot`'s `strength = 1.0`, and `Shade`'s extras (`lighting.glsl`): `kLampBounce` 0.10 of a lamp's unshadowed
light back as diffuse fill, `kLampShadowFill` 0.30 of the part its own shadow map blocked, `kSunBounce` 0.26 of the sun
the surface is shaded from (weighted to walls, scaled by the sun's strength and elevation, by no more than the surface
faces the sun, zero in the classic mode), the ambient GI hemisphere and the 0.80 highlight shoulder. **Turn 767** put
all of it behind one weight, `uVkLook` (core.glsl): the Vulkan programs fold it to `1.0`, the GL 3D programs read it
from `REG2_3D_GLVK` (default 1, `0` = the old OpenGL look), the top-down scene shader folds it to `0.0` (its own
shader header, `GLRenderer::CompileProgram`, has no `REG2_GL_VKLOOK`). Measured on the same frame from both backends
(`REG2_3D_VULKANBOTH=1`): GL vs Vulkan mean |diff| 5.28 → **1.23** at noon, 5.01 → **1.00** at dusk, 5.80 → **0.31**
at night; the frame cost inside the ±0.3 ms noise (see **Turn 767** in STATUS-3D.md). The post pass still differs by
design: GL blooms (16 taps), Vulkan runs the 8-tap screen-space diffuse GI fill (the BLOOM option's other meaning,
turn 682).

**What the two back-ends' modern lighting measures (turn 566).** Turning the Vulkan-only shading off (classic
lighting, `REG2_3D_LIGHTING=classic`) makes the two pictures identical — mid-day `vkpost`/`glpost` 0.003/255,
Vulkan and GL frames the same to the last count — so the shared light plumbing (`FillFrameValues` /
`GetWorldFrameValues`, the 28 frame rows and the light tables) is right in Vulkan. In the modern mode the same
frame differs by design: hidden Linux Vulkan run, TPP at (42.5, 107), hour 0 night **5.184/255** (p99 16.3, Vulkan
51.98 / 35.61 / 22.27 against GL 57.30 / 40.93 / 23.60 — cooler in blue, the moonlit GI), hour 12 day **9.354/255**
(44.72 / 42.35 / 38.18 against 53.95 / 50.86 / 44.94). The gap is the GI of turn 549 (`gi = sky · skyShare ·
skyVis + ground · groundShare`; on a wall whose sky visibility is partial that lands near 0.84 of the flat ambient
the GL path uses) plus the bounce and shadow grading of turn 364, not a regression — the relief is the same in both
(`REG2_3D_BUMPVIEW=1` 0.015/255; `REG2_3D_BUMP=0` leaves 1.9–2.0/255). In the Vulkan night run
`REG2_3D_LAMPSHADOWDBG=1` logs `[lampshadow] 16 slots active`, so the lamp-head shadow camera reaches the Vulkan
maps too.

**Vulkan frame-path caching (turn 470).** The Vulkan backend keeps its shadow maps across frames the way the GL
path keeps its depth passes: the far sun map until its projection (the snapped box, the sun, the extent) or the
world changes — moving bodies inside it are refreshed on that step, not every frame — and the near cascade and each
lamp tile until their projection or the casters the capture holds for that pass change (`ShotShadowCache` `mFarKey`
/ `mNearKey` / `mLampKey[]` in `vk3d.cpp`, keyed per map; the casters are content-hashed by `CasterPassHash` over
the captured model transform rows, sprite quads and top-down cards). On `VulkanOnly()` frames the GL far shadow
pass is skipped under the same condition (`frame3d.cpp` `PresentTpp`: the capture walk only runs when the box
steps; 0 ms in `REG2_3D_PROF`). The world batch metadata (vertex offsets, tile index, bounds, ground floor, sea
ring) is built once per `PortWorld3D::VulkanGeneration()` (`ShotWorldBatches` / `EnsureWorldBatches`), and again when
an animated tile shows its next frame (`TileArtVersion()`), instead of
being walked with a texture map lookup on every shot. Switches: `REG2_3D_VKSHADOWNOCACHE=1` redraws every shadow
map every frame (the pre-turn-470 behaviour, for an A/B), `REG2_3D_VKSHADOWEACH=1` every shot; with
`REG2_3D_VULKANFRAMEDBG=1` the log line reads `shadow passes drew N world batches in M passes (far f, near n,
lamp l)`. Also documented here for reference: the rat Android port
(`almost-drowned-rat/Grand-Theft-Auto-2-Recompiled-Android`) renders only the 2D game, on `winrecomp`'s own
swapchain Vulkan 1.1 backend (`wr_vk.c`, frames in flight, no readback) — nothing of it is directly reusable, but
its resource caching is what the two caches above mirror.

**Vulkan frame path, turn 476.** The far sun map used to be redrawn in 53 % of frames standing still: its key
hashed the *bits* of the sun's basis, which the game clock moves every frame. The far key now hashes only the row
tails and rows 12..13 (extent, texel size, snapped box centre, depths) and lets the map hold until the row-11
forward (the negated sun) has drifted 0.002 from the one it was drawn with (`ShotShadowCache::mFarBasis`; the GL far
cache's own tolerance, `frame3d.cpp` `farSunMoved`) — far drawn 2 times in 1 081 frames at a fixed hour, 158 in
1 395 with the live clock (was every frame); `shadow passes drew 10 262 → 1 201` world batches a frame. The depth
passes bind one dummy tile set and push once for every opaque batch (a depth pass samples the tile only for cut-out
batches) and the colour pass writes a descriptor bind / push constant only when the tile or the flags change. The
readback copies the mapped staging buffer once into `sVkFramePixels`, which keeps its size between frames (no
14.7 MB allocation, no second copy): 2.2–3.8 → 1.1–1.4 ms. `REG2_3D_VULKANFRAMEDBG=1` splits the shot's `gpu` time
into `record` (0.2–0.3 ms for a 2560×1440 shot) and `wait`.

**Night lamps, turn 739.** The lamps' shadow tiles (up to 16 in a 4x4 atlas, 1024² each) were all redrawn every
night frame in Vulkan: a tile is invalidated as soon as any caster in its pool moves, and the Vulkan-only capture
walk is the only source of the lamp passes' casters, so the GL path's "untouched tile is free" trick cannot apply
as it is. The 3D view's lamp loop now walks a tile whose casters alone moved once every `REG2_3D_VKLAMPPERIOD` frames
(default 4, staggered by slot) and keeps a slot it left out in the frame's capture mask out of the Vulkan draw
(`PortPass3D::LampCaptureMask` → `WorldParams::mLampCaptureMask`); a tile whose light moved (another lamp in the
slot, a driving headlight) is always walked at once. In-process A/B: the reflection shot's shadow GPU stage
2.67 → 2.04 ms, the `lamp shadows` CPU pass 0.79 → ~0.2 ms. The shared shadow shader (`core.glsl`) also swapped the
Vogel disk's per-tap `sqrt`/`sin`/`cos` for a constant table (`kVogelDisk`) rotated per pixel — same offsets, 2
trig ops a lookup instead of 24 (neutral on the desktop GPU; kept for the weaker targets) — and dropped the dead
`gShadowDbg` writes.

**Vulkan capture walk, turn 727.** In Vulkan-only mode (`VulkanOnly()`, the default with the RENDERER = VULKAN) the
GL model/sprite loop is a capture walk only — it feeds the per-draw uniform tracking and the Vulkan draw lists, the
GL picture is never rasterised — and since turn 727 it issues no GL call at all (`sModelSkipGl`, `SkipGlScope`,
`REG2_3D_MODELSKIPGL=0` for the A/B): −0.50 ms a frame off the capture walk in an in-process A/B (near shadow
1.07 → 0.87, reflection 0.67 → 0.52, models 0.61 → 0.46 ms). Together with turn 727's `JointPoseValues` (the pose
values that depend only on the body's pose state and side — the stride curve, the knee/elbow sines, the idle
breath — computed once per pose in `BuildBones`, `PrepareJointPose`, instead of in each of the rig's 47 joints) the
first pass of a frame builds the pedestrians' poses in 0.04 ms instead of 0.40 ms.

**Vulkan frame path, turn 479.** `REG2_3D_VKGPU=1` turns on GPU timestamps per shot stage (printed by
`REG2_3D_VULKANFRAMEDBG`: `gpu stages: shadow, sky+world, models, post, copy` — the whole frame is ~2–3 ms of GPU
work at 2560×1440, so the shot's `wait` is round-trip latency, not raster). The frame path's mirror shot is
submitted without its own wait (`WorldParams::mDeferWait`, `sDeferredCmd`): the colour shot is recorded while the
GPU draws the mirror and the colour shot's `vkQueueWaitIdle` covers both submissions (the mirror shot's ending
barrier is the release the colour pass's binding 6 needs; `ReleaseUploadStaging` frees both shots' upload staging
after that wait; `FlushDeferredWait` covers an entry reused, entries destroyed and shutdown).
`REG2_3D_VKNODEFER=1` waits per shot as before — in-process bracket gave 28.4–29.1 ms against 33.0–33.5 ms frame
period (~−13 %), water-view picture difference 4.64/255 against a 4.7–5.1 noise floor. `REG2_3D_PROF=1` in the
Vulkan-only path: `compose` is the Vulkan shots, `post` the composite (0.86 ms measured).

### One shared shader for both modes: `port/3D/scene_shader.cpp` (turn 136)

Both views — 3D TPP and top-down game — compute lighting **with the same GLSL functions**, in one file
(`port/3D/scene_shader.hpp/.cpp`, next to `shader_common.cpp`). The file is **new** (added by the fork), so
no original port file received code beyond **two markers** in `gl_renderer.cpp`.

What is in the core (`PortScene::CoreGlsl()`):

| function | what it computes |
|---|---|
| `SceneLightContribution(world, pos, radius, colour, ceiling, dir, smoke, out haze)` | one lamp: linear falloff, ceiling (fade-out 0,4 cells above the lamp), beam (cone + glow at the source, nothing behind the lamp). This is the previous `LightSum` arithmetic from top-down moved here |
| `SceneFaceShade(code, normal)` (turn 295, reworked 299, 651) | the game's per-face tile shade (`MapRenderer::set_shading_lev`): the top-down view multiplies a tile's art by it, so the 3D world does too — `Shade` applies `ambient × ao × mix(shade, 1, uNight) + lamps × mix(1, ao, 0.25) × shade²`. The `code` is the per-vertex `aShade`: >= 0 a raw shade (1 = unshaded, the ground and the roofs), < 0 an index into the eight live shade groups (`PortPass3D::FaceShadeGroups`: mColourT1, mRightColour, mColourT2, mColourT3, mDcolour, mDiagUpRightColour, mSlopeSouthColour, mSlopeEastColour — GL uniforms `uFaceShadeA`/`uFaceShadeB`, Vulkan frame rows 24/25). The capture stored the base colour the game's own draw call passed (`CaptureTriangle(..., shade)`), so a diagonal wall, a corner cut or a slope carries its own face colour and a script's `SET_SHADING_LEV` moves the 3D faces with the top-down ones. **Turn 651**: with `uModern` on (MODERN LIGHTING) the shade is 1.0 on the non-vertical faces turned up (`normal.z > 0.2`: lids, slopes) — turn 780 narrowed it from `abs(normal.z) > 0.2`, so a face turned down (a ceiling fill, whose `shade` column names the group of the brick wall its tile came from) keeps its face colour instead of hanging unshaded over the walls — a sloped road is no darker than the flat road beside it and the tiles the map paints with lid light level 1..3 under an elevated connector do not read as its shadow; vertical faces keep the original wall shading and classic lighting keeps every baked face colour. The top-down 2D path drops the same values in `port/renderer/gbh_api.cpp` `RenderVerts` (shade 255 for the game's tile draws with a non-vertical world-corner normal when `PortLighting::Modern()`) |
| level ambient (turns 293, 329, 371, 549, 767) | **Both backends' 3D view: flat base + physical ambient global illumination** (GL too since turn 767, `uVkLook`/`REG2_3D_GLVK`; the GL top-down keeps the flat base only): `Shade` takes `uAmbientLight` exactly as the top-down scene shader does (`art × (ambient × ao + lamps × mix(1, ao, 0.25)) × sun`), so the base picture of the 3D view stays the top-down one 1:1 on every face; on top of it, the **ambient GI** (turn 549; Vulkan and, since turn 767, the GL 3D view — the GL world samples the baked sky visibility, the GL models use the 0.85 constant like Vulkan's — `uModern`-gated): `skyUp = 0.5 + 0.5·n.z`, `wallMix = 1 − |n.z|`, `skyShare = clamp(skyUp + (skyVis − 0.5)·0.7·wallMix, 0, 1)`, `gi = uAmbientSky·(skyShare·skyVis) + uAmbientGround·(1 − skyShare)`, `ambient = uAmbientLight · mix(1, gi, uAmbientHemi·uModern)`; water keeps `uAmbientLight` alone, because its colour holds the sky's reflection already (`gSkyLit`). `uAmbientSky` is the sky dome's irradiance (cool by day, amber at dusk, moonlit blue at night) and `uAmbientGround` the light the sunlit road bounces up (warm, strongest at noon, almost gone at night), both relative to the level's flat ambient and tinted by the sun and the weather. `skyVis` is the **baked sky visibility**: the AO up volume's **G** channel (`oUp.g`, `SkyOpen`/`RayOpen` in `GLRenderer`'s `kAoBakeFS`: 8 azimuths × 3 cos²-weighted elevation bands, 12 smooth-march steps through the occupancy volume, one bake per map, 4.0–4.6 ms), read by `SceneSkyVisibility(world)` 0.75 cells along the facet's own normal (the volume marks a building's inside solid, and a bump's normal can lead back into it). A roof or an open street takes the whole sky (cooler, brighter), a wall leans to the street's bounce near its foot and towards the sky higher up, an underside gets the bounce alone, a yard under a deck far less sky; AO still multiplies the sum with the rest of the ambient. Values come from `Sun.mAmbientSky/mAmbientGround/mAmbientHemi` (`frame3d.cpp SunForState`, `pass3d.cpp EffectiveSun`), GL uniforms `uAmbientSky/uAmbientGround/uAmbientHemi` (`LookUpLight`/`UploadLight`) and Vulkan frame rows 26/27 (`mAmbientHemiSky`, `mAmbientGroundPad`, `world_frame.glsl`, `kWorldFrameRows` = 28). `REG2_3D_AMBIENTHEMI` scales the GI weight (0 = flat ambient of turns 293/363). Turn 654 lowered the by-day values so the GI redistributes the flat ambient instead of lifting it: sky 1.50/1.58/1.72 → **1.26/1.33/1.44**, ground 0.82/0.74/0.60 → **0.85/0.77/0.62** (noon TPP frame mean 73.1/79.1/72.8 against the OpenGL renderer's 72.4/76.1/69.1; the old ones were +7.5 %) |
| shadows weigh the light they block (turn 387) | `Shade` keeps the two terms apart — `ambientTerm = ambient × ao × mix(shade, 1, uNight)`, `lampTerm = (lamps + lampIndirect) × mix(1, ao, 0.25) × shade²` — and `colour = art × (ambientTerm × shape + lampTerm + sunBounce) × uSunColour`, so the sun/moon's `shape` (`SceneSunTerm`) darkens the **ambient (sky/moon) term only**; each lamp's own map (`ShadowLampSlot`, one per slot) removes only that lamp's term. `kSceneFS` (top-down) splits the same way — `lampPart` / `ambPart`, `oColor.rgb = uSunColour × (oColor.rgb × shape + lampArt × (1 − shape))` (water block alike) — so a moon shadow reads where the moon/sky is the light (a wall, a roof, a street between the lamp pools) and fades inside a pool by the lamp's share, and several lamps each cast their own shadow in their own direction. `ShadowLampSlot` keeps 22 % of a lamp through its own shadow in the GL builds (`kLampShadowStrength = 0.78`; the Vulkan programs add their own `kLampShadowFill` bounce and stay at 1.0), so a pedestrian's or a car's shadow in a pool is a shade of the pool, not a black cut-out |
| `SceneOcclusion(normal, world)` (turn 292) | the top-down view's baked ambient occlusion driven by the 3D normal: the same half-block volumes (`GLRenderer::SetOcclusion`, GL units 10/11, Vulkan bindings 9/10), the same axis weights and strength; `Shade` applies it as the top-down shader does — `ambient × ao`, lamps `× mix(1, ao, 0.25)`, the sun term untouched. 1.0 with AO off (classic preset) and beyond the map's border, where the volumes end. Turn 780: the up volume is sampled for a face turned down too (`w.z > 0.01`, the `n.z > 0` gate is gone) — the solid mass above a ceiling is what occludes it; a ceiling in an enclosed storey was as unoccluded as an open field |
| `SceneSpecular(normal, world, viewDir, tint, shininess, ndl, shadow)` | Blinn-Phong sun highlight (paint, glass, water) |
| `SceneSpecularMap(art, base)` | specular map from artwork brightness: a bright pixel (chrome, lens, painted highlight) reflects the sun, a dark one almost not at all — used by car and pedestrian models |
| `SceneWater(art, normal, world, time, out normal, out specTint, out shininess)` | water: two slow swells + three scrolled layers of an isotropic ripple map (clumps of waves instead of stripes), `uWaterSpecMap` (micro-normal + highlight + ridges), Schlick Fresnel with sky reflection and planar world reflection (`uReflectionTex`); returns `specTint`/`shininess` for `SceneSpecular` |
| `SceneFog(colour, world)` | fading into the sky colour with distance |

Inclusion: the fragment source inserts the `SCENE_CORE` marker (`PortScene::WithCore` replaces it with the core).
Three places read it:

* `shader_common.cpp` (`kLightingGlsl` → 3D world and models): the lamp loop calls `SceneLightContribution`, the highlight
  `SceneSpecular`, the fog `SceneFog`; the declarations of `uEye/uSunDir/uSunColour/uAmbientLight/uSkyColour/uFogDensity`
  moved to the core, so there is no duplicate set;
* `world3d.cpp`: the water block is now a call to `SceneWater` (no duplicate wave maths in the world shader);
* `gl_renderer.cpp` (top-down view): `CompileProgram` substitutes `SCENE_CORE` (3 lines, marked
  `// reG2-3D (docs-3d/UPSTREAM-3D.md)`), and `LightSum` calls `SceneLightContribution` on the grid lamp.
  The grid (per-cell light binning) stays — it is a top-down optimization, not part of the lighting model.

Verified: `wil`/`ste`/`bil` in 3D unchanged (302 705 / 346 625 / 364 015 triangles, identical screenshot), the top-down game
renders as before (screenshot `top_after.png`), no shader compilation errors in the log.

### Two lighting modes: classic and modern — one pass for both views (turn 143)

The **SHADERS** option in the GRAPHICS menu (on by default, stored in the registry as `port_3d_shaders`) switches the mode on the fly;
`REG2_3D_LIGHTING=classic` (or `0`) still restores the **original flat lighting** in both views as a
measurement switch: no sun, no shadows, no highlight, no water waving. By default (`modern`) both views compute the same surface
lighting with the same core functions (`port/3D/scene_shader.cpp`), so a street cannot have a different brightness in TPP than
in top-down at the same hour.

What belongs to the core (and not to one of the views) after turn 143:

| element | where | who calls it |
|---|---|---|
| `ShadowCoord`, `SceneShadow` (5×5 PCF, angle-dependent bias, box edge fade-out) | core | 3D world and top-down |
| `SceneSunTerm(n, world, out ndl, out shadow)` — sun shape: `uShadeLo + (1−uShadeLo)·clamp(ndl·shadow/max(sunDir.z, 0.02), 0, 1.2)`, and with `uModern = 0` simply 1,0 | core | `Shade` (3D world and models) and `kSceneFS` (top-down tiles) |
| `SceneWater`, `SceneSpecular`, `SceneSpecularMap` | core | 3D, models, top-down (`uModern` zeroes the highlight in classic mode) |
| turn 831 — water, the env cube, the tile specular map and our own lighting | `core.glsl` `SceneWater` (256² ripple map with a 5th octave, four warp layers, three crossing swells, a moving facet grid for sun glitter, crest foam, backlit scatter, fresnel 0.02+0.98·(1−N·V)^5, reflection ≤ 0.90, shininess ≤ 140), `lighting.glsl` `SceneFaceShade` (every face unshaded in modern) and `Shade` (environment reflection on glossy tiles: fresnel × gloss × spec-map strength × mip), `world_frag_main.glsl` (tile specular map, puddles use the cube), `tile_relief.cpp` `Result::mSpec` (R spec strength, G gloss, B sky weight), `scene_shader.cpp` `EnvCubePixels`/`EnvCubeMap` (64²×6 + mips, rebuilt when the sun/sky move 1/64), `pass3d.cpp` `EnvCubeTexture` + `EffectiveSun` (our own ambient: level brightness, own tint) | GL world pass binds the cube on unit 14 (`REG2_GL_ENV`, `uEnvCube`) and the tile spec map on unit 13 (`uTileSpec`); Vulkan world binds the tile spec map at binding 12 (`REG2_VK_TILE_SPEC`), no cube yet; top-down 2D keeps the analytic sky; with MODERN lighting the original's lighting (baked face colours, lid light levels, the map's own ambient) is cut from both views (turn 851: own ambient `OwnAmbient`, 2D face shade off) and the level's lamps stay with their own colours and brightness |
| `uShadeLo, uModern, uLightRight/Up/Fwd, uLightDepth, uLightExtent, uLightCentre, uShadowMap, uShadowTexel` | declarations in the core | filled by a single `PortPass3D::UploadLight` |

**Top-down in modern mode** (`PortFrame3D::TopDownLighting()`, called from `gbh_BeginScene` →
`GLRenderer::BeginScene`, i.e. before the game draws the first tile of the frame):

* the same time of day, sun and weather as in TPP (`UpdateLighting(focus)` — one function for both views);
* its own sun depth pass over the world blocks (`PortPass3D::BeginShadow` → `PortWorld3D::Draw` → `EndShadow`),
  so **buildings in top-down cast shadows** — the map reaches the scene program through `UploadLight` (unit 1);
* the scene shader computes the normal from geometry derivatives (`cross(dFdx(vWorld), dFdy(vWorld))`, and a tile is a quad
  in the world, so a wall has a horizontal normal), multiplies the tile lighting by `uSunColour·SceneSunTerm(...)` and adds the
  highlight (`SceneSpecular`);
* **water**: a tile that the tile set marks as water gets `SceneWater` (isotropic wave clumps from
  a procedural ripple map on unit 8, Fresnel with sky reflection, highlight; in 3D additionally a planar world mirror
  from unit 9 — see below). The game's tiles do not know they are water, so
  `gbh_api`'s `Resolve` marks the texture
  (`IRenderer::SetTextureWater` → `RTexture::mWater`, list from `PortWorld3D::IsWaterTexture`) and the scene program
  receives `uWaterTile` on every draw. The flag is **read on every `Resolve`**, not only at
  upload (turn 172): the water list is created in the 3D bake, which in top-down view may run after the first
  tile upload, and then top-down had no water at all (and the user saw "no water shader");
* the camera used to compute the Fresnel and the highlight half-vector is the GTA2 camera (south of the character,
  ~45° down, north at the top of the screen) — set only for those numbers, the tile projection itself stays the game's.

The depth pass leaves its own framebuffer, viewport, depth test and disabled scissor behind — `GLRenderer::BeginScene`
restores the state after it (`BindTarget`, `ApplyClip`, `glDisable(GL_DEPTH_TEST/CULL_FACE)`), because top-down draws right
after that.

The top-down shadow map has a **smaller box** (`kTopDownShadowExtent = 26` cells via
`PortPass3D::SetShadowExtent`, while the 3D pass goes back to 280): the top-down game shows a dozen or so cells, so the same
4096 map texels give a five times denser grid, and the depth pass draws a fraction of the geometry. The box is also
centred on **a whole cell**, and the map is drawn only when the character moves to another cell or the sun
shifts — the blocks do not move, so the image remains exactly the same as long as the box stands still. Measured
(240 frames, offscreen): modern top-down **5.0 ms/frame**, classic 2.3 ms (the difference is the 5×5 PCF on every
tile pixel), plus a one-off ~1.3 s for the bake and world upload on the first frame of a level.

Switches for checking: `REG2_3D_LIGHTING=classic|modern`,
`REG2_3D_TDSHADOWVIEW=<1|2|3>` (the top-down view shows **its own** numbers instead of the image: 1 — sun shape, shadow,
N·L; 2 — depth from the map vs receiver depth; 3 — world position in the pixel), `REG2_3D_TDSHADOWDBG=1` (what the
top-down map was built from), `REG2_3D_SHADELO`, `REG2_3D_SUNZ`, `REG2_3D_LIGHTDBG`, `REG2_3D_SHADOWVIEW` (3D world),
`REG2_3D_NONEARSHADOW` / `REG2_3D_NOSPRITECASTERS` (3D — comparison with the near cascade and sprite cards).

**Why there were "no shadows" in top-down (turn 155 → fixed in 156).** The shader has been there since turn 143 and the sun
shadow map is also drawn from top-down (`[tdshadow] … shadow 773/7100`), but the top-down view shows only ~6 × 8
cells. Two things hid it:

1. **The street in one shadow.** With the sun at 0.35–0.76 (the old floor `REG2_3D_SUNZ` and noon) the whole visible street
   lies in the buildings' shadow (shadow median 2.4 cells). `tools/audit/suncheck.py` (rays from bake triangles toward
   the sun) computed: 13:00 — 0 % sunny road with the sun at 0.35, 6 % at 0.76; 15:00–18:00 — 0 %. The floor
   `sMinSunZ` is now **0.78** (default): 12:00 and 13:00 18.4 % / 13.8 %, 15:00–18:00 12.6 % — a building's shadow has a
   sunny road beside it at any hour, so it is visible right after launch (screenshots `/tmp/td_*.png`).
2. **Full ambient disabled the shader.** `RenderVerts` in `gbh_api.cpp` computed `lit = FLAG_LIGHTING && (!fullAmbient || …)`,
   and by day `day_night.cpp` gives ambient 255 → `lit=false`, `perPixel=false`, and sun and shadow in the shader are computed
   only in `if (uPerPixel != 0 && vLit > 0.5)`. Now with `mPerPixelLighting` the `lit` path is enabled
   also under full ambient.

**Sprites cast and receive shadows in top-down (turn 156).** `port/3D/tdsprites.cpp` captures sprites
in `HideSprite` (top-down view) when `Sprite::CastsShadow()` is true — objects with `mHasShadows` (fences,
decorations) and pedestrians and cars without a 3D model (turn 245 moved pedestrians and cars to models: `CarShadow`/`PedShadow`). The card is the sprite's rectangle with its `mpVisualShape` and angle; `DrawShadow` draws it into the
sun map with a shader with **texture alpha test** (`anchor` alpha < 0.5 — cut-out), so a fence or grate lets light through
where it is transparent. A card can "face the sun" (`Card::mFacesSun`): a pedestrian without a model then keeps
one silhouette regardless of the sprite's rotation. The card set is hashed by fields (`Commit()`), and the shadow map
is redrawn also when sprites change. In the lamp pass the cards go through the lamp projection (`uLampPass > 0.5`) —
the condition `> 1.5` let them through the sun projection and gave scattered spots in the light pool (turn 245). Receivers (tiles and sprites) compute the shadow from the same pass, because the `lit` path works for them
by day too; `REG2_3D_TDNOSPRITES=1` disables casting sprites for comparison.

**Top-down shadow maps are rendered by Vulkan (turn 343).** `PortPass3D::TopDownShadowsVulkan()` (default when the
Vulkan path is on; `REG2_3D_TDGL=1` brings the GL depth passes back) runs `VulkanShadowMaps(1)` for the sun map and
`VulkanShadowMaps(4)` for the lamp atlas and uploads the depth floats into the GL depth textures the 2D shader
samples — the result is bit-identical to the GL pass (turn 345: the td sprite cards are in it too — they ride the
world's depth pipeline as quads). `REG2_3D_TDSHADOWDUMP=<file.pgm>` dumps the uploaded map (written from the floats
that are uploaded). **Turn 514**: on a GLES context (the EGL build the game runs in on Linux and Android) that upload
was typed `GL_FLOAT`, which GLES refuses for a depth texture (`GL_INVALID_OPERATION`, 0x502) — the map never landed
and the classic 2D view had no sun shadow at all while the Vulkan backend rendered it every frame. Both maps (the
sun's and the lamp atlas) now go in as normalised `GL_UNSIGNED_INT`; `REG2_3D_TDSHADOWDBG=1` prints the upload's
GL error (`[render3d] tdex: … err 0x…`) and the fixed path matches the GL-map frame (mean diff 0.23).

**RENDERER: OPENGL or VULKAN (Turn 353; OPENGL default since turn 366).** The 3D layer has two independent back-ends
and the **RENDERER** option in the GRAPHICS menu (registry `port_3d_renderer`: `0` OPENGL, `1` VULKAN) says which one
runs the 3D layer. A value never saved reads the default (`PortOptions3D::DefaultRenderer`,
[options3d.cpp](../port/3D/options3d.cpp)): **OPENGL** (the restored classic back-end — top-down tiles + GL shadow
maps, GL 3D view); VULKAN is the independent option. The backend switches read the option live (`VulkanFramePath()` in
`pass3d.cpp` = `PortOptions3D::VulkanRenderer()`, `VulkanRetainOn()` in `world3d.cpp` = `PortOptions3D::VulkanRetain()`),
recomputed only when the registry generation moves, so a change in the frontend or the pause menu takes effect on the
next frame with no reload:

| RENDERER | 3D view (TPP) and top-down view | CPU world copies (26 MB) |
|---|---|---|
| OPENGL | the GL 3D passes (top-down: the same pipeline, sprites instead of models — turn 486) | desktop: kept (a switch to VULKAN needs no level reload); phone: freed after the bake |
| VULKAN | the Vulkan frame path (`VulkanOnly` skips the GL rasterisation; top-down: turn 355, sprites instead of models) | kept |

Switching VULKAN → OPENGL clears `sVkFrameLastOk` (`PumpModelShots`) so the next Vulkan frame — when switching back —
starts with the GL picture drawn under it. `REG2_3D_VULKAN=0` / `REG2_3D_VULKANFRAME=0` stay measurement overrides of
the option (`REG2_3D_VULKAN=0` still frees the CPU copies). The top-down view's old 2D frame (the game's own tiles and
sprites through the 2D shader, the GL depth-pass/Vulkan shadow maps above) is only reached with `REG2_3D_TD2D=1`
(or when the 3D world/pass is not there to replace it); `REG2_3D_TDGL=1` and `TopDownShadowsVulkan()` belong to that
classic frame.

**Top-down on the 3D pipeline in OPENGL (turn 486).** In both back-ends the top-down (2D) view is now the 3D render
from the game's own top-down camera (`CurrentTopDownPose`), with the game's sprites as billboards instead of the 3D
models (`SpritesInsteadOfModels`), so the top-down and 3D views share one lighting, shadow and post picture:

- `frame3d.cpp` `PollToggle`: a second flag `sTopDown3D = !sTppOn` (off with `REG2_3D_TD2D=1`) next to
  `sVkTopDown = sTopDown3D && VulkanRenderer()`. The shared top-down decisions read `sTopDown3D` — `HideSprite` (sprites
  become billboards), `SkipsWorld2D` (the game's tiles are skipped, only while `sWorldBaked && HasGeometry() &&
  PortPass3D::Ready()`), `TopDownLighting` (returns early: the 3D frame owns the shadow maps), the camera pose
  (`CameraForward(kTopDownYaw, kTopDownPitch)` from `gViewCamera->mCurPos` at `top.mHeight`, aspect from the game's
  screen), the sound listener (2D listener stays) and the "reach 46" object loop. FXAA apart, `PortPass3D::SetTopDownFrame(sVkTopDown)`
  stays Vulkan-only: only the Vulkan top-down skips its post pass; the GL top-down runs the full GL frame (world,
  models/sprites, post, compose) like the 3D view, but without the motion blur (`PresentTpp` hands it this frame's own
  camera as the last one). `TppActive()` stays false — gameplay, controls, HUD and aim remain the 2D ones.
- No change to the 3D view, the V-key swoop (models still dissolve into sprites at the top-down end, turn 483) or the
  Vulkan path; the classic 2D top-down is `REG2_3D_TD2D=1`.
- Measured (hidden, 2560×1440, RX 9070 XT, RENDERER = OPENGL, spawn 44.5,102, modern lighting): the top-down frame is
  the 3D room with the same shader and shadows as TPP (classic 2D vs new top-down picture MAD 49.9/255), `view tpp`
  → `view 2d` returns the same top-down 3D picture (MAD 0.37/255, only the clock), 59–84 fps; the Vulkan renderer's
  top-down frame unchanged (same picture as GL top-down).

**Top-down shadows come from the 3D models, the sprites show the car (turn 510).** In the top-down 3D view a car or a
body with a model is still the game's sprite billboard in the colour picture, but it casts its 3D model's shadow, the
same silhouette the 3D view casts:
- `frame3d.cpp` `HideSprite` (flagged by `sTopDown3D`): the sprite billboard is added with `castsShadow = false`
  (`addBillboard(fade, castsShadow)`) and the model is added normally and marked `PortModels3DDraw::SetLastShadowOnly(true)`;
  the view-change dissolve is held at 1 for it (`modelBlend = 1`) and `NoteTppCar` is skipped (no aimed-car card in
  the top-down view). `REG2_3D_SPRITES` / `REG2_3D_TOPDOWN3D` (the new global `sSpritesForced`) keep pure sprite
  stand-ins with card shadows; TPP is unchanged (`shadowModel` is false there).
- `frame3d.cpp` `AddTopDownQuad`: what the game draws as quads of its own beside its sprites (the blood of
  `port/src/blood_effects.cpp`, the legs and the torso of TWIN STICK's `DrawLegs` in place of the player's card,
  `DropSprite`) goes onto the picture too, in the game's order, so the cars and people drawn later cover it. A run of
  quads with one texture is one card with its own triangles (`AddFlatQuad`, `Instance::mFirstVert`, `SpriteVerts()`).
- `models3d_draw.{hpp,cpp}`: `Instance::mShadowOnly` (default false) and `SetLastShadowOnly(bool)`; `Draw` skips
  `mShadowOnly` instances in the colour and mirror passes, so they only go into the sun's depth maps and the lamp
  tiles (their `ShadowCasterHash` includes them).
- `shader/models_sprite.vert.glsl`: looking straight down (`lying = smoothstep(0.80, 0.95, clamp(-uFwd.z, 0, 1))`,
  1 in the top-down view, 0 in TPP) the card's centre drops by half its height minus 0.02
  (`centre = uCentre - vec3(0, 0, lying * (uSize.y * 0.5 - 0.02))`) so the billboard lies on the sprite's own base
  layer (its road footprint, no parallax from the elevated card), and the depth passes use the same map-plane
  `turn` and `centre` when looking down (a fence/lamp/prop card's own shadow belongs to the picture on screen,
  instead of an unrotated camera-axis rectangle floating half the sprite height up).

**Top-down 3D sprites are the 2D picture's own texels, drawn over the world (turn 540).** The top-down 3D view
(turn 486) shows the game's sprites; four things in that pass were fixed (TPP/classic 2D unchanged):
- The colour sprite pass runs with the depth test off in turn 540 (`PortModels3DDraw::SetTopDownSprites`, set from
  `PollToggle` as `sTopDown3D`; `topDownCards = sTopDownSprites && !depthPass` in `models3d_draw.cpp` `Draw`), so
  cards drew in the game's own order like the classic 2D renderer: a later card covers an earlier one at the same
  depth. The Vulkan capture of the same cards passed `depthWrite 0, depthTest 0` (sprite pipeline 2). **Turn 559:
  depth-tested against the world** (the GL pass keeps `GL_DEPTH_TEST` on with `glDepthMask(GL_FALSE)` for the
  top-down cards, the Vulkan capture passes `depthWrite 0, depthTest 1`, sprite pipeline 1), so the map geometry of
  a layer at or above the sprite — a bridge deck, a walkway, a wall face, as the game's blocks drawn after that
  layer's sprites cover them in the classic 2D renderer — hides the card; the cards still write no depth, so a
  pile-up keeps the game's order. A card lies 2 cm over its own layer (the shader's `0.02` lift), so the ground it
  stands on does not z-fight it.
- **Turn 570: the top-down cards take the normal scene lighting and shading.** The shared `Shade` (`lighting.glsl`)
  has a ninth `plain` argument from turn 559 (`ambient = uAmbientLight`, no GI, no sun shape/shadow, no sun bounce,
  no sun tint, no specular, and `models_sprite.frag.glsl` skips `FogAndFade`), which the top-down cards used until
  turn 570 to keep the classic 2D colours. It is now off by default: the cards go through the full
  `Shade` + `FogAndFade` like the world and the 3D models — sun shape, the sun/lamp shadow maps queried at
  `uSpriteSunLift` (above their own shadow-only model), GI/AO, specular, fog — so cars, peds and other sprites darken
  in shadows and pick up the hour's light. `REG2_3D_SPRITEPLAIN=1` restores the turn-559 flat 2D lighting for an
  A/B (GL `sSpritePlain`, Vulkan `SpriteDraw::mPlain` → `SpriteFrame` row 3.w).
- The cards sample the art at its own resolution: `SpriteTextureCrisp` (`SpriteTex::mCrispId`, GL_NEAREST, no mips,
  `PortVkModels::kNearest`) instead of the 4× Lanczos upscale the 3D surfaces use; `planTiers` skips `mShadowOnly`
  instances (no car-sheet uploads for a pass that does not draw the model).
  **Turn 569: that texture is the sprite's original pixels — never the lacquer.** `AnalyzeCarSpritePaint` writes
  its flat-paint/lacquered-shade copy into `SpriteTex::mPaintSource`; `mSource` stays the game's own pixels, and
  `SpriteTextureCrisp` uploads `mSource`. The 3D car models and their sheet read `SpritePaintPixels()` (the
  `mPaintSource` copy when the analyser built one), so the top-down cards cannot see a sprite that `ReadCarLook` /
  `CarPartSamples` asked for as a car paint source first. (The GL top-down frame has no motion blur: it
  smeared the cards because the top-down camera follows the player.)
- **Turn 633: the top-down cards take the game's own sprite layer, damage/door texture and night lights.** The
  classic 2D renderer (`Sprite::Draw`) swaps a car's texture for the damage mask (`DamageAreaFlags::GetOrBuildDamageMask`
  over `mDamagedAreas`: the damage deltas and the door-opening animation bits `Car_Door::Service` sets), draws the
  light deltas as a second, unlit colour-keyed quad at dusk/night (`pgbh_DrawQuad(128, …)`) and depth-orders the
  sprite by `Sprite::ComputeZLayer()` (painted after the map blocks of its layer, before the layer above). The
  top-down 3D view intercepted `Sprite::Draw` and showed only the base sprite texture depth-tested at its own z, so
  cars never showed damage or open doors and a ramp clipped the card. `HideSprite`'s `addBillboard` now resolves the
  car's card texture through `CarCardTextures` (the original sequence: `GetOrBuildDamageMask` + the global light
  mask from `HasBottomLeftRoofLight` / `IsFbiCar`, `SetCarDamageTextureSizeAndPalette` when rebuilt) into a
  `DerivedSprite` snapshot keyed by (sprite index, delta bits, palette, lights layer) — the mask cache's STexture is
  reused by other cars, so its pixels are copied once per key and served by `LoadSpritePixels` — and at dusk/night
  adds the lights-only quad (`Instance::mUnlitCard` → `uSpriteUnlit`, GL and Vulkan). The card's depth test uses
  `Instance::mDepthZ` (`SetLastDepthZ`, GL uniform `uSpriteDepthZ`, Vulkan `SpriteDraw::mDepthZ` → `SpriteFrame` row
  4.y): the sprite vertex shader projects the vertex at `w.xy, uSpriteDepthZ` and keeps that depth while the card
  stays at its own world position on screen. `HideSprite` passes `ComputeZLayer() + 1 + 0.02` there, which for a flat
  ground sprite is the same plane it used before and on a ramp is the top of the sprite's layer.

- A card lying under its own shadow-only model (turn 510) queries the shadow maps at the model's roof:
  `Instance::mSunLift` / `SetLastSunLift`, set in `HideSprite`'s `shadowModel` block to
  `ModelTopHeight(model, scale, 0.50) + 0.08` (the classic top-down view's `SetCarSpriteShadowLift` equivalent; what
  rides on a car, a turret or a gang's sign, takes the car's lift, `sRiders`), GL
  uniform `uSpriteSunLift`, Vulkan `SpriteDraw::mLift` → `SpriteFrame` row 3.z. `lighting.glsl`'s `Shade` has an
  8-argument form taking the shadow query point separately (`SceneSunTerm` and `ShadowLampSlot` use it); the
  7-argument form forwards `world`.
- `HideSprite`'s attached-turret hide (`water_cannon_114` / `tank_cannon_148` / `248`) now requires `!sTopDown3D`
  (the owner's model is only a caster there, so the cannon sprite is the picture), and `AddCraneArt` returns early in
  the top-down 3D view (the game's own crane sprites are already billboards there; the 3D stand-in duplicated them and
  added a visible mast model).

**OPENGL top-down at LIGHTING = NOON (turn 366).** The game clears `gLightingDrawFlag` when its LIGHTING option is
NOON (`Init_FrameRateLightingAndExplodingScores` in `Source/winmain.cpp`), so every tile and sprite is drawn without
`FLAG_LIGHTING`. The modern top-down pass (the sun, its shadow map, the NPC and car shadows, the glint) hung on that
flag and therefore never ran from sunrise to sunset in the fixed-noon mode: the classic OpenGL top-down looked like
the original renderer with no shaders and no NPC shadows. `RenderVerts` (`port/renderer/gbh_api.cpp`) now treats world
draws as lit when SHADERS is on and the per-pixel path is enabled (`PortLighting::Modern() && mPerPixelLighting`),
even without the game's flag; classic mode keeps the original's test. Screen quads (HUD/menus) stay unlit.

**Interface bypasses the shaders (turn 378).** The frontend background art is drawn by `gbh_BlitImage` as an exact
`FLAG_INTERNAL_BLIT` quad at z 1.0, so the modern per-pixel path (`modernWorld`, turn 366) treated it as world
geometry and sometimes shaded it with the sun's `uShadeLo` (the main-menu GTA2 logo at half brightness after quitting).
`port/renderer/gbh_api.cpp` `RenderVerts` now classifies `FLAG_INTERNAL_BLIT`, the screen quads and every draw of a
frontend frame (`port_SetFrontendRendering`, set by `Frontend::Render`) as interface, and the port's own pictures,
minimap, reticle and flat rects pass `RS_UI`; `GLRenderer::DrawTriangles` forces them to the unlit shader variant and
`uUi` keeps them out of the bloom source. HUD/menus/frontend therefore carry no sun, shadows, AO or bloom; world tiles,
sprites and 3D models are unchanged. Verified hidden 2560×1440 through frontend → game → quit → Back to Main Menu:
the lit menu logo (user screenshot: white 255 → 128, red 189,8,24 → 94,4,12) reads raw TGA again (white 255,251,255 after
GBH's 565 conversion, red 189,8,24); top-down in-game shadows, HUD and pause screen unchanged.

**OPENGL pre-Vulkan parity (turn 371).** Three more pieces were restored so the classic back-end matches the
pre-Vulkan look in both views, while Vulkan keeps its own path:

- `port/3D/shader/lighting.glsl` `Shade`: the global ambient hemisphere (turn 329) is inside
  `#ifdef REG2_VK_UNIFORMS`; OPENGL lights every face with the turn 293 flat `uAmbientLight`, the top-down tile
  ambient, at every hour.
- `port/3D/pass3d.cpp` `ShadowSize()`: in OPENGL (`!PortOptions3D::VulkanRenderer()`) the top-down 32-cell box
  renders into the configured 8192-texel map, the same box, size, texel size, bias and PCF edge as the 3D view's
  near cascade (turn 253 parity). Only the Vulkan top-down capture, which reads the map back, keeps the turn 343
  scaled map (1024 for the 32-cell box).
- `port/renderer/gbh_api.cpp` `UploadLights()` `unlitAmbient`: NOON (`!gLighting`) is full day, so the modern
  top-down pass takes `unlitAmbient = 1` and multiplies the ambient by the tile's own face shade exactly as the 3D
  `Shade` does; `gbh_AddLight()` scales brightness by `gLighting ? gLightScale : 0` so the street lamps stay off
  at NOON (the 3D view's `PortDayNight::LightingAtHour` has `mLights = 0` there). `port/src/day_night.cpp`
  `SetAmbient()` fixed-look branch sets `sLights = gLighting ? 1 : 0`.
- Measured (OPENGL, SHADERS on, AO on, NOON, hour 12, spawn 44.5,102, 2560×1440): top-down 2D vs 3D straight-down
  ratio 0.92, MAD 4.65/255; 2D 135–144 fps with the 8192 GL map; Vulkan RENDERER still works (`renderer=vulkan`,
  107 fps 2D).

**Cars in top-down cast shadows with their 3D model (turn 159).** A car's sprite is a top-down view; stood up as a
vertical card and cast toward the sun it produced a jagged, "pieced-together" rectangle (visible especially on the road).
`HideSprite` in top-down view recognizes a `Car` and instead of a card stores `CarShadow` (`models3d_draw.hpp`: model from
`PortModels3D::FindCar`, position, angle, scale, plan from the game table, doors from `Car_Door`, damage). The set is
hashed together with the sprite cards (`CommitCarShadows`), and in the sun pass `DrawCarShadows` draws the cars with the
same model program as the 3D view (in `BeginShadow` `uShadowPass` turns it into a depth pass, with doors and
dents). A car without a model (or with `REG2_3D_SPRITES=1`) falls back to a sprite card.
`REG2_3D_TDNOCARMODELS=1` disables car models in the shadow map (comparison with/without).
The car model in the shadow map stands exactly above the car sprite, so a shadow query computed at the sprite's feet
hit the car and the body was always shaded. The car sprite gets in `RenderVerts` (flag via
`PortTdSprites::SetCarSpriteShadowLift`, attribute `aCarLift` in `RVertex`) a **shadow query lift to the roof**
(model height + 0.08 cell): sun shape, colour, lamps, ambient and AO are still computed normally, and the
model's shadow still falls on the road around the car.

**Lamp shadows in top-down (turn 179).** In top-down only sun/moon shadows worked; street lamps shone
without their own shadows. `TopDownLighting` now calls `GatherFrameLights` (the same light list as TPP — extracted
from `frame3d.cpp` into one function) and after the sun map draws the lamp atlas (`BeginLampShadows` → `BeginLampShadowPass`:
world + trees + sprite cards + car models → `EndLampShadowPass`), **16 slots in a 4×4 atlas of 1024² each** (turn 182).
**Lamp shadow computed vertically (turn 199).** The game casts street lamp light as a flat pool under the lamp — `LightSum`
has no direction, light is a point with a range — and the lamp shadow map was perspective-projected from the lamp
head (`fwd = (0,0,−1)` from a height of 3.5 cells), so a wall 3 cells away, a cable over the street or a car beside
the post cast a shadow long across half the street. For point lamps (not car headlights — those have `mBeam` and stay with
beam perspective) the shadow camera now stands **120 cells above the light** and looks straight down: `tan = extent / 120`
for `extent = pool + 0.9` (the tile covers only the pool, so the resolution is ~85 texels/cell instead of ~24),
`near = 120 − 48`, `far = 120 + 4`, and the culling reach (`LampShadowReach`) is `extent + 1.5` — not `far + 1`, because
with the camera 120 cells up the pass would draw the whole city. `uLampPosA` is still the light position (used by
`SceneLampShadow` to match the slot), `uLampShadowPosA` was added — the shadow camera position. The projection is so wide that it is
practically orthographic: the shadow sits under the casting object (car, cable, roof edge) and the pool looks as
under the lamp.
The bias in the lamp map depends on the receiver plane (`ShadowLampSlot` computes it from the geometric normal
from `dFdx/dFdy(world)`, like the sun's `ShadowTaps`), and models in the depth pass are drawn with culling of walls
facing away from the lamp (`glCullFace(GL_FRONT)`), so a car/pedestrian does not cast a striped
self-shadow on itself; `glPolygonOffset(2, 2)` in the lamp pass removes residual z-fighting. The top-down shader multiplies each lamp
by its shadow: `SceneLampShadow` in `SCENE_CORE` matches the `LightSum` light to a slot by position (street lamp within
0.7 cell, headlight beam within 2 cells due to 3D light smoothing), so the shadow hits only the lamp
whose map was drawn. **Shadow clipping at the map edge**: the lamp map frustum had `tan = 3.0`, which for a lamp
1.5 cells above the road covered only ~4.5 cells, while the light pool reaches 5.8 — the outer ring of the pool had no
map and the shadow ended in a straight line ("cuts off between tiles"). `tan` is now 6.0 for a street lamp (2.4 for a
beam), so the whole pool has a shadow. `uShadowPass > 1.5` in the sprite shader (`tdsprites.cpp`) projects the card via
`ProjectLamp` in the lamp pass; unit 4 in `gl_renderer.cpp` gets the lamp atlas. Lamp maps are drawn each
frame only when there is any lamp in range (zero by day); trees are added once for 12 slots.
**Turn 184**: the lamp map frustum is computed from its **height above the floor** (`SetLampGroundQuery`/`LampGroundZ`:
`tan = max(6, (sqrt(range² − h²) + 0.45)/h)`, max 24) — a lamp 0.5 cell above the road with a fixed tan of 6
had a map only over ~3 cells of a 5-cell pool and the shadow cut off halfway through the pool. The tile edge fades the shadow with
`smoothstep` instead of a hard cut, and flat cut-out batches from the map (posts, fences, grates) no longer cast
lamp shadows in the `lampPass` pass (`world3d.cpp`) — they gave huge, wedge-shaped post shadows that changed with the
view; in the sun pass they still cast.
**Turn 387: the shadow camera is back at the lamp head.** The 120-cell overhead camera of turn 199 laid every lamp's
shadow straight under its caster — one directionless shadow for every light in the street, which the user asked to
replace with shadows falling from several light sources in their own directions. For a plain lamp `BeginLampShadows`
now sets `eyeHeight = max(height, 2.2)` (the light's own height, raised so a low wall lamp does not stretch a body's
shadow half across the street), `out.mShadowPos = {x, y, ground + eyeHeight}`, `out.mTan = extent / eyeHeight` for
`extent = sqrt(range² − height²) + 0.9`, `near = 0.05`, `far = eyeHeight + 1` and `reach = extent + 2.5` (the culling
reach is measured from the lamp, as before). The tile now holds the pool from the lamp's own point of view, so a wall
or a body throws its shadow away from the light that lights it. `ShadowLampSlot` keeps 22 % of the lamp through its own
shadow in the GL builds (`kLampShadowStrength = 0.78`, the Vulkan programs keep their own `kLampShadowFill`), so the
shadow is a shade of the pool and not a black cut-out. Beams (car headlights) keep their own perspective.

**Why shadows in 3D were blurry and less detailed than in top-down (turn 157).** The same shader
(`SceneShadow`, 5×5 PCF with a per-pixel rotation) gets in both views **the same 4096-texel map, but a different box
size**: top-down asks for 26 cells per side (`kTopDownShadowExtent`), 3D for 280 (`kShadowExtent`), so:

| | box (side) | texel | PCF radius (5×5 at 1.0 texel) |
| --- | --- | --- | --- |
| top-down | 52 cells | 1.27 cm | ~4.5 cm |
| 3D, far map (turn 176) | 560 cells | 13.7 cm | ~49 cm |
| 3D, near cascade (turn 176) | 96 cells | 2.34 cm | ~8.4 cm |

In addition, in 3D close up a 6.35 cm texel at 4 cells from the camera is about 22 px at 1440p (FOV 1.05 rad),
so 5×5 PCF blurred the edge over more than 200 px — the same shadow, but soft and without detail. A second reason:
the 3D depth pass **skipped sprites** (`sSpriteProgram` drew only in the visible pass), so decorations
that cast shadows in top-down (fences, grates, lamps as objects, crates) cast nothing in 3D.

Fixes:

- **near cascade in 3D** (`BeginShadowNear`/`EndShadowNear` in `pass3d.cpp`): a second 4096 map in the same
  sun direction and with the same centre (the character), but in a ±48-cell box and with a ±68 depth range (better
  depth precision). `SceneShadow` computes both shadows and blends them with the weight `1 - smoothstep(0.80, 0.96, edgeNear)` — in the middle of the
  box the shadow has a density close to top-down's, at the edge it smoothly transitions to the far map. It is enabled only when
  the main box is wider than 96 cells (i.e. in 3D; top-down stays on one map and is pixel-for-pixel the same).
- **sprites cast shadows in 3D**: the sprite card in the depth pass (`uShadowPass`) is now a vertical card at the
  sprite's angle (`uAngle`), with the same alpha test (`texture(...).a < 0.4 → discard`), rather than a camera
  billboard; `AddSprite(..., castsShadow)` takes `Sprite::CastsShadow()` from the game. Decals (`mFlat`) and sprites without
  `CastsShadow()` do not cast. As a result decorations have the same shadows in 3D as in top-down.

Switches: `REG2_3D_NONEARSHADOW=1` (without the near cascade — for comparison), `REG2_3D_NOSPRITECASTERS=1` (without
sprite cards in the 3D depth pass), `REG2_3D_NEARSHADOWSHOT=<pgm>` (screenshot of the near map, desktop GL only),
`REG2_3D_NONEARCACHE=1` (near cascade redrawn every frame — turn 386 cache A/B).

### Lighting comes from the game (turn 114, rewritten in 115)

Top-down has no sun: a tile is **art × (ambient + lights)**. 3D computes exactly the same (`Shade` in
`shader_common.cpp`: no gamma decoding, no ACES, no "grade"), and the sun/moon adds only as a *shape*
on top of that light (`uShadeLo` for a wall facing away from the sun, the shadow takes the rest) plus its own highlight (specular).
Textures no longer have any added layers (relief from luminance, wet road, grass grain, paint grain) — the art is what the original
drew. (Turn 546 brought a seam-matched relief back on the user's request: every 64x64 tile has a normal map and an
80x80 padded albedo, `PortTileRelief` in `port/3D/tile_relief.cpp`, sampled through `uTileNrm`; the tile's
border heights agree with the tiles the map puts next to it, so the bumps of neighbours line up. Turn 562 raised
it: the bake's height 0.05 → 0.14 cells, the stored normals' tilt 8° mean / 18° p90 → 20° / 42°, the height field
centred on 0.5 per connected group of matched tiles, 8 texels of neighbour padding (was 4), `REG2_3D_BUMPSTRENGTH`
default 1.0 and `REG2_3D_PARALLAX` default 5. Turn 606 went deeper and smoother: the height field is smoothed (6
passes of [1 2 1]/4, `REG2_3D_BUMPBLUR`) before the normals and the parallax depth are taken from it, the bake's
height is 0.70 cells and `REG2_3D_PARALLAX` defaults to 6 — normals 29.4° mean / 60.7° p90 (was 19.6 / 42.2) with
the texel-to-texel tilt step down 13.0° → 8.8°. Turn 624 takes the relief off the carriageway: a road tile keeps
its padded albedo and stays in the seam/height graph for the pavement's padding, but gets the flat normal, so the
painted lane lines, arrows, STOP lettering and zebra crossings read as flat paint instead of raised ridges with a
shadowed side (`PortTileRelief::TileInput::mRoad`, `Config::mRoadRelief` off by default, `REG2_3D_BUMPROAD=1`
gives the road its relief back; bil 69 road tiles, the arrow lids plus the `road_junction_special` spec).
`REG2_3D_BUMP=0` returns the flat look; the classic 2D view stays flat.)

Frame lights: `LightGrid::CollectLightsInArea` (`Source/Light.cpp`, 220 cells around the 3D camera) — the same
`Light` objects as in top-down (flicker, range, colour, time-of-day share) — plus `port_FrameLights` (headlights, brake lights, lamp glow, fire, explosions) with duplicate culling. `Frame_lights.hpp` moves the numbers to `PortPass3D::SetDynamicLights`,
and the shader computes them like `LightSum`: linear falloff, ceiling, beams, limit 0.6 on the sum of beams.
3D keeps **256** strongest lights from a 220-cell range (`kMaxDynLights = 256` in GLSL and `kMaxDynamicLights` in
`pass3d.cpp`, turn 236; formerly 128 in 204), and `SmoothLights` (buffer of 512) submits all active lights first and only then
the fading ones; lights from the previous frame get a hysteresis multiplier of 1.25 within a 2-cell range so the ranking does not flicker at
the boundary (turn 174, limit raised in 176, 204 and 236). Every lamp also gives a **glint** (Blinn–Phong: `lampSpec` in
`Shade` × `specular`) with strength depending on material smoothness — on wet asphalt and chrome it is visible under the lamp, on
matte tiles it is not.

**The light-loop pattern in `Shade` (turn 242)**: the loop first reads **only** `uDynPosRange[i]` (position + range) and
rejects a light by `dot(toLamp, toLamp) > r²` — colour, ceiling, beam and shadow slot are fetched only for a light
the pixel actually reaches (previously `SceneLightContribution` received all arguments and returned zero after
an internal test). In addition, the 256 lights are **grouped in 16s** on the CPU side (`SetDynamicLights` sorts them by
Morton code and computes a bounding sphere per group from the lights' ranges, `uDynGroup[16]`); the shader first tests
one sphere per group and skips 16 lights with a single `dot`. In depth passes (sun shadow, lamp shadows) `UploadLight`
**does not send** the light arrays (256 × 3 vec4 + shadow slots × 16 lamp slots per frame), and the lamp shadow tile has a
**cache** (`LampShadowTileCache` in `frame3d.cpp`, key = light position + `ShadowCasterHash` of instances in range) and
is drawn only when the light moved, a caster changed or its sphere is in the camera view
(`SphereInCameraView`). Effect (TPP, wil 171.5,114.5, 2560×1440, RX 9070 XT): night **150 → ~280 fps** (frame period
6.4–6.9 → 3.2–3.6 ms), day unchanged (~500 fps); identical image (3 light phases, lamp shadows).

### Lighting comes from the game (turn 114)

3D has no lighting of its own for the level. The frame's light list is **the same list the game passes to its top-down
renderer** (`gbh_AddLight` → `gLights[256]`, summed by `LightSum` in gl_renderer.cpp):
`port_FrameLights()` (`port/3D/frame_lights.hpp`) hands it to `PortPass3D::SetDynamicLights`, and the shader
`Shade` computes it just like `LightSum` — linear falloff `(r−d)/r`, ceiling (`mCeiling`), beams (headlights,
brake lights, lamp glow: `mDir/mWidth/mBeam`) with the same limit `0.6` on the sum of beams. As a result a lamp, a headlight
or an explosion is the same light in both views: same colour, range, height, flicker (`Light::PoolUpdate`)
and the same share in the time of day (`gLightScale`, `port_SetAmbient`).

From the level clock (`PortDayNight::Lighting()` → `LevelLighting`) comes only what top-down does not have: the sun,
the moon and shadows — direction, colour and the sky/ground ambient (`SunForState` in frame3d.cpp). The hour is
`PortDayNight::Hour()`; with fixed NOON/DUSK the clock stands still (12:00 / 18:50), and `REG2_3D_HOUR` overrides it for tests.
Note: the real port registry is `~/.local/share/reG2/gta2_registry.ini` (or the per-user folder on Windows/macOS; the
copy in the game folder if you run with `--data`); there sits
`lighting` (0 NOON, 1 DUSK, 2 DAY-NIGHT CYCLE), `day_length` and `day_start`.

### Lighting: ambient, headlights, mipmaps (turn 47)

- **Ambient** (`SunForHour`): hemispheric sky light and ground reflection are ~2× stronger than before,
  and night has its own floor (moon). Reason: the renderer has no bounced light, so without this a wall in shadow
  dropped to ~1/3 of the lit brightness and the image read as "too dark". Measurement: day 0.329 → **0.383**,
  night 0.108 → **0.149** (mean V of the 3D frame).
- **Dynamic lights**: 6 point lights per frame in the shared shader (`uDynPos`, `uDynColour`,
  `uDynRange`, inverse-square falloff). Source: **car headlights** visible in the frame (two per car); the driven car has
  stronger and longer ones. Strength grows as the sun fades. API: `PortPass3D::SetDynamicLights()`.
- **Tile mipmaps**: `glGenerateMipmap` + `LINEAR_MIPMAP_LINEAR` (magnification still `NEAREST`) — distant tiles
  stopped shimmering.



New files in `port/renderer/`, `Source/` unchanged:

| file | what it does |
| --- | --- |
| `shader_common.{hpp,cpp}` | program compilation + shared GLSL: camera, light, tonemap |
| `pass3d.{hpp,cpp}` | camera, sun, off-screen target with depth, composition under the HUD |
| `world3d.{hpp,cpp}` | map mesh from captured triangles + tile textures |
| `models3d_draw.{hpp,cpp}` | car and ped models in the same camera |
| `tex_rgba.{hpp,cpp}` | sprite sheets as GL textures (mipmaps, trilinear filter) |

The sun comes from the level clock (`PortDayNight::Hour()`): 6:00 sunrise (orange), 12:00 neutral,
18:00 sunset, at night the moon.

**Culling**: each tile batch has a box; `Draw` rejects it with a frustum test (sphere vs. camera cone),
and then with a **line of sight** — a cell march on the `solid` grid (bit per cell and level, filled by the bake)
tells whether a wall stands between the eye and the batch. In the courtyard measurement: 743 batches drawn, 146 rejected.

**Geometry checks**: the bake counts how many blocks with a lid produced no triangle at all (642 of 85 657 — all of them tiles
with index 0, i.e. empty in the map data, so not missing geometry), and `world3d` after building the mesh reports: degenerate
triangles (rejected), normals outside families (axis-aligned, diagonal, slopes), UVs outside the tile, vertices outside
the level's eighths grid, non-finite values. In the last run: **0 UVs outside tiles, 0 vertices outside the grid,
0 non-finite**, 3.4 thousand degenerate (rejected).

**Shadows** are computed every frame in a separate pass: the world and models are drawn again, from the sun's position, into
a 2048² depth texture (`PortPass3D::BeginShadow/EndShadow`), and the lighting shader samples it with 5×5 PCF and an angle-dependent
bias. The light box is 60 cells around the character (`kShadowExtent = 30`), so the shadow is sharp near
the player and moves with him. Sun direction, colour and strength come from the clock, so **shadows change with the time of
day**: direction and shape of the shadow move with the sun's position (verified with top-down screenshots 09:00,
12:00, 16:00 and `REG2_3D_SUNDBG=1`; day A/B: 32.5 % of pixels differ with/without shadows). **Turn 184**: at night
directional moon shadows are **completely disabled** (`PortPass3D::SetSunShadowsEnabled`,
`uShadowTexel = 0`; A/B `NOLAMPSHADOW` vs `NOSHADOWS` = 0.0 % difference) and only perspective maps of
street lamps, headlights and other lights work (atlas of 16 slots 4×4×1024²). `REG2_3D_NOSHADOWS=1` disables
the pass, `REG2_3D_SHADOWSHOT=<file.pgm>` saves the shadow map itself for checking.

The lighting is physical in the sense one writes in a shader: albedo in linear space, the sun
`albedo · colour · N·L / π` with shadow, hemispherical ambient (sky/upper hemisphere, ground reflection/lower),
energy-conserving Blinn-Phong highlight (`(shininess+8)/25`), ACES tonemap and fog to the sky colour.

Water (turn 170 → 172 → 173): cells from `gmp_block_info` (`IsWaterTile`/`IsRemappedWaterTile`); a water tile in both
views gets `SceneWater` from the core (only in modern mode — in classic `uModern = 0` the original flat
artwork remains, the same in 3D and in top-down). Turn 173 removed the directional sine trains that gave the
water artificial diagonal stripes: `SceneWater` now computes in world cells:
- **two slow swells** (`ph1`, `ph2` — opposite directions, long waves) giving only a general rocking surface
  (`hs`, gradient `gs`), without banding the surface;
- **three layers of an isotropic ripple map** `uWaterSpecMap` (128×128, tiled, mipmapped) sampled in motion
  with scales 0.105 / 0.245 / 0.56 cells and different drift directions; each next layer is warped by the previous
  layer's normal (`uv += (w.rg−0.5)·0.06..0.075`), so ridges meet and break into clumps rather than
  running in parallel lines. The map is generated from **isotropic value noise** (octaves 5/11/23/41,
  periodic per side), not from a sum of sines — RG = ripple normal (`−∂h·11`), B = highlight (low + high
  octaves), A = ridge. The micro-normal (weights 0.85/0.65/0.45) with 0.46 tilt + 0.40 wave gradient gives the water
  normal; `hn` from the A layers and `hs`;
- **specular**: `specMap = clamp(0,30 + 0,50·w2.b + 0,25·(w3.b−0,5) + 0,30·smoothstep(0,35;0,85;artLuma), 0, 1,15)`
  → `specTint = 0,12 + 0,20·specMap`, `shininess = mix(36, 110, specMap)` (turn 173: gentler highlights so they
  do not cover the world reflection);
- **colour**: the tile's artwork stays (slightly cooled), troughs darker (`deep`), ridges brighter
  (`shallow`), ±10% modulation (`0.94 + 0.10·hn`), foam ≤ 0.06;
- **Schlick Fresnel** (`0.06 + 0.94·(1−N·V)^4`) with sky reflection: horizon brighter (`mix with white 0.60`)
  than zenith (`mix with blue 0.55`), mix `≤ 0.16 + 0.70·fres` (≤ 0.82);
- **planar world reflection (turn 173)**: `frame3d.cpp` before the main `PortPass3D::Begin` renders the world, models
  and sprites from a camera mirrored about the water plane (`PortWorld3D::WaterSurfaceZ()`, in `bil`/`wil` z = 1.0) into
  the `PortPass3D` target (RGBA8 + depth, same size as the frame; `BeginReflection`/`EndReflection`), clipping
  everything below `waterZ + 0.02` (`uReflectionClipOn`/`uReflectionClipZ` in the world, model and
  sprite shaders — water does not reflect itself). The target background has alpha 0 (no geometry), so `SceneWater` blends
  the sample from unit 9 (`uReflectionTex`) with the analytic sky reflection weighted by alpha; the sample is shifted by
  the wave normal (`warp ≈ 0.022 + 0.016·fres`) and blurred with three taps in premultiplied space. Classic
  mode and top-down do not draw this pass (`uReflectionOn = 0`), and `REG2_3D_NOWATERREFLECT=1` disables it for A/B;
  `REG2_3D_REFLECTIONSHOT=<png>` saves the reflection target itself. Measured cost (`harbor`, `GTA2GL_STATS`): ~0.8 ms
  per frame (`gpu wait` 9.61 with reflection vs 8.78 ms without);
- **reflection only with water in view (turn 229)**: the mirror pass is a second full scene, so it is not drawn when
  there is no water in view — `PortWorld3D::WaterInView()` tests 4×4-cell block boxes with water (bit grid
  `SetWaterBits` from the bake, because a batch box covers the whole map and the frustum would never reject it); blocks closer than
  `REG2_3D_REFLECTREACH` (60 cells, default) and without cut-outs enter the mirror, and the target has **half the resolution**
  (`ReflectionWidth/Height` in `pass3d.cpp` — water samples it through waves and blur anyway). `REG2_3D_WATERREFLECT=1`
  forces the reflection (A/B). Measurement: 461 → 589 FPS in TPP on an RX 9070 XT, 2560×1440;
- **drawing 2D under the 3D view (turn 229)**: in TPP `PortFrame3D::SkipsWorld2D()` skips tile drawing in `MapRenderer::Draw`
  (the image is painted over by `Compose` anyway); sprites still walk the grid, because models are built from them,
  and the bake (`Capturing()`) is never skipped. `REG2_3D_DRAW2D=1` restores 2D drawing (A/B);
- **rain rings and a softer mirror (turn 574)**: while it rains (`uRain`, 0 as soon as the rain stops, not
  the wet streets' `uWet`), `SceneWater` adds a grid of raindrop rings — a stateless hash (`SceneWaterHash`) gives every
  0.62-cell slot its own drop period and lifetime, the ring opens, widens and fades, and its rim tilts the normal (so the sky
  reflection, the mirror and the sun glint bend round it) plus a small bright lip in the colour; without rain
  the 3×3 loop is skipped entirely. The mirror blur is a five-tap premultiplied cross `0.0021/0.0032`
  (screen-scaled) instead of two taps, covering the half-resolution reflection's texels so steep reflected walls no
  longer show pixels; GL and Vulkan share the code (`core.glsl`; `WorldFrame` has uTime in row 20 and uRain in row 27 w).
- **frame timing (turn 229)**: `REG2_3D_PROF=1` → `[prof]` (3D passes from `frame3d.cpp`: period/present/far
  shadow/near shadow/lamp shadows/reflection/world/models/post/compose) and `[prof-loop]` (swap+wait, game draw,
  logic; `frame_loop.cpp`); `GTA2GL_STATS=<n>` prints `gpu wait`; `state` from the API has `fps=`; the API command
  `env <name> [<value>]` sets/clears a switch while the game runs, so an A/B fits one process;
- **renderer pass optimisation (turn 386)**: the frame's CPU time is the GL driver's draw-issue cost (`[prof]`
  pass times), so the per-batch state is gone and redundant cascade work is skipped:
  - **one packed world VBO** ([world3d.cpp](../port/3D/world3d.cpp)): the level's vertices live in a single
    buffer (`sPackedVbo`), `Batch::mFirst` is a batch's first vertex and `SetupBatchVao` sets the four attribute
    pointers once; both world draw paths (the depth-only program of the sun/lamp passes and the full world
    program) issue `glDrawArrays(GL_TRIANGLES, mFirst, mVertexCount)` — no `glBindBuffer`/`glVertexAttribPointer`
    per batch (was 9061 VBOs, 6 driver calls per batch in every pass: world, near/far shadow, lamp, reflection,
    top-down shadow). Measured world pass 1.07 → 0.29 ms, TPP frame 5.21 → 2.0 ms (190 → 496 fps, 2560×1440,
    spawn, RX 9070 XT, vsync off); the picture is bit-identical (same vertices, same order);
  - **near cascade early-out** ([core.glsl](../port/3D/shader/core.glsl) `SceneShadow`): the near cascade is
    sampled first and its crossfade weight decides which maps are read — weight 1 (inside the near box) returns
    the near result without sampling the far map's 25 taps, weight 0 (outside the fade) skips the near taps; a mix
    with weight 1 or 0 returned the other operand exactly, so the pixels are unchanged. Top-down
    (`uShadowNearTexel` 0) is unaffected; the Vulkan programs share the core;
  - **near cascade cache** ([frame3d.cpp](../port/3D/frame3d.cpp) `PresentTpp`): the near map is the static
    world plus the frame's instances, so the pass is skipped when the box, the sun and the casters
    (`PortModels3DDraw::ShadowCasterHash` over `PortPass3D::NearShadowExtent() * 1.42 + 8`) are the ones the map
    already holds. `REG2_3D_NONEARCACHE=1` forces the redraw (A/B); **turn 890**: a *caster-only* change now waits for
    the next tick — `REG2_3D_NEARSHADOWHZ` (default 160/s, `0` = every frame) — the map's own frame (box, sun, world)
    still redraws at once. With the vsync off at 1440p the near pass was 0.73 ms of the 2.4 ms frame (28 %); the cap
    took the frame 2.71 → 2.41 ms (370 → 414-422 fps), picture unchanged;
- **frame pacing with a swap that does not wait (turn 247)**: the loop gives a vsync-paced frame `refreshNs / 2` of
  headroom (`sLastPresent + refreshNs / 2`) so it still reaches the next vblank. A hidden or minimised window
  swaps at once, and there that half refresh became the pacing itself: two frames per refresh — 288 fps at a
  144 Hz screen — which pinned the GPU and one core at 100 % while the window was out of sight (measured: 288 fps
  hidden vs 144 fps on screen, `port_max_fps = 0`). `frame_loop.cpp` now measures the frame from the `kDraw` hand
  out to the next `Next` call: coming back in less than 3/4 of a refresh period marks the swap as not waiting
  (`sSwapWaits = false`), and the loop then paces itself at one frame per full refresh period instead of two.
  Measured after the fix: hidden 144 fps, on screen 144 fps (2560×1440 fullscreen, `port_max_fps = 0`,
  `port_vsync = 1`), GPU 45–55 % by day and ~70 % at night on an RX 9070 XT;
- **model loading fix (turn 173)**: the `PortModels3DDraw::Ensure` call in the top-down shadow pass
  (for tree shadows) landed on the first frame before `PresentTpp` loaded addons (`PortModels3D::Count() == 0`),
  and marked `sReady` without a built model program — after switching to TPP **all models disappeared**.
  Now `Ensure` builds the sprite program only once and does not mark readiness until models exist; after addons
  are loaded the model program is built on the next call.
The map lies on **unit 8** in both passes (`kWaterSpecMapUnit = 8`): `world3d.cpp` binds it together with
the shadows, and `gl_renderer.cpp` (upstream markers) in the modern top-down lighting block; the uniform
`uWaterSpecMap = 8` is set by both programs. The world reflection lies on **unit 9** and is sampled only by
the 3D world program (`gl_renderer` does not set `uReflectionOn`, so top-down stays with the sky reflection).
`REG2_3D_WATERDBG=1` prints in the bake the first water cells, bbox and cell count per 32×32 block (in `bil`:
12 water textures, 2231 cells, dense blocks y 0..31; in `wil`: 12 textures, 4860 cells).

### What changes after the bake: animated tiles, doors, scripted edits

The mesh is baked with the level, but the map is not fixed; `BakeWorld` (`frame3d.cpp`) follows it every frame.

- **Animated tiles** (conveyor belts, running signs, water): the bake captures such a tile under its own number, not
  the frame it shows, and `PortWorldBake::ShowTiles` points its faces at the frame the game shows now
  (`PortWorld3D::ShowTile`). For this every tile of the set is uploaded with the level, not only the ones on a face.
- **Doors** open by showing one tile after the other, the same way. Doors of one kind share their tiles, so the bake
  gives the faces of each door a key of their own (`KeyCaptured`, its `DoorData`). A door that moves lets the light
  through or shuts it out, so all cached shadow maps are drawn again (`InvalidateWorldShadows`).
- **Blocks a script adds, changes, removes or lowers** are not in the mesh, so the level is baked again, which stops
  the game for a moment. `PortWorldBake::Edits` fingerprints the columns the game lists as changed
  (`Map_0x370::mObj`), without the doors; the new bake waits until the fingerprint has held for four game steps. The
  uploaded tiles stay (`PortWorld3D::Reset(true)`).

### Tile UVs on walls: the same rule as the game (turn 150)

Walls the game did not draw during the bake (projection culling — walls facing away from the camera at bake time)
are built by the bake. Their UVs **must** be computed the way the game does:
- three bits of the word's mode (`word >> 13 & 7`) select **flags from a side-dependent table**:
  `kLeftSideFlags = {0x23,0x33,0x43,0x53,0x63,0x73,0x03,0x13}`,
  `kRightSideFlags = {0x64,0x74,0x04,0x14,0x24,0x34,0x44,0x54}`,
  `kTopSideFlags = {0x41,0x49,0x61,0x69,0x01,0x09,0x21,0x29}`,
  `kBottomSideFlags = {0x02,0x0A,0x22,0x2A,0x42,0x4A,0x62,0x6A}`, lids: `kLidFlags = {0,8,0x20,0x28,0x40,0x48,0x60,0x68}`
  (copies in `world3d_bake.cpp`: `kTileFlagsSide`, `kTileFlagsLid`);
- transformation = `DrawTileImpl` (`port/renderer/gbh_api.cpp`): rotation from bits `0x60`, then flips (`0x08` u,
  `0x10` v; `0x40` = half-turn as two flips): `TileFaceUv(side, word, uv4)` + `ApplyTileFlags`;
- wall corner order = the order of the game's drawing functions (`DrawTopSide`: 0=bottom-left, 1=bottom-right,
  2=top-right, 3=top-left; `DrawLeftSide`/`DrawRightSide`/`draw_bottom` have their own — see `faces[4]`).
The same model that worked for lids (`TileUv`: bit 0x2000 = u mirror, higher = quarters) does **not** work for
walls: for T/B the same bits give different rotations (bake `mode 0` = game `mode 1`), i.e. mirrored relative to what
top-down draws. Verification: the rule reproduces 125750/125750 lid triangles and 53333/53333 B/R walls from the game
itself (`REG2_3D_TRIDUMP` + `REG2_3D_BLOCKDUMP`).

### Sun shadows: bias onto the receiver plane (turn 147)

`SceneShadow(world, n, ndl)` in `port/3D/scene_shader.cpp` computes for each of the 25 PCF samples not "a constant ±
margin", but the **depth of the plane the fragment lies on**: shifting a sample in light space by `(du, dv)` changes the
depth by `du·kx + dv·ky`, `kx = −(n·R)·2E / (n·F · range)` (and `ky` from `n·U`), so the bias can stay at 4.5 cm.
The old bias grew with slope (`texel·(0.9 + 3·slope)/range`) and with a low sun of 0.35 ate every shadow shorter
than ~0.5 cell — kerb, fence, legs, low wall. A wall nearly parallel to the light (`|n·F| ≤ 0.06`) gets
a slope-dependent bias (there the plane has no meaningful gradient). The sun path (`frame3d.cpp SunForState`):
elevation `0.20 + 0.58·sin(h)` (12:00 → 0.78, 15:00 → 0.56, 18:00 clipped to `REG2_3D_SUNZ` = 0.78), azimuth
east→south→west; `mShadeLo` 0.50 by day / **0.58** at night (turn 206; formerly 0.82, and the moon had strength 0.45–0.60 — the night shadow was 9 % and invisible; now the moon is 0.75–0.95, and the PCF kernel at night is 1.6 texels instead of 4 — `uShadowSoft` 1 + 0.6·night, was 1 + 3·night). The PCF kernel by day: a 1.0-texel step (was 1.25), the same per-pixel rotation.

**Offset along the receiver normal (turn 155).** The plane bias alone was not enough: a kerb horizontally
is 0.10, and the road compared its plane with the adjacent kerb and read it as an occluder. The shader therefore computes
the map position from the point `world + n·0.07` (an offset across the surface, not along the light, so shadows do
not shorten). Measured against rays from `tools/audit/suncheck.py` on road pixels (13:00): RMSE
0.058 → 0.052, and in TPP the road next to the character gets sun that it did not have before.

**No caster push along the normal (turn 158).** The sun depth pass (`kVS` in `world3d.cpp`) pushed every
surface by `aNrm · 0.04`, which shifted the wall sideways from the floor edge and corner — producing a **gap
at the foot of the wall** and a thin bright strip in the middle of the shadow (visible in the top-down mask and in TPP). The push was
needed only with the sun at 0.35; now `sMinSunZ = 0.78`, so `shadowPos = aPos`.

**Shadow and light range in 3D (turn 175–176).** The 3D sun box is **280 cells** per side (texel ~13.7 cm;
fade starts at 218, i.e. beyond the camera's 220-cell far plane) and the near cascade is **48 cells**
(texel ~2.34 cm, crossfade 38.4–46.1). Light gathering at night is **220 cells** and **256** lights in the shader
(`kMaxDynLights`, 128 at first; `SmoothLights` has twice as many places, for those fading out) — formerly 32 world lights from a 96/64 range and a 180/32 box.
The warm tint follows `dusk` alone (`SunForState`): full night stays cold, and nothing jumps in the evening and morning. **Lamp shadows (turn 177):** instead of one map for
the nearest lamp there are **16 slots in a 4×4 atlas of 1024² each** (`kLampShadowSlots = 16`, `port/3D/pass3d.cpp`,
4096×4096 atlas), and the shader shades every lamp that has a slot (`uLampIndexA[s]`, `ShadowLampSlot`). **Turn 206:** depth passes draw models with `GL_CULL_FACE` + `GL_FRONT`, and a sprite card is a single quad — culling threw out all cards in depth passes; `PortModels3DDraw::Draw` disables culling while drawing the sprite atlas in the depth pass, so a fence, sign, booth and pick-up cast a shadow again. Turn 180
raised the limit from 4 to 8 lights, and turn 182 to 12 and restored the 1024² tile — a model's shadow is no longer
blurred over several texels at the lamp. This removes the shadows "loading in": previously
only one lamp cast a shadow, so the next street lamp had a lit pool without shadows until the
selection jumped to it. Model (car, pedestrian) shadows in the depth pass fade with the same `FadeAt` as the model (stipple
in the shader), instead of appearing at full strength while the model is still transparent at the edge of the game's drawing
range. Top-down still uses its own 26-cell box.

## Map in 3D (done)

Map blocks are meshes: each level of each cell, a lid at `z = level + 1`, walls where the block has a wall tile,
UV from the tile index, texture from the level palette (`m565`/`mRgba`, 256 px pages).
Measured for `bil`: 84 893 lids, 84 725 walls, 1 017 708 vertices, 8 957 batches (≈1.7 thousand after culling).

**Partial blocks and objects with holes (turn 180–181).** Nine shapes `PARTIAL_BLOCK_*` (0xD4–0xF4) have
their own footprint: 3/8 or 5/8 of a cell in x or y, a corner or a 1/4×1/4 post; their walls stand on the edge of that footprint, and
UV is a clipped rectangle of the tile (`SetUVCorners` + `Set_UV` in `MapRenderer::draw_partial_*`, reproduced in
`world3d_bake.cpp` as `PartialShapeBounds`/`PartialUvBasisFor`). The game in top-down draws only some of these
walls (the rest are invisible to it), so the bake after `CoveredBoxFacing` adds the missing side on the right
plane; if a copy with the opposite normal already lies on the same plane, the new side is shifted by
0.002 cell along its own normal so it does not z-fight. This fixed, among others, the HOTEL sign (it really reads
from the north in 3D) and missing walls under balconies. While at it, `tileIsObject` treats tiles cut out by ~20–50 % as decorations too
(lattices, balustrades): a cell with such a lid is not a solid body and does not cover the wall behind it.
**Connector floor from the ceiling (turn 207)**: an AIR block with its own wall words, in the middle of a deck (2+ neighbours with a lid)
and without a lid, gets a floor copied from the ceiling above it (the first block above with a lid) — one level lower; the map
does not draw this floor, because the top-down camera cannot see it (+428 tiles).

**Viaduct underside above the road (turn 208)**: `undersides` also gets a block with a cover and its own wall words
when there is no ceiling below it and there is ground further down in the column (a span deck over a street — the viaduct in `wil`
106–110 × 143–144, level 4). Previously only neighbours with a floor one level below counted, and under the viaduct
there is empty air, so the solid had no underside and from the street under its edge the sky was visible. The underside lies
at `z = level` with its own cover tile ("a copy of the ceiling as floor, one tile lower"): `undersides`
1986 → 4196, world 300 267 → 302 477 triangles.

**Ceiling over a wall storey (turn 541)**: a lid does not need air directly under it to get an underside — the roof
of a covered passage rests on the passage's wall storey (walls and no lid), e.g. the ZAIBATSU arcade in `wil`
228,30..32 lvl 4 where 228,30 and 228,32 are over `T 0x0c7d` / `B 0x0c7d` wall storeys. `belowHasWalls` is gone
from the underside pass in `world3d_bake.cpp` (diagonal shapes stay excluded, partial shapes keep their rectangle);
`undersides` wil 2722 → 3780, bil 5156 → 8752, ste 3590 → 6434 triangles. `tools/audit/audit_undersides.py`
replays the rule over the district maps and lists them (wall-storey ceilings 2388 / 729 / 1615).

**Every lid's underside (turn 555)**: the gates of the pass above (floor neighbours, ground in the column, the
deck middle) are gone. A block with a top above level 1 that is not object art gets the inverted copy of its lid
whenever there is room under it (`openUnder`: the storey below has no lid and no gradient ramp), whatever the
height, its wall words, or whether the map stores any ground under the column at all — the `ste` walkway at
202..207 × 147..162 lvl 4/5 hangs over a road the map does not store and was open to the sky from underneath. The
copy sits at `z0` with the lid's own tile (`CoveredBox` still skips cells the game already drew). Diagonal shapes
get the same half-cell triangle the game's `draw_lid` draws for them (`underTri`: 0xB8/0xC8 up-right, 0xBC/0xCC
down-left, 0xC0/0xD0 down-right, 0xB4/0xC4 the whole cell), partial shapes their `PartialShapeBounds` rectangle.
`undersides` wil 3780 → 57 696 triangles, ste 6434 → 47 787, bil 8752 → 53 512 (world 271 543 → 325 459 /
315 156 → 356 509 / 338 172 → 382 932); `tools/audit/audit_undersides.py` replays it: 34 376 / 32 280 / 30 041 quads.

**Diagnostic opt-ins (turn 561)**: the bake's **added walls are `faceCollides(word)` with tile 0 only**
(`REG2_3D_COLLISIONWALLS`, default on). Every non-wall patch above is off by default and can be re-enabled for
diagnostics: `REG2_3D_GAPFILL=1` facade gaps, `REG2_3D_UNDERSIDES=1` the underside pass described here,
`REG2_3D_HOLEDRESS=1` the hole boxes, `REG2_3D_PAVECELLS=1` the per-cell paving, `REG2_3D_FALLBACKFLOOR=1` the
fallback floor quads (`sFloorBits` → `sGroundVbo`). `sHoleBits`/`MarkGeometryCells` still feed telemetry and
`REG2_3D_DEBUGVIEW=holes`; `REG2_3D_NOGAP=1` / `REG2_3D_NOPAVECELLS=1` force their patch off.

**The bake adds nothing of its own any more (turn 629)**: every pass that invented geometry — the tile-0
collision-wall fill (`REG2_3D_COLLISIONWALLS`), the deco rebuild (`REG2_3D_DECOWALLS`, `REG2_3D_DECOOBJECTS`), the
undersides (`REG2_3D_UNDERSIDES`), the road-plane slab and its grating decks (`REG2_3D_ROADSLAB`, `REG2_3D_SLABDBG`,
`REG2_3D_GRATEDECKS`), the facade-gap fill (`REG2_3D_GAPFILL`), the hole dress (`REG2_3D_HOLEDRESS`), the per-cell
paving (`REG2_3D_PAVECELLS`) and the fallback floor (`REG2_3D_FALLBACKFLOOR`) — was deleted from
`port/3D/world3d_bake.cpp` (turn 629: 4273 → 1099 lines). The bake now only captures the faces the game itself
draws (two opposite views per block), keeps the water/grass/road texture lists, the tile-number registration, the
kerb (`REG2_3D_KERB`, default off), the hole telemetry (`sHoleBits`, `REG2_3D_DEBUGVIEW=holes`) and the dumps, and
paints one thing of its own: the fill data in `data/facefills_<map>.csv` (or the older `data/edits3d_<map>.csv`) — the faces that are invisible in the top-down picture, written by `tools/editor3d` or by hand as rows of an English CSV (turn 673: `x,y,level,face,tile,rotation,flip,slope,kind,source`). `mapeditor3d.auto_fill` writes them by one rule (`hidden_faces`, fork PR #59, turn 735): the air that can be seen from under the open sky is closed on every side. The view spreads from the open air sideways and down, not through walls, lids and slopes and not into a house (a storey with walls of its own and no ground to stand on); a cell without painted ground below is entered only where a street, a track or a path without a tile leads in (at most twelve cells off the roads and tracks) and no collider stops people. What it borders on without a face gets one of three kinds: `gap:wall` (the side of a house, a pier or a tunnel under a deck, in the tile of the same facade: `facade_tile`), `gap:ceiling` (the underside of a deck, a roof or the storey above, in the deck's own tile, else the wall's around it: `ceiling_tile`, which also names the face-shade group of the face that tile came from (turn 780); a thin deck's lies right under its lid, as a row of the storey above) and `bridge:road` (the road, rails, water or grass that goes on under a deck: `floor_lid_tile`). A ramp block is solid from its storey bottom up to its slope, so the side where the slope reaches the storey ceiling and the storey beside it is open air is a face the map often leaves out: `hidden_faces` emits it (`ramp_side`, turn 769 — bil's tunnel 115..118 x 148 level 2 bottom, the ramp's own south face) as a `gap:wall` in the facade tile, and `deck_ceiling_above` accepts a **flat** deck only, so no ground is painted inside the wedge under a ramp. One more pass sits on top of it (turn 735): `under_deck_floors` gives the ground to an empty cube under a flat deck ceiling that the flood cannot reach (no lid, no wall art, no street arrows in its slope — lorne2e's empty storey under the whole country), along the group's rim only: within three steps of a painted floor or of a cell the flood floored. The outermost ring (x or y = 0/255) is the map's invisible barrier and is skipped; a see-through lid (the `0x1000` flat bit: a grating, planks, an overhead cable) is neither a room below nor a deck; no `gap:top` or diagonal fills. The fill data lives in two places at run time — `<game folder>/data/facefills_<map>.csv` (read first) and `<runtime>/assets/facefills/` (the `reg2_assets` copy) — so after a rule change run `tools/editor3d/autofill.py` and rebuild the `reg2_assets` target, or a run keeps reading the old `<game folder>` copy. A map with no fill file at all is drawn exactly as the game's own renderer draws it — nothing is added, no hole is closed and no log line is printed (no `map edits:` line in the log; a copy of bil.gmp renamed to a map with no file measured 349 249 triangles captured against 358 045 with its file, the difference the 4 398 rows x 2 triangles) — the lookup is by the map's file name, so a community map (or a renamed/edited stock map) needs its own `<game folder>/data/facefills_<map>.csv` or `<runtime>/assets/facefills/<map>.csv`: `tools/editor3d/autofill.py --data <folder> <map.gmp>` writes it from that map (the map's own `.sty` beside the `.gmp` gives the tile alpha — without it a see-through tile can be picked for a fill), and a stock-named map that was edited takes the shipped file meant for the original map. The map's own name comes from `gGameSession.GetMapName()` (turn 714; before that a game started from the frontend found no fill file at all — the registry's debug `mapname` only exists without the menu). Turn 649
brought back the map's trees: blocks whose faces resolve to a foliage tile (`tileIsFoliage`) are dropped from the
world mesh and each 2×2 footprint becomes a `tree_0` model on the ground below (`SetMapTrees`; `bil` 952 blocks →
119 trees), from above too, as no sprite stands for a tree there (`AddMapTreeModels`); `REG2_3D_FOLIAGEDBG=1` lists the
accepted tiles again. Turn 640
added the rule the editor works by: what the top-down picture does not show — `Source/MapRenderer.cpp` draws a side
only when `GetTile(word & tile_idx_mask) != 0` (`draw_left`/`draw_right`), a lid only when `sLidType` is set
(`RenderFlatBlock`), and walks levels 0..6 drawing each over the last (`Draw`), so a `tile == 0` face, a lid's
underside and anything under a higher lid are never in the picture. The editor's `topdown_sees` is that rule and it
drives the "Braki" list (bil 7 466 walls with tile 0, 13 268 undersides over open space, 65 diagonal walls), the
`H`/`G` view filters and the warning when a painted face is one the 2D picture shows. The older
paragraphs in this section describe those deleted passes and are history only — their switches no longer exist
(setting one does nothing); `REG2_3D_NOBAKE=1` hides the bake's own batches (including the editor's edits) in the 3D
view as well, for an A/B in the running game.

**Road planes get a slab (turn 563, thinned and re-textured in turn 571)**: a block that is only a carriageway lid
(elevated `level > 1`, `mArrows != 0`, a lid tile, flat slope bits `0`/`0xFC`, no vertical wall in the game's own
capture, no solid block with a lid and wall bits directly below) is a thin road plane: from the street below its
cut-out lid is seen from behind or straight through the cell. The bake now gives it a thin plate —
`kSlabThickness = 0.10` cell, so `zBottom = z1 - 0.10` leaves 0.9 cell of passage (a storey is the whole passage
and a bus is 0.81 cell tall: a truck that clips is fixed by thinning the slab, never by lowering the truck) — with
an opaque underside facing down (skipped where `CoveredBox` already sees a face) and side skirts only on edges
whose neighbour at the same level has no lid (map borders and already-covered walls skipped). The **ceiling art is
the road's own**: the block's own lid tile with its own flip/rotation bits while the tile is solid paint, uvs run
the lid's way (`u` along x, `v` along y, `TileUv(mode)`) — the turn-555 underside rule. A cut-out lid (the ste
viaduct's 546/572 ironwork) cannot close its cell: the slab cells are grouped into **decks** (4-connected at one
level; 50 in ste, 80 in bil) and each deck votes once for a material — its own solid lid art (also counting the
road-plane neighbours that are not slab cells), its own wall words, the wall it rests on, then `pFallbackWall` — so
the whole span is one texture instead of a per-cell patchwork. **Turn 613: the ceiling is the bridge's structure,
never the carriageway** — the deck's lids are split into the decks' own lids (the road) and the lids of road-plane
blocks beside the deck that are walls on two sides or more (the bridge's own structure, ste's 572 girders); the
structure lids, the deck cells' wall words and the walls beside the deck compete by their strongest tile (ties to
the structure lid) and a wall winner takes the **plainest** tile of its category (lowest luminance spread), so
facade doors/windows do not land on a soffit; the deck's own road lids are the last resort. bil's bridge ceiling is
tile 506 (plain stone) instead of the 763/764 lane stripes; ste's viaduct stays 572. `REG2_3D_SLABDBG=1` prints
each deck's votes. The skirts take the same tile with the ramp-side v
(`63.5 - h·63`, the bottom sliver of the tile over a 0.1 ribbon). Turn 618: a road plane that carries its own side walls (a bridge's parapets and kerbs) is a slab cell too —
it takes the material of the deck it touches (or the plainest of its own wall words when it touches none, the
steel truss spans), so no strip along a deck's edge is left open (`road slabs: ... (N with their own side
walls) ...`; bil 1 661 → 2 459 cells, ste 1 645 → 1 921). A cut-out lid over an air block (`mLid == 0`, slope
bytes `0xFC`: the truss bridges' grating ramps, bil tile 245) is a deck with the map painting nothing under it;
each of those cells gets an opaque underside at its own bottom in the material of the deck it hangs from
(`REG2_3D_GRATEDECKS=0` disables it; bil 2 625 cells, log `grate decks: N cells, N opaque undersides`).
`REG2_3D_ROADSLAB=0` disables the pass. The bake
logs `road slabs: N candidates (N with their own side walls), N slabbed, N underside quads, N skirt quads, N triangles, N decks` (ste: 1 645
candidates, 1 645 slabbed, 1 645 undersides, 663 skirts, 4 616 triangles, 50 decks; bil: 1 661 / 1 661 / 1 661 /
444 / 4 210 / 80; ste with `ROADSLAB=0` reproduces turn 561's 311 427 captured triangles exactly, slab on 316 043).
At ste's viaduct `(210,80)` the ceiling sits at `z 2.90` (`pick`: normal `0 0 -1`, tile 572 opaque, the same art
across x 212..225), while the level-3 lattice (`tile 99`, `z 4.00`) and the top-down view are untouched; collision
data is not changed.

**Walls the map paints get rebuilt in 3D (turn 612)**: a face whose word names a tile of its own but carries no
collision bit (a decoration, a `flat` panel) is drawn by the top-down view from the side its camera faces; the
capture culled the back-facing ones and the bake never rebuilt them. The bake now rebuilds them through the
collision-wall path — the map's own tile and flip/rotation bits (`TileFaceUv`), game corner order, `CoveredBox`
skips what the mesh already covers — only on a flat block (`slopeBits` 0/0xFC) with an open neighbour and a solid
tile (`!tileIsObject`, `!tileIsFoliage`); partial shapes, ramps and diagonals keep their own branches.
`REG2_3D_DECOWALLS=0` disables it. Log: `textured faces with no collision bit rebuilt: N` (bil 4 465 at the gate,
captured 377 461 → 381 381 triangles; ste 1 441, 332 993 → 333 747). `REG2_3D_WALLCHECK` gained a `deco` row kind
for those faces. **The bake's added faces belong to the 3D view only**: each captured triangle carries
`mBake`, the build keeps bake-added triangles in batches of their own (`Batch::mBake`, `sBatchBake`,
`VulkanBatch::mBake`), and the top-down 3D frame (`PortPass3D::TopDownFrame()`) leaves those batches out of the
colour, reflection and shadow passes in both back-ends (`world3d.cpp` Draw, `vk3d.cpp` WorldShotBody); the classic
2D frame was always the game's own renderer. `REG2_3D_TOPDOWNBAKE=1` forces them back in for an A/B. Each mode's
first frame logs `[render3d] frame top-down: N of M batches are bake-added (left out)` / `frame 3D: 0 of M`.

**A cell-by-cell audit of the mesh (turn 617)**: `tools/audit/audit_map_cells.py` reads one hidden bake's
`REG2_3D_BLOCKDUMP`, `REG2_3D_TRIDUMP` and the new `REG2_3D_FACEDUMP` (the bake's verdict for every side of every
flat block, plus side 4 for a slab candidate and side 5 for a lid: `wall`/`deco`/`nofill`/`slab`/`lid` or
`skip-<why>`), samples every map face at nine points against the triangles on its plane and joins map face → bake
verdict → mesh coverage; it reports per kind (wall, deco, nofill, lid, slab) what is covered, what is absent and why,
which tile the covering face shows (own or borrowed), and writes the faces that are built but uncovered or
`skip-covered` but uncovered to `missing.csv`. First run: wall, nofill, lid and slab all covered (0 broken); the one
real gap was `deco skip-object` — walls whose tile is cut-out object art (railings, fences, lamp posts, signs) were
never built, bil 6 142 / ste 4 516 uncovered faces. Turn 617 closes it: the deco rebuild takes cut-out object art as
well (`REG2_3D_DECOOBJECTS=0` turns that part off, `REG2_3D_DECOWALLS=0` the whole deco pass), emitted with
`tileCutOut` so the renderer alpha-tests them; bil 4 465 walls + 18 717 objects, ste 1 441 + 11 977, and the audit
after shows 0 faces expected in the mesh and not covered (bil 394 643 / ste 343 115 triangles captured).

**A decoration block is not mass (turn 206)**: `solidAt` computes the same way — a neighbour whose own walls
(`mLeft/mRight/mTop/mBottom`) are pictures of objects (awning, balustrade) is not a solid body, so its neighbour's wall
(e.g. a building facade behind an awning) is built rather than skipped as "inside the level".

**Three pitfalls** (all cost several iterations):
- `glBindSampler(0, 0)` and `(1, 0)` before every 3D pass — the game's sampler overrides texture parameters,
- the target is the game's FBO, but presentation must go through `SwapBuffers()`, because `Present()` and MSAA resolve wipe earlier
  drawing,
- `Flush()` the queue **before** the 3D pass, then `InvalidateState()`.

## Map in 3D — status and switches

The game draws the world as flat sprites in top-down view, so in TPP the map is **its own geometry**:
a 1×1 cell, block level = 1 cell of height, a lid at `z = level + 1`; shape from `gmp_block_info`;
textures from `gTextureCache_15D8->mTileTextures[idx & 0x3FF]`. The game camera stays untouched — the tile
renderer computes the visible range from its height, so lowering it collapses the map to a few blocks.

**Collision walls with no tile (turn 559).** A side word with `wall` (bit 10) or `bullet_wall` (bit 11), not `flat`
(bit 12), and tile 0 is an invisible collision wall in the original top-down view (`MapRenderer` skips tile 0); the
bake dresses it in 3D without writing to the map: another wall of the same block first, then a neighbour's same
side, then the map's most common wall tile. Flat words keep their original behaviour, the map border ring stays
invisible (turn 259), and the repair also covers partial shapes and diagonal walls (`0xB4..0xC0`, vertical sides
and the slanted quad).

| variable | effect |
| --- | --- |
| `REG2_3D_TPP=1` (or the `V` key) | third-person view: map from meshes + models, player sprite hidden |
| `REG2_3D_TRAINTPP=1` | turn 858: keeps the behind-the-back camera in a train ride (the ride's top-down is the default: `RideInTrain` in `frame3d.cpp`); A/B switch |
| `REG2_3D_RIDEDBG=1` | turn 858: once a second `[ridedbg] objective/status/state/car/ride/topdown` of the camera-mode ped, for the ride camera's tests |
| `REG2_3D_NOFOLLOWPAD=1` | turn 859: the pad's movement stick no longer trails the camera round behind the character on foot (the old pad strafe); A/B switch |
| `REG2_3D_WARP=1` | instead of meshes: perspective projection of the finished game frame (**does not work** — the frame copy comes out black) |
| `REG2_3D_WATERDBG=1` | `[waterdbg]` log in the bake: first water cells, bbox, water cell count per 32×32 block (≥48) |
| `REG2_3D_LIGHTING=classic|modern` | lighting mode of **both** views (default `modern`: sun, shadows, highlight, water; `classic` = original flat lighting) |
| `REG2_3D_TDSHADOWVIEW=<1\|2\|3>` | the top-down view shows its numbers instead of the image (without multiplying by the tile artwork): `1` R = sun shape, G = shadow, B = N·L; `2` R = depth stored in the shadow map, G = receiver depth, B = map `v`; `3` world position in the pixel (`x/256, y/256, z/16`, for `tools/audit/suncheck.py`) |
| `REG2_3D_VKLOG=1` | the Vulkan backend's per-shot log lines (`[vk3d] world shadows: ...`, `[vk3d] world: N draws ...`) — off by default since turn 344 (a log line per shot costs ~7 ms on Windows with stderr redirected); `REG2_3D_VKSHADOWLOG=1` brings back the shadow read-back line |
| `REG2_3D_TD2D=1` | the classic 2D top-down frame (the game's own tiles/sprites through the 2D shader) instead of the 3D-pipeline top-down view (turn 486); also the automatic fallback while the 3D world/pass is not ready |
| `REG2_3D_TDGL=1` | the classic 2D top-down view's shadow maps from the original GL depth passes instead of the Vulkan backend (with RENDERER = VULKAN, since turn 343; the GL code stays, only skipped) |
| `REG2_3D_TDSHADOWDUMP=<file.pgm>` | the top-down sun map as the 2D shader samples it, after the Vulkan backend uploaded it (compare with `REG2_3D_SHADOWSHOT` on the `REG2_3D_TDGL=1` path — they are identical) |
| `REG2_3D_TDSHADOWDBG=1` | what went into the top-down shadow map: box, sun, range, `batches`, how many batches reached the map, how many sprite cards and how many car models (`[tdshadow] … sprites N cars M`) |
| `REG2_3D_TDNOSPRITES=1` | top-down without sprites in the shadow map (diagnostics: comparison with/without casting sprites) |
| `REG2_3D_TDNOCARMODELS=1` | top-down without car models in the shadow map (sprite cards remain for everything else; cars then cast no shadow) |
| `REG2_3D_NONEARSHADOW=1` | 3D without the near shadow cascade (only the far map ±280 cells remains — sharpness comparison) |
| `REG2_3D_NONEARCACHE=1` | 3D near cascade redrawn every frame (turns off the turn 386 cache that skips the pass when box, sun and casters are unchanged) |
| `REG2_3D_NEARSHADOWHZ=<hz>` | turn 890: the highest rate at which the 3D near shadow cascade is redrawn when only the *casters* moved (a box, sun or world change still redraws at once). Default **160** — at 1440p with the vsync off the 8192² near pass is 0.73 ms of a 2.4 ms frame and the frame goes 370 → 415 fps; at 30 fps the tick never bites, so a slow device redraws every frame. `0` = every frame (the old behaviour) |
| `REG2_3D_NOSPRITECASTERS=1` | 3D without sprite cards in the depth pass (only the world and models cast shadows) |
| `REG2_3D_NEARSHADOWSHOT=<file.pgm>` | screenshot of the sun's near-cascade depth map (desktop GL only — depth readback does not work on OpenGL ES) |
| `REG2_3D_VKSHADOWDUMP=<dir>` | the Vulkan backend's own shadow maps read back to the CPU once per run — `vkfar.pgm`, `vknear.pgm`, `vklamp.pgm` (depth × 255, Vulkan image row order; `1 - x` matches the GL dumps above) |
| `REG2_3D_HOUR`, `REG2_3D_YAW`, `REG2_3D_PITCH`, `REG2_3D_CAMDIST` | time of day and camera, for tests without a mouse |
| `REG2_3D_CAMDBG=1` | `[camdbg] distance/wanted/eye/focus` log every 15 TPP frames — camera collision with walls, boom offset and distance (never below 0.55 when there is space); since turn 625 also `bonnet` (0 chase .. 1 bonnet view) and `headroom` (free height under the lowest lid over the road) |
| `REG2_3D_WEATHER=clear|overcast|fog|rain|storm|auto` | fixed preset overriding the simulated weather: sun, fog, sky, clouds, rain and lightning (auto switches every 3 min through all five) |
| `REG2_3D_FOG=0..3` | test: fixes the weather's 2D fog density (0 off .. 3 THICK), as `GTA2_FOG` in the rat port (the rest of the weather vector follows it) |
| `REG2_3D_WET=<0..1>|drizzle|light|rain|storm` | test: fixes the simulated weather at a rain stage (as `REG2_3D_FOG` does the fog; `drizzle`, `light` = light rain, `rain`, `storm` or a 0..1 amount) — sun, clouds, rain, storm, streaks and sounds then follow it; unset returns the simulation |
| `REG2_3D_FLASH=<0..1>`, `REG2_3D_BOLT=<seed>` | test: holds a lightning flash (and a bolt with that seed) for a still shot |
| `REG2_3D_WEATHERDBG=1` | log of the simulation: the stage it starts in, every `-> <stage> (blend N s)`, the hold it settles for (on/off), or `off: clearing in N s`; lightning strikes (peak, duration, seed), thunder claps; the wisps' glow and heat near fires and blasts |
| `REG2_3D_BLASTDBG=1` | log of EXPLOSION EXTRAS: blasts (type, place), scorch marks, wreck debris (pieces, paint, extent), quad counts |
| `REG2_3D_TESTBLAST=<frame>:scorch\|debris\|blast\|wreck` | test: drops a scorch mark, debris, a blast or blows up the nearest car on that frame of the world draw (and every 600 after) |
| `REG2_3D_BLASTPLUME=1\|0` | test: every blast raises a BLAST CLOUD style / none does (the rat port's `GTA2_BLAST_PLUME`) |
| `REG2_3D_NEONDBG=1` | log of NEON SIGNS: each sprite and 64×64 tile texture's classification (opaque/bright/dark/mid → NEON, colour) and, every 300 calls, the counts and the first tile sign |
| `REG2_3D_WHEELDBG=1` | log of the WEAPON WHEEL: on opening the pieces (weapon number, sprite texels), every selection change, and the piece taken on release |
| `REG2_3D_MIXTAPEDBG=1` | log of MIXTAPE: the `media/` scan (albums, tracks), the playlist (tracks, source, order) and each song as it starts (path, position, volume, rate, channels) |
| `REG2_3D_MIXTAPETEST=<step>:on\|off\|next\|prev\|label\|tracks` | test: the MIXTAPE harness — plays the radio tick's part for the player (a hidden run boards no car) and every 60 steps from `<step>` on tunes MIXTAPE on / off, presses the station key forwards / backwards, logs the RADIO line's label, or lists the playlist |
| `REG2_3D_RADIODBG=1` | log of the RADIO DIAL: the stations it lists (RADIO OFF, the level's slots, MIXTAPE), the opening, each tune (target, direction, why), the steps it took and a give-up |
| `REG2_3D_RADIOTEST=<step>:<cmd>[,<cmd>...]` | test: the RADIO DIAL harness — a hidden run boards no car, so the dial is taken as usable and the harness plays the radio tick's in-car change for it; every 12 steps from `<step>` on one command: `open`, `next`, `prev`, `release`, `knob`, `list`, `state` |
| `REG2_3D_PUNCHDBG=1` | log of PUNCH: when the control holds the fists and when it lets go (`held: the fists, the weapon stays drawn` / `released`) |
| `REG2_3D_PADLAYOUTDBG=1` | the GAMEPAD LAYOUT page, every frame it is drawn: the pad picture's size and place and the two label columns' widths |
| `REG2_3D_HAPTICSDBG=1` | turn 844: the surface under the player's car (name, speed, shake), the kerb bumps and events, and every DualSense trigger effect report sent |
| `REG2_3D_NOMOUSE=1`, `REG2_3D_FLAT=1`, `REG2_3D_PEDDBG=1` | tests: mouse does not move the camera, geometry without textures, ped sprite dump to `ped_sprite_*.ppm` |
| `REG2_3D_NOCAMCOLLIDE=1` | debug: camera without collision and pitch lifting (requested `YAW`/`PITCH`/`CAMDIST` applied directly) — collision A/B |
| `REG2_3D_NOBONNET=1`, `REG2_3D_BONNET=1` | turn 625: the vehicle's bonnet view under a low deck / a squeezed boom — off for an A/B / forced on (also through the test API `env`) |
| `REG2_3D_DISTSCALE=<f>` | test: boom length multiplier straight away (1 on foot, 2.2 in a car, 2.7 in a tank) — sweeps the vehicle-length boom against walls without boarding a car |
| `REG2_3D_NOYAWFIT=1`, `REG2_3D_FITYAW=1` | turns the boom's wall slide off everywhere / lets the script camera (`yaw`/`pitch`/`dist`) use it — A/B of the camera |
| `REG2_3D_SPRITEUPSCALE=<1..4>` | fixed sprite upscale factor (Lanczos-3 + light unsharp) — disables on-the-fly selection for cars; default 4, `1` = native upload with `GL_NEAREST` (A/B) |
| `REG2_3D_CARTEXSCALE=<1..8>` | fixed car texture scale (Lanczos-3 + unsharp) — overrides the on-the-fly `CarTextureTier` selection (one scale per sprite per frame); `1` = native artwork pixels, for A/B |
| `REG2_3D_CARTEXDBG=1` | `[cartex]` log on every car texture scale change (source size, old → new scale) |
| `REG2_3D_NOSHADOWS=1`, `REG2_3D_SHADOWSHOT=<pgm>` | without the shadow pass; shadow map screenshot (**desktop GL only** — on the OpenGL ES context the game gets, the depth attachment cannot be read and the screenshot prints `shadow map readback unsupported on this context` instead of writing a white page) |
| `REG2_3D_SPRITES=1` | **test build**: game sprites are drawn instead of models, flat at 3D level |
| `REG2_3D_TOPDOWN3D=1` | **test build**: camera **locked** above the character (pitch −1.42, 7.5 cells, mouse does not work) + sprites instead of models; `V` toggles between this and the game image |
| `REG2_3D_NOCULL=1` | without batch rejection (frustum + line of sight) — for performance comparison |
| `REG2_3D_OCCLUSION=0` | turn 875: the screen-space occlusion grid off (the frustum tests and the cluster gates stay) — for A/B; default on |
| `REG2_3D_LIGHTCULL=0` | turn 877: the dynamic light list's frustum + occlusion cull off (every gathered light is ranked, as before) — for A/B at night; read every frame |
| `REG2_3D_LIGHTCULLDBG=1` | turn 877: once a second `[lightcull] gathered N: K out of view, J behind mass, B beams, M kept`; `[lampdbg]` now also prints the count the frame sent (`PortPass3D::ActiveDynLightCount()`) |
| `REG2_3D_NOCLUSTER=1` | turn 875: the 32-cell cluster gates off (the per-batch frustum tests alone) — for A/B |
| `REG2_3D_OCCLUDE=1` | enables line-of-sight clipping (off by default: a wall panel lies in a "solid" cell, so the ray ended in its own cell and the wall culled itself) |
| `REG2_3D_NOKEY=1` | the `V` key is ignored (scripted runs that press other keys) |
| `REG2_3D_SHADOWVIEW=1` | preview of **the shadow term alone**: white = light, black = shadow (world without textures) |
| `REG2_3D_NOCHASE=1` | disables camera following the car in TPP (on by default: the camera holds the car's heading, otherwise after the first turn "steering is reversed") |
| `REG2_3D_STEERTEST=1` (+ `REG2_3D_STEERPROBE=1`) | harness: presses forward, then forward+left, and logs the sign of the sprite's rotation (`[steertest]`) |
| `REG2_3D_TESTANGLE=<rad>` | test model (car and pedestrian) angle — e.g. `3.1416` shows the pedestrian's face |
| `REG2_3D_TESTPRONE=1` | with `REG2_3D_TESTMODEL=<ped>`: that model drawn lying down (`AddPedLying`) |
| `REG2_3D_TESTDECAL=1` | with `REG2_3D_TESTMODEL=<n>`: adds a flat decal (skid mark/puddle) in front of the camera — decal path preview |
| `REG2_3D_CHASE=1` | same as the **CHASE CAMERA** option in the menu (CONTROLS); off by default |
| `REG2_3D_INPUTDBG=1` | logs the input bits the game sees (`[input] forward/back/left/right`) |
| `REG2_3D_DEBUGMENU=1` | debug panel (agent): batches drawn/rejected, cost, tiles, **holes**, models, camera, fps |
| `REG2_3D_DEBUGVIEW=holes` | draws semi-transparent magenta boxes on **solid cells without geometry** (`untextured` — batch frames without texture, `all` — both) |
| `REG2_3D_DUMPHOLES=<file.csv>` | list of holes (`level,x,y`), once per bake — for offline analysis |
| `REG2_3D_TELEMETRY=<file.jsonl>` | one telemetry line per frame: world, tiles, holes, models, camera, plus `"see":{point,normal,tile,cut}` — wall under the crosshair (`1` = `reG2-3d-telemetry.jsonl`) |
| `REG2_3D_TELEMETRY_EVERY=n` | telemetry every n frames (default every frame) |
| `REG2_3D_CAMAT=x,y,z` | camera looks at a cell instead of the player — viewing a specific hole/model without walking |
| `REG2_3D_CARDBG=<file.json>` | writes the game's `car_info` table (sprite, w/h, wheel and window glass offsets, doors, flags) — input for `tools/cars/cars.py` |
| `REG2_3D_DUMPATLAS=<folder>` | **sprite extractor**: saves one atlas per type (car, ped, object, code_obj1/2, map_obj, user, font) + a JSON manifest |
| `REG2_3D_HIDDEN=1` | the game window **does not show** (the GL context and frame buffer are real) — background tests without a window |
| `REG2_3D_FULLSHOT=<file.png or .rgba>` | screenshot of **the game's own frame** (full image: 3D lighting + HUD) after `REG2_3D_FULLSHOT_FRAME` frames |
| `REG2_3D_FULLSHOT_EVERY=n` | instead of a single screenshot: a series every `n` frames, numbered (`shot_0000.png`, `shot_0001.png`, …) |
| `REG2_3D_MAXFRAMES=n` | ends the run after `n` frames (tests that must close by themselves) |
| `REG2_3D_FLOORDBG=1` | paints the fallback floor plane red (hole diagnostics in the map) |
| `REG2_3D_PICK=u,v` | **which triangle is under the pixel**: a ray from the camera, nearest hits (point, normal, UV, tile), owning batch and its state. Values `u,v` are 0..1 numbers from left/top. The hit is drawn with a green marker |
| `REG2_3D_PICK_FRAME=n` | the frame on which `PICK`/`PIXELDBG` respond (default 38 — same as `FULLSHOT_FRAME`) |
| `REG2_3D_PIXELDBG=u,v` | pixel colour after each pass (`sky`, `world`, `models`) — tells **which pass** left sky in that spot |
| `REG2_3D_NOCUTSHADOW=1` | shadow of cut-out tiles as a full block (old behaviour, for comparison) |
| `REG2_3D_CUTVIEW=1\|2` | magenta on batches with cut-out (1: after the alpha test, 2: before) |
| `REG2_3D_SKIPTILE=<tile>[,<tile>…]` | skips batches of those tiles in the visible pass (what is behind the surface) |
| `REG2_3D_POSVIEW=1` | colour = world position (`fract`), so a pixel says where it is itself |
| `REG2_3D_SOLOBATCH=lo:hi` | draws only a batch range (binary search for which batch paints a pixel) |
| `REG2_3D_BATCHDBG=<n>` | batch description: texture, tile, alpha, box and first triangles |
| `REG2_3D_POOLDBG=1` | the whole level object pool (`gObject_2C_Pool`): count per sprite type and per `object idx` |
| `REG2_3D_STATICDBG=1` | the static props drawn from the object pool each frame (plain / phone / traffic lamp counts) and the game's own sprite view box |
| `REG2_3D_TESTBUSH=1` | creates a `bush_11` object in front of the camera — checking the bush-to-model replacement |
| `REG2_3D_TESTPHONE=1` | creates a `blue_phone_not_ringing_163` object in front of the camera — checking the booth model and that the handset does not glow in the non-ringing state |
| `REG2_3D_TESTOBJ=<idx>[,<idx>…]` | creates those game objects in a row in front of the camera (up to 8) — checking a prop model where its own level does not have it in the pool, e.g. `REG2_3D_TESTOBJ=142,150,21` |
| `REG2_3D_TESTNEWCAR=<x>,<y>[,<degrees>[,<carInfo>]]` | turn 615: spawns a game car at that cell (`CarManager::SpawnCarAtCorrectZ`) once the camera is within 25 cells of it, and sets the player's enter-car objective on it — a car put on a chosen spot (a ramp) and driven in a hidden run: `tp 192.5 54.5`, `key 0x1C`, `key 0xC8`; facing in degrees (0 south, 90 east), car model 1 by default |
| `REG2_3D_TESTCARFIRE=<frame>` | turn 754: sets the player's own car alight at that frame — a `car_fire_4` explosion attached to the car as `Car::SpawnFire` makes (without the fire brigade's dispatch) — so a hidden run can watch a burning car on a ramp |
| `REG2_3D_FIREDBG=1` | turn 754: every 30 frames logs a burning car's fire height against the car — each attached fire explosion's sprite z over the car sprite's, and its fire particles' own z range over the car's |
| `REG2_3D_DUPDBG=1` | turn 615: duplicate/despawn diagnostics — the first time a sprite is handed to `HideSprite` twice in one frame, and in `UpdateModelFades` each model key going missing (`gone at …`, a ghost copy starts here) and coming back after a gap |
| `REG2_3D_PHONEDBG=1` | prints once per unique combination (object, sprite, palette, remap) the booth colours sampled from the sprite (`frame`, `handset`) and the `ringing`/`glow` state |
| `REG2_3D_MAPOBJS=1` | list of map objects (`mpMapObjects`) and map object definitions (`mapobjinfo`: sprite, frames, size in cells) |
| `REG2_3D_GRASSDBG=1` | first cells with grass (the grass shader can be viewed on real ground) |
| `REG2_3D_NOGRASS=1` | grass without the shader (bare tile) — for comparison |
| `REG2_3D_BUMP=<0\|1>` | turn 546: global tile relief (normal maps from the tile's luminance, seam-matched between neighbours); on by default, MODERN lighting only; `0` at launch skips the relief but keeps the padded albedo |
| `REG2_3D_BUMPSTRENGTH=<f>` | relief strength multiplier (turn 562: default 1.0, was 0.6; `1.8` with `PARALLAX=8` is the visibly strong end, read per frame) |
| `REG2_3D_BUMPHEIGHT=<cells>` | turn 562: the bake's relief height for a full 0..1 luminance range (turn 606: default 0.70, was 0.14; read at load — the maps are baked with the level) |
| `REG2_3D_BUMPBLUR=<passes>` | turn 606: [1 2 1]/4 smoothing passes over the tile's height field before the normals and the parallax depth are taken from it (default 6, σ ≈ 1.7 texels; `0` = the unsmoothed turn-562 maps; read at load like `BUMPHEIGHT`) |
| `REG2_3D_BUMPROAD=<0\|1>` | turn 624: relief on the carriageway tiles — default off (flat normal: the painted lane lines, arrows and zebra crossings are flat paint, not raised ridges); `1` gives the road its relief back for an A/B; read at load |
| `REG2_3D_BUMPVIEW=<1\|2>` | debug view: `1` the tangent normal map, `2` the height |
| `REG2_3D_PARALLAX=<texels>` | turn 546: parallax slide of albedo and relief along the view, in padded texels (turn 606: default 6, was 5 in t562 and 3 in t546; `0` off; stays inside the 8-texel neighbour padding) |
| `REG2_3D_DUMPBUMP=<folder>` | turn 546: saves every relief tile as `bump-NNN.ppm` (normal) + `bump-NNN-height.pgm` (turn 562: 80x80, was 72x72; turn 624: only tiles that get a relief — road tiles with `BUMPROAD` off are not dumped; `tools/atlas/tile_relief_sheet.py` packs them into sheets in `assets/relief/`, turn 550) |
| `REG2_3D_NOROADWET=1` | road without the wet sheen |
| `REG2_3D_NOKERB=1` | road (cells with movement arrows) at pavement height — for comparison with the kerb |
| `REG2_3D_MAPDBG=x0,y0,x1,y1` | map blocks from the game data (`lid`, L/R/T/B walls, slope) per level 0–7 — for comparison with what 3D draws |
| `REG2_3D_HOLEREPORT=<file.csv>` | holes with full block description (`level,x,y,lid,left,right,top,bottom,slope,below_lid,above_lid`) |
| `REG2_3D_COORDS=<0\|1>` | coordinate frame in TPP, six lines (turn 681): `cell x,y lvl n  pos x y z` (two decimals), `yaw° (N/NE/…) pitch°  eye x y z`, `see x,y lvl n ±axis tile N [cut] map|FILL dist` — the nearest mesh triangle under the crosshair, its **tile number from the map** and whether it is cut out, and whether the bake's fill painted it — then `block x,y lvl n  face <left|right|top|bottom|lid|under>  shape <code> <flat|ramp|diag|part>  word NNNN [1side]`, `fill tile N rot R flip F  <kind>` (the `facefills_<map>.csv` record, or `fill none`) and `L nnnn R nnnn T nnnn B nnnn lid nnnn` (that block's own words). The same fields are in the telemetry JSON `see` (bake, oneSided, block, side, mapword, shape, fill, dist). **Hidden by default**; `F5` toggles it (`F5` is the only unassigned function key — F1/F2 are radio stations, F3–F12 belong to the game/port), `REG2_3D_COORDS=1` starts with it on. Bottom-right corner (`y=320`) so it does not cover the weapon and ammo icon |
| `REG2_3D_WALLCHECK=<file.csv>` | post-bake check: every wall the map indicates with a tile but the mesh does not cover in its middle (`uncovered`), every one with tile 0 (`notile`), every **gap in a facade** — a side of a roofed block without a wall word, between walled neighbours (`gap`), and every empty cell surrounded by walls on 2+ sides (`well`). The first suspicion of a "missing wall" is a `gap` row |
| `REG2_3D_POOLDUMP=<file.csv>` | level objects with position and sprite (`x,y,z,object,sprite_type,sprite_idx,palette,remap`) — how to find something from the screen in the map |
| `REG2_3D_DUMPTEX=<folder>` | saves **every uploaded tile** as `tile-NNN-WxH-<index>.ppm` + `tile-NNN-alpha.pgm` (alpha channel separately) |
| `REG2_3D_TRIDBG=x,y,z,r[,filter]` | triangles captured within radius `r` of a point; `filter=1` walls only, `2` downward-facing covers only; each row with the **tile number** (`tile N`) and the cut-out flag |
| `REG2_3D_TRIDUMP=<file.csv>` | all bake triangles per corner (`vax..vcz,ua..vc,nx,ny,nz,tile,alpha,bake`) — `bake=1` is a surface built by the bake (the game did not draw it), `bake=0` is a triangle from the game itself; for **bake diffs** and UV rule verification |

| `REG2_3D_AIMDBG=1` | log the aim/camera numbers (`[aimdbg]`) for aiming tests; turn 837 adds the lock's own line 4× a second (`[aimdbg] ped x y z vel vx vy lead lx ly lock lx ly shooter x y speed s health h`) and the magnet's (`[aimdbg] magnet: model m timer t ...`) |
| `REG2_3D_CARBLUR=<f>` | blur sigma in source texels on the car paint texture (default 0.55 × scale; `0` turns it off) — the 3D models' car sheet (`UploadCarSheet`); the billboard sprite texture is unblurred since turn 514 |
| `REG2_3D_CRANEDBG=1` | log the crane's parts/objects after `REG2_3D_TESTCRANE` spawns them |
| `REG2_3D_DEFDBG=<id>[,<id>…]` | dump the game's object table (sprite type/base, frames, size in cells) for those object ids |
| `REG2_3D_FLARE=<f>` | lens flare strength in the post pass (default 0.50) |
| `REG2_3D_FRAMELOG=<file>` | one line per 3D frame with that frame's own pass timings |
| `REG2_3D_GODRAYS=<f>` | god-ray strength in the post pass (default 0.55) |
| `REG2_3D_HOLEDBG=1` | per-cell hole/floor fill diagnostics during the bake |
| `REG2_3D_HOLEVIEW=1` | paint the hole view in the sky shader (debug) |
| `REG2_3D_LIGHTCOUNT=<n>` | cap the dynamic lights handed to the shader (`1..kFrameLights`; default and ceiling `kFrameLights`) |
| `REG2_3D_MOTIONBLUR=<f>` | motion blur strength in the post pass (default 0.65; `0` disables it) |
| `REG2_3D_NOGAP=1` | bake without the facade-gap repair (A/B; the repair is off by default since turn 561 anyway) |
| `REG2_3D_GAPFILL=1` | turn 561 diagnostic opt-in: enable the facade-gap repair (off by default; a gap face adds a wall the block's own word has no collision bit for) |
| `REG2_3D_HOLEDRESS=1` | turn 561 diagnostic opt-in: dress holes with boxes (top/underside/sides from fallback tiles; off by default, `sHoleBits` stays for telemetry/debug) |
| `REG2_3D_UNDERSIDES=1` | turn 561 diagnostic opt-in: add inverted lid undersides (turn 555 rule; off by default) |
| `REG2_3D_FALLBACKFLOOR=1` | turn 561 diagnostic opt-in: add the fallback-floor quads from `sFloorBits` (`sGroundVbo`; off by default) |
| `REG2_3D_DECOOBJECTS=0` | turn 617: the deco rebuild leaves out faces whose tile is cut-out object art (railings, fences, signs; A/B; default on: they are built as cut-out quads and alpha-tested) |
| `REG2_3D_FACEDUMP=<csv>` | turn 617 diagnostic: one row per side of every flat block with the bake's verdict (`wall`/`deco`/`nofill`/`skip-<why>`), side 4 for a slab candidate, side 5 for a lid; the input of `tools/audit/audit_map_cells.py` |
| `REG2_3D_SLABDBG=1` | turn 613 diagnostic: print every road-slab deck (12+ cells) with its own / beside / structure-lid / own-lid votes and tile numbers |
| `REG2_3D_GRATEDECKS=0` | turn 618: bake without the grating-deck undersides (A/B; default on: a cut-out lid over an air block — the truss bridges' grating ramps, bil tile 245 — gets an opaque down-facing quad at its own bottom in the deck's material, so the sky no longer shows through it from the street; logs `grate decks: N cells, N opaque undersides`) |
| `REG2_3D_ROADSLAB=0` | turn 563, thinned turn 571: bake without the road-plane slab (A/B; default on: an elevated road plane gets a thin 0.1-cell plate — an opaque underside in the road's own art and 0.1-cell open-edge skirts, 0.9 cell of passage kept; logs `road slabs: N candidates, N slabbed, N underside quads, N skirt quads, N triangles, N decks`) |
| `REG2_3D_DECOWALLS=0` | turn 612: bake without rebuilding the textured faces that have no collision bit (A/B; default on: a flat block with an open neighbour and a solid tile gets its face back in the map's own tile and mode; logs `textured faces with no collision bit rebuilt: N`) |
| `REG2_3D_TOPDOWNBAKE=1` | turn 612: draw the bake-added batches in the top-down 3D frame too (A/B; default: the top-down 3D frame leaves them out of the colour, reflection and shadow passes; logs `frame top-down: N of M batches are bake-added (left out)`) |
| `REG2_3D_COLLISIONWALLS=0` | turn 559: bake without the tile-0 collision-wall fill (A/B; default on: `wall` or `bullet_wall`, not `flat`, with tile 0 gets same-block → neighbour → map fallback tile on flat, ramp, partial and diagonal blocks; off leaves those faces invisible as the top-down view draws them). The bake logs `collision walls with no tile: N textured (same block / neighbour / map fallback)`. **Gone since turn 629** — the bake no longer invents geometry; the tile-0 collision walls the 3D view needs are fill rows of kind `gap:wall` since turn 703 |
| `REG2_3D_NOBAKE=1` | turn 629: hide every batch the bake added — the editor's edits too — in the 3D view and in the top-down 3D frame (read every frame, so `gameapi.py env REG2_3D_NOBAKE 1` flips it live); the classic 2D frame never had them |
| `REG2_3D_EDITS=<file.csv>` | turn 629 / 673: read the fill data from another file than the one looked up for the map being played (`=0` turns the pass off). One fill file per map: `facefills_<map>.csv` (bil 4 398, ste 6 695, wil 6 713, all 17 maps 64 287 rows: `gap:wall` 15 907 / `gap:ceiling` 27 386 / `bridge:road` 25 194 — `tools/editor3d/autofill.py` runs the rule `mapeditor3d.auto_fill` over every `*.gmp` in the data folder; the rule is fork PR #59's `hidden_faces` plus the `under_deck_floors` rim pass, turn 735). The loader looks for `data/facefills_<map>.csv`, then `<exe dir>/assets/facefills/<map>.csv` (the copy the build ships into the release), then `assets/facefills/<map>.csv`, then the older positional `data/edits3d_<map>.csv`. `facefills` is an English CSV read by column name, any order: `x,y,level,face,tile,rotation,flip,slope,kind,source,shade` — `face` is `left|right|top|bottom|lid|underside|diagonal` (0–6 also read; 5 is the lid's underside, a bridge deck seen from below, 6 the slanted face of a diagonal wall block), `tile` 1–1023 in the map's `.sty`, `rotation` 0–3 quarter turns of the tile, `flip` 0/1 mirror, `slope` `flat` or `ramp` (the face follows a ramp block's gradient slope: the wall trapezoid from the storey bottom up to the slope surface, or the slope surface itself for the lid; the table runs from the lowest step up — `gGmpSlopes` entry 9 is level 7 at z 0..1/8, turn 769, both `mapeditor3d.slope_info` and the bake's `RampCornerHeights`), `kind`/`source` notes the loader ignores, `shade` 0–7 = the game's face-shade group of the map face the tile was taken from (0 the -x wall, 1 +x, 2 +y, 3 -y, 4 the lid …: `mapeditor3d.SIDE_GROUP`, written by `ceiling_tile` for `gap:ceiling` since turn 780), blank = the 3D derives the shade from the face's normal; the face is drawn 0.02 along its normal **only when the map already draws that face** (turn 769; a fill over a face the map leaves out stays on the plane, so no gap opens at its edge — the underside is never pushed) and marked as the bake's own, so the top-down picture never shows it; a row may name a storey the map leaves empty — the loader draws such a storey as the flat shape; logs `map edits: N of M faces painted from <file> (K skipped)` |
| `REG2_3D_TILEATLAS=<file.rgba>` | turn 628: dump the whole tile set as one 2048×2048 RGBA image (32×32 tiles of 64 px, tile `t` at column `t % 32`, row `t / 32`, palette index 0 transparent) — the tile atlas `tools/editor3d` draws the map with; bil 993 tiles |
| `REG2_3D_NOCARDETAIL=1` | turn 599: cars without their tiling detail tiles (`car_paint`/`car_tyre`/`car_trim`), back to the model-space procedural patterns (A/B) |
| `REG2_3D_NOMETAL=1` | models without the metallic specular branch (A/B) |
| `REG2_3D_NOPAVECELLS=1` | bake without the per-cell paving plane (off by default since turn 561 anyway) |
| `REG2_3D_PAVECELLS=1` | turn 561 diagnostic opt-in: enable the per-cell paving plane in the bake (off by default; also shown as `pave` in the debug panel) |
| `REG2_3D_NOSPRITETEX=1` | do not upload game sprite textures for models; fall back to the runtime sheets (`car.rgba`/`ped.rgba`) |
| `REG2_3D_SPIN=<rad/frame>` | scripted yaw turn for tests, exercises every view direction headless |
| `REG2_3D_SPRITETEX=1` | upload model sprite textures from the game's cache (debug toggle shown in the debug panel) |
| `REG2_3D_SPRITETEXDBG=1` | log the sprite-texture cache key handed to the loader |
| `REG2_3D_STATS=1` | bake/draw statistics (drawn/culled batches, timing) |
| `REG2_3D_MEM=1` | turn 797: one `[mem]` line every 120 3D frames to stderr — RSS / peak, world batches, the CPU copies kept for the Vulkan pass (batch vertices, pick list, tile pixels + relief maps, floor/sea), the GL tile texture count and the sprite cache (`PortWorld3D::MemoryStats`, `PortModels3DDraw::SpriteMemoryStats`). In Vulkan mode the copies are freed after the first upload (`copies freed`), `malloc_trim` included |
| `REG2_3D_TESTBEAM=x,y[,dx,dy]` | one fixed car-headlight-style beam to exercise the lamp shadow pass |
| `REG2_3D_TESTPEDMODEL=<ped>` | test a ped model by its index in the addons (see also `REG2_3D_TESTCAR`) |
| `REG2_3D_TESTSMOKE=1` | the player lights up repeatedly (idle smoking animation test) |
| `REG2_3D_TILEDBG=1` | per-tile batch logging in the world builder |

### Sprite extractor (`REG2_3D_DUMPATLAS`)

At startup the game scans its own sprite cache (`gTextureCache_15D8->GetSpriteTexture`) for types 1–8:
by default up to the sprite count of the type (formerly 512 — it ended pages at `code_obj1` objects 547+, so traffic lights 548–551
were only in remap) with the palette `sprites_2`, and then **all remaps of the type** from its own
`RemapTextureSet` (`mCarRemapTextures`, `mPedRemapTextures`, `mCodeObjRemapTextures`, `mMapObjRemapTextures`,
`mUserRemapTextures`), composing from them **a 1024 px wide atlas page** and saving:

```
atlas_<typ>.rgba   "RGBA" header + width + height, then pixels (format read by tools/audit/rgba_to_png.py)
atlas_<typ>.json   {"page","width","height","sprites":[{"name":"ped_003_p0","x","y","w","h"}, ...]}
```

On top of that, a separate page **`atlas_damage`** — car damage textures (`GetCarDamageTexture`, 64 entries), from which
the damage model will be built.

Plus **`atlas_car_deltas.json`** (turn 807) — every car sprite's own delta table:
`{"deltas":[{"model","sprite","true","count","len":[...]}]}` with the byte length of each delta slot 0..21 (0 =
absent): the complete inventory of what a car's sprite can animate (`CarDeltaBitsEnum`: 0..4 damage, 5/6 brake and
headlight, 7..10 front-right door frames, 11..14 rear-right door frames, 15..18 roof lights, 19..21 car graphics;
mask bits 22..31 apply slot `bit - 17` mirrored). The door-frame section reads `num_doors` at `num_remaps + 0xE`
(the struct field's offset is right only for a one-entry `remap[]`; the old read gave 12 of 83 cars the wrong door
frame sets).

The entry name is `typ_indeks_p<prawdziwa paleta>_r<remap>`: `p` is the palette number returned by
`Gtx::GetTruePalette` (for peds 3118–3170, for cars 3081–3117), `r` is the remap variant. It is exactly these variants that give
**NPC clothes and car paint** — verified: `atlas_ped` 25 634 entries (24 648 with remap), `atlas_car` 3 361
(2 772 with remap). Counter in the log: `[render3d] atlases: 9 pages written to <folder>`.

### Atlas set for models (`tools/atlas/build_atlases.py`)

The game dump is the raw material; the pages that live in `addons/atlases` are built by:

```powershell
python tools\build_atlases.py --dump "D:\Games\GTA 2\dumped\atlas" --out "…\addons\atlases" --scale 2
```

- **separate runs for states**: `ped_stand` and `ped_lie` (a dead/lying NPC does not mix with the standing frames, so
  height and silhouette are taken from the right artwork), `car_body`, `car_door` (open doors) and `damage` (damage
  masks),
- `state` = frame position in the block of eight (animation frame played by the game), `pose` = `stand|lie|body|door`,
- `palette` and `remap` on every entry: clothes and paints distinguishable without comparing pixels,
- **2× scaling (Lanczos)** of the `ped_*`, `car_*`, `damage` pages — model textures are made from them; the `font`,
  `user`, `code_obj`, `map_obj` pages stay at 1× as reference material,
- duplicates (the same artwork under many palettes) are folded once; entries point to the same rectangle,
- the legacy `ped.rgba` / `car.rgba` runtime sheets are still written from the base (palette 2, remap 0, at 1×) if the
  script is asked to, but they are no longer shipped or needed: cars and peds upload the game's own sprite texture.

**Note:** `addons/atlases/user.png` in the old set has **wrong colours** (faces in sepia, white lettering) — the new
`atlas_user` from the extractor is correct (verified: the same faces, weapons and fonts in true colours).

### Car tool files (`tools/cars/`, turn 297)

The car tooling is five files, grouped by topic. Each merged file takes the old tool name as its first
argument and otherwise the same flags; with no command it runs the main one.

| file | what it does | commands |
|---|---|---|
| `spritescan.py` | the sprite measurement: `SpriteParts` (masks, cabin, wheels, lamps), `sections`, `rim`, the
door spans from the game's opening frames | `scan` (default), `sections`, `rim`, `doors` |
| `carparts.py` | per-pixel part labels, the pixel-level paint/detail map and the analysis review report | `parts` (default), `map`, `review` |
| `vehicle_types.py` | roster (`VEHICLES`, body shapes, door swings) and the side-profile table
(`PROFILES`, `STYLE_OVERRIDES`, `profile`) | `types`, `profiles` (both by default) |
| `sprite_study.py` | the section study, the anatomy document and the atlas contact sheets | `study` (default),
`anatomy`, `sheet` |
| `cars.py` | the generator: `--dump-spec` writes `car_spec_NNN.json`, `--check` measures the simple
silhouette against the sprite, `--refresh-doors <folder>` patches only `door_art` in every spec from that folder's
`doors.json` (turn 814: no atlases needed, the models take the measured doorways) | — |

### Car sprite analysis (`tools/cars/spritescan.py`)

Before a model is made, the sprite is broken down into parts — and it is a picture to look at, not to trust:

```sh
python3 tools/cars/spritescan.py --atlases "$GTA2_DIR/addons/atlases" --cars assets/specs/cars/cars.json \
    --out dumped/parts [--only 0,30]
```

For each car it writes `parts_<NNN>.png` (sprite | roles | parts | relief) and `parts.json` (cabin, wheels, lamps,
window/roof pixels). Steps: orientation to vertical → k-means on colours → **relative** roles with respect to the
sprite brightness (paint/dark/bright) → wheels as dark blobs at the edges → **windows measured along the car axis**
(below) → lamps as bright blobs at the ends → **relief** = distance from the edge (bodywork) + brightness (detail),
windows lowered.

**Windows (`_measured_windows`).** Along the middle line of the sprite (the middle third of the width), brightness and
**chromaticity** (colour with brightness divided out) are computed per row, and then:

- **roof** is the longest bright band (`L ≥ 0.80·ref`) sitting inside the silhouette — found on 68 of 83 cars,
- the **window** is a band of a **different colour** than the paint (`chromaticity distance from paint > 0.55·max`), adjacent to
  the roof at the front (windscreen) or at the rear (rear window) — this separates the dark bonnet (the same paint in shadow) from
  the glass; on a barren band the tolerance is 6 % of the length,
- **convertible/roadster** (no bright roof, dark cool band in the middle) is `canopy`: the whole cabin is glass,
  the ends of the band are the window slopes. The canopy band goes **by chroma** (`distance > 0.20` from paint), not by brightness —
  previously a bright reflection on the bubble (Beamer, Minx, Morton, Maurice, Arachnid, T-Rex) broke the run and the sofa
  came out a dozen rows too short (turn 224: Beamer 63..85 → 61..105, which matches the art);
- **split windscreen** (`windscreen_split`, turn 224): in the glass band a brighter middle column is searched for
  (post ≥ 0.12) or a gap in the glass mask — 41 of 83 cars. In the model it yields a post: `build_threebox` (from the glass
  base to 80 % of its length, excluding teardrop/bubble) and `build_onebox` (up to `body_top(z)` to `cab_rake * 0.86`), plus
  the post at the edges of the side window band is a loft station, so the glass edge is a line, not a saw.

The result goes to the spec (`glass: {roof, windscreen, rear_window, canopy}`) and **the geometry is built from it**. When
the art gives no bands, the previous approximation from the game table remains (`front_window`/`rear_window` — these are offsets
of the **side** windows, not cabin edges; that is why the old cabins stood ~20 rows too far back). **Turn 183**:
`glass_mask`/`roof_mask` in `SpriteParts` are classified per-pixel (no rectangular bands across the whole width of the
car), and in `build_car.py` the side windows of three-box cars (and the Beetle) end at the roof line
(`roof_rail = cabin_top − 0.26·(cabin_top − belt)`, side normal `|ny| < 0.20`), not at the top of the roof; the door
windows are clipped to the zone between the A/C posts. The hypercar (`shape.body = hypercar`, Schmidt) is built as a
painted teardrop canopy with the glass as separate panes over it (see "Schmidt roof (car_036)" above).

**Windscreen bow (`glass.windscreen_bow`, turn 198).** The sprite is a picture of the car from above, so a windscreen that
wraps around the posts has a **curved front** in plan: the middle of the windscreen starts further toward the bonnet than its outermost
columns. `SpriteParts.windscreen_bow()` (`tools/cars/spritescan.py`) computes it directly from the glass mask — the average of the
first glass rows on the outermost columns minus the row in the middle, in sprite pixels (`px`), together with the
half-width at which it was measured (`half_px`). `tools/cars/cars.py` writes the result into `glass.windscreen_bow`.
Measured for 57 cars; a clear bow (≥ 0.3 px and measured glass) is had by 20 — Meteor 47: 5.5 px, Meteor 48: 5.0,
Hachura 49: 4.75, Michelli 53: 3.75, Trance-Am 62: 3.5, Miara 37: 2.62, Stinger 46: 2.38, Z-Type 70: 2.25.
Geometry: `loft()` and `loft_dome()` accept `warp_z(x, z)` (displacement of the point along the car), and `build_car.py`
assembles `windscreen_warp` from the measurement — the bow is **quartic** `(x/half)^4`, because that is how the sprite looks (flat middle,
the outermost columns move only at 0.7–0.9 of the half-width), it is clipped to the measured half-width
of the glass (the greenhouse is wider than the glass and extending it further ate the whole windscreen), limited to
0.5 of the windscreen band length and fades to zero at the roof edge (so the roof stays perpendicular to the body). It counts
only for measured windscreens (`windscreen_measured`) — a band from the table would produce a bow from noise.

**Glass plan and rounded corners (turn 225).** `SpriteParts._glass_band` computes two things from the glass mask:
`half` (the widest point of the glass as a fraction of half the body width) and `corner_front`/`corner_rear` (the distance from
the end of the band to where the glass reaches 90 % of the width = the corner radius as a fraction of the band length). Spec:
`glass.windscreen_band`, `glass.rear_band`. In `build_car.py`, `loft()`/`loft_dome()` pass also the **x** of the wall to `material_of`, and the glass is cut by `glass_round_allow(half, radius, edge, span)` (a quarter circle: at the end of the band the glass is
narrower by `radius`, the full `half` is `radius` deep); `radius = min(corner·span, 0.22·span, 0.45·half)`. The test by x
replaces the normal (`|n.x| < screen_shoulder`), because the edge by x follows the loft ring line, while by the normal it stepped. `SpriteParts._split_post` additionally gives `glass.windscreen_post = {present, x, w}` — a measured post (as to position and width), not merely detected.

**Door and window frames (turn 225).** `build_threebox`: loft levels `(belt, belt+sill, roof_rail−rail, roof_rail)` —
the glass is the middle band, and the glass in the door passes through `panel_window_ok(z, y, z0, z1, y0, y1, margin, radius)` (a frame
at both ends of the door + rounded corners). `build_onebox`: the same frame levels (`band_lo`, `band_hi`), doors with a
frame, side band only on the wall facing sideways; loft stations at the window band boundaries (for "cab" also at
`cab_rake`, rear quarter 0.82..0.88).

**Large vehicle windows (`build_onebox`, turn 224).** Van, bus, APC, buggy and train have a windscreen narrow in the middle of the width
(`|n.x| < 0.30` — painted A-posts and rounded corners from the `barrel` line), ending
at 86 % of the cabin slope (`cab_rake * 0.86`), and not a sheet from sill to roof and from edge to edge. The rear window
by the same rule (`1 − 0.86·tail_rake ≤ t ≤ 1 − 0.02`) — previously `|n.x| < 0.45` with `t ≥ 1 − tail_rake − 0.02`
painted the corner with glass and wrapped it onto the side (bus). The side window band is only the wall facing sideways (`|n.x| > 0.55`)
and has **loft stations at the band boundaries** (`is_window`: 0.05/0.22/0.82/0.93 for "cab", 0.06/0.94 for "full",
0.25/0.75 for "slit") — the glass edge is a station line.

### Car parts pixel by pixel (`tools/cars/carparts.py`, turn 185)

`SpriteParts` gives only coarse masks (paint, glass, roof, tyres, lamps). `tools/cars/carparts.py` adds a **part map
per-pixel**: each part's mask is a connected area of pixels, not a rectangle or band of rows. Classes:
`hood`, `roof`, `trunk`, `glass`, `side_glass`, `door_left/right`, `lamp_front/rear`, `bumper_front/rear`,
`grille`, `mirror`, `detail`, `trim`, `tyre`, `rim` (`tools/cars/carparts.py --atlases ... --cars ... --out dumped/parts`
writes `parts_<NNN>.png` and `parts.json`). For each class it computes the rectangle, area, position across (%)
and along the car, and for lamps, grilles, mirrors and details also the **contour** `profile` = rows `[z, x_lewy, x_prawy]`
normalized to the car width in that row; the generator (`build_car.py`) turns this into thin solids of that
shape (`add_contour_part`), not boxes.

**Per-pixel soft materials + region evaluation (turn 379).** `carparts.analyse` now labels a sprite in two stages.
`spriteanalysis.material_posterior(parts)` scores every opaque pixel for eight materials (`paint`, `glass`, `chrome`,
`trim`, `dark`, `lamp_white`, `lamp_warm`, `lamp_cool`) from its colour against the paint model, local contrast,
local texture/smoothness and position (the cabin rows give a soft screen/roof-flank glass prior and the ends a soft
lamp prior), then runs four bilateral mean-field iterations: the eight neighbours of a pixel vote for their material,
weighted by colour similarity (`exp(-|Δrgb|²/2σ²)`, σ = 0.16), and the neighbour share is added to the pixel's log
weights. A dithered speckle joins the material around it while a real colour edge keeps sharp. `key_components` then
groups equal-key pixels (material × panel zone: bonnet / roof / trunk / door left, door right / body / front and rear
end zones; side glass on the roof flank) into connected regions. Each region is evaluated from its mean material
weights, z/x position, size, fill, contrast and wheel closeness: every part hypothesis is scored, the winner is the
region's label and its score (`weight`) plus the runner-up margin (`margin`) are kept. A large piece of another
material inside a panel zone (a pickup bed, a two-tone flank, a dark roof) stays that panel; a small non-paint piece on
a top surface is evaluated as an ornament/vent (top 5 of each, the rest reverts to its panel). The `find_lamps` blobs,
`parts.tyre_mask` and the rims in the wheel boxes stay authoritative. `analyse` also returns `materials` (pixel class
counts), `material_confidence` and, with `with_regions=True`, the evaluated region list. `carparts.py review --atlases
... --cars ... --out <dir> [--render]` writes `sprite_review.json` (regions with weight/conf/margin/material/geometry
and notes per car), `sprite_review.md` (compact tables) and with `--render` `audit_<NNN>.png` (sprite | materials |
parts) — the report handed to the agent for evaluation.

**Measured lamps and grille on the body (turn 352).** The outlines now sit on the car's surface, not at the sprite row's
own height: `add_lamps(..., surface=tub_height)` passes the bonnet/boot centre-line (`tub_height(z) = belt·(0.86 +
0.14·sin πt)`) into `add_contour_part_sym`, which lays the lens at `surface(z) − h/4 .. +3h/4` with `lens_h =
min(lamp_h, 0.018)`. Before, the measured lamps used `lamp_y` straight from the sprite and were buried inside the
nose/boot panels, so a three-box car only ever showed the generic LAMP/TRIM boxes. `build_threebox` now draws that nose
LAMP bar and the tail LAMP box only when the car has no measured lamps at that end (`measured_parts(front)`: the two
biggest lamp contours with a profile), replaces the TRIM grille box with the measured `parts.grille.profile` contour on
the surface (chrome/trim, `not fastback` — A-Type 42 and Z-Type 70 keep the Zaton nose), and adds a rear number plate
(`add_plate` at the tail) where the removed cream tail box used to read as one. Hypercars keep their own nose.

**A measured lamp must be lamp-shaped (turn 354).** The part map takes the sprite's brightest blob at an end, and on
many cars that is the lit bumper bar or the glare painted across the boot (the Minx's rear blob is 0.833 of the body
width) — laid on the boot lid it read as a pale plate sticking out of the tail like a spoiler. `LAMP_MAX_WIDTH = 0.40`
and `measured_lamp_like(rec)` in `build_car.py` drop such a blob from `add_lamps` (and from `build_threebox`'s
`measured_parts(front)`, so the generic nose/tail boxes return for that end); the sprite-scan fallback blobs
(`spec["lamp_front"]` / `spec["lamp_rear"]`) are filtered by the same share of the width, and the end falls back to
the standard pair of corner lamps (`lamp_dome`, red for the tail).

**Split windscreens audited against the sprites (turn 359).** `carcheck.py`'s `post` column now measures the pillar
for real: narrow paint/chrome triangles (every vertex within 2.1 cm of the centre plane) between 18 % and 82 % of the
front screen's height whose triangles span ≥ 30 % of it — the old test only asked for paint above the glass at the
centre, which the roof's front edge satisfies on every car. 36 of the 83 cars have a split: the Stinger (46, bubble
canopy) now lays the post along its dome (`bubble_top_at` over the cockpit stations), the Train Cab (60) gets one on
its upright screen (the one-box split used to need a raked cab), and six measured splits that were the art's own
furniture — Fire Truck 17's grille, Medicar 34's bonnet front, Hot Dog Dummy 4's hot dog, Box Car 6's side panel,
Container 65, Transporter 66 — are switched off by `vehicle_types.SPLIT_SCREENS` (`split_screen(model)`, applied by
`cars.py --dump-spec`, which also clears `windscreen_post`): the sprite scan reads the split off the game's table band
when it cannot measure the glass rows, so those readings are overridden.

**The roof is one flat colour from a small patch of the sprite's roof band (turn 359; supersedes the turn 354
greenhouse pixels).** The sprite draws its roof across the whole body width with the artist's shading, highlights and
stripes — stretched over the 3D roof that picture read as patches, and flattening it to the body lacquer lost a canopy
car's dark roof. `AnalyzeCarSpritePaint` (`models3d_draw.cpp`) finds the roof band in its own class map: the gap
between the runs of glass rows in the middle third (the windscreen and the rear window; a canopy's single run gives its
middle), runs shorter than h/16 rows ignored. From it one colour is taken — the **middle half of its rows, the columns
within a fifth of the body width either side of the centre** (`mRoofColour`, times the lacquer shade); since turn 384
that colour is the paint-class weight-median of those pixels (paint + glass on a canopy), not their plain mean; since
turn 388 a paint-hued roof sample (chroma distance < 0.075, luminance 0.62..2.60 of the paint) becomes the lacquer
(so the Romero's cream roof band reads as body colour) and the band itself falls back to the model's glass labels
where the chroma rule collapsed it (a remapped canopy). `BuildCarSheet`
fills the sheet's **roof region** (bottom quarter: rear u [0, .45], front u [.45, .90], roof u [.90, 1], v [.75, 1])
with it; with no band found the region is the lacquer. `build_car.py` `PLAN_UV_REGIONS` carries the same layout and
`bake_plan_uv` gives a face the `roof` role when it is top-facing, inside a roof plate (top y + z range that
`add_roof_extras` and `build_beetle` record) and at the roof's own height — the deck beside the cabin stays on the plan.

**The passenger car's roof is a dome (turn 553).** `build_threebox`: the roof stations ride `roof_arc = 0.10` of the
cabin's rise along `roof_front..roof_back` and their plan draws in towards the ends (`roof_plan_taper = 0.07`); the
greenhouse section's crown is `cabin_crown = 0.14` of the section height with its rail radius h·0.18
(`greenhouse_section`), i.e. a 16 mm edge drop where the old roof had 8 mm across and 2 mm along. `roof_peak` (used
by `add_roof_extras` and the roof plates) follows `roof_arc`, and `build_threebox` returns `roof_peak` so a measured
roof ornament rests on the crown instead of inside it.

**A measured roof ornament is laid on the cabin's own crown (turn 704).** A flat slab at `roof_height` stood over a
crowned roof's edges — the Rumbler's (071) two chrome ribs hovered 13 mm above the roof at their own x. `build_threebox`
now stores its `cabin_wall_y` as `BODY.roof_surface` (`(x, z) -> y`, `None` on the flat roofs of the box bodies, the
tractor and the train) and `add_measured_details` lays a `roof` ornament with `add_deck_plate` — the call the taxi's
sign uses — one plate per side for a one-sided outline, `columns=1` for a strip narrower than 5 cm (four columns over
9 mm only added slivers). 071 rebuilt: the ribs' underside 0.313 → 0.297 m, 5556 triangles (was 5572), crossings 0.

**Split screens are only what the art draws (turn 553).** `spritescan._find_glass` no longer measures a windscreen
post on a *synthetic* band (the table's rows, not the art's — 22 of the 36 split screens were synthetic), and
`_split_post`'s bright fallback now needs a sharp narrow stripe (brightest column of the middle quarter within 12 %
of the half width of the centre, ≥ 0.25 over the columns 3–5 px either side, half-contrast width ≤
max(4, 0.075·span) px). `vehicle_types.SPLIT_SCREENS` lists the measured bands that are something else: 12 Cop Car
(lightbar), 19 GT-A1 (roof roundel), 42 A-Type (roof highlight), 50 B-Type (centre chrome line), 69 U-Jerk (hood).
The fleet keeps 4 split windscreens (0 Romero, 29 Dementia, 35 Benson, 82 Jagular) and 4 rear splits (0, 35, 42,
62); the panes are laid either side of the gap in the glass (turn 527/533), never a post tube.

**The measured grille is a low bead, not a block (turn 553).** `build_threebox` `GR_MAX_H = 0.016` (the slab's
height) and `GR_MAX_ROW = 0.055` (rows further back than 5.5 % of the length are dropped): the band the part map
measures across the bonnet's nose is the art's own dark shading (already painted through the plan uv), and built to
the band's depth it was a 3.5–10 cm cube on the Wellard, the Shark and the Wreck 0.

**The Transporter (66) is the car carrier its sprite draws (turn 553).** `build_trailer`, `style == "transporter"`:
an open deck lofted from the sprite's own stations *above* the wheels (`bottom = base + 1.52·wheel_radius`, no arch
cut), 0.225 high instead of the Container's 0.617 box; a rack rail box along each side, eight chrome runner tubes
(`sides=6`) at the sprite's own rows (front 12..35, rear 190..215 of 254), a chrome arch and the loading ramp as a
wedge lying on the deck; the legs and drawbar stop 20 mm over the road, and `add_measured_details` skips this style
(its bright blobs are those very runners and ramps).

**Vertex budget (turn 553).** The 1940s front: 5 stations and `CORE_ARC`/`FENDER_ARC` = 4 (21-point sections) —
210 triangles for the core, 296 a fender; `WHEEL_SIDES = 12` (was 16) for the road wheel rings. Fleet 576 818 →
534 046 triangles.

**The Medicar's roof wears the sprite's own art (turn 543).** `PLAN_ROOF_STYLES = ("medicar",)` in `build_car.py`:
for those styles `bake_plan_uv` gives every up-facing face the `plan` role and never the flat `roof` colour — the
sheet has no roof band for the ambulance (`REG2_3D_CARPAINTDBG=1`: `roof 0.000 0.000 0.000 (band rows -1..-1)`), so
the flat roof fell back to plain lacquer and the seam to the rim-band shoulder came out as a sawtooth of triangles.
The roof's red cross, the cream bonnet and rear and the red flanks are the art itself now; the chrome luggage rack
`add_roof_extras` used to build for the Medicar is gone (the sprite paints that too).

**The Medicar's roof is lacquered again (turn 559).** User: "poprawić Medicar, użyć lakierowania, zamiast nakładania
tekstury". `PLAN_ROOF_STYLES` is empty again and `bake_plan_uv` gives every up-facing face of a `medicar` the flat
`roof` role (the sheet's roof region, which wears the body's own lacquer when the sprite has no roof band): no
sprite plan art stretched over the roof and bonnet, and no rim band near the edges (the seam that was the turn-538
sawtooth). `car_034.glb` rebuilt: geometry unchanged (5 471 triangles, 19 materials, the roof faces' uv region is
the only change); carcheck 0 flagged, 0 overhangs.

**The Cop Car's roof and bonnet are lacquered too (turn 564).** User: "zobacz jeszcze Police Car czy nie jest
oteksturowany". The `police` style is in the same `bake_plan_uv` branch as the Medicar
(`if style in ("medicar", "police"): role = "roof"`), so every up-facing face takes the sheet's flat roof region —
the sprite's bonnet art (the painted ribs and the windscreen line) is no longer stretched over the hood. The pale
top against the dark flank band comes from the sprite's palette (remap 0), the red/blue light bar is the model's
own 3D piece. The roof band of that sprite is found by the `BuildCarMaterialMap` fallback below (`roof 0.508
0.599 0.678 lacquer (band rows 18..34)` under `REG2_3D_CARPAINTDBG=1`). `car_012.glb` and the whole fleet rebuilt.

**Car fleet optimisation, turn 564.** The two outliers from turn 559's list: `contour_rows` sorts the measured rows
by z and simplifies them with a Ramer-Douglas-Peucker (`simplify_contour_rows`, `CONTOUR_TOL = 0.0020` cells ≈ a
quarter of a sprite pixel; a row goes when both its span edges lie on the line between the rows kept around it),
and the glass panes' column thinning (`thin_shares`) gap went 0.004 → 0.020 in `add_canopy_glass_panel` and both
`add_screen_glass_panel` paths (the share sets union the wall vertices of every row, so drifting near-duplicates
made 25–29 columns a pane). Fleet 534 046 → 529 622 triangles (−4 424, −0.83 %): Schmidt 36 13 526 → 11 946,
Stinger 46 9 174 → 8 106; `car_glass` 26 824 → 25 340, `car_chrome` 30 668 → 28 940. Body loft, tyres and lamps
untouched — `car_paint` 255 758 is still 48 % of the fleet and is the tuned tub shape, not padding.
`carcheck.py --all` 0 flagged, `audit_car_models.py` 0 overhangs, `--intersect` over the fleet 0 crossing pairs,
`modelsheet` views before/after identical (12 excepted, its top).

**The Romero's tail is tapered (turn 543).** `vehicle_types.BODY_SHAPES[0] = "tapered"` (`shape.body` in the spec):
`build_threebox` `tail_taper(z)` draws the plan in to 0.80 of the half width and the deck down to 0.86 of its height
over the last 24 % of the length, behind the rear arch; `tub_half`/`tub_h` carry it, and the rear bumper, the fins
(`fin_half`, `lid = tub_h(z_back)`) follow it. The sprite's outline is a full-width rectangle to the bumper, so this
is a deliberate departure from the measured plan (plan IoU 0.975 → 0.975).

**The 1940s front: a narrow bonnet core between two fenders (turn 543).** In `build_threebox` for `fendered_front`
(the `fins` bodies — kind `car` and `limo` — and the `fastback` shapes; 18 cars):
- the **bonnet core** is its own `loft_dome` volume standing over the tub's lid from behind the measured grille band
  to the cowl (half width 0.40 → 0.50 of the tub's, top `tub_lid_y(0, z) + 0.22 · (tub_h − base)`, crowned
  `rounded_section(..., crown=0.10)`, 9 stations), built inside `forced_plan_uv()` — new `uv_role` 3 in
  `bake_plan_uv` forces the `plan` role, so the core's top wears the art's bonnet (seams, ornament strip) instead of
  the flank band the `near_edge` rule would give a face inside 0.65 of the half width;
- the **fenders** are a rounded `loft_dome` mudguard over each front wheel, outer face at 0.978 of the plan's half
  width, top 0.16 of the body height under the lid centre line, nose to front door, arch-clipped like the Beetle's;
- what rests on the bonnet follows it: `BODY.deck_surface_x` (a function `(x, z)` of the body's top; `add_contour_part`
  / `add_contour_part_sym` accept it as `surface_x`, the measured grille band samples its row corners), a measured
  hood badge is laid as an `add_deck_plate` grid across the core (rows clamped to `BODY.bonnet_core_half`, rows in
  front of `BODY.bonnet_core_z0` dropped), the chrome spear starts at the fender's rear edge, and
  `add_side_markers(..., skip_front=)` leaves out the amber side marker the fender would bury;
- the **Bug / Big Bug** (`build_beetle`): fender tops 0.46 / 0.40 → `front_fender_top` 0.58 / `rear_fender_top` 0.50
  of the body height (the lamp placement reads the same constants through `fender_mesh_top`), so the wings stand
  proud of the dome's shoulder beside the bonnet.

**The beetle's wings stand on the dome's flank, inside the plan, and their lamps ride the wing's own chords (turn
702).** In `build_beetle` (the Bug 8, the Big Bug 38):
- each wing's bottom ring is at `base + body_h * 0.20` (was 0.05, the sill): from the sill up to the shoulder the egg
  dome is narrower than the wing's inner wall, so the wings' lower ends hung beside the body as a free skirt;
- the wing's top line is `base + body_h * (top_frac − 0.10·|along|^2.5)` (was `− 0.10·(1 − fender_bump)`), the same in
  `fender_mesh_top`: a smooth fall to both ends instead of a droop in the last chord (the nose was a 30 mm beak, the
  curve 13 mm above the mesh);
- each station's half is clipped to `half_width_at(z) * ARCH_LIP_PLAN_SCALE` — the wing never stands outside the plan
  the sprite draws for its own row (the Bug's rear wing no longer runs 2.5 px proud over rows 82–86);
- `fender()` returns its stations and offset; the headlamp is a tube of `clamp(width * 0.036, 0.011, 0.019)` capped to
  0.68 of the wing's half width at the lamp's z, centred on the wing (not at `reach − lamp_r`), at the row of the
  game's own lamp pixel `lamp_px` (21 px from the nose on the Bug, 25 px on the Big Bug), bent through the wing's
  station chords with a 1.2 mm clearance.

**The body flank is straight and the roof narrower than the body (turn 388).** The sprite's top-down silhouette is
widest at the fenders and pinched over the cabin rows, so the measured station half widths run wide-narrow-wide along
the length; lofted, every passenger car had an hourglass body with waves along the whole side. `straight_side`
(`build_car.py`) was only used for the boxy kinds and now runs for every body but the two measured shapes
(`hypercar`, `bubble`) and the beetle: the stations between 14 % and 86 % of the length all take the widest of them,
and the end stations blend from their measured value into that width along a smoothstep. Since turn 628 the span
flattened is the *cabin's* own (from the measured glass rows, clipped to that 14 %..86 % window) and every other
station keeps the art's width, so a sprite whose rear half is narrower than its front keeps its plan. `build_threebox` now sizes
the roof from the sprite's measured roof band (`parts.panels.roof.width`: the roof's rows over the body's width,
0.49 on the Romero): `cabin_top_scale = clamp(roof_width / 0.90, 0.42, 0.80)` instead of the fixed 0.73, so the roof
is about half the body wide (Romero's up-facing roof half width 0.180 → 0.151 of a 0.247 body half). The cab-box
bodies (truck/tow/pickup, `build_cabbox`) lay one side pane per door across the whole window band, partitioned
between the doors at the pillar between them — the old cut left a door pane with two narrow panes of its own either
side (the U-Jerk's blob with two ears).

The analyser also finds small elements on the upper panels: bright/chrome **ornaments** (decorations, signboards) and
dark **vents** (wide patches on the bonnet/roof/boot). `tools/cars/cars.py --dump-spec` saves the result in
`spec["parts"]`; `build_car.py` uses it for lamps (outline from the mask instead of default boxes), bumpers (width,
height and chrome/trim from the mask), the grille (contour and material) and ornaments/vents. `tools/cars/carparts.py map` draws the
same map as the `parts` panel in the audit. The wheels (`spritescan._find_wheels`) now have size and
shape limits — a dark strip along the car's side is no longer a "tyre" (on the B-Type a blob 57 px tall ate the roof), and for cars
from the `front_wheel`/`rear_wheel` table the missing wheel is picked in a window around the axle. All 83 cars:
`build_models.py --only car_` = **145 860 triangles** (on average 1757 per car, max 3082) — the increase from 124 548 is
the geometry of measured details/lamps/ornaments, not a denser body mesh.

### Car sprite sections (`tools/cars/spritescan.py` + `tools/cars/sprite_study.py`)

The model is not made pixel by pixel from the silhouette: the sprite is cut into **sections** along the length of the car and it is their
averaged dimensions that go to Blender. Sections (`tools/cars/spritescan.py` `sections`): `nose` (bonnet or van cab-over),
`windscreen`, `roof`, `rear_window`, `tail` (boot/bed); a car without measured bands (bus, train, tank) is
one `body`. Each section has: `row0`/`row1` (range of artwork rows), `fraction` (share of length), `half`,
`half_start/half_mid/half_end` (half-width in cells: start / middle / end of the section) and `taper`. Plus
`corner` (how long the silhouette narrows from the end to 95 % of the width — the front/rear rounding radius) and `axles`
(wheel offsets from the game table as a share of length).

```sh
# one sprite
python3 tools/cars/spritescan.py sections --atlases "$GTA2_DIR/addons/atlases" --cars assets/specs/cars/cars.json --only 50
# study of the whole list: aggregates per car type, outliers, montages and the median table (prior) per type
python3 tools/cars/sprite_study.py --atlases "$GTA2_DIR/addons/atlases" --cars assets/specs/cars/cars.json \
    --out dumped/sprite-study --render --prior-out assets/specs/cars/sections_prior.json
# what shifted between two detector passes (algorithm tuning)
python3 tools/cars/sprite_study.py --compare dumped/sprite-study/sections.json /tmp/sections-new.json
```

`tools/cars/sprite_study.py` computes per car type (`car`, `sports`, `van`, `truck`, …): which section layout dominates
(`three-box`/`cab-box`/`box`/`plain`/`canopy`), the median and quartiles of each section's share, the median `corner` and `axles`,
prints **outlier cars** (a section further than 10 pp from its type's median — this is a hint to look at the
artwork, not a verdict), draws `montage_<typ>.png` with the sections overlaid on the artwork and saves `sections.json`,
`report.txt`, `outliers.txt`. `--prior-out` saves the median table (`assets/specs/cars/sections_prior.json`), and
`--prior-in` checks a given pass against it (list of discrepancies).

State (2026-12): 83 cars, **72 with measured bands**, 11 without (trains, tank, bus, some vans — a single `body`);
types: `car` 12/14, `sports` 21/22, `compact` 8/9, `van` 11/12, `truck` 4/5, `limo` 3/3, `pickup` 2/2. `--prior-out` gives e.g. for the `car` type:
`nose 15.6 % · windscreen 3.5 % · roof 30 % · rear_window 4.3 % · tail 42 %`, `corner 0.05/0.05`,
`axles 0.19 / 0.78`.

All rows below (`row0`, `row1`, `sections`, `glass`) are in the **flipped artwork**: `SpriteParts` reverses
the rows so that `row 0` is the front of the car (in the game buffer the first row is the rear — see "Car sprite orientation").

### Side profile: heights that the top view does not show (`tools/cars/vehicle_types.py`)

The car sprite is a photograph of the **roof**. Everything that can be measured from it — length, width, sections along the car,
window pass, wheels — lies in plan. **The artwork contains not a single pixel of height**: there is no side view, so
one cannot measure how tall the body is, where the sill ends, where the belt line runs and how high the
windows reach. These numbers are **guessed** — and that is why they must be in one table with justification, not scattered as literals
across the builders (hence a van had a window band at 44–74 % of height, like a bus, and a flat plate beneath it).

The rake of the windscreen and rear window in the model **follows the rows of the measured band** (turn 137): as long as the builder forced a
rake ≥ 0.75 of the cabin height, the model's glass lay on the bonnet rows and the shader applied bonnet pixels to it instead of a
window. Now `PlanUv` for walls inside the silhouette (cabin rake) reads the plan at its own z, and the sprite end band
gets only the true end of the solid (`insideZ`, the same test as in `PlanRimUv`). The doors have their own glass
(`car_glass_door_N`, sharing a hinge with the skin).

The method is "measure the plan, guess the side and keep the two linked":

- **plan** — from `tools/cars/spritescan.py` (`sections`): sections, widths, window pass, cabin rake, end radii;
- **side** — the `PROFILES` table in `tools/cars/vehicle_types.py`, per car type (`van`, `bus`, `truck`, `pickup`, `tractor`,
  `apc`, `buggy`, `train`, `wreck`, …) with a few style exceptions (`STYLE_OVERRIDES`: `truck/fire`,
  `truck/garbage`, …);
- **link** — the body height still scales with the sprite width (`height`, the same heuristic as
  always — the sprites are drawn squat), and the windscreen rake comes from the measured plan (`rake`),
  so the angle follows from the profile's proportions. One number in the table shifts all cars of a given type the same way — which means
  the guessing is **tunable**, not random.

What each number means (fractions of body height from the ground):

| key | meaning |
|---|---|
| `height` | body height as a multiple of the sprite width (before clamping in the builder) |
| `sill` | top of the dark sill strip (rocker) — the lowest level of the side |
| `belt` | bottom of the side window (belt line) |
| `win_top` | top of the side window (roof line) |
| `top_scale` | how wide the roof is relative to the belt (tumblehome); the shoulder rounding is an arc of the section |
| `window` | where the side has glass: `cab` (cabin window) · `full` (band with posts) · `slit` (slits) · `none` |
| `rake`, `rear_rake` | where the cabin roof / rear window begins (fraction of length; 0 = no rake) |
| `bonnet`, `bonnet_top` | length and height of the **bonnet** in front of the windscreen (fraction of length / body height) — only the Medicar (34), the only van with a bonnet (turn 209) |
| `cab_top`, `cargo_top`, `cab` | the cab-and-box kinds (`truck`, `pickup`, `tow`): the cab roof and the cargo rim heights (fraction of body height) and where the cab ends along the car. `build_cabbox` now reads `cab_top`/`cargo_top` from the profile (turn 377: `pickup` `cab_top` 1.00 → 0.90, the U-Jerk's and the Pickup's cab read too tall) |

The table goes into the spec (`profile` in `car_spec_NNN.json`, `cars.py --dump-spec`), and `build_onebox` /
`build_cabbox` / `build_tractor` / `build_threebox` read from it the heights, `sill` (an extra level in the section:
sill band → `TRIM`), `belt`/`win_top` (glass band) and `top_scale`. `python3 tools/cars/vehicle_types.py profiles` prints the
table.

**`beetle` (model 8, "Bug", turn 144)** is a separate type: one dome from bonnet through cabin to the rear (no separate
boot, flat roof or vertical cabin on a tube), an egg-shaped cross-section (`dome_section` — widest point at 42 % of height, so the side has no vertical wall),
fenders protruding to the very silhouette of the sprite with round headlamps on the front ones, and the roof line
follows directly from the sprite bands (bonnet → glass → roof → rear window → rear). Previously the model went through
`build_threebox` with type `compact` and read like a van.

### Doors: how many, where and what they hang on (turn 145)

Three sources, none guessed:

* **game table** — `car_info.num_doors` + `door_info {rx, ry}` (`gGtx_0x106C->get_car_door_data`, in the specs as
  `doors` / `door_px`). `rx` is the car side in pixels from the centre, **wrapped by a cell** (`Car::GetDoorWorldPosition`:
  `|rx| >= 64` → `rx ±= 64`), so `rx = 64` is a door in the **rear wall** (vans, box truck, medicar, SWAT van),
  and `rx = 84` is the side of the bus (40-pixel sprite). `ry` is the position along the car (plus = front);
* **door animation in the sprite** — `Car_Door::AnimateOpening` = bits `kDoorFirstDeltaIdx_61A808 = {7, 24, 11, 28}`
  (4 frames per door), `DamageAreaFlags::ApplyDamageDeltas` applies `sprite_delta::ApplyToPixels` (or
  `ApplyMirroredToPixels` for doors 1 and 3 — the same graphic mirrored). Dump: `atlas_car_open.*`
  (`open_<model>_d<door>_f<frame>`), written by `REG2_3D_DUMPATLAS`;
* **measurement** — `python3 tools/cars/spritescan.py doors --dump <folder atlasu> --out assets/specs/cars/doors.json`: pixels changed
  inside the silhouette = the door opening (row range → `z0`/`z1` in cells), changed outside the silhouette = the leaf,
  so the end of the opening nearest the leaf is the **hinge** (`hinge_z`). `cars.py --dump-spec` puts this into the spec as
  `door_art` (already written into the committed specs; `cars.py --refresh-doors assets/specs/cars` patches just that
  block from an updated `doors.json`, turn 814).

Model: `door_spans()` in `tools/models/blender/build_car.py` takes `z0/z1/hinge_z` from the measurement (without a measurement — the old estimate from
`door_px`); `REAR_DOORS` (doors in the rear wall) get two leaves via `add_rear_doors()`.

**The full fleet diagnostic (turn 807) — `docs-3d/DOORS-2D.md`.** `tools/cars/door_report.py` writes the complete
report from `assets/specs/cars/doors.json` (regenerated with the fixed dump): 83 cars, 172 doors in the game table
(15/47/6/15 cars with 0/2/3/4 doors; 83 right, 84 left, 5 rear face), **170 doors with the four opening frames**
(680 frame pictures) and 2 without art (42 A-Type doors 2/3 — its delta table ends at slot 10). Each door record
carries `kind` (`swing` 138, `lift` 10, `slide` 15, `rear-swing` 4, `ramp` 1, `hatch` 2, `none` 2), `hinge_end`
(front 136 / rear 2 — the Karma Bus's rear pair), `hinge_col`, `delta_bits`/`delta_slot`/`mirrored`, `open_frac` per
frame, `leaf_deg` per frame (0 = along the car, 90 = straight out; swing sweeps 0..14° → 11..90°, median 80°),
`slide_px` (a sliding panel's travel along the car) and `frames_detail` (changed/inside/outside counts, boxes and
centroid per frame); the file's top level also holds `inventory` (the per-car delta slots from
`atlas_car_deltas.json`). The report gives the game's own timing (`Car_10.cpp`: frame 1 on tick 5, frames 2/3/4 on
ticks 8/11/14, closed 6 ticks after `Close()`, stay-open timer 50 ticks) and the anomalies (car 6's door art on a
0-door car, bits 11..14 carrying pop-up headlights / `SetCarGraphic` graphics on 2-door cars, the shared sprites
13/20/61). `z0`/`z1`/`hinge_z` keep the turn-145 formula: 159 previously measured doors compare byte-identical.

**How the door swings in 3D (turn 448).** `ReadCarDoors` in `port/3D/frame3d.cpp` reads the game's own
`Car_Door::mState`/`mAnimationFrame` and turns it into the open fraction the model shader uses (`uDoorAngle =
fraction · side · 1.30 rad`, hinge from the mesh bounds). Two smoothings: while opening, `Car_Door::mFrameDelay`
runs 2, 1, 0 between frame steps (the frame is held for three ticks), so the fraction inside the frame is
`(frame − 1 + (2 − delay)/3) / 4` — twelfths of the arc instead of quarters; and every car's fraction is eased
toward that target over the rendered frames (`1 − exp(−dt/0.06 s)`, one slot per `Car*`, recycled oldest-first like
the slope tilt's; the 3D view and the top-down shadow pass both read the doors in one frame, so only the first eases).
`close_requested_5`/`about_to_close_4` count as open (the panel used to snap shut two ticks before the game's own
closing animation started). A train's panels stay shut (`Car::IsTrainModel`): its doors slide in the sprite, and the
model only has long pieces of the side wall to swing out.

**Door glass must be the door's own (turn 448, `audit_car_models.py --doors`).** The renderer swings a door's paint
panel and its glass about one hinge read from their bounds, so: (a) a cab-box door's glass pane is clamped to its
own door's z span (the U-Jerk's pane reached 6 mm past the panel's front edge and 9 mm past the rear, moving the
hinge ahead of the panel); (b) a one-box side pane that runs across a doorway is cut at the door's edges and the
piece over the door becomes `car_glass_door_<n>` (the APC's slit window hung over its door and stayed behind when
it opened); (c) `door_interior` takes `width_at(z, y)` — the loft's own wall at that height — so its walls lean in
with the rounded flank instead of standing at the plan width near the sill (the Train's door interior cut its own
door paint, car_059 72 → 0). The audit prints, per car, any door whose glass overhangs its panel, any door whose
window is body glass over the doorway, and any door glass starting below the panel's top edge (the Schmidt's
teardrop canopy is the one designed overlap: its glass is a layer on the dome over the door's paint).

**Handles = doors (turn 198).** The spec carries `seats` (`passengers` from the game table + driver), and `add_door_handles`
with `seats <= 3` places **one latch per side** — the game table splits one door of a two-seater car into two entries
and a handle hung on each of them. The only such case is Schmidt (`doors 4`, `seats 2`): it had 4 handles
(z = −0.092 and +0.142 per side), it has 2 (z = −0.056). The hinge goes into the file as
`extras.hinge = "rear"` on the door materials → `models3d.cpp` reads `Material::mHinge`, and `models3d_draw.cpp` takes
`mMax[2]` instead of `mMin[2]` and groups the panel with glass by the sign of the hinge x (the two leaves of the rear doors open
separately, outwards).

### Doors in 3D: the measured doorway and the door's own motion (turn 814)

The 2D diagnostic (`docs-3d/DOORS-2D.md`, turn 807) measured every door of the fleet: the doorway's rows (`z0`/`z1`),
the hinge end, the final leaf angle and the motion kind. Since turn 814 that measurement is what the models are built
from and what the renderer plays:

* **spec** — `python3 tools/cars/cars.py --refresh-doors assets/specs/cars` patches every `car_spec_NNN.json`'s
  `door_art` from `assets/specs/cars/doors.json` (`DOOR_ART_FIELDS` / `door_art_records()` in `tools/cars/cars.py`:
  `door`, `side`, `rx`, `ry`, `kind`, `hinge_end`, `lift`, the rows/cols of the art, `length_px`, `z0`/`z1`/`hinge_z`,
  `slide_px`, `slide_cells`, `open_frac`, `leaf_deg`) — no rebuild of the atlases needed. 68 specs take it.
* **doorway** — `door_spans()` (`tools/models/blender/build_car.py`) now uses the measured span for **lift** doors too
  (they used to take the table spacing) and **skips** a door whose `kind` is `none` (the A-Type 42 doors 2/3: the
  sprite has no frames for them, the model had two phantom slivers); the span carries `kind`, `swing_deg`
  (`_measured_swing_deg`: the last non-null `leaf_deg`) and `slide_cells`; a rear door is `hinge_rear` when its
  `hinge_end` says so (the Karma Bus's rear pair), a `ramp` rear door is one full-width leaf
  (`rear_door_material`: `car_paint_door_<n>L` only).
* **material extras** (read by `models3d.cpp`, one per door material; set in the loop at the end of
  `build_car.py`): `hinge = "rear"` (`Material::mHinge`), `swing = "up"` (lift, `mLift`), **`motion = "slide"` +
  `slide = <cells>`** (a sliding panel: the bus 11, the trains 59/60, the vans 67/68, the APC 3's side doors —
  `+` towards the rear of the car), **`motion = "ramp"`** (the APC 3's rear plate: folds down about its bottom
  edge), **`angle = <degrees>`** (the swing door's own final angle from the sprite's last frame, `Material::mSwing`);
  without `angle` the renderer's 1.30 rad stands.
* **renderer** — `GpuMesh` carries `mSlide`/`mSlideCells`/`mRamp`/`mSwing`; the door branch of the model shader sets
  `uDoorAngle = open` and `uDoorSlide = <cells>` for a slide (hinge 0, lift 0), `uDoorAngle = open·π/2`,
  `uDoorLift = 2` and the hinge at the panel's bottom/rear edge for a ramp, and `uDoorAngle = open·side·swing` with
  `swing = mSwing` (else 1.30) for a swing/lift. `port/3D/shader/models.vert.glsl` has the new `uDoorSlide` branch
  (`local.z += uDoorSlide·uDoorAngle`, plus 10 mm outwards) and the ramp branch (`uDoorLift > 1.5`); the Vulkan
  capture is `mf.mRows[11].w` (`port/3D/vulkan3d/model_frame.glsl`). Slide and ramp panels are left out of the
  shared-hinge grouping pass.
* **train doors now open** — `ReadCarDoors` (`port/3D/frame3d.cpp`) no longer forces `nullptr` for `IsTrainModel`:
  the train's panels are slide panels and travel along the flank instead of swinging into the platform.
* `tools/models/modelsheet.py` applies the same three motions in its `--doors` sheets.

### The shading of the model files: what the game draws vs. what the sheets showed (turn 823)

* The glTF files carry smooth normals computed from the welded mesh (turn 815: `weld_body()` + `set_sharp_from_angle(40°)`
  — a hard edge only where the surface creases by more than 40°: box corners stay crisp, the loft's arcs and the
  strips along the body shade as one surface). The per-face `smooth` flag that `quad()`/`box()` set to False does not
  reach the file: a build with every face marked smooth writes a **byte-identical** GLB (verified on the Meteor 047,
  same md5), so the sharp-by-angle attribute is the only shading control. `models3d.cpp` reads the file's `NORMAL`
  attribute (line ~756) — the game has always drawn these normals.
* **`tools/models/modelsheet.py` now shades its views with the file's own normals** (`render_view(...,
  vertex_normals=model["normals"])`, both the plain `views_<model>.png` and the sprite-painted `views_<model>_tex.png`).
  Before it drew per-triangle flat normals, so every smooth surface — the loft, the welded strips, the glass panes —
  read as a patchwork of flat plates: the "blocks" visible in the sheets were the tool's shading, not the geometry
  (the doors sheet `views_<model>_doors.png` stays flat: the stitched normals of the turned panels are not kept).

### Models inside their sprite (turn 818) and the arched windscreen

* **`fit_sprite_bounds(keep_x=0.95, keep_z=0.92)` in `tools/models/blender/build_car.py`** (before `bake_plan_uv`,
  so the plan uv follows it): the plan uv maps the sprite's solid art box onto the footprint `width` × `length`
  (car_info w/h in cells, `uPlanSize`), and the body's rows ARE the art's rows — but the parts hung on the body
  reached past the art's first/last rows (bumpers, lamps, exhausts, the trains' coupling horns): 82 of 83 models
  were 0.01–0.19 cells too long, 74 wider than the sprite. The finished mesh is centred on the footprint and each
  axis that overshoots is compressed only in its outer band (across: the outermost 5 % of the half width; along:
  the last 8 % of each end, where the bumpers stand), so the body the art measured keeps its rows. Result: **0/83
  models with a vertex outside the footprint** (it was 82/83 before); the build log prints `fit <kx> <ky>`.
* **Arched cabin front** (`windscreen_arc` in `build_threebox`): the sprite draws the screen bowed — `windscreen_bow`
  and a band that narrows to the cowl (`half_front` < `half_rear`, which `glass_band_params` drops as an "inverted
  trapezoid") — so the windscreen stations now take a plan factor that runs on an elliptical arc from the cowl tip
  (the band's own first-row width, 0.34–0.53 of the band on the 39 measured screens) out to the roof, over 9
  stations instead of 7 (the narrower rings twisted, the loft's diagonal stood through the pane: `car_glass/car_paint`
  on the Meteors). The windscreen pane follows the same arc (`ws_taper`, clamped to 0.97 of the lid edge). Trains
  keep the flat screen. Top view of the Meteor 047: the V-shaped wedge is now the sprite's arch.

### The body welded and smoothed (turn 815)

`V()` in `tools/models/blender/build_car.py` gives every piece its own vertices, so pieces of the same material that
meet at the same point (the loft's rings, the wings and the hull, the bonnet and the nose band) stood on two vertices
and shaded as two surfaces — a hard step along every seam (car 47: 2 163 paint vertices for 1 387 positions, 1 108
positions carrying more than one normal). `weld_body()` (before `check_mesh()`) welds vertices at the same position
in the same material (a vertex shared by two materials stays: the glTF export splits primitives by material anyway)
and `me.set_sharp_from_angle(40°)` makes an edge between two smooth faces hard only where the surface really creases
(a shoulder step, an arch lip); panels built flat (`quad`/`box`) keep their own flat faces. Car 47: 6 084 → 4 798
vertices, 1 108 → 785 hard-seam positions; fleet 450 476 → 404 362 vertices (−10.2 %). The audit counts are
unchanged (carcheck 83/0, `--doors` clean, overhangs 0, `--intersect` 0, `--overlaps` 339, `--doubles` 0).

### The sprite edge as the car side ("rim", turn 121)

The car sprite is not a flat plan: the artist drew the body seen almost from above, so **the last few
pixels at the silhouette edge are the visible side of the car** — shoulder shadow, door cut, bumper at the ends. Until this turn
the model's side took its sample from the middle of the plan (from centre to edge), i.e. smeared the roof and bonnet onto the side.

- `tools/cars/spritescan.py` (`rim`) — measurement: for each artwork row the **edge band depth** from the left and right:
  the row's base brightness is the 85th percentile (the roof is the brightest), we walk from the silhouette inwards while the pixel is
  darker than 0.8·base (limit 45 % of half-width, a completely dark row → 15 %), minimum 1 px.
  `rim(parts)` → `{depth_px, half_px, ratio, rows}`; `side_strip(parts, side=)` rolls the band into an image
  `16 × height` (column 0 = outermost pixel, 15 = boundary with the roof); `strip_image()` draws both
  sides next to each other. CLI (`--atlases --cars --out [--only]`) writes `rim_NNN.png` + `rim.json`.
  Measured: `ratio` 0.15–0.57 (B-Type 50: 13 px of 33 = 0.39; van 68: 16/40 = 0.40; bus 11: 14/40 = 0.35;
  truck cab 63: 6/40 = 0.15 — there the silhouette is narrow and the band thin).
- **renderer** (`port/3D/models3d_draw.cpp`) builds the same bands **when loading the sprite** (no artwork
  pixels are stored in the model): `BuildRimStrip` (left + right band, one row per artwork row) and
  `BuildEndStrip` (rear band + front band, one column per artwork column) go to the `mRimId`/`mEndId` textures
  (`GL_RGBA8`, `LINEAR`, `CLAMP_TO_EDGE`), built in `SpriteTexture()`.
- **band size is computed per sprite** (turn 123): `BandSize()` takes the **median** of the measured depths
  (rows for the side, columns for the ends), clamped to 2–24 px, and `ClampDepth()` limits a single row to
  2× the local median (before averaging — `SmoothDepth`, window 5). Only pixels whose measurement is certain are
  stretched. The end band has a **separate** row count for the rear and the front (`mEndRear`/`mEndFront`). Examples:
  B-Type 50 — side 13 px, rear 4, front 2; van 68 — 15 / 4 / 6; tractor 63 — 6 / 21 / 24; bus 11 — 13 / 4 / 4.
- **shader** (`kFS`): `PlanRimUv(p, n)` picks the third component: 0 = roof/bonnet → the existing `uSheet`
  (`q.y > 0.7`), 1 = flank → `uRimTex`, 2 = front/rear → `uEndTex`. The coordinate along the height is
  `t = y / uPlanSize.z`: `t = 0` (sill) → column 0 (outer pixel), `t = 1` (roof) → the last column of the band.
  The band widths go as `uRimBand = (rimColumns, endRear, endFront)`, so the shader does not assume a constant 16:
  `u = (side*band + t*(band-1) + 0.5) / (2*band)`, and for the end `v = (base + t*(bandEnd-1) + 0.5)/(rear+front)`.
  Sharpening (unsharp mask) only for `rimUv.z < 0.5`, because the band is narrow and resampled.
- **smoothing**: the band depth is averaged over 5 rows (`_smooth_depths` in `spritescan.py`, `SmoothDepth`
  in `BuildRimStrip`/`BuildEndStrip`) — the threshold per row jitters by a pixel or two (seam, highlight, artwork dither) and
  every depth jump is a visible step on the model's side.

### Car texture: 4× Lanczos-3 + anisotropy, without blocks and without blur (turn 162)

The game gives the car sprite in its own resolution (56×64 px per car), and in TPP the on-screen magnification is 3–5×.
Native upload with `GL_NEAREST` (turn 134) gave hard blocks several pixels in size; the earlier Catmull-Rom 4×
+ `GL_LINEAR` + unsharp gave blur and halo. Now `SpriteTexture()` (`port/3D/models3d_draw.cpp`):

- **`UpscaleLanczos()`** scales the sprite (and the `BuildRimStrip`/`BuildEndStrip` bands, also 4×) **4× with a
  Lanczos-3 filter**, on **premultiplied** colour (silhouette edge without a dark fringe), and then does a light
  **unsharp 0.40** on the 4× texels (radius 1 texel = 1/4 artwork pixel — contrast returns, no halo).
  Since turn 171 the Lanczos weights are precomputed per phase (`LanczosTable`, total scale = `scale` patterns) and the
  source row is unpacked once into premultiplied floats — no `sin()` in the loop and no double channel conversion
  (benchmark 124×128: 4× ~8 ms instead of ~27 ms, 8× ~29 ms instead of ~107 ms).
  The source is exclusively the pixels of the original game sprite (no artwork in `.glb`, no upscaled file);
  `mRect`/`mTexel` stay in original artwork units, so `uPlanTexel` and the band measurement work unchanged
  (the shader took `1/textureSize()` for panel smoothing — now `uPlanTexel`, because the texture is 4× larger).
- **filtering**: `MAG_FILTER = GL_LINEAR` (a 4× texel is no longer a block), `MIN_FILTER =
  GL_LINEAR_MIPMAP_LINEAR`, and with `GL_EXT_texture_filter_anisotropic` **8× anisotropy** (up to 16, if the card
  offers more) — the side and bonnet of the car seen at an angle keep their sharpness like the roof.
- `REG2_3D_SPRITEUPSCALE=1` returns to native upload with `GL_NEAREST` (A/B); default is 4. `textureSize` in
  `kSceneFS` panel smoothing is no longer used; `GL_LINEAR` + anisotropy are the only GL state changes.

**The whole texturing path in one file (turn 301):** [car-texturing-fragment.md](./car-texturing-fragment.md) — the
shader (`PlanUv`/`PlanRimUv` + the `main()` sampling/lacquer/glass block), the per-sprite texture builders, the draw
uniforms and the `frame3d.cpp` calls, verbatim with line ranges, plus the list of known weak points (arch lips sampling
the sprite's wheel pixels, striped nose/tail caps from `uEndTex`, the lacquer flattening top surfaces, glass as a tint
only).

### Car geometry: fewer triangles for the same outline (turn 162)

`tools/models/blender/build_car.py`: the default `arc` of the `rounded_section` 6→**3** (roof/shoulders: 6→3 segments
per 90°), `dome_section` (beetle) 8→**5**, `wheel` `sides` 10→**8**, the liner wheel (`with_liner`) 12→**8** sides
and **`hub=False`** (the hub is hidden anyway), tubes 10/12→8, thin exhausts 8→6, `PROFILE_TOLERANCE` 0.004→**0.0055**
cell (0.75 px of the sprite ±). Effect on all 83 cars: **168 260 → 116 288 triangles (−31 %)**; `modelsheet`
`--check` on the sample 0/8/50: `plan_iou` identical to the thousandth (0.976 / 0.958 / 0.955), `open` 300/316/300 →
164/172/164, the maths unchanged. Models in `assets/models/cars/car_*.glb` rebuilt from the same specs
(`blender -b --factory-startup --python tools/models/blender/build_car.py -- <spec> <out.glb>`).

### Body details: computed from their own section, not "pasted on" (turn 169)

`tools/models/blender/build_car.py`: each builder ends with `add_*` from a common section, and positions are computed from **the same cross-section that the loft built** (`rounded_half_at` / `dome_half_at` + `section_half_at`, exactly the same
arguments `half_width / y_bottom / y_top / top_scale`), so nothing sticks out from the side or drops into it.

| detail | where / how computed | cost |
| --- | --- | --- |
| sill strip (`add_rocker_strip`) | bottom trim of the side between the wheel arches, 3 segments per side, 0.003 above the surface | 12 tri |
| wheel-arch lip (`add_arch_lips`) | thin ring around the hole cut by the loft, the same centre `(az, ay)` and radius `arch_radius`, 5 segments of the upper arch | 40 tri |
| handles (`add_door_handles`) | one per leaf from the `DOORS` table, at the end of the leaf, length `clamp(0.36·door width, 0.036..0.072)`, on the door panel (`+0.013` for `flank_panel` leaves, 0 for those cut from the loft) | 12–48 tri |
| mirrors (`add_mirrors` + `mirror_base`) | a small head 0.008 × 0.010..0.018 × 0.013..0.022 on the A-post, `max(flank, half+0.010)` when the window leaf reaches that z; protrusion ≤ 0.019 cell from the side | 24 tri |
| side markers (`add_side_markers`) | amber front / red rear, 0.085·length from the end, 0.006 thick, at lamp height | 48 tri |
| plate (`add_plate`) | 0.24·width (max 0.11) × 0.018..0.030, 0.008 thick, 0.009 before the end (on the bumper) | 12 tri |
| grille (`add_front_grille`) | dark plate + chrome strip on the nose, width `min(0.34·width, 1.3·half-nose)`, 0.012 thick | 24 tri |
| exhaust (`add_exhaust`) | a short 6-sided pipe 0.008..0.010 in radius on the right side of the rear, under the bumper (`base + r + 0.006`); skipped on the hypercar (it has two exhausts), the tractor (chimneys), the tank/trailer/train | 24 tri |

A car with the full set gets ~200 tri (median +100, max +232); all 83 cars: **116 312 → 126 296 tri
(+8.6 %)**, still 24 % less than 168 260 before the turn 162 optimisation; degenerates 0, flipped winding 4 and open
surfaces unchanged (the same as before the turn). Outer width grows by at most **0.033 cell** (Box Truck mirror), median 0.003. `modelsheet.py --models assets/models --out … --no-sheets` (reads subdirectories recursively) reports these numbers for
all models; `--size 512` shows the details in the views.

### Car sprite orientation: the front is at the bottom of the artwork (turn 122)

**The bug that explained it:** the game draws the sprite quad with uv (0, 0) in the left-rear corner of the car
(`Draw::DrawFigure`: vertex 0 is `(-half_w, -half_h)` with `u = v = 0`), so **the first row of the artwork is the rear
of the car and the last is the front**. The light pixels from the game delta confirm this: the headlamp (`PortLights::LampPixel`,
delta 6) sits in the lower rows (for B-Type 50: `py = +28` of the game's 64 rows), and in the table `front_window` is
positive toward the front. The whole tool chain assumed "row 0 = front" — so the geometry (cabin, rake, `nose`/`tail`,
fins) and the plan texture were **rotated by 180° together**, i.e. the car drove "backwards".

What changed:

- `spritescan.SpriteParts` reverses the artwork rows once, on load (`rgb[::-1]`, `mask[::-1]`) — from that point
  everywhere (sections, windows, lamps, `row0/row1` in the spec, `build_car`) `row 0` is the front and nothing more had to be touched in the tools or the builder;
- renderer: `PlanUv` and `PlanRimUv` compute `along = 0.5 - p.z / uPlanSize.y` (it was `+ 0.5`), the fallback for rakes
  swaps sides (`q.z <= 0` → the lower artwork rows), and `PlanRimUv` takes for the front the **second** half of the end band
  (`facing = q.z <= 0 ? 1 : 0`, because `BuildEndStrip` has in the first half the band under the first artwork row
  = the rear). The u axis (left/right) stays: u grows with model x on both sides the same way;
- measurements after the change: 83 cars, **silhouette IoU min 0.881 / average 0.934** (was 0.814 / 0.931), B-Type: `nose` 32 %
  (long bonnet), `windscreen` 4.7 %, `roof` 52 %, `rear_window` 3.1 %, `tail` 7.8 % — i.e. the layout from the real artwork.

**How to check:** `REG2_3D_TESTCAR=50 REG2_3D_TESTSKIN=44 REG2_3D_TESTANGLE=2.4 REG2_3D_PITCH=-0.40` — the model has the
bonnet with the grille at the front (artwork: a bright "V" at the bottom), the cabin behind it and a short rear; previously the bonnet was at the back, and at the
front sat the rear with the "V" as a "boot".
- `REG2_3D_NORIM=1` disables the bands (A/B against the old plan sampling). `REG2_3D_TESTCAR=<car number>` keeps the car model with that number in front of
  the camera (`TESTMODEL` is the index in the model vector = `readdir` order, not the car number).
- Analysis: `tools/cars/sprite_study.py` computes the `rim px/share` column per type (median `depth_px` and `ratio`), writes
  `rim` into `sections_prior.json` and with `--render` draws `rims_<typ>.png` (artwork + unrolled band); `cars.py
  --dump-spec` saves `rim: {depth_px, half_px, ratio}` in `car_spec_NNN.json`.

### Car anatomy: internal specification (`docs-3d/CARS-3D.md`, turn 136)

Where in the sprite of each of the 83 cars lies the bonnet, windscreen, roof, rear window and boot — in one document
generated from the measurement (`tools/cars/sprite_study.py anatomy`), not scattered across the code:

```sh
python3 tools/cars/sprite_study.py anatomy --atlases "$GTA2_DIR/addons/atlases" --cars assets/specs/cars/cars.json \
    --out assets/specs/cars/car_anatomy.json --doc docs-3d/CARS-3D.md
```

Two sources are combined in `spritescan._reconcile_cabin`: the **game table** (`front_window`/`rear_window` — offsets
of the side windows, where the game smashes the glass) sets the end of the cabin, the **artwork** refines the windows if its band
lies at that end (tolerance 3 % of length). Why this was needed: the artwork was wrong where something is drawn on the roof — the taxi (the sign splits the roof in half: the model got a roof only in the rear half, and a "half roof" on
the horizontal bonnet), the Taxi Xpress (chequerboard), buses and vans (the whole body is one bright box). A band matched in from
the table is marked (`synthetic` in the JSON, `glass.windscreen_measured`/`rear_window_measured` in the spec), so
a van does not get a rear window because of it.

### Sprite analysis, rebuilt (`tools/cars/spriteanalysis.py`, turn 377)

The first scan (`spritescan.SpriteParts`) measures the **body** on row profiles — outline, sections, rim band, cabin rows
— and that part is what the builder lofts through. The **small parts** read off the old pixel roles were distorted:
k-means clusters in plain RGB against the whole sprite's median luminance made a white lamp on a cream-roofed truck
"paint" (the U-Jerk's `lamp_front` was empty) and fused a whole bright nose into one 56-px wide "lamp" bar (the
Pickup), while a bonnet gloss or a crease highlight was named a lamp as readily as a real one.

The rebuilt analysis is `tools/cars/spriteanalysis.py`:

* **Palette model** (`Palette`) — the paint's own colour (`paint_base`, chroma/saturation/luminance) plus one mask per
  material, all relative to that paint: `paint` (chromaticity matches, keeps 60 % of the paint's saturation, brightness
  0.42–2.05×), `glass` (neutral and darker than the paint, or cool-tinted), `chrome` (neutral, brighter than the paint),
  `warm` (saturated yellow/amber/red that is not the paint), `dark` (tyres, shut lines, shadows) and `trim` (neutral
  mid-tone). `contrast` is luminance minus the darkest pixel in a 9×9 window: a lamp lit on darker paint scores
  0.25–0.6, a lit roof panel ~0.
* **Lamps are connected components** (`find_lamps`) of the lit white/warm elements in the two end zones (17 % of the
  length from each end): split at the column valleys when two lamps were painted touching (`split_columns`), filtered
  by size (0.08 %–3 % of the body), shape (not wider than 42 % of the body, not taller than 16 % of the length, not a
  thin highlight line), classified `round`/`rect`/`bar` and `white`/`amber`/`red`; up to two per side and four per end.
  `SpriteParts.lamp_mask` holds exactly the kept pixels.
* `carparts.analyse` now builds the pixel labels on `parts.palette` (glass/chrome/warm/dark/trim, the details' local
  contrast) and labels the lamps and the bumper/grille finish from the rebuilt masks, keeping its output schema
  (`parts.lamps[].kind`, `.shape`, `.fill`, `.profile`, …).
* `build_car.py` (`measured_side_lamps`) builds one contour per physical lamp (the mirror twin is put back by
  `add_contour_part_sym`) up to two per side — the U-Jerk gets its four headlamps (2 round outer + 2 smaller inner) and
  the Pickup its two amber lamps; `add_flank_details` skips a measured badge that falls inside a wheel arch, and the
  cab-and-box lamps rest on the body's own top (`body_top_at`) instead of a fixed level in front of the nose.
* **The cab-and-box front follows the measured windscreen** (`build_cabbox`): `hood_end`/`screen_end` come from
  `glass.windscreen` rows (reversed art, row 0 = front) as a fraction of the length, the generic 40 %/15 % of the cab
  footprint only when the sprite has no measured screen (tow truck). The U-Jerk (cab-over: 10-row nose, 5-row screen,
  32-row roof) and the Pickup (32-row bonnet, 3-row screen) now read like their sprites.

Regenerated with the rebuilt analysis: all 83 specs and models. Lamp blobs 208 → 216, blobs wider than 42 % of the body
47 → 3 (and those three are dropped by the builder's `LAMP_MAX_WIDTH`), detail candidates 624 → 568 (flat lit panels no
longer ornamented). `carcheck --all` 83 cars 0 flagged, `audit_car_models.py` 8/83 overhangs (unchanged trailers/trains),
`cars.py` no longer measures a plan IoU (its simple mesh is gone, turn 419); the models' silhouette IoU is
measured by `tools/models/modelsheet.py`.

Car glass (turn 418): the pane is near-black (`models.frag.glsl`, the glass block mixes the tint/art colour
toward `(0.015, 0.018, 0.024)`) and its shine is a reflection added after `Shade`: the mirrored view direction picks
the sky or the street, Fresnel `0.04 + 0.96·(1-ndv)^5`, weight `0.16 + 0.84·fres`, with the sun's glint
(`pow(dot(grefl, uSunDir), 64)·uModern·1.8`). The wheel radius (`car_wheel_radius`) applies `radius_scale` before the
sprite trim and trusts the sprite's `wheels[].ry` up to 1.55 of `0.066·length` on the cab-over bodies
(`HEAVY_WHEEL_KINDS = truck, tow, pickup`); other bodies keep the turn-308 ±15 %, because a train's, a trailer's and
a limousine's blob is a shadow under the body (40-80 % of the height), not a wheel.

### Geometry audit of the car models (`tools/audit/audit_car_models.py`)

`--symmetry` (turn 424) measures left/right symmetry: every vertex of the mirror-symmetric materials needs a twin
at (-x, y, z) within 6 mm; a vertex without one is counted per material (doors, the roof beacon, the turret and the
exhausts are excluded — the game's door table and the art's open-door frames are not symmetric, those fittings are
one-per-car). The builder keeps the geometry symmetric by construction: measured contour outlines (`add_contour_part_sym`
→ `symmetrize_profile` / `mirror_profile`), the split-screen posts (x = 0) and the fallback lamp pairs (`lamp_pair`:
a two-lamp list at the mean distance, a single lamp mirrored).


`python3 tools/audit/audit_car_models.py` reports parts reaching outside the painted shell (`--min` for another end
margin, `--slivers` needle triangles, `--seams` open/overlapped edges per material). `--intersect [--only car_NNN]`
(turn 391) counts triangle pairs of different materials that cut through each other (uniform grid broad phase,
Moller segment-vs-triangle with a barycentric inside test; touching edges/vertices and coplanar faces are not
counted; a shared vertex or an edge ending on the other triangle's plane within 1e-5 is a contact, not a
crossing) and prints the per-car totals and the fleet-wide material-pair totals. Side windows (turn 391,
`add_side_glass_panel`) are a plain pane in the window band: a frame margin at both ends, columns at the stations,
rows on the wall's own section vertices. The flank every attachment is placed on is the loft's own surface
(turn 402): `loft()` returns its `used` rings and `loft_surface_half(used, sections, z, y)` reads the bilinear patch,
so strips, lips, badges, the floor pan, door seams, handles and the wheel seat follow the mesh instead of an
approximation of it. Attachments that span a length follow the same rule (turn 431): the door interior
(`door_interior`) is a tapered shell with stations every ~8 cm and its walls at `half_at(z)` (the one-box passes the
body's `half_width_at(z)·TUB_NARROW·rear_taper(z)`, the cab-box its `cab_half_at`), the rocker strip takes the loft's
own stations as its columns (`add_rocker_strip(..., zs=...)`) and skips a row by its *lower* edge, and the three-box
door mirror hangs at the roof front (`mirror_z = min(cabin_rear, roof_front)`, the A-pillar base) where the cabin
wall is at full height — at `cabin_front + 6 %` of the cabin the windscreen wedge is only millimetres tall and the
plaque's top row crossed the paint. Surfaces the mesh only approximates by a chord are read off the mesh itself
(turn 432): `lid_patch` (hypercar lamps) lays its rows on `tub_mesh_lid_y(x, z)` (the crowned lid is one straight
chord from the centre column to `top_w`, `tub_lid_y`'s x² curve sat above it) and keeps its skirts above the lid
instead of 10 mm below; `add_glass_panel` takes a callable `out_hint` and the teardrop canopy passes the radial
`(x, y − belt, 0)` (the single upward hint flipped the normal on the dome's flank and offset the glass inward); the
teardrop's mirror plaque stands on the canopy glass (`ground = 0.0026`); the beetle's screens lay off the dome's lid
edge (`pts[-2][0]`) like every other car — `wide=True` wrapped their edge down to the dome's widest point and the
chord between the rounded-corner rows went inside the dome. The Schmidt's measured roof ornaments are skipped on the
glass canopies (`MEASURED_SHAPES`), its hood ornaments too (they are the same headlamp blobs as `front_lamp`), and
its twin exhausts leave from behind the diffuser and run under the tail cone's floor. A part's own grid follows the
body's real rings (turn 433): `add_flank_plate` takes `zs` / `ys_extra` columns and rows (the beetle tail lamp is a
plaque on the egg dome's flank with the loft's own ring stations and polyline heights, `proud=0.010`,
`ground=0.0035` over the twisted cells); the beetle headlamp is a `poly_tube` chained through the fender's seven
stations, lifted by `r·√(1+slope²)` plus 1.2 mm (a tube lifted by its radius *vertically* sits `r(1/cos θ − 1)`
inside a fender that slopes 0.53 to the nose); door seams stand 3 mm proud (`add_door_seams` offset 0.0008 → 0.0030)
because a 0.8 mm strip is crossed by the loft's twisted-cell bulge; the one-box end panes sit 0.5 mm in front of the
zero-rake end caps and the train couplers start on the end planes; the Fire Truck ladder spans 8–72 % of the deck
(short of the amber deck lamps), its water cannon nozzle leaves the base tube's outer wall and stops at 16 % of the
length, and its beacon lens starts 1 mm above the housing. Glass panes are laid on the loft's real rings — the
arch-circle stations `loft()` inserts are part of the body's polyline (turn 436: the one-box, beetle and cab-box
panes take `box_used` / `dome_rings` / `cab_used`, not the plain station list); the one-box split-screen post
follows the loft's screen surface at the pane's shares plus the loft's stations (the analytic `body_top` smoothstep
runs under the mesh's chords); the van tail's seam starts 3 mm above the bumper bar and the rear window clears the
belt bar, the handles and the seam (`add_plate` `standoff` keeps the LAMP plate in front of the seam); the mud flap
takes the flank's widest point over its own height range and length. A flank plaque (`add_flank_plate`) draws every row
of its grid and refines the grid adaptively where the flank bends between columns or rows; the three-box interior box
is cut at the first loft ring outside each wheel arch (a clamped arch ring slants its neighbour's faces down to the
sill); a fallback rear lamp pair that would hit the number plate or its own twin becomes the corner pair, and a
fallback front dome is kept `grille_half + w/2 + 4 mm` off the centre line (the generic grille slab's half width)
(turn 440). A three-box measured boot detail or tail lamp rests on the higher of the tub lid and the cabin shell
behind the measured rear window (`deck_surface` built from `cabin_wall_y`, +2.6 mm under the rear glass pane, +1.5 mm
on the bare wall), and a trunk ornament starting under a rear-wedge pane (`deck_glass_edge`) is skipped as the art's
band on the glass; the beetle running boards are a flank strip on the dome's own mesh polyline (turn 441). A three-box trim strip (`flank_strip`) splits a
station interval while its chord is more than 0.25 mm off the mesh's cross-section at the middle, because
`loft_quad`'s diagonal stands outside the bilinear patch in a twisted cell (turn 439); a fastback's `deck_surface`
is its tail shell (`cabin_wall_y(z, 0)` behind `rear_window_base`) for the measured boot ornament and tail lamps,
and its chrome bumper guards leave a gap in the rubber strip (`extra_gaps`) and keep only the Zaton grille (the
generic slab is `not fastback`, its bars 1.5 mm in front of the chrome slab); the generic nose slab is narrowed to
sit between the chrome overriders (`bumper_guard_at`, using the `bumper_geometry` half); door handles are capped
under the flank's wall top (`add_door_handles(wall_top=…)`); the three-box fins start behind the last side door;
`add_flank_plate`'s default ground clearance is 1.2 mm (its adaptive tolerance is 0.25 mm); `door_interior`'s end
walls sit 2 mm inside the door span; the pickup bed ribs stand 1 mm off the floor and `build_cabbox` returns
`max(cab_top, cargo_top)` as the roof measured ornaments rest on; the Fire Truck ladder starts at 17 % of the deck
(behind the beacon) and the `lamp_px` fallback front domes span 0.86 of the nose and step aside from the generic
grille slab (turn 442); a measured hood ornament whose profile
box overlaps a measured front lamp is skipped (it is the headlamp band) and a mirror-pair ornament record is built
once (`add_measured_details`). Trailer end discs stand 0.5 mm in front of the
tank's end caps, the hitch box stands in front of the end plane and a tanker's front legs stop on the barrel's own
lower surface (`tank_bottom_at`, from its stations/radii); cab-box measured lamps rest on the cab loft's
centre-line top at z (`body_top_at` via `wall_polyline(cab_used, ...)`), not the analytic `cab_top_at` smoothstep
(turn 438). The section's `crown` drops the lid as x squared and fades the drop in over the wall above
`y_mid`, so the section stays monotonic in y — `wall_polyline`, which every glass panel reads its rows and columns
off, is only exact on a monotonic section (turn 404). A split screen is **two glass panes either side of the
painted pillar** (turn 533): `add_screen_glass_panel(split=<half width>)` builds the grid as two panes over
`split..allow` and its mirror (the gap is the cabin's own painted wall, each pane with its own rounded corners);
`split_pillar_half(glass, key, lo, hi, frac)` reads the half width from the sprite's measured post `w` (clamped
6–16 mm; `REG2_BUILD_SKIP=split` gives 0, the old single sheet). There is no post geometry any more (the old
`add_windscreen_split` tube is gone); `carcheck` measures the pair as a gap in the glass (`POST_GAP_MIN` 8 mm). The
wheel opening in the loft is clipped to the arch circle's own 18-gon (`ARCH_HOLE_SIDES`, `arch_hole_ring`) and the
liner drum is the same polygon concentric with the axle (`arch_liner(..., axle_y=)`), so the drum touches the hole's
edge and does not cross the flank beside it; a detail on the flank takes its bottom from `loft_bottom_at` and its
top from `loft_wall_top` (turn 405). `loft_surface_half` follows the loft's own triangles (`loft_wall_points`, the
same diagonal `loft_quad` picks for a twisted ring pair), and `add_flank_drum` stands a half-oval drum (fuel tank,
step) on the flank with its rows taken from that polyline (turn 407). `add_arch_lips(..., zs=...)` takes the body's
own wall stations as extra lip columns (the pickup bed side), and the box bodies' cab and cargo lofts meet 1 mm apart
instead of overlapping (turn 408). The Tank's track beam takes a material function (`rounded_rail(..., callable)`:
TYRE band on its side wall at the road-wheel height, TRIM frame), its hull is one loft with a `section_of` keel
between the beams (`extra_levels` just under and over the track tops) and its turret fittings are placed off the
frustum's radius `cone_r(y)` and the hull's own top `hull_top_y(z)` (turn 409).
The bumper bar's attachments are placed off the bar itself (turn 417): `add_simple_bumpers` returns
`{z_sign: (bar_y, bar_h)}` and `bar_top()` reads its top edge, so plates (`add_plate(..., clear_above=)`), exhausts
(`add_exhaust(..., bumper=)`), the cab-over grille (`add_front_grille(..., clear_above=)`) and the truck's nose
lamps stand above or on the bar's bulge instead of inside it; `poly_tube(chain, ...)` bends one tube through a
chain of points and the chrome overriders follow the D-section's own ellipse normals, with the rubber strip cut at
their footprint (`add_front_bumper_details(..., extra_gaps=)`). The wheel-well drum (`arch_liner`) is an arc in
angle space — clipped to the body's end planes and its underside (`body_bottom_at`, the lowest `LOFT_RINGS` bottom),
its facets on the arch hole's own `ARCH_HOLE_SIDES` 18-gon — and `door_interior` clamps its cargo box to the body's
length.
The wheel arch is clipped in the dome loft too (turn 445): `loft_dome` clips its faces to the arch 18-gon
(`_clip_quad_to_arches`, the same half-plane clip `loft()` uses) instead of dropping whole faces, so the beetle's
fender edge lands on the drum's own polygon rather than a staircase of missing facets. A dome body's door interior
is a shell cut to the dome's narrowest wall over its height (`beetle_int_half`) instead of a box whose lower corner
stood out of the flank, and the beetle's split-screen post follows the dome's screen surface at the pane's row
shares (the four-point `top_at` chord cut the glass panel near the cowl). A side pane whose nose rakes down under
the band (`add_side_glass_panel`) scales its rows to the roof rail the wall carries at that z and drops the rows in
front of the windscreen's rake, where `wall_x_at` fell back to the centre line and the pane folded across the roof
as one triangle through x = 0; a one-box rear lamp is a plate standing on the tail plane at the measured x span
(`add_lamps(..., rear_plate_z=…)`) instead of a plan contour slab that ran from the middle of the body past the
tail through the tail cap, the door pieces and the interior's end wall, and the train's lamp sits outboard of the
coupler stub (`rear_plate_x_min`); a van's rear interior is a tapered `door_interior` shell ending 6 mm inside the
door leaf (a constant-width box at `length/2 − 4 mm` covered the tail and crossed the rear lamps); the Medicar's
roof rails start behind its light bar (the bar's TRIM box spanned the roof and the rails ran through it) and the
light bar's chrome centre strip starts 1 mm above the bar's top face.

The wheel-well drum's outer ring follows the flank's own width at each vertex's height (`WHEEL_FLANK(zz, yy)` less
3 mm, turn 446) instead of the section's widest point, and a cut arc endpoint is pulled radially onto the arch
18-gon's own chord (`poly_scale`) — the endpoint sat on the circle, outside the polygon the body was cut to, and its
facet cut the paint beside the opening. A pickup's number plate and tail lamps stand on the tailgate's outer face
(`pickup_rear_lamps` as `add_lamps(rear_hook=…)`, the plate fitted between the gate's bottom edge and the handle,
the gate ribs split around it): the generic plate and the fallback corner domes stood on the loft's last station,
inside the gate and through the rear bar.

The floor pan follows the body's own flank and underside (turn 455): the cab-box passes `flank=flank` and is cut
at the cab/cargo join (`arch_cuts` with the join's 1 mm gap, `bottom_at`/`breaks` trimming it off the arch ramps),
the one-box and beetle pass `flank=flank` too; `door_interior` takes `bottom_at(z)` (the loft's own underside,
arch-lifted bottoms included) so a cab-box door whose span lies over the front wheel arch has its floor on the arch
circle instead of through the lifted floor. The arch lip reads the unlifted ring sections (`add_arch_lips(...,
flank_plain=…)`: the cab-box builds `cab_plain_rings`/`cargo_plain_rings` and takes the max of both flanks) — around
the hole the loft's paint comes from the unlifted sections, and a lip on the lifted ones sat up to 6 mm inside the
paint; the cab-box door seam stands 3 mm proud (was 1.2 mm). Measured details against the measured lamps are
compared in model space (`profile_bbox(prof, half_at)`, `boxes_overlap`, `lamp_boxes(front)`, mirrored on both sides):
a hood ornament over a front lamp and a boot ornament over a tail lamp are skipped, a pickup's/tow truck's boot
ornaments are dropped (open bed, no lid — the art's tail blobs are the tailgate's own hinges and handle), and a
measured rear lamp whose rows fall under the rear-wedge pane (`deck_glass_edge`) is skipped; the split-screen post's
lift above the glass is 1 mm (`rest_on_surface` hair 0.0016).

Details and lamps against the body they stand on (turn 457): the arch lip on the unlifted rings of every loft
(`add_arch_lips(..., flank_plain=…)` — the three-box passes `tub_flank_plain` from the plain `tub` stations, the
one-box `flank_plain` from `box_plain_sections`) and the mud flap outside the lip's own 6.4 mm paint band
(`add_mud_flaps(..., flank_plain=…, x_outer = max + 0.0072)`); a measured front lamp is clipped at the measured
grille's end and skipped when a centre-line blob lies in the windscreen band (`MEASURED_GRILLE`, `windscreen_glass`,
`clip_profile_at`), a measured tail lamp is clipped at the deck's start (`MEASURED_DECK_Z =
rear_window_base + 0.0008`) and one-box bodies no longer build the measured front lamps at all
(`add_lamps(..., measured_front=False)` — the box's top is above them, only their slabs cut the interior's end
wall); the fallback lamp domes stand on the bumper bar's shoulder (`add_lamps(front_lamp_y=, rear_lamp_y=)`, the
three-box bar parameters in a `bumper_params(end)` helper, the cab-box's measured tall rear bar too), the train's
front dome clears the coupler stub (`front_x_min`, cut to the nose's own half width) and the APC's barrels start at
the turret cone's clear radius (`barrel_clear_z()`). The bumper's indicator dome stands in front of the rubber
strip (`z_at(ix, 0.0072, 0)`, at most 0.86 of the bar's height), a door seam is clamped to the body's length
(`add_door_seams`: the Karma Bus's front door starts at the nose), the hypercar's cockpit box floor stands on the
tub's floor (`tub_wall_bottom`), the jeep's roof ring on the crowned roof's top line (`cabin_wall_y(gun_z, 0.0) +
0.0008`), the hot dog's sausage on top of its buns and the ice-cream scoop above its cone's cap (`add_roof_extras`).
`door_interior` end walls follow `width_at` in four rows and its floor can stand on the body's underside
(`bottom_at=box_wall_bottom` in the one-box too, with 2.5 cm steps, the body's ring lines as `breaks` and 0.6 mm of
clearance).

Side glass size and the roof colour (turn 460): the pane's rows in `add_side_glass_panel` scale to the `top` of the
body's own stations at that z (relative to the tallest station) instead of "the highest wall sample within 15 % of
the widest x" — on a cabin whose tumblehome narrows the roof below that share the old bump sat 10 mm above the belt
and the door glass collapsed to a 15–19 mm sliver on 21 cars; the door glass's front bound is the cabin's cowl
(`windscreen_base + flank_pillar` in `door_window_bounds` and the bubble's `side_zone`), so a door under the
windscreen's rake keeps its front stretch and the pane's front corner follows the A pillar, and the mirror plaque
stands on the glass (`mirror_ground = 0.0036`) when its z lies inside a door's glass span. In the renderer
(`models3d_draw.cpp` `BuildCarMaterialMap`) the roof band's middle must lie in the middle third of the sprite (row 0
is the rear): the Truck Cab's dark chassis behind the cab and the U-Jerk's pickup bed were read as one glass canopy
and their sampled "roof" was near-black, so the 3D cab roof came out black — a band outside the middle third is
dropped and the sheet's roof region wears the lacquer.

The crossing audit closed (turn 467): `--intersect` reads 0 pairs on all 83 cars. The wheel-well drum clamps its
ring to the unlifted loft surface and to the twist a twisted cell adds (`WHEEL_FLANK_PLAIN`, `WHEEL_FLANK_MIN`,
`WHEEL_FLANK_MIN_PLAIN` — the narrowest of a cab-box's cab and cargo lofts); a three-box's roof fittings stand on
`roof_peak = cabin_top + 0.022·max(0.02, cabin_top − belt)` (the roof stations' `crown = 1 + 0.022·sin(πt)`); a
trailer's legs stop on the tank's own belly across the whole leg box and stand behind the measured front lamp's last
row; a measured bonnet ornament ends at a split screen's pillar zone (`truncate_profile_at`, `windscreen_post_z`);
`add_flank_plate`'s row refinement reads `flank(z, y)` in the right order; the beetle's flank comes from
`loft_surface_half(dome_rings, dome_sections, z, y)`; a quad cut by a wheel arch keeps its clipped pieces on the
bilinear quad, so `loft_wall_points(bilinear=True)` / `loft_surface_half(..., outer=True)` take the wider of the
diagonal split and the bilinear patch; a door handle whose rectangle overlaps a fender lip's ring
(`ar + max(0.007, width·0.022) + 0.0025`) is lifted over it; the one-box van's tail seam is built in pieces around
the measured tail-lamp plate; and the domed canopy panes stand `CANOPY_GLASS_OFFSET = 0.0030` off the dome (0.0022
cut the twisted cone cells behind the Schmidt's rear window; 0.0025 still cut, 0.0028 clear), the teardrop's mirror
plaque then standing at `CANOPY_GLASS_OFFSET + 0.0014`.

The door audit and the overhangs (turn 469): the domed canopy panes of the teardrop stop 2 mm inside a door-edge cut
(`glass_spans`), because the sheet stands 3 mm off a dome whose normal leans forward and its front row came 1.7 mm
past the door panel — the renderer takes a door's hinge from the bounds of its meshes, so the glass moved the hinge;
`doors_report` compares the glass against the panel bin by bin over the panel's z span and treats a pane whose top
line reaches the panel's top as a sheet laid on the paint (the Schmidt's canopy door is painted up to the roof while
its sheet starts at the belt). The rail cars' coupler stubs and the trailers' drawbars stand 55 mm out of the end
plane (inside the audit's `END_MARGIN = 0.060`), so the audit's overhang list is empty (0/83).

Needle triangles (turn 474): a section's curve sample that lands near an extra band level is moved to the middle of
the gap beside it (`safe_y(y, step)` in `rounded_section` and `greenhouse_section`) instead of being nudged 1 mm away;
a pane's row and column lists are thinned of near-duplicates (`thin_z_rows`, `thin_shares` in
`add_screen_glass_panel`, `add_side_glass_panel`, `add_canopy_glass_panel` — a station wins over a fixed share); and
the flank drum's end cap (`add_flank_drum`) is one strip from `flank + 0.4·clear` out to the arc instead of a cap
plus a 0.5 mm skirt. `--slivers` 37 865 → 23 506 on the 83 models; what is left is the loft's station spacing (short
cells across a wide lid on the long bodies).

The one-box roof and the plan (turn 484, item 26b): a near-horizontal paint face (`ny > 0.7`) that lies outside the
roof plate and outside the rim end band takes the `roof` region on a one-box body (`BODY_LAYOUT == "onebox"`: van,
bus, APC, buggy, train) instead of the plan — the sprite's plan rows at the very ends of such a body are the end
walls drawn in perspective (the bumper band, the rear-window band), and the roof's last stretch sampled them. The
roof role is the flat roof colour (`mRoofColour`), the same as the roof beside it. Three-box bonnets/boots, pickup
beds and truck cargo tops stay on the plan.

Side glass hangs only on the doors (turn 423): the quarter-window panes the builders used to fill the flank
stretches between doors or behind the last one (three-box, hypercar bubble, one-box cab mode, tractor, cab-over,
door-less vans) are gone — the door's own window is the only side glass besides the measured window bands that have
no door (a bus's/coach's passenger windows, the APC's slits, the hypercar canopy). There are no open-top cars
(turn 423): the six sprites whose cabin reads as one glass canopy (5, 13, 39, 40, 44, 57) are closed cars, so the
turn-415 `open_top` rule and its branches are removed.
The cabin is a glasshouse, not a dome (turn 415): `greenhouse_section` rises from the body's shoulder with an eased
tumblehome and a small rail radius onto a flat roof, and the roof slab is `roof_share = clamp(roof_width·1.40, 0.62,
0.76)` of the body's width (turn 387 had taken the sprite's lit roof band — 0.45-0.50 — for the whole roof and made
the cabin an ogive). The lid width is per station (`cabin_top_scale_at(z)`): `roof_share` over the roof and, over
each screen, the sprite's measured taper (`glass.windscreen_band` / `rear_band` `half`, `half_front`, `half_rear`)
rescaled so its top edge is the roof's and its bottom the art's cowl/boot width; `loft()` passes `z` to a
four-argument `section_of` for that. A screen whose band was not measured spans `0.82 · cabin_base_half` with rounded
corners. The cars whose sprite draws no roof band but a dark open cockpit (`glass.canopy` and no
`parts.panels.roof`: Beamer 5, Minx 13, Maurice 40, Arachnid 44, T-Rex 57) are open: `open_top` builds the
windscreen as a thin leaning plate (18 mm at the cowl to 7 mm at the header, 0.80 of the rise) with the glass pane
on it only — no side glass, no rear screen, no roof extras — and the mirrors on the tub flank. `loft_sheet_warp`
moves the glass pane and the wiper blade along z by the loft's own column-interpolated warp rather than the raw
quartic `screen_bow_warp`, so a bowed screen stays above its facets.

Doors that lift about the roof line (turn 500): four cars open their doors upwards, not sideways — **1 Wellard**
(the panel comes out flat, dark underside with the trim along the top edge), **35 Benson** (the panel stands up over
the cabin, only a sliver past the flank), **36 Schmidt** (the big cream panel lies flat beside the flank) and
**83 Furore GT** (the panel lifts up and out at an angle, light face towards the sky). The list is the reviewed table
`DOOR_SWINGS` in `tools/cars/vehicle_types.py`; `cars.py --dump-spec` writes it into the spec as `shape.doors = "up"`
and `door_spans()` in `build_car.py` takes `lifting = door_swing == "up"` from it (not from the art's flag: the flag
also picks the door span, and on a lifting door the art's rows are the panel's landing place, not the doorway). The
extras that the renderer reads (`extras.swing = "up"` on `car_paint_door_<n>` / `car_glass_door_<n>` →
`Material::mLift`, the shader's `uDoorLift` branch turning the panel about the top outer corner) are written from
that flag, so every model that should lift now does (car_001/035/083 4 materials each, car_036 8 — four doors with
paint and glass; no other car carries the extra). The art's own reading, `measure_door_lift(base, first, opened)` in
`tools/cars/spritescan.py`, is a two-frame rule: the long axis of the changed pixels outside the closed silhouette
turns less than 40° from the first to the last opening frame (`_mask_angle`, `_angle_diff`; a side-hinged door's edge
sweeps 69..87°) and the changed block is a filled plate, either outside the flank (`min(h, w) >= 5`, filled ≥ 40 %) or
over the body (`w >= 10`, filled ≥ 50 %). The measured spans are in the 68 car specs since turn 508 (`door_art`),
and the builder takes them: see the doors paragraph below.

Needle triangles, second pass (turn 509): `arch_stations` inserts the arch circle's own z values only where none
of the body's stations is within `ARCH_STATION_GAP` (4 mm) — a ring inserted 1 mm beside an existing one made a
sliver strip across the lid (a cell 0.2 m wide and 1 mm long) for nothing the arch cut needs; the arch's own z
values are 7.6 % of the arch radius apart (about 10 mm). `clamp_band_levels()` keeps the extra flank levels apart
where a wheel arch lifted the sill over them (they used to clamp to the same floor, coincident section points, with
the next level a fraction of a millimetre above): consecutive levels are pushed up by at least 2 % of the section's
height, in the callers' ascending order, and `loft`/`loft_dome` `band_levels` read the same helper so the material
bands agree. `--slivers` 22 548 → 21 357; what is left is mostly flat and exact by construction (end-cap fans, long
thin `box()` strips, the greenhouse roof-rail samples, the canopy glass grid).

Lamps stand above the bumper bars (turn 506): a headlamp dome pair on the nose plane and a tail pair on the tail
plane, at `lamp_y` raised over the bumper bar's top edge by the callers' `front_lamp_y`/`rear_lamp_y`
(`max(lamp_y, bar top + 2 mm + lamp_h/2)`), placed from the sprite's lamp pixels (`lamp_px`/`lamp_front` for the
front, `lamp_rear` for the tail with the plate-clearing corner pair as the fallback). The sprite's measured lamp
blobs (`parts.lamps`) are plan outlines — the top view paints the lens where the art sees it — and laid on the
body's top (`add_lamps(surface=…)`) they were pale slabs on the bonnet and the boot lid: they build no geometry
there any more. A measured blob only stands where the end is an upright face: a one-box body's tail (`rear_plate_z`,
a plate on the tail plane at the measured x span). The hypercar (the Schmidt) had its headlamps as `lid_patch`
squares on the hood and now uses the nose domes; its tail lamps stay strips on the sinking tail cone (no bar to
stand above). `add_lamps` takes `grille_half` (what stands on the nose's centre line, the domes must flank it) and
`front_z`/`rear_z` (the plane they stand on): the three-box passes its `nose_obstacle` — the flat grille slab
`min(width·0.15, guard[0] − guard[1] − 6 mm)` between the guards, the guards' outer edge `guard[0] + guard[1]` when
the bar carries them, `max(width·0.085, width·0.23 + 8 mm)` for the Zaton grille and its guards on a fastback, 0
when the grille is the measured outline on the bonnet lip or the car is a hypercar; the tractor passes
`width·0.21` (its tall chrome grille), the tanker `±(length/2 + 13 mm)` (its end discs stand 12.5 mm proud of the
tank's caps). A dome whose nose is too narrow for the full lens is cut to the gap beside the obstacle
(`outer = 0.86·end_half_front`, `w = min(w, outer − grille_half − 5 mm)`). What still stands on a top is not a
lamp on the bonnet: the trucks' roof marker lights, the taxis' roof light, the beetle's fender headlamps, the
Schmidt's tail cone lamps and the number plate (`add_plate`, LAMP material) on the tail face.

Doors at the art's spans (turn 508): the 68 specs with measured `door_art` cut their doorways where the game's own
opening frames draw them (`door_spans()` takes `z0`/`z1`/`hinge_z` from the art; the `door_px` table guess is the
fallback). Nine builder rules follow from that: the mirror's 10 mm clearance stands on the flank the mirror is read
from, not on the plan's half width (`mirror_base`; a tractor's cab is narrower than its hull); `add_door_seams` reads
the wider of the loft's diagonal and bilinear quad (`tub_flank(..., outer=True)`, cab-box `flank(..., outer=True)`);
a three-box fin starts behind its door's seam strip (`max(0.003, length·0.004)` + 2 mm); the cab-over (`cabbox`)
bonnet and screen bounds are shares of the cab footprint (`cab_end − cab_region·0.50` and `·0.25`) instead of 24 %
of the body, so the bonnets follow the measured windscreen rows; `add_front_grille(top=…)` lowers a measured grille
band to stay under the cab's top line; `cabbox flank()` covers the 1 mm gap between the cab loft and the cargo loft
(`cargo_start = cab_end + 0.001`) so a ring landing there does not collapse onto the centre line (the fire truck's
front arch lip); the cab-box side markers read `max(flank(outer), flank_plain)` like the arch lips (an arch-lifted
ring pair leans inwards); the cab-over front lamp lifts above the front tyre's crown where the tyre reaches past the
nose plane (`z_front_wheel − wheel_radius < −length/2`); and a left/right pair of measured door spans within 3 cm
takes the same edges (their mean) — the opening frames are mirrored per side, so the measurement differs by a texel.

A measured outline laid on a **crowned** lid (turn 511): `add_deck_plate(rows, top_at, material, raise_top, columns)`
samples each row across its own width and rests every sample on the lid's own mesh height — `build_threebox` stores
`deck_top_at = tub_mesh_lid_y` and `deck_bonnet_end = windscreen_base`, the globals a bonnet part is built against.
`contour_rows(profile, half_override, half_scale)` is the row conversion `add_contour_part` and the plate share.
`add_measured_details` builds the one measured **bright, centred, large** hood patch — the sprite's chrome engine
cover (the Meteor 048) — with `PAINT` on the lid (the plan uv carries the art onto the plate); every other measured
"vent" stays paint, and the fleet's other hood "vent" records are the headlamp clusters the nose rows hold (Miara,
GT-A1, Z-Type, Trance-Am) or wreck scorch marks (turn 511 finding, for the next bonnet pass).

**The body state of a build (turn 512, open item 25).** What the kind's builder records about the body it built for
the stages after it — the measured details, the doors, the lamps, the uv bake — lives in one `BodyState` instance
`BODY` in `build_car.py`, not in module globals: `belt_line`, `window_top`, `cabin_half`, `dome_surface`,
`dome_half_at_height`, `deck_surface`, `deck_top_at`, `deck_bonnet_end`, `deck_glass_edge`, `windscreen_post_z`,
`roof_plates`, `body_layout`, `wheel_flank`, `wheel_flank_plain`, `wheel_flank_min`, `wheel_flank_min_plain`,
`wheel_radius_scale`, `rear_door_ys`, `arch_circles`, `last_arch_cuts`. `BodyState.reset()` gives every field its
default and a fresh `BodyState()` is that default state, so a builder cannot read a value an earlier builder left
behind. The spec's own numbers (`width`, `length`, `base`, `kind`, `style`, `stations_z`, `DOORS`, `PART_INFO`, the
materials) are still module level — read-only for the build. The generator is byte-deterministic (same spec, same
`.glb` bytes), which is how the rename was verified: all 83 models rebuilt to the committed md5.

**Faces built twice (turn 521, `audit_car_models.py --doubles`).** Two triangles with the same three corners (rounded to
0.1 mm) are the same geometry twice: the mesh doubles itself up there and the two shade against each other. The fleet
had 624 such sets and they came from four builder patterns, all fixed: a chain of `tube(..., cap=True)` segments puts
the caps of every joint face to face (the wipers and the Tank's exhaust now use one `poly_tube` through the same
points); `add_door_seams` drew the same gap line twice at the edge two doors share (front and rear door of a four-door
body are cut at one z); a measured ornament lying inside a larger one on the same panel (the boot band and its corner
pieces — `ornament_covered`) ; and a screen pane whose share list carried `0.0` next to the centre column the grid adds
on its own. Tail lamps of a one-box `train`: the measured band across the tail centre line (`lamp_side_profile` false)
is left out when the art also measures one-sided lamp blobs, and both the measured plates and the fallback dome pair
stay clear of the coupler stub (`rear_plate_x_min`). `--doubles` prints the per-material counts and the fleet total
(0 after this turn; the turn 511 models report 2 on car_000 and 80 on the Tank).

**Faces lying on top of each other (turn 526, `audit_car_models.py --overlaps`).** `--doubles` only finds triangles
with identical corners; `--overlaps` (`overlaps(parts, dmax=0.0003, amin=2e-7, cosmin=0.995)`) finds two triangles of
one material that face the same way, stand in the same plane within `dmax`, overlap in that plane by at least
0.2 mm² and share no vertex — the 0.6 mm bumper-strip slivers, a face laid just over another. `--overlap-tol <m>`
widens the plane test (at 0.8 mm it also shows the deliberate 0.6 mm gap the door interior's floor keeps over the body
floor, turn 457). Four classes were fixed: the bumper rub strip's six segments overlapped 0.6 mm each (`+0.0006` width
dropped, 1 448 pairs); the split-screen post and the wiper blades chain one `poly_tube` instead of per-joint tubes
whose rings turned a few degrees apart at each joint; the dark interior box's floor now stands on the floor pan's top
instead of 2.4 mm inside it (its rear wall was in the pan's own end plane); and the tractor's hood loses its rear cap
when the cab's front cap stands in the same plane (`build_tractor`, `cap_rear=False`). What is left at the default
tolerance is the one-box rear-door seam/belt detail boxes crossing on the rear wall — same flat trim material, so the
overlap does not show.

**Split screens: two panes, not a bar (turn 533).** A sprite that draws a split screen (`glass.windscreen_split`, 36
cars; `glass.rear_window_split`, 4) used to be built as one sheet over the whole screen plus a slim tube
(`add_windscreen_split`, PAINT) lying on the glass down the centre line. Now `add_screen_glass_panel(..., split=)`
builds the panel as **two grids**: the right pane over `split..allow` (its columns are shares of the pane's own
span, the wall's own vertices read between the pillar's edge and the glass's outer edge) and its mirror; every pane
gets `add_glass_panel`'s rounded corners of its own. The gap between them is the cabin's painted wall, so the pillar
is flush with the body paint instead of a tube standing on the glass. `split_pillar_half(glass, key, lo, hi, frac)`
gives the pillar's half width from the sprite's measured post `w` (share of the body's width, clamped 6–16 mm;
`REG2_BUILD_SKIP=split` returns 0 for the old single sheet). Callers: the beetle domain (`build_beetle`), the
three-box `screen_panel` (windscreen + rear window) and the bubble canopy panels, `build_onebox`'s raked screen and
the upright train screen (two `box(... GLASS)` panes), `build_cabbox` and `build_tractor`. `carcheck.py`'s `post`
column now reads the split as a gap in the glass: no glass vertex within `POST_GAP_MIN` = 8 mm of the centre plane
over the screen's middle height, glass on both sides (the fleet: split 0.010–0.315 m, single 0.000–0.004 m).

### Car models (`tools/cars/cars.py` + `tools/models/blender/build_car.py`)

Car models are made from **game data + sprite analysis**: measurements from the `car_body` sheet and the `car_info` table are saved by
`tools/cars/cars.py --dump-spec`, and the geometry is built by **Blender** (`tools/models/blender/build_car.py`) from `car_spec_NNN.json`.

```sh
# 1. car table (once, any TPP pass)
REG2_3D_CARDBG=cars.json ./reG23D            # ...or $env:REG2_3D_CARDBG="cars.json"; .\reG23D.exe
# 2. spec for Blender + build (or the whole set: tools/models/build_models.py)
python3 tools/cars/cars.py --atlases "$GTA2_DIR/addons/atlases" --cars assets/specs/cars/cars.json \
    --dump-spec assets/specs/cars
blender -b --factory-startup --python tools/models/blender/build_car.py -- \
    assets/specs/cars/car_spec_002.json assets/models/cars/car_002.glb
```

- **input validation and the build log (turn 298).** `validate_spec()` runs before any geometry and names the bad
  field: a missing `size_px` / `art_px` / `cells_per_px` / `station_half_widths_px`, a non-positive or non-finite
  value, a station half width ≤ 0 or rows not increasing, fewer than two stations (which also keeps
  `stations_count - 1` in the station z formula safe), an unknown `type`, a malformed `table`. The finished bmesh
  is checked before export (`check_mesh()`): an empty mesh, non-finite vertex coordinates or a face on a material
  slot that does not exist abort the build; zero-area faces, boundary edges and non-manifold edges are counted in
  the `built …` line (fleet: 0 zero-area, 0 non-manifold, ~80k boundary edges from the open glass panes).
  `add_glass_panel` raises on a ragged grid instead of indexing off the first row. The export makes the output
  folder, catches an exporter failure and verifies the file was written and is non-empty.
- **body = loft through silhouette stations** (turn 155: **thinned to what the outline needs** —
  `simplify_profile()`, Ramer–Douglas–Peucker on (z, half-width) with a tolerance of 0.004 cell ≈ half a pixel of the
  sprite, leaves 44 % of the 25 measured stations; `dense_z()` then densifies **only** within the wheel arch extent, and
  for solids with a curved roof (van/bus) it thins the height profile separately via `dense_z(top_of=…)`). Together **−36 %
  of triangles** on all models (298 801 → 190 467), `plan_iou` from `modelsheet.py` unchanged to the thousandth.
  Turn 162: a further **−31 %** (168 260 → 116 288) through `arc=3`/`dome arc=5`, 8-sided wheels without a hub in
  the liner and a profile tolerance of 0.0055 — see "Car geometry" above.
  The station width is **the sprite's own silhouette** (`station_half_widths_px`
  in the spec, `tools/cars/cars.py sample_rows`): a station is the **median** of the artwork rows between two neighbours, so the model keeps
  what the artist drew (coupe waist, narrowing of the nose, wider rear), and a single-row dither or a nick (wheel
  well, handle) does not make a dent. Previously the width came from the **matched sections** (`sections` in the spec:
  `half_start/half_mid/half_end` clipped between the ends), but that smoothed out real changes of width: the Jefferson (31) waist
  became a straight roof taper, and the flatbed (58) bed was 4 % too narrow — after switching to the silhouette
  the average plan IoU of cars 0.937 → **0.941** (best 0.98, weakest 0.886). The sections stay in the spec for reading the artwork
  (`tools/cars/spritescan.py`, `tools/cars/sprite_study.py`), not for the solid. The "tube" has 0.56 of height, a rounded section
  with a narrowed roof,
- **the outline at every art row (turn 735).** The spec also carries `row_half_widths_px` — the same silhouette
  measure as `station_half_widths_px` (0.5 · `cell_x` per side) but **one entry per art row**, off the alpha mask
  the plan comparison reads (`parts.mask`), where the stations come from the smoothed `body_mask`. The 25 stations
  are a median over the ~5 rows between them and cannot describe an outline that steps from row to row (a tractor's
  bumper, waist and fender), so `build_car.py` reads the rows through `outline_half_at(z)` where a builder wants
  the art's own edge. `outline_rail()` is `rounded_rail()` with a ring every second art row: its outer face sits on
  `outline_half_at(z) * OUTLINE_FRAC`, its inner face stays on `rail_inner()`, and the beam's thickness follows the
  art between the two (its caps are its own, because `loft_dome`'s cap fans from a single `offset_x`); an
  `add_flank_drum()` drum takes a `depth` callable of z for the same purpose. The tractors (063/064) use all three:
  plan IoU 0.9492 → 0.9802 and 0.9378 → 0.9806.
- **the three-box bodies on the rows (turn 761).** `DENSE_OUTLINE` now also takes the passenger kinds
  (`car`, `sports`, `compact`, `limo`): the hull lofts the measured per-art-row outline instead of the 25 band
  medians while `straight_side`'s flattening (0.5 px cap) keeps the flank straight; fleet plan 0.9748 → 0.9763,
  triangles 434 140 → 432 429. Seven cars stay on the 25 stations in `STATION_ONLY` (33, 36, 45, 46, 57, 62, 83):
  on the rows their door cut or a nose trim detail crosses the bodywork (listed in the comment there).
- **the beetles' wings on the rows (turn 751).** `build_beetle`'s mudguards take their outer face from
  `outline_half_at(z) * 0.995` row by row (`fender_at(z)`: own centre and half per station, bridged to the dome),
  which needed `loft_dome(..., centre_of=z -> x)` — a part whose centre line moves along the body (ring, arch clip
  and cap fans all follow it). `outline_extent` walks the rows, the headlight rides `wing_x(z)`, and the dome's
  `half_at` plus six extra end rings step the nose and tail with the art's own rows: Big Bug 0.9585 → 0.9773,
  Bug 0.9783 → 0.9855 (fleet 0.9745 → 0.9748).
- **box flanks smoothed, hot dog and ice cream rebuilt and painted (turn 746).** A one-box body's flank is a flat
  wall but the sprite's rows dither ±1 art px (the Van 068: 20, 21, 19, 21 art px along its side), and a station one
  pixel wider than the next over ~5 cm is a 15° fold: `BOX_SMOOTH_KINDS = ("van", "bus", "apc")` averages stations
  3..n-4 over five of them (the wreck keeps its torn shell, the ends stay raw); fleet plan IoU 0.9754 → 0.9745.
  `art_z_of_row()` had row 0 of the art at the **nose** — the sprite's row 0 is the tail (the plan uv's own
  `along = 0.5 - z / length`), so both props were mirrored onto the cab; the hot dog's buns, sausage and mustard and
  the ice-cream cone (rows 8..78, its half width per row) and scoops (rows 76..96, 96..120, drip to 127) are now
  measured off the 88 × 172 art and the roof panel widened 0.78 → 0.88 of the roof's half width. Both props are
  **PAINT** under `forced_plan_uv()`: the sprite's own drawing is their colour, through the sheet's lacquer copy
  (its paint-class highlights take the lacquer sheen, so the drawing reads paler than the 2D sprite).
- **pickup flanks flattened, the bed's headboard given a thickness (turn 772).** A pickup's 25 stations measure the
  bed over the rows the tyres hide, so the Pickup 041 zigzags 0.266 / 0.250 and the U-Jerk 069 dips to 0.219 twice
  (a fold down the side the user saw: "pofałdowane boki karoserii ... bardziej smukłe"): `kind == "pickup"` (not a
  wreck) now takes the **widest** of stations 3..n-4 for every interior station (the nose and the tail keep their
  taper); plan IoU 041 0.9707 → 0.964, 069 0.9571 → 0.947, fleet mean 0.9763 → 0.9761. The pickup bed's
  headboard was two back-to-back quads in one plane (paint outside, trim inside), which the two-sided renderer
  z-fought into a red/grey lattice in the modelsheet: the inner face now stands `head_t = max(0.018, width · 0.040)`
  into the bed with a top rim closing it, and the floor ribs fit the narrowest wall over their own 34 mm
  (`bed_wall_x`).
- **roof skin, roof props, gang badges (turn 744).** One-box vans no longer loft the sprite's per-row outline (the
  ±1 px dither of the art read as a fold along the flank); their roof carries a pressed **panel** instead —
  `add_deck_plate` following the loft's crown, 5 mm proud, in PAINT — and `add_roof_extras` is raised onto it
  (`roof_panel_raise`). The taxi's roof sign is capped to `roof_half * 0.36` by `length * 0.10` (0.127 × 0.100 m
  against the art's measured 0.242 × 0.188 m box), a `panel == "roof"` ornament is PAINT (the Rumbler's ribs are no
  longer chrome lines), the hot dog and ice-cream vans are rounded capsules sized from their 88 × 172 art
  (`roof_capsule`, a mustard `poly_tube` on the sausage), and the TV Van carries its aerial as a turret assembly
  turned by the attached `tv_antenna_149`'s `mOffsetRot` (`frame3d.cpp`, `IsTvVan()` in the turret branch). Gang
  badges draw 1.32 × their cell, capped to the roof at 0.98 / 0.50 of the plan.
- **the pontoon family on the rows (turn 738).** The 1940s bodies (the central hull with a fender over each wheel
  and a running board between them — 18 cars) now take the fender's cap/outer face and the board's outer edge from
  `outline_half_at(z) * OUTLINE_FRAC` instead of the 3-point stations × 0.985 / 0.965 (which lost 0.5 art px on
  every widest row and kept 0.6 px too much at a waist: the Z-Type's doors read 28 against 28.6). Fleet plan IoU
  mean **0.9735 → 0.9757** (Romero 0.9548 → 0.9823, Bulwark 0.9645 → 0.9836, Eddy 0.9780 → 0.9961, Dementia
  Limousine 0.9530 → 0.9712).
- **the hull through the rows (turn 737).** `DENSE_OUTLINE` makes the whole station array the row profile for the
  wreck and box bodies (`style == "wreck"` and the van, bus, apc, train, truck, tow and pickup kinds): the hull
  lofts through the art's own rows, the three end trims are skipped (the rows already carry the tip) and `dense_z`
  thins them at `DENSE_PROFILE_TOLERANCE` 0.006 instead of 0.0025 (468k triangles against 443k, the plan score the
  same to 0.0005). `outline_breaks(z0, z1)` is the station list where the measured outline turns inside a span:
  `build_cabbox` adds it to the cab's and the cargo box's rings, which used to come from a fixed layout and chorded
  across a notch. Fleet plan IoU mean 0.9720 → **0.9735** (Box Car 0.9767 → 0.9916, Train 0.9777 → 0.9921, Fire
  Truck 0.9567 → 0.9710, Wreck 4 0.9494 → 0.9619). `STATION_ONLY` = 7, 41, 58, 69, 86 keep the 25 stations (their
  details still sit on the station flank); `add_side_markers` reads the flank at five z samples and the train's
  lamp domes are skipped where they cannot stand outboard of the coupling stub.
- **heights and side bands** from the side profile (`tools/cars/vehicle_types.py`, above) — `sill`, `belt`, `win_top`
  are levels in the section (`extra_levels`), and the materials follow the bands: sill `TRIM`, body `PAINT`, glass `GLASS`,
- **`hypercar` shape** (`BODY_SHAPES[36]`, Schmidt): a low solid (0.58 of width, `belt` band 0.58) with **the whole
  cabin as a glass canyon** (`canopy` forced, `cabin_top_scale` 0.52 → a teardrop roof, `tub_top_scale` 0.88),
  plus elements the top view does not show: front splitter with canards, ribbed diffuser, two exhausts
  (pipes) at the rear and two fins on the deck. The pattern was taken from the reference render (Gemini script: cross-sections with wheel-arch humps, canyon as a drop, splitter/diffuser/fins) — we do **not** take from it PBR materials
  (the car is painted by the sprite via UV plan anyway), subdivision/bevel (the export follows the game, not the render) or the scale
  in metres.
- **`bubble` shape** (`BODY_SHAPES[46]`, Stinger, turn 198): a bubble cockpit on an ordinary body — a dome over
  the windscreen (quarter sphere), a half-cylinder over the seats and a half-cone descending to a ridge on the boot
  (`loft_dome` + `arch_section`, the window shoulder threshold `screen_shoulder` 0.86 because the bubble is glass all over).
  Plan from `panels.roof/glass` (`tools/cars/carparts.py`): roof 0.664 of body width (max 0.667), glass 0.588 —
  the cockpit is 0.66 of half-width from row 55 to 82 and narrows to ~0.18 (ridge ~12 px) at row 88;
  the earlier 0.50 took a bright glint in the middle of the roof (30 px of 60 px) for the whole cockpit width. **The boot and tail remain full width** — this is not Schmidt, where the cone
  (`tail_sink`) eats the whole body.
- **cabin = a separate solid** with 11 stations: windscreen rake (0 → 22 → 50 → 78 → 100 %), roof (35 % and 70 %) and
  rear window rake. **Body shape** (`shape.body` in the spec, the `BODY_SHAPES` table in `tools/cars/vehicle_types.py`):
  `fastback` (A-Type 42, Z-Type 70 — cars from the Zaton era) has no flat boot: the roof flows into a long tail to
  the rear, and the rear window is set into its upper part (the cabin gets 4 extra stations descending to the end of
  the body; glass = `GLASS` material only in the `rear_window` band, the rest of the flow is painted with paint). Turn 179 removed
  the extra 14 % setback of the roof edge: it shortened the Z-Type/A-Type roof by 6–7 rows and stretched the windscreen onto the bonnet ("whole windscreen on the bonnet", a dark arc on the roof). The geometry now takes the `roof`/`windscreen`/
  `rear_window` bands 1:1 from the measured artwork, so the UV plan and the glass meet exactly at the roof edge. The nose
  gets a tall narrow chrome grille and vertical bumper overriders. Position comes from the **measured bands** (`glass` in the spec): `roof` is the roof plane,
  `windscreen`/`rear_window` are the rakes, and when the band in the artwork is narrower than 0.75·cabin height (the art
  shortens the window to 3–4 rows), the rake gets a length floor so it is not a wall. Material: **glass on the rakes
  and on the sides** (between the posts), **painted roof**; the A and C posts are the sides of the rakes, the B post (4-door cars,
  `doors` + `front_window`/`rear_window` from the table as side window centres) in the middle; `canopy` = the whole cabin in glass,
- **wheels**: tyre as a closed ring (10 sides) + hub 0.42·r on the outer wall (fixed relative to `cars.py`, where the left wheels had the hub on the inner side), wheel well (12-sided liner), radius from the tyres detected in the sprite,
- **headlamps** from the game delta pixels (`lamp_px` in `cars.json`, the same ones as the light cones in top-down), the rear from the sprite blobs; bumpers, plates, radiator grille, fins, chrome strip, sill strip, handles and mirrors,
- materials named as in `CarSlot` (`car_paint`, `car_glass`, `car_trim`, `car_chrome`, `car_lamp`,
  `car_lamp_rear`, `car_underbody`, `car_tyre`, `car_rim`) and the beacons of special vehicles:
  `car_beacon_red`, `car_beacon_blue`, `car_beacon_amber` (turn 179),
- **plan UV**: vertices with an upward normal (y > 0.7) get UV in the sprite artwork rectangle on its canvas —
  the renderer then samples the car's own sprite on the roof and bonnet (plan texture); the rest have UV (-1, -1),
- common normal test: every wall is flipped to an explicit "outwards" vector, so winding and normals
  agree in every model (verified: 0 inconsistent edges in trees/bushes; in cars only the boundaries
  of open wheel wells remain).

**When the artwork and the table disagree.** `spritescan._reconcile_cabin` combines the measured bands with the game table
(side window offsets `front_window`/`rear_window`). By default the table wins when the band from the art does not touch its
offset (`t0`/`t1`) — which is safe for most cars, but on the A-Type the table offset lies **16 rows (12 % of
length) in front of** the windscreen that the sprite draws: the model had the glass on the bonnet and the roof on half the car. For cars with a
declared shape (`body_shape(number)` → `SpriteParts(..., trust_art=True)`) the artwork is the shape, and the table only adds what the sprite does not paint (e.g. a missing rear window band).

**Lifting doors (`swing = "up"`).** The door opening frame in the game (`atlas_car_open`, `tools/cars/spritescan.py doors`) draws the panel
either as a **thin line** sticking out of the side (doors on a vertical hinge — Romero, Bug, Z-Type), or as a **flat
rectangle moved outwards, with the underside visible** (lifting doors — Schmidt, Furore GT): in top view it is a
rectangle longer along the car than sticking out to the sides (`out_h > out_w`, width ≥ 5 px, fill ≥ 5·`out_h`).
The measurement records `lift` in `doors.json`/`door_art`; which doors really lift is told by the `DOOR_SWINGS`
table (`tools/cars/vehicle_types.py`, 36 = Schmidt) and `cars.py` saves it as `shape.doors`. `build_car.py` then sets on
the door materials `extras.swing = "up"`; the renderer (`models3d.cpp` → `mat.mLift`, `models3d_draw.cpp`) branches the
shader: with `uDoorLift > 0.5` it rotates the panel **around the roof line** (axis z through `(x, y)` = outer wall and top
of the door — `mesh.mMax[1]`), instead of around the vertical hinge. `tools/models/modelsheet.py --doors` does the same offline.

**Beacons of special vehicles (turn 179).** `add_roof_extras` builds for `police`/`medicar`/`swat` a roof bar:
dark base, red and blue lens (materials `car_beacon_red`/`car_beacon_blue`) and a chrome
divider; `fire` gets a chrome housing and a domed `car_beacon_amber` lens on the front of the ladder. The renderer
(`models3d_draw.cpp`) recognises the material by the name `beacon`: the lens does not take the paint from the sprite, only its own
colour, it flashes alternately (red/blue `sin` phase with an offset from the car position; amber with a slow pulse) and
darkens in the "off" phase (`0.14 + 0.86·glow`), so the flash is visible, not just brighter. Emission goes through
`uGlow` with `uGlowColour` (previously the fixed orange of the phone).

**Gang logo on the roof instead of a levitating sprite (turn 179).** The game keeps the gang icon as an object permanently
attached to the car sprite (`Car::AttachGangIcon`, objects 287–293). In TPP `HideSprite` drew it as a billboard in the
middle of the car, so it "levitated" above the roof. Now `HideSprite` finds the owner in `gCar_BC_Pool` (by
`mAttachments`), computes the top of the model, and draws the icon as a horizontal decal (`PortModels3DDraw::AddRoofSprite`) just above
the roof, with the car's angle and a size limited to the car's plan (the icon does not stick out past the sides). The decal inherits the pixels
and alpha of the game sprite; it casts no shadow.

**Spoked wheels (all cars).** The hub is a rim ring + 5 spokes + centre (`wheel()` in `build_car.py`)
instead of a flat disc: a disc with the painted sprite read like a sticker in every view other than from above.
Cost: 4 walls per wheel (~250 triangles per car).

Every `car_info` entry has a model: **79 cars** (cars 9/15/20/43 have no sprite, so they have no model either — they are
also absent from `index.json`).

Measured: 79 cars with Blender, top-view silhouette IoU **min 0.871, average 0.939** (the same as `cars.py
--check`: 0.870 / 0.940), 1376–1480 triangles, 0 degenerate, 9 materials, plan UV in all.
`blender/build_car.py` uses `car_spec_NNN.json` (fields `canvas_px` and `art_rect` added to `--dump-spec`).

### Ped, tree and bush models (Blender)

- `tools/models/blender/build_ped.py` — body 1:1 from `peds.py` (lofts of torso and limbs, head, hands, feet), an **armature**
  with 22 bones (`ped_spec.json`: rest pose + parents) and skin in the GLB; vertical bones with roll 0, so the local X axis is
  the left-right axis that `JointAnim` expects. `modelsheet`: 2116 tri (was 2156, 40 degenerate
  triangles removed at the shoulder sphere poles), 0 degenerate, size identical, 6 materials (including `ped_eye`
  0.84/0.84/0.80), skin 22 joints + `JOINTS_0`/`WEIGHTS_0` in 6 primitives. The same look and gait in the game.
- **Turn 578:** `double_card()` offsets the back sheet 1.5 mm (`CARD_EPS`) behind the front so two-sided cards do
  not z-fight; `palm_frond` shares its front vertices across segments (smooth shading) and offsets the back sheet;
  bushes use leaf cards only (9 per clump, the solid blobs that read as stones are gone): bush_0 281 tris (was 449),
  bush_1 298 (was 466); trees unchanged (1181 / 1852 / 886).
- `tools/models/blender/build_tree.py` — `tree_0` (deciduous), `tree_1` (coniferous), `tree_2` (palm), `bush_0`, `bush_1`;
  the trees unchanged (0 degenerate, 0 inconsistent edges). **Bushes (turn 163)** rewritten: `bush_0`
  (sprite `bush_11`) is a low bush ~0.34×0.30 cell with visible stumps and 6 clumps of leaves, `bush_1`
  (`moving_bush_123`) ~0.38×0.44 with a trunk and branches; the bottom vertices on the ground (`y = -0.002`), so they do not levitate
  (the old models were 2× too wide and without a base). 353 and 370 tri respectively. The objects are substituted in
  `frame3d.cpp` (`HideSprite` → `PortModels3D::FindBush(0/1)`).
- there are no street lamps as models: the lamp post is a game sprite (drawn in 3D as a billboard), and the light is given by the game light list
  (`port_FrameLights`, see "Light comes from the game").

**What is installed:** a set built in Blender (83 cars, 3 peds, 3 trees, 2 bushes, booth) in
`assets/models/{cars,peds,objects,vegetation}/`; `assets/models/cars/index.json` maps car numbers to files,
`assets/models/peds/ped_index.json` — the peds.

**Ped height (turn 148)**: the model scale is `PedReferenceHeight(type)/(0.422·0.70)`, where the reference is the **mode**
of the type's frame heights from the `sprite_index` table (for `ped_3` = 0.250 cell = standing frame); previously the scale
followed the shape of **the frame drawn at the moment** (0.16–0.34 → scale 0.54–1.15) and was cached per session, so
the character changed size between launches. All pedestrians have type `ped_3` → the same height; `kPlayerScale`
= 1.0 (the player is not smaller than NPCs); guard: log `[render3d] ped scale off` when the body falls outside 0.30–0.45
cell.

**Ped look cache and skin match (turn 585).** `sPedLooks` is a `std::unordered_map<int, PedLook>` (cleared in
`ResetLevel`), replacing the fixed 32 entries whose overflow re-scanned and re-logged the sprite every frame.
`SamplePedFamily` treats neighbouring `ChromaBucket`s (±1 on each axis, `SameChromaFamily`) as one family so
palette shading on a boundary does not split a shirt's main colour. Skin is measured from the face band first
(whole-box fallback) and the cloth/arm bands compare against that tone's channel ratios (`MatchesSkin`:
green/red, blue/green, luminance 0.38..2.4×) instead of the generic tan test, which no longer drops peach/orange
shirts or turns their arms bare; the dead `pTexture = pTexture` retry was removed.

**Ped hairstyles (turn 147, extended in turn 151)**: the model carries 9 styles, one material each `ped_hair_0..8` —
0 short, 1 long, 2 cap, 3 buzz cut, 4 afro, 5 ponytail, 6 mohawk, 7 knitted cap (watch cap), 8 fringe/mop.
The renderer draws only the one the instance was given (`mHair`, `frame3d.cpp` hashes it from the sprite address,
`REG2_3D_PLAYERHAIR=<0..8>` for the player; the player defaults to **3**, the buzz cut, turn 728). The buzz cap has
nine rows (seven since turn 728, nine since turn 734) and k 1.036→1.074: at five rows and k 1.026 the crown's own
curve sat outside the straight quads between two rows and diamond patches of scalp came through the hair. The ped's slot colours are **toned down** relative to
the sprite palette (pulling to luminance: shirt/pants/sleeve 0.42, shoes 0.50, skin 0.82, hair 0.90, ×0.94
brightness; `REG2_3D_PEDMUTE=<0..1>`, 1 = palette unchanged) — see `models3d_draw.cpp`. When the ped's sprite has no
skin colour in its palette (grey, washed-out sprites), `SamplePedColours` gives a fixed flesh **0.65 / 0.44 /
0.31** (turn 204) — previously a grey fallback remained and the face was grey.

**Ped model resolution and shading (turn 734).** `build_ped.py` after the review of the ped pack:
- the head shells are **28 sides** (`build_face`, `build_cranium`; were 14, i.e. 7 vertices across the front half, so
  `sculpt_offset`'s eye socket, brow ridge and cheekbones landed between vertices) and carry two extra cranium rings
  (`+0.0005` the socket floor, `+0.0055` the upper rim under the brow) and one extra face ring (`-0.0190`, the hollow
  under the cheekbone) — all on the old linear sections, so the skull's outline is unchanged and only the sculpt is
  sampled finer. `hair_cap`: 28 sides, 7 rows (buzz cut 9), `comb_n` 6..8, `rip_n` 6..8, plus a **tuck ring** under
  the hairline (`k` 0.985, `out` 0, same height as the edge) — the cap was an open shell standing a few millimetres
  off the forehead with its cut edge floating free;
- the **face/cranium seam** (the three face shells' top rings against the cranium's first ring, all at `CRANIUM[0]`,
  `y = h0 - 0.0120`): the vertices cannot be shared (the renderer picks the face shape by material, `ped_skin_f0..2`
  against `ped_skin`), so each side averaged only its own faces and drew a crease across the cheeks and the temples.
  `seam_normals()` writes **custom split normals**: one shared vector for every seam vertex of all three face shells
  and the cranium (the sum of their vertex normals), applied with `me.normals_split_custom_set` (zero vectors for
  every other loop — `export_apply` and the glTF exporter both carry them: the seam normals of the primitives now
  agree to 0.01°, 3–13° apart before);
- **`box()`** (vest pouches, cargo pockets, holster, buckle, belt loops, collar points, zip pull, pocket flap, laces;
  18 call sites) is a superelliptic slab now — 12 sides, `power` 4 (a chamfered plan) swept in four rings with the
  top and bottom edges chamfered by 0.35 of the smaller half size, smooth shaded — instead of an 8-vertex flat-shaded
  box (24 loose vertices per slab);
- the **wristwatch face** sat at `x = 0.0116·girth` from the model's centre line instead of `wr[0] + 0.0116·girth`
  and hung inside the belly (the strap was always on the Hand joint); it rides the wrist now;
- the **sole** was one `box()` weighted rigidly to `Foot` while the shoe's upper blends a third of the ball into
  `Toe`, so the slab poked out of the toe on toe-off: it is a 6-station loft along the foot following the boot's own
  underside (`boot_bottom(z)` from `shoe()`'s three rings; heel → arch → ball → toe, the tip turned up 1.1 mm, the
  heel back rounded) with the same Foot/Toe weights as the upper, 4 mm thick, its top 0.4 mm inside the upper;
- `MATERIAL_PBR` gives the 54 materials real metallic/roughness values (eye 0.10, skin 0.55, hair 0.62, leather
  jacket/holster 0.38, boots 0.42, buckle 0.85/0.24, zip 0.82/0.26, watch face 0.80/0.20 — the rest cloth 0.80)
  **for the Blender viewport only**: the renderer reads a ped's colour from its look (`ped_looks.hpp`) and its
  highlight from its own `uSpecStrength`/`uShininess` table, never the GLB's PBR.
Ped GLBs 17 024 → 23 436 tris, 59 primitives unchanged; `110 models, 476 837 triangles, 0 failed` in the hidden test.

**Ped face and clothing (turn 151)**: the skull is a stack of elliptical cross-sections (`head_shell`, narrow at the front, deep
front-to-back), on it: an eyeball with iris and pupil under an eyelid, a brow, a nose as a loft from base to nostrils, lips with a dark mouth line, ears. Materials the sprite palette does not have are **shades** of the slots it does have (the renderer computes them in `models3d_draw.cpp`, so they follow that specific ped): `ped_lip` = skin darkened and shifted toward
red, `ped_iris` = hair colour, `ped_sole` = shoe darkened ×0.45, `ped_buckle` = brass (fixed). Clothing:
collar (a `hood()` arc open at the front) with two ends, a placket with four buttons, belt buckle, sleeve
cuffs, rolled-up trouser legs, soles. Hair is a `hood()` over the skull cross-section (`hair_ring(y, k)` = `skull_at(y)` × k):
`t0` per ring is the hairline, and the default `t1 = 2π − t0` (a symmetric line; the constant `t1 = 5.38` left the hair
open on one side).

**Three face shapes (turn 152)**: the model carries three heads differing in **jaw, chin, nose and lips** —
`ped_skin_f0..2` + `ped_lip_f0..2` + `ped_seam_f0..2` (0 base, 1 square jaw/flat chin/wider and shorter nose, 2 long
narrow face/longer chin/longer narrower nose). The skull from the hairline (`-0.012`) up is **shared** across
all three, so the 9 hairstyles and 4 beards fit each of them: `hair_ring()` takes `skull_at_widest(y)` (the widest
of the three), so the hair does not enter the square jaw. Eyes, brows and ears are shared too. Renderer: `PedPartOf()`
reads the `_f<N>` suffix and `PedWears` skips shapes the instance does not wear (`mFace`; `frame3d.cpp` takes `(hash >> 21) % 3`,
the player is 0 by default, `REG2_3D_PLAYERFACE=<0..2>`). Skin and lip colour come from the ped's slots as before (`ped_skin` /
`ped_lip` in the name).
**Ped beards (turn 151, stubble turn 728, per face turn 796)**: five beard variants (0 shaved, 1 moustache,
2 goatee, 3 full beard, 4 stubble), hidden the same way as hairstyles (`mBeard`; `frame3d.cpp` takes the same sprite
address hash deeper — half the peds have no beard, the rest one of the four, `REG2_3D_PLAYERBEARD=<0..4>` for the
player, default **4**; the player's face shape default is **1**, square jaw, `REG2_3D_PLAYERFACE=<0..7>`). Every
beard but the shaved jaw has one material per face shape, `ped_beard_1..4_f0..7`, built on that face's own skull
sections 0.5 mm off the skin for the stubble and 1.2–1.5 mm for the beards, with the beard line on that face's own
mouth corner; the renderer's `_f` filter draws the one of the face the body wears. The colour is that ped's hair
(`ped_beard` in `models3d_draw.cpp` = slot `ped_hair` × 0,92) — except the stubble, which is shaded as a shadow:
`0.60·skin + 0.26·hair`.

**Ped builder fixes (turn 577).** `build_ped.py` builds the rig from `p(name)` so the bones scale with `height_scale`
(0.97 / 1.03 builds), scales the collar points / placket / buttons / vest webbing heights the same way, computes
`hair_tuft()` normals in game space (mohawk spikes), caps `trouser_shell`'s crotch weights at four bones, paints the
pupils with their own dark `ped_pupil` material, shares one 14-sided cranium shell in `ped_skin` above the hairline
(each `ped_skin_f0..2` is only the lower face), uses 14-sided × 5-row hair caps, one jittered `hair_blob` dome for
the afro (shrunk: centre `h0+0.0335`, radius 0.0315, cap `k_top` 1.160), one loft per limb shoulder-to-wrist /
hip-to-ankle and a 3-section 6-sided shoe loft. A ped is **13 796** tris (was 17 418), 46 primitives with the new
`ped_pupil` slot. The collar points take `torso_weights(collar_y)` (turn 581), not a rigid `Chest`. `modelsheet.py` now filters ped variants the way the renderer does (default hair 0, beard 0,
face 0, plain long sleeves/low shoes): `--ped-hair 0..8`, `--ped-beard 0..4`, `--ped-face 0..2`,
`--ped-outfit <bitfield>` (256 jacket, 512 rolled sleeves, 1024 watch added in turn 728), `--all-ped-variants` (the
old union of all styles). After turn 728 the model carries **17 024** tris in 59 primitives (the leather jacket with
its two sleeve cuts, the zip and chest pocket, the crew-neck band, the watch and the per-face stubble): the hero
look draws 8 818 of them.

### Model viewer and analysis (`tools/models/modelsheet.py`)

Models are viewed **outside the game**: a numpy rasteriser draws 12 views (8 rotations + top/bottom/front/side) into a sheet,
and `report.json` collects the measurements. Faster and repeatable than screenshots from the game, it also works without GTA2 data.

```sh
python3 tools/models/modelsheet.py --models "$GTA2_DIR/addons/models" --out dumped/model-views/rnc2 \
    --cars assets/specs/cars/cars.json --atlases "$GTA2_DIR/addons/atlases"       # --only 0,30,car_060
```

What it counts: triangles/vertices, dimensions in cells, material share, degenerate triangles, **edges used
once** (holes in the mesh) and >2 times, **inverted winding** relative to normals (invisible without backface culling,
but breaks shadows), whether UVs are laid out or not, and for cars — **top-view silhouette IoU** against the sprite.
Output: `views_<model>.png` (sheet per model), `sheet_all.png` (one view of each model), `report.json`.

With `--cars`/`--atlases` a **`views_<model>_tex.png` is also produced: the same 12 views with the in-game texture applied to the
model** — with the same plan projection the renderer does (`models3d_draw.cpp`: `PlanUv`/`PlanRimUv`; in the tool
`SpritePainter`): the top reads the sprite as a plan (x across, z along), sides — the sprite's outer columns, front and rear —
the first and last row. So the shape is evaluated with its own art on it, without launching the game (the side band in the
renderer is approximated here by the sprite's columns/rows alone — for judging the silhouette and where windows and
lamps land, not to be a second renderer implementation).

Two switches for evaluating cars without the game:
- `--plan` — `plan_<model>.png`: the model's top-view silhouette overlaid on the sprite art (green = matches,
  red = model only, blue = sprite only). The contour is built **from this mask first**, only then are
  heights used; red/blue bands immediately tell where the body is too narrow/too long or has the wrong shape.
- `--doors` — `views_<model>_doors.png`: doors rotated the way the renderer rotates them (`open_doors()`: the hinge is
  the panel's outer wall, `z` from `extras.hinge`, rotation `otwarcie × strona × 1,30 rad`, slot on the car's side), so
  you can see whether the door glass (`car_glass_door_<n>`) goes together with the paint (`car_paint_door_<n>`) and whether the leaves do not
  enter the bodywork. In `report.json`: `door_materials`, `door_glass_materials`, `doors_opened` (hinge of each
  leaf).
- `--hide <nazwa,...>` — leaves in the views only materials without the given name fragments (a ped has 9 hairstyles
  `ped_hair_0..8`, so `--hide ped_hair_1,ped_hair_2,...` shows one).
- **Ped variants (turn 577):** a ped sheet filters like the renderer — one hair, one beard, one face, outfit bits:
  `--ped-hair 0..8` (default 0), `--ped-beard 0..3` (0), `--ped-face 0..2` (0), `--ped-outfit <bits>` (0: long
  sleeves, low shoes; 1 short sleeves, 2 bare arms, 4 vest, 8 gloves, 16 duty belt, 32 boots, 64 cargo pants,
  128 helmet) and `--all-ped-variants` for the union of every style the old preview drew.

The silhouette for comparison (`sprite_art`): bbox by alpha **≥ 128** — the game treats < 0x80 as transparent (`SpritePixel`),
and the sprite has its own soft shadow around the car (alpha 2..54, RGB 0). The same threshold is in `tools/atlas/atlas.py art_box`, from which
`cars.py` computes `art_px`/`cells_per_px`, so the model and the renderer's `uPlanRect` share one frame. **Z axis**: the art has
the first row = rear of the car, the model has the front at −z (renderer: `v = 0.5 − z/length`), so `plan_overlay` draws z from the bottom
— without that the comparison was mirrored along the car and the van's waist "was at the back".

### CodeGraph — symbol index for finding code without grepping

`codegraph` (https://github.com/colbymchenry/codegraph) indexes the C++ and Python sources into a local knowledge
graph (`.codegraph/`, git-ignored; built once with `codegraph init`, kept fresh by the watcher or `codegraph sync`).
The workspace MCP server entry is in `.vscode/mcp.json`, so Copilot Chat in VS Code gets `codegraph_explore` /
`codegraph_node` / `codegraph_callers` automatically after a restart; the same questions work from a shell:

```sh
codegraph explore "AddCraneArt crane mast"      # relevant symbols, call paths and source in one shot
codegraph query build_cabbox                     # find a symbol by name
codegraph callers AddCraneArt                    # who calls it
codegraph node AnalyzeCarSpritePaint             # one symbol's source plus its callers/callees
codegraph impact port/3D/models3d_draw.cpp     # what a change touches
codegraph status                                 # index stats (files, nodes, edges)
```

If the index is stale or the `.codegraph/` folder was removed, run `codegraph index` in the repo root.

### Windowless tests and in-game screenshots

The game can take **its own frame screenshot** — no need to take a desktop print-screen:

```powershell
$env:REG2_3D_TPP="1"; $env:REG2_3D_HIDDEN="1"; $env:REG2_3D_MAXFRAMES="240"
$env:REG2_3D_FULLSHOT="D:\zrzuty\tpp.png"; $env:REG2_3D_FULLSHOT_FRAME="120"
$env:SDL_AUDIODRIVER="dummy"; $env:GTA2_NO_MESSAGEBOX="1"
.\reG23D.exe
```

The screenshot is read from **the renderer's own target** (`mFbo`, `mTargetW×mTargetH`) right after `EndScene`, i.e. it contains
exactly what the game composed: 3D lighting, sky and HUD. A path ending in `.png` is saved straight away as PNG (zlib),
another — in `RGBA` format for `tools/audit/rgba_to_png.py`. `REG2_3D_HIDDEN` leaves the window hidden, so the run does not
require a screen or a click.


The `reG2-3d.log` log reports **the keys the game actually listens to**:

```
[render3d] drive keys: forward 0xC8 back 0xD0 left 0xCB right 0xCD   (DIK_UP/DOWN/LEFT/RIGHT)
[render3d] drive alt keys: forward 0x11 back 0x1F left 0x1E right 0x20   (W/S/A/D)
```

If `left`/`right` are swapped, fix `gta2_registry.ini`, section
`[HKLM\SOFTWARE\DMA Design Ltd\GTA2\Control]`. The steering swap in the 3D view (`port_SteerDik`/`SteerControl`)
has been removed: it existed only because the 3D camera built the `right` vector backwards and the image was mirrored
(see `BuildCamera`).
| `REG2_3D_NORIM=1` | no rim strip on the sides of cars — sides sampled from the plan, for comparison |
| `REG2_3D_TESTCAR=<numer>` | with `REG2_3D_TESTMODEL=1`: holds in front of the camera the model of **the car with that number** (the `TESTMODEL` index is `readdir` order, not the car number) |
| `REG2_3D_TESTDIST=<cells>` | with `REG2_3D_TESTMODEL`: how far in front of the camera the test model stands (default 1,6) |
| `REG2_3D_TESTDAMAGE=<0..1>` | with `REG2_3D_TESTMODEL=<car>`: dents, soot and cracked glass on the test model |
| `REG2_3D_TESTWRECK=1` | with `REG2_3D_TESTMODEL=<car>`: the wreck pose — the burnt-out body sits on its springs |
| `REG2_3D_TESTPOSE=<1..3>[,<t>]` | with `REG2_3D_TESTMODEL=<ped>`: the game's car poses at frame progress `t` — `1` getting in/carjacking, `2` getting out, `3` pulled out through the window; `REG2_3D_TESTPOSE=4` the electrocuted body shaking; `REG2_3D_TESTPOSE=5,<t>` a body falling through the air (t 0..1 through its 17 frames) |
| `REG2_3D_TESTMODEL=<n>` | holds a single model (index from `addons/models/index.json`) 1,6 cells in front of the camera — checking an individual file |
| `REG2_3D_TESTSKIN=<i>` | with `REG2_3D_TESTMODEL=<car>`: gives the model the sprite with index `i` (`car_2`, palette 2) — the model is evaluated together with its own texture, without looking for the car in the city. The four colours come from that sprite the way a live car's do (`ReadCarLook`, turn 301), so the lacquer matches the art; without a skin the fixed `kTestCar` colours are used |
| `REG2_3D_TESTSKINREMAP=<n>` | with `REG2_3D_TESTSKIN`: the sprite in that remap variant (`CarRemapTextures.GetRemappedTexture(i, n)`) instead of remap 0 — the recoloured art the game hands a live car of the type, so the analyser is tested on the palette the game really uses (turn 388) |
| `REG2_3D_CARPAINTDBG2=1` | with `REG2_3D_CARPAINTDBG=1`: also logs the per-row glass maps the roof band is found from — `rows` is the old chroma rule, `model` the classifier's glass labels (turn 388) |
| `REG2_3D_SPRITEBANDS=1` | prints the sprite size and the measured edge bands (`rim N cols, end rear/front`) — where the shader gets the band height on the side |
| `REG2_3D_PEDSYNC=1` | logs the numbers the pedestrian model is drawn from (position, `mRotation` in degrees and as `sin/cos`, scale, walk phase and amplitude) — comparison with what top-down draws |
| `REG2_3D_TESTWALK=<faza>` | with `REG2_3D_TESTMODEL=<ped>`: holds the model at the given walk phase (full amplitude) — cycle preview |
| `REG2_3D_TESTPED=<remap>` | with `REG2_3D_TESTMODEL=<ped>`: dresses the model in the colours of the pedestrian with that remap (`ped_remaps_4`, frame 0) — sampled by the same code as pedestrians in the game |
| `REG2_3D_TESTJUMP=<0..1>` | with `REG2_3D_TESTMODEL=<ped>`: holds the model in the jump pose (0 — feet on the ground, 1 — landing) |
| `REG2_3D_TESTVAULT=1` | with `REG2_3D_TESTJUMP`: vault over a vehicle (legs to the side, hand on the bonnet) instead of the regular one |
| `REG2_3D_TESTWEAPON=<0\|1\|2\|3>` | with `REG2_3D_TESTMODEL=<ped>`: armed pose — `1` one-handed gun (pistol, shocker, baton), `2` two-handed (smg, silenced smg, shotgun, rocket launcher, flamethrower, dual pistol), `3` thrown (molotov/grenade) |
| `REG2_3D_TESTWEAPONMODEL=<0..10>` | with `REG2_3D_TESTWEAPON`: which weapon model the test body holds — the game `weapon_type` (0 pistol, 1 smg, 2 rocket launcher, 3 shocker, 4 molotov, 5 grenade, 6 shotgun, 7 electro baton, 8 flamethrower, 9 silenced smg, 10 dual pistol) |
| `REG2_3D_TESTMUZZLE=1` | with `REG2_3D_TESTMODEL=<ped>` and `REG2_3D_TESTWEAPONMODEL`: draws the shot flash at the muzzle the renderer records for the test body (`PedMuzzle`) — the placement a real shot takes |
| `REG2_3D_TESTSMOKE=<0..1>` | with `REG2_3D_TESTMODEL=<ped>`: poses the test body as a smoker at that smoke value (1 = the cigarette at the lips, the cigarette visible) |
| `REG2_3D_TESTATTACK=1` | with `REG2_3D_TESTWEAPON`: arms stretched out to fire (what the game does in `bAttacking`) |
| `REG2_3D_TESTPUNCH=<0..1>` | with `REG2_3D_TESTMODEL=<ped>`: punch/throw frame progress (`Punching_4`), `-1` = no punch |
| `REG2_3D_TESTRECOIL=<0..1>` | with `REG2_3D_TESTWEAPON`: shot recoil (bends the elbows and pulls the shoulder back) |
| `REG2_3D_TESTDOORS=<0..1>` | with `REG2_3D_TESTCAR`: opens the test model's doors by that fraction (0 — closed, 1 — fully open) |
| `REG2_3D_TESTDOORIDX=<0..3>` | with `REG2_3D_TESTDOORS`: opens only that one door (preview of a single leaf) |
| `REG2_3D_TESTHAIR=<0..8>` | with `REG2_3D_TESTMODEL=<ped>`: which model hairstyle (0 short, 1 long, 2 cap, 3 buzz cut, 4 afro, 5 ponytail, 6 mohawk, 7 watch cap, 8 fringe) |
| `REG2_3D_TESTBEARD=<0..4>` | with `REG2_3D_TESTMODEL=<ped>`: which beard (0 shaved, 1 moustache, 2 goatee, 3 full beard, 4 stubble) |
| `REG2_3D_TESTFACE=<0..2>` | with `REG2_3D_TESTMODEL=<ped>`: which face shape (0 oval, 1 square jaw, 2 long narrow) |
| `REG2_3D_PLAYERHAIR=<0..8>` | player's hairstyle (default 3 = buzz cut, the reference sheet; pedestrians pick from 9 sprite-address daughters) |
| `REG2_3D_PLAYERBEARD=<0..4>` | player's beard (default 4 = stubble; pedestrians: half without beard, the rest moustache/goatee/beard/stubble) |
| `REG2_3D_PLAYERFACE=<0..2>` | player's face shape (default 1 = square jaw; 0 oval, 2 long narrow; pedestrians pick from three) |
| `REG2_3D_PEDMUTE=<0..1>` | ped colour saturation: by default per slot (0,42-0,90), `1` = sprite palette unchanged, `0` = greyscale |
| `REG2_3D_SOUNDDBG=1` | `[sound3d]` log every 60 frames: listener = TPP camera (rel, height above the listener's plane, fwd, up), the state of the 3D sound option and whether the spatial listener is active (`spatial`) |
| `REG2_3D_PEDSCALEDBG=1` | `[pedscale]` log: reference height of each sprite type and heights of frames 0..39 (where the ped scale comes from) |
| `REG2_3D_TILESHOT=<tile,...>` | dump of tile art to PPM (`tile_NNN.ppm` in the data directory) — "why does this tile look like that" from an image, not from a screenshot |
| `REG2_3D_FOLIAGEDBG=1` | `[render3d] foliage tile N: X/Y opaque, rgb R G B` for every map tile the foliage rule accepts (the tree-model tiles of the loaded district, with its coverage and mean palette colour) |
| `REG2_3D_HUDSTYLE=<0\|1>` | measurement override of HUD STYLE: `1` (or `new`) the GTA San Andreas style HUD, `0` the classic one |
| `REG2_3D_API=<port>` | command socket on 127.0.0.1:<port> — a script controls the running game: teleport, camera, view, screenshot. Full command description and Python client: [TEST-API.md](./TEST-API.md) |
| `REG2_3D_GROUNDDBG=x0,y0,x1,y1` | for each cell: highest block, ground height from the game (`FindGroundZForCoord`) and the slope-table entry of that block — "is this wall maybe standing under a ramp" settled with numbers |
| `REG2_3D_WALLDBG=x0,y0,x1,y1` | for each patch-key wall: word, tile, mode, slope, `captured`/`covered`/`after-before` — whether the game drew it and whether the bake adds it |
| `REG2_3D_NOLAMPSHADOW=1` | without the lamp shadow pass (only the sun shadow remains) |
| `REG2_3D_LAMPSHADOWVIEW=<1\|2>` | preview: `1` — sum of shadow terms of all lamp slots (0 shadow, 1 light), `2` — depth of slot 0 |
| `REG2_3D_LAMPSHADOWDBG=1` | prints active lamp shadow slots (position, range, beam) when the selection changes and every second |
| `REG2_3D_LAMPSHADOWSHOT=<plik.pgm>` | saves the depth map of lamp slot 0 |
| `REG2_3D_NOLAMPVIEWCULL=1` | A/B: without skipping lamp slots outside the camera view |
| `REG2_3D_NOLAMPSHADOWCACHE=1` | A/B: without the lamp shadow tile cache (every active slot drawn every frame) |
| `REG2_3D_BEAMSHADOW=<0\|1>` | turn 864: a car's beam light (headlight, brake light) gets a lamp shadow tile again — the perspective cone from the lamp along the beam (`BeginLampShadows` in `pass3d.cpp`; turn 186 had taken the beams out of the atlas as the suspected source of the amdgpu ring timeout, whose real cause was the non-uniform derivative fixed in turn 185). Capped at **2** nearest beams within **14** cells of the character (`kBeamShadowSlots`, `kBeamShadowReach`), `tan` 1.8 instead of 2.4, seats behind the point lamps (the 16-slot atlas holds 14 street lamps beside the beams). `0` = beams never take a slot, for an A/B. Measured at the night traffic street (bil, 50,95): lamp shadows 0.70 → 0.95–1.02 ms of CPU command time (+0.27 ms a frame), fps 144 with and without |
| `REG2_3D_HEADLAMPDBG=1` | turn 864: every 60th beam light asks `PortModels3DDraw::HeadlampNear` — logs `[headlampdbg] beam at X Y: matched/no lamp (nearest D cells, instances N, z Z)`, i.e. whether the beam's height was lifted to the car model's lamp lens and how far the nearest lit lamp is. Turn 869: `HeadlampNear(x, y, maxDist, &z, &lampX, &lampY, &bodyAhead)` also returns the lens's own ground position and how far the body reaches past it, and the line reads `light X Y -> X Y (lamp X Y, nose N ahead, pushed D, z Z)` — the light's source moved out in front of the nose by `kHeadlampClear` (0.10 cells) so the body cannot shadow its own beam |
| `REG2_3D_LAMPVIEWDBG=1` | `[lampview] slots drawn N skipped M` log every 60 frames: how many lamp slots were drawn in the frame |
| `REG2_3D_RENDERSCALE=<0.25..1>` | the 3D target's size as a fraction of the game frame (turn 277; default **1**, Android **0.4** since turn 694): the world/model/post fragments are the 3D pass's fill cost, a phone renders it smaller and Compose stretches it into the frame — the HUD and the 2D view stay full size. Since turn 694 Android adapts the scale at run time between 0.2 (`REG2_3D_RENDERSCALE_MIN`) and 0.5 from the frame period, dropping straight to the minimum on a very slow device; setting `REG2_3D_RENDERSCALE` pins the scale and turns the adaptation off (`REG2_3D_ADAPT=0/1` forces it off/on) |
| `REG2_3D_SHADOWSIZE=<512..8192>` | the sun's far shadow map (default **8192**, Android **1024**; a 4096 map is 67 MB and every 4-cell move of the character redraws all of it). Turn 343: the size follows the shadow box `SetShadowExtent` asked for — the top-down view's 32-cell box gets 1024 (same texel density as 8192 across the 3D view's 280 cells) |
| `REG2_3D_NEARSHADOWSIZE=<256..8192>` | the near cascade's map (default **8192**, Android **512**) |
| `REG2_3D_LAMPSHADOWSIZE=<128..2048>` | one cell of the 4x4 lamp shadow atlas (default **1024**, Android **256**) |
| `REG2_3D_SHADOWSNAP=<cells>` | how far the character moves before the far shadow box is redrawn (default **4**, Android **16**) |
| `REG2_3D_3DSHADOWS=<0\|1>` | turn 694: the sun and lamp shadow passes and their shader taps; default **1** on a desktop, **0** on Android (the low profile runs without shadows). `REG2_3D_NOSHADOWS=1` still forces them off, `REG2_3D_NOLAMPSHADOW=1` only the lamps |
| `REG2_3D_PCF=<1..3>` | the sun shadow's kernel radius: 2 = 5x5 taps (default desktop), 1 = 3x3 (Android); both views use the same kernel (`PortScene::WithCore`) |
| `REG2_3D_CLOUDSHADOW=<0\|1>` | whether the clouds throw their shadow on the ground (default 1, Android 0 — it is three octaves of noise for every sunlit pixel) |
| `REG2_3D_SKYSTEPS=<1..16>`, `REG2_3D_SKYOCT=<1..5>` | the sky's cloud march: steps through the slab and noise octaves per step (default **16 / 5** since turn 748, was 10 / 5; Android **2 / 2** since turn 694) — the most expensive shader in the 3D view |
| `REG2_3D_LOW=<0\|1>` | turn 694: the Android low-profile 3D shaders (`REG2_LOW` in `port/3D/shader/*.glsl`): no sun-shadow taps, tile bump/parallax, AO lookups, water wave layers, lamp/glass/metal specular or the model shader's procedural detail and rim averaging; default **1** on Android, 0 on a desktop (`1` there for an A/B). Set `REG2_3D_LOW=0` on Android to compile the full shaders |
| `REG2_3D_TREEREACH=<cells>` | turn 694: foliage models (`tree_`, `bush_`) are drawn only within this many cells in the colour pass; default **90** on Android (turn 694), 0 (no limit) on a desktop. `0` disables the cut on Android |
| `REG2_3D_CLUSTER=<cells>` | turn 773: the world batch clustering in cells per side (one batch per tile texture per cluster). Default **32**, Android **64** (fewer draw calls: 9 866 -> 5 178 batches; 1 895 -> 884 drawn at TPP) |
| `REG2_3D_WORLDFAR=<cells>` | turn 773: the reach of the visible world passes in cells (0 = the whole 220-cell view). Default 0, Android **120**: a batch whose box's nearest point is past it is dropped, and `SceneFog` fades into the sky colour between 0.8x and 1.0x the reach (`uFogFar`) so nothing pops |
| `REG2_3D_MODELREACH=<cells>` | turn 773: every model (not only foliage) drawn only within this many cells in the colour pass; Android **100**, desktop 0 (no limit). Sits just past the fog cut 0.8 x 120 = 96 |
| `REG2_3D_ADAPT_HI=<ms>`, `REG2_3D_ADAPT_LO=<ms>` | turn 773: the adaptive render scale's water marks — above HI the target shrinks, below LO it grows after two calm windows, aiming between them. Desktop 22/16, Android **32/24** (aim 26 ms, a 30 fps window; was 22/16) |
| `REG2_3D_SHARPEN=<0..1>` | turn 773: the unsharp mask of the upscale in `present.frag.glsl` (4 neighbour taps); default `(1 - render scale) * 1.5` capped at 1 on Android when the target is smaller than the frame, 0 on a desktop (0 = plain bilinear blit, also on the Vulkan capture path) |
| `REG2_3D_POST=<0\|1>` | the post pass (depth of field, motion blur, god rays, lens flare): on by default, **off on Android** (turn 277); `REG2_3D_NOPOST=1` still turns it off anywhere |
| `REG2_3D_BLOOM=<f>` | turn 586: override of the post pass's bloom strength (default: the BLOOM option's level × 0.22 — ENHANCED = 2 → 0.44; 0 = off, also skips the 16 taps). Read every frame, so the API `env` command can A/B it in one process |
| `REG2_3D_TONEMAP=<0\|1>` | turn 760: the highlight roll-off over the finished picture of both renderers (`PostHighlightRolloff` in `post.frag.glsl`: a hue-preserving shoulder above 0.86, 1.0 → 0.95). Default **1**, `0` leaves the old per-channel clamp. Read every frame, so the API `env` flips it in one process |
| `REG2_3D_FXAA=<0\|1>` | turn 586: override of the post pass's FXAA (default: on when the ANTI-ALIASING option has any sample count above 1). Read every frame |
| `REG2_3D_SOFTFX=<f>` | turn 593: soft particles — the fade distance in cells of the port's effect quads (smoke, fire, sparks, water) against the scene depth (default **0.35**, **0 on Android** since turn 883 — no per-frame depth blit of the 3D target, no depth sample in the effect fragments; `REG2_3D_SOFTFX=0.35` brings the fade back). Read every frame; off in the mirror pass either way |
| `REG2_3D_MESHLOD=<cells>` | turn 883: far mesh LOD — past this distance the colour pass draws only the meshes holding at least 1/8 of the model's largest mesh (Android **20**, desktop 0 = off); `REG2_3D_MESHDBG=1` dumps each model's meshes and materials |
| `REG2_3D_FXREACH=<cells>`, `REG2_3D_FXCOUNT=<n>` | turn 883: effect-quad budget — quads beyond the reach from the eye are skipped and at most n are drawn a frame (Android **60 / 900**, desktop 0 / 4096 = the buffer cap) |
| `REG2_3D_PUDDLEREFLECT=<0\|1>` | turn 597: overrides the puddle case of the mirror pass (default: on, a wet frame with no water on screen renders the mirror across the street plane for the puddles). Read every frame |
| `REG2_3D_LIGHTSHAFT=<f>` | turn 605: the night air's light — a soft additive quad per kept frame light: a cone along a beam (turn 654: sized to the pool the shader lights, 0.75 × 0.30 of the light's range, and turned in the camera plane by its angle — the vertex stage only rotated effect quads when looking straight down before, so a headlight's cone lay along the screen's x axis) and, only with `REG2_3D_LIGHTHALO=1`, a halo at every lamp/neon (a headlight's bulb). 0 off, a number scales the strength (default 1); modern lighting, third-person view only; read every frame. `REG2_3D_LIGHTSHAFTDBG=1` logs the counts. Turn 864: the cone's centre z is the light's own z plus 0.02 (a beam light sits at the car's lamp lens — `GatherFrameLights` lifts it from the ground z to `Model::mLampFront`/`mLampRear`, see `HeadlampNear`), and the quad's height follows the lamp: `wide = 2·lampAbove·mist` (lampAbove = light z − `LampGroundZ`), so the glow spans from the road to twice the lamp height instead of the flat 0.30·range + 0.30 cells that was taller than a low car's whole body — the cone no longer hangs above the bonnet; `REG2_3D_LIGHTSHAFTDBG=1` also logs the first two cones' z, height over the road, length and width |
| `REG2_3D_LIGHTHALO=<0\|1>` | turn 654: the round halo quad at a lamp's head (`EmitLightShafts`, effect slot 11). **0** (default) — the halos read as blobs hanging over every lamp; 1 puts them back (the beam cones stay either way) |
| `REG2_3D_SUBMIT3D=<0\|1>` | turn 609: whether the 3D view submits the port's own lights itself (headlights, brake lights, fires, explosions, muzzle flashes) — they were submitted only from the skipped 2D draw. Default on; `0` = the level's grid lights and neon only (the old picture). Read every frame |
| `REG2_3D_PARTICLES=<0\|1>` | turn 619: the shared effect particle layer's top-down picture (`PortParticles`, `port/src/particles.cpp`) — a particle emitted as one world-space quad is an effect quad in the 3D views and a screen quad of the same shared texture (`port_DrawParticles`, slots 6..17) in the classic top-down view; since turn 637 the modules migrated onto it (`fire_smoke`, `gun_fx`, `blastextras`, `weather`'s rain and fog wisps) draw nothing in the classic top-down frame when this is 0. Default on; `0` = the classic view's own paths only (A/B). Read every frame |
| `REG2_3D_TESTPART=1` | turn 619: a row of one quad of every shared effect texture in front of the camera, in whichever view is on — the view-pair check of `PortParticles`; `REG2_3D_PARTDBG=1` prints the classic 2D side's quad counts every 30 layer calls and the 3D side's quads of the previous frame once a second |
| `REG2_3D_VIEWBOX=<cells>` | turn 615: how many cells ahead the game's own 2D view box (`Camera::mViewBounds`) is stretched over the picture in the behind-the-back view, so traffic and pedestrians spawn and despawn at the edge of the 3D view instead of ~7 cells from the camera (each of those despawns left a fading 3D ghost copy — on a ramp a car doubling and rising). Default **18**, `0` = the game's own box (A/B) and its own number of people and cars; the 2D and top-down views and demos are unchanged. Read every frame. `REG2_3D_VIEWDBG=1` prints the box and the model count every 240 frames |
| `REG2_3D_WATERREFLECT=<0\|1>` | the water's planar reflection (a whole second scene): on when water is in view on a desktop, **off on Android** (turn 277) |
| `REG2_3D_DYNLIGHTS=<n>` | how many dynamic lights the world/model shaders hold (multiple of 16; default **256**, Android **16** since turn 694; the driver's `GL_MAX_UNIFORM_BLOCK_SIZE` can lower it further). Turn 276 made the light table a std140 uniform block — as plain uniforms 256 lights were 1024 fragment uniform vectors and the shaders did not link on a phone (224 allowed) |
| `REG2_3D_LAMPSLOTS=<n>` | how many lamp shadow slots a frame fills (default **16**, Android **2** since turn 694). Every active slot is a depth pass over the world and the models, so this is the night frame's cost knob |
| `REG2_3D_VULKAN` | the Vulkan 3D backend (docs-3d/VULKAN-3D.md): measurement override of the **RENDERER** option (Turn 353: the GRAPHICS menu option, registry `port_3d_renderer`; OPENGL by default since turn 366 — at startup a desktop still retains the CPU copy of the world's batches and tile pixels (26 MB) the Vulkan world pass draws from for a live switch). `REG2_3D_VULKAN=0` turns the whole Vulkan path off (GL 3D passes, CPU copies freed after the bake); `REG2_3D_VULKAN=1` forces it on |
| `REG2_3D_VULKANFRAME` | measurement override of the **RENDERER** option: the Vulkan backend draws every 3D frame (the frame path is slower than the GL one on Windows — 47–50 fps of the frame path vs 99–120 fps on the GL path on the RX 9070 XT; the top-down 2D view is upstream GL either way). Since turn 306 it is the only renderer of the 3D picture — `PortPass3D::VulkanOnly()` skips the GL world/models/sky/post/Compose rasterisation while the GL draw loop still feeds the model/sprite/caster capture (measured 8.6 → 3.8 ms of GL work a frame, picture identical to 0.004/255). Takes effect from the frame after the first valid Vulkan shot, so a Vulkan failure falls back to GL for a frame; a machine with no Vulkan device keeps the GL path (`PortVk3D::Init`). `REG2_3D_VULKANFRAME=0` keeps the retention on but renders on GL |
| `REG2_3D_VULKANBOTH=1` | debug: with `REG2_3D_VULKANFRAME=1` keeps the pre-turn-306 behaviour (the GL 3D passes rasterise under the Vulkan picture) — the A/B for "one renderer at a time" |
| `REG2_3D_VKSHARED=0` | switches off the direct way of the finished Vulkan picture to OpenGL (on by default since turn 538): it is copied into a linear exportable image that GL samples, instead of reading the pixels back and uploading them. On Linux GL takes it as an EGL image (`EGL_LINUX_DMA_BUF_EXT`) with Mesa's drivers if the window has an EGL context, as under Wayland; NVIDIA has it only as an external texture, so there the path blocks itself and frames come back by readback. Turn 334 added the Windows side (`VK_KHR_external_memory_win32` opaque HANDLE + `GL_EXT_memory_object_win32`): the export and the import work, but AMD's WGL GL_EXT_memory_object reports zero tiling types and `glTextureStorageMem2DEXT` returns GL_INVALID_OPERATION, so there too frames come back by readback |
| `REG2_3D_VKSHADOWEACH=1` | debug (turn 317): the Vulkan shadow maps (sun far/near and the lamp atlas) are drawn by every shot instead of once per frame — the A/B for the shared shadow maps |
| `REG2_3D_VKNOTEXCACHE=1` | debug (turn 315): the Vulkan model pass re-creates the captured textures every shot instead of keeping one image per captured texture (the A/B for the texture cache) |
| `REG2_3D_VKCASTDBG=1` | debug (turn 315): prints how many of the captured sprite cards and model draws each Vulkan shadow pass draws (0 of 1173 models was the pre-turn-315 bug: the caster group was never set) |
| `REG2_3D_VKCAPDBG=1` | debug (turn 333): per captured frame, the model draws and the milliseconds spent in the capture (`[vkcapture] frame N: D draws, T ms`) — the GL capture loop the frame path feeds in Vulkan-only mode |
| `REG2_3D_GLEXT=1` | debug (turn 334): prints the GL version/renderer and whether the cross-API extensions the Vulkan shared frame needs exist (`GL_EXT_memory_object`, `…_fd`, `…_win32`, `GL_EXT_semaphore…`) |
| `REG2_3D_VKPOSTFLAT=1` | debug (turn 336, kept for the A/B): the Vulkan post set binds the colour image in place of the scene depth (since turn 340 binding 1 is the `R32_SFLOAT` colour attachment written with `gl_FragCoord.z`; the `D32_SFLOAT` depth image is not sampled) |
| `REG2_3D_NOSHADOWMAPS=1` | measurement switch: the shading samples no shadow map (sun far/near and lamp texel sizes are 0) — the shadow-less reference picture; also turns the Vulkan shadow passes off |
| `REG2_3D_NOMODELSHADOW=1` | measurement switch (GL): the sun far/near and lamp depth passes skip the models, so the GL shadow maps hold world casters only — the same casters the Vulkan V3 passes draw (models join with V2) |
| `REG2_3D_VKNOCULL=1` | debug: the Vulkan world pass draws every batch without the view box test (to tell a culling difference from a projection one) |
| `REG2_3D_MODELSHOTDBG=1` | debug: logs what the V2 model capture held (draws, skinned draws, textures) on every `vkmodels` |
| `REG2_3D_MODELSKIPGL=0` | turn 727: in Vulkan-only mode the model/sprite draw loop is only a capture walk and issues **no** GL calls (program, textures, samplers, blend/depth, per-instance uniforms are all skipped; the uniform tracking and draw capture still run). `=0` restores the old walk that made every GL call for an A/B — read per call, so the test API's `env` flips it live |
| `REG2_3D_VKFRAMEDUMP=<prefix>` | turn 727: dumps the Vulkan frame path's own readback (`sVkFramePixels`, the picture the composite receives) as `<prefix>.NNNNN.png` — frame 30 and every 400th after it. Needs `REG2_3D_VKSHARED=0` (the shared dma-buf frame never comes back through the CPU). The way to see the Vulkan picture of an ordinary frame while Open item 41 (`shot` in Vulkan-only mode) is open |
| `REG2_3D_VKLAMPPERIOD=<n>` | turn 739: in Vulkan-only mode a lamp shadow tile whose casters moved is walked (captured) once every `n` frames (default **4**, staggered by slot: `(frame + slot) % n == 0`), so a quarter of the lamp tiles are redrawn a frame instead of all of them; a tile whose light moved is always walked at once and a tile nothing changed in is skipped as before. `=1` walks every due tile every frame (the pre-turn-739 behaviour, read per slot so the test API's `env` flips it live). Night: the reflection shot's shadow GPU stage 2.67 → 2.04 ms |
| `REG2_3D_SHADELO=<0..1>` | sun shape floor: shadow and wall turned away from the sun (default **0,50** by day, 0,82 at night — turn 147 raised the shadow from 0,70); `1.0` = no shape (flat light like in top-down) |
| `REG2_3D_AMBIENTHEMI=<0..3>` | turn 549: the weight of the ambient global illumination (sky irradiance × baked sky visibility on the upper hemisphere, ground bounce on the lower; see the level-ambient row in the shading table). **0** = the flat top-down ambient only, **1** (default) as shipped, up to 3 to compare. Vulkan, and the GL 3D view since turn 767 |
| `REG2_3D_GLVK=<0\|1>` | turn 767: the GL 3D programs take the Vulkan lighting extras — the ambient GI hemisphere with baked sky visibility, the lamps' bounce and shadow fill, the sun's bounce, the soft graded shadows (twice the disk by day), the 0.80 highlight shoulder. Default **1**; `0` is the OpenGL look of turns 293/363/371 (flat ambient, no bounce, step shadows). Read every frame, so the API's `env` flips it in one process; the Vulkan programs and the top-down scene shader are not affected (they fold the weight to 1.0 / 0.0 at compile time) |
| `REG2_3D_OWNLIGHT=<0\|1>` | turn 831, extended turn 851: with MODERN lighting the 3D view's ambient and the top-down scene's `uAmbient` come from our own lighting (`PortDayNight::OwnAmbient`, `day_night3d.cpp`) — the map's own ambient (`MapRenderer::mAmbient`, a script's `SET_AMBIENT`, which is the original renderer's light) is not read at all: white day, the low sun's warm half-light, a cool moonlit night (tints 0.90/0.99/1.18 at night, 1.12/0.99/0.84 at dusk) at our own night level (`REG2_3D_NIGHTAMBIENT`, default **0.30** — close to the level a map without a script starts with and to bil's scripted night; 0.26 −7 %, 0.40 +25 % at the test street). Default **1**; `0` returns the level's ambient for an A/B (`REG2_3D_LIGHTING=classic` keeps the whole original look). Turn 851 also makes the top-down scene shader drop every baked face colour under MODERN lighting (not only the up-facing ones: `gbh_api.cpp` RenderVerts sets `shade = 255` on every tile draw, so `set_shading_lev` walls and the lid light levels are gone from the 2D frame too, as `SceneFaceShade` already did for 3D). Read every frame, so the API's `env` flips `OWNLIGHT` in one process |
| `REG2_3D_NIGHTAMBIENT=<0..1>` | turn 851: our own ambient's night level under MODERN lighting (default **0.30**; 0.02..1 clamp). The day is always 1.0 and the dusk mix is the curve — only the night brightness moves; the map's own ambient is not read while the shader is on (`REG2_3D_OWNLIGHT=0` returns it). Read once at startup |
| `REG2_3D_TILESPEC=<0\|1>` | turn 859: the per-tile specular map (`uTileSpec`, unit 13, `PortTileRelief::Result::mSpec`) in the GL world program (`world3d.cpp` kFS defines `REG2_GL_TILE_SPEC`, split out of `REG2_GL_ENV` in `core.glsl`). Turn 859 also adds specular anti-aliasing to it: `bumpDev` — how far the tile's relief normal turns from the face (`1 - dot(pn, geoN)`, 0 on a flat tile) — scales the gloss down before the shininess is taken (`mix(10, 96, g * (1 - clamp(bumpDev * 6, 0, 0.88)))`), so a bumpy tile's shininess-96 glints read as a broad sheen instead of sub-pixel sparkle that flickers while the camera moves; flat glossy tiles stay sharp, and the env-cube reflection's mip follows through `gloss` in `Shade`. Default **1**; `0` drops the map (the luminance fallback, fixed shininess 24) for an A/B. Read once, when the world program is built |
| `REG2_3D_TILESPEC=<0\|1>` (bake side, turn 884) | the same switch now also gates the *build*: the specular map is not generated or uploaded when the low-profile shaders are compiled (`REG2_LOW`: Android, `REG2_3D_LOW=1`) — those shaders drop every specular term; `1` forces it on the low profile, `0` skips it anywhere |
| `REG2_3D_SHADERCACHE=<0\|1>`, `REG2_3D_SHADERCACHE_DIR=<dir>` | turn 884: the compiled-shader binary cache (`glGetProgramBinary`/`glProgramBinary`, keyed on the sources + header + attribute bindings + driver strings); on by default, the folder is `SDL_GetPrefPath("reG2-3D","shadercache")`. `0` disables, the dir override moves it |
| `REG2_3D_SHADERDBG=1` | turn 884: a `[shader] <tag>: compiled in X ms` / `binary cache hit, loaded in X ms` line per program, and the `[stream] prewarm` line |
| `REG2_3D_PREWARM=<0\|1>` | turn 884: the shader prewarm (`PortStream3D::Prewarm` from `GLRenderer::BeginScene`: the 3D programs and the target are built on the game's first frame instead of the first 3D frame); default on, `0` disables |
| `REG2_3D_SHEETBUDGET=<ms>` | turn 884: the per-frame budget of car-sheet rebuilds (Lanczos + upload + mipmaps, 1-7 ms each); a rebuild past the budget waits for the next frame, the sheet keeps its old texture (`0` = no budget; default 3) |
| `REG2_3D_ENVCUBE=<0\|1>` | turn 859: the environment cube map (`uEnvCube`, unit 14) in the GL world program (`REG2_GL_ENV_CUBE`) — the glossy tiles' sheen in `Shade` and the water's/puddles' sky reflection (`SceneWater`, `world_frag_main.glsl`). Default **1**; `0` returns the analytic sky reflection and drops the tile sheen. Read once, when the world program is built |
| turn 859 — the mirror only when water is on screen, the lamp pool shadows ranked | **`PresentTpp`** (`frame3d.cpp`): (a) the water's planar mirror is rendered only while a water pixel is really on screen — `mirrorSeen = waterShowing || puddleSeen` with `waterShowing = WaterInView() && PortWorld3D::WaterVisible()`; `WaterInView` alone tests the frustum, so a canal behind a row of houses (`[waterdbg] water in view 1 showing 0` at the night street 90,96) used to cost a whole second scene (world + models + sprites) every frame with nothing sampling it (measured: `reflection` 0.8–5.0 → 0.02–0.03 ms of CPU, the frame's passes 10 → 4–5 ms, `present` 10–13 → 4–5 ms); (b) the strobe lamp shadow tiles (`REG2_3D_VKLAMPPERIOD`, default 4) are now **ranked** instead of walked in slot order — the due tiles nearest the character are walked every frame and the rest share the same `ceil(tracked / period)` budget by the frames they have already waited over the distance (`LampShadowTileCache::mFrame`, `[lampview] … drawn D skipped S deferred F budget B tracked T`), because on a slow frame (a shared machine: 17–20 fps) the old fixed order left a moving car's pool shadow up to 3 frames — ~200 ms — behind and then jumped it forward; a moved light's tile still goes at once |
| `REG2_3D_SUNZ=<0..1>` | lowest sun height (sin of elevation), default **0,78** (turn 156; previously 0,35 — with a low sun the whole street lay in shadow and in top-down no shadow was visible); at 0,10 (old) at 18:00 the whole street lay in the buildings' shadow |
| `REG2_3D_LIGHTDBG=1` | prints every second what the 3D shader really gets: sun direction and colour, ambient, `shadeLo`, sky, weather, and (turn 514) the sun box centre/extent, the shadow texel size, the shadow texture name and `uModern` |
| `REG2_3D_SHADOWEXTENT=<cells>` | sun shadow extent: a box of ±N cells around the character (default 280); depth along the sun grows with it (±(N+20)) — one knob for "how far the shadow reaches". In 3D at N > 96 (default) a near cascade of ±48 cells is additionally enabled (see above); at smaller N there is no near cascade |
| `REG2_3D_ARROW_RANGE=<cells>` | in the 3D view: how close to the target the character must be for the target arrow to show (default 30); farther away there is no arrow at all |
| `REG2_3D_ARROWDBG=1` | prints the target arrow state on every change: "7.8 cells away, shown at …", "36.8 cells off … hidden", "behind the camera: hidden", "off the screen …" |
| `REG2_3D_WAYPOINT=x,y` | places the waypoint (the one from the MAP) at that spot — checking the target arrow without clicking on the map (in 3D the arrow then sits on the waypoint, not on a ring around the character) |
| `REG2_3D_WALKTEST=1` | holds DIK_UP (from frame 10) and DIK_LEFT (from 60) and prints every 10 frames `yaw`/`body`/`diff`/`pos` — whether `yaw` holds and the body follows the camera (A/D = strafe) |
| `REG2_3D_STRAFETEST=1` | holds only DIK_LEFT (10–70), then only DIK_DOWN (70–130) and logs `[strafe]` every 10 frames `yaw`/`body`/`pos` — A side-step, S backpedal, without rotating the view |
| `REG2_3D_GIVEWEAPON=<typ>` | harness: from frame 2 gives the player a weapon of the type from `weapon_type` (0 pistol, 1 SMG, 4 molotov, 5 grenade, 8 flamethrower…) with ammo and selects it |
| `REG2_3D_FIRETEST=<on>:<off>` | harness: holds attack (DIK_LCONTROL) from frame `on` to `off` (for molotov/grenade, releasing throws) |
| `REG2_3D_JUMPTEST=<on>:<off>` | harness: presses jump (DIK_SPACE) from frame `on` to `off` |
| `REG2_3D_WPNTEST=1` | `[wpntest]` log every 2 frames: weapon, `attack`, character state/animation/frame, `reload`, `throwCharge`, `top`/`col`/`jumpover`, instance count |
| `REG2_3D_FADEDBG=1` | prints every 40 bodies the instance distance range (`0.9 .. 210.9 cells`); every model is drawn at that full range since turn 271 |
| `REG2_3D_MODELFADE=<seconds>` | car/body model spawn/despawn fade duration in seconds (default 0.35; 0 disables the fade) |
| `REG2_3D_MODELFADEBG=1` | logs every car/body model fade-in and fade-out (`[modelfade]` with the sprite key, model and position) |
| `REG2_3D_SUNDBG=1` | prints the whole day cycle (0–23.5 every 0.5 h): sun direction, colour, ambient and day weight — checking curve continuity |
| `REG2_3D_GAITDBG=1` | counts walking and standing pedestrians in a sample of draws (phase, swing, dt) — checking the gait cycle |
| `REG2_3D_ENTERTEST=1` | taps ENTER every second and logs `inCar` — an attempt at entering a car in a keyless run |
| `REG2_3D_MAPLIGHTS=1` | prints the map light table (`mpLightData`) — entry count, height-above-ground histogram and the first entries |
| `REG2_3D_OBJDBG=1` | prints every kind of object sprite drawn in the 3D view (type, index, size in cells, position) |
| `REG2_3D_LAMPDBG=1` | prints the frame's lights (position, colour, range, ceiling, radius) — this is the game's list from `port_FrameLights`, so you immediately see what shines in both views |
| `REG2_3D_NOPLANTEX=1` | disables the sprite texture on the top surfaces of cars (back to painting with material colours only) |
| `REG2_3D_NOMODELS=1`, `REG2_3D_MODELDBG=1` | world without models; dump of model instances/uniforms/GL errors |

TPP diagnostics also go to the `reG2-3d.log` file in the data directory (next to `reG2.log`): the `view:` line says whether
the view got enabled and whether the world/composition/model are ready (`models N, world 0/1, pass 0/1`).

Known gaps in TPP: no water, no shadows under models and no object/pickup models. The HUD (bars, minimap, clock, cash,
text, pause) is drawn **over** the 3D layer — the 3D pass is composed into the game frame in `Game::Draw`, before the HUD.

## Mouse and TPP camera

The **3D VIEW** option in the GAME menu (ON by default, registry `port_view_3d`) sets starting in the TPP/3D view; `V` toggles
the mode in game and saves the choice to the registry (the menu follows it). In TPP, mouse movement rotates the camera, and the character turns to **the view direction**
(`PortFrame3D::CameraYaw()` = `sYaw`, without any offset), so the crosshair and the view do not
drift apart. Movement keys are in the camera frame: **W** = forward, **S** = backward, **A/D** = side-step
(strafe), not rotation — the body keeps the camera's heading, also in a jump. For tests without a mouse:
`REG2_3D_YAW=<rad>`, `REG2_3D_PITCH=<rad>`, `REG2_3D_CAMDIST=<cells>`.

The framing is as in GTA III: **0,63 cells** behind the back, pitch −0,06 rad, look-at point 0,37 cells above the feet
(chest). The earlier 11 and 6 cells were a bird's-eye view, not TPP — at the map scale (1 cell ≈ 5 m)
6 cells is ~33 m behind the character.

The in-vehicle camera follows the car (`kChaseFollow`): the game drives the car and the view catches up with its heading, so
driving is no longer blind. You can look around with the mouse, and the view returns behind the car by itself.

**On foot the pad's movement stick steers him (turn 859).** While the left stick (or the d-pad) is held, he is walking,
the look input is at rest (no mouse motion, the right stick centred — 0,35 s, `kFootFollowIdle`) and he is not aiming,
the view trails round behind his own facing: `sYaw += diff * (1 - exp(-dt / kFootFollowTau))`, `kFootFollowTau` 0,85 s,
in the on-foot branch of `PresentTpp`'s camera. The stick's frame is the camera's (`twin_stick.cpp`), so holding it left
keeps him turned off the view: he turns left, the camera comes after him and he keeps curving — the PS2-era feel, a
circle of ~1,25 cells every 3,6 s (`yaw` −1,7 rad/s) at full deflection, a wider arc at less. Standing still the right
stick still turns the view round him; aiming (AIM/LT or attack) holds the view on the crosshair; the mouse or the right
stick in use cancels the follow for as long as it moves (the turn keeps its own `kPadYaw` rate, −2,7 rad/s). **The
keyboard is untouched**: `port_MoveStickDeflected()` (`compat/src/pad.cpp`) counts only the pad's own stick and d-pad,
not W/A/S/D, so A/D stay a strafe (`REG2_3D_STRAFETEST` / `REG2_3D_WALKTEST` still hold `yaw 0.000`).
`REG2_3D_NOFOLLOWPAD=1` is the A/B (old pad strafe).

**A train ride is top-down and locked (turn 858).** `RideInTrain` (`frame3d.cpp`) is the camera-mode ped's car being a
train model (`Car::IsTrainModel`: the Train, the Train Cab, the flat wagon, the boxcar) — the ride the player does not
steer, on rails and mostly underground or overhead, where the behind-the-back boom ended inside the tunnel. In a ride
the view is the game's own top-down one (the 3D pipeline's top-down frame, or the classic 2D frame with
`REG2_3D_TD2D`), the `V` key and the touch CAMERA button do nothing, and the GAME menu's 3D VIEW switch only stores its
choice: getting in from the 3D view runs the V key's dive back to the top-down pose, and the view the player chose
comes back with the dive into the 3D view when he gets off (`PollToggle`; the dive's landing holds the ride's
top-down instead of turning the 3D VIEW setting off, `PresentTpp`; `SetView3D` keeps the ride's top-down).
`REG2_3D_TRAINTPP=1` keeps the behind-the-back ride for an A/B. Log: `[render3d] view: in a train — top-down, the view
locked for the ride (chosen view 3D)` / `out of the train — behind the back (3D) again`; the test API's `state` says
`view=2d ride=1`, and `trains [board]` lists the carriages and boards the nearest with the Enter key's objective.

Crosshair and controls:

- in TPP **the crosshair is always at the centre of the screen** (`DrawReticle` takes `mScreenPxCenterX/Y`), and the mouse rotates
  **the camera and the character**: `Aim()` in 3D mode sets the aim to the camera direction (`PortFrame3D::CameraYaw()`), so
  the game itself turns the hero towards it — **every player shot leaves along the crosshair** (pistol, SMG, shotgun,
  flamethrower, dual pistol, rocket, thrown weapons, electro-baton, shocker; `car_smg` and the roof guns of the tank,
  fire truck and gun jeep too), also while the body is still turning or the character is strafing, and the body faces
  the crosshair while attacking (the legs still follow the move);
- movement keys in TPP are read in the **camera** frame (W = where the camera looks, S = backward, A/D = strafe),
  not the screen's; the body in TPP always turns to `CameraYaw()` — `A`/`D` do not rotate the character or the camera
  (`twin_stick.cpp`: the rotation target is the camera heading, not the movement direction; `frame3d.cpp` no longer rotates `sYaw` with
  the walk direction);
- in top-down **the crosshair always follows the mouse** (or the right stick), and when a movement key is also held,
  next to it appears a **smaller walking-direction marker** (2 cells in front of the character). Whether the mouse is in use is decided by
  **the frame number of the last mouse movement** (`port_MouseMovedFrame`), not the cursor position — the latter is often quantised by
  the game and then "stationary" blocked the crosshair. In top-down the character turns to the walking direction only when the mouse is still
  and he does not attack: the shots go to the crosshair.
- the reticle's **size follows the selected weapon's reach** on foot (turn 558, `twin_stick.cpp` `WeaponReach`: pistol /
  dual pistol / grenade 6 blocks = the base 18 px × UI scale, SMG / silent SMG / molotov 5, shotgun 2.5, flamethrower
  1.5, rocket 14, shocker / electro-baton 1.0 — mapped to 0.6–1.5× and clamped; unarmed, PUNCH held and a car's roof
  gun keep 1×) and **opens by 35 % while attack is held** (a pulse eased 0.05 s up, 0.14 s down). Measured: pistol
  40 px across, rocket 61 px, flamethrower 25 px, pistol firing 54 px at 2560×1440.

The camera **does not enter walls or go under the floor and never hides the character** — it is a plain, simple "spring arm"
(turn 163; the earlier boom rotation of ±2,8 rad and angle raising looked like camera madness and were removed).
`BuildCamera` computes `distance = Clearance(focus, fwd, wanted)` in the **requested** mouse direction (zero
yaw rotation) and places the eye at that shortened distance — the camera simply **moves closer to the character** when there is a wall or obstacle behind
it. When the distance drops below `kCameraReadableDistance = 0,25` cells (the character
would fill the screen), `BuildCamera` raises **pitch only** (same yaw, step 0,04 rad up to 1,55 rad, not lower than
−π/2) until `Clearance()` fits ≥ 0,25, and stays at the first such angle; if none fits, it uses
the base boom. Thanks to this, the view at a wall is a zoom-in or a slight look from above, not side jumps.

`OffTheWalls()` first moves the look-at point to `kCameraPivotRadius = 0,18` cells from any wall: the game lets a player
squeeze past a building's corner closer than the eye's own radius, where no boom fits. Then
`Clearance()` goes from there along the boom in steps of `kCameraStep = 0,03` cells and checks an eye
ellipsoid with fixed radii: `kCameraWallRadius = 0,06` horizontally and `kCameraVerticalRadius = 0,08` vertically
(the eye margin must be small because the player can stand a few centimetres from a wall). The near plane is **0,05** cells
(`pass3d.cpp` `uNearFar = 0,05..220`), and `ProjectWorld` in `shader_common.cpp` computes the real `w = view.z` without
clipping to near — previously geometry behind the eye got a positive `w` and smeared across the screen when the camera
came close to a wall (that was the main reason for the "going crazy" at walls). Blocks: the lid (`mLid & 0x3FF`) is a
slab at the top of its cell, not a full cube: a bridge deck or an awning is the lid of the very cell the player walks through;
**partial blocks** (`IS_PARTIAL_BLOCK`, 0xD4–0xF4) have
their own narrow box (3/8 or 5/8 cell — previously a full cell blocked the camera everywhere when the character stood in
such a strip), and only when one of their faces is a wall (`WallStopsCamera`): the player walks through the others, such as
a scaffold or the undrawn strip at the church where Downtown starts, and only their lid blocks;
**gradient ramps** are a solid only between their cell's floor and their surface (`GradientHeight`, the
same formula as `UpdateZFromSlopeAtCoord`) — and that is exactly why they must not be tested with a cell box: a ramp block has the lid
tile, so the old test "lid = cube" blocked the camera already at the look-at point (the eye 0,37 above the ramp surface
sits under the top edge of the cell) and `Clearance()` dropped to 0,02 on every ramp. Now a gradient ramp
is excluded from the lid test, and its solid is described solely by `GradientHeight`; diagonal walls (0xB4–0xD0)
are a segment, with the straight walls behind it.

On a ramp or a flight of stairs the camera keeps the player's own pitch (turn 664): the old slope follow (turn 405;
`RampGradientAt()` in turn 168 read only the block under the feet and `sRampPitch` snapped at a cell edge;
`BoomGroundRise()` sampled the ground along the boom and `BuildCamera` added `-atan(rise)` to the pitch, up to
`kCameraRampPitchMax` 0,50 / `kCameraRampClearMax` 0,70 rad) tilted the boom with the ground the camera stood over
and made the view swing up by itself on every ramp; it is removed together with `BoomGroundRise`. Measured on the
Lubyanka ramp in bil (`(194.5, 54.5)` climbing east to the crest at `x 204`): the old build pitched to `+0,058` rad
(view `−0,060`), the new one stays at `−0,060` on foot and in a car. `BoomTerrainLift()` samples the ground
(`GroundSurfaceNear()`: a gradient ramp's height field or a solid lid, nearest to the previous sample) along the
drawn ray and gives the eye lift at the far end so a ramp or stair landing behind does not shorten the boom;
`Clearance()` tests the lifted ray (`p(t) = focus − fwd·t + up·lift·t/wanted`) and returns the lift, added to the eye
un-eased. The eye height is smoothed separately, time-based (`sEyeZSmooth`: 0,03 s up, 0,10 s down) on the base eye
height, so a kerb, an uphill or a downhill does not jump the camera in one frame; the distance after collision
shortening returns with smoothing of 0,30 s (shortening is 0,05 s, clamped to clear + the wall radius so the eye never
enters a wall). `YAW`/`PITCH` from the mouse (and the script camera) are the only pitch there is, on flat ground and
on ramps alike. Walls are the `mLeft/mRight/mTop/mBottom` words
with the `block_face::wall` bit **without** `flat` — exactly the same condition with which `world3d_bake.cpp` builds walls
(`wordWall`), also on blocks with `mLid == 0` and with tile index 0; words without the `wall` bit are not surfaces in
this renderer and cannot block the camera (the `word != 0` test moved the camera into empty cells), and see-through ones
(`flat`) block it only on a block with a lid or with a picture that has no holes (`TileHasHoles`): a pylon, a hedge or a
brick wall, not a fence.
The lower eye limit is `feet + 0,06`. `REG2_3D_CAMDBG=1` logs `[camdbg] distance/wanted/eye/focus` every 15 frames
(`=2`: every frame, with the fitted yaw offset `yawfit`).

**Turn 625 — the camera under a bridge deck, and the bonnet view in a vehicle.**
- **The deck is a slab, not a box.** `CameraBlocked` treated every block with a lid as a solid cube from the cell's
  base to its top, so a bridge deck / elevated road plane (a lid with no wall on any side) filled the whole cell: a
  car on the street below (ground z 2,0, the deck at level 2 = cells z 2..3) had its chase eye at z 2,58 inside the
  deck, `Clearance` came back 0,02 cells and the eye sat on the car's centre (the car vanished from the picture). Now
  a lid (not a partial block's) blocks only its slab `[z + 1 − kLidSlabThickness, z + 1]` (0,10 cells, the bake's
  `kSlabThickness`); the space under it is open, and the block's walls are tested for themselves. `CeilingHeadroom(focus)` reads the same underside: the free height above the
  road to the lowest lid over the car's cell (0,90 under bil's bridge and ste's viaduct, 1,90 under a high deck, 100
  in the open).
- **The bonnet view.** In a vehicle (`sChasing`, not `sApiCamera` / `sInTank` / `REG2_3D_NOCAMCOLLIDE`)
  `BuildCamera` turns `onBonnet` on when `CeilingHeadroom < kBonnetHeadroom` (1,25 cells: a low deck over the road)
  or the boom behind is squeezed to `clearBoom < kCarChaseMinBoom` (0,90 cells: the eye would be in the car), and the
  bonnet eye fits under the ceiling (`rise + kCameraVerticalRadius + 0,02 ≤ headroom`; a van too tall for that keeps
  the chase view). `sBonnet` eases the eye (0,08 s in, 0,18 s out) from the chase position to
  `focus + heading · kBonnetForward` (0,28 cells ahead of the car's centre) at
  `ground + max(kBonnetMinRise 0,24, BonnetTopHeight(model) + kBonnetLift 0,06)`: `BonnetTopHeight` (cached per
  model) measures the car's own body on the centre line at the bonnet point from the model's triangles (the model's
  front is −z), so the eye sits just over the bonnet (Wellard 0,22 → eye 0,28 above the road, a van's front 0,63 →
  0,69). Mid-slide the eye stays above the car's roof (`sChaseTop`, `ModelTopHeight`), so it passes over a tall cab
  instead of through it. The view keeps the player's own pitch (the boom's lift/duck fit is dropped in bonnet mode)
  and the look-ahead aims a fixed −0,07 rad down over the road from ahead of the bonnet. `REG2_3D_NOBONNET=1` turns
  it off, `REG2_3D_BONNET=1` forces it (`env` also works through the test API).

**Turn 262** — the boom no longer snaps in tight geometry:
- `BestBoomPitch` solves both ways out of an obstruction (lift over the character, duck under a ceiling) and takes the
  **smaller turn** instead of always the lift when it finds anything, so the two hand over continuously where a
  passage is tight on both sides; the fit offset is always eased (the `> 1.2 rad` instant snap is gone).
- `BestBoomYaw` slides the boom's yaw up to `kCameraYawNudgeMax` (0.12 rad) off the player's along a wall that grazes
  it — the grazing angle changes the clearance as `1/sin`, so a hair of a turn used to cut the boom by half a cell —
  and `CameraYaw()` includes that offset, so the aim and the movement frame still agree with the picture. The slide
  is off for the script camera (`yaw`/`pitch`/`dist`) and eases in/out (0.06 s / 0.24 s).
`REG2_3D_NOCAMCOLLIDE=1` disables all camera collision and pitch raising (requested `YAW`/`PITCH`/`CAMDIST` directly;
only for A/B when debugging). The floor is
the character's feet level — **not** `FindGroundZForCoord`, because that query returns the roof of the building the camera stands in,
and threw the view onto the roof (Z 7,35 instead of 2,9).

World sprite cards (posters, street lamps, signs) have no collision of their own — the TPP camera could enter them and the card
covered the screen/character; `models3d_draw.cpp` skips in the colour pass billboards whose sphere with radius
`0,5·√(w²+h²)+0,25` cells touches the eye (the shadow pass still draws them, so the shadow does not flicker).

## What is done

| area | file | status |
| --- | --- | --- |
| `.glb` loader + culling (AABB + normals) | `port/3D/models3d.cpp/.hpp` | done (94 models, 382 675 tris — including cars 145 860 after turn 185, phone booth 1104 after turn 174 and traffic lights 336 + 120 after turn 240) |
| sprite textures as GL (mipmaps, anisotropy) | `port/3D/tex_rgba.cpp/.hpp` | done (`.rgba` from the atlas) |
| mesh drawing, composition under the HUD | `port/3D/pass3d.cpp`, `port/3D/world3d.cpp` | done |
| block map — geometry from `MapRenderer` | `port/3D/world3d_bake.cpp` + `renderer/world3d.cpp` | done (261 627 triangles, 784 959 vertices, 889 tiles) |
| water | `port/3D/scene_shader.cpp` (`SceneWater`, `WaterSpecularMap`) + both passes | done (isotropic wave puffs from a noise map, Fresnel + sky reflection; in 3D a planar mirror of the world on unit 9; modern mode only) |
| over-the-shoulder camera + turning the character to the crosshair | `port/3D/frame3d.cpp` | done (GTA III framing, wall and floor collision, mouse, `V`, `REG2_3D_NOMOUSE` for tests) |
| camera like in GTA SA | `port/3D/frame3d.cpp`, `port/src/twin_stick.cpp` | done (turn 245): standing — the mouse **rotates the view around the character** (the body keeps `mRotation`, turns to the crosshair only when attacking), walking — the body follows the key direction in the camera frame |
| object and pickup models (173 sprites) | `assets/models/objects/`, `tools/models/blender/build_*.py` | partially: phone booth (`obj_0`), traffic lights (`obj_170` + `obj_255`, turn 240), crane mast (`obj_137`), crusher pistons and housings (`obj_142` + `obj_150`) and the roadblock (`obj_21`), turn 268; the rest as billboards |
| HUD over the 3D layer in TPP | `port/3D/pass3d.cpp` (`Compose`) | done |
| NPCs and street traffic as models | `Source/sprite.cpp` → `PortFrame3D::HideSprite` | done (the whole sprite layer, logic shared with top-down) |
| shadows under models | none | to do (shadow map in the new pipeline) |
| dynamic lighting and shading | `port/renderer/lights_dynamic.cpp` | idea, later |

## Rules

- `Source/` unchanged except for the hooks from the table above; in `port/` only new files and single calls in the hooks.
- `Fix16(s32)` shifts the value by 14 bits, i.e. it takes **cells**: `Fix16(4.0f)`, never
  `Fix16(4 * 16384)`. Double scaling gave a camera at Z = 65536 cells and `SIGFPE` in the HUD.
- glTF is **Y-up**, the game world is **Z-up** — a rotation of −90° around X, in both shaders (models and shadows).
- Culling is computed from **normals**, not winding — mixed winding (16% of walls in `car_000.glb`)
  is exactly the bug that culled valid walls in RNC2.

## Texture test: 3D from above versus top-down

* `python3 tools/audit/audit_textures.py --step 32 --out /tmp/texaudit [--keep] [--frames 30]` — walks the map,
  takes a top-down screenshot in 3D (`REG2_3D_TOPDOWN3D`, `REG2_3D_TOPDOWNDIST`) and the same stop in the game
  (`REG2_2D_SELFTEST`, `REG2_2D_SHOT`, one process per stop), compares the crops and saves `report.csv`
  and `pair_NN_x_y.png` for the worst stops.
* `python3 tools/audit/audit_colour.py --step 48 --hour 18 --out /tmp/coloraudit [--cells x,y ...] [--set NAME=VALUE]` —
  **brightness and colour**: the same stops (3D from above + game frame) matched by the search from `audit_textures`
  (crop matching, `match`), giving the mean RGB of both views and the 3D/2D ratio per channel. Stops that
  did not match (`match < --align`) are discarded. **1,00 = 3D draws the ground as bright as top-down**;
  `--set REG2_3D_SHADELO=1.0` zeroes the sun shape and measures the constant alone (comparison with top-down without shadows).
  Measurement before/after turn 142 (18:00, 8 stops): 0,82 with shadows and 1,03 without them; day 12:00 → 1,01,
  15:00 → 0,93, 8:00 → 0,91 (before the fix 0,36–0,50 at any time).
* `REG2_3D_OPENSTEP=<krok>` — list of cells with pavement and nothing above it (`[opencell] x y`).
* `REG2_3D_TOPDOWN3D=1` — vertical 3D camera; `REG2_3D_TOPDOWNDIST=<ogniwa>` — its height above the feet
  (without `Clearance`). Since turn 294, `REG2_3D_TOPDOWN3D=1` **without** `TOPDOWNDIST` puts the 3D camera on the
  game's own top-down camera (its height and its focal, `CurrentTopDownPose`) — that is the view the colour audit
  compares with the 2D frame.
* `REG2_3D_POSEDBG=1` — the top-down pose read from the game camera (`[posedbg] screen WxH z scale zoom -> height
  tan`); `REG2_3D_CAMDBG=1` — the game's own top-down camera once a second (`[camdbg] 2d cam x y z scale screen`),
  plus the eye the tile shader turns a face's normal to (`[faceeye] x y z`); `REG2_3D_SHADEDBG=1` — the base colour
  (shade) the game passes to its tile draws (`[shadedbg] flags .. shade ..`) and, at the world bake, the face-shade
  groups and the tally of captured face shades (`[shadedbg] bake groups: ...`, `[shadedbg] captured shade ...`).
* The 3D world's tile sampler follows the `gl_texture_filter` option (`PortPass3D::TileTextureFilter`, turn 299) in how
  a tile looks near by: PIXELATED = nearest, the other choices = linear. Mips and anisotropy come with every choice,
  because without them the roads shimmer in the distance.
* `REG2_3D_GRIDDBG=1` — four flat markers one link from the feet (a ruler for measuring the scale of the 3D image).
* `REG2_3D_TOPDOWN3D=1` + `REG2_3D_TOPDOWNDIST=<ogniwa>` — a vertical 3D camera at the given height above the feet.
* **gaps in the elevation** (`gap` in `REG2_3D_WALLCHECK`, turn 125): the side of a block that has a roof (the building mass is there), but
  the map gives it no wall word, and a wall in the same plane runs further on both sides and in front
  of it is air. The top view never looks at this side (the roof hides it — hence invisible in 2D), and a 3D camera
  from the street sees the empty interior and the sky through it. The bake closes such a wall with the tile of the neighbouring wall (the same side
  of the neighbour in the row), without touching the map data: 2 779 walls in `bil.gmp` (`wallsGap` in the `faces rebuilt ...` log).
  Deliberately this does not apply to sides of blocks without a roof or cells with road arrows — those are not elevations.
* **overhead street cables** (turn 165): in GTA2 cables hanging over the street are **transparent tiles on the lids**
  of tall blocks (e.g. in `wil`: numbers 146, 150, 285–287 — lines and insulators against a hole), laid in a chain across
  neighbouring cells. The "object lids" rule (turn 129) raised every such tile onto the neighbour's wall, so one
  cable fell apart into pieces: cells by the wall stood vertically, the rest stayed flat. Now a tile
  that has next to it (at the same level) another object tile (a chain of transparent lids without wall words) stays
  flat — it is an overlay, not a hanging object; only an isolated object goes onto the wall (street lamp, traffic signal,
  sign). In `wil`: `382 z 412` raised, `1608` cable tiles stayed flat (log `object lids: ... overhead
  cable tiles kept flat`). **Turn 174 removed all raising**: "signs/street lamps on the wall" turned out rotated by
  90° and hanging in the air relative to top-down, so now all cut-out object lids are flat (like in the
  game); `StandUpObjectLids` and `REG2_3D_FLATLIDS` no longer exist. **The "undersides" pass (turn 166)** also took such a tile for mass: a block with only a transparent
  lid (cable at level 5) got an "underside" at height `z0` with the same tile art, so from the street (looking
  up) you could see loose scraps of cable hanging in the air — invisible in top-down because the camera never
  looks at the underside of a cell. Now a block whose lid is `tileIsObject` is not a solid and gets no underside
  (`undersides` 2078 → 2006 in `wil`); the cable draws only its top, flat layer.
* **trees from the map as models** (turn 172): see "Trees from the map" above — crown blocks with cut-out leaf
  art (in `bil` e.g. tiles 219/220, in `wil` 856/849) are recognised by pixels (`tileIsFoliage`), all their
  geometry is discarded (`TruncateCapture`), and for every 2×2 cells a `tree_0` stands with its base on the ground under the
  crown and a height from the highest level of the crown block (in `bil`: 952 blocks → 119 trees, in `wil`: 576 → 72).
  Thanks to this the "floating bushes" disappeared (flat/pictures of branches hung on walls). Tree models cast a
  shadow in TPP and in top-down (added to `BeginShadow` before `PortModels3DDraw::Draw`).
* **paving empty cells only over solid ground** (turn 172): `paveCells` filled every empty level-1 cell
  with `prevTexture` also when there was **water** underneath (the `IsWaterTexture` tile), so by every
  bridge over the sea hung flat, random "ground" slabs (visible in TPP, absent in top-down because the original
  layer is drawn there). Now a cell with water underneath is not paved (`belowWater`).
* **priority of cut-out tiles over the wall in the same plane** (turn 168): in GTA2 a decoration (signboard, fan,
  graphic) is a transparent cut-out tile written on the wall word of an **air cell**, and the building mass
  next to it has its own wall in the same plane (e.g. in `wil` cell 146,14/15 lvl 3 R = `0x1c3d/0x1c3e` gives
  tile 61/62 "cut" at x=147, and block 147,14/15 lvl 3 L = `0xdea` at the same x=147). In 2D the game simply paints
  the decoration on the wall; in 3D both walls are coplanar and with `GL_LESS` first or second wins by chance
  — a diagonal stipple band appears on the wall, flickering as the camera moves (in top-down
  invisible because the wall is an edge there). Now the cut-out batches in `world3d.cpp` are drawn with
  `glPolygonOffset(-1, -2)` (`GL_POLYGON_OFFSET_FILL`), so the decoration has priority over the wall beneath it, and
  depth is shifted by two units (no other geometry is that close).
* `REG2_3D_TILEDUMP=<csv>` — a pass over the whole map: every surface that 3D supplied by itself, with the map tile,
  flip/rotation mode (`word >> 13`) and reason (borrowed / spare / hole).
* `REG2_3D_TESTDAMAGE=0..1` — preview of car model damage (scratches, paint dulling, soot; the state comes
  from `Car::mDamage`, read-only).
* `REG2_3D_TESTLAMPS=<bity>` — preview of damaged lamps and dents on the test car (bits of `mDamagedAreas`:
  1<<6, 1<<23, 1<<15 lamps; 1<<0..1<<3 the four body corners; 1<<4 the windscreen — see "Car damage on the model").
* `REG2_3D_TESTWRECK=1` — with `REG2_3D_TESTMODEL=<car>`: the wreck pose (`Car::IsMaxDamage()`), the body sitting
  down on its springs.

### 3D sound under the TPP camera (turn 147; true spatial 3D in turn 523)

The game feeds 3D sounds **relative to its listener** (the character, `sound_obj::mListenerX/Y/Z`), and top-down looks down:
a fixed listener at the character's point, facing "map north", pans them as seen on the top-down screen — that placement
and its 2D volume falloff are unchanged. The TPP camera however stands behind the character and rotates with it, so in 3D
mode the listener in OpenAL is **the camera**: `Miles3D_SetListenerPose(active, x, y, height, fwd, up)`
(`port/compat/src/miles3d.cpp`) — `x`, `y` are the camera minus the game listener in the map plane, `height` the camera's
height above the game listener's plane (not the absolute z: streets sit at their block level), `fwd`/`up` the look
direction in game axes. Turn 523: `at = M(fwd) = (fx, fz, fy)`, `up = M(up) = (ux, uz, uy)` (the earlier `at = −M(fwd)` was
the mirror of the camera's right vector, so left and right were swapped); with `sSpatial` set the
source gets its height too (`position.mZ`) and requests at the origin (the game's 2D sounds, `mbIs2D`) are
`AL_SOURCE_RELATIVE` and stay centred on the listener. The loudness is the game's own in both views
(`sound_obj::AddSampleToRequestedQueue` copies `mnVolume` into `mnEmittingVolume`): it falls to silence at the edge of a
sound's range, which OpenAL's inverse distance never does. `frame3d.cpp` calls it after `BuildCamera` (from
`pPed->get_car()`/`get_cam_x/y()` and `get_cam_z`/`GetXYZ` like `InterrogateAudioEntities`), and in `TopDownLighting` it
zeroes the pose (turn 175: it no longer disables the 3D provider on view change). 3D mode turns the game's 3D sound
option on **once per profile** (`port_3d_sound_default` in the registry), when the TPP view first appears, and stores
it, as the game goes back to the stored setting after a lost focus and at every level; the player's own OFF then stays.
Leaving the view keeps it on — `Set3DSound` calls `Terminate`/
`Reset3DSamples` and cuts all playing voices, which was the cause of disappearing sounds when toggling `V`.
`miles3d.cpp` additionally, at every sample start, always replays the buffer and loop (`SetLoopState`) instead of relying
on the source state, and `sound_obj.cpp` still synchronises `mnEmittingVolume` with `mnVolume` for 2D samples in the
provider 3D (previously silent sound if the 2D request did not set `mnEmittingVolume`). `REG2_3D_SOUNDDBG=1` logs the
pose and `spatial`.

**The mixer's device closes before the process exits (turn 564, and every scripted exit in turn 566).** The SDL device stream is deliberately kept open
across a 3D SOUND toggle (`AIL_waveOutClose` only deletes its `Driver`, `AIL_shutdown` is empty), so the audio
thread was still calling `AudioCallback` → `Miles3D_Render` (and its function-local `static std::vector<float>
sBuf`) while the process tore its statics down at exit — a segfault in the audio thread after `quit` in about half
the runs (core 3852625). `port_ShutdownAudio()` (`port/compat/src/miles.cpp`: `DropFading()`, `delete sDriver`,
`SDL_PauseAudioStreamDevice`, `SDL_DestroyAudioStream`, under `Lock()`; declared in `port_platform.hpp`) is called
from `main()` right before `SDL_Quit`; destroying the stream joins the device thread. Turn 566: the API `quit`,
the self-test's frame limit / done paths and the top-down audit end call `exit(0)` straight from a frame, skipping
`main()`'s teardown — `ExitNow(int)` in `frame3d.cpp` calls `port_ShutdownAudio()` before the `exit`, so those
paths stop the audio thread too (they were still segfaulting in `Miles3D_Render` without it).

### Car models — generator rebuild (turn 186)

`tools/models/blender/build_car.py` now builds cars from a rounded cross-section (a barrel profile instead of a box),
with a shared wheel radius computed from the sprite and a sill clearance of ~0,68 of the wheel radius; wheels have 12 sides,
rounded tyre shoulders and a dish rim with 5 spokes, wheel arches get a painted fender flare with a dark
edge, the floor is a narrow tub tucked into the sill (not a plate at wheel level), and bumpers are round beams
wrapped around the corners (`curved_bumper`). The threebox cabin has 5 stations per window and a roof arch, and trucks
and tanks use rounded fenders/tracks (`rounded_rail`). Geometry patterns taken from low-poly car modeling tutorials
(including tenitsky.com "Designing a concept car in Blender", WhatMakeArt "Low Poly Car
Modeling", Seven gray Cubes "Modeling 3D LOW POLY car in Blender"): wheels and proportions first, symmetry, loops
around wheel arches, separate panels and wrapped bumpers. The per-pixel analyser (`tools/cars/carparts.py`) still supplies
contours of lamps, grilles, bumpers and trims. Regeneration of 83 cars: 233 296 triangles (avg 2811, max 4194), plan IoU
min 0,910 / median 0,960.

### Vertical scale of cars (turn 187)

Passenger cars (`car`, `sports`, `compact`, `limo`, `wreck`, `beetle`, `buggy`, `hypercar`) have their height clamped by the
`passenger_car_height` function to around NPC height (~0,33–0,38 units; sports lower thanks to the profile factor),
rather than the old `profile × width`, which gave 0,41–0,72. Since turn 642 that result is multiplied by
`PASSENGER_CAR_HEIGHT_SCALE = 1.09` (the callers' clamp went from 0,38 to 0,42), so a sports car stands 0,30–0,33, a
sedan 0,35–0,37, a compact 0,34–0,43 and a limousine 0,47–0,50 — see "Car models: passenger cars raised 9 % (turn 642)". Width and length unchanged (the plan still within the sprite
area, IoU min 0,91). Trucks, buses, vans, pickups, car transporters, tractors, trailers, tanks and trains stay
higher according to their own proportions. The taxi roof sign reduced to a low strip.

### Interactive model preview (`tools/models/modelviewer.py`, turn 188)

```
python3 tools/models/modelviewer.py            # server http://127.0.0.1:8765/ + opens the browser
python3 tools/models/modelviewer.py --no-open  # server only, URL in the terminal
```

No external dependencies (own mini WebGL renderer in JS, no CDN): a list of 92 models with search
and groups (Cars/Peds/Vegetation/Objects), LMB rotation, RMB/Shift panning, wheel zoom, double-click reset,
←/→ arrows (previous/next), `G` grid of all models in the group at 1:1 scale, `A` auto-rotate, `W` wireframe,
`N` an NPC figure next to the model (ped model scaled to 0.36 — the character's height in the street), `S` outline of the car's sprite plan
(`size_px/64`), paint swatches (replace `car_paint*` without reloading), stats panel
(width × height × length, triangles, % of NPC height, sprite plan). Verification: headless Firefox — a single model,
the switches and the grid of 83 cars draw pixels, zero JS/WebGL errors; a Firefox screenshot in headless mode does not
composite the WebGL canvas, so the test went through `gl.readPixels`.

### American trucks, flat sides and integral doors (turn 189)

`build_cabbox` builds the front of a truck like a classic American truck: a low bonnet at the front,
a sloped windscreen in the middle of the cab (glass material on a loft ramp) and a tall cab roof; the cab includes
the measured doors (`door_art`/`door_px`), so the doors are on the cab, not on the trailer. `build_tractor` has the same
sloped windscreen and doors in the cab. Side doors of all types are cut out of the loft's own walls (materials
`car_paint_door_<n>`/`car_glass_door_<n>`, stations at the door edges) — `add_doors()` no longer adds plates;
`add_rear_doors()` handles only rear doors of vans/trucks. `rounded_section(..., barrel=False)` gives vans,
buses, trucks, trailers and the tank flat vertical sides instead of a barrel profile.

**Medicar bonnet (model 34, turn 209).** The Medicar is the only van with a bonnet: the game table gives it a windscreen at
32 % of the length (`front_window` 17 at `h` 95, while other vans have 17–20 %), and the sprite draws a bonnet 0–32 %, windscreen
32–36 % and roof from 36 %. The `("van", "medicar")` profile therefore has `bonnet`/`bonnet_top` and `rake` 0,35, and `build_onebox`
puts a flat bonnet cover on the beltline, a windscreen slope between the bonnet and the roof (glass only on that slope — previously
the whole front was the cab slope, so in 3D where the bonnet should be there was a huge windscreen painted with the sprite's paint) and does not put
a side window on the bonnet (`is_window` counts the cab band from the end of the bonnet). The beacon strip stands at the start of the roof
(`beacon_share`), not above the bonnet. Effect: the front is a bonnet with chrome details on its cover (previously they lay
in the slope, invisible), the windscreen and side cab windows are glass.

**Rear-door glass, not on the side (turn 210).** A van whose rear is a pair of doors (G4 Bank Van 4,
Medicar 34, SWAT Van 52) has its rear glass **in the door leaves**, not on the side panel at the rear corner: `is_window`
skips the `0.82..0.93` band with `REAR_DOORS`, and `rear_door_cap` puts glass on each leaf
(`car_glass_door_<n>L/R` — the name carries `glass` and `door_<n>`, so the renderer gives it glass state and leaf hinge,
the doors open together with the glass). The `car_glass_door_<n>L/R` materials are in the builder's `MATERIALS` table.
Vans without rear doors (Van 68, TV Van 67, Hot Dog/Ice-Cream) keep the band on the side, as before.

**Medicar details from the boards (turn 211).** From the visualisation (sprite sheet + concept board): `add_roof_extras`
adds a roof rack (two strips along the roof edges + 3 crossbars, chrome), `wheel()` adds a white stripe on the tyre
(ring 0,54–0,76 of the radius on the outer sidewall, only `style == "medicar"`), and `add_simple_bumpers` adds chrome
"horns" on the bumper. The horns sit **inside** the nose/rear plane (0,022–0,002 from the end) — protruding beyond the outline
enlarged the model's bounding box (1,523 → 1,648) and squeezed the sprite plan projection.

**Transparent leaves (turn 213).** Trees and bushes now have leaf cards with alpha: `tools/atlas/veg_atlas.py` paints
`assets/atlases/veg.rgba` (+ `veg.png`) — 128×128, 2×2 clumps of leaves on a transparent background; `tools/models/blender/build_tree.py`
adds cards on each crown clump (`leaf_card`, both directions, UV into the atlas tile) and creates a UV layer, while the remaining
walls (trunk, inner crown mass) get UV `(-1,-1)` — the model shader then takes the material colour and does not sample
the texture. Renderer (`models3d_draw.cpp`): a third sheet `veg.rgba` in `sSheets`/`kSheetNames`/`SheetPaths`,
`SheetOf()` returns 2 for `mKind` 4/5, and `uHasTexture == 2` means "leaf sheet": alpha < 0,4 cuts the card also in
the depth pass (the tree casts the shadow of leaves, not of a rectangle). Cars and peds have `uHasTexture == 1`, so their sprite sheets
are not cut out in shadow.

**Vegetation from the game's sprites (turn 463).** The atlas's four tiles are dark olive art sampled from the
`bil` foliage tiles (`REG2_3D_TILESHOT`: 219 broadleaf crown, 220 conifer): tile 0/1 broadleaf clumps (twigs +
pointed leaves, dense/open), tile 2 conifer spray (twig + needle rows), tile 3 palm frond (rachis + paired
leaflets, base at the tile bottom). `build_tree.py`: `VEG_BASE` bark `(0.26, 0.21, 0.15)`, leaf `(0.25, 0.30, 0.15)`,
dark leaf `(0.15, 0.19, 0.09)` sRGB; `tree_0` trunk + 7 radial limbs + twigs + leaf-card clumps (no smooth blobs),
`tree_1` 13 whorls of drooping boughs carrying `oriented_card` conifer sprays, `tree_2` ringed trunk with 9 outer +
7 inner V-folded frond ribbons mapped across tile 3 (`palm_frond`). `tile_uv` writes the tile's image top as the
larger Blender v because the glTF exporter flips v (Blender bottom-left → glTF top-left), so each card lands on its
own tile in the game. `python3 tools/atlas/veg_atlas.py` writes `assets/atlases/veg.rgba` (+ `veg.png`) by default.

**Which tiles become trees (turn 554).** `world3d_bake.cpp`'s `tileIsFoliage` only accepts a cut-out tile whose
opaque pixels cover **20–50 %** of it (`opaque * 5 >= total && opaque * 2 < total`) and average dark olive green
(`(r+g+b)/3 < 60`, `g >= r`, `g - r <= 15`, `15 <= g - b <= 40`). The real canopy tiles are 27.8–28.2 % opaque
(`bil` 219/220, `wil` 849/856, `ste` 526/530); a district's green roof trim (`ste` 335–337, 1.2–9.6 % opaque) and a
neon sign (`bil` 404, `g - b = 70`, `b = 8`) fail. The cut-out/object/foliage caches are per bake (local maps, not
statics keyed on `STexture*`): the tile set is reloaded when the district changes and the new textures reuse the old
addresses. `REG2_3D_FOLIAGEDBG=1` lists what the rule accepts in the loaded district.

## Stairs on ramps, 3D effects, ped scale (turn 216)

- **Stairs**: `port/3D/world3d.cpp` — `kStairTiles[]` (65, 95, 197, 213, 451, 745, 746, 747, 748) and `IsStairTile()`;
  `uStairs` set per batch (key `(texture, alpha, stairs)`), the bake marks the ramp's top surface with an axis
  (`MarkStairsRange`, 1=x, 2=y). The effect only on a ramp and only for tiles from the list (the same tile on flat is unchanged).
  `REG2_3D_NOSTAIRS=1` disables the effect for comparisons. Numbered `wil` tile atlas (996 tiles, 2×, with numbers):
  `dumped/tile-atlas/tiles.png` + `manifest.json`, generator: `tools/atlas/tile_atlas.py --tiles <dir z tile_NNN.ppm> --out <dir>`.
- **Character scale**: `PedBodyLength()` in `port/3D/frame3d.cpp` — body length from the sprite table frames (lying frames
  are unshaped, ~28 px = 0,44 cells); `mScale = length / 0,422` (~1,04). TPP camera: `kCameraDistance 0.74`
  (turn 869; was 0.78), `kFocusHeight 0.46`, and on foot `kFootPitchRaise 0.04` added to the view pitch (turn 869:
  eye 0.507 → 0.475 over the focus, the character a touch bigger and the camera lower).
- **Turret in TPP**: `PortTwinStick::AimTurret` (`port/src/twin_stick.cpp`) aims in the camera direction (`CameraYaw`), like
  a character on foot; the shot goes from the turret's rotation (`mOffsetRot`). In the 3D view the offset is set
  straight to the aim every frame (turn 269): a round leaves along the turret's own rotation, so a gun turning at the
  original's `kTurretStep` fired where the crosshair had been. The top-down view keeps the original turn rate.
- **3D particle effects**: `PortModels3DDraw::AddEffect(slot, x, y, z, w, h, angle, rgba, additive)` — slot 0 smoke,
  1 fire, 2 spark, 3 water, 4 flash; procedural 64×64 textures, pass over bodies/flames (`uSpriteSoft`,
  `uSpriteTint` in the sprite shader). Emitters: `fire_smoke.cpp` (smoke/flames/sparks/explosions from the game's existing emitters)
  and `frame3d.cpp` (replacing game particle sprites: water 111–126/132–145, explosions 20–36, 37–40, 56–72, 96, 147–163).
  `REG2_3D_NOFX=1` disables effect quads; `REG2_3D_TESTFX=1` draws 5 sample quads in front of the camera.
  Since turn 574 the explosion fireball quads follow the game's own frames: 20..36, 56..72 and 147..163 walk a
  0..1 time `t` (white-hot at the start, orange through the boil, deep red and thin at the end, the texture turning
  with `t`), and the flash frames 37..40 open and thin over their four frames (frame 96 stays the single-frame
  burst). `REG2_3D_TESTBLAST=<frame>:wreck` blows up the nearest car the game's way for a visual check.
- **Cars**: `tools/models/blender/build_car.py` (`build_onebox`) — tapering of the van rear (10 % in the last tenth of the length),
  roof drop at the end, door seam/handles/belt strip/rear window; `models3d_draw.cpp` — sharper unsharp when
  upscaling sprites (0,60).

## Water in bake, car geometry, bodywork sides (turn 217)

- **Water detection**: `world3d_bake.cpp` — `lidTile = mLid & block_face::tile_idx_mask` + `GetTile(lidTile)` instead of
  comparing the whole `mLid` word; `REG2_3D_WATERDBG=1` logs the level distribution (`levels ...`), `REG2_3D_WATERDUMP=<plik>`
  writes `x y level highest_block` of every water cell (`wil`: 4942, `bil`: 2890). Top-down 2D: the same list of water textures
  (`PortWorld3D::IsWaterTexture`) sets `RTexture::mWater` in `Resolve` → `uWaterTile` → `SceneWater`
  in `kSceneFS` (modern lighting only; classic 2D unchanged). In `wil`/`bil` water lies under buildings (level 0),
  so the rippling in top-down has to be viewed on a visible canal — the path is shared with 3D.
- **Cars**: `build_car.py` `add_face` removes duplicate vertices and zero-area faces (83 cars: 251 011 tris,
  0 degenerate, 0 inverted); `rear_taper` in `build_onebox` tapers both ends of van/wreck/bus/train.
  `models3d_draw.cpp` `PlanRimUv`: wider panel averaging kernel (5 + 2×(±1..3) + ±5/10/15/20) — end of vertical
  streaks from windows/stripes on the sides of buses and wagons.

## Top-down water fixed, glass and paint (turn 218)

- **2D water**: `world3d_bake.cpp` — `CollectWaterTextures()` (`IsWaterTile` tiles + animation frames from `gTileAnimPool`)
  and `RefreshWaterTextures()` called every frame (`TopDownLighting`, 3D loop), because the game creates new `STexture`s after
  reloading tiles; water cells counted by raw `mLid & tile_idx_mask`. `gl_renderer.cpp` `kSceneFS`:
  `t.rgb = SceneWater(t.rgb, n, vWorld, uTime, waterN, ...)` instead of writing to `art` (the `art*light+ambient` term was
  overriding it) — waves and darkening now work in top-down view.
- **Glass**: glass colour neutrally dark (not the darkest pixel of the sprite); on glass walls `cls.g` dims the glass only for bright paint pixels;
  stronger tint of the top window glass (0,55).
- **Paint**: low-pass normalisation of the sprite paint (`AnalyzeCarSpritePaint`), new uniform `uPaint` (mean paint colour)
  blended 55 % into panels marked as paint by the class map; details/stripes/windows stay from the sprite.

## 3D post-pass, phone booth, controls, Android (turn 219)

- **3D post** (`pass3d.cpp` `kPostFS`, `PostProcess`/`Compose`): the scene from `sFbo` drawn straight onto the game target —
  DoF (disc of 10 samples by depth around the player focus), god rays (radial march with brightness and depth mask), lens
  flare (halo + 5 ghosts). Sun in camera basis (`EffectiveSun()` = the same direction as the disc in `kSkyFS`).
  `REG2_3D_NOPOST=1` disables all of it; `REG2_3D_DOF/GODRAYS/FLARE` scale the effects.
- **FXAA and bloom (turn 586).** The 3D view renders to a single-sample target (the ANTI-ALIASING option only
  multisamples the 2D renderer) and the BLOOM option only fed the 2D shader's `oBloom` attachment, so the post pass
  now does both for the TPP frame (`shader/post.frag.glsl`, compiled for GL and Vulkan):
  - **FXAA** runs first, on the raw 3D picture before the DoF and the motion blur: the four corner lumas of a 3×3
    neighbourhood give the edge direction, the luma range (`max(0.0312, 0.125·luma)` flat test) leaves flat areas
    untouched, two or four taps blend along the edge. On with any `PortSettings::AntiAliasing()` (MSAA > 0);
    `REG2_3D_FXAA=0|1` overrides.
  - **Bloom** runs last: a golden-angle spiral of 16 taps over the raw 3D picture, each weighted by
    `smoothstep(0.86, 1.0, maxChannel)` (turn 760 — was `0.62, 0.92`, which let the sky and the pavement feed the glow
    and clipped 12.4 % of the noon sky to white), added as `glow · uBloom · 0.85 / 16` (was `1.25`). `uBloom` = 0.22 ×
    the BLOOM option level (ENHANCED 2 → 0.44); the reach is `(6 + 26·uBloom)` pixels of a 1440-high frame, so it
    scales with the resolution. BLOOM 0 skips the loop. `REG2_3D_BLOOM=<f>` overrides the strength.
  - **The highlight roll-off** (turn 760, both renderers) runs after the effects: `PostHighlightRolloff` compresses
    every pixel above 0.86 on its own brightness — `shoulder = 0.86 + 0.14·(1 − exp(−(hi − 0.86) / 0.14))`, the three
    channels scaled by `shoulder / hi` — so a lit yellow lens stays yellow instead of clipping to white. 1.0 lands at
    0.95; `REG2_3D_TONEMAP=0` turns it off.
  - Plumbing: `PostValues::mBloom/mFxaa` → GL uniforms `uBloom/uFxaa` and Vulkan `PostFrame` row 14
    (`mBloomFxaa`, `kPostFrameRows` 14 → 15, `PostParams::mRows[15][4]`). The Vulkan top-down frame runs the pass
    for FXAA alone (`GetPostFrameValues` zeroes the rest), and not at all without ANTI-ALIASING.
- **The port's own lights in the 3D view (turn 609).** The dynamic light list (`GatherFrameLights`) merges the
  level's light grid, the neon signs and `port_FrameLights` — the renderer's list, into which `PortLights::Submit`
  adds car headlights, brake lights, blasts, fires, muzzle flashes, flamethrower/electro arcs, rockets and burning
  peds. Submit ran only from `MapRenderer::Draw` beside the tiles, which the 3D views skip (`SkipsWorld2D`), so
  that list was empty in 3D: headlights lit the road in the top-down view only. `PortLights::Submit3D(focus)` now
  refills it every 3D frame (`frame3d.cpp` `GatherFrameLights`, `if (SkipsWorld2D())`), for 10 cells around the
  character and without the neon signs (the 3D view adds those itself): `Submit` became `SubmitLights(withNeon)`
  + the two wrappers. Night at a busy junction: 18–32 beam lights in the list, fps 97–106 → 75–88 (the beams take
  the lamp-shadow slots; `REG2_3D_LIGHTSHAFT`/`REG2_3D_SUBMIT3D=0` drop the cost). Note `gbh_AddLight` scales a
  light by the *game's* clock (`gLightScale`): with `REG2_3D_HOUR` forcing a night 3D look while the game clock is
  in the day, the submitted lights come in at brightness 0.
- **Light shafts and lamp glows (turn 605).** Each light the 3D view is lit by (`GatherFrameLights`, the kept
  frame lights: the level's light grid, the neon signs, `port_FrameLights` when there are any, `REG2_3D_TESTBEAM`)
  also draws a soft additive quad: a round halo at the light (`MakeEffectPixels` slot 11, size `0.50 + 0.17·range`
  cells, alpha `0.48` × haze) and — for a beam light (`mBeam > 0.5`) — a cone along it (slot 10, a camera-plane
  quad through the beam's middle, length `range·2.6` × the view foreshortening, width `0.85·range + 0.35`; a beam
  pointing at the camera draws none). Haze and size follow the weather's fog and rain (`haze = 0.72 + 26·fog +
  0.65·rain`, `mist = 1 + 28·fog + 0.45·rain`). Depth-tested, so a wall in front hides a lamp's glow; the
  soft-particle fade softens their lower edge and the post bloom picks up the hot ones. `EmitLightShafts` in
  `frame3d.cpp`; `REG2_3D_LIGHTSHAFT=<f>` scales or turns it off, `REG2_3D_LIGHTSHAFTDBG=1` logs counts. Modern
  lighting only; third-person view only (the top-down 3D frame lies quads flat in the map plane).
  **Turn 654**: the halo quad is off by default (`REG2_3D_LIGHTHALO=1` restores it), the cone is `0.75·range` long
  and `0.30·range + 0.30` wide (it was 2.6 and 0.85 — a 21 × 7 cell quad for a headlight's 8-cell range, centred 10
  cells ahead), and the quad's angle now rotates the billboard in the camera plane for every effect quad
  (`models_sprite.vert.glsl`: `uSpriteSoft > 0.5`), which is what made the cone point along the road instead of
  the screen's x axis — the same fix puts the rain streak's slant, the fireball spin and the debris rotation back in
  the 3D views (the game's sprite cards keep the old rule: their angle is a ground yaw).
  **Turn 657**: the casters drawn into the sun/lamp depth maps take the *pass's own* frame rows now — the caster
  model and sprite descriptor sets bind the shadow slice (`pass · 512 B`) instead of the colour pass's frame block,
  which held the far box (extent 280) and drew a car or a body at 1/8.75 of its size in the 32-cell near cascade
  (no shadow under any car or ped near the player). The Vulkan light is softer too: a highlight shoulder above 0.80
  (`lighting.glsl` `Shade`), twice the penumbra disk by day (`core.glsl` `ShadowTaps`) and `kSunBounce` 0.18 → 0.26.
  `REG2_3D_VKSHADOWDBG=1` prints the near slice; `REG2_3D_VKSHADOWDUMP` now dumps the maps with the frame's
  captured casters so a missing model shadow shows up in the dump.
- **The shared particle layer (turn 619, open item 38).** `PortParticles` (`port/src/particles.{hpp,cpp}`) is the
  one description of an effect particle for both pictures: a `Quad` in world cells (centre, size, angle, RGBA tint,
  one of the 12 shared procedural textures of `MakeEffectPixels`, additive / flat / no-depth flags). `Emit` sends it
  to `PortModels3DDraw::AddEffect` while a 3D view draws (behind the back and the top-down 3D camera), and in the
  classic top-down view queues it for its layer (`Draw2DLayer`, called from `MapRenderer::Draw` per layer), where it
  is projected with `PortView::GroundToScreen` and drawn through `port_DrawParticles` with the *same* texture
  (`PortModels3DDraw::EffectPixels` exports the pixels; `kNumParticleTextures` is 18, slots 6..17 this layer's).
  So a particle looks the same in both views instead of each view having its own copy of the numbers. First effect
  moved: `PortShotFlash` (a shot's muzzle flash, the network game's); `REG2_3D_PARTICLES=0` turns the classic
  top-down picture off, `REG2_3D_TESTPART=1` draws a test row of every texture in the current view.
- **The game's own particle sprites on the same layer (turn 626).** The game's placeholder particle sprites — the
  explosion fireball (frames 20..36 / 56..72 / 147..163), the explosion flash (37..40), the single burst (96), the
  water cannon's jet (111..123) and splash (132), the muzzle flash (197..204) and the two cigarette-smoke sprites
  (3 and 17) — are described once in `frame3d.cpp` (`ParticleQuadForSprite`, `CigaretteQuadForSprite`) and go
  through `PortParticles::Emit`: an effect quad in the 3D views (as before) and, in the **classic top-down**
  frame, the same quad projected at the same cell with its sprite hidden (`REG2_3D_PARTICLES=0` keeps the game's
  sprite art there). `REG2_3D_PARTDBG=1` now also prints `[partdbg] 3D quads emitted last frame: N`.
- **Fires' smoke and embers on the shared layer (turn 631).** `fire_smoke` (`port/src/fire_smoke.cpp`) no longer
  builds a 2D atlas of the game's smoke frames: every wisp is one `PortParticles` quad (smoke texture 0; an
  additive flame quad 1 over a firing emitter; embers are spark quads 2) in the cells and colours the 3D branch
  always gave it, so the behind-the-back view, the top-down 3D camera and the classic top-down frame show the same
  soft smoke and flame. `REG2_3D_PARTDBG=1` counts them on both sides (`2D layer …`, `3D quads emitted …`). With
  the module on the shared layer `REG2_3D_PARTICLES=0` now draws no smoke in the classic top-down frame at all.
- **Gun effects on the shared layer (turn 632).** `gun_fx` (`port/src/gun_fx.cpp`) draws its muzzle-smoke puffs
  (shared smoke texture 0, at the muzzle height the barrel gives) and its spent casings (shared casing texture 5,
  in the air at their height or flat on the road once stopped) as `PortParticles` quads: effect quads in the 3D
  views and per-layer projected quads in the classic top-down frame. The module's own pre-rendered casing atlas and
  its 2D `port_DrawParticles` path are gone.
- **Explosion extras on the shared layer (turn 634).** `blastextras` (`port/src/blastextras.cpp`) draws its soot
  marks (shared soot texture 6, flat on the ground), torn-metal shards and their glow (shared shard texture 7, flat
  once landed; additive orange quad over a hot one), embers (additive spark texture 2) and the blast cloud (smoke
  texture 0, the stem / cap / ring / plume colours and densities) as `PortParticles` quads in every view. The
  module's own three procedural atlases, its screen-space `Corners`/`GroundQuad` path and `sIn3D` are gone;
  `REG2_3D_BLASTDBG=1` still prints `[blast] quads: …` per frame.
- **Weather's rain on the shared layer (turn 637).** `weather` (`port/src/weather.cpp`) emits its rain as
  `PortParticles` quads too: the from-above radial streak (shared rain-streak texture 8, additive, flat, no depth),
  the falling third-person streak (8, additive billboard, width `max(d.mWidth, distance·0.0016)` — a drop is 4–8 cm
  across, under a pixel a dozen cells from the eye) and the splash ring (9, additive, flat). The classic top-down
  frame no longer has its own screen-space, hash-placed rain (`DrawTopDownRain`, `kRippleCell`): `AdvanceRainFromTopDown`
  drives the 3D rain's own `AdvanceRain` from that view's camera, so a drop is the same world particle in both. The
  shared layer's 2D side (`port/src/particles.cpp`) projects width and height separately (an elongated quad stays
  elongated), `Flush2D()` draws what is still queued after the layer calls (`MapRenderer::Draw` calls it after
  `PortWeather::DrawTopDown()` — the rain is emitted after its layer's turn), and the additive 2D draw premultiplies
  both the texture's alpha (`port_DrawParticles`: a second, premultiplied upload per slot behind `gParticleAddTextures`
  — the `GL_ONE` blend ignores alpha, so an alpha-shaped texture used to come out as a solid square) and the tint's
  alpha (`ToArgb`). `REG2_3D_PARTICLES=0` now also takes the rain out of the classic top-down frame.
- **Weather's fog wisps on the shared layer (turn 643).** `weather` (`port/src/weather.cpp`) emits its fog wisps as
  `PortParticles` quads of the shared smoke texture 0 (alpha blended, billboard, rotated by `mRot`, the fog colour
  warming toward `(1.00, 0.55, 0.22)` near a fire or a blast, alpha `DensityLevels`' alpha × `WispFade` ×
  `(1 − heat)` × 0.40) in every view — the classic top-down frame used to draw them from its own atlas of the
  style's 12 cloud sprites (`kFrames`, `MakeAtlas`, `sAtlas`, `sAspect`, `Wisp::mPic`), which is gone, and its fog
  veil and lightning flash are untextured quads now (`port_DrawMinimap(-1, …)`). The classic frame keeps its own
  wisp size (`mSize × 0.80`, the 3D view's is `× 2.2`: this camera is 8 cells above the street and shows a dozen
  cells) and its two height passes (z below `ground + 1.8` first, above after); the wisps are emitted by
  `PortWeather::DrawTopDown` and drawn by `Flush2D` over the map. `REG2_3D_PARTICLES=0` takes the wisps out of the
  classic top-down frame too.
- **Oil slicks and mines lie flat on the road (turn 646).** The 3D view's ground decals (`IsGroundDecal`,
  `port/3D/frame3d.cpp`, drawn through `AddFlatSprite` — a quad in the map plane, lifted 0.02 cells) now include
  the oil-stain weapon's objects: the growing slick (`objects::animating_oil_8`, five sprite frames, 0.12×0.22 to
  0.31×0.38 cells) and the puddle it turns into for good (`objects::oil_9`), plus a mine (`objects::mine_10`, a
  0.16-cell disc of dots). All three were missing from the switch, so the behind-the-back view stood them up as
  camera-facing billboards (the user's turn-643 report: "plama oleju to billboard skierowany do kamery zamiast
  plama na jezdni"); the top-down views were unaffected either way. The classic top-down frame still draws the
  game's own sprites.
- **The view box the 3D view hands the game (turn 615).** The game's own camera rect (`Camera::mViewBounds`,
  ~12 × 7 cells around the player, `Camera::UpdateBoundaries`) is what spawns and despawns traffic (five cells
  outside it, `TrafficSpawner`) and pedestrians, and what the sprite draw list walks
  (`SpriteGrid::DrawSpritesClipped`) — in 2D it *is* the screen. In the behind-the-back view it is stretched over the
  ground the picture shows: `PortFrame3D::ViewBoundsReach` cells (18) ahead, from one edge of the screen to the other
  (clamped to the map; the padded rect, and so the traffic density scale `w·h/86`, follows it). So the spawn ring sits at
  the far edge of the 3D picture instead of ~7 cells away — where each despawn also left a fading model-fade ghost copy
  of the car behind (on a ramp: a car that doubled and rose, the user's turn-610 report). Behind and beside the player
  the game's own box stays: the game allows people and cars per screen (a zone's `mPedDensity` / 25 on the screen,
  `mMaxDummyChars` and 16 traffic cars in all), and a box widened to every side spread them so thin that the street
  around the player was empty. For the larger box they are allowed for three screens (`PortSpawnScreens` in
  `net_hooks.hpp`, the way a network server does it for its players; more would run the ped pool out). Not in a demo,
  which only plays right with the box it was recorded with, and in a network game only for the camera that draws: the
  players' have the same bounds on both ends. `REG2_3D_VIEWBOX=<cells>` sets the reach, `0` = the game's own box; the 2D
  and top-down views are untouched.
- **Puddle reflections (turn 597).** The wet street's standing water (`wet`/`puddle`, turn 573) now reflects the
  city, not just the analytic sky: the puddle block of `world_frag_main.glsl` calls the water's own lookup
  `SceneMirrorReflection` (factored out of `SceneWater` in `core.glsl` — five premultiplied taps, half-size blur,
  coverage fallback to the sky) with a slow `uWaterSpecMap` ripple instead of a wave normal, in the same
  `puddle · fres · wetUp · 0.75` term it already had. One mirror per frame, so one plane: the water surface when
  water is actually on screen (`PortWorld3D::WaterVisible` — `WaterInView` plus solid-cell sight rays), otherwise the
  street plane under the camera focus (in bil/wil the streets sit a level above the canals, and a mirror across the
  water showed puddles the street's underside); `uMirrorZ` = that plane, puddles outside it keep the sky.
  `REG2_3D_PUDDLEREFLECT=0|1` overrides the puddle case; `[waterdbg]` prints `showing` and `mirror z`.
- **Soft particles (turn 593).** The port's effect quads (`sEffects`: wreck/explosion smoke, fire, sparks, water
  spray) fade out where they meet the world instead of cutting a hard edge: inside the `uSpriteSoft` branch
  `a *= clamp((SoftFxViewDepth(sceneDepth) − SoftFxViewDepth(gl_FragCoord.z)) / uSoftFx, 0, 1)`, the same
  linearisation as the post pass, so the fade is in cells. Flat quads (a splash or scorch decal) and the no-depth
  ones (muzzle flash over the bodies) do not fade. A quad nearer to the eye than its own width, two cells at most,
  thins out (`smoothstep(0.2, 1.0, distance / min(uSize.x, 2.0))`): a fire the camera stands in would fill the
  screen, and the fog's wide wisps have to stay. GL copies `sFbo`'s depth into a depth-only target right before
  the quads (`pass3d.cpp` `CaptureSoftFxDepth`, sampled on unit 12); Vulkan samples the previous shot's depth
  (binding 14, one frame of lag, `mPrevDepth` copied after the colour pass). `REG2_3D_SOFTFX=<f>` sets the fade
  distance (0.35 default, `0` = off); the mirror pass never reads depth.
- **Specular mapping**: `SceneSpecularMap` in `world3d.cpp` (3D) and `gl_renderer.cpp` `kSceneFS` (2D, 0,03).
- **Phone booth**: darker palette + plinth/grooves (`build_phone.py`), darkened gang colour (`ReadPhoneLook`),
  procedural grime in the shader (`uGrime`: grain, vertical streaks, darkening at the bottom and under the roof).
  `REG2_3D_TESTMODEL=83` shows `obj_0.glb`; `REG2_3D_PHONEDBG` logs the phone position.
- **Controls**: the right stick rotates the camera in TPP (`PollMouse` + `port_ActivePad`, RIGHTX/RIGHTY axes); the tank
  camera raised and tilted (`sInTank`, `kTankFocusLift`, `kTankPitch`); turret rotation negated in the shader
  (model and projectiles in the same direction).
- **Android**: reading models/atlases via `SDL_IOFromFile`, `models/index.txt` (generated in `cmake3d.cmake` and in
  gradle `copy3dAssets`/`writeModelIndex`), `LoadAtStartup(".")` on `__ANDROID__`: SDL hands a relative path to
  `AAssetManager_open`, which takes it relative to the APK's `assets/` folder, so the package's `assets/assets/models`
  is the asset path `assets/models` (built as `./assets/models`, SDL drops the `./`); turn 693 fixed the old `assets`
  root that asked for the non-existent `assets/assets/models`. Desktop: `REG2_3D_MODELINDEX=1` tests the index path.
- **Android touch controls** (`port/src/touch_controls.cpp`): the **CAMERA** button in the top row beside the pause
  button (in game, all three game layouts) toggles the top-down 2D view and the behind-the-back 3D view with the same
  dive and veil as `V`: it calls `PortFrame3D::RequestViewToggle()` (`port/3D/frame3d.cpp`), which `PollToggle()`
  reads as a V press.
- **Turn 884 — level-load streaming.** The 3D programs have a disk binary cache (`~/.local/share/reG2-3D/shadercache`,
  `REG2_3D_SHADERCACHE`) and are prewarmed on the game's first frame (`[stream] prewarm`); the low-profile shaders no
  longer get tile relief or specular maps built (`BumpEnabled` follows `PortShader::LowProfile()`, `Config::mSpec`):
  measured Android-profile level load 780 -> 445 ms, picture unchanged. `[stream] level:` and `[render3d] build ...`
  log the load's phases.
- **Android low profile (turn 694).** The phone's 3D view on the low profile: adaptive render scale (0.4 start, 0.2..0.5
  from the frame period, `UpdateAdaptiveRenderScale` in `frame3d.cpp`; `Ensure` recreates the target without
  recompiling shaders), sun/lamp shadows off by default (`REG2_3D_3DSHADOWS=1` asks for them), 16 dynamic lights and 2
  lamp shadow slots, 1024/512/256 shadow maps with a 16-cell far snap, 2/2 sky march, tile bump/parallax off, foliage
  models beyond 90 cells skipped (`REG2_3D_TREEREACH`), and the simplified GLES shaders (`REG2_LOW` from
  `shader_common.cpp`: no shadow taps, AO 3D lookups, water wave layers, lamp/glass/metal specular or model procedural
  detail). The top-down 2D view uses the game's own 2D frame by default on Android (`sClassic2D` in `frame3d.cpp`;
  `REG2_3D_TOPDOWN3D` keeps the 3D top-down frame). Each switch has its `REG2_3D_*` override; `REG2_3D_LOW=0`,
  `REG2_3D_3DSHADOWS=1`, `REG2_3D_DYNLIGHTS=96` and `REG2_3D_TREEREACH=0` restore the full picture on a fast phone.
- **Turn 883 — Android effects and far models.** No soft particles on the phone (the depth blit and the depth
  sample per effect fragment are gone, `REG2_3D_SOFTFX`), a far mesh LOD (past 20 cells only the meshes >= 1/8 of
  the model's largest one are drawn: 17 % fewer model draws at the test street, `REG2_3D_MESHLOD`), and an effect
  quad budget (60-cell reach, 900 quads a frame: `REG2_3D_FXREACH`, `REG2_3D_FXCOUNT`).
- **Turn 773 — Android draw calls and sharpness.** The phone frame is bound by ~4 900 draw calls, not pixels: the
  world is clustered 64 cells a batch on Android (`REG2_3D_CLUSTER`) with a 120-cell far cut whose fog fade
  (`uFogFar`) hides it (`REG2_3D_WORLDFAR`), models get a 100-cell reach (`REG2_3D_MODELREACH`), the adaptive render
  scale aims at 30 fps (32/24 ms, `REG2_3D_ADAPT_HI`/`_LO`) instead of a 16 ms frame that pinned it at 0.2, and the
  last blit sharpens the stretched target with a 4-tap unsharp mask (`REG2_3D_SHARPEN`). Release APKs are signed
  from `port/android/keystore.properties` (`tools/android-sign.sh keygen|sign|info`), git-ignored.

- **References** (`/mnt/Storage/Downloads/models/*.blend`): the Mustang (flat hard-surface + separate parts/materials) and
  the character (smooth, separate eyes) confirm the current split in `build_car.py`/`build_ped.py`.

## Two-sided bake, clouds, motion blur (turn 220)

- **Bake independent of the 2D camera**: `world3d_bake.cpp` draws every block from two opposite sides of the camera
  (`gViewCamera->mCurPos` ±64) — `MapRenderer` from one side shades half the walls. `DedupeCapturedFrom` drops
  the copies (the renderer draws the same face from both passes). A flat two-sided wall
  (`block_face::flat` on a side word: `RenderFlatBlock` draws the other word's art on the same plane through the
  opposite side's table — one face per side, opposite winding normals, each with its own word's tile and flip/rotation
  mode) keeps **both** faces (turn 608 — bil church rose windows at 42,101..102 lvl 3-4), and each is drawn for its own
  side only: its normal is 2 long, and the world's vertex stages drop it when it looks away from the eye or, in the
  shadow passes, from the light (`FaceHidden` in `light.glsl`). Each is lifted 0.004 cell along its own normal, off the
  back of the neighbour's wall, and the one that looks into its own block twice as far, before the neighbour's face on
  that plane (`SideOffset`). Two blocks with a wall each on the side between them are such a pair too, so `EndCapture`
  marks both, if each covers the whole cell side and has no holes.
  **No uv is ever re-interpreted**: the turn-220 `CaptureReadability` pick ("the copy that
  reads the right way round") was removed in turn 608 — it chose the unrotated word and dropped the rotated one,
  which broke any map face whose mode bits turn it into part of a larger picture. UVs of vertical walls go straight
  from 2D (`draw_bottom`/`draw_top` with tile rotation/mirror flags) — until turn 221 they were overwritten by normalisation, which
  straightened mirrored panels (see "Turn 222").
- **Underside**: no underside under a block below which there is a wall storey; no underside for diagonal shapes;
  the underside of a partial shape = its rectangle and the lid's UV sub-rect (end of the "brown wings" of cornices).
- **Volumetric clouds**: `scene_shader.cpp` `SceneCloudDensity`/`SceneCloudShadow`, `uCloudTime`/`uCloudCover`
  in `UploadLight` (3D and top-down), a 6-step march in `kSkyFS`, cloud shadow in `SceneSunTerm`; coverage from weather
  (`REG2_3D_WEATHER`), drift and warp over time.
- **Motion blur** in `kPostFS` (reprojection from depth to the previous camera, 8 samples + jitter, limit 0.012 of a frame).
  `REG2_3D_NOMOTIONBLUR=1`; **DoF** reworked to be gentle (only farther than 6 cells from the focus and at the lens).

## Turn 221

- **Bake camera beyond the block diagonal**: `(x-64, y-32)` and `(x+65, y+32)` — diagonal walls `DOWN_LEFT`/`UP_RIGHT`
  get captured (previously the 45°/225° boundary cut them out; a missing storey of corner 56,184 exposed the roof underside). **Lid cut from below** in `kFS` (horizontal, opaque, on the wrong side of the eye); cut-outs
  and ramps double-sided.
- **Roadway recess (kerb drop) disabled by default** (`REG2_3D_KERB=1` opt-in) — 3D geometry = map geometry.
- **Shadows**: sun map 8192 (near 4096, box 32 cells), wider PCF with distance from the eye (3D only), far
  map cached (box 4 cells + sun movement/extent) — 35.7 → 44.7 fps in a headless measurement.
- **Colours**: fog 0.0055 → 0.0024 (clear), start 6 cells, 55 % of surface colour in the tint; clouds: 10 steps
  with jitter, cumulus profile, two-sample lighting, silver edge, fade-out at the horizon.
- **Cars**: windows are always material glass (end of the "grid on the window"), paint from mask 0.85, generator: details on
  `deck_surface`, lower vents, `arc=6`; all 84 models rebuilt; `tools/models/render_model.py` (GLB preview in
  Blender without the game).
- **Peds**: lying on the ground (lift 0.13 → 0.052), falling animated (`uProne` angle + timer 0.34 s in `frame3d`).

## Turn 222

- **Stairs shader removed**: cut from `world3d.cpp`: `RawTriangle::mStairs`, the `uStairs` uniform and its block in `kFS`,
  batching by `stairs`, `MarkStairsRange`/`IsStairTile` (also from `world3d_capture.hpp` and `world3d_bake.cpp`);
  stairs are ordinary geometry with the original tile texture. `REG2_3D_TRIDUMP` no longer has the `stairs` column.
- **UVs of vertical walls straight from 2D**: `NormalizeVerticalCapture` removed from `DedupeCapturedFrom` — the 3 rotation/mirror variant bits
  of the wall word (`word >> 13`) are honoured as in `draw_bottom`/`draw_top` (`DrawTileImpl`).
  Example: block 225,63 lvl 3, word `0x2cc7` (flag 1 = mirror u) gives in 3D `u ≈ 63.5` at x=225 and `u ≈ 0.5` at
  x=226, as in top-down.
- **Player frame atlas**: `tools/atlas/player_atlas.py` → `assets/player-atlas/` (`player_native.png`, `player_labelled.png`,
  `player_anims.png`, `manifest.json`) — 158 frames of the `ped_graphic_type::character_1` block (`ped` indices 158..315)
  in remap 25 (`ped_remap_player`, the player: black T-shirt, bare arms — remap 0 is his dressed version),
  grouped into animations (frames counted by `mAnimationFrame`, direction is the sprite's rotation in the engine).

## Car damage and wreck on the model (turn 249)

The sprite the game draws a damaged car with is its own: each `CarDeltaBitsEnum` bit picks the damaged artwork.
The model follows the **same bits** (`mDamagedAreas`), so the 3D car takes the damage where the sprite would:

- **Dents in the corner that was hit** (`models3d_draw.cpp`, `uDent` packed vec4). `Car::DamageArea` sets the four
  body bits: `BottomRightDamage_2` = **front-left**, `BottomLeftDamage_3` = front-right, `TopRightDamage_1` =
  rear-left, `TopLeftDamage_0` = rear-right (the artwork's front is at the bottom of the sprite). Each bit pushes
  the matching quadrant of the model inwards along the outward normal, floored at `hit = max(dent, 0.40)` so a
  bit the game set is visible even before `mDamage` climbs. Without any bit and `mDamage > 0.30` all four corners
  take 0.55× (an ordinary scrape). The lamp bits (`1<<6`, `1<<23`, `1<<15`) stay lamps — they are set only while a
  lamp is **on**, so the earlier code read the damage from the wrong bits and dented the corner whose lamp was lit.
- **Cracked windscreen**: `WindshieldDamage_4` (1<<4) → `uCrack`, the glass material goes milky and carries two
  crossing families of hairline fractures (broken up, so a crack reads as a crack across the pane and not as
  stripes). It was previously driven by `uDamage > 0.35`, which crazed the glass on any hard hit.
- **Scratches, dulling and soot** stay as they were (`uDamage` from `Car::mDamage / 16000`).
- **Wreck** (`Car::IsMaxDamage()`, `mDamage` at 32001) → `AddCar(..., float wreck)`: the shader squashes the body
  towards the ground by `0.17` of its height, the burnt-out shell sitting on collapsed springs (`uWreck`).
- `frame3d.cpp` reads both from the car itself (read-only): `damage`, `damageBits = pCar->mDamagedAreas`, `wreck`.
  Previews: `REG2_3D_TESTDAMAGE=0.7 REG2_3D_TESTLAMPS=0x04` (front-left dent), `+0x10` (windscreen),
  `REG2_3D_TESTWRECK=1` (wreck pose).

## Gun effects in TPP (turn 249)

`port/src/gun_fx.cpp` draws the enhanced top-down effects: smoke from a gun after a long burst (heat 20 shots,
cooling 3/s) and the spent casings (bounce, lie for 12 s), plus the game's own muzzle flash. Until turn 249 they
were **2D quads projected with the top-down camera** — in the 3D view they landed on the road under the shooter as
oversized brass blobs. Now:

- `DrawPuff` (`PortGunFx`) checks `PortFrame3D::TppActive()` and adds a 3D smoke quad (`AddEffect(0, ...)`) at the
  muzzle's own height (`Puff::mHeight`: 0.32 a body's gun, 0.30 a car's), 0.055 → 0.16 wide, thinning out; the 2D
  sprite path is skipped.
- `BuildCasings` in TPP emits `AddEffect` on the new **slot 5** (a brass capsule texture, `MakeEffectPixels`):
  in the air as a billboard that shortens as it turns end over end, on the road as a `flat` decal at
  `mGround + 0.006` with its own yaw — the 2D shadows-over-the-ground trick is not needed in 3D.
- The **muzzle flash**: the game's particle walks sprite frames 197..200 (ped) / 201..204 (car guns), one tick
  each. `EffectSlotForParticleSprite` now maps them to slot 4 and `HideSprite` draws a warm additive star at the
  gun (`s = 0.18 + 0.16·t`, alpha `1 − 0.55·t`) at `z + 0.32`, shifted to the shooter's right hand (`-0.07`
  lateral). Effect quads gained `noDepth` (`AddEffect(..., flat, noDepth)`): the flash is drawn over the bodies,
  because from behind the shooter his own arms and gun hide a depth-tested one completely.
- `PortShotFlash::DrawLayer` (the network client's late flash) does the same in TPP.
- Top-down untouched: every branch is behind `PortFrame3D::TppActive()`.
- `port_DrawParticles` also accepts slot 2 only for the 2D path; `kEffectSlots` is 6 now.

## Ped car poses, electrocuted body, charred corpse (turn 249)

The ped model has poses for walking, running, jumping, punching, throwing, aiming and lying; the remaining
`Char_Anim_state`s now have one too (`models3d_draw.cpp` `CarPoseAnim`, applied like `ProneAnim` — a local-space
matrix multiplied into the joint animation):

- `Entering_Car_6` and `Carjacking_9` (frames 0..7) → **climb in**: the torso ducks and folds (`Pelvis` lowered
  0.16, spine and chest bent), the right knee comes up, the arms reach in for the wheel.
- `Exiting_Car_7` → the same folded pose **played backwards**, rising onto the feet at the door.
- `Getting_pulled_out_of_car_8` → upright, hauled backwards with both arms flung out and the legs trailing.
- `Electrocuted_17` → **shock**: legs locked, arms clamped to the ribs, head tipped back, and a jitter running
  through every joint on one fast clock (`sin(clock·39)`, `sin(clock·33)`). The clock is the stride `phase`, which
  `frame3d.cpp` fills with `SDL_GetTicks()/1000` while the current holds him (a standing body has no stride for it).
- `Charred_Corpse_21` → the lying model's colours go to soot (`×0.16 + 0.015`), matching the black sprite.
- `AddPed(..., int climb, float climbT, float shock)` carries all of it; preview:
  `REG2_3D_TESTMODEL=<ped> REG2_3D_TESTPOSE=1,0.7` (climb in at frame 7/8), `=2,0.3`, `=3,0.6`, `=4` (shock).

## The fall through the air and the collapse (turn 735)

- **The fall is not a lie-down** (`frame3d.cpp` `PedFallingInAir`, `models3d_draw.cpp` `AirFallAnim`): the game's
  own `Char_Anim_state::Normal_Fall_11` / `Lethal_Fall_12` (sprite offsets 81..97, seventeen frames) is a body in
  the air — `ped_state_2::falling_19` drops its z frame by frame — and only the landing hands it over to a
  knock-down or a lying pose. Before this turn `PedIsDown` filed the fall with the down states, so the model tipped
  over about its feet during the 17 frames of the descent. Now `PedFallingInAir` takes the air case out of `down`
  and `AirFallAnim` replaces the walk outright (like `JumpAnim`): the back arches, the arms spread wide (roll
  1.24 rad) and windmill, the legs kick alternately, the hands are open — one and a half flail cycles over the
  seventeen frames (`airFall = (mAnimationFrame + 0.5) / 17`). The shadow caster carries the same value
  (`PedShadow::mAirFall`), so the top-down shadow flails too. Preview: `REG2_3D_TESTMODEL=0
  REG2_3D_TESTPEDMODEL=158 REG2_3D_TESTPOSE=5,0.4` (needs `REG2_3D_TESTDIST=1.6` and `view tpp`; the test body
  stands 1.6 cells ahead of the focus at the camera's height, `focus.mZ - 0.45`).
- **The collapse buckles** (`ProneAnim`): `uProne` is one rigid hinge at the ankles, so a knock-down was a plank
  going over. `buckle = sin(pi·k)` now peaks mid-fall: the hips flex 0.52 rad, the knees fold 0.95, the pelvis
  sinks 7.5 cm (`out[13]`), the spine, chest and neck curl forward (0.07 + 0.09 + 0.13 + 0.06 + 0.10 + 0.12), the
  arms come down towards the ground (0.42, elbows 0.55) and the toes lift 0.18. It is zero at k = 0 and k = 1, so
  the standing body and the four lying poses (72 / 80 / 156 / 157) are unchanged — a body hit by a car or a punch
  now goes down through its knees. `tools/models/pedpose.py prone` draws the same curve (mirrored in `prone_anim`);
  in the game `REG2_3D_TESTPRONE=0.4,1,0` (on the back) / `=0.5,0,0` (face down).
- **Not done, and why**: `Char_B4_state::Unknown_0` (mCharState == 0, the `Walking_0`/`Running_1` frames 143..148 /
  135..140) is never assigned anywhere in `Source/` (`if (mCharState)` guards mean "has an AI task"), and its art is
  the same hunched flail as the fall — there is no separate 3D gait for it. `pedpose.py` also gained `airfall` to
  preview the frame strip outside the game.

## Ped hair, face, hands and boots rework, and eased frame poses (turn 740)

**Hair (`tools/models/blender/build_ped.py` `hair_flow`).** The nine cuts were smooth caps with a hard rim. New
helper `hair_flow(edge, material, count, k, k_top, out, seed, t_end, radius, width, depth, sweep, sides, flare)`:
`count` flattened locks (radius/width 1.30, depth 0.42, five sides) laid along the skull's meridians from near the
crown over the hairline and `t_end` past it (the uneven edge), each with its own length, thickness, sideways drift
(`sweep`, radians — combed to one side) and flare, seeded (`_jitter`) so a head is the same on every build; they
stand 1.4–2.2 mm proud of the cap, so the hair reads as strands instead of a helmet. Used by the short crop (26
locks, `t_end` -0.006), long (24 + a curtain of 13 hanging locks from the nape down past the collar, each of its
own length and a curled end), ponytail (24, the tail unchanged), the mop (26, `t_end` -0.046, over the fringe) and
the afro (two lumpy blobs now — a low wide dome 0.033 at `h0 + 0.0245` and a smaller 0.0235 lobe over the crown —
instead of one tall narrow dome that read as a chef's hat). The buzz cut's comb got finer (13 grooves, rip 11).
`hair_cap` also tucks a ring under its hairline (`k` 0.985, the edge ring) since turn 734.

**Face.** `sculpt_offset`: muzzle 0.022 → 0.016, chin 0.030 → 0.044 (a chin instead of a sloping jaw); the
under-chin rings of the three faces moved forward; `CRANIUM` got two extra rings rounding the crown
(0.0250/0.0302 and a closed tip at 0.0337 instead of a flat fan at 0.0325). Noses: the three shapes' z-planes
moved 0.02–0.07 skull radii forward (a nose that projects 3.9 mm past the lips, it was 1.6) at 0.86 width,
`depth` 0.72; the nostril pair follows (`nostril[2]` -1.03/-1.018/-1.040). Lips: 0.42 of the tube radius proud
(was 0.55), heights 0.042/0.050, corners rolled back into the skin (`tuck` 0.014 squared towards the corners),
a thinner seam (0.015, width 0.80) — the mouth was a 2 mm muzzle in profile. Ears: the flat oval plate gained a
rolled helix rim (an 11-point loft of the outline, 1.05 mm, 1 mm proud).

**Hands.** Palm 16 sides (was 12), the four knuckle beads replaced by one ridge across the finger roots (a 9-ring
loft, 0.0021 over each knuckle), fingers 10 sides (8) with a swelling at the MCP and PIP joints (r 0.00212 /
0.00208) and a rounded tip station (0.00062); the thumb is 10 sides too. Same weights (the 15 FINGER_WEIGHTS
entries plus one for the tip station).

**Boots.** `shoe()` is a five-station, twelve-side loft along the foot (heel back, heel, instep, ball, toe) instead
of three stations of six sides; the boot gains a toe-cap band, a shaft in 12 sides with a turned cuff
(0.0186·girth) and four lace bars; the sole loft is 3 mm thick, narrower and its stations follow the shoe's own
underside (`boot_bottom(z)` reads the stations' `dy - sy`), its tip at -0.0492.

**Poses eased (renderer).** `frame3d.cpp`: the collapse of a body that went down eases towards the game's frames
(`mFall += (target - mFall) · clamp(sWorldDt · 16)`), so a knock-down (8 frames) and a body that is simply lying
(no frames at all — it used to cut from standing to flat in one frame) both go down as one motion; the fall
through the air eases its 17-frame flail (`mAirFall`, rate 18/s), and the eight frames of a car climb ease
(`mClimbT`, rate 20/s) — the same per-body easing `mSmoke`/`mPunch`/`mAttack` already had.

**Numbers.** Ped GLB 23 436 → **33 556 tris**, 59 primitives (hair 13 156 of them, one cut drawn per body);
`110 models…` → hidden test `138 models, 567 069 triangles, 0 failed`; previews in `pedpose.py`
(`airfall`, `prone`, all nine hair styles, three faces).

## Faces, and the poses that carry a gun (turn 753)

**The head comes up in a run** (`models3d_draw.cpp` `JointPose`, mirrored in `pedpose.py` `joint_pose`). The chest
leans 31° into a run (pelvis 0.05 + Spine 0.06 + Spine2 0.06 + Spine3 0.07 + chest 0.21 rad) and the neck chain took
back only ~0.05 rad, so the face pointed at the road: head pitch measured +26…+28° in the run, +33.5° running and
aiming, +6.3° standing and aiming. `Neck2` / `Neck` / `Head` now take the lean back — `+0.10 / +0.20 / +0.10 · run`
and `+0.02 / +0.03 / +0.01 · attack` — for head pitch +3.1…+5.4° in the run, +7.2° running and aiming, +2.8° standing
and aiming (walk unchanged, 2.6°).

**The two-handed hold re-solved.** `kTwoHandCarry` / `kTwoHandAim` re-solved with a coordinate-descent search over
{twist, roll, lean, elbow, wrist, wrist_yaw} × 2 arms against `pedpose.build_bones` (barrel level and straight, gun
upright, the left palm on `SUPPORT_POSED`, elbows below the shoulders and inside the body). Carry: yaw +10.9° → 0.0°,
cant 72.9° → 77.9° (up = +Y is 90°), support 11.4 → **1.9 mm**, muzzle −17.1° → −12.1°. Aim: cant 87.4° → 90.0°, yaw
1.5° → 0.0°, support 9.1 → 5.0 mm, muzzle 0.8° → 0.0°.

**The kick is the weapon's own.** `frame3d.cpp` scales the shot's recoil impulse by weapon type — shotgun ×1.30,
rocket launcher ×1.50, everything else ×1.0 (the rapid guns keep their 0.45) — and `recoilClamped` in
`PrepareJointPose` (and `rc` in `pedpose.py`) clamps at 1.4 instead of 1.0. Muzzle climb from a level aim: pistol
19.0°, shotgun 25.4°, rocket 27.6°, SMG 6.1° (rapid), a two-handed gun at impulse 1.0 13.4°.

**Faces** (`build_ped.py` `sculpt_offset`, `build_face`): the brow ridge ran only over the eyes and the forehead
stood ahead of it (no brow in profile) — now `0.66 + 0.34·g(|X|, 0.34, 0.24)` and 0.072 skull radii forward; the chin
came forward (0.044 → 0.058, muzzle 0.016 → 0.020); the nose is wider (`nose_w·0.86, depth 0.72` → `nose_w·1.04,
depth 0.70`). Profile at x = 0, face 0 (metres from the head joint): brow −0.0291 → −0.0296, chin −0.0290 → −0.0295,
nose tip −0.0329 → −0.0328. Hair and beards quote `skull_at`/`skull_front` and follow.

## The beards on every face (turn 796)

**What was wrong.** The stubble was a 0.5 mm shell with rows at fixed heights, but the skin evaluates
`sculpt_offset()` only at its own ring heights and its faces are flat between them: where the profile turns a corner
(the chin ring into the jaw ring) the flat skin face stands in front of the sculpted surface and the shell cut behind
it — a band of skin across the chin on every face (face 1 the worst, 3 213 px). The moustache, the goatee and the
full beard were one shell sized on `skull_at_widest()` (the widest of the eight faces), so the narrow faces poked
through the chin and the single cheek angle could not sit on every face's mouth corner (the mouth half width runs
0.29–0.40 skull radii).

**Now.** All four beards are built per face shape: `ped_beard_1_f0..7` (moustache), `ped_beard_2_f0..7` (goatee),
`ped_beard_3_f0..7` (full beard), `ped_beard_4_f0..7` (stubble); `PedPartOf`/`PedWears` pick the one of the face an
instance wears (the `_f` suffix the skin and lips already had). `build_ped.py`:
- `face_hair_shell(table, material, rows, sides, out)` — the old `stubble_shell`, now for every beard: rows of
  (height, start angle, end angle) on the face's own sections through `sculpt_offset()`, `out` metres proud
  (0.5 mm stubble, 0.8 mm stubble cheek, 1.2 mm beard chin, 1.5 mm beard cheek).
- `rows_with_rings(rows, table)` — the face's own ring heights become rows, so the shell's bands are the skin's
  bands pushed out.
- `beard_angle(table, y_rel, x_target, out)` + `cheek_rows(table, mouth_x, out)` — the beard line is laid out in x:
  the cheek patch's front edge stands on that face's mouth corner below `BEARD_LINE_Y` (−0.0142) and climbs
  diagonally to the sideburn at `BEARD_TOP_Y` (0.0030, angle 1.30), the patch ending at `BEARD_SIDE_A` (1.52) in
  front of the ear; the angle is solved by bisection per row.
- `moustache(material, table, mouth_w)` spans that face's own mouth (`MOUTH_LIP_Y` −0.0142, its underside on the
  upper lip); `chin_band(...)` runs from under the lowest section to `LIP_BOTTOM_Y − 0.0006` (−0.0218), just under
  the lower lip, so the bare mouth is the lips' own outline instead of a rectangle of skin.

`skull_front_widest()` is gone; `skull_at_widest()` stays for the hair.

**Measured** (front view of the head, 0.1 mm samples, skin pixels in front of a beard pixel): stubble 3 213 → 60
(face 1), 642 → 3 (0), 66 → 0 (2), 0–34 on faces 3..7; goatee 2 581 → 0 (2), 223 → 0 (5); full beard 1 901 → 0 (2),
381 → 0 (5) — what is left is the moustache's underside tangent, embedded in the skin. The model carries 32 beard
materials (80 → 101 materials, 23 570 → 27 204 faces per build; the three peds 2.28 → 2.64 MB each).

## The beard line, the hero's receding hairline and eight faces (turn 764)

**Beards.** The full beard's cheek patch and the stubble's had one angle for the whole height of the face, so they
read as a rectangle cut off in a straight line at the sideburn and at the mouth corner. The full beard's patch now
takes a per-row `t0` (0.58 → 1.30 rad, mouth corner → ear), its under-chin band reaches a row lower; the goatee is a
chin patch on the skull's sections (`hood`, ±0.60 rad) instead of a ball on the tip of the chin; the stubble's cheek
rows sweep ±0.60 → ±1.10 → ±1.34 with three rows up the sideburn. `modelsheet.MATERIAL_COLOURS` gained the
renderer's stubble mix (`ped_beard_4`: 0.60 skin + 0.26 hair) and `ped_beard_4_f0..7` all carry a base colour.

**Hero's cut `ped_hair_9` (HAIR_RECEDE).** `hairline(0.0130, 0.0208, −0.0010, −0.0170, front_a=0.42, temple_a=0.90,
side_a=1.42)` — the hairline climbs to a high corner over each temple and drops back to the sideburn, with a
three-lock tuft on the centre of the forehead. Ten cuts now (`ped_hair_0..9`); the player defaults to hair 9,
beard 4, face 1; the NPC hash is `% 10` for hair.

**Eight faces.** `build_ped.blend_face(a, b, t, nose_len, nose_w_mul, mouth_mul)` mixes two authored shapes (rings,
nose sections, nose width, nostril, mouth width); `FACE_SHAPES` is 8 now (0..2 unchanged, 3..7 blends). Materials
`ped_skin_f0..7`, `ped_lip_f0..7`, `ped_seam_f0..7`, `ped_beard_4_f0..7`; `PedPartOf` accepts `_f0..7`, `AddPed`
takes `face % 8`, `frame3d.cpp` hashes `(hash >> 21) % 8` — only the player is fixed (`REG2_3D_PLAYERFACE`,
`REG2_3D_PLAYERHAIR`, `REG2_3D_PLAYERBEARD`). Ped 34 556 → 42 013 tris, 80 materials.

## The soles on the pavement, the lash line and the ear fold (turn 762)

**The ground.** A ped's boot sole reached y = −0.0196 while the renderer stands a body with its origin on the road
(`models.vert.glsl`: the prone tilt turns a body about y = 0), so a quarter of every boot was under the pavement and
the drawn body was 95.6 % of the sprite's own length, shifted down 4.6 %. `ped_spec.json` now carries
`"ground_lift": 0.0196`; `build_ped.py` adds it to every vertex and every bone after the UV pass (and warns if the
lowest vertex is not within 0.6 mm of y = 0), and `build_weapon.py` adds the same `PED_LIFT` to every `wpn_*.glb`
after its SCALE pass so the grip stays in the fist; the palm-support check uses `SUPPORT_POSED_LIFTED`. The pickups
(`obj_*.glb`) are exported before that pass and are untouched. The two-handed hold and the cigarette pose live in
model space and move with body and gun together — no table changed. Measured: ped bbox y −0.0196…+0.3839 →
0.0000…+0.4035.

**Eyes / ears.** An upper-lid lash line (the hair's material, radius 0.0125·s at the centre, at `eye_front − 1.1·r`
— in front of the white, since the lid's own face already touches the white's front plane) and the ear's inner fold
(antihelix, a 7-point arc at 0.58/0.60 of the ear's radii) plus a lobe. Ped 34 156 → 34 556 tris.

## The shoulder cap as a quarter turn (turn 743)

**`loft()`'s ring frame (turn 747).** `loft()` took each ring's frame from `u = d × up` with `up` switching from
(0,1,0) to (1,0,0) at `|d.y| = 0.9`, and on a path in the xy-plane `u = (0,0,d.x)` on the first branch but
`(0,0,−d.y)` on the second — the frame **flips sign** where the path crosses the threshold. The shoulder's quarter
turn does exactly that between its last two stations, so those quads were a bow-tie band half a turn round the tube;
the sleeve's twisted quads and the arm's own crossed and the skin showed at the top/back of the shoulder (what shows
in the game as a skin fleck on a jacket shoulder, 5–17 px in a 500 px render from behind). The frame is now carried
over from the previous station (`u·u_prev < 0` → `u = −u`): an even-sided ring is the same polygon either way, so
this only re-indexes the vertices — every material's vertex set is identical before and after. `deltoid()` also
drops the whole cap by `sh[1] − (SHIRT_PROFILE[-1][0] − 0.0006) + 0.0145·arc[0]·1.07·girth`, because the shirt's
shelf (`torso[1] + 0.072`) does not scale with `height_scale` and on build 2 the cap stood 1.6 mm above the shirt.
Sweep of 6 poses × 6 looks × 24 views per build: ped_000 / ped_158 / ped_316 clean (only the wrist gap in the jump
pose is left).

**`deltoid()` in `tools/models/blender/build_ped.py`.** The shoulder cap used to sweep outboard to the arm and then
drop 18 mm in one 3.9 mm segment — a ~30° corner on a 14.5 mm ring. A tube cannot turn tighter than its own ring
radius without folding through itself, and the bare arm is the 0.84 copy of the same tube, so the sleeve's surface
came out *inside* the skin's and a wedge of `ped_skin_arm` showed at the top of the shoulder in every sleeved look
(59 px in a 900 px `pedpose.strip` at the walk's contact frame, 99 at the run). The ring centres now ride a quarter
circle of radius 0.018 about a centre 0.018 inboard of and below the joint, from the shirt's shoulder shelf down to
the arm axis (`arc` 0.12 … 1.0, weights unchanged), so the turn is 18 mm against the widest ring (jacket sleeve
14.7 mm) and cannot fold; the top of the tube stays under the shirt's shelf (0.3076) all the way to the neck side and
the outer shoulder keeps its old arch to ~1 mm. No additive sleeve margin is needed any more — the sleeve is an exact
homothetic copy of the skin tube. The ped GLB is 33 556 → **34 156** tris; visible shoulder skin pixels in the
posed sweep: walk 59 → 0, run 99 → 0, aim 27 → 0, idle 18 → 0 (the jump/smoke remainder sits at the wrist, between
the cuff and the palm). Previews in `pedpose.py`.

## Turn 252: visible car damage, Schmidt height, paint smoothing, gun hold, shadow density

- **Dents you can see** (`models3d_draw.cpp`, `uDent`): the corner strength is now `0.55 + 0.45 · damage` and the
  vertex shader uses it straight (`0.085` cells along the normal + `0.018` wrinkle) instead of squaring it; a corner
  the game flagged moves ~0.043 cells (9 % of the car's width) on the first hit, ~0.079 at full damage. The
  no-flag fallback starts at `damage 0.12`. `REG2_3D_CARDBG=1` logs a hit car's `mDamage` / `mDamagedAreas`.
- **Schmidt (car 36)**: the `hypercar` shape no longer overrides the height with 0.66; it uses the profile's 0.84
  (0.2475 → 0.312 cells of roof, length and width matching the sprite plan unchanged; the wedge is kept by the low
  belt and the glass canopy). Rebuilt from `assets/specs/cars/car_spec_036.json`.
- **Lacquer** (`AnalyzeCarSpritePaint`): wider paint mask, highlights grown into the paint, Gaussian shade field
  (σ 2.2, 9×9) instead of the 5×5 box, paint written as `paint · detail` + soft sheen. `REG2_3D_CARPAINT=0` is the
  A/B switch.
- **Ped gun hold** (`JointAnim`): shoulder 0.26–0.34 rad + elbow 0.62–1.28 rad so the barrel (which points down the
  hanging arm in the weapon's rest pose) ends level instead of up over the shoulder; the two-handed left arm rolls
  −0.42 across onto the gun's fore-end; the carry pose keeps the muzzle low. `REG2_3D_TESTWEAPONMODEL=<0..3>` shows
  a weapon in the test body's hand.
- **Shadow sharpness, top-down vs TPP**: the same sun map at different densities — 0.63 cm/texel top-down
  (52 cells / 8192), 1.56 cm near cascade (64 / 4096), 6.8 cm far cascade (560 / 8192) — plus the 3D view's
  distance-widened 5×5 kernel (`1 + 1.4·clamp((d − 6)/50)`) that the top-down view keeps at one texel. Numbers and
  the GTA III comparison (blob shadows) are in `RE3-NOTES.md`.

## Turn 253: glass shadows, the corner crush, one shadow box for both views

- **No shadow from glass** (`models3d_draw.cpp`): the panes are 2 mm off the cabin and their back faces in the depth
  pass threw a thin bar of shadow onto the body along every pane edge — the dark "beams" standing out of the cars.
  Glass meshes were skipped in the sun and lamp passes here; turn 264 replaced the skip with a push (`uShadowPush`,
  `glassPush = -0.020`), so a window casts again while a pane over paint still cannot write ahead of the paint.
- **Corner crush** (`uDent`, vertex shader): a position-only displacement along the car's own axes (0.62 × half
  width, 0.34 × half length, 14 % sag, a buckle wave), so every mesh at a seam moves together; tyres and rims get a
  zero `uDent` (per-mesh uniform). The CPU strength is `0.55 + 0.45 · damage` from the game's corner bits.
- **Shadow parity**: `kNearShadowExtent` = `kTopDownShadowExtent` = 32 cells, both maps 8192 (0.78 cm a texel);
  `ShadowTaps` widens the 5×5 kernel only for the far box (`widen`), so the same shadow has the same edge in both views.
- **HUD/menus**: `gbh_api.cpp` `DrawPrim` treats a screen quad (z 0.0001) as never world-lit — the modern sun no
  longer dims the HUD at night.
- **Peds**: `PedIsDown(Char*)` adds the lying/falling/knocked animation states.
- **Models** (`tools/models/blender/build_car.py`): spear/belt strips follow the flank, mirror on the cabin's own
  section, screens clamped to the cabin width, `REG2_BUILD_SKIP=wipers,seams,...` to leave a detail out; all 83 cars
  rebuilt.

## Turn 258: crane, lying arms, car trim, road tilt, tools

- **Crane**: turn 258 built models for the parts of `Source/Cranes.cpp`'s crane; turn 259 dropped them again (the
  arm is a sprite, not a machine the game ever had) — see the turn 259 section below. `REG2_3D_TESTCRANE=<angle>|<x>,<y>,<a>`.
- **Lying arms**: the prone sprawl is a roll in the body's coronal plane (arms lie on the ground), not a 2.3 rad X
  raise that pointed out of the pavement once `uProne` tipped the body over.
- **Car trim**: belt strip, measured vent plates and the belt-height mirror box removed from `build_car.py`; door
  seams now on the span's own side and present in every builder; all 83 cars rebuilt.
- **Rounded screens**: `glass_band_params` defaults a missing corner measurement to the clamp's own share (0.22),
  and unmeasured screens round too.
- **Ramp lean**: `CarSlopeTilt` samples the road at the four corners of the car's footprint and eases pitch/roll
  into `mTilt` (`uTilt` in the model shader); zero on flat road (`REG2_3D_TILTDBG=1`).
- **Tools**: English everywhere, `ROOT` fixed in `modelviewer.py`, `detail_textures.py`, `audit_car_models.py`.

## Turn 259: map border, pickup beds, crane as its own art, lower trucks, top-down water

- **Map border**: the wall the 3D view put around the level was the map's invisible border collision word
  (`0x0c00`, tile 0) dressed with a neighbour's facade tile; a wall word with no tile on the border is skipped and the
  hole dressing treats out-of-range x/y as solid. `pick` at the old wall returns water (608) now.
- **Pickups** (41, 69): the cargo box is lofted only to the bed floor, whose lid faces are the floor (`TRIM`), with
  rim walls, headboard, tailgate and five floor ribs up to `cargo_top`.
- **Crane**: `build_crane.py` and the crane `obj_*.glb` files removed; `HideSprite` draws each crane part with its own
  sprite art through `AddFlatSprite` — flat, where `Crane::UpdateCraneSprites` puts it, lifted by `CranePartLift`
  (base onto the quay, jib to `kCraneJibHeight` 1.8, hook at its depth) and turned by the crane angle.
  `EnsureVisualShape` is called first (the objects are created through the pool and the part is not measured until
  something draws it). The parts stay at the game's own z — only the base is lifted, from two cells under the quay
  onto it — and the arm, with the rotor, ropes, counterweight, trolley and hook, one cell above the quay
  (`kCraneArmLift = 1.0`), enough for a car to pass under it, held by a mast model one block tall
  (`tools/models/blender/build_crane_mast.py` -> `obj_137.glb`), the only modelled crane part left. Drawn from
  `gCranePool_D9C` every frame (`AddCraneArt`), not through `HideSprite`,
  whose sprites are only seen inside the game's ten-cell drawing range; flat cards now cast their own silhouette in
  the shadow passes too (`uFlat` kept in the depth branch of the sprite vertex shader).
- **Heights**: tractor 1.04 -> 0.96, truck 1.00 -> 0.94, bus 0.95 -> 0.90, builder caps 0.80/0.94/0.90 -> 0.74/0.86/0.82;
  all 83 cars rebuilt (Truck Cab 0.68, SX 0.71, Fire Truck 0.70, Bus 0.77 of a cell).
- **Top-down water**: the pointer match never hit (`[waterdbg] 2D prims` = 116k textured, 0 water): the map renderer
  flags its water by tile number now (`PortWorld3D::IsWaterLidTile` -> `kGbhFlagWater` -> `RS_WATER`), and
  `SceneWater` lifts its Fresnel floor to 0.30 when there is no planar mirror (`uReflectionOn` 0).

## Turn 264: complete vehicle shadows, soft moon shadows, docs merge, automatic push

- **The depth passes keep the side that faces the light** (`frame3d.cpp` far sun pass, lamp pass; state set in
  `models3d_draw.cpp` `Draw`): the sun and lamp maps were drawn with `glCullFace(GL_FRONT)`, which stored the far
  side of every model — a depth a car's height below its roof — and shortened every vehicle shadow to a stub. The
  models now draw in a depth pass with culling **off** (`if (shadowPass || lampPass) glDisable(GL_CULL_FACE)`),
  which is also what the sprite cards needed, so the model drawer fixes the state itself instead of inheriting it.
- **Glass casts again** (`models3d_draw.cpp`): the glass meshes are drawn in the depth passes like any other mesh and
  pushed into the body by a new vertex-shader uniform `uShadowPush` (`glassPush = -0.020` cells) instead of being
  skipped — a canopy that *is* the body's surface (bubble 046, teardrop 036, the canopy cars, the beetles) is back
  in the map, while a pane laid 2 mm off a painted cabin cannot write ahead of the paint.
- **The moon's shadow is a penumbra, not a daytime shadow** (`BuildSun` in `frame3d.cpp`, `UploadLight` in
  `pass3d.cpp`): `moonStrength` 0.75+0.20·`moonRise` → `0.28+0.14·moonRise`, the shadow floor `mShadeLo` +0.16·night
  (0.66 at full night), and `mShadowSoft` (the 5×5 kernel's spacing in texels) 1.0 + 2.4·night. Measured at hour 1.5
  and 2.5 (`gameapi.py hour`, hidden run): the shadow is a faint, wide smudge instead of the sun's crisp outline.
  **Turn 387 supersedes the numbers**: at 0.28-0.42 and the 0.66 floor a moon shadow was a 10-14 % dip and no
  building cast one at night. `SunForState` now has `moonStrength = 0.50 + 0.10·moonRise` and
  `mShadeLo = 0.50 + 0.10·night` (0.60 at full night) — a **20-24 % dip** — with `mShadowSoft = 1.0 + 0.8·night`
  (1.8× instead of 3.4× the texels, so a shadow keeps an edge), and the shape sits on the ambient term only (see the
  `Shade` row above: a lamp pool fills a moon shadow in by its share). Measured: noon frames pixel-identical
  (0.02/255), midnight frame means −4 % 3D / −7 % 2D against the old numbers, fence and block shadows visible at
  night.
- `docs-3d/NEXT-PLAN.md` was merged into the "Open items" section of `docs-3d/STATUS-3D.md` and deleted; the
  pointers in `STATUS-3D.md` and `PLAN-3D.md` were updated.
- **Pushing is automatic**: `tools/repo/git-hooks/post-commit` (installed with
  `git config core.hooksPath tools/repo/git-hooks`) pushes every `main` commit in the background, and
  `.github/copilot-instructions.md` now tells a session to commit *and* push each turn, run the ledger check after
  the commit, and how to run the game windowless.

## Turn 265: shadows reach their casters, shots follow the crosshair, car materials

- **Bias and receiver lift** (`scene_shader.cpp`, `SceneShadow` / `ShadowTaps`): 0.07 + 0.045 → 0.02 + 0.020 cells.
  Both slide a shadow away from its caster by (lift + bias) / tan(elevation); the old numbers left a ~17 cm gap
  between a post and its own shadow.
- **Sprite shadow card** (`models3d_draw.cpp`, `kSpriteVS`): in a depth pass the card is built from the camera's
  right/up axes (`uRight`, `uUp`) — the same billboard the colour pass shows — instead of standing at the object's
  rotation; flat cards (crane art, decals) stay on the ground.
- **TPP shots** (`port/src/twin_stick.cpp` `FreeAimAngle` / `ShotAngle`, `Weapon.cpp`, `Ped::ComputeAimAngle`): in
  the 3D view a shot leaves along `CameraYaw()` (the reticle's own direction), not the body's facing, so it lands
  where the crosshair is even while the body is still turning.
- **Car materials** (`models3d_draw.cpp`): `car_tyre` 0.025/10 (rubber), `car_chrome`/`car_rim` 0.62/190 with
  `uMetal` 1.9, `car_lamp*` 0.46/150, `car_trim`/`car_underbody` 0.07/26, `car_paint` 0.34/64 + `uMetal` 1.0,
  `car_bumper` 0.26/36, glass 0.18/96 — the model already splits these materials in `build_car.py` `MATERIALS`.
- **Where the 3D layer lives**: `port/3D` (the fork's 48 files) and `assets/models` stay where they are; the
  upstream tree (`Source/` outside `3D/`, `port/`, `3rdParty/`) is untouched. Moving the 3D sources would rewrite
  include paths in five upstream `port/` files and 18 doc/script references for no functional gain.

## Turn 266: car model audit and the rubber material

- `tools/audit/carcheck.py` — fleet-wide consistency audit of `assets/models/cars/*.glb` against
  `assets/specs/cars/car_spec_*.json`: materials carried, the windscreen's bow and its split-screen gap measured on
  the mesh, the tyres against the body's flank. Flags missing materials, a missing split screen, a proud tyre; `--json`,
  `--only`, `--all`.
  Since turn 295 the `plan` column is the model's footprint against the sprite's own 25 stations (half width at
  the station's z, sum(min)/sum(max)); `PLAN_IOU_MIN = 0.90` flags a car under it — the fleet sits at 0.909–0.990,
  mean 0.958, 0 flagged.
  Since turn 296 the `door` column is the worst end of a door panel (`car_paint_door_<n>`) against the doorway
  `door_art` measured (lifting doors skipped), `DOOR_SPAN_TOL = 0.030` — the fleet sits at ≤ 0.023, 0 flagged; the
  builder's `screen_bow_warp` now also bows the one-box/cab/tractor windscreens and `door_spans()` splits an
  overlap between two doors at its midpoint (measured door against estimated: the measured one keeps its span).
- `build_car.py`: the `car_tyre` material is no longer merged into `car_trim` (the underbody still is, the rim still
  folds into chrome), so the renderer's per-material shading reaches the rubber.

## Turn 267: pause menu camera, car audit reference

- The camera input (`PollMouse` in `port/3D/frame3d.cpp`) is ignored while `PortPauseMenu::IsOpen()`; the mouse
  motion is drained so the view does not jump on RESUME.
- Turn 349: relative mouse mode is left while the pause is open (it used to stay on, so the cursor stayed hidden and
  locked and the pause could not be driven with the mouse in the 3D view); the warp into relative mode on RESUME is
  discarded so the camera does not snap.
- Turn 420: `port_MouseEndFrame` also leaves relative mode whenever a menu owns the mouse or the game is not running
  — the frontend after a quit (the results screen and the main menu) stopped calling the 3D frame hook with the
  mode still on, so the cursor stayed hidden and pinned there.
- `tools/audit/carcheck.py` measures a tyre against the whole model's silhouette at the axle (not the paint alone):
  the fleet is clean (83 cars, 0 flagged).

## Turn 304: pause-page layout and typography

- `BRIEF`, `MAP`, and `STATS` open as direct tab content; their redundant `BACK` row is hidden while Escape still
  resumes the game. Map clicks outside its viewport continue to reach the bottom tabs without changing map drag or
  waypoint handling.
- The map now draws only between the fullscreen header and tabs. Its legend uses the main-menu font; compact control
  hints stay within the right column. `OPTIONS`/`GAME` pages show the tab/resume controls instead of a blank hint area.
- Verified with a Linux build and hidden 2560x1440 run: map header and legend stay separate, the full tab bar remains
  visible, right switches directly to statistics, and Escape resumes.

## Turn 305: the car sprite as a baked texture and the model's own uv (`REG2_3D_CARSHEET`)

The car no longer projects the sprite in the fragment shader. Every face of a paint material in `car_NNN.glb` carries
the uv of the sprite atlas region it samples, and the renderer builds one **car sheet** per sprite from the game's own
recoloured sprite; the shader samples it at `vUv` like any textured model (`uPlanTex = 0`, `uPaint = 0`).

- **Atlas layout** (fixed; `PLAN_UV_REGIONS` in `tools/models/blender/build_car.py`, `kSheetPad`/`kSheetPlan` in
  `port/3D/models3d_draw.cpp`), each region inset by 0.008:
  `plan` u [0, .75] v [0, .75) — the sprite seen from above; `flank` u [.75, .875] (left) and [.875, 1] (right)
  v [0, .75) — u = the height fraction (sill 0 → roof 1), v = along the body; `rear` u [0, .5] and `front` u [.5, 1]
  v [.75, 1] — u = across the width, v = the height fraction.
- **Builder** (`build_car.py`): `bake_plan_uv()` writes the uv of every paint face from its rest-pose position and
  its normal; `forced_panel_uv()` tags the faces that stand over the sprite's tyres (arch lips, `rounded_rail`
  mudguards, Beetle fenders) so they take the flank panel colour, not the plan's wheel pixels. The height fraction is
  `min(model top, model width)` — a roof aerial does not count. **Canopy glass (turn 390)**: `add_glass_panel(plan_art=...)`
  sets `GLASS_PLAN_UV`, so `add_face` writes `uv_role` 2 and `bake_plan_uv` gives those faces the plan uv of their
  (x,z) — the Schmidt's teardrop canopy strips and the Stinger's windscreen/rear screen read the sprite's own glass
  band; the door/side glass panes keep (-1,-1) and the flat slot-8 tint.
- **Renderer** (`models3d_draw.cpp`): `BuildCarSheet()` / `UploadCarSheet()` / `CarSheetTexture()` build the sheet —
  plan = the analysed sprite at its art rect (upscaled, blurred as before); flanks = the rim band by height plus one
  panel colour per side; ends = the end band by height plus one panel colour per end; strip rows whose band is much
  darker than the sprite's median side row (the tyres) borrow the nearest body row.
  `REG2_3D_CARSHEET=0` draws with the old shader plan path (`PlanUv`/`PlanRimUv`, rim/end/class textures) for an A/B;
  `REG2_3D_CARSHEETDBG=1` writes each sheet to `/tmp/carsheet_NNN_WxH.rgba` and logs its size and band columns.
  In sheet mode `UploadSpriteTextures` does not upload the rim/end/class textures (only `mScale` is kept: the sheet
  tier reads it; turn 390) — but it **still uploads the sprite's own texture (`mId`)**, because the billboard pass,
  the flame stream and the depth pass's sprite cards sample it (turn 416: skipping it made every object billboard,
  pick-ups included, vanish in the 3D view). The shader's glass faces with a uv (`glassArt`: `uGlass > 0.5`, `vUv.x >= 0`,
  `uPlanTex < 0.5`, `uHasTexture > 0.5`) take `texel.rgb` from the sheet instead of `uColour`.
- **Turn 344 — no smeared sprite bands**: the flank region is now the rim band **averaged along the whole body** into
  one colour per band column (`bandProfile[side][k]`, wheel rows mapped away via `rowUse`) blended into the
  side's panel colour above `spanFlank` (`band · texelX / height · 2`, clamped 0.18..0.70) — no per-row sprite pixel,
  so the art's windows, doors and handles never land on the 3D flank as blocks; the flank reads as a lacquer with the
  sill shading. The end regions average the sprite's end rows across the car's width into `endProfile[front][step]`
  the same way. The plan region pulls a non-glass texel brighter than `1.15..1.60 ×` the paint base back to the paint
  colour scaled by that ratio (`SheetSmooth`), so the sprite's baked glints read as brighter lacquer instead of pink
  patches (the Schmidt fender). `bake_plan_uv` no longer sends steep shoulders or faces between the end bands to the
  plan: they wear the flank panel (`panel`), so the sprite's top-down windows never show on painted shoulders.
  Rebuild: `tools/models/blender/build_car.py` (all 83 models carry the new uv roles).
- **Turn 345 — clean seams and no body through the panes**: `FlankTexel`'s fade into the panel colour is
  `SheetSmooth(0.0f, 0.32f, above)` (was 0.10..0.78 over the whole height): the band's dark edge colour no longer
  reaches the upper flank, where a box body's twisted corner triangles showed it as zigzags. `bake_plan_uv` sends a
  face within the rim band of the widest point in x (or within the end band in z) to the flank/end region even when
  it faces up — the plan's outline ring and first/last rows are the sprite's bumper art, not roof. `loft_quad`
  splits a twisted ring-to-ring quad along the inner diagonal (the exporter's outer one stood 2.5 mm proud of the
  bilinear surface the glass is 2.2 mm off and came through the windscreen panes at their rounded corners).
  `add_screen_glass_panel`'s rows crowd at the pane's ends (17 shares: 0, .015, .04, .075, .12, .18, .26, .36, .47,
  .58, .69, .78, .86, .92, .96, .985, 1) so the corner arc is a curve and not a step.

**Turn 594 — rim/end outline skip, cleaned ends, paint flake.** `BuildRimStrip`/`BuildEndStrip` start one pixel inside
the silhouette on rows/columns 8 px or wider, so the 1 px outline no longer fills column 0 of the flank band (the door
sill) or the first row of the end band; the band measurement still uses the original pixels. `BuildCarSheet`'s
`endCols` reads `cleanArt` (outline-ring averaged) while `colEndTop`/`colEndBottom` keep the raw silhouette geometry.
`uMatKind = 5` (paint) gives the lacquer a faint model-space flake grain (±2.75 %, `fwidth`-faded) next to the tyre,
lamp and trim patterns.

**Turn 588 — classifier chroma distance.** `CarChroma(r, g, b, &cr, &cb)` returns YCbCr-like chroma (r−luma, b−luma,
×0.85, calibrated to the old normalized-rgb distance on mid tones). `BuildCarMaterialMap`'s `cdist`, the `0.10` paint
cluster gate in `refinePaint` and the roof `0.075` same-paint gate all use it instead of dividing by `r+g+b`, which
made the distance unstable on dark paints and shadows.

**Turn 587 — outline cleaning, 2D ends, part detail.** `SpriteWithoutOutline` replaces the silhouette-ring pixels
with the average of the opaque interior pixels beside them; `BuildCarSheet` builds the plan and the end regions from
that cleaned copy (the rim/end band measurement still reads the untouched lacquer copy). The rear/front regions keep
the sprite's 2D art (`endCols[front][column][step]` from `colEndTop`/`colEndBottom`, bilinear across the width and
inward from the silhouette, fading into paint above `spanEnd`) instead of one averaged `endProfile`; the `sharp` copy
of `scaled` is gone. `CarSheetTexture` builds the sheet at the size of the first car that wears the sprite; the burnt
cars of one class, which share a sprite at different sizes, share that sheet too.
`Draw()` passes `uMatKind` (1 tyre, 2 headlamp lens, 3 tail lens, 4 trim; `ModelFrame` row 16.w) and `models.frag.glsl`
adds faint procedural tyre tread/sidewall, ribbed lamp lenses and trim grain from `vPaintLocal`/`vLocalNrm`.

**Turn 585 — sheet correctness and detail.** The plan's highlight pull-back now touches only paint-class pixels
(`SheetChannel(cls, 1) > 127`, the class map's G weight, was `R <= 127` which caught stripes, chrome, lamps and
windscreens). `BlurPaintTextureMasked` runs the lacquer blur as a normalised convolution weighted by the paint
weight and mixes each texel with its sharp Lanczos value by the same weight, so the outline, glass, stripes and
lamps stay sharp while the panel is smooth. `SheetFullTile` fills each region's full tile (padding included) with
`SheetFu`/`SheetFv` clamped to 0..1: the `kSheetPad` margin is edge-extruded from each island and the `.glb` UVs
(`PLAN_UV_PAD = 0.008`) are unchanged. Flanks keep the sprite's rim texels per source row (`flankRows`,
`rowMap` maps row-median-dark wheel rows and class-glass rows to the nearest body row, a 5-tap Gaussian twice along
the body) instead of one averaged `bandProfile`; above `spanFlank` the colour fades to `paint` so the flank and the
`panel`/`roof`/plan roles meet on the same lacquer. `UpscaleLanczos` clamps the premultiplied output to the four
surrounding source texels and the unsharp to the 3x3 min/max (anti-ringing); `SetSpriteTexParams` uses
`GL_LINEAR` for `GL_TEXTURE_MAG_FILTER` when upscaled. In `Draw()` the `"rim"` test excludes `"trim"` for the
material highlight branch (trim tested first), `wheelMat` (uDent) and `uMetal`; `SceneSpecularMap` reads `albedo`
when a material has no uv (peds/lamps/chrome/rims), damage/soot use `vPaintLocal * uScale` with the per-instance
`uSeed` (`ModelFrame` row 13.w) so scratches stay on the car, and the `uDent` waves tilt the vertex normal.

## Turn 308: wheels, arches and fender lips

- `car_wheel_radius()` (`tools/models/blender/build_car.py`) takes the sprite's own wheel measurement as a radius
  (`wheels[].ry` is the tyre blob's half height) and trims the `min(0.066*L, 0.135*W)` formula by
  `clamp(sprite_radius / formula, 0.85, 1.15)`; before it halved the value and clamped the ratio at 0.90, so the
  sprite never changed anything.
- `ARCH_RADIUS` 1.30 → 1.10 (the opening hugs the tyre), the wheel-well drum `arch_liner` margin
  `max(0.018, width*0.050)` → `max(0.007, width*0.016)` (it was a dark disc up to 46–61 % of the body height), the
  arch-lip flare `max(0.012, width*0.042)` → `max(0.007, width*0.022)`.
- One-box builders: `wheel_scale` van 1.30 / bus 1.15 → 1.0 (buggy 1.45 → 1.20).
- **Turn 330**: `tyre_width` takes the sprite's own wheel blob width (`wheels[].rx`), up to 1.35× the formula and
  0.95 of the radius; a blob wider than 1.1 of the radius (the tanker's dual wheel pair, the Spritzer's arch
  smear) keeps the formula's width. Rim `hub_radius` 0.47 → 0.50 R, `rim_inner` 0.19 → 0.21, dish 0.045 → 0.040.

## Turn 311: split rear windows (`glass.rear_window_split`, `glass.rear_post`)

- `SpriteParts._rear_split()` (`tools/cars/spritescan.py`) measures the pillar between the two panes of a split rear
  window as a hole in the glass mask — a run of columns in the middle half of the band with no glass in nearly every
  row and glass on both sides. (`_split_post`, the windscreen's reading, also accepts a brighter centre column; that
  fallback fired on plain rear glass such as the Aniston's, so it is not used for the rear.)
- The spec carries `glass.rear_window_split` and `glass.rear_post` (`x` in half-widths, `w` a share of the body's
  width) beside the windscreen's pair; `build_threebox` hangs the same slim post down the rear screen's rake.
- Fleet: four cars measure one — 0 Romero (0.060), 35 Benson (0.095), 42 A-Type (0.030), 62 Trance-Am (0.034).

## Turn 313: screen panes taper in plan (`half_front` / `half_rear`)

- `SpriteParts._glass_band` (tools/cars/spritescan.py) now isolates **the pane** as the big connected blob of the glass
  mask (small blobs — the chrome streak down a C pillar, glints, stray dark pixels — are dropped) and reads it against
  the sprite's silhouette. `half` is the widest the blob gets; `half_front` .. `half_rear` is the straight taper of the
  pane from the band's first row to its last (Theil-Sen fit; equal to `half` when the art draws none); `corner_front` /
  `corner_rear` are measured against that taper.
- Spec: `glass.windscreen_band` / `glass.rear_band` carry the two extra numbers (0.0 for a band the art did not give).
- `build_car.py`: `glass_band_params` returns them and `band_half_at` interpolates them in every screen path
  (threebox panes and canopy cut, onebox, cabbox, tractor, beetle); threebox evaluates the taper over the sprite band's
  own z span, not the shorter pane.
- Fleet: the Romero's rear window measures 0.44 (roof) → 0.23 (tail) instead of a flat 0.73; the Hachura 0.44, the
  Meteor 0.53 → 0.40, the Z-Type 0.62 → 0.33. Mean glass-width error against the sprites 0.186 → 0.137.

## Turn 314: the apex of a V-shaped rear window (`glass.rear_band.apex`)

- `spritescan.SpriteParts._glass_band` reports `apex`: for a band that narrows (rear panes converging to the tail)
  the classifier's glass mask (`glass_like`, kept before the band rows clip it) is walked past the band while the
  rows still carry glass on both sides of the centre; the last row + 1 is where the panes close. `0` when the
  screen does not close inside the sprite.
- The spec carries it as `glass.rear_band.apex` (a sprite row). `build_threebox` (`rear_wedge`) ends the cabin at
  that row instead of the band end, scales the greenhouse's plan with the measured taper (`half_front` → `half_rear`
  → 0 at the apex), drops the screen's top to the belt there, and lays the glass pane out to the apex as well.
- Fleet: 0 Romero (115.0), 5 Beamer (107.0), 13 Minx (86.0), 35 Benson (105.0), 48 Meteor (102.0),
  62 Trance-Am (108.0), 70 Z-Type (107.0).

## Turn 318: the end panels of the car sheet, and the truck cab's windscreen

- `BuildCarSheet` (`port/3D/models3d_draw.cpp`): the nose/tail panels are the sprite's own end rows — 10 % of the
  art height inwards from each column's silhouette edge, read from the unblurred upscale — placed over the bottom
  `spanEnd` of the face at their own scale, with the car's flat paint above. (Before: the 2-row shaded end band was
  stretched over half the face in the bumper's dark colour, which read as vertical stripes.)
- `_glass_band` also reports `glass_rows` (the first and last rows of the band that carry glass): a truck cab's band
  opens on the cowl while the pane is only its rear rows.
- `build_tractor`: the windscreen's half width is measured against the sprite's half width (capped inside the cab),
  the rake stands on `glass_rows`, and the screen's top sits at `ws_top = win_top * 1.04` under a rounded roof front.

### Model viewer: model folders and the game's sprites (turn 320)

```
python3 tools/models/modelviewer.py                 # models: source assets/models; sprites: reG2 data folder / assets/atlases
python3 tools/models/modelviewer.py --atlases "<reG2>/data/addons/atlases"
```

- `--models` defaults to the source tree's `assets/models`; the startup line prints which folder it used. Every
  subfolder with `.glb` files becomes a group (cars, peds, vegetation, objects, weapons), labelled for the known ones.
- `--atlases` is the atlas packed from the game's own sprite dump (`car_body.json` + `car_body*.png`). Auto-found
  first in the folder reG2 installs into its own folder as `data`: the per-user reG2 folder
  (`~/.local/share/reG2` on Linux, `%APPDATA%\reG2` on Windows, `~/Library/Application Support/reG2` on macOS),
  `$GTA2_DIR` / `$RECOMPLAUNCHER_DATA` / `$REG2_3D_ADDONS` and the release trees; it checks
  `<root>/addons/atlases`, `<root>/atlases`, `<root>/data/addons/atlases`, `<root>/assets/atlases`, then
  `assets/atlases` and `/tmp/atlases`. Each car whose spec `sprite` index is in it gets a sprite card in the info
  panel — the original art, cropped with `art_box` and served at `/sprite/<group>/<id>.png` (4× nearest PNG). Without
  an atlas the card stays hidden and the startup line says so.

### Wheels against the body: the check in the generator (turn 323)

- `check_wheels()` in `tools/models/blender/build_car.py` runs after `add_measured_details`: every face (except the
  tyre, its hub and the wheel-well drum) is sampled at its corners, edge midpoints and centre against every tyre the
  builder made (`WHEELS`, filled by `wheel()`); a point deeper than 3 mm inside a tyre fails the build (exit 1) with
  the tyre's z, the depth and the point count. `REG2_SKIP_WHEELCHECK=1` skips the check, `REG2_3D_WHEELDBG=1` prints
  `[wheelcheck] tyre x … z … r … hw …: N points, worst X mm` per tyre.
- The arch is cut on the face corners as well as its midpoint and the section is clipped to the arch curve at
  `arch_stations` (the circle's own z values), so the floor, the end caps, the bumpers, the seams, the stripes, the
  mud flaps and the interior boxes stay clear of the wheels (see the turn 323 section in STATUS-3D.md).
- The cabin's roof is paint, never glass, except on the bubble-canopy bodies (`shape == "hypercar"`, the Schmidt):
  `glass.canopy` from the classifier no longer decides the cabin's material, so a saloon's/coupe's/convertible's roof
  takes the sprite's own pixels through the plan uv and the panes come from the measured glass bands.

### The Vulkan top-down view (turn 355)

With **RENDERER = VULKAN** the top-down (2D) view is rendered by the Vulkan 3D pipeline: the baked world pass from the
game's own top-down camera (`CurrentTopDownPose`: eye `mCurPos.x, mCurPos.y, mCurPos.z + 8`, focal `mScreenScale.x`,
north up) and the **original game sprites** as billboards in place of the 3D models (`SetSpritesInsteadOfModels`), the
same world/model/sprite pipelines and shared GLSL as the 3D view. The game's tile drawing is skipped
(`PortFrame3D::SkipsWorld2D`), the GL 2D shadow-map path (`TopDownLighting`) and the post pass are off, the 2D
gameplay/HUD/sound listener stay the game's (`TppActive()` is still false in 2D). RENDERER = OPENGL keeps the classic
GL top-down view (tiles + GL shadow maps). `state` reports `renderer=vulkan|opengl` with `view=2d|tpp`.
- **Turn 356 — reverted in turn 363**: the soft PCF ramp in `ShadowTaps` and the 0.16 daylight sky/ground hemisphere were changes made during the Vulkan work that also moved the top-down view's shadow edge and lifted the 3D walls above the top-down tiles. The shared core is back to the hard `step` compare and `sun.mAmbientHemi = night * REG2_3D_AMBIENTHEMI` (0 by day: the flat top-down ambient is the base in both views).

### Wheels sit against the body's flank (turn 365)

- `wheel_seat(axle_z, half)` in `tools/models/blender/build_car.py` places each tyre and its wheel-well drum against the builder's own `flank(z, y)` (globals `WHEEL_FLANK`, `WHEEL_RADIUS_SCALE`), sampled over the tyre's own height (r … 2r, the fender line), not at the plan's widest point: `outer = flank + min(3 mm, tyre_width*0.08)`, `liner_out = flank - 0.006`. The drum no longer hangs outside the bodywork and the tyre no longer pokes out of the panels at its own height. Builders without a flank (tractor, trailer, tank) keep the old formula.
- `tyre_inner_x` (how far an interior box / door opening may reach out) uses the same seat, so interiors stay clear of the tucked-in tyres.
- `build_cabbox`: a pickup's and the tow truck's cargo `cargo_bottom` is the sill (`base`), so the bed's outer skin is the body's flank and the arch circle cuts the wheel opening out of it (the U-Jerk/Pickup/Tow Truck rear wheels are no longer separate balls under the bed). Box trucks keep `base + 0.10 (h - base)`.

### Radar: GPS routes and 3D rotation (turns 397–398)

- The minimap draws two GPS routes along the level's street network (`gRouteFinder` RGEN junctions and
  `mHorzSegments`/`mVertSegments`, Dijkstra over enabled links between junction centres, against a one-way street at
  three times its length): player -> nearest road
  centre-line point -> junctions -> nearest road point -> target, each with its own cache. The mission arrow's
  target (the nearest non-gang `Hud_Arrow` primary/secondary target) is **purple**; the MAP waypoint is **blue**.
  Both are shown at once when a mission arrow and a waypoint exist, each with a dark border, clipped to the radar
  hole/disc and drawn under the markers.
- In the 3D view only (`PortFrame3D::TppActive()`), the radar turns so the top is the direction the character looks
  (`PortRadar3D::RadarRotation()` = `CameraYaw() + pi`); the 2D view stays north-up. The player arrow turns relative
  to the radar and the round radar frame's N badge rotates to stay on north.
- Code: `port/3D/radar3d.{hpp,cpp}`, hooked in `port/src/minimap.cpp` (`View::mRotation`, `ToScreen`, `DrawPlayer`,
  `DrawFrame`, `DrawRoute` in `Draw`), `port/src/minimap_look.cpp` (`DrawLensMap`) and `port/src/minimap_data.cpp`
  (`Reset`). The scanner skin's rectangular frame keeps its own light-bar art.


### HUD STYLE: classic and GTA San Andreas (turn 398, layout redone in turn 399)

**HUD STYLE** in the DISPLAY page, HUD group (registry `port_hud_style`): **CLASSIC** (default) is the original GTA2
HUD unchanged, **NEW** is a GTA San Andreas style layout after `gennariarmando/classic-hud`, built from the game's own
sprites and digit art (`port/src/hud_sa.cpp`, `hud_sa.hpp`):

- top right: the weapon icon in a rounded black frame with its ammo (clips, `K.F.` when infinite) under it (the frame
  stays, empty, when no weapon is selected), the
  white outlined clock (`HH:MM`, hidden when CLOCK is off), the armor bar (white fill, grey remainder) above the red
  health bar, both right aligned with a black border, the big green cash (`$%08d`), the wanted level as the game's cop
  heads, the lives and multiplier digit counters beside the weapon frame (on its left) and the other power-up icons;
  the group runs at `kDigitScale` 0.82 (clock/cash digits 9x16.4), bars 41x7, weapon frame 35 px with a 28 px icon,
  `kCounterScale` 1.05 (lives/multiplier 9x13 digit art, 10.5 px icons), `kAmmoScale` 0.64, `kHudScale` 0.42 (wanted
  head shake) and `kNameScale` 0.62 (bottom names); the cop heads are 17 px with a 23 px pitch. The weapon icon is
  fitted so its larger side is 28 px inside the 35 px frame, so every weapon (widest 89x47, tallest 12x42) fits;
- digit and `$` art (turn 532): the clock's and cash's digit cells are the game's digit strip (user sprite 158)
  drawn from its vector face (the same face the counters and the classic HUD's clock and money use), the
  clock's four and the cash's eight from strips of their own (`RegisterDigits`, `DrawStripDigit`), the cash
  `$` as sprite 16 and the ammo count as font text (`font_remaps_8` remap 6, the classic `DrawAmmo` colour);
  the colours are kept by two palettes the port registers (`RecolourPaletteId`, ids 16000+: the sprite's own
  colours through the white / green recolour) handed to those digit textures, so no game palette or classic
  HUD sprite is modified and the old RGBA digit atlas is gone;
- bottom right: the area name and the car name in the game's zone and car name fonts, fading as in the classic HUD;
- top left: the gang respect bars, redrawn in NEW as smooth bars (see below);
- **the radar is not touched**: MINIMAP, MINIMAP ONLY and MINIMAP STYLE (the scanner or round radar) work exactly as in
  the classic HUD and keep their own switches and rotation; the new HUD only draws over the same frame. While a brief
  shows the radar stands above it (turn 843, `PortMinimap::BriefBandTop`), in both HUD styles;
- **the top right group is a tenth larger again since turn 843** (`kGroupScale` 1.10, `MakeGroupCanvas` in
  `hud_sa.cpp`): the weapon frame with its ammo, the clock, the armor and health bars, the cash, the wanted heads, the
  lives and multiplier counters and the power-up icons all scale about the corner; the bottom names and the
  speedometer keep the HUD's own scale, the gang bars their corner canvas, and the CLASSIC HUD (the original game's
  layout) is untouched.

**Gang respect bars (NEW only)** — `DrawGangRespectSa` in `port/src/hud_sa.cpp`, the same logic as
`Hud_GangRespectBars::DrawGangRespectBars` in `Hud.cpp` redrawn as smooth shapes (the classic bars are skipped under
NEW; classic HUD and the DirectX build keep the original sprites). One row per gang pinned to the screen's top-left
corner (`MakeCornerCanvas`: `UI_X(0)`/`UI_Y(0)` plus the layout), 21 px apart from y 8 at x 10:

- the gang's own emblem (`user_6` sprite 64..70 by `mArrowColour`), then a 62x9 tube in the gang's colour (black
  outline, body, highlight and shadow bands; the colour is the brightest pixel of the gang's `user_6` block sprite
  71..77);
- the respect scale is the original's: respect runs -100..100 and a block is lit every **20** either side of the
  **always-lit centre block** — 4 blocks right (20, 40, 60, 80) for positive respect, 4 left for negative — at a
  4.4 px pitch (the classic 5 px at 62/71); unlit positions keep a rib;
- the sign sits **inside the tube's end**: the plus at the right end while respect is not hostile (-19 and up), the
  minus at the left end while it is (below -19, the `IsRespectNegativeForPlayer` threshold); at the extremes (-100,
  100) the sign blinks like the classic one on `gpRng->get_cur_rng() & 0xF > 7`;
- the three mission respect dashes under the tube are always there as dim marks (as in the classic tube art) and
  light up once reached: green at zero (-19 and up), yellow at 40, red at 80.

The classic layout stays in `Hud.cpp`; `PortHudSa::Active()` hides its cash, wanted level, hearts, health, banners and
the game's clock (`PortDayNight::DrawClock`) while NEW runs, because the new HUD draws its own clock. The measurement
switch `REG2_3D_HUDSTYLE=1|0` (or `new`) overrides the stored option for a run. Verified in hidden bil runs: NEW
(weapon frame, white clock, armor/health bars, green `$00000000`, wanted heads, lives/multiplier, zone name bottom
right) and CLASSIC unchanged, with MINIMAP STYLE SCANNER and RADAR both respected in NEW.

### SAVE ANYWHERE and the SAVE GAME row (turn 422, `PLAN-GTA2-RECOMPILED.md` P1.1)

New module `port/src/saveany.{hpp,cpp}`; settings **SAVE ANYWHERE** (GAME page, group `port_save_anywhere`, default
on). Ten manual saves per profile, `player\anyslot<profile>_<slot>.svg`, written through the normal save writer
(exact spot, power-ups, car kept) and listed next to the church/autosave entries in the frontend LOAD GAME and the
pause LOAD tab. The pause **GAME** tab has a **SAVE GAME** row (only outside network games and replays): value
`SLOT n  EMPTY` / `SLOT n  <CITY> <day> hh:mm` (the city from the map file name, the time from the file's mtime),
left/right, the wheel or a click on an arrow picks the slot, Select or a click on the rest saves (`SAVED`). The help line
says why saving is refused right now (`NOT NOW`, `NOT HERE`, `NOT IN A CAR`, `NOT WHILE WANTED`, `NOT DURING A JOB
OR FRENZY`). While on foot the same module's `AfterStep` keeps the player above the map: a player falling below the
ground, or standing 60 steps with no floor under him, is teleported to the nearest standable cell (ring 0..3), the
last safe spot, or level 2; a character pushed inside a block is moved to the nearest ground. Log lines
`SaveAny: air rescue ...` / `wall rescue ...` / `saved`.

**A ceiling is not a wall (turn 579).** The wall rescue used to fire on any cell whose own-level block had a lid —
a bridge deck, a road plane, an awning, a canopy — and after 30 steps standing under one teleported the player out
of it (under the `ste` viaduct at 215.5,80.5 onto its top at z 4.00; at the Residential spawn 113.5,124.7 into the
next cell). `CellStandable` now rejects a block at the character's level only when it has walls of its own
(`mLeft/mRight/mTop/mBottom`); a ceiling without walls (an air block with a lid included) is walked under.
`InsideBlock(x, y, lz, zfrac)` is true only at a height strictly inside a solid block (fractional `z`, a lid and a
ground type, flat or diagonal — not a ramp, not at the block's floor).

### SPRINT, JUMP ASSIST and the SPRINT control (turn 425, `PLAN-GTA2-RECOMPILED.md` P1.3)

New module `port/src/playextras.{hpp,cpp}`. **SPRINT** (GAME page, group `port_sprint`, default on): hold the SPRINT
control (keyboard **Left Shift**, pad **L3**; control 15 in the CONTROLS page) on foot to run at 1.4× for 2.5 s of
sustained movement; the stamina refills after a 2.5 s delay in 8 s standing (half the speed while walking) and locks
out until released and full. A 80×6 stamina bar appears while it is not full (green, orange under 25 %,
red while locked out) and stays 1.5 s after sprinting stops — bottom centre since turn 843 (it was at the top centre,
where it met the pickup text), standing above the brief's band while a brief shows, the same in the classic and the
new HUD (`PortMinimap::BriefBandTop`). **JUMP ASSIST** (`port_jump_assist`, default off)
multiplies the player's jump velocity in `Char::DoJump` by 1.15. Both off in network games and replays; Left Shift
stops acting as "look further" while sprinting on foot.


### WEAPON WHEEL (turn 472, `PLAN-GTA2-RECOMPILED.md` P2.1)

New module `port/src/weapon_wheel.{hpp,cpp}` (the rat port's `gta2_wheel.c`). While its control is held the weapons
the player carries make a closed pie round the screen centre: one piece per weapon (fists included, a fist picture of
our own), the pictures of one shared factor sized to fit their piece — the largest 80 % of a piece's width, the
weapons keeping their relative sizes — with the ammo under each picture (`K.F.` for infinite, none for the fire
truck's two), the pointed piece lighter and a little larger with a yellow edge. The hub names the pointed weapon.

- **Control**: a new binding **WEAPON WHEEL** in the CONTROLS page's KEYBINDINGS table (control 16; keyboard **T**,
  pad **LB** by default, which is also PREVIOUS WEAPON's button). While the wheel is **on** (WEAPON WHEEL,
  `port_weapon_wheel`, default on) that shared pad button is a tap/hold: a hold past 250 ms opens the wheel, a
  shorter tap is one PREVIOUS WEAPON press (the pad layer holds the control's key back and the wheel presses it for a
  single logic step). Switched off, the button is plainly PREVIOUS WEAPON. Any other button the player binds to it
  opens the wheel at once, next to the keyboard key and its alternate key.
- **Pointing**: the pad's right stick points at a piece (piece 0 at the top, clockwise); NEXT / PREVIOUS WEAPON
  step round the pie on their press edges; with the pad on foot in TWIN STICK the right stick leaves the aim alone
  while the wheel is up. Letting go takes the pointed piece.
- **In a car**: the car's own weapons (15..27) are a second set; a top piece (WEAPONS / VEHICLE) toggles between the
  two sets when pointed for 350 ms and again only after the pointer left it.
- **What reaches the game**: while the wheel is up the input word loses its NEXT WEAPON, PREVIOUS WEAPON and ATTACK
  bits (the player still moves and turns); the wheel reads its input in `do_network_and_local_inputs`
  (`PortWeaponWheel::InputWord` in `Source/winmain.cpp`), so both a local game and a network client's sent input go
  through it. In single player the weapon is set at once (`mCurrWeaponIdx`); in a network game the change is made of
  ordinary NEXT / PREVIOUS WEAPON presses in the input word, one held step and one free step apart, the shorter way
  round the game's own slot order, so every player's netcode sees the same presses (lockstep-safe) and the HUD shows
  the weapon wanted meanwhile (`PortWeaponWheel::HudWeapon` in `Hud.cpp` and `hud_sa.cpp`).
- **WHEEL SLOW MOTION** (`port_weapon_wheel_slow`, default on): in single player a logic step lasts four times as
  long while the wheel is up (`PortWeaponWheel::StepUs` in `port/src/frame_loop.cpp`'s `Next`); a network game
  keeps its speed.
- **Test switch**: `REG2_3D_WHEELDBG=1` logs the pieces, the selection and the piece taken. `REG2_3D_GIVEWEAPON` now
  takes a comma-separated list (`REG2_3D_GIVEWEAPON=0,1,6,7,8,4,5`), which is how the pie was tested.

**The controller: why our pad layer and not the rat port's schemes.** The rat port had to bring its own scheme
system (`gta2_input.c`'s MODERN / MODERN 2 / CUSTOM slots, `gta2_wheel_button`, `gta2_wheel_key_held`,
`gta2_wheel_step_keys`) because that port had no pad layer of its own; the wheel reads its button, the shared-PREV
flag and the step keys from it, and its `gta2_wheel_keys` filters the key-state array. reG2-3D already has one:
`port/compat/src/pad.cpp` binds every game control to a pad button (with defaults, capture, registry and the
CONTROLS page's KEYBOARD / ALTERNATE / GAMEPAD columns) and presses the game's own key for it. The wheel therefore
joins that table as control 16 — its button, its alternate key and its keyboard key are the player's bindings, shown
and changed next to the rest — and what the rat does in `gta2_wheel_keys` we do on the data that reaches the game in
either case (the input word, `Player::mInputs`), which is also what the netcode carries. Nothing of the scheme
system had to be copied; the interaction (hold / tap on the shared button, stick pointing, NEXT/PREV stepping, the
in-car toggle, the slow motion) is the rat port's.

### MIXTAPE: the player's own music as a radio station (turn 480, `PLAN-GTA2-RECOMPILED.md` P2.2)

New module `port/src/mixtape.{hpp,cpp}` with its decoders vendored in `port/include/3rdParty/media/` (`dr_mp3.h`,
`dr_flac.h`, `dr_wav.h` from mackron/dr_libs and `stb_vorbis.c` v1.25 from nothings/stb — public domain / MIT,
unmodified, a README next to them). `stb_vorbis` is a C static library of its own in `port/CMakeLists.txt` (the
game's translation unit is compiled as C++ through the prelude); the other three are headers implemented in
`mixtape.cpp`.

- **The library**: every folder under the game folder's `media/` that holds music is one album (MP3, FLAC, WAV, Ogg
  Vorbis; up to four folders deep, at most 64 albums; hidden files skipped). A `.m3u` / `.m3u8` in the folder lists
  its order (`#` comments, `\` read as the separator), the remaining files follow sorted; a track's length comes
  from the decoder (a file none of them reads counts as 180 s). The folder's name is the album's.
- **The playlist**: `port_mixtape_source` in the registry (-1 every album, 0.. one album) and
  `port_mixtape_shuffle`; `PortMixtape::SetSource` / `SetShuffle` / `Reload` rebuild it.
- **In the station cycle**: the game's five station slots are numbered 0..4. MIXTAPE sits after the last — a station
  change that steps past the last station (next) or before the first (previous) turns MIXTAPE on; a station change
  asked for while it plays leaves it for the first station in that direction, the slot staying the one it had
  (`PortMixtape::StationChange` in the radio tick, where `sound_obj` would call `SelectBestRadioEmitter`, keyed by
  `PortMixtape::OnStationKey` from `CycleRadioStation`). The game's own station keeps running muted
  (`UpdateCarRadioAudio` drops its static and vocal), so the station order, the per-level table and the game's own
  seek are untouched. **Car memory**: a car that left MIXTAPE playing remembers it as it remembers a station —
  `Car::mEmitterStatus` = 0xFA (`PortMixtape::kCarStation`); `PortMixtape::EnterCar` turns it back on,
  `ChooseRadioEmitterForVehicle` reads 0xFA as no station. Without a `media/` holding music MIXTAPE is not in the
  cycle at all.
- **The play head is the game's tick**: `PortMixtape::Tick` once a logic step with the station slot, the pause flag
  and the CD volume — 33 ms a step, so a song carries on while nobody listens (out of the car, or MIXTAPE off) and
  coming back skips whatever played meanwhile, into another song if need be (the playlist wraps). Paused → silent,
  the head still moving. Volume follows the radio's CD volume (`cdVol/127`, ramped so a tune-in fades in).
- **Sound**: `Mix` in `port/src/mixtape.cpp` decodes on the audio thread into an interleaved 16-bit queue, resamples
  linearly to the mixer's 44.1 kHz and adds itself in `port/compat/src/miles.cpp`'s `AudioCallback`
  (`port_MixMixtape` after `MixMovieSound`), so it goes through the port's own mixer.
- **RADIO line**: while MIXTAPE is on, the pause menu's RADIO line shows the song (`PortMixtape::Label` in
  `port/src/pause_menu.cpp`'s `StationName`), else the station's name.
- **Level start / end**: `PortMixtape::Start` (`Source/winmain.cpp`) resets the head and the station (the library
  stays); `PortMixtape::Reset` (`port/src/game_effects.cpp`) lets go of the decoder and the library.
- **Test switches**: `REG2_3D_MIXTAPEDBG=1` logs the scan, the playlist and each song as it starts (path, position,
  volume, rate, channels); `REG2_3D_MIXTAPETEST=<step>:on|off|next|prev|label|tracks` is the headless harness — a
  hidden run never boards a radio car, so it plays the radio tick's part for the player and every 60 steps from
  `<step>` on does what is named. Measured on a test library under `media/` (one album of five tracks in `.m3u`
  order `02 - Second.wav, 01 - First.wav, 04 - Fourth.flac, 05 - Fifth.ogg, 06 - Sixth.mp3`, one track in a second
  folder): 2 albums, playlist 6 tracks with 4000 / 5000 / 4000 / 4000 / 4000 / 3000 ms, `source 1` → 1 track,
  `next` 0→1→2→3→4→MIXTAPE and leaving it → 1, `prev` from slot 0 → MIXTAPE and leaving it → 4 then 4→3→2→1→0; every
  format plays at 44.1 kHz (mono WAV doubled to stereo), the head 0.3 → 1.4 s over a second of ticks and on to the
  next song at the end.
- **The rest of P2.2** (the RADIO DIAL, RADIO OFF, REMEMBER RADIO STATION, the bindings and the options) is the
  section below — turn 487.

### PUNCH: the fists with a weapon drawn (turn 492, `PLAN-GTA2-RECOMPILED.md` P2.3)

The rat port's PUNCH (its `gta2_punch_pressed`), on our own source:

- **Setting**: `PUNCH` on the CONTROLS page (`port_punch`, default off).
- **Binding**: a new control of the port alone, **PUNCH** (KEYBINDINGS row; keyboard **G**, pad **X** — shared with HORN
  OR TAUNT: while PUNCH is on that button is the punch's, `PunchSharesSpecial()` in `compat/src/pad.cpp` holds HORN
  OR TAUNT's key back, as the WEAPON WHEEL does with PREVIOUS WEAPON; switched off, X is HORN OR TAUNT again).
- **What it does** on foot, while held (`port/src/punch.cpp`): the local game's input word gets the attack bit
  (`PortPunch::InputWord` in `Source/winmain.cpp`), `Player::GetCurrPlayerWeapon` returns NULL (the ped reads no weapon,
  no trigger is pulled) and `Player::HandleControls` calls `Ped::SetAttacking()` as with no weapon drawn — the player
  punches, the weapon stays drawn and the HUD and ammo stay as they were. In a car the control does nothing; single
  player only.
- **Test switch**: `REG2_3D_PUNCHDBG=1` logs `[punch] held: the fists, the weapon stays drawn` / `released`.

### GAMEPAD LAYOUT: the pad's picture with what each control does (turn 527, `PLAN-GTA2-RECOMPILED.md` P2.3)

OPTIONS > CONTROLS > **GAMEPAD LAYOUT** (`port/src/pad_layout.{hpp,cpp}`, the page `kPadLayoutPage` in
`port/src/menu.cpp`): the pad's drawing with a label at the end of a line to each control, read from the player's own
pad bindings (KEYBINDINGS) and the port's settings — the rat port's CONTROLLER LAYOUT page, with our controls instead
of its schemes.

- **The rows**: **VIEW** `<  ON FOOT  >` / `<  IN A CAR  >` (left/right, Enter or a click) and **PAD PICTURE**
  `AUTO` / `XBOX` / `PLAYSTATION` / `NINTENDO` (`kPadPicture`, registry `port_pad_picture`, AUTO by default: the pad
  at hand from SDL's gamepad type, `port_PadKind()` in `compat/src/pad.cpp`, Xbox with no pad), then BACK. PAD PICTURE
  also chooses the button symbols: PLAYSTATION draws the PlayStation cells in the prompts (the KEYBINDINGS GAMEPAD
  column and the hints, `prompts.cpp`'s `PadCells`), XBOX and NINTENDO the Xbox letters.
- **ON FOOT**: A ATTACK, B JUMP, X TAUNT (PUNCH while the option is on), Y ENTER OR EXIT, LB PREV / WHEEL (the WEAPON
  WHEEL shares PREVIOUS WEAPON's button), RB NEXT WEAPON, BACK SCORES, START MENU, L3 SPRINT, R3 LOOK FURTHER, LT
  LOOK FURTHER with TWIN STICK and LOOK AROUND otherwise, RT ATTACK with TWIN STICK, the left stick and the d-pad
  MOVE, the right stick AIM with TWIN STICK and CAMERA otherwise.
- **IN A CAR**: RT GAS, LT BRAKE, the left stick and the d-pad STEER (the analog driving, while FORWARD and BACKWARD
  keep the d-pad's up and down), L3 RADIO DIAL (NEXT STATION with the dial option off), A ATTACK, B HANDBRAKE, X
  HORN, Y ENTER OR EXIT, LB / RB the weapons and the wheel, BACK SCORES, START MENU, R3 LOOK FURTHER, the right stick
  CAMERA; SPRINT and PUNCH are not in a car.
- **A shared button** shows the two functions' short names (PREV / WHEEL, ATTACK / JUMP when a control was moved onto
  it); a rebound control moves its label with it.
- **The pictures**: the rat repo's CC0 drawings (`port/resources/pad_xbox.svg`, `pad_playstation.svg`,
  `pad_nintendo.svg`, credits in `port/resources/CREDITS-pads.md`), rendered by `port/resources/pad_pics.py`
  (rsvg-convert + Pillow) to trimmed 800-wide PNGs embedded with `#embed` (`port_DrawPicture` slots 13..15,
  `kNumPictures` 16); the anchor table is its measured one.
- **PUNCH's button in a car**: PUNCH is an on-foot control, so in a vehicle HORN OR TAUNT's shared button stays the
  horn's even with the option on (`PunchSharesSpecial`).
- **The layout**: the rows sit under the page's title, the pad's picture is centred in the middle of the screen
  (turn 530: centre y 227 of the 480-high canvas) and the help line (PAD PICTURE's) is drawn under the picture, so
  selecting a row never moves it.
- **Test switch**: `REG2_3D_PADLAYOUTDBG=1` logs the picture's rectangle and the label columns' widths every frame the
  page is drawn. Translations r2_477..r2_500.

### ANALOGUE FEEL: the steering's dead zone and curve, the pedals' curve (turn 488, `PLAN-GTA2-RECOMPILED.md` P2.3)

The stick and the triggers were already analogue in a car (`port/compat/src/pad.cpp`: the steering's float into
`CarPhysics.cpp`, the pedals' caps); now the feel is adjustable on the **CONTROLS** page (`port/src/settings.cpp`,
`compat/src/pad.cpp`'s `Curved`):

- **ANALOGUE FEEL** (`kAnalogFeel`): `ORIGINAL` (25 % dead zone, straight curve — what the port always did, and the
  default), `SMOOTH` (10 % / 1.6), `SNAPPY` (8 % / 1.2), `HEAVY` (12 % / 2.0) — the rat port's presets — or `CUSTOM`.
  A preset writes the two numbers below; set by hand, the row shows the preset the numbers equal, else CUSTOM.
- **STEER DEAD ZONE** (`port_steer_dead`): 4 .. 20 % of the stick's travel in 2 % steps (25 % is ORIGINAL's).
- **STEER CURVE** (`port_steer_curve`): 1.0 / 1.2 / 1.4 / 1.6 / 1.8 / 2.0 / 2.4 / 3.0 — a higher curve steers gentler
  with a small push, the end of the travel stays full.
- **PEDAL CURVE** (`port_pedal_curve`): 1.0 .. 2.4 in 0.2 steps — a higher curve gives less gas from a small trigger
  push.

A key or the d-pad still gives 1. Translations r2_462..r2_472.

### RADIO DIAL, RADIO OFF, REMEMBER RADIO STATION, the radio's bindings, MIXTAPE in the options (turn 487, `PLAN-GTA2-RECOMPILED.md` P2.2)

New module `port/src/radio_dial.{hpp,cpp}` (the rat port's `gta2_radio.c`), the rest of P2.2 on top of turn 480's
MIXTAPE:

- **Opening the dial**: in a radio car (not a police/service car, not a train, not a wreck, not paused), **holding
  the NEXT STATION control past 250 ms** raises the car radio; a shorter press is still the next station.
- **The stations**: the level's transmitter slots the player receives here (`sound_obj::RadioSlotStation` /
  `RadioSlotSignal`), in the game's cycle order, with the port's frequencies by station number; **RADIO OFF** at the
  band's bottom stop (86.6 MHz), the band **87.5–108.0**, **MIXTAPE** past its top (108.8, the tape).
- **RADIO TUNING — KNOB** (default): the dial under the radio, the right stick turned round turns the knob (12 MHz a
  turn; the 3D camera's right-stick look stops while the dial is up), the arrow keys or the left stick's up/down step
  to the station before/after. A station locks within ±0.3 MHz and its name shows; between them the frequency and
  `- - -`. **LIST**: the stations one under another, a stick or Up/Down steps through them.
- **Tuning**: locking a station tunes to it at once; letting go takes what is locked, else the nearest. The change
  goes through the game's own station change, one request per radio tick walked step by step until the slot /
  MIXTAPE / OFF is there (at most 8 steps). Single player runs in slow motion meanwhile (as the WEAPON WHEEL).
- **Static**: between the stations (and while tuning) the radio's own retune static plays at volume 100, its station
  muted (`PortRadioDial::StaticWanted` in `sound_obj::UpdateCarRadioAudio`).
- **RADIO OFF** (mixtape.cpp): next past MIXTAPE tunes the radio off (the game's station muted, `PortMixtape::Off`),
  next from OFF the first station, previous from OFF MIXTAPE, previous before the first station OFF; a car that left
  it on remembers it as `0xFB` in `Car::mEmitterStatus` (`kCarOff`), and the pause menu's RADIO line names it
  RADIO OFF.
- **REMEMBER RADIO STATION**: getting into a radio car tunes the station heard last (a station, MIXTAPE or RADIO OFF)
  instead of the car's own memory.
- **Bindings** (CONTROLS page's KEYBINDINGS table): **NEXT STATION**'s pad default is **L3** (as the rat port's RADIO
  NEXT: tap = next station, hold = the dial — in a radio car the dial takes that control, so neither the pad layer nor
  the pause menu's station-key handler passes it on; L3 stays SPRINT on foot and LOOK AROUND in the cars without a
  radio) and the two stations' second keys are **mouse 4 / mouse 5**. PREVIOUS STATION's pad default stays none (the
  rat port's too).
- **Options** (SOUND page, **RADIO** group): `RADIO DIAL` (`port_radio_dial`, default on), `RADIO TUNING`
  (`port_radio_style`, KNOB / LIST; needs RADIO DIAL), `REMEMBER RADIO STATION` (`port_radio_remember`, off), `TURN
  RADIO OFF` (`port_radio_off`, on), `MIXTAPE SOURCE` (`port_mixtape_source`, EVERY ALBUM or one album by name),
  `MIXTAPE ORDER` (`port_mixtape_shuffle`, ALBUMS / SHUFFLE). Album and song names are shown in capitals (the menus'
  fonts have no lower case).
- **Test switches**: `REG2_3D_RADIODBG=1` and `REG2_3D_RADIOTEST=<step>:open,next,prev,release,knob,list,state` (a
  hidden run boards no car: the dial is taken as usable and the harness plays the radio tick's in-car change).

### GORE: KEEP BODIES, BIGGER POOLS, LONGER BLOOD, FOOTPRINTS (turn 433, `PLAN-GTA2-RECOMPILED.md` P1.2)

New module `port/src/gore.{hpp,cpp}`, the **GORE** group of the GRAPHICS page (registry keys `port_keep_bodies`,
`port_big_pools`, `port_long_blood`, `port_footprints`), single player only:

- **KEEP BODIES** (default OFF): a dead pedestrian stays while a player is within 24 blocks, at most 40 (the oldest is
  let go first), and does not count against the ped caps. The ped's off-screen counter starts again every tick
  (`Ped::StateMachineTick`); a body far away or no longer a never-expiring corpse goes as before.
- **BIGGER POOLS** (0-100 %, default 0): the chosen share of pools of blood is drawn 1.6 x as wide - in 3D the decal's
  width and height (`frame3d.cpp`), in the top-down view an overlay over the game's own pool sprite. Chosen per pool
  by its position, so a pool is always big or always small.
- **LONGER BLOOD** (default OFF): the pool's particle lasts twice its 800 ticks and then holds its last frame for
  40 s as a stain; the top-down sprite fades over that time (the 3D decal has no tint, it keeps its colour).
- **FOOTPRINTS** (OFF / PLAYER / NPC / ALL, default ALL): who walking through a pool leaves bloody prints.
- Blood tracks from tyres are 1.2-5.0 blocks long now (was 0.75), fixed per hit by the car, wheel and place.

Switches: `REG2_3D_GOREDBG=1` logs `[gore]` lines (nearest living ped every 4 s, bodies kept/dropped, pools turning
into a stain); `REG2_3D_TESTGORE=<frame>:kill|pool` kills the nearest pedestrian / drops a pool two blocks ahead of
the player at that frame (for hidden runs).

The test API's `key <dik> <0|1>` command now sets the key's held state too (`port_PushKey`), so it drives the game's own
controls (hold to walk, Escape opens the pause).

### CAMERA DISTANCE, DISTANCE AT SPEED, LOOK AHEAD (turn 436, `PLAN-GTA2-RECOMPILED.md` P1.4)

New module `port/src/cameraextras.{hpp,cpp}`; three settings in the VIEW group of the DISPLAY page, only with the 3D
view on and off in network games and replays:

- **CAMERA DISTANCE** (`port_cam_distance`, slider 60–200 %, default 100): the length of the 3D view's boom in
  percent of its own (on foot and in a car) — `BuildCamera` multiplies `wanted` by `PortCameraExtras::BoomScale`;
  the wall/ramp/clearance handling runs on the lengthened boom. In a vehicle the on-foot boom is multiplied by
  `sDistanceScale`: **2.2** in a car and **2.7** in a tank (turn 664; was 2.5 / 3.0 — the car sat a little too far
  away in normal driving: the resting boom is 1.63 cells since turn 869 (0.74 × 2.2; 1.72 before), at top speed
  1.84 vs 2.15 with DISTANCE AT SPEED on). Which scale applies comes from `sInVehicle` (`pPed->get_car() != nullptr`,
  set in `PresentTpp`), so the shorter boom also tells `BuildCamera` this is a vehicle view — the on-foot pitch
  raise (`kFootPitchRaise`, `footView` in `BuildCamera`) is for a character on foot only (not in a tank, not in
  top-down, not with the API's own `yaw`/`pitch`/`dist` camera).
- **DISTANCE AT SPEED** (`port_cam_speed_distance`, default ON): in a car the boom grows by up to +25 % as the car
  reaches its top speed.
- **LOOK AHEAD** (`port_cam_lookahead`, default ON): in a car the view's **aim point** moves up to 1.2 blocks ahead
  of the car along the view direction with speed (`PortCameraExtras::LookAheadLead`). The eye, the boom and the
  wall clearance stay on the car's own centre, so the mouse orbit and the chase turn about the car's centre;
  only the camera's aim tilts forward (the car sits lower in the frame, more road ahead is shown). The aim point is
  on the view's own horizontal axis, so the horizontal yaw (and `CameraYaw()`, the minimap) does not change. A
  script's camera (`REG2_3D_API` `yaw`/`pitch`/`dist`) keeps its exact angle.

The 0..1 speed driving both is the car's own `GetVelocity() / GetMaxSpeed()` (the game's physics velocity against
the model's top speed, damage factor included), smoothed over 0.20 s (`kChaseSpeedTau` in
`port/3D/frame3d.cpp`) — not the sprite's frame-to-frame move, which tied the extras to the frame time and made
the aim jump (turn 504). The chase yaw follows the car's heading with a 0.18 s exponential time constant
(`kChaseFollowTau`, 0.09 per frame at 30 fps) and the mouse orbit eases back at the 30 Hz rate, so the camera
behaves the same at any frame rate.

The classic top-down view keeps the game's own zoom (CAMERA ZOOM / CAR ZOOM / CAR CAMERA).

### WEATHER: fog from the game's own cloud sprites, in both views (turn 442, `PLAN-GTA2-RECOMPILED.md` P1.5)

New module `port/src/weather.{hpp,cpp}` and a **WEATHER** page of OPTIONS (its own page — DISPLAY was at the 24-row
cap):

- **WEATHER** (`port_weather`, default OFF, network games off): the weather simulation runs at all. Since turn 515
  it is the group's only row — the simulation picks the sun, clouds, rain, thunderstorms and fog itself (see
  "Unified continuous simulation" under Sky). Turn 515 removed the two rows it had since turn 442: **WEATHER MODE**
  (`port_weather_mode`: ALWAYS / RANDOM / NIGHT) and **FOG STRENGTH** (`port_fog_strength`: LIGHT / MEDIUM / THICK —
  the density 1..3 and the 3D fog scale 0.5 / 1.0 / 1.5); older registries keep those keys, unused.

The rat port's state machine (`gta2_weather.c`): density 0..3 moving to a target at a rate, own xorshift RNG, time on
the game's world clock (`PortFrameLoop::WorldSeconds()`), so a paused game holds the fog still. Purely visual, no
effect on the simulation.

- **Top-down** (`PortWeather::DrawTopDown`, end of `MapRenderer::Draw`, under the HUD): the .sty's cloud and dust
  frames 438–445, 319–320, 410–411 of `code_obj2_8` (base `mDef112BaseSpriteIdx`) loaded once per style into a 512²
  RGBA atlas — each frame fitted into a 128 px cell with a border, alpha = brightness, two box blurs, a rim window —
  plus one opaque white cell for the veil. Drawn with `port_DrawMinimap`'s last texture slot (63, the minimap uses
  0..53), uploaded only when the atlas' version changes. Wisps (20 / 36 / 60 for LIGHT..THICK) drift on the wind,
  fade in and out over 20–50 s and sit 0.3–3.5 cells above the street, projected with the game's own top-down
  camera (the higher ones move faster across the screen); a veil quad (alpha 0.035 / 0.075 / 0.14) covers the frame.
  Colour `(0.80, 0.84, 0.86) × (0.18 + 0.82 × ambient)` from `PortDayNight::Lighting()` — dark at night.
- **3D** (`SceneFog` in `port/3D/shader/core.glsl`, the shared core of both views and both backends): a volume,
  not a distance ramp — the optical depth is the closed-form integral of `uFogDensity` as a uniform haze plus a
  ground layer exp(−0.55·(z − 2)) (55 % of the density; the street at z = 2), drifting banks (two octaves of a 3D
  value noise on the ray's midpoint, wind on the cloud clock) once the density is fog-like, and the sun's forward
  scattering (0.55·cos⁶ + 1.05·cos⁴⁰ of the view-sun angle × `uSunStrength` × `uModern`). No new uniform: the
  Vulkan `WorldFrame` rows and the GL plain uniforms already carry everything used.
- **Coupling** (`PortWeather::SyncPass3D`, called from `Add3D` in 3D and `DrawTopDown` in 2D): the pass's preset
  follows the weather — `storm` when the storminess is above 0.25, `rain` when the rain is above 0.15, then `fog`
  from density ≥ 1.7, `overcast` below, `clear` when it stops — and `PortPass3D::SetFogScale` scales that preset's
  fog density with FOG STRENGTH (1 in the rain and storm presets); the same wisps also draw as soft billboards
  around the view (`PortModels3DDraw::AddEffect`, slot 0, 2.2× the top-down size, alpha ×0.4, ±20 cells) for the
  moving volumes the shader cannot make. `REG2_3D_WEATHER` still overrides the sky and the weather passes then
  leave it alone.
- **Rain and storms (turn 477; superseded by the unified simulation, turn 505)**: the earlier rain/storm spells
  on the old RANDOM mode were replaced by the single weather simulation (stages, blending, `TickWeather`) described
  above; the rest of this section (particles, sounds, coupling) still holds. Old description: RANDOM mode adds its
  own spells on the same world clock and RNG — dry 2–7 min, then a wet spell: rain (70 %) or storm (30 %, 1–3 min). `sWet` (0..1) drives the 3D streak billboards (effect slot
  8 `MakeEffectPixels`, additive, a thin tapered core; 280 drops at full intensity in an ±11-cell box around the
  view, falling 18–28 cells/s slanted with the wind, respawned at the top when they reach the street), the rain
  loop's volume and the top-down streaks (150 quads on the atlas's white cell, alpha 0.10–0.32); `sStorm` drives
  the lightning in `port/3D/pass3d.cpp` (`UpdateWeather`: strike clock, flash envelope, bolt seed, thunder queue
  drained by `TakeThunder` after 0.25–3.45 s). Sounds: `port_WeatherLoop` / `port_WeatherPlay` (miles.cpp) mix
  WAVs found under `<exe>/assets/audio` (then `assets/audio`, `../assets/audio`, `../../assets/audio`), outside
  the Driver so they survive its close/reopen; `port_WeatherPlay` fires one of four one-shot voices.
- **Test switches**: `REG2_3D_FOG=0..3` fixes the density, `REG2_3D_WET` the rain/storm, `REG2_3D_FLASH` /
  `REG2_3D_BOLT` hold a lightning flash and bolt for a still, `REG2_3D_WEATHERDBG=1` logs the mode/strength, the
  3D preset and scale, the strikes and the thunder claps.

### ADVANCED page in OPTIONS (turn 444)

The GAME and GRAPHICS pages had grown past the space above the pause tab grid (y 378) and the frontend's hints
(y 440): GAME's 19 rows + 5 group titles reached y 394 in the pause (over the LOAD/BRIEF/MAP tabs) and its help
drew over the hints in the frontend. A new **ADVANCED** page (`kAdvancedPage` in `port/src/menu.cpp`, `kAdvancedSettings` in
`port/src/settings.cpp`, last in OPTIONS until the EXPLOSIONS page was added after it in turn 461) now holds the
tuning options:

- **EFFECTS**: AMBIENT OCCLUSION, FIRE EFFECTS, GUN EFFECTS, BLOOM (from GRAPHICS);
- **GORE**: KEEP BODIES, BIGGER POOLS, LONGER BLOOD, FOOTPRINTS (from GRAPHICS);
- **DIFFICULTY**: RETRY JOBS, FRENZY RESPAWN, INFINITE LIVES (from GAME);
- **PLAY**: SPRINT, JUMP ASSIST (from GAME), WEAPON WHEEL, WHEEL SLOW MOTION (turn 472).

GRAPHICS keeps PRESET, PIXEL LIGHTING, SHADOWS, SHADERS, RENDERER, CAR HEADLIGHTS, LIGHT EFFECTS and the IMAGE
group; GAME keeps LANGUAGE, TEXT SPEED, EXPLODING SCORES, BLOOD, BLOOD EFFECTS, the SAVES and TIME OF DAY groups
and 3D VIEW. Registry keys are unchanged (PRESET still drives BLOOM, AMBIENT OCCLUSION, FIRE EFFECTS, GUN EFFECTS
and BLOOD EFFECTS wherever they are shown); the group title EFFECTS is `r2_390` and ADVANCED `r2_389`.

### SETTINGS MENU: six pages, subpages, merged options (turn 482)

The OPTIONS list was regrouped from eight pages (GAME, GRAPHICS, DISPLAY, SOUND, CONTROLS, WEATHER, ADVANCED,
EXPLOSIONS) into six — GAME, GRAPHICS, CAMERA, DISPLAY, SOUND, CONTROLS (`kOptionPages` in `port/src/menu.cpp`) —
each a plain settings page that fits above the pause tab grid and the frontend hints (line step 13-16 px), with the
long-tail options on subpages opened by a row at the bottom of their parent (Back returns to the parent, not the
tab's root):

- **GAME** (`kGameSettings`): LANGUAGE, TEXT SPEED, EXPLODING SCORES, CHECK FOR UPDATES; **SAVES** AUTOSAVE, SAVE
  ANYWHERE; **DIFFICULTY** RETRY JOBS, FRENZY RESPAWN, INFINITE LIVES; subpages **PLAYER** and **WORLD** (turn 485).
- **PLAYER** (`kPlayerSettings`, opened from GAME): **PLAY** SPRINT, JUMP ASSIST, WEAPON WHEEL, WHEEL SLOW MOTION;
  **BLOOD AND GORE** BLOOD, KEEP BODIES, BIGGER POOLS, LONGER BLOOD, FOOTPRINTS. `BLOOD` is one option now: OFF /
  ORIGINAL / FULL, replacing BLOOD and BLOOD EFFECTS.
- **GRAPHICS** (`kGraphicsSettings`): PRESET, RENDERER; **LIGHTING** MODERN LIGHTING, SHADOWS, CAR HEADLIGHTS, LIGHT
  EFFECTS; **IMAGE** BRIGHTNESS, TRUE COLOUR, TEXTURE FILTERING, ANTI-ALIASING; subpage **EFFECTS**.
- **EFFECTS** (`kEffectsSettings`, from GRAPHICS): AMBIENT OCCLUSION, BLOOM, FIRE EFFECTS, GUN EFFECTS; **EXPLOSIONS**
  SCORCH MARKS, DEBRIS, BLAST CLOUD (the old ADVANCED and EXPLOSIONS pages are gone).
- **WORLD** (`kWorldSettings`, from GAME — turn 485, was under GRAPHICS for a turn): **TIME** TIME OF DAY, CYCLE
  LENGTH, START TIME, CLOCK; **WEATHER** WEATHER only (turn 515: one ON/OFF row; the simulation is fully automatic). Time of day and
  weather describe the world the game plays in (and DAY-NIGHT CYCLE also drives the lights and NPC behaviour), so
  the page sits on GAME next to PLAYER; GRAPHICS keeps only rendering options and its EFFECTS subpage, and Escape from
  WORLD returns to GAME.
- **CAMERA** (`kCameraSettings`): **VIEW** 3D VIEW, CHASE CAMERA; **CAMERA** CAMERA ZOOM, CAR ZOOM, CAR CAMERA;
  **3D CAMERA** CAMERA DISTANCE, DISTANCE AT SPEED, LOOK AHEAD.
- **DISPLAY** (`kDisplaySettings`): **SCREEN** and **HUD** only (its old VIEW group moved to CAMERA, BRIGHTNESS to
  GRAPHICS IMAGE); Android's **TOUCH SCREEN** group stays.
- **SOUND**, **CONTROLS** (its options; subpage **KEYBINDINGS** as in turn 456) unchanged.

**Merged options.** `SHADERS` became **MODERN LIGHTING** and now also switches the per-pixel pass the old PIXEL
LIGHTING option turned on (`ApplyRenderOptions` gives its value to `port_SetRenderOptions` too); the PIXEL LIGHTING row
is gone and `gl_pixel_lighting` is left unused. CAR HEADLIGHTS and LIGHT EFFECTS are greyed unless MODERN LIGHTING is
on. `BLOOD` (registry `blood`: 0 OFF, 1 ORIGINAL, 2 FULL) replaces BLOOD EFFECTS: `port_blood_effects` is still
written (1 only in FULL) and a setup with `blood = 1` and `port_blood_effects = 1` reads FULL; BIGGER POOLS, LONGER
BLOOD and FOOTPRINTS are greyed unless BLOOD is FULL. PRESET now sets MODERN LIGHTING (CLASSIC off, ENHANCED on) in
place of PIXEL LIGHTING, and BLOOD (CLASSIC ORIGINAL, ENHANCED FULL). LIGHTING (the time-of-day mode) is shown as
TIME OF DAY under the WORLD page's TIME group (the old TIME OF DAY group was renamed TIME). New texts
`r2_434`..`r2_444`.

**Turn 485:** the GRAPHICS page's rows were the rendering proper (PRESET, RENDERER, LIGHTING, IMAGE), while WORLD's
time of day and weather change how the game world behaves (the clock, the cycle's length and start, the fog), not
how it is drawn — so `kWorldPage` moved to GAME (`SettingsPage(kGameSettings, ..., kPlayerPage, kWorldPage)`,
`ParentPage(kWorldPage) = kGamePage`, enum and `kTitles` order PLAYER, WORLD, EFFECTS, KEYBINDINGS). GAME now shows
PLAYER and WORLD side by side above BACK (8 rows + 2 links at 16 px in the frontend, inside the pause strip), and
GRAPHICS shows the single EFFECTS link.

### KEYBINDINGS page, opened from CONTROLS (turn 456)

The CONTROLS page had the key/pad binding table and the control options in one list; the bindings now live on their
own **KEYBINDINGS** page (`kKeyBindingsPage` in `port/src/menu.cpp`, title `r2_395`), opened from a `KEYBINDINGS`
row at the bottom of CONTROLS (below the control options, set apart by a gap):

- **CONTROLS** keeps the option switches only — CONTROLS (CLASSIC / TWIN STICK), MOUSE AIM, AIM CAMERA, CHASE
  CAMERA, STRAFE ANIMATION, CROSSHAIR, VIBRATION — laid out as a plain settings page (no binding columns), then
  KEYBINDINGS and BACK.
- **KEYBINDINGS** holds the 16 binding rows (FORWARD … SPRINT, WEAPON WHEEL, SCORES) in the three columns KEYBOARD / ALTERNATE /
  GAMEPAD, DEFAULT KEYS and BACK, exactly as the CONTROLS page had them; it is not an entry of the OPTIONS page
  list (the pause OPTIONS tab's and the frontend's page loops skip it), and Escape / Back on it returns to
  CONTROLS with KEYBINDINGS still selected (in the pause tabs it does not jump back to the tab root).

### EXPLOSION EXTRAS: SCORCH MARKS, DEBRIS, and the blasts in the fog (turn 449, `PLAN-GTA2-RECOMPILED.md` P1.6)

New module `port/src/blastextras.{hpp,cpp}` (the rat port's `gta2_blast.c`, pictures only). The three switches live
in their own **EXPLOSIONS** page of OPTIONS (after ADVANCED — turn 461, translations `r2_396`..`r2_413`) and are
also plain registry keys:

- **SCORCH MARKS** — `port_scorch_marks` (default 1): a dark soot patch where a blast went off, 0.75–1.15 blocks
  across (two procedural variants), fading in over 0.7 s, full for a minute, then gone over 20 s; 24 at most.
  Top-down: drawn with the smoke in the map's layer loop (our 128×64 soot atlas, `port_DrawParticles` slot 3), lit
  as the world; 3D: the renderer's own soot-mark texture (`AddEffect` slot 6, a streaked blot) laid flat on the
  ground.
- **DEBRIS** — `port_debris` (0 OFF, 1 FEW, 2 MANY; default 1): a car whose damage reaches 32001 (it blew up)
  throws 6–8 (FEW) or 12–16 (MANY) pieces off its body: mostly small splinters, now and then a panel; 55 % in the
  car's own paint (the mean colour of its sprite's brighter texels, through the texture's own palette, so a
  remapped taxi or police car keeps its colour), the rest dark metal; 35 % glow at first (an additive orange quad
  and a trail of embers). They fly, spin, bounce twice, lie 30 s, fade over 5 s. Top-down: an 8-shape shard atlas
  and a soft ember dot (`port_DrawParticles` slot 4); 3D: a shard of torn metal (`AddEffect` slot 7: a five-corner
  polygon, the piece's colour), a billboard while it flies and flat once it lies, plus the spark dot (slot 2) for
  the embers.
- **BLAST CLOUD** — `port_blast_cloud` (0 OFF, 1 COLUMN, 2 MUSHROOM default, 3 PLUME, 4 RANDOM): 40 % of the blasts
  raise a cloud of billows (the rat port's `gta2_blast.c` curves, per 1/30 s tick): the COLUMN big grey-black
  billows rising for over a second; the MUSHROOM a ground ring, a stem and a cap that starts in the middle and
  rolls outward; the PLUME one dark round cloud growing from the centre. They lean with the wind, are lit by the
  fire from below at first (orange) and grey out as they thin. Top-down: our own 64×64 soft puff through
  `port_DrawParticles` slot 5; 3D: the renderer's smoke billboard (`AddEffect` slot 0). `REG2_3D_BLASTPLUME=1|0`
  forces the cloud on every blast / on none (the rat port's `GTA2_BLAST_PLUME`).
- **In the fog** (`port/src/weather.cpp`): a new blast pushes the wisps within 7 blocks out and they drift back on
  a spring; a wisp near a burning fire or a fresh blast (1.5 s) takes a glowing orange and thins over a fire's
  heat (the fires come from `PortFireSmoke::Haze`, the fire smoke's own emitters).
- **Test switches**: `REG2_3D_BLASTDBG=1` logs the blasts, scorch marks, wreck debris and quad counts;
  `REG2_3D_TESTBLAST=<frame>:scorch|debris|blast|wreck` fires on that frame of the world draw and every 600 after
  it (`wreck` blows up the nearest car the game's own way: a real blast, its scorch mark and the wreck's debris).
- **A burning car's smoke is rolled once per stage** (turn 461, the rat port's `gta2_carfire.c`): every stage
  change (damage band) rolls a coin (`Hash(seed, 0x600D + id) < 0.5`); a stage that failed the roll emits no
  smoke at all, so a burning car puffs, thins and puffs again instead of pouring smoke from the first scratch.
  Fires, molotov and wreck fires always smoke.

### NEON SIGNS: lit signs and lit world tiles light the street in both views (turns 461, 465, `PLAN-GTA2-RECOMPILED.md` P1.6)

`port/src/lights.{hpp,cpp}` classifies a map object's sprite texture and a 64×64 **world tile** with the rat port's
`lighting.md` / `gbh.c` heuristic (lots of bright saturated texels + lots of dark ones + few mid tones = a lit sign)
and puts a coloured light at the sign:

- **The sprite classifier** (`NeonTexture`): the texture's own pixels through its own palette (0 = transparent);
  `bright` = luminance ≥ 0.5 and saturation ≥ 0.45, `dark` = luminance ≤ 0.22, `mid` = the rest; NEON when at
  least 40 opaque texels and `bright` ≥ 12 %, `dark` ≥ 30 %, `mid` ≤ 35 %. The light's colour is the mean of the
  bright texels, so a remapped sign keeps its colour. Results are cached per texture pointer (512 entries, cleared
  in `Reset()`). Sprite signs: radius 1.9 blocks, intensity 105/255.
- **The tile classifier** (`NeonTileTexture`, the rat port's `gbh.c` `neon_classify`, 64×64 tiles only): a glowing
  texel is `max ≥ 0.5` and `max − min ≥ 0.55 · max`; `dark` is `max < 0.2`; NEON when at least 256 opaque texels,
  12–55 % of them glowing, a quarter dark, at most 45 % mid tones and the glowing ones bright on average
  (mean max channel ≥ 0.6). The colour is the glowing texels' mean over **all** opaque texels (a dimmer sign is a
  weaker light). Cache: 4096 entries (an animated tile re-classifies when its pixels move).
- **The tile lights** (one per sign — its faces merge within 1.1 blocks, area weighted, like the rat port's
  `neon_add`): brightness `0.35 + m · 1.2` (0.8 at most, `m` the strongest channel of the summed colour × area) and
  radius `1.3 + 0.6 · √area` (2.6 at most). A lid's light sits 0.45 blocks above it, a wall's 0.45 blocks out of
  the face (towards the middle of the view in the top-down draw).
  - **Top-down**: `port/renderer/gbh_api.cpp` `DrawTileImpl` — the map's own tile quad (`pData == gTileVerts`,
    its world corners in `gTileVerts[4..7]` at `pData[4..7]`) is handed to `PortLights::NeonTileFace`; the lights
    are double buffered and `Submit` reads last frame's (the rat port's `g_neon`).
  - **3D**: `port/3D/world3d.cpp` `CaptureTriangle` — every triangle of the world bake (`PortWorld3D::BeginCapture`
    clears the list) goes through `PortLights::NeonTileTriangle` and the merged signs are kept for the session, so
    both the 3D view and the top-down 3D view read them.
  - `NeonLights` prefers the baked list when it is non-empty, else the top-down draw's.
- **`PortLights::NeonLights(min_x, min_y, max_x, max_y, out, max)`** returns the signs in the rectangle, each row
  `x, y, z, r, g, b, radius, intensity` (intensity 0..1; the old fixed 105/255 is that for a sprite sign).
- **Top-down**: `PortLights::Submit` adds them beside the street lamps, so they are cut, sorted and drawn like
  every other light of the map.
- **3D**: `port/3D/frame3d.cpp` `GatherFrameLights` adds them to the frame's lights (the renderer's
  `port_FrameLights` list is empty in TPP). Because the frame keeps only its best 256 lights and a 1.9-block sign
  would lose to dozens of street lamps, `PortFrameLight` has a `mPriority` (`port/3D/frame_lights.hpp`; 0 for
  every light `port_FrameLights` returns, 2 for the signs → ×3 score in the cut).
- **Test switch**: `REG2_3D_NEONDBG=1` logs each texture's classification (`[neon] 30x28 opaque 663 bright 335
  dark 212 mid 116 -> NEON colour 28e4fb`, `[neon] tile 64x64 opaque 4084 lit 1987 dark 1292 mid 805 -> NEON colour
  0.20 0.23 0.24`) and every 300 calls the counts and the first tile sign (`[neon] objects 172 with texture 172,
  24 tile signs (baked 24), 55 signs; first at 201.5,16.2,5.5`).
- **Measured** (hidden run in `/tmp/reg2_sa`): 2D at 84.5, 110.5 — `16 tile signs ... 16 signs`; 3D after the bake
  (333 816 triangles, 890 tiles) — `24 tile signs (baked 24)` city-wide.
- **Not covered yet**: an emissive glow on the sign texture itself (`gbh.frag`'s `neon_mask`).

## Watching the upstream repos (`tools/repo/rat_watch.py`)

What the fork takes from `almost-drowned-rat/Grand-Theft-Auto-2-Recompiled` and `gennariarmando/gta2-frontend-fix`
lives in [`PLAN-GTA2-RECOMPILED.md`](./PLAN-GTA2-RECOMPILED.md) and
[`PLAN-GTA2-FRONTEND-FIX.md`](./PLAN-GTA2-FRONTEND-FIX.md); `tools/repo/rat_watch.py` watches both repos for
changes in the fragments we use since the commits last reviewed, kept in `tools/repo/rat_watch.state` (rat, currently
`994aeb2063`, 2026-12-18) and `tools/repo/frontendfix_watch.state` (frontend-fix, currently `aad146acf5`,
2023-03-21):

```
python3 tools/repo/rat_watch.py                          # both repos, commits since the state touching our fragments
python3 tools/repo/rat_watch.py --source rat             # only the rat repo; --source frontend-fix for the plugin
python3 tools/repo/rat_watch.py --check                  # exit 1 when something relevant changed (the per-turn check)
python3 tools/repo/rat_watch.py --update                 # mark the remote head(s) as reviewed
python3 tools/repo/rat_watch.py --list                   # the watch tables: fragment, source file, our file, keywords
python3 tools/repo/rat_watch.py --plan                   # also the rat files of the not-yet-ported items (P1.5, ...)
python3 tools/repo/rat_watch.py --source rat --clone /path/to/a/clone   # git instead of the GitHub API (offline)
```

The rat table (`PORTS`) names, per rat file, the fragment, our file that implements it and the keywords a hunk's
changed line must contain to be reported (SPRINT/JUMP ASSIST → `gta2_state.c` → `playextras.cpp`; SAVE ANYWHERE →
`gta2_saveany.c` → `saveany.cpp`; GORE → `gta2_gameplay.c` → `gore.cpp`; blood tracks → `gta2_bloodtracks.c`;
FOOTPRINTS → `gta2_footprints.c`; camera extras → `gta2_manual.c` → `cameraextras.cpp`; the option names/defaults in
`gta2_options.*` and labels in `gta2_menu.c`; the reference docs `docs/re/save_anywhere.md`,
`docs/re/camera_distance.md`, `docs/re/enhancements.md`, `docs/stick_feel.md`). The frontend-fix table
(`FRONTEND_FIX_PORTS`) watches **only what we actually took from that plugin**: its `source/Main.cpp` hunks for the
menu style details (P2.1 — `DrawSlider` 32-segment level meter → `menu.cpp`; the capture scan / selection pulse →
`menu.cpp`, `pause_menu_gta2.cpp`) and for the loading screen (P1.3 — `DrawLoadingBar` / the loading picture →
`loading.cpp`); its other features are not watched and it has no `--plan` list. New files added in either repo are
listed too, since a fragment could be moved into one. `GITHUB_TOKEN` raises the anonymous API's rate limit.

### Car models: the 1940s pontoon body (`pontoon_40s`, turn 572)

`vehicle_types.BODY_SHAPES` now splits the classic fleet into `"pontoon_40s"` (0/42/70 keep `"tapered"`/`"fastback"`
and get the same hull) and `"finned_50s"` (12 Cop Car, 32 Stretch Limousine, 62 Trance-Am, 84 Special Agent Car,
the old full-width finned three-box). A pontoon body in `build_car.py` is a narrow central hull (`hull_scale`: 0.84 of
the sprite outline at the cabin, 0.76 at the tail, 0.34–0.46 at the nose, the measured `hood_shape` groove when the
art draws one) with a bullnose bonnet, welded open fenders over both axles reaching the full outline, welded TRIM
running boards between them, a vertical chrome/trim grille stacked in front of the nose cap, fender-mounted round
lamps, no fins/spear/rocker/arch lips/side markers/wheel-well drum. The wheel seat stays under the fender wall (`BODY.liner_flank` for the hull side). Measured ornaments clamp to the hull's deck width and follow its crowned lid on the hull stations; fastback trunk ornaments are skipped. `cars.py` writes `"hood_shape"` (`spritescan.SpriteParts.hood_catwalk()`); the part-map `HOOD`/`TRUNK` zones only cover `absx <= 0.58`.

### Car models: split windscreens read row by row (turn 575)

`spritescan.SpriteParts._split_post_curve(rows, x0, x1)` measures a split windscreen on a band the game's car table
placed (`cabin["synthetic"]`, which the classifier could not measure because the panes are dark): in every row of the
band it finds the glass on both sides of the centre line and measures the gap between them. A pillar is a gap of at
most 14 % of the body width that keeps its columns over at least 3/5 of the rows that have glass on both sides,
either free of glass or at least 0.07 brighter than the glass beside it, with the flank glass covering at least 18 %
of the flank's body pixels (so a chrome bonnet strip with paint either side is not a screen). `_stripe_runs_on`
rejects a gap that is a painted stripe continuing past the band into bonnet and roof as the same colour (the
Rumbler’s/Cop Car’s livery). Bands the art drew still use `_split_post`. Result: windscreen splits on 28 Dementia
Limousine, 41 Pickup, 64 Truck Cab SX and 86 Karma Bus added to the 4 measured ones (0, 29, 35, 82); the
`SPLIT_SCREENS` overrides (12, 19, 42, 50, 69 …) still stand. The three-box split pillar now clamps to 8–16 mm
(was 6–16) so the one-pixel Dementia Limousine post leaves a gap `carcheck` reads (`POST_GAP_MIN` 8 mm).

### Car models: lighter wheels (turn 573)

Every road wheel now has ten sides (`WHEEL_SIDES = 10`; the lorries, buses and pickups in `HEAVY_WHEEL_KINDS` keep
twelve, `HEAVY_WHEEL_SIDES = 12`), a three-ring tyre profile (sidewall → tread crown → sidewall, instead of five
rings) and a plain dished rim (`wheel()` fan to the hub centre; the five spokes and inner spokes' ring are gone). The
inner tyre cap is built only when the wheel well has a liner (`inner_cap=with_liner`), since the hull-side tunnel
already closes the wheel in the `pontoon_40s` bodies. Fleet: 477 534 triangles (from 510 606, −33 072, −6.5 %), no
new slivers (22 689 unchanged), 0 crossings, 0 duplicate triangle sets, 0 overhangs, `carcheck --all` 83/0 flagged.

### Car models: leaner body loft and details (turn 576)

- `TUB_ARC = 6`: the three-box tub's cross-section (`loft()` for `barrel` bodies and `tub_ring_section`) uses six
  arc steps each side instead of eight (45 → 37 points a ring; the barrel reads the same). `CABIN_ARC` stays 8 (the
  cabin at 6 made the GT-A1's wall cross its trim strip, 10 paint/trim pairs).
- `flank_levels = ()`: the tub's four extra band levels (0.20/0.36/0.52/0.72 of the belt) are gone — the arch is
  clipped to its own ring polygon (`ARCH_HOLE_SIDES`), not cut by face midpoints, so the bands only added eight
  points to every ring (37 → 29).
- `pontoon_fender`: rows are the hull's own stations over the fender plus the arch circle's angles (the six evenly
  spaced rows were a second set of cuts a few millimetres from the hull's arch stations).
- `lamp_dome` sides 10 → 8; the front bumper guards' `poly_tube` sides 8 → 6.
- Tried and reverted: `arch_stations` steps 6 (8 cars crossed paint/trim at the wheel arches: 006, 011, 019, 038,
  059, 060, 061, 086) and a 4-column fender grid (sawtooth along the fender crest).
- Fleet: 418 397 triangles (from 477 582, −59 185, −12.4 %; average 5 041 a car), slivers 17 200 (from 22 695,
  −24 %), 0 crossings, 0 duplicate triangle sets, 0 overhangs, `carcheck --all` 83/0 flagged.

### Car models: beetle wings, canopy panes and the chrome spear (turn 577)

- `build_beetle()`'s `fender()`: the four mudguards loft with a four-step `rounded_section` (21 points) as their
  section instead of the body dome's 37-point one — the wings are a small round arch; the Bug and the Big Bug drop
  ~1 550 triangles each.
- `add_canopy_glass_panel`: column shares thinned to 5 % of the pane (was 2 %) — the Schmidt's canopy panes came
  nearly column-for-column with the dome's own vertices (3 148 → 2 300-odd triangles for the four panes).
- `flank_strip` (the chrome spear): the ten evenly spaced cuts between its ends are gone; the adaptive split
  (`emit`, 0.25 mm off the wall) alone decides where the strip needs a column (Cop Car 7 024 → 6 764, Stretch
  Limousine 7 424 → 7 156).
- `TUB_ARC = 5` (was 6): the three-box tub section at five arc steps each side. `CABIN_ARC` stays 8 (at seven the
  GT-A1 still crossed its trim strip, 10 paint/trim pairs).
- Fleet: 397 865 triangles (from 418 397, −20 532, −4.9 %; average 4 794 a car), slivers 17 556 (from 17 200;
  the coarser strip adds ~30 on the spear cars, the beetle wings and canopy panes lose ~120), 0 crossings,
  0 duplicate triangle sets, 0 overhangs, `carcheck --all` 83/0 flagged.

### Car models: budget pass 3 — tub arc 4, fewer cabin stations, thinned fender rows (turn 582)

- `TUB_ARC = 4` (was 5): the three-box tub section at four arc steps each side (21 points).
- `build_threebox` greenhouse: five roof-arc stations (was seven; t = 0.10…0.90) and four along the rear screen
  (was five). The windscreen keeps its seven stations: at six the Furore GT's trim strip crossed the screen's
  base (8 paint/trim pairs).
- `pontoon_fender`: rows closer than 3 mm are thinned to one — the hull's own arch stations and the arch circle's
  angles often landed a millimetre or two apart and made a needle band across the whole wing.
- `curved_bumper` sides 8 → 6 (the bumper bar's D-section).
- Fleet: 370 857 triangles (from 397 865, −27 008, −6.8 %; average 4 468 a car; cumulative from turn 573:
  −106 725, −22.3 %), slivers 16 220 (from 17 556), 0 crossings, 0 duplicate triangle sets, 0 overhangs,
  `carcheck --all` 83/0 flagged.

### Car models: windscreen plan, the 1970s bonnet and its grille (turn 584)

- `glass_band_params`: a `windscreen_band` measured wider at its roof end than at its cowl takes
  `max(half_rear, 0.92 · half)` at the cowl. The sprite's arched front edge made the fit read the band as widening
  towards the roof — 17 of 39 measured screens were inverted trapezoids (Cop Car 0.289/0.656, Beamer 0.412/0.713,
  Meteor 0.336/0.633, B-Type 0.297/0.591) and their panes narrowed to a slot at the cowl.
- `cabin_top_scale_at`: a band with one width fades the lid's widening out over the band
  (`shape = 1 − smoothstep(ub)`), ending on the roof slab's own width (`cabin_top_scale`) at `roof_front` — the old
  step at the first roof station stood up as pointed ears over the windscreen's top corners (Morton +0.144 of the
  half width, U-Jerk +0.116, GT-A1 +0.104, A-Type +0.094, Benson +0.093).
- `fendered_front` skips the `finned_50s` shape (Cop Car 12, Stretch Limousine 32, Special Agent Car 84): their
  sprite measures no bonnet catwalk (`hood_shape present: False`) and the 1940s core read as a block on the hood.
  The pontoon hull (turn 568) carries the 1940s front instead.
- `fin_grille_half`: the `finned_50s` nose gets a grille on the end plane — a trim panel in a chrome frame with
  three chrome ribs, from the bumper bar's top to the bonnet's front lip, `max(width · 0.16, measured grille width)`
  wide, clipped clear of the lamps (its half is the lamps' `nose_obstacle`). The measured bead on the bonnet lip
  (rows ≤ `GR_MAX_ROW`) and the generic slab no longer run on that shape; the Cop Car's band starts at 0.048 of the
  length, past that row, so the bead built nothing before.
- Kept: the police/medicar flat `roof` uv role of turn 564 (the sprite's bonnet and roof are the same pale colour,
  the two-tone is top against flank), the measured `screen_bow_warp` (the art's own arch) and `ws_glass_end` 0.80.
- Fleet: 367 563 triangles (from 370 857, −3 294); slivers 16 393 (from 16 220); 0 crossings, 0 duplicate triangle
  sets, 0 overhangs, `carcheck --all` 83/0 flagged.

### Car models: the Cop Car's split screen and fenders that stop at the doors (turn 589)

- `vehicle_types.SPLIT_SCREENS`: the Cop Car (12) entry is gone. The 553 reading ("the bright centre is the roof
  light bar") was wrong — the light bar is at sprite rows 72..95 of the flipped sprite, the measured windscreen band
  (rows 40..44) is two dark panes either side of a pale pillar that `_split_post` measures at `x -0.016, w 0.063`.
  Spec 012 regenerated with `windscreen_split: true`; `car_012.glb` rebuilt. The other overrides stand (checked on
  zoomed crops: A-Type and B-Type are a centre chrome line over one pane, GT-A1 a roundel, Medicar/Fire Truck/U-Jerk
  the bonnet front, box/deck/container/hot dog no screen).
- `build_threebox` pontoon fenders: `_front_span[1] = min(_arch_front_end, _door_lo - gap)` and
  `_rear_span[0] = max(_arch_rear_start, _door_hi + gap)` with `gap = max(0.004, length · 0.004)` — the wing no
  longer starts inside the rear doorway (up to 139 mm on the Dementia Limousine; 122 Taxi, 91 B-Type/Taxi Xpress,
  74 Shark, 67 Wellard, 64 Jefferson, 44 Bulwark, 27 Dementia, 5 Romero; 10 mm into the front door on the Dementia).
- Running boards span the arch lips (`_arch_front_end + 0.004` .. `_arch_rear_start - 0.004`) instead of following
  the fenders' ends — otherwise the board ran over the rear tyre when the fender was clamped (wheel check: 37 mm
  into the Wellard's rear tyre).
- Fleet: 367 563 → 366 603 triangles; slivers 16 388; 0 crossings, 0 duplicate triangle sets, 0 overhangs,
  `carcheck --all` 83/0 flagged.

### Car models: the body's top faces read the plan out to the edge (turn 596)

- `bake_plan_uv()`: the up-facing (`ny > 0.7`) branch no longer switches to the flank band or the end art by a
  per-face proximity test (`near_edge` / `near_end`) — only the Medicar/Cop Car and one-box bodies take the flat
  `roof`, every other top face takes `plan` right out to the silhouette edge. The old switch split one smooth
  bonnet/shoulder between the plan and the 1D flank band at the threshold and showed as a sawtooth; the runtime
  sheet already cleans the outline ring out of the plan and fades the flank to the same paint, so the plan edge
  blends by itself. Side and along-car faces keep their own tests.
- Fleet 83 models rebuilt (78 changed, 5 byte-identical, triangles unchanged at 366 835), `carcheck --all`
  83/0 flagged, 0 overhangs, `test_build_car.py` passes.

### Car models: the guessed rear window on buses, tow truck and tractor cabs (turn 595)

- `build_onebox`: a flat rounded rear pane on the bus tail cap (`lerp(belt, win_top, 0.10..0.94)`, `0.82·0.92` of
  the tail's half width). The one-box raked rear-screen path never fires on a bus — at `rear_rake` 0.05 the band
  `rw_t0 = 1 − 0.80·tail_rake` (0.96) is past `rw_t1` (0.92) — so the Bus (11) and the Karma Bus (86) had no rear
  glass at all.
- `build_cabbox`: the cab-back rear screen block now covers `("pickup", "tow")`; the Tow Truck (58) gets one rounded
  pane between `cab_belt` and `cab_win_top`.
- `build_tractor`: a rounded pane on the cab's back face (`cab_back`, between `belt` and `win_top`, `0.72·0.92` of
  `cab_half_at(cab_back)` when no band was measured) for Truck Cab (63) and Truck Cab SX (64).
- Left without a rear window: trains (6, 59, 60, 61), tank/trailers (54, 55, 65, 66), cargo-box trucks (7, 17, 21,
  76, 79) and the armoured Pacifier (3).
- Fleet 366 595 → 366 835 triangles (+48 a car); carcheck 83/0 flagged, 0 overhangs, 0 crossings, 0 doubles,
  slivers +2 each, `test_build_car.py` passes.

### Car models: the Cop Car's rear window read from the art, and its split rear screen (turn 591)

- `spritescan.SpriteParts._measured_windows`: a dark rear-screen fallback. When the chromaticity test finds no rear
  window and the **windscreen itself was picked by the dark fallback** (`windscreen_dark`), the dark rows (below
  0.68·ref) behind the bright run are read: 2-16 % of the body length, ending at least 2 % before the tail, and the
  run nearest the game's table rear offset is taken when its centre lies within 0.03 n of it. The Cop Car's rear
  window (sprite rows 108..110, two dark panes around a pale pillar, neutral grey glass the hue test cannot see)
  becomes measured; the Wellard's becomes 112..115 instead of the table's 114..116; the other 7 dark-windscreen cars
  are unchanged (and a blanket dark fallback would have caught 12 cars' tail rows).
- `_rear_split` runs on the measured band and finds the pillar in the `glass_like` mask → Cop Car
  `rear_window_split: true`, `rear_post {x 0.0, w 0.095}`; `rear_band {half 0.625, corner_rear 0.333}`.
- Specs 001/012 regenerated (sections, parts panels follow the new cabin rows; the Cop Car roof band grows from
  45..102 to 45..107 and the trunk panel shrinks 147 → 38 px); models rebuilt; carcheck 83/0 flagged, 0 overhangs,
  0 crossings, 0 doubles, slivers 221 (12) / 144 (1), `test_build_car.py` passes.

### Car models: a band two rows deep next to the roof is not a windscreen (turn 607)

- `tools/cars/spritescan.py`, `SpriteParts._measured_windows`: the roof is the longest bright run along the centre
  line, and the band searched just before it is the windscreen. A roof sign painted in the middle of the roof cuts
  the bright run in two — on the Taxi Xpress (51) the roof sign left the upper roof 83..112 as the longest run
  and its own dark edge (rows 76..77) as the "windscreen", so the model's cabin started at 60 % of the length
  while the sprite's roof runs from row 48 to 112 (windscreen 40..47, rear window 113..117).
- When the band next to the roof is a sliver (fewer than 3 rows) the search continues to the next solid band
  before it (3..30 % of the length, at least 2 % from the nose), and that band is accepted only when the game's
  car table places it at the front of the cabin (the reconciler's 10 % of the length). The Furore GT's next band
  back is the bonnet's chrome stripe (rows 13..27 against the table's 41) and stays rejected.
- Taxi Xpress (51): windscreen 42..46, roof 47..112, rear 113..117 — the art's chrome stripe down the pane now
  reads as a split screen; `windscreen_band half` 0.4 → 0.594; roof-sign `beacon` row 95 → 79.5. GT-A1 (19):
  windscreen 42..47, roof 48..78 (was 51..52 / 53..78).
- Specs 019/051 regenerated (`sections`, `parts`, `classes` follow the cabin), models rebuilt (019 4 634 → 4 744,
  051 4 760 → 4 696 triangles; fleet 366 881), `carcheck --all` 83/0 flagged, 0 overhangs, 0 crossings, 0
  duplicate triangle sets, `test_build_car.py` passes; both checked in a hidden game run on the model test stand.

### Car models: a thin measured windscreen grows over the dark rows around it (turn 611)

- `tools/cars/spritescan.py`, `SpriteParts._measured_windows`: after the turn-607 rule (a sub-3-row band next to
  the roof hands the search to the next solid band before it), a band that is still fewer than 3 rows deep is grown
  upward and downward over the adjacent rows that stay dark (`S < 0.60·ref`, the dark-glass threshold of the
  fallback), capped at 30 % of the body length. The grown band is kept only when the game's car table still places
  its front-window offset at the cabin's front (the same 10 % of the length the reconciler uses).
- Furore GT (83): the art's curved neutral-dark screen spans rows 43..58 and the chromaticity test only caught its
  darkest rows 53..54 → windscreen 41..55, roof 56..94 (was 53..54 / 55..94); `windscreen_band half` 0.5 → 0.714
  (`half_front` 0.238, `half_rear` 0.704), `windscreen_bow` 0 → 5.75 px.
- The corrected cabin shifts the bonnet zone with it: the sprite's chrome bonnet stripe is now measured as a hood
  ornament (10 rows, z 0.224..0.320, w 0.188) and built as a raised deck plate.
- Spec 083 regenerated (only car changed of 83), model 83 rebuilt 4 798 → 4 950 triangles (fleet 367 033);
  `carcheck --all` 83/0 flagged, 0 overhangs, 0 crossings, 0 duplicate triangle sets, `test_build_car.py` passes.

### Car models: the Panto's roof band realigned after a replaced windscreen band (turn 612)

- `tools/cars/spritescan.py`, `SpriteParts._find_glass_rows`: a measured windscreen the classifier finds no glass in
  is replaced with the game table's band; the roof band, which the reconciler had cut to start right after the
  measured screen, now starts after the replacement instead (kept when it stays a valid band). On the Panto (16) the
  rejected screen 21..24 left the roof starting at 25 over the table's screen 26..29, so the roof covered the
  windscreen band and the art's chrome strip at the screen's head became a 32 mm roof ornament.
- Panto (16): `roof [25, 93] → [30, 93]`, windscreen 26..29, rear 94..98; the phantom roof ornament leaves the
  details; `sections` roof 30..93, roof panel z0 0.225 → 0.270. Spec 016 regenerated (only car changed of 83),
  model 16 rebuilt 4 318 → 4 370 triangles (height 0.382 → 0.350 m, windscreen pane z −0.267..−0.249 →
  −0.236..−0.212).
- `carcheck --all` 83/0 flagged, 0 overhangs, 0 crossings, 0 duplicate triangle sets, slivers 178 → 172,
  `test_build_car.py` passes; checked in a hidden game run on the model test stand.

### Car models: the taxis' roof signs follow the sprite's own sign box (turn 613)

- `tools/cars/spritescan.py`, new `SpriteParts.roof_sign()`: the dark box painted inside the roof band — its row
  share along the roof from the front, its row count (length) and its half width as a fraction of the body's half
  width. The centre-thirteen luminance (middle 30 % of the width) finds the dark run (below 0.62 × the roof's 90th
  percentile), grown over adjoining rows below 0.78 × it (the sign's lit face inside its dark frame).
- `tools/cars/cars.py` writes the spec field `"roof_sign"` for the taxi style (null elsewhere, like `beacon`).
  Taxi (56): share 0.336, 24 rows, half 0.456. Taxi Xpress (51): share 0.362, 24 rows, half 0.431.
- `tools/models/blender/build_car.py`, `add_roof_extras`: the taxi branch builds the lit sign (LAMP) as a
  crown-following `add_deck_plate` at the measured box — 20 mm over a 2 mm lift, 6 columns — instead of a small box
  at the roof's middle; the new `roof_at(z, x)` argument is the cabin's own wall (`build_threebox` passes
  `cabin_wall_y`), so the wide plate rests on the crowned roof; one-box/cab/tractor keep the plain box fallback.
- Models rebuilt: 51 4 696 → 4 772 triangles, 56 4 670 → 4 730 (fleet 367 221); `carcheck --all` 83/0 flagged,
  0 overhangs, 0 crossings, 0 duplicate triangle sets, slivers unchanged, `test_build_car.py` passes; both checked
  in a hidden game run on the model test stand.

### Car models: ornaments that straddle a measured lamp band keep their clear rows (turn 614)

- `tools/models/blender/build_car.py`, `add_surface_details`: a hood/boot ornament whose box overlaps a measured
  front/rear lamp profile was dropped whole (the art's bright lamp band was read as an ornament too). Now the
  profile is cut to the rows outside the union of the overlapping lamp boxes' z-span (1.5 mm clearance) and the
  widest remaining run is built when it has at least 2 rows and keeps half the blob's length; a blob wholly on the
  band is still dropped (65 of 69).
- Restored: B-Type (50) chrome bonnet strip (z 0.165..0.276 above the headlamp band's last row), GT-A1 (19) boot
  badge (rows 0.752..0.831 ahead of the tail-lamp band), Big Bug (38) bonnet centre badge, Box Car (6) tail deck
  plate.
- Models: 050 4 500 → 4 588, 019 4 744 → 4 780, 038 7 750 → 7 770, 006 2 524 → 2 544 triangles (fleet 367 385);
  `carcheck --all` 83/0 flagged, 0 overhangs, fleet 0 crossings, 0 duplicate triangle sets, slivers unchanged,
  `test_build_car.py` passes; B-Type and GT-A1 checked in a hidden game run on the model test stand.

### Car models: the pontoon fenders close onto the hull (turn 616)

- `tools/models/blender/build_car.py`, `pontoon_fender` (the 1940s `pontoon_40s` / `fastback` / `tapered` hulls,
  18 cars): the wing was an open sheet 8.5 mm off the hull flank with both z ends open, so from behind the gap
  between the inset hull (0.76–0.84 of the sprite outline) and the wing's outer wall (0.985) was a see-through
  cavity down to the running board. Now:
  1. the inner edge sits on the hull (`+ 0.0012` clearance instead of `+ 0.0085`);
  2. each end row is closed with a painted section face (`add_face` of the row's own loop: hull flank → ridge →
     lip, outward ±z);
  3. outside the wheel arch a plain underside strip runs from the lip inboard to the hull at the lip's own height
     (`y_bot`), in runs that stop at the arch's lip rows — over the arch the lip rides the arch circle at the liner
     drum's radius, so there is no floor there and the wheel well stays dark (a floor bridging the arch tripped the
     builder's wheel check: 61 mm into the tyre circle).
- 18 pontoon models rebuilt (+48..68 triangles each, the four end faces are n-gons); fleet 367 385 → 368 405
  triangles, `carcheck --all` 83/0 flagged, 0 overhangs, 0 crossings, 0 duplicate triangle sets, slivers unchanged,
  `test_build_car.py` passes.

### Car models: the pontoon bonnet follows the sprite's catwalk, and the front wing runs to the scuttle (turn 618)

- `tools/cars/spritescan.py`, `SpriteParts.hood_catwalk`: also returns `row_front` / `row_cowl`, the art rows the two
  half-width averages were taken over (the window is 6 %..30 % of the length, capped at the windscreen). 82 of 83
  specs regenerated with the two new `hood_shape` keys.
- `tools/models/blender/build_car.py`, `hull_scale`: where the art draws the catwalk (`hood_shape.present`) the
  bonnet's plan is the straight line through `(row_front, half_front)` and `(row_cowl, half_cowl)` — an isosceles
  trapezoid narrower than the body (B-Type 0.41 → 0.55 of the outline, body 0.84) — and the scuttle flares from it
  out to the body over the last `length × 0.055` before the cowl; `tub_zs` gets the flare's own stations so the hull
  mesh follows the curve (without them the flank was one quad and crossed the cabin's wall at the door's corner).
  Cars: 001, 010, 018, 031, 050, 051.
- `build_car.py`, `_front_end = min(door_lo − gap, max(arch_front_end, cowl))`: the front wing runs from the nose to
  the scuttle instead of stopping at the arch's rear lip (long-bonnet cars: the Wellard's wings reach 29 cm further
  back, as its sprite draws them); a car whose axle sits behind the cowl keeps the arch span.
- 15 of 18 pontoon models changed (+20 .. +264 triangles, fleet 368 405 → 369 837); `carcheck --all` 83/0, 0
  overhangs, 0 crossings, 0 duplicate triangle sets, slivers +17, `test_build_car.py` passes.

### Car models: the tractor's door handles on the cab door (turn 620)

- `tools/models/blender/build_car.py`, `build_tractor`: `door_flank = cab_flank(z, y)` instead of
  `max(cab_flank, half_width_at(z) * TUB_NARROW)` — the tractor's cab is 0.42–0.45 of the width while the plan half
  is 0.3125, so the door handle was built 35 mm (063) / 33 mm (064) off the door, hanging beside the cab (the same
  fault the mirror had, fixed in turn 507). One-box and cab-box builders keep the max (their flank is the plan's own
  width; probe: 0.1–7.9 mm on all 21 other cars).
- Note for atlas tools: the atlas is indexed by `cars.json`'s `sprite`, not by the car number (63 → sprite 57,
  64 → 58, 70 → 63); crop `crops[info["sprite"]]`.

### Car models: the pontoon wings and running boards follow the sprite's waist (turn 621)

- `tools/models/blender/build_car.py`: `smoothed_measured` keeps the smoothed station half widths before
  `straight_side` flattened the middle (the 1940s art draws a waist between the wings: B-Type 0.234 at the doors
  against 0.281 at the axles); new `measured_half_at(z)` reads it.
- `pontoon_fender`: the wing's outer wall is capped by `measured_half_at(z) · 0.985` and the wing ends where the
  outline meets the hull's flank (longest contiguous run of rows with `cap > x_in + 6 mm`); the running board's
  outer edge is capped by `measured · 0.965` (floor `x_in + 4 mm`). 9 of the 18 pontoon cars have such a waist
  (0.81–0.88 of the flat width; 010/014/028 are 1.00 and stay as they were).
- 18 pontoon models rebuilt: plan IoU mean +0.0257 (Wellard 0.920 → 0.968, B-Type 0.915 → 0.962, Z-Type 0.911 →
  0.956), fleet 369 837 → 369 657 triangles, slivers 3 363 → 3 362, `carcheck --all` 83/0, 0 overhangs, 0 crossings,
  0 duplicate triangle sets, `test_build_car.py` passes.

### Car models: the pontoon wing ends taper into the hull (turn 622)

- `tools/models/blender/build_car.py`, `pontoon_fender`: the wing is the run of valid rows **containing the axle**
  (turn 621's longest-run rule dropped the Benson's whole tail because one row was 2.4 mm inside it); each end gets
  one interpolated boundary row (bisection between the last row that fits and the first that does not), so the wing
  tapers down to the hull; the fit test asks for 12 mm of wing beside the hull (6 mm gave +11 slivers).
- Benson 035 plan IoU 0.9734 → 0.9786; fleet 369 657 → 369 601 triangles; slivers 3 362 → 3 360; `carcheck --all`
  83/0, 0 overhangs, 0 crossings, 0 duplicate triangle sets, `test_build_car.py` passes.

### Car models: the truck cabs' full-width fenders and chassis deck (turn 623)

- `tools/models/blender/build_car.py`, `build_tractor`: the sprite draws the truck as one full-width rectangle, so
  the front fender rail runs on to the nose (`fz0 = min(z_front_wheel − 1.75 r, z_nose + 0.004)`), the rear rail
  starts behind the cab (`guard_front = min(tandem[0] − 1.1 r, cab_back + 0.004)`), both stand at `width · 0.4275`
  (outer face 0.985 of the outline), the chassis deck runs from the cab's back to the tail at `width · 0.70`, and the
  fuel tank stands 12 mm proud of the cab flank (was 30 mm).
- Plan IoU: Truck Cab 063 0.8735 → 0.9676, Truck Cab SX 064 0.8782 → 0.9517; triangles unchanged (fleet 369 601),
  slivers 063 732 → 716, `carcheck --all` 83/0, 0 overhangs, 0 crossings, 0 duplicate triangle sets,
  `test_build_car.py` passes.

### Car models: the flat flank covers the cabin only (turn 628)

- `tools/models/blender/build_car.py`: `straight_side(widths, lo, hi)` takes the station span it flattens instead of
  flattening the middle 86 % to the widest station anywhere in it. The span comes from the art: `measured_cabin_z()`
  reads the measured glass rows (`glass.windscreen` → `glass.rear_window`/`roof`; row 0 of the reversed art is the
  front, so the model's front is −z) and falls back to the table's `front_window`/`rear_window` offsets;
  `cabin_stations(z0, z1)` turns that z range into station indices, clipped to the old 14 %..86 % window. The station
  just outside the span takes a half ease towards the flat (a chamfer at the cabin's edge, not a crease).
- Effect: the nose, the bonnet and the tail keep the width the sprite draws. A sprite whose rear half is uniformly
  narrower than its front (Rumbler 30 px against 32, Tow Truck bed sides, Box Car wagon sides) no longer gets the
  fenders' width over the whole body. `dense_z`'s `simplify_profile` keeps the stations the new outline needs, so
  triangles rise a little (fleet 369 601 → 376 979) — the count moves both ways per car.
- Plan IoU mean 0.9596 → 0.9621 (60 of 83 cars changed): Tow Truck 058 0.9213 → 0.9545, GT-A1 019 0.9336 → 0.9510,
  Taxi Xpress 051 0.9595 → 0.9757, B-Type 050 0.9615 → 0.9774, Furore GT 083 0.9229 → 0.9371; worst regression
  Train Cab 060 0.9694 → 0.9643. `carcheck --all` 83 cars, 1 flagged (Fire Truck 017 `plan 0.8998` against the 0.90
  floor, 0.9012 before — that metric reads the station medians, which at a rounded nose under-read the art; the
  sprite metric on the same car is 0.9086), 0 overhangs, 0 crossings, 0 duplicate triangle sets, `test_build_car.py`
  passes.

### Car models: the trains' coupling gap (turn 629)

- `tools/models/blender/build_car.py`, `straight_side(widths, lo, hi, coupling=None)`: when `coupling` (the raw
  `half_widths`) is given, a station inside the flattened span that is ≤ 0.85 of the span's widest while both its
  neighbours are ≥ 0.90 of it keeps its measured width. That is the gap between the two coupled wagons the train
  sprites draw (the Box Car 006: station 12, 0.81 of the wagons' width over rows 116..139 of the art), not the roof
  shading the flat exists for. Read off the raw stations — the 3-point average fills a one-station gap. Wired for
  `kind == "train"` only (the Box Truck has a similar dip at its cab/box joint; the cabbox builder already models
  that as its own narrower cab plus a 1 mm slit).
- Box Car 006: plan IoU 0.9086 → 0.9147, 2 980 → 3 198 triangles; fleet mean 0.96206 → 0.96213; `carcheck --all`
  83/1 (the Fire Truck 017 flag from turn 628), 0 overhangs, 0 crossings, 0 duplicate triangle sets, slivers
  16 801 → 16 810, `test_build_car.py` passes.

### Car models: the Fire Truck's cab is the widest part of its outline (turn 630)

- `tools/models/blender/build_car.py`, `build_cabbox`, `style == "fire"` only: the sprite draws the ladder body
  80 art px wide and the cab 84, so the cab scale is multiplied by `cab_widen = 1.02 / 0.98` (cab at 1.02 of the flat
  width) and the cargo stations take `half_width_at(z) · 0.97` (was `· 1.02`). The other cab-box bodies keep 1.02.
- `tools/models/modelsheet.py`, `plan_iou`: compared `tobytes()` of two mode-"1" images, i.e. per packed byte (eight
  scale-4 subpixels each) — a flank moving up to two art pixels scored the same. Now per pixel (`np.asarray(...)`).
  Plan IoU numbers from turns 616–629 were on the byte basis (≈ +0.004); the fleet mean on the same models is
  0.9577 per pixel against 0.9621 per byte.
- Fire Truck 017: plan IoU 0.9031 → 0.9270 (per-pixel metric), 3 898 → 3 970 triangles, fleet 377 269, slivers 017
  234 → 247, `carcheck --all` 83 cars 0 flagged (was 1), 0 overhangs, 0 crossings, 0 duplicate triangle sets,
  `test_build_car.py` passes.

### Car models: the Beetle mudguards run to the sprite's wide band (turn 635)

- `tools/models/blender/build_car.py`, `build_beetle`:
  - `outline_extent(axle_z, direction, limit_frac=0.90)`: a mudguard runs from its axle while the sprite's measured
    outline (`raw_half_width_at`) is still ≥ 0.90 of its reach. The four extents come from it; the two cabin-side
    ones are still capped by the door panel's edge (a beetle without doors falls back to `wheel_radius·2.4`/`2.2`).
    Big Bug: the rear wing now reaches the art's fastback band (0.129 → 0.193), its nose wing stops at the round
    nose (0.138 → 0.082).
  - `fender_bump(along)` with `FENDER_BUMP_POWER = 0.15` (was cos**0.35 inline): the mudguard stays at the outline's
    width over almost all its length and rounds only at the tips.
  - `fender_mesh_top` is the smooth curve (no station kink): the headlight tube follows it instead of an
    interpolated polyline; the lamp's centre is clamped inside the mudguard (`+ lamp_r·1.35`) and the tail lamp's
    plaque stays at the axle's shoulder (`min(rear_to_tail·0.55, wheel_radius·1.22)` — at 0.55 of the long tail it
    refined to 19 × 66, 5 344 triangles for one lamp).
- Big Bug 038 plan IoU 0.9255 → 0.9513 (7 770 → 8 430 triangles), Bug 008 0.9680 → 0.9723 (7 644 → 7 768); fleet
  mean 0.9580 → 0.9583, fleet 378 053 triangles; slivers 008 175 → 181, 038 196 → 198; `carcheck --all` 83/0,
  0 overhangs, 0 crossings, 0 duplicate triangle sets, `test_build_car.py` passes.

### Car models: the Tank's track pods and the hull's waist (turn 636)

- `tools/models/blender/build_car.py`, `build_tank`: the sprite draws the running gear as two track pods (front and
  rear) with the hull pinched between them (Tank 054: 0.87 of the widest over stations 8..11, rows 84..111 of the
  92 × 162 art). `pods` = the runs of raw stations standing at ≥ 0.99 of the widest one, each extended half a
  station either way and clamped to ±0.47L; the track rails, the road wheels (count per pod from `2.3 r`) and the
  side-skirt blocks (count per pod from `0.225L`) are laid over each pod. The hull's stations and `hull_half_at_z`
  read the measured outline (`smoothed_measured` / `measured_half_at`) instead of the flattened flank.
- Tank 054 plan IoU 0.9396 → 0.9607 (4 222 → 4 794 triangles), fleet mean 0.9583 → 0.9586, fleet 378 625
  triangles, slivers 054 80 → 68, `carcheck --all` 83/0, 0 overhangs, 0 crossings, 0 duplicate triangle sets,
  `test_build_car.py` passes.

### Car models: glass panels are triangulated with their own winding (turn 639)

- `tools/models/blender/build_car.py`, `add_glass_panel`: each grid cell is added as **two triangles** (each wound to
  face out along its hint) instead of one quad — the glTF exporter's triangulation of a warped quad inherits the
  parent's winding and can turn one half inside out (the Schmidt's canopy, the Morton's bubble shoulder).
- `add_canopy_glass_panel`: the interior z rows are thinned with `thin_z_rows(zs, 0.0012, stations)` like a side
  window's (the pane's two ends stay): a fixed share landing 0.01 mm from a dome station made a sliver row whose
  cells came out inside out.
- `build_beetle`: `fender_half` 0.052 → 0.049 of the width — at 0.052 the Bug's wing inner wall grazed the dome's
  trim band (4 `car_paint/car_trim` crossing pairs from turn 635); 0.049 keeps the same plan silhouette and 0
  crossings, 0.043 loses 0.0009 IoU.
- Fleet: inverted winding 20 → 0, crossings 0 (83/83), `carcheck --all` 83/0, 0 overhangs, 0 duplicate triangle
  sets, `test_build_car.py` passes; triangles 378 625 → 378 360, slivers 16 819 → 16 594, plan IoU mean 0.9586
  (unchanged).
- Note: `tools/audit/audit_car_models.py --only` takes **file basenames** (`--only car_008`), not car numbers; a
  `--only 008` run matches no file and prints only `totals:`.

### Car models: passenger cars raised 9 % (turn 642)

- `tools/models/blender/build_car.py`, `passenger_car_height`: the returned height is multiplied by
  `PASSENGER_CAR_HEIGHT_SCALE = 1.09` **after** its own `min`, so the pedestrian-height cap and the narrow car's
  `profile × width` roofline both scale and each car keeps its proportions; the three callers' clamp
  `clamp(passenger_car_height(…), 0.20, 0.38)` became `0.20, 0.42` (Wreck 9). Vans, buses, trucks, tractors,
  trailers, tanks, trains, pickups, the tow truck and the APC never call it — their heights are byte-identical.
- Heights: sports +0.025..+0.027, car +0.029..+0.035, compact +0.028..+0.031, limo +0.028, beetle/ wreck +0.030;
  plan (x/z) moves ≤ 2.7 mm.
- `side_door_seams()` is shared by `add_door_seams` and the chrome `flank_strip`: the strip leaves its cells out
  over each side door's seam span (`gaps`, the seam edges become strip cuts, so the break is exactly the gap width) —
  in a twisted cell the seam, 0.5 mm above the strip, read the wall wider and the two crossed (Beamer 005).
- `arch_lip_width(z0, z1, y0, y1, width, flank, flank_plain=None)` replays the fender lip's ring quads
  (`add_arch_lips`: 12 segments, 3 radii, `ARCH_LIP_OFFSET` × 0.9/3.2/1.6 proud) over a rectangle;
  `add_side_markers` takes the greater of its own grid reading and that, so a marker under the lip no longer cuts
  the paint (Miara 037).
- Fleet: 83 models, 378 213 triangles (−147), slivers 16 448, 0 crossings, 0 inverted winding, `carcheck --all`
  83/0, 0 overhangs, 0 duplicate sets, plan IoU mean 0.9585, `test_build_car.py` passes.

### Car models: the Train FB is an open flat wagon (turn 644)

- `tools/models/blender/build_car.py`, `build_onebox`: `flatbed = kind == "train" and style == "flatbed"` turns the
  Train FB (061) from a box car into the flat wagon its sprite draws. The body is the deck: `params["height"] = 0.40`
  clamps to the floor **0.28** (a 6.5 cm slab from `base + wheel_radius * 1.52` to 0.28, no wheel arch, no band levels).
- The deck's plan is the measured outline: `half_at_deck(z)` uses the measured stations at the end three stations either
  side and the flattened flank in the middle, and `rear_taper` is off for the flatbed.
- Deck parts from the sprite's own rows: two side sills, two centre beams (at ±0.25 of the half width) and four CHROME
  buffer pads on the end platforms; lights in the deck's end face (`lamp_y`), couplings in the same face.
- `add_floor_pan`, `add_simple_bumpers` and `add_measured_details` are skipped for the flatbed (no bumper bar and no
  pan 15 cm under the deck; the art's bright blobs are the pads and the sill rivets, already built).
- Numbers: Train FB plan IoU 0.9004 → 0.9160, 3 300 → 1 304 triangles, height 0.668 → 0.345, fleet 376 217
  triangles, plan IoU mean 0.9587, audits 83/83 clean, `test_build_car.py` passes.

### Car models: a train keeps its measured flank (turn 645)

- `tools/models/blender/build_car.py`, `straight_side`: with `coupling` given (`kind == "train"`, the four rail cars)
  the measured stations are **not** flattened to the widest one — a train's sprite is the art's own outline (ladder
  and strap bands at 84 art px, the wagons 76-80 px) and not a shaded cabin. Only the coupling dip is sharpened,
  from the raw stations (one station at ≤ 0.85 of the span's widest with both neighbours ≥ 0.90).
- Numbers: Box Car 0.9090 → 0.9261, Train 0.9333 → 0.9338, Train Cab 0.9612 → 0.9616, Train FB 0.9160 → 0.9211;
  fleet 377 713 triangles (+1 496, the trains' extra rings), slivers 16 443, plan IoU mean 0.9590.

### Car models: a wreck keeps the shell its art draws (turn 648)

- `tools/models/blender/build_car.py`, `straight_side`: the parameter `coupling` is now `outline` — the raw station
  list for a body whose sprite is its own outline. Wrecks (`style == "wreck"`, the 10 Wreck bodies) join the trains:
  the measured flank is **not** flattened to the widest station, so the burnt waist the art draws stays (Wreck 9: 92
  art px at the ends, 80 over rows 84..117). The coupling sharpening runs for `kind == "train"` only.
- Numbers: Wreck 9 0.9167 → 0.9341, Wreck 6 0.9226 → 0.9392, Wreck 1 0.9544 → 0.9623, Wreck 3 0.9516 → 0.9570,
  Wreck 8 0.9598 → 0.9647, Wreck 7 0.9394 → 0.9448, Wreck 2 0.9481 → 0.9497 (three shallower wrecks −0.0004..−0.0006);
  fleet 380 369 triangles, slivers 16 491, plan IoU mean 0.9597, audits 83/83 clean.

### Car models: the Fire Truck's cargo follows the measured outline (turn 650)

- `tools/models/blender/build_car.py`, `build_cabbox` (`style == "fire"`): `cab_half_at` and the cargo stations read
  `measured_half_at(z)` (the measured stations, before `straight_side` flattens the span) and the cargo has no 0.97
  widening factor — the sprite's ladder body is 76 of the art's 84 px with 68 px bracket rows, while the flattened
  station gave the whole cargo the cab's 84 px (40.7 px half).
- Numbers: Fire Truck plan IoU 0.9270 → 0.9516, 3 970 → 4 066 triangles; fleet 380 465 triangles, slivers 16 490,
  plan IoU mean 0.9600, audits 83/83 clean.

### Car models: the tank's ends are its two track pods (turn 653)

- `tools/models/blender/build_car.py`, `build_tank`: the art's ends (054, 92 × 162) are transparent over the middle for
  rows 0..9 (rear) and 150..161 (front) — the deck ends 10 rows inside the end plane and the pods run out to it. The
  hull's loft now stops at those two cuts (+0.555 / −0.539) and each pod carries its end as **prongs**: per art step
  two boxes (a TRIM flank up to the keel width under `track_top`, a PAINT deck out to the pod's edge), with the
  bumper standing on the pods' end faces instead of a full-width bar (`add_simple_bumpers` is not called for the tank
  any more). The buried tow hooks are removed and the rear exhausts' axis stops on the hull's tail ring.
- Numbers: Tank plan IoU 0.9607 → 0.9835, 4 794 → 4 722 triangles, crossings 0, inverted winding 0; fleet 380 393
  triangles, slivers 16 488, plan IoU mean 0.9603, audits 83/83 clean.

### Car models: the Transporter's detail follows the art's row order (turn 655)

- `tools/models/blender/build_car.py`, `build_trailer` (transporter): the row→z map was mirrored — the renderer paints
  the sprite with `v = 0.5 - z / length`, so the sprite's first row is the vehicle's rear. `z_of_row` now returns
  `length/2 - row/art_h*length`; the rail span, the hitch beam length (`abs`) and the wedge's front normal
  `(0, 0, -1)` were fixed with it. The chrome arch (rows 204..215) and the hitch frame's V (216..245) now stand on the
  nose, where the art draws them.
- Numbers: Transporter 1 758 triangles, slivers 168, crossings 0, inverted winding 0, plan IoU 0.9316; fleet 380 393
  triangles, plan IoU mean 0.9603, audits 83/83 clean.
- `tools/models/blender/test_build_car.py`: checks for the flank rule — `straight_side` flattens a car's cabin span,
  `outline=` keeps the measured flank, a train keeps its coupling dip.

### Car models: the Transporter's deck is the sprite's open deck (turn 657)

- `tools/models/blender/build_car.py`: new **`pierced_slab(stations, y_bottom, y_top, gaps, material)`** — a flat slab
  with holes (top/bottom cut at every gap edge, walls into each gap, end caps = the solid part of the end section).
  `build_trailer` (transporter) builds its deck with it from the art's hole table (sprite 60, 80 × 254: centre slots
  rows 44..53 / 172..183, inner columns cols 28..29 / 50..51, rim columns cols 6..7 / 72..73, the hitch frame's V
  rows 222..243, the front gap rows 252..253 cols 22..57). The chassis is two rails at |x| 0.019..0.078 ending at
  row 230, the rail box stands on the art's rim band (0.90 of the half width, 0.10 wide), the TRIM wedge in the V is
  removed, and the support leg stands at row 218 reaching the deck's underside.
- Numbers: Transporter plan IoU 0.9316 → 0.9468 (0.9700 aligned by the model origin), 1 758 → 1 872 triangles,
  slivers 168 → 148, crossings 0, inverted winding 0; fleet 380 507 triangles, slivers 16 468, plan IoU mean 0.9604,
  audits 83/83 clean.

### Car models: the flat wagon's deck is the sprite's open deck (turn 658)

- `tools/models/blender/build_car.py`, `build_onebox` (flatbed): the deck is `pierced_slab` with the sprite's 396 art
  px of slots (sprite 55, 88 × 256: cols 32..33 / 54..55 inside the deck, cols 8..9 / 78..79 at the rim, rows 6..9
  cols 42..45 behind the rear buffer beam) and is square — the top and bottom are the full measured half width
  (`pierced_slab` has no chamfer profile; a barrel rim put the underside inside the sprite's outer slot). The deck's
  sill stands on the art's outer strip (cols 2..7) and the beam inside the inner slot's edge (cols 34..36); the flat
  wagon's `box_section_of` is a square 4-point section so `flank(z, y)` follows the slab.
- Numbers: Train FB plan IoU 0.9211 → 0.9342, triangles 1 640 → 1 512, slivers 76, crossings 0, inverted winding 0;
  fleet 380 379 triangles, slivers 16 468, plan IoU mean 0.9606, audits 83/83 clean.

### Car models: the Box Car is two wagons with the art's join pattern (turn 659)

- `tools/models/blender/build_car.py`, `build_onebox` (`boxcar_gap` / `boxcar_ends`): the Box Car's sprite (84 × 256)
  is two wagons drawn joined — the body is now two capped `loft` shells (rows 10..120 and 136..246) instead of one box,
  and at the join bands (rows 0..9, 120..135, 246..255) one PAINT box per span of equal rows from the art's columns
  (`join_rows`): the couplings (cols 28..55 / 32..51 / 36..47) and the side buffers (cols 8..25 / 58..75). The shelf
  rows take the art's own half width (`shoulders`), the floor pan is cut at the waist and the bumper bars are skipped.
- Numbers: Box Car plan IoU 0.9261 → 0.9732, triangles 3 496 → 4 122, slivers 103 → 113, crossings 0, inverted
  winding 0; fleet 381 005 triangles, slivers 16 478, plan IoU mean 0.9612, audits 83/83 clean.

### Car models: the Train's ends are the art's join pattern (turn 660)

- `tools/models/blender/build_car.py`, `build_onebox`: the Box Car's `boxcar_gap` branch is now `train_join`, one dict
  per train style (`gap`, `ends`, `shoulders`, `rows`). The Train (loco, 059) gets its two ends from the art's rows
  0..11 and 246..255 (coupling 38..45 / 34..47 / 34..49 and 36..47, side buffers 8..25 / 58..75); the body shell runs
  rows 12..246, the bumper bars are skipped and the shoulder stations keep the art's half width at rows 12 and 244.
- Numbers: Train plan IoU 0.9338 → 0.9673, triangles 3 754 → 3 846, slivers 222 → 232, crossings 0, inverted winding
  0; fleet 381 097 triangles, slivers 16 488, plan IoU mean 0.9616, audits 83/83 clean.

### Car models: a wreck keeps its measured outline (turn 662)

- `tools/models/blender/build_car.py`, `straight_side`: the `outline` branch (turn 646) returned the module's 3-point
  averaged stations, so every wreck's shell was blurred over three stations (≈ 13 art rows). A wreck
  (`kind == "wreck" or style == "wreck"`) now returns `list(outline)` — the measured stations as measured; trains keep
  the average plus the coupling-dip sharpening (the locomotive's ribs would otherwise come back as a wavy flank).
- Numbers: Wreck 9 0.9341 → 0.9386, Wreck 6 0.9392 → 0.9451, Wreck 0 0.9647 → 0.9691, Wreck 1 0.9740 → 0.9773
  (Wreck 5 / Wreck 8 −0.001); fleet 383 937 triangles, slivers 16 537, plan IoU mean 0.9618, audits 83/83 clean.

### Car models: the flat wagon's deck ends where the art's join pattern starts (turn 663)

- `tools/models/blender/build_car.py`, `build_onebox` (flatbed): the deck slab is now the art's body rows 14..243 run by
  run (`deck_runs`, 55 runs: the rim's jagged plank ends 0.3281 / 0.2983 are kept instead of the 25 averaged stations),
  and the join bands at both ends (rows 0..13 and 244..255 — coupling 40..47 … 38..49 and the buffer blocks
  10..27 / 60..77) are PAINT boxes in the slab's thickness (`flatbed_join`). `box_used` is the raw deck station list.
- Numbers: Train FB plan IoU 0.9342 → 0.9582, triangles 1 512 → 1 892, slivers 76 → 108, crossings 0, inverted
  winding 0; fleet 384 317 triangles, slivers 16 569, plan IoU mean 0.9621, audits 83/83 clean.

### Car models: the Train Cab's rear end is the art's join pattern (turn 665)

- `tools/models/blender/build_car.py`, `build_onebox` (`train_join`, `style == "coach"`): the coach's rear (rows 0..13
  of its 80 × 256 sprite) is a join pattern like the Box Car's and the locomotive's — the coupling (cols 34..43 →
  28..51) between the side blocks (6..25 / 54..73) and the six ladder blocks at rows 6..7. The shell now runs from the
  nose to row 14 (`ends = (row 256, row 14)`) and is capped there, the join stands as 23 PAINT boxes (`rows`), and the
  art's half width sits on rows 14 / 16 (`shoulders`). Its front stays the plain taper the art draws.
- Numbers: Train Cab plan IoU 0.9616 → 0.9816, triangles 3 600 → 3 532, slivers 120 → 122, crossings 0, inverted
  winding 0; fleet 384 249 triangles, slivers 16 571, plan IoU mean 0.9624, audits 83/83 clean.

### Car models: a box body keeps its measured outline (turn 667)

- `tools/models/blender/build_car.py`, the `straight_side` call: vans, buses, APCs and lorries (`kind` in van, bus,
  apc, truck, tow, pickup) pass `outline=half_widths` like trains and wrecks — the art draws the body's own shape there
  (the hot-dog van's narrower cab, the SWAT van's armoured waist, the APC's tapered nose), and the "cabin span" on a
  one-box body is nearly the whole vehicle, so flattening it built the van as a brick 4 art px too wide per side.
  Passenger cars keep the straight flank (turn 387).
- Numbers: SWAT van 0.9462 → 0.9783, TV van / Van 0.9540 → 0.9750, APC 0.9509 → 0.9715, Ice Cream 0.9577 → 0.9748,
  Hot Dog vans 0.9606 → 0.9744, Box Truck 0.9544 → 0.9624; 20 models rebuilt, fleet 388 723 triangles, slivers 16 869,
  plan IoU mean 0.9624 → 0.9646, audits 83/83 clean.

### Car models: a truck's cab is the width the art draws (turn 668)

- `tools/models/blender/build_car.py`, `build_cabbox`: `cab_scale_at` returns the Fire Truck's widen factor only — the
  old taper (0.86 at the bonnet, 0.94 at the windscreen, 0.98 at the cab's back) narrowed the cab a second time now
  that the trucks keep their measured outline (turn 667). Affects the trucks and both truck wrecks.
- Numbers: Garbage Truck 0.9500 → 0.9617, Tow Truck 0.9465 → 0.9589, Box Truck 0.9624 → 0.9713, Wreck 7 0.9435 →
  0.9557, Wreck 4 0.9424 → 0.9489, U-Jerk 0.9504 → 0.9553, Pickup 0.9614 → 0.9648, Fire Truck 0.9517 → 0.9544; 8 models
  rebuilt, fleet 388 651 triangles, slivers 16 892, plan IoU mean 0.9653, audits 83/83 clean.

### Vulkan frame path: the shot build (turn 669)

- **Per-draw frame blocks in the mapped buffer** (`vk3d.cpp`, `WriteModelBlock`): the colour pass's ModelFrame blocks
  and the caster list's are written in place (no zeroed vector, no second copy), and a **rigid** draw (`uSkinned <= 0.5`)
  writes its 17 rows and the attach matrix only — 336 B instead of 3 416 B; a skinned one (a walking ped) copies the
  whole block including its 48 bones. The sprite-program blocks (SpriteFrame) take the same mapped write.
- **World draw merging** (`appendDraw`/`pushDraw`): neighbouring world batches with the same texture and the same
  flags (alpha, water, flat) that lie back to back in the vertex buffer become one `vkCmdDraw` — 4 233 → 1 161 draws
  at a busy junction. `REG2_3D_VKNOMERGE=1` (read every shot, so the API `env` flips it live) disables it for an A/B.
- **Batch cull**: a bounding-sphere pre-test (the batch's `mRadius`) rejects the batches behind or well outside the
  view before the 8-corner frustum test; the survivors still take the exact test, so the draw list is unchanged.
- `REG2_3D_VULKANFRAMEDBG=1` prints each build step's running total (`modelblocks`, `caster models`, `caster sprites`,
  `buffers`, `sets+textures` …); the average build-step line now keeps 24 steps instead of 16.

### Car models: the flat wagon's join pattern, lamps and couplings (turn 670)

- `tools/models/blender/build_car.py`: `pierced_slab` clips its gap bands to the slab's own station range (a band
  beyond the stations stretched the flat wagon's deck from row 6 to row 244 and closed the art's join pattern), the
  flat wagon's `deck_st` gets a station at each end row of the deck (14 and 244), the flatbed skips `add_lamps` (its
  sprite's amber blobs sit on the deck ~0.3 m in from each end, not on the join plane) and its coupling stubs take
  the art's own spans (12 art px front, 8 rear, instead of `width * 0.22`).
- Numbers: Train FB 0.9582 -> 0.9638, triangles 1 892 -> 1 712; fleet 388 471 triangles, slivers 16 892, plan IoU
  mean 0.9654, audits 83/83 clean.
- Parked: an edge-preserving despike of the measured stations (mean 0.9678) — the lamps scale on the end half width
  and shrank threefold on the trains; see `STATUS-3D.md` turn 670.

### HUD: MINIMAP SIZE and MINIMAP ZOOM, SPEEDOMETER, DAMAGE FLASH (GitHub #134, #218, #161, turn 671)

Four options in the HUD group of the options page (DISPLAY page; all English-only texts, the other languages fall
back to English), all stored in the screen section of the registry:

| option | key | default | what it does |
|---|---|---|---|
| MINIMAP SIZE | `port_minimap_scale` | 100 | 70–150 % in steps of 10: the minimap's own size, apart from HUD SCALE (`minimap.cpp` multiplies the HUD scale by it; the pause menu's map on a HUD screen keeps its place and size). Needs MINIMAP. |
| MINIMAP ZOOM | `port_minimap_zoom` | 100 | 100–200 % in steps of 10: that much more of the map across (`BlocksAcross()` is multiplied by it, so the pixels per block drop and the same minimap shows further). Needs MINIMAP. |
| SPEEDOMETER | `port_speedometer` | on | the speed of the player's vehicle in km/h, right-aligned above the bottom-right names and above a mission text that reaches the corner, in both HUD styles (CLASSIC and NEW). The velocity is `Car::GetVelocity()`, for a train its lead car's `Car::GetCarLinearSpeed()` (cells per 30 Hz step) × 30 × 2.2 m per cell × 3.6 (`kSpeedCellMetres`), eased over 0,12 s. |
| DAMAGE FLASH | `port_damage_flash` | on | when the player's health drops, a red gradient pulse along the four screen edges (16 % of the shorter screen side, alpha up to 0.55) fades out over ~0.6 s, in both HUD styles. |

The speedometer and the flash are drawn by `PortHudSa::DrawOverlays` (`port/src/hud_sa.cpp`), called from
`Hud::DrawGui` after `PortHudSa::Draw` in both HUD styles. Test switches: `REG2_3D_SPEEDTEST=<km/h>` shows that
value on foot, `REG2_3D_FLASHTEST=<0..1>` sets the flash to that strength, `REG2_HUDDBG=1` logs the raw velocity.

### Car models: the Transporter's end rows and its outline (turn 672)

- `tools/models/blender/build_car.py`, `build_trailer` (`style == "transporter"`): the model's box was 5.5 % longer
  than the sprite (tow eye 55 mm past the nose, lamp domes 22 mm past each end plane), and `plan_iou` centres the
  model's box on the art's — every row read 2 art px out. The tow eye now ends at the art's horn rows, the lamp
  domes take `front_z`/`rear_z` flush on the end planes, the deck's end stations are the art's own rows (36 px rows
  2..3, 38 over 4..5, 40 from row 6; front 36 px over rows 252..253 with the cols 22..57 gap) and the four rear
  fingers (art cols 6..11, 16..21, 58..63, 68..73) are boxes.
- Numbers: Transporter 0.9468 -> 0.9754, triangles 1 872 -> 1 936; fleet 388 535 triangles, slivers 16 900, plan
  IoU mean 0.9657, audits 83/83 clean.

### Vulkan: the captured draw and the host buffers (turn 672)

- `PortVkModels::Draw` holds the ModelFrame rows (17 × vec4) and the attach matrix only; the 48 bone matrices live in
  `PortVkModels`' bone list (`AddDrawBones`/`GetDrawBones`, `Draw::mBoneIndex`) and only a skinned draw has them
  (`uSkinned` > 0.5; a rigid car, prop or tree leaves 3 KB per draw out). `WriteModelBlock` writes 336 B for a rigid
  draw and the bones at the `Block` layout's bone offset for a skinned one.
- `CreateHostBuffer` takes a `HostMemory` preference: `kHostDeviceLocal` (device local + host visible + coherent — the
  BAR) for the world vertex buffer and the model meshes the GPU reads every frame, `kHostCached` for the per-shot
  uniform blocks, `kHostPlain` (host visible + coherent) for staging. `REG2_3D_VKHOSTMEM=0` restores the old
  first-match selection (A/B), `REG2_3D_VKHOSTDBG=1` logs the memory type, flags and heap of every host buffer.

### Car models: the straight flank is capped 1.5 art px above the sprite (turn 677)

- `tools/models/blender/build_car.py`, `straight_side` + `STRAIGHT_SIDE_MAX_LIFT = 1.5`: the cabin-span flattening
  (turn 387) now lifts a station at most 1.5 art px above the measured width, so the shading dips are removed while a
  real waist the sprite draws stays. The 1940s bodies (`pontoon_40s`, `fastback`, `tapered`) keep the full flatten —
  their tub is already narrowed by the hull scale.
- Numbers: Sports Limousine 0.9374 -> 0.9537, Furore GT 0.9371 -> 0.9523, 17 models rebuilt, fleet 390 339
  triangles, slivers 16 983, plan IoU mean 0.9662, audits 83/83 clean.

### Natural light: the highlight shoulder, the bloom knee, the lamp glow (turn 760)

- The picture is no longer clamped per channel. `post.frag.glsl` ends with `PostHighlightRolloff(col, uTone)` on both
  renderers (`uTone` = `PostValues::mTone`, GL uniform `qTone`, Vulkan `PostFrame::mBloomFxaa.w`; `REG2_3D_TONEMAP=0`
  off). Mid-tones untouched, 1.0 → 0.95, hue preserved — measured on the noon frame: GL > 250 pixels 1.37 % → 0.00 %,
  the sky's ≥ 250 pixels 12.4 % → 0.2 %; Vulkan > 210 0.48 % → 0.18 %, > 250 0.04 % → 0 %.
- GL bloom knee `0.62..0.92` → `0.86..1.0`, gain `1.25` → `0.85` (see the Bloom bullet above).
- Self-lit model materials (`models.frag.glsl`, `uGlow`: a lamp lens, the taxi's roof sign, a ringing handset) keep the
  lamp's own colour: `lamp = uGlowColour · (0.62 + 0.32·g); lit = mix(lit, max(lit, lamp), g)` — it never adds past the
  display range on a sunlit surface (was `lit += uGlowColour · (0.55 + 0.45·g) · g`, which clipped the roof sign to
  254/254/203 white).
- The lacquer's sun reflection `sunLobe` is `pow(..., 64.0) · 0.90` (was `24.0 · 1.15`): a few-degree clear-coat
  glint under the shoulder instead of a 28° white sheet over a horizontal bonnet at noon.

### Vulkan: the post pass's global illumination (turn 682)

- On the Vulkan path the BLOOM option (`gl_bloom` 0..5, ENHANCED = 2) no longer blooms: it is the strength of a
  screen-space diffuse bounce in the same post shader slot (0 = off, 0.44 at ENHANCED). `REG2_3D_GI=<f>` overrides
  it for an A/B (read every frame, so the API's `env` flips it in one process). The GL renderer keeps its bloom.
- `REG2_GI_TAPS` (shader define, default 8) is the tap count. The disc is 2.1 world cells at 0.44 and clamped to 3 %
  of the screen; a pixel receives only the part of the gathered neighbourhood brighter than itself, in its own hue,
  and 45 % less of it after dark (`uGiNight`).

### Car models: the straight-flank cap drops to 0.5 art px (turn 688)

- `tools/models/blender/build_car.py`, `STRAIGHT_SIDE_MAX_LIFT = 0.5` (was 1.5): the cabin-span flattening now only
  removes the sub-pixel jitter of the 3-point averaged stations; a real dip the sprite draws (a coupe's 2 px cabin
  waist) stays. Swept 0.0 .. 1.5 over the fleet: mean 0.9662 at 1.5, 0.9677 at 0.5 (clean), crossings start again at
  0.4.
- Numbers: Coupe 037 0.9555 -> 0.9658, 047 0.9591 -> 0.9690, Hatch 016 0.9633 -> 0.9731, 013 0.9603 -> 0.9697,
  Furore GT 083 0.9523 -> 0.9617, Limousine 033 0.9537 -> 0.9631; 20 models rebuilt, fleet 392 369 triangles,
  slivers 17 056, plan IoU mean 0.9677, audits 83/83 clean.

### Vulkan: the capture path's lookups and the reused-shadow shot (turn 689)

- `PortVkModels::FindTexture` / `RegisterTexture` (`vk_models.cpp`) go through a texture id → index hash
  (`sTextureIndex`) instead of a linear scan over every registered texture; the shot build's mesh cache
  (`ShotMeshFor`) and its model/sprite/caster group maps (`vk3d.cpp`) are `unordered_map`s, not `std::map` trees.
- A shot with every shadow slice reused (`shadowReuse`) skips building the caster model/sprite blocks entirely.
- `REG2_3D_VULKANFRAMEDBG=1` also prints `[vk3d] frame build: params …, reflection …, colour … ms (total …)` every
  30th frame — the split of `RenderFullFrame` (the mirror shot carries the frame's shadow passes; the colour shot's
  time is its build + record + wait).

### Car models: the box bodies' end tuck is shallower (turn 694)

- `tools/models/blender/build_car.py`, `rear_taper`: `REAR_TAPER_NOSE = 0.06`, `REAR_TAPER_TAIL = 0.05` (was 0.11 /
  0.10), spans unchanged (8 % of the length at the nose, 10 % at the tail). The tuck of a van's / bus's / wreck's /
  train's plan corners was twice as deep as the sprite's rounding needs. Swept: 0.11/0.10 -> 0.9677, 0.08/0.07 ->
  0.9679, 0.06/0.05 -> 0.9680 (clean), 0.04/0.035 -> 0.9680 (5 models lose), no tuck -> 0.9679.
- Numbers: Ambulance 034 0.9846 -> 0.9878, 052 0.9783 -> 0.9810, 026 0.9723 -> 0.9746, 004 0.9752 -> 0.9773, Vans
  023/024/025 0.9744 -> 0.9762, 085 0.9745 -> 0.9763; 17 models rebuilt, fleet 392 377 triangles, slivers 17 069,
  crossings 0, plan IoU mean 0.9680, audits 83/83 clean.
- Measured and left out: pulling the outermost station to the measured one (`min(smoothed, raw)`) is worth 0.9677 ->
  0.9685 over the fleet, but 040, 045, 059, 060 and 069 then have fittings cutting each other (lamp/trim, paint/trim)
  because the nose fittings still read the averaged station — see turn 694 in STATUS-3D.md.

### Car models: the end stations pulled back to the art's tip (turn 695)

- `tools/models/blender/build_car.py`, after `WHEEL_RADIUS`: the first and last station of the smoothed profile are
  pulled back towards the measured station by at most `END_TAPER_MAX_CUT = 5.0` art px — the 3-point average lifts
  the tip (median +4.75 art px above the art's last row, 98 % of the ends too wide). An end whose wheel arch is
  clipped by the end plane (the Roadster 045's front axle 16 mm behind the nose) keeps its station. Swept: 1.5 ->
  0.9686, 2.0 -> 0.9687, 2.5/3.0 -> 0.9688, 4.0/5.0 -> 0.9689 (5.0 clean), 6.0 -> 0.9690 but crossings on 040 and 069,
  uncapped -> 0.9685 with 5 crossing models (turn 694).
- Numbers: Furore GT 083 0.9617 -> 0.9650, 053 0.9760 -> 0.9791, Hatch 016 0.9731 -> 0.9762, Coupe 037 0.9658 ->
  0.9688, 008 0.9722 -> 0.9748, 048 0.9701 -> 0.9724, 047 0.9690 -> 0.9713, Rumbler 071 0.9427 -> 0.9450; 71 models
  rebuilt, fleet 393 213 triangles, slivers 16 994, crossings 0, plan IoU mean 0.9689, audits 83/83 clean.

### Car models: the arch lip's flare is bounded by the plan (turn 697)

- `tools/models/blender/build_car.py`, `arch_lip_faces`: each arch-lip corner's x is bounded to the plan width at
  its own z — `half_width_at(pz) * ARCH_LIP_PLAN_SCALE` (1.02) — and never closer than `ARCH_LIP_MIN_PROUD` (0.6 mm)
  to the flank it stands on (clipped tighter, the lip sank into the paint: `car_paint`/`car_trim` on 017, 021, 069,
  076, 079). The lip's paint band stood up to 17 mm outside the sprite's own outline (the Coupe 037 row 37 read
  33.4 art px half against the art's 26). Swept: 0.98 -> 0.9692 (4 crossing models), 1.0 -> 0.9693 (14 losses),
  1.01 -> 0.9693 + a 021 crossing, 1.02 -> 0.9692 (23 gains, 5 losses, clean), 1.03/1.05 -> 0.9691/0.9690.
- Numbers: Wreck 8 079 0.9557 -> 0.9595, 019 0.9602 -> 0.9632, Wreck 7 078 0.9451 -> 0.9476, Rumbler 071 0.9450 ->
  0.9473, Truck 017 0.9545 -> 0.9566, 036 0.9468 -> 0.9486, 083 0.9650 -> 0.9663; 39 models rebuilt, fleet
  393 213 triangles, slivers 16 994, crossings 0, plan IoU mean 0.9692, audits 83/83 clean.

### Car models: the taxi roof sign lights on the taxi-light bit; paint gloss and lacquer blur (turn 699)

- `tools/models/blender/build_car.py`: new material `car_roofsign` (`ROOFSIGN`) for the taxi's roof sign (`style ==
  "taxi"` in `add_roof_extras`); `car_051.glb` and `car_056.glb` rebuilt (geometry unchanged).
- `port/3D/models3d_draw.cpp`: `CarSlot` maps `"roofsign"` to the lamp slot, the sign gets its own specular
  (0.50 / 110) and its glow follows the game's own taxi-light bit — `mDamagedAreas` bit 15 (`BottomLeftRoofLight_15`,
  `Car::UpdateTaxiLight`: engine on with no passenger aboard): warm yellow (1.00, 0.84, 0.34) at glow 1.0 when set,
  dimmed to 0.55 of the sprite's lamp colour when clear. It used to be a `car_lamp` mesh and lit with the headlights.
- Lacquer: paint `spec` 0.34 -> 0.40, `shininess` 64 -> 84; `models.frag.glsl` clear-coat base `0.07 + 0.93 * mfres`
  -> `0.10 + 0.90 * mfres` and the sun lobe `pow(..., 20) * 1.10` -> `pow(..., 24) * 1.15`; `PaintBlurSigma()` 0.55 ->
  0.85 source texels (`REG2_3D_CARBLUR` overrides).
- Verified headless on the model test stand (`REG2_3D_TESTCAR=56 REG2_3D_TESTSKIN=50 REG2_3D_TESTLAMPS=0/32768`, and
  car 37 for the lacquer).

### Vulkan: the global illumination's gather (turn 701)

- `port/3D/shader/post.frag.glsl` under `REG2_VK_UNIFORMS`: a GI tap counts by the cosine to the pixel's own surface
  normal, rebuilt from the depth (a flat surface never lights itself; sky dark). The fill is scaled by the part of the
  whole disc that found light (rejected taps are dark), is never brighter than that light and fades in over the first
  cells of depth (`smoothstep(1.4, 2.4, z)`). `REG2_3D_GI=<f>` and `REG2_GI_TAPS` unchanged.

### Vulkan: the skinning matrices as their own dynamic block (turn 717)

- `vulkan3d/model_frame.glsl` binding 15 `ModelBones` (`mat4 mBones[48]`, `VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC`,
  vertex stage): the `ModelFrame` block (binding 13) carries only the 17 rows and the attach matrix now. Every model
  draw binds two dynamic offsets — its own block and its pose's bone block. The capture dedupes the bones
  (`sBoneSerial`/`sBoneState` in models3d_draw.cpp, reused by `CaptureModelDraw`), so a pedestrian's dozen meshes
  share one 3 KB block; `PortVkModels::DrawBoneCount()` is printed by `REG2_3D_MODELSHOTDBG`.

### Car models: the end stations capped to the measured end-section width (turn 718)

- `tools/models/blender/build_car.py`, right after the turn-694 end-taper pull-back: the first and last station of
  the smoothed profile are capped to the width `sections` measures over the outer fifth of the end band's rows —
  `nose.half_start` for the front station, `tail.half_end` for the rear. The stations are band means (6.5 art rows
  each on a 156-row sprite) and the art's tip is often a narrow bumper or stub across its last two rows (Wreck 2's
  tail 15 px against the 28 px station, Wreck 3's 19, the Pacifier's 28 against 46, the Aniston BD4's and the Taxi
  Xpress's 22 against 28).
- Guards: an end whose wheel arch reaches past it keeps its station (`_arch_reach`, as the pull-back above), and the
  **trains and trailers** are skipped — their ends are coupling stubs (the Train Cab 060's 8 px tail horn pulled to
  it crossed its own tail lamp, 40 `car_lamp_rear`/`car_trim` pairs).
- Numbers: 58 models rebuilt, plan IoU mean **0.9692 → 0.9697**, fleet 393 075 triangles, slivers 16 868, crossings
  0, audits 83/83 clean. Gains: Wreck 3 (075) +0.0034, A-Type (042) +0.0026, B-Type (050) and Taxi Xpress (051)
  +0.0023, Taxi (056) +0.0021, Meteor (047) +0.0020, Wellard (001) and Shark (018) +0.0019; losses: Bus (011)
  −0.0023, G4 Bank Van (004) −0.0010, SWAT Van (052) −0.0009.

### Car models: an outline body keeps the raw measured stations (turn 725)

- `tools/models/blender/build_car.py`, the `outline` branch of `straight_side`: the bodies whose sprite *is* the
  outline (a van, a bus, an APC, a lorry, a tow truck, a pickup, a train, a wreck — `outline=half_widths`) now take
  the raw measured stations instead of the 3-point average of them that `smoothed` carries. The average pulls every
  station towards its neighbours and read a median +0.2..+0.5 art px per side wider than the art over the middle of
  the vehicle. The wrecks already kept the raw stations (turn 646) and the trains' coupling-gap sharpen is unchanged.
- The trains and pickups take the raw stations for the interior only (`2..n-3`): their end stations stay the averaged
  ones, since the coupling stub and the pickup's tail fittings are placed off them (raw ends on the Train 059 crossed
  its own lamps: `car_lamp`/`car_trim` 40 + `car_lamp_rear`/`car_trim` 40; on the U-Jerk 069 `car_paint`/`car_trim`
  14 + `car_lamp`/`car_trim` 11).
- Numbers: 24 models rebuilt, plan IoU mean **0.9697 → 0.9706**, fleet 394 029 triangles, slivers 17 004 (+136),
  crossings 0, audits 83/83 clean. G4 Bank Van 004 0.9763 → 0.9837, SWAT Van 052 0.9800 → 0.9857, Ice-Cream Van
  027 0.9822, Tow Truck 058 0.9639, Train 059 0.9777, Train Cab 060 0.9867, Pacifier 003 0.9762, Box Car 006
  +0.0038, Hot Dog vans 023-026 +0.0032..0.0039, TV Van/Van 067/068 +0.0027, Bus 011 and Karma Bus 086
  +0.0023/+0.0024; losses: Medicar 034 −0.0011, Train FB 061 −0.0003.

### Car models: the hypercar's tail keeps the art's width; its exhausts balance the model on the plan (turn 727)

- `tools/models/blender/build_car.py`, `build_threebox`, the `hypercar` branch (the Schmidt, 036): `tail_sink`'s
  width factor is only the tip rounding now — `w = 1 − 0.75·tip²` over the last 4.5 % of the length — instead of
  the cone (`1 − 0.86·kw^2.2` × a 0.35 tip factor), which narrowed the model's last ten rows to 11–17 art px
  against the sprite's 20–22 (the art draws the shell 22 px half wide up to its last two rows, where only two 4 px
  exhaust stubs stick out). The height sink (`1 − 0.52·kh^1.5`) is unchanged, so the side elevation is still the
  teardrop.
- the twin exhausts: their tip is `tail_z + _reach`, the front overriders' own reach (`bumper_params(0)` /
  `bumper_guard_at`: the bar's bulge · the ellipse `out` at the guard's lowest chain point + the guard clearance
  along the ellipse normal + the guard radius). The nose fittings overhang the front end plane by 4.7 px while the
  tail stopped at +L/2, and the plan comparison centres the model on its bounding box, so every row was drawn 2 px
  rearward; the pipes balance the box on the plan's own length.
- Numbers: 036 only, plan IoU **0.9486 → 0.9662**, 8264 triangles (was 8252), slivers 358, crossings 0, fleet
  394 041 triangles, slivers 17 036, plan IoU mean **0.9708**, audits 83/83 clean.

### Car models: the sprite's rounded tip costs the end station one art px (turn 728)

- `tools/models/blender/build_car.py`, after the turn-718 end-section cap: `END_TIP_ROUND = 1.0` (art px) is
  taken off both end stations of the bodies whose stations follow the art's own outline (the flattened
  passenger bodies). The sprite's last row is its anti-aliased, rounded tip and the end station is the median of
  the outer band (~2 rows), which reads about a pixel wider than the row the art paints — the model's square end
  ring then stood proud of the nose and the tail over its last two rows (carcheck's per-station comparison:
  the two end stations were the fleet's only ones reading +2 px on average). Swept: 0.5 → 0.9710, **1.0 →
  0.9711**, 1.5/2.0 → 0.9712 with a `car_lamp`/`car_trim` crossing on the Pickup 040 (and 016 at 2 px). The vans,
  buses, APCs, lorries, tow trucks, pickups, trains and wrecks keep their ends (raw stations since turn 725).
- the generic nose grille slab is capped to the nose's own width: `slab_half = min(width * 0.15, end_half_front
  * 0.55)` — on the Maurice (40) the nose station is 40 % of its half width, so `width * 0.15` alone filled 80 %
  of the nose and the headlamp dome had no room beside it.
- Numbers: 49 models rebuilt, plan IoU mean **0.9708 → 0.9711**, fleet 394 451 triangles, slivers 17 046,
  crossings 0, audits 83/83 clean. Sports bodies gain most (053 0.9798 → 0.9812, 071 0.9497, 012 0.9850, 084
  0.9984); the Dementia pair lose 0.0006-0.0007.

## Turn 741 — menu single pages, the credits fix, the intro fit, HYBRID controls, HUD +10%, CAMERA VIEW and the redrawn pad layout

- **Single-page frontend screens are centred in their 640×480 design page.** `PortFrontend::SinglePage()` names
  Credits, Hi-Scores, Game Over, Level Complete, MPLose and Loading; `PortFrontend::BeforeBackground()` (called from
  `Frontend::Render`) turns off the stretched mapping for them and paints opaque black bars left and right in page
  coordinates. Split pages (Play/Load/options) keep the stretched art. On single pages `PortFrontend::Page()` no
  longer draws its own-pixel logo badge, so `Frontend::DrawCredits`' `Mask3.tga` (its badge and photo strips) lands
  exactly on `Credits.tga` — no ghost badge, no thin strip right of the logo.
- **Flat menu rectangles are opaque.** `gbh_DrawFlatRect` forces alpha 255 when the caller's colour has alpha 0 (all
  callers pass 0x00RRGGBB), so sliders, rules, blackouts and selected rows show on every surface (Android included).
- **The intro movie fills the window.** `GLRenderer::PresentImage` draws the frame into the whole drawable (viewport
  0..drawable), no 4:3 letterbox on wide screens; the nearest sampler is used only when the movie's size divides the
  drawable exactly.
- **HUD 10 % larger.** `PortHudUiScale` (`port/src/game_hooks.cpp`) multiplies the HUD scale by
  `kHudExtraScale = 1.10f` (still capped by the screen width): at 2400×1080 the HUD scale is 2.25 → 2.475.
- **Control mode CONTROLS gains HYBRID.** `port_controls` 0 CLASSIC, 1 TWIN STICK, 2 HYBRID. In HYBRID the port
  follows the last input device (`port_PadMode()`): keyboard and mouse use classic MOUSE AIM (the option is shown ON
  and greyed, the requirement line reads "AUTOMATIC IN HYBRID"), the pad uses twin stick; touch controls are a
  virtual pad, so a phone gets twin stick. `port/src/twin_stick.cpp: TwinStickActive()`.
- **New binding 18 CAMERA VIEW (V on the keyboard, R3 on the pad, no second key).** Shown in KEYBINDINGS and on the
  GAMEPAD LAYOUT labels; `port_UpdatePad` calls `PortFrame3D::RequestViewToggle()` on its press and edge (the NOKEY
  rule leaves the keyboard's V to the frame's own check).
- **GAMEPAD LAYOUT is drawn in code.** `port/src/pad_layout.cpp` no longer uses the embedded PNGs: one procedural
  pad in a 100×64 design box driven by `PadSpec kPads[kPadKinds]` (Xbox, PlayStation, Nintendo — face labels and
  colours/glyphs, shoulder names, stick/d-pad/face/Back/Start positions), shared `kShoulder` boxes and `AnchorAt()`
  deriving the leader lines from the same geometry. Nintendo: left stick high, d-pad low, B/A/X/Y diamond.

## Turn 742 — the weapons as closed solids, and 3D pickups on the street (weapons, car weapons, powerup medals)

- **Every weapon is a closed solid.** `tools/models/blender/build_weapon.py`: `tube()`/`bore()`/`coil()` cap both
  ends by default, split a ring at creases over 35°, `profile_x()` plates are closed slabs. `finish()` runs
  `recalc_face_normals`, triangulates n-gons (`EAR_CLIP`) and updates the normals before export, so
  `modelsheet.analyse` reads open 0 / inverted 0 / degenerate 0 on all eleven `wpn_*.glb`. Triangle budget
  `BUDGET = 900` (was 700): 496, 560, 892, 520, 372, 524, 452, 780, 816, 584, 440 (total 6 436). New material
  `wpn_label` (the molotov's paper band), new helper materials for the car smg pickup `wpn_orange` and
  `wpn_orange_light`.
- **The street pickups are models too.** The same builder exports the gun in the rest frame as
  `assets/models/objects/obj_<200+type>.glb` (`export_pickup()`: +90° about x so the top is +y and the muzzle −z,
  centred in x/z, lowest point on y = 0, pitched 25° and rolled 18°, scaled to the `code_obj1` sprite's size in
  cells `0.40 + (px/64 − 0.42) × 0.70` — 200..210 0.281..0.609 cells). The car smg (weapon_type 18) is `obj_218.glb`,
  the smg recoloured into the car-weapon brass.
- **New `tools/models/blender/build_pickup.py`** — the pickups with no hand shape: objects 215..217
  (`obj_215` dynamite, `obj_216` oil canister, `obj_217` mine) and the thirteen powerup medals 228..240
  (`MEDAL_R` 0.230 = 0.47 cells, 16-gon bevel-risen disc with a raised emblem, materials `pwr_*`: gold, gold_dark,
  orange, orange_dark, orange_light, red, red_light, cyan, cyan_light, green, green_light, purple, lime, navy,
  blue_light, light, dark, steel, glow, glow_cyan) plus `pck_*` (red, dark, steel, light, olive, olive_light, brass,
  wire_red, wire_green). 16 models, 7 732 tris, max 720. Run: `blender -b --factory-startup --python-exit-code 1
  --python tools/models/blender/build_pickup.py [-- out_dir]`.
- **Pickup models in the port.** `port/3D/frame3d.cpp: IsModelledPickup()` = objects 200..210, 215..218 and
  228..240 (the placeholder letters 211..214, 219..227, 241..244 keep their `code_obj1` card), `StaticPropKind::
  kPropPickup`, `StaticPropModel` → `FindObject(objectIdx)`. `AddStaticPropModel`'s pickup branch spins the model
  through the game's own animation phase (`(mFrameIdx + mFrameCounter / mNextFrameMax) / mNumFrames`, 8 frames = one
  turn, matching the sprite frame the top-down view shows) and hovers it 0.025 + 0.03 cells on a per-object-offset
  sine of `SDL_GetTicks`. `REG2_3D_STATICDBG` now prints the pickup count. As with every modelled prop,
  `HideSprite` hides the pickup sprite once a model exists; a missing `.glb` falls back to the sprite card.
- **A non-hand weapon is empty-handed.** `frame3d.cpp` only assigns `weaponModel = type` for
  `type <= weapon_type::dual_pistol`; car weapons 15..18 (and anything else) now give `weaponModel = -1` and
  `weapon = 0.0f` instead of falling through to the pistol model.
- **Pickup materials: spec, glow and self-lit, no grime.** `port/3D/models3d_draw.cpp: PickupMaterials()` (names
  starting `wpn_`/`pwr_`/`pck_`), `PickupSpec()`, `PickupGlow()` (flame warm, coil cold blue-white, `pwr_glow*` in
  its own colour), `PickupSelfLit()` (0.70 glowing parts, 0.32 gold/brass/orange/pwr_light, 0.28 rest). The generic
  loop applies them to pickup meshes and turns `uGrime` off for them; the hand weapon loop uses the same table and
  uploads `uSelfLit`/`uGlow`/`uGlowColour` per mesh (reset afterwards), so the molotov's burning rag and the
  shocker's coil light up in the fist too.
- **Sheets.** `tools/models/weapon_sheet.py`: gamma `c ** 0.55` + vertex normals; new `--pickups` mode renders
  every pickup at one `--cellpx` scale, with a row of the eight `code_obj1` frames over a row of the model at
  eight 45° yaws (`--atlas <REG2_3D_DUMPATLAS folder>` for the sprite rows).

## Turn 745 — the weapon pickups are green like the originals, and a little smaller

- **Green pickup paint.** `tools/models/blender/build_weapon.py`: materials `pck_g_dark` / `pck_g_mid` /
  `pck_g_light` / `pck_g_bright` (four shades of the `code_obj1` icon green) and `pickup_green(names)`, which paints
  every material of a hand weapon in the green matching its own brightness. `export_pickup()` uses it for
  `obj_200..210`; the molotov's rag (`wpn_flame`) and the shocker's coil (`wpn_coil`) keep their glow colour, as the
  sprite's orange flame tip and cyan coil do. `obj_218` (car smg) keeps the orange-brass remap. The hand models
  `wpn_0..10.glb` are unchanged — the gun in the player's hand is not green.
- **Smaller pickups.** `pickup_cells(px) = 0.30 + (px/64 − 0.42) × 0.55` (was `0.40 + … × 0.70`): 0.206..0.464
  cells against 0.281..0.609.
- **Renderer.** `port/3D/models3d_draw.cpp`: `PickupSpec` `pck_g` branch 0.30 / 46 and `PickupSelfLit` 0.44 for
  `pck_g` (the green reads at night too).


## Turn 742 — one red title bar on every menu page; the NEW HUD and HYBRID controls are the defaults

- **HUD STYLE NEW and CONTROLS HYBRID are the defaults.** `PortSettings::ScreenDefault`: `kHudStyle` 1 (the GTA San
  Andreas style box), `kControls` `kControlsHybrid`. `ApplyStyle` writes the style's own pair (ENHANCED: NEW HUD +
  HYBRID controls; CLASSIC: the original HUD + tank controls). `MigrateDefaults()` (called from
  `ApplyRenderOptions`) moves an old ENHANCED profile's TWIN STICK to HYBRID once, remembered by the screen setting
  `port_defaults_742`; after that TWIN STICK can be chosen again and stays.
- **The same red title bar on every page** (`port/src/title_bar.hpp`, `PortTitleBar`): rows 9..44, x 15..640 with a
  rounded left cap (radius 17.5 about (32.5, 26.5)), colour 0xBD0818, the title at (35, 11) in the frontend's title
  font. The frontend (`PortFrontend::Page`, `TitleBarPage` in `frontend_page.cpp`) wipes the header band (rows 0..48)
  black across the frame — the art's own bar lies there on the split pages, whatever the window's width — and draws
  the bar in the page mapping on the port's pages (`RedBar_16`) and the original pages whose art carried a bar
  (`BonusAC/DF/GI`, `ViewHiScore`, `PlayArea1..3`, `EnterPlayerName`, `ResumeLoadSave`, `HiScoresDisplay`). The pause
  menu (`PortPauseMenuGta2::DrawPageHeader(scale, left, top, title)`) draws the black band across the screen's top and
  the same bar in the page box (the pause canvas sits 10 design rows under the screen's box) with the title in
  `PortMenu::DrawPageTitle` (`gFrontendTitleFont`, palette 5, absolute screen coordinates so the MAP page has it too)
  and the GTA2 logo on the bar's right end.

## Turn 763 — the red title bar to the screen's edges, and the mix held while the loading picture is up

- **The bar spans the frame.** `port/src/title_bar.hpp`: `kMargin` 15 design rows scaled by `frameWidth / 640` and
  `LeftAt(y, frameLeft, frameWidth)` (the cap is still a half circle of radius 17.5, now about
  `frameLeft + margin + 17.5`); the bar runs from that cap to the frame's right edge. `PortFrontend::Page`
  (`frontend_page.cpp`) draws the band and the bar in the page mapping across `-pageX .. designW + pageX`
  (`pageX = (screenW - designW) / 2`, `port_FrameScreenSize`) and `PortPauseMenuGta2::DrawPageHeader` in the screen's
  own width (`left * 2 + 640 * scale`, `frameWidth = width / scale`). 4:3 is unchanged (the art's own bar).
- **The mixer is held while the loading screen is up.** `port_HoldAudio(bool hold)` (`port_platform.hpp`,
  `miles.cpp`, `sAudioHeld`): `AudioCallback` mixes nothing and writes silence while held. `PortLoading::Begin` holds
  it, `PortLoading::AfterFlip()` (from `Vid_FlipBuffers`) releases it on the first frame presented after `Finish` —
  the game's own first frame, after the 3D world bake — so the mission's vocal and the radio station the first logic
  step opens no longer sound while the loading picture is still on screen. The release ramps the output in over
  25 ms (`sHoldGain`) and clears `sMixedUntil`, so sounds started during the hold begin at the head of the first
  released buffer. Log lines: `Audio: mix held for the loading screen`, `Audio: mix released with the first game frame`.
- **No click at a sound's first frame.** `Ramp` (`miles.cpp`) ramps in from 0 instead of jumping to the target while
  `current < 0`, so a started sample, stream, weather voice or mixtape track fades in over `kRampFrames` (7.5 ms).

## Turn 770 — the pause menu has no red title bar

`PortPauseMenuGta2::DrawPageHeader` (`port/src/pause_menu_gta2.cpp`) draws only the page's title (in
`PortMenu::DrawPageTitle`, at `PortTitleBar::kTitleX`/`kTitleY`) and the GTA2 logo over the pause backdrop: no black
band, no red bar. The frontend pages keep the bar (`frontend_page.cpp`). MAP and the pause tabs/subpages all go through
`DrawPageHeader`, so the pause menu has none anywhere.

## Turn 775 — the 3D view's aim assist, shots to another height, and right mouse button zoom

- **Aim assist** (`frame3d.cpp`: `AimPed`, `NoteTppPed`, `ResolveAimedPed`, `TppAimYaw`, `TppAimTargetPed`; the angle
  read in `twin_stick.cpp`'s `Aim`/`FreeAimAngle`/`PedControls`, the reticle in `DrawReticle`). Class order 0 an
  aggressor (`mInternalTargetPed`/`mObjectiveTargetPed` = the player, or attacking + `IsPedAThreat`), 1 armed
  (`mSelectedWeapon`/`mpWeapon`/`mCarWeapon`), 2 the rest; the crosshair's ray (pitch included, 0.26 rad) locks the
  nearest body of the best class with a clear line (`AimLineClear` → `CameraBlocked`). On foot only;
  `REG2_3D_NOAIMASSIST=1` off; `REG2_3D_AIMDBG=1` logs locks.
- **Shots to a body at another height** (`twin_stick.cpp: VerticalAssist`, from `Weapon::spawn_bullet`): a bullet fired
  by the player on foot in the 3D view at the locked body standing ≥0.30 cells off his level (within 16) goes to that
  body's own hit handling (`Char::HandlePedObjectHit`) and leaves the pool. The game's bullets only fly on the shooter's
  own z slab.
- **Zoom**: hold the right mouse button (`port_MouseRightDown`, `sZoom`): boom × `1 + 0.75·sZoom`, lens ÷ the same,
  eased 0.10 s in / 0.16 s out; `REG2_3D_NOZOOM=1` off; `state` shows `zoom=`; API `mouse x y rdown|rup`.

## Turn 779 — AIM (the 3D view's aiming mode), the aim assist fixed, lead, the GTA III reticle and the aim camera

- **AIM control** (19): pad LT by default, the right mouse button as its second key (`compat/src/pad.cpp`); LOOK AROUND
  (10) loses its LT default (`AimSharesLook()` keeps LT from pressing it if bound back). `port_AimHeld()` /
  `port_AimPadHeld()`; menu rows AIM in KEYBINDINGS, the pad's LT label `AIM` (on foot). `PortFrame3D::TppAiming()`:
  on foot, in game, AIM held. `REG2_3D_NOAIM=1` turns the aiming mode off.
- **Reticle**: hidden in the 3D view unless aiming (`PortTwinStick::DrawReticle`). New RETICLE setting
  (`port_reticle`, `kReticle`): `GTA III` (default) is `port_DrawGta3Reticle` — a white crosshair with an open centre
  and a dot with a dark silhouette behind it — or `CLASSIC`, the ring with the red lamp. The CONTROLS page lists it under
  CROSSHAIR.
- **Aim assist** (`ResolveAimedPed`): only on the pad (`port_AimPadHeld`) and while aiming; 10 cells range, 0.20 rad
  cone, a swept line test (step 0.05, radius 0.06) so it never locks through a wall. Order: aggressor, armed, ordinary.
- **Lead**: the lock point is the body plus its velocity times the flight time (`AimLeadSpeed`: the bullet's 0.1 cells a
  tick, as the game's own `LeadAim` reads), at most 2.5 cells ahead.
- **Aim camera** (`sAimCam`): boom −22 %, lens −16 %, 0.13 cells over the right shoulder, view follow stiffened to
  18 ms while aiming; eased in 0.04 s / out 0.09 s from the aim mode alone (the right-button zoom was removed;
  `state` reports `aim=`).

- **Stinger cockpit tail** (turn 781, `build_car.py` `tail_station`/`tail_frac` in the `bubble` branch): the
  bubble's rear is a smooth curve from the barrel down to the deck's own height (the last ring buried 6 mm under the
  lid and capped out of sight) instead of a cone ending 26 mm over the boot; the plan holds the sprite's rear glass
  band (`glass.rear_band.half_rear`) and then draws in to the ridge. Rear glass half at row 95 measures 0.74 →
  0.122 of the body half (art 0.127). `bubble_arch` keeps the arch's widest line half way up when a tail station's
  crown has fallen to the belt (it used to squeeze the whole arc into 2 mm and fan the crown into needle triangles).
- **Stinger door into the dome** (turn 781, `cabin_material`): over a doorway the dome's wall between the belt and
  the roof rail (`band >= 0`, `abs(n.x) > 0.50`) is the door's own paint (`car_paint_door_<n>`), so the door runs
  from the sill to the window's top edge and carries its `car_glass_door_<n>` pane; the crown stays paint, the ring
  below the belt stays paint (it is buried in the tub's lid and crossed it otherwise).
- **Fender-lip ends** (turn 781, `arch_lip_ring`, used by `arch_lip_faces` and `arch_lip_width`): the flare's crest
  (the middle ring, 12.8 mm proud) comes down to `ARCH_LIP_OFFSET * 1.25` (5 mm) over `ARCH_LIP_END_TAPER` 0.45 rad
  at each end of the ring, so a lip no longer finishes in an open tab standing off the flank; the inner (3.6 mm) and
  outer (6.4 mm) rings and all three radii are unchanged. Fleet plan IoU unchanged (0.9755), `--intersect` 0,
  `--overlaps` 335, `--doubles` 0.

## Turn 782 — RETICLE as a ring with a dot, a sticky eased aim assist, pad right stick orbit in the 3D view

- `port_DrawGta3Reticle` (`gbh_api.cpp`) draws a white ring (radius 17.5 px of a 48 px texture, 1.1 px half thickness)
  with a 1.8 px centre dot and a dark silhouette behind it; `RETICLE` setting unchanged (`GTA III` default, `CLASSIC`).
- Aim assist (`frame3d.cpp: ResolveAimedPed`): the locked body keeps the lock inside a wider keep cone (0.34 rad vs the
  0.20 rad acquire cone) and reach (13 cells vs 10) with the clear-line test; a strictly better class inside the cone
  still takes it. The lock point eases onto the target (`kAimLockEaseTau` 0.08 s), so the body turn and the reticle
  glide instead of snapping.
- Pad in the 3D view: the right stick looks around the character (the view turns, the body does not), as the mouse; the
  body turns to the view while attacking or aiming and to the walk direction while moving (`twin_stick.cpp: Aim`).

## Turn 784 — the hands: the thumb, four proper fingers, knuckles

**The hand mesh** (`tools/models/blender/build_ped.py`, the `for side, sign in ((".L", 1.0), (".R", -1.0))` loop):
the `THUMB` stations follow the palm's inner face down to the grip's front-top corner (root buried at dy 0.8 mm, 5.8
mm thick tapering to 3.6 mm, its tip 4.5 mm proud of the palm's front face just ahead of the index finger) instead of
crossing the palm's thickness from its outboard face; the thenar pad sits under that root at |x| 0.0590. The four
fingers come from `finger_profile(length_scale, thick_scale)` — the knuckle-to-PIP part keeps its path (the joints
are on the bones) and the distal half is re-spaced along its own curl: `FINGERS` = Index 0.97/0.98, Middle 1.00/1.00,
Ring 0.93/0.95, Little 0.80/0.88. The knuckle ridge is now four domes over the finger roots (`sphere` at |x| 0.0700,
z −0.0017/0.0025/0.0067/0.0109, r 0.0025–0.0028, scale (0.42, 1.15, 1.05)) and `PALM` gains two shrinking rings past
the knuckle line (`dy 21.8/22.8 mm`), so the hand ends rounded instead of on a flat fan.

**The thumb's rig and pose**: `Thumb1` is at (|x| 0.0580, 0.1754, −0.0040) and `Thumb2` at (0.0625, 0.1699, −0.0050)
(`tools/models/peds.py` `_finger_bones`), i.e. on the palm's inner surface. `JointPose` (models3d_draw.cpp) and its
mirror `pedpose.py` open the thumb with `THUMB_OPEN_PROX` 0.35 / `THUMB_OPEN_DIST` 0.25 rad about x and `THUMB_OPPOSE`
0.42 rad about z (was 0.85 / 0.55 / 0.30); the jump and airfall thumb branches use the same 0.35 / 0.25.

**`ped_spec.json`** now reproduces turn 762's `ground_lift: 0.0196` — `tools/models/peds.py --dump-spec` writes it, so
regenerating the spec no longer drops the lift. Ped model 42 741 triangles.

**Bonneted vans and their split screens (turn 787)**: a `kind == "van"` body in `build_onebox` is a 1950s bonneted
delivery van. Its `bonnet` and `rake` come from the sprite's own rows — `bonnet = clamp(windscreen[0] / art_h, 0.11,
0.22)`, `cab_rake = clamp(roof[0] / art_h, bonnet + 0.04, 0.28)` — with `bonnet_top` at the belt line (`cowl_top =
bonnet_top`), so the windscreen is the short rake between the bonnet's deck and the roof band instead of a screen
lying across the whole nose. The fallback screen width for a van is `ws_half_frac` 0.74 with corner shares 0.30 /
0.26 (0.67 of the body's half width; was 0.74), and the eleven vans with a windscreen are split screens
(`vehicle_types.SPLIT_SCREENS` → `glass.windscreen_split`, two panes either side of a painted centre post, the
Medicar keeps its single screen). The nose is `add_van_nose`: a rounded chrome frame (`add_front_ring`, 10 mm proud)
around a dark backing sheet (`rrect_face_fan`) with 4..8 chrome bars clipped to the opening's corners, two round
headlamps at `lamp_px` (chrome bezel `tube` + `lamp_dome(..., sides=14)`) with an indicator under each, and the front
plate on the bumper's face; the pieces stack in depth and never interpenetrate (`--intersect` 0). The `add_lamps`
front dome pair is skipped for such a van (`front_hook`), and its mirrors sit at `cab_rake + 0.015`, 20 % up the
window band. `lamp_dome(centre, width, height, depth, material, face=-1.0, sides=8)` takes the lens polygon count.

## Turn 788 — performance pass from the turn 785 audit

No visual change (A/B screenshots with `REG2_3D_WEATHER=clear`: mean 0.02/255 day and night, 0.08–0.11 % of
pixels > 4 are animated bodies; the pause picture 0.003).

- **World CPU copies only for Vulkan** (`options3d.cpp` `ComputeState`: `sVulkanRetain = vulkanOn`; `world3d.cpp`
  `VulkanDataRetained()` / `ReleaseRetained()`; `frame3d.cpp` `BakeWorld`): the OpenGL renderer no longer holds
  `sBatchVerts` (38 MB) and the tile pixels + relief maps (51 MB) — RSS 513 → 412 MB. Picking VULKAN in the menu
  re-bakes the level (`Reset(true)` + `Build`), going back to OPENGL frees the copies (`sBatchVerts` stays under
  `REG2_3D_PICK`).
- **Compact pick list** (`world3d.cpp` `CompactPickTris`): after the bake the 358 045 `RawTriangle`s (80 B) are
  stored as `PickTriangle` (40 B: int16 world × 64, uv × 256, 1 flag byte) — 28.6 → 14.3 MB; `PickAt`,
  `PickScreen` and `MapTriangleAt` decode one record at a time.
- **Lamp shadow catch-up stagger on the GL path too** (`frame3d.cpp`): the `REG2_3D_VKLAMPPERIOD` stagger
  (default 4, slot-staggered) was gated on the Vulkan capture walk (`ModelCaptureArmed`) and now also skips a
  GL lamp tile whose light stayed put and whose casters alone moved; a tile whose light moved is still drawn at
  once. Night `lamp shadows` 3.6–4.1 → 0.63–0.75 ms, CPU/frame 14.84 → 10.78 ms.
- **Sky after the opaque world** (`pass3d.cpp` `Begin` + `DrawSky`, `frame3d.cpp` after `PortWorld3D::Draw`,
  `vk3d.cpp` the sky draw after the world batch loop, `shader/sky.vert.glsl` z = w, Vulkan sky pipeline depth
  test `LESS_OR_EQUAL` without write): the cloud march (16 steps × 5 octaves) runs only where the depth is still
  the cleared 1.0. Vulkan GPU `sky+world` stage 2.28–2.33 → 1.29–1.33 ms.
- **Pause skips the 3D frame** (`frame3d.cpp` `PresentTpp`): the pause backdrop is opaque (`kBackdropShade
  0xFF303030`), so nothing of the 3D picture under it can be seen; while `PortPauseMenu::IsOpen()` the whole 3D
  frame is skipped. CPU while paused 493 → 93 ms/s. `REG2_3D_NOPAUSESKIP=1` renders under the pause again.
- **Sprite texture hash** (`models3d_draw.cpp` `sSpriteIndex`): `FindSpriteTexture`, `FindSpriteClass`,
  `FindSpriteRim`, `FindSpriteEntry` hash instead of scanning `sSpriteTextures` linearly.
- **Medicar as a 1959 coachbuilt ambulance** (`build_car.py`: `add_van_nose(..., twin_lamp=True)`,
  `bumper_finish`, `add_roof_pad`, the `medicar` branch of `add_roof_extras`, the `style == "medicar"` blocks in
  `build_onebox`; `vehicle_types.py` `STYLE_OVERRIDES[("van", "medicar")]` `"height"` 0.86): quad headlamps on
  chrome bezels, a chrome grille frame and bumpers, the lower coach body, two chrome roof rails on feet, a chrome
  side trim strip below the door handles (broken at the arches), and the roof furniture of the reference sheet —
  red beacons front left/right, a chrome siren horn between them and amber corner lamps at the roof's rear — in
  place of the red/blue lightbar. The tail fins tried in the same turn were removed (too heavy for the body).
  `add_roof_pad` is the reusable piece: a plinth whose underside takes the roof's own crowned height across its
  width and whose top is level, so a lamp or a rail foot on the roof neither dips into the paint nor hangs over it.

## Turn 790 — the rest hold of a carried gun, the aim stance, and the AIM mode on the body

**The pose (`port/3D/models3d_draw.cpp` `JointPose`, `PrepareJointPose`).** A new value `rest` (0..1) says how far a
carried gun sits in the rest hold: for the player with a hand gun it is 1, and `attack` (the aim) moves it to the aim
pose as it rises. In the rest hold the one-handed gun (and the paired pistols, the same branch mirrored): the shoulder
0.26 → 0.12 rad, the elbow 0.62 → 0.32 rad, the roll 0.04 rad further in to the thigh, a breathing drift 0.018 / 0.015
rad, and the free arm swings 80 % of an unarmed arm. Every rest term is multiplied by `(1 − attack)`, so the aim pose
is unchanged; a body with `rest` 0 (the pedestrians, whose AI has only `bAttacking`) keeps the old carry.
**The aim stance**: `stance = gunAim · (1 − 0.55·amp)` puts the left thigh 0.10 rad forward, the right −0.14 back, the
knees +0.11 rad, the hip roll ±0.100 and the thigh roll ±0.050 rad splayed and the pelvis 0.005 lower — the feet go
from 0.052 to 0.118 model units apart and still stand on the road. `tools/models/pedpose.py` mirrors both
(`joint_pose(..., rest=)`, `joint_anim(..., rest=)`, CLI `rest1` / `rest2`).

**Driving it (`port/3D/frame3d.cpp`).** The player's `attack` is 1 while `TppAiming()` (the AIM control, turn 779) for
any hand gun that is not thrown, so the body raises the gun over the crosshair and drops to the rest hold when it is
let go; the pose eases between them (`mAttack`). The flamethrower's stream shake still reads the game's own
`bAttacking`. The player's `rest` is 1 whenever he carries a hand gun. `AddPed` takes `rest` as its new last
parameter (`models3d_draw.hpp`, default 0), stored in `Instance::mRest` and passed to `BuildBones` (and mixed into
`ShadowCasterHash`).

**Switches.** `REG2_3D_FORCEAIM=1` holds the aiming mode for a headless run (reticle, aim camera, aim pose);
`REG2_3D_TESTREST=1` puts the test body's gun in the rest hold (`REG2_3D_TESTWEAPON=<1|2>` picks a one- or
two-handed gun for it, `REG2_3D_TESTATTACK=1` the aim).

## Turn 791 — switching RENDERER to VULKAN in the pause menu (a sprite upload resized the frame target)

`RENDERER` (OPENGL / VULKAN) can be switched in the pause menu without a restart, in both directions. A switch to
VULKAN re-bakes the level so the CPU copies the Vulkan pass draws from are filled (t788), and back to OPENGL frees
them; the world's GL objects are rebuilt from that bake. The 3D model/sprite textures are uploaded by the game's own
walk in both modes: in the Vulkan-only walk the model draws issue no GL calls (`sModelSkipGl`, t727), and the texture
uploads (`EnsureEffectTextures`, `UploadSpriteTextures`, `SpriteTextureCrisp`, `UploadCarSheet`) bind their texture
through `UploadBindTexture`, which always reaches the driver — without that bind they re-specified the texture the
frame had left bound (`GLRenderer::mFboTex`), which resized the frame target to the sprite's size and magnified the
whole picture after the switch (t791). No switch of its own.
- **Medicar: the boat-tail and the long greenhouse** (`build_car.py`: `rear_taper`, `body_top`, `panes_side`,
  `add_roof_extras(..., roof_half_at)`, `_rail_x(z)`): the Medicar's body draws in over its back 38 % (a boat-tail
  on top of the corner tuck — 14.5 % narrower at the tail), the roofline sweeps down over the back 30 %, and the
  flank carries two fixed glass panes behind the cab door (t 0.555..0.725 and 0.760..0.930, a painted post between
  them) beside the door's own window; the chrome roof rails and the rear amber lamps follow the narrowed roof.

## Turn 793 — runtime car livery library (car_livery.hpp / car_livery.cpp)

The car sheet's paint and detail layers now come from a standalone runtime library, `port/3D/car_livery.hpp` +
`port/3D/car_livery.cpp` (built into `gta2gl` by `port/cmake3d.cmake`):
- **`PortCarLivery::Analyze`** scans one sprite: body-paint candidates (colour filter + the class map's glass /
  chrome / trim / lens vetoes), deterministic k-means in chroma + log2-luminance space, merging of same-colour
  shade clusters, up to 4 livery segments with median colours (shade applied), a per-pixel label map (paint segment
  or detail), paint/detail maps, a BFS fill of the nearest segment, and region colours for the sides (rim band), the
  top/plan, the front (last rows) and the rear (first rows). Details = every opaque pixel that is not livery paint.
- **`ColourAt`** samples the filled segment labels bilinearly; **`IsLiveryColour`** tells whether an RGB texel belongs
  to any livery segment; **`PaintWeightAt` / `DetailWeightAt`** are bilinear masks; **`SharpenDetail`** runs a 5-tap
  unsharp mask (reach `scale/2`) masked to detail pixels of the Lanczos-upscaled sprite.
- **`BuildCarSheet`** (`models3d_draw.cpp`) in livery mode: plan texels take their own pixel's segment colour (mixed
  by the bilinear paint weight, local luminance ratio 0.84..1.16), flanks take the row's side segment colour (read
  from the rim band's labels; the global side segment wins when present, else the first livery pixel from the
  silhouette; any livery-coloured rim texel is flattened, details stay sharp), nose/tail bands sample the sharpened
  upscale and flatten livery pixels to the front/rear segment, and the flat roof region falls back to the top
  segment instead of the global paint. `SpriteTex::mLivery` is built once per sprite in `EnsureSpriteEntry`.
- **Switches:** `REG2_3D_CARLIVERY=0` restores the old single-colour car sheet for an A/B; `REG2_3D_CARSHARP=0`
  turns the detail unsharp mask off (`REG2_3D_CARSHARPAMT=<0..2.5>` scales it, default 1.0); `REG2_3D_CARSEGDBG=1`
  logs `[carseg]` segment colours/shares and region picks.
- **Result:** the Medicar (sprite 29) splits into cream `#0 0.635 0.573 0.486` (top/front/rear) and red
  `#1 0.376 0.153 0.075` (sides) — red flank lacquer with crisp windows/stripe/shut lines, cream roof and bonnet;
  other sprites get 1–3 segments.

- **Fire Truck as a 1950s/60s engine** (`build_car.py`: `PLAN_ROOF_STYLES = ("fire",)`, the `fire` branch of
  `add_roof_extras`, `add_fire_cab_roof`, `add_fire_nose`, the `style == "fire"` blocks in `build_cabbox`,
  `bumper_finish`): the deck wears the sprite's own top-down drawing (hose bed, pump panel, turret housing) with a
  CHROME corrugated hose bed on it (base plate + five raised ribs from the art's own ridge lines, PAINT coamings
  in `forced_plan_uv`, chrome cross rails); two orange beacon pods on the cab roof with a chrome siren and a vent
  between them (the old single beacon on the deck is gone); the water cannon sits in the art's round housing on a
  chrome pedestal ring; the flanks carry equipment lockers (belt seam, vertical seams, chrome handles) and a ground
  ladder over the rear arch; the tail gains a chrome step platform with two coupler caps; the nose is a
  chrome-barred grille between two round headlamps over a chrome bumper. `add_fire_nose` and `add_fire_cab_roof`
  are the reusable pieces for an emergency-vehicle front and roof.
- **Fire Truck details: wheels under the bonnet, taller bonnet, smaller split screen** (`build_car.py`
  `z_front_wheel` (fire: −0.12 m), the `style == "fire"` block in `build_cabbox` (windscreen 0.68 of the half
  width, inset 16 % at both ends of the rake), the `fire` skip in `add_measured_details`; `vehicle_types.py`
  `SPLIT_SCREENS[17] = True`, `STYLE_OVERRIDES[("truck", "fire")]["hood_top"] = 0.66`): the front axle stands
  under the bonnet's cowl, the bonnet deck is taller (and the rake shorter), the screen keeps a painted brow under
  the roof edge, and the screen is split into two panes around a centre pillar — the sprite draws that pillar
  (flipped rows 34..41, columns 40..43 of 84) but the scanner's hue-based window reader misses this sprite's pale
  screen, so the split comes from the `SPLIT_SCREENS` override. The fire engine's two "hood ornaments" are skipped:
  they are the sprite's bright front bumper band, and the truck builds its own bumper and grille.
- **Romero: the cabin tail runs down onto the boot** (`build_car.py` `build_threebox`, the `tapered` path of the
  `rear_wedge` greenhouse branch): the roof line comes down to the deck's own height (the old wedge stopped at the
  belt, 3.5 cm over the boot lid), the tail runs past the rear window's V apex with its last ring buried under the
  lid, and the plan narrows to the sprite's V glass plus a C pillar each side (`rw_taper_frac + 0.10` of the body's
  half width, ramped from the roof's width) — the same tail construction the Stinger's cockpit got in turn 781.
  The other six V-rear cars keep their stations.

## Turn 797 — memory in the Vulkan 3D mode: the GL shadow maps and the CPU world copies are not kept

In a Vulkan-only 3D frame (`VulkanOnly()`, RENDERER = VULKAN) nothing samples the GL side's resources, so they are
not held: the shadow passes still run as the capture walk (the backend draws its own maps), but `CreateShadowTarget`
/ `CreateNearShadowTarget` / `CreateLampTarget` allocate no GL depth target — and free the one a GL frame left
(`SetGlShadowTargetsNeeded(!vkOnly)` from `PresentTpp`; the 2D view sets it true in `TopDownLighting`, since there the
GL map is what the view samples and gets the Vulkan-drawn depth uploaded). That is ~512 MB of VRAM (576 MB at night
with the 4096² lamp atlas). The CPU copies the Vulkan world pass uploads (batch vertices, tile pixels, relief maps)
are dropped by `PortWorld3D::MarkVulkanUploaded()` right after the upload (`malloc_trim`); the batch and tile metadata
stays, so culling and the draw lists keep working, and if the Vulkan cache is dropped the level is baked again by
`BakeWorld` (`VulkanWorldReady()` / `InvalidateVulkanUpload()`). Switching RENDERER in the pause menu re-bakes as
before (the copies are refilled) — both directions verified. `REG2_3D_MEM=1` prints the memory line.

## Turn 798 — the Romero's cabin tail is a rounded cone (a section that arches off, one smooth plan, a rounded tip)

The tapered tail of the Romero's greenhouse (turn 797) was lofted through the cabin's own `greenhouse_section`:
a flat lid over ±0.90 of the half width with a rail radius of 18 % of the section height, and a plan taken from
the sprite's V taper plus a C pillar, which bent at both ends of the band and finished in a flat 23 mm needle.
`greenhouse_section` now takes `round_frac` (0..1): the rail radius grows to 0.80 of the section's height, the arc
(`rail_w`) reaches the whole remaining half width so the wall stands vertical, and the level samples move from the
wall onto the arc; the point count is the same at every value, so the loft still matches ring to ring. Over the
tapered tail `build_threebox` feeds it `cone_t(z)` (0 at the roof's back edge → 1 at the buried tip), fades the
crown with it and closes the lid from the roof's 0.90 slab to a 0.16 ridge. The tail's plan is one curve,
`hypot(full0 * (1 - t)**1.30, tip)` (the roof's own plan at its last station, a rounded `max(0.008, 0.02·width)`
tip), sampled at 15 stations with a cosine spacing; the rear screen over it is laid `wide=True`, so its edge is the
section's widest line rather than the now-ridge lid edge (the split panes and the C pillars are as before). The
other seven V-rear cars keep their geometry byte for byte.

### Turn 799 — the livery scanner in detail (highlight patches, the even flank, the taxi roof)

- The body-paint clustering runs in **HSV**: `LiveryDistance` (hue weighted by saturation, `log2(sat)/0.62`,
  `log2(val)/2.6`) groups the palette's shade steps of one paint; `ChromaVecDistance` (< 0.25, value ratio ≤ 3,
  hue within 0.9 rad, both saturations ≥ 0.15) merges a highlight step whose hue drifts as it desaturates.
- **The artist's gloss/reflection patches are ignored when the lacquer is made**: `IsHighlightOf` tests a pixel
  against the line from the segment's colour to white (t in [0.08, 0.75], residual < 0.10); a fold pass swallows a
  small gloss step (value ≥ 0.90×, saturation ≤ 0.75×) or shadow step (value ≤ 0.85×, saturation ≤ 0.85×) of a
  bigger cluster of the same hue; a non-dominant segment under 12 % of the candidates is dropped.
- The segment colour is a **trimmed saturation-weighted peak**: members p25..p85 by luminance, a 20-bin luminance
  histogram weighted by sat² + 0.01, the peak bin, then the saturation-weighted median RGB of that bin.
- **The flank is one even lacquer per side** — the library's side segment (`e.mLivery.mSide`). The rim band is a
  6 px foreshortened strip (its outer columns the shaded body edge, its inner ones reaching onto the roof shoulder)
  and is no longer read in livery mode; the plan and the end panels keep the sharpened sprite details.
- **The taxis' roof reads the plan art** (`PLAN_ROOF_STYLES = ("fire", "taxi")` in `build_car.py`, `car_051.glb`
  and `car_056.glb` rebuilt): the sprite's checker stripe survives on the roof instead of one flat yellow.
- `REG2_3D_TESTSKINREMAP=<n>` set to **0** also goes through `GetRemappedTexture` (the live car's recoloured
  sprite); unset keeps the base-palette page.

## Turn 800 — the beard line curved, and pedestrians glancing at the player

**The beard line** (`tools/models/blender/build_ped.py` `cheek_rows`, used by `ped_beard_3` and the stubble's cheek
patches): the front edge of the cheek patch is laid out in x with `smile(t)` — `t` being the height from
`BEARD_LINE_Y` to `BEARD_TOP_Y` — so it leaves the mouth corner almost straight up, sweeps across the cheek and turns
into the sideburn, instead of a straight diagonal from the mouth corner to the temple. Rows stay on the face's own
section heights (angles solved by `beard_angle`), so the shell keeps its 0.5 mm / 1.5 mm offset from the skin.
(The beards themselves — per face shape since turn 796, `ped_beard_1..4_f0..7` — were verified solid: no skin through
the stubble or the beard on any of the eight faces.)

**The glance** — a pedestrian turns his head towards the player: `port/3D/frame3d.cpp` (`HideSprite`, the ped loop)
takes every ped that is not the player, not down, not punching and not jumping, with the player within 4 cells and
within ±1.05 rad of the body's facing, and feeds the world yaw to the player (`atan2(dx, dy) − facing`, scaled 1 → 0.45
over the range) through `AddPed`'s new last parameter `look` (`models3d_draw.hpp`, `Instance::mLook`, clamp ±1.2 rad,
in `ShadowCasterHash`). `PrepareJointPose` negates it for the joints (`JointPoseValues::lookYaw = −look`), and
`JointPose` shares it out: `Neck2` 0.20, `Neck` 0.30, `Head` 0.50, so the head turns up to ~±60° with the neck
following and the collar staying put. The caller eases it at 6.5/s (`PedAnimState::mLook`), and the player's own body
never looks at itself. `tools/models/pedpose.py` mirrors it (`joint_pose(..., rest=, look=)`, `joint_anim(..., look=)`).
`REG2_3D_TESTLOOK=<rad>` turns the test body's head (the pose can be checked outside the street).

## Turn 801 — the Romero's tail is an oval in plan (no corner at the roof's back edge)

The turn 798 cone tapered from `roof_back` only, so its plan was a wedge: a corner where the roof's full width ended
and almost straight sides down to the tip. The plan is now a superellipse from the middle of the roof,
`cone_half(z) = hypot(cone_half0 * (1 - t²)^0.85, cone_tip)` over `cone_z0 = lerp(roof_front, roof_back, 0.5)` to the
buried tip, and the roof's own stations behind `cone_z0` use it too — the roof's rear half narrows with the tail, so
the outline curves all the way (0.176 at the roof's middle, 0.141 at `roof_back`, 0.090 at the rear band's end, 0.010
at the tip). The 0.85 power keeps the sprite's C pillars, which a plain quarter ellipse swallowed (0.119 there).
`greenhouse_section`'s `round_frac` now lets the rail arc take up to 0.92 of the section's height with
`rail_w = lerp(radius, half_base - top_w, round_frac)`, so the tail's side is an arc from the deck to the lid with no
vertical band under it. The other seven V-rear cars are byte-identical.

## Turn 801 — a sprite with no livery cluster (`port/3D/car_livery.cpp`)

`PortCarLivery::Analyze` returns early with `mCount = 0` (no livery segments — the caller keeps its old single-colour
paint path) when the paint candidates are too few or split so that no k-means cluster passes the filters (≥ 24 pixels,
≥ 5 % share, luminance ≥ 0.10). Before the guard it went on into the percentile step that indexes `members[kept]`
and crashed with a null dereference; the analysis runs for every sprite in `EnsureSpriteEntry` (`BuildLiveryAnalysis`),
so it hit the first time such a sprite came on screen — the top-down view's crisp sprite card (`SpriteTextureCrisp`),
a vehicle's own sprite. This is the crash reported after switching TPP → top-down in a vehicle on the Vulkan renderer
(the bug is renderer-independent). No switch.

## Turn 802 — the Romero's tail mesh refined, the dome starts at the roof's middle

The tapered cabin's rings are lofted at `CONE_ARC = 16` arc steps (39-point rings instead of 23), the roof carries
nine stations and the tail twenty-five (cosine spaced), and `cone_t(z)` — the fraction of the cone that drives the
plan, the lid's closing, the section's rounding and the crown fade — now runs from the middle of the roof
(`lerp(roof_front, roof_back, 0.5)`) to the buried tip and is eased (`t²(3−2t)`), so the roof's own surface turns
into the dome without a curvature step (`cabin_top_scale_at` applies the cone blend at every z, the roof's rear
half included). The rear screen over the cone is laid with `col_step = 0.1` (10 columns per pane) and
`min_half = 0.0025` (the V's tip keeps a 5 mm width instead of collapsing, which had doubled two glass triangles).
The other 82 models rebuild byte for byte.

## Turn 803 — the weapon at rest and how each weapon walks, runs and aims

**Two-handed rest hold** (`port/3D/models3d_draw.cpp` `kTwoHandRest`, `JointPose`): with `rest` 1 (the player, no AIM
held) the two-handed guns — SMG, silenced SMG, shotgun, rocket launcher, flamethrower — are lowered to the right thigh
(the one-handed rest hold's angles: roll 0.14, lean 0.12, elbow 0.32) with the left arm hanging free; they raise
through the solved carry into the aim as `attack` comes on (`twoHand(arm, k) = carry + (aim − carry)·attack +
(rest − carry)·restHold`, `restHold = rest·(1 − attack)`). A pedestrian (`rest` 0) keeps the carry pose.

**Per-weapon motion** (`kWeaponMotion[11][3]`, indexed by `Instance::mWeaponModel` 0..10 and handed to the pose as
`restSwing`, `runFold`, `aimSway`):
- `restSwing` — how much the weapon arm swings with the step in the rest hold, as a share of a free arm's swing:
  0.45 pistol/shocker, 0.42 dual pistols, 0.34 SMG, 0.30 silenced SMG, 0.24 shotgun, 0.22 flamethrower, 0.16 rocket
  launcher, 0.55 baton/molotov/grenade.
- `runFold` — the elbow lift as the walk turns into a run at rest (0.20 molotov/grenade … 0.36 SMG); the wrist takes the
  same angle back, so the carried gun points at the road rather than at the horizon.
- `aimSway` — the give of the aimed gun with the step (0.016 launcher … 0.030 pistol).
`tools/models/pedpose.py` mirrors all of it (`TWO_HAND_REST`, `WEAPON_MOTION`, `weapon_type=`), and its two-hand
tables are synced with the renderer's (they were the pre-turn-753 solve).

### Turn 805 — the livery scan keeps the art's structure; the fleet dump and report tool

- The per-pixel labelling now ends with a **ridge pass** (`car_livery.cpp`, `Analyze`): a livery-paint pixel that
  differs from the symmetric pair of its neighbours along one of four axes while that pair agrees with itself, and
  whose run is at least 5 pixels long, is promoted to **detail** (kept as sharpened art) instead of lacquer — the
  Van's roof ribs, the Tanker's hatch rings and box seam, the Container's corrugation, the Pacifier's turret ring.
  Runs of 1–2 px (the palette's dither) stay lacquer, so panels stay even; the promotion runs before the fill-label
  BFS, so the lacquer under a seam is still the panel's own segment.
- `REG2_3D_CARLIVDUMP=<folder>` (models3d_draw.cpp, `BuildLiveryAnalysis`): writes one `liv_NNN_WxH.bin` per scanned
  car sprite — "LIV1", w, h, segment count; per segment colour / raw / share; 5 region ids; 15 region floats; the
  class map (w·h uint32); label, paint, detail and fill maps (w·h uint8 each); the source pixels (uint32 0xAABBGGRR).
- `tools/audit/car_livery_fleet.py <dump-folder> [--sheet fleet.png]`: prints the table of every dump (segments with
  lacquer colours and shares, region picks, lacquer vs detail share) and draws the contact sheet of the sprite
  beside the lacquered plan the car sheet builds from it. A sweep over the sprite indices is one game start per index
  with `REG2_3D_TESTSKIN=<index>`.

## Turn 806 — the Cop Car's nose and lightbar from the official render; the limousines' flanks straight

**Cop Car (12, `style == "police"`)**: the two trunk ornaments the part map read on the boot (bright reflections on
the sprite's boot corners) are no longer built (`add_measured_details` skips `panel == "trunk"` for the police
car). Its nose is `add_fire_nose` again — now with `lamp_frac`/`lamp_cap`/`vertical_bars` parameters: a chrome ring
grille with upright slats between two big round headlamps in chrome sockets, standing from the bumper's top to the
bonnet's lip, instead of the flat trim panel and the two oval domes; the bonnet carries the art's two chrome ribs
(columns 16..26 and 38..46, rows 15..41, laid with `add_deck_plate` on the lid's mesh height). `add_roof_pod` is a
module-level helper now (the fire engine's cab pods use it too): the lightbar is two rows of rounded lens pods (blue
left, red right — the sprite's own sides) around a dark siren block on a TRIM pad. `add_roof_pad` takes `z_rows`
(the roof's own station z values, `BODY.roof_zs`): a long pad sampled at its two ends alone spans the roof's arc as
one chord and the paint comes through its underside. Both bumpers are CHROME (`bumper_finish`), which also gives the
front bar its two upright chrome overriders.

**Limousines (28, 32, 33)**: `straight_side` no longer caps its lift for `kind == "limo"`, so the measured cabin
span takes the fenders' full width — the Sports Limousine's 4-art-px waist per side over the middle third of the
sprite is gone and the flanks are straight and parallel. (Plan IoU on that car 0.966 → 0.940, the sprite's outline
being the narrower one.)

## Turn 808 — the weapon models against their HUD icons (rebuilt `wpn_0..10.glb` and pickups, no new switch)

`tools/models/blender/build_weapon.py` (the builder only — the renderer, the DIM table and the pickup paint are
untouched): wpn_0 `FRAME0`/`GRIP0`/sights and the magazine plate; wpn_1 barrel nut Ø 26 mm + rear sight; wpn_2 tube
Ø 31 mm (`DIM2["width"]` 0.0310, `muzzle` −0.1195), shorter Venturi, slimmer rims; wpn_3 fat emitter, `BODY3`
profile, longer `GRIP3`, rear sight block; wpn_6 receiver top −0.0300 with the `HUMP6` profile, re-centred and
lengthened magazine tube with a brass cap; wpn_7 handle / ribs / guard-disc diameters, the coil from the collar to
the front, shorter tip; wpn_8 top rail over the shroud, split receiver, wider `FOREGRIP8` cone; wpn_9 knurled collar
+ longer can, shortened receiver, long `GRIP9`, `weapon_frame(z_bottom 0.0132, y_back −0.0194)`. `PED_LIFT` 0.0196
(export only) unchanged. Rebuilt files: `assets/models/weapons/wpn_{0,1,2,3,6,7,8,9}.glb` and the pickups
`assets/models/objects/obj_{200,201,202,203,206,207,208,209,218}.glb`. Side-silhouette IoU against the HUD icons
`user_085..095` (builder mm/px, SCALE 0.72, 16 px pad): 0.829/0.803/0.861/0.780/0.641/0.680/0.818/0.853/0.872/0.720 →
0.923/0.837/0.884/0.863/0.641/0.680/0.857/0.937/0.889/0.908. Sheet: `/mnt/Storage/Games/GTA 2/tmp/weapon_icon_fit.png`.

### Turn 809 — crisp details: the blur mask, thick band ridges, the lacquer/detail edge

- In livery mode the sheet's paint blur is masked by the **livery scan's paint map** (`mLivery.mPaint`), not the old
  class map: seams, ribs and rings (which the class map calls paint, being shades of the paint) are no longer
  blurred before `SharpenDetail`.
- The ridge pass in `car_livery.cpp` is two-stage: reach 1 (pair agreement 0.7, threshold `max(0.05, 0.12·mean)`)
  then reach 2 (pair agreement 0.35, threshold `max(0.05, 0.16·mean)`) for bands 2–3 px wide (hatch rings, thick
  seams).
- The plan lacquer's paint weight blend is `SheetSmooth(0.45, 0.55)` with the livery library (the lacquer stops at
  the detail's texel edge) — the old path keeps 0.35..0.65. The fleet tool's preview matches.

## Turn 810 — 3D SHOTS, the tracer, the 3D view's aiming settings, MODE

- **3D SHOTS** (`port/src/shot3d.cpp/.hpp`, `Weapon::spawn_bullet` → `PortShot3D::Register`, `PortShot3D::AfterStep` in
  `PortRunGameFrame`, `PortFrame3D::TppAimSlope`): the player's own shots on foot in the behind-the-back view climb or
  drop in z. The target is the locked body's **feet** (the collision's z slab is `gDummyZ` 0.25 at the feet) or the
  point under the crosshair — the camera's ray marched with `CameraBlocked` to the geometry it meets, to the player's
  own floor plane when it looks down and meets nothing (a level shot), else its far point — as a slope per cell, capped
  at `kAimShotsMaxSlope` 1.2. Each step `z = z0 + dz·age` through `Sprite::set_z_lazy`; the game's own collision
  (body/car z slab, wall region, ground) does the rest; the bullet's horizontal flight is untouched, and a shot at the
  player's own level keeps `dz` 0 (bit for bit the original's). 32 records, dropped with the bullet, `ResetLevel`
  clears. With 3D SHOTS off the aim assist's instant hit (`twin_stick.cpp: VerticalAssist`) still lands the shot on an
  off-level locked body. `REG2_3D_SHOTDBG=1` logs each shot's climb, `REG2_3D_SHOTDBG2=1` its z at age 5 and 15.
- **Tracer** (`frame3d.cpp: EmitTracer`, from `HideSprite`'s shot branch): an additive streak (effect texture slot 8,
  warm tint) plus a spark core (slot 2) along the flight, its screen angle and foreshortened length from the flight
  direction against the camera's right/up axes, at the bullet's z + 0.30. GUN EFFECTS off leaves the game's own card
  alone. `REG2_3D_NOTRACER=1` off, `REG2_3D_TRACERLEN=<cells>`, `REG2_3D_TRACERDBG=1`.
- **Settings** (`settings.hpp/.cpp`, registry key in brackets): **AIM ASSIST** (`port_aim_assist`, OFF/ON, ON) — the
  pad's lock in `ResolveAimedPed`; `REG2_3D_NOAIMASSIST` still forces it off. **AIM ASSIST RANGE**
  (`port_aim_range`, CLOSE/NORMAL/FAR, NORMAL) — the lock/keep cone and reach × 0.7 / 1.0 / 1.4. **AIM LEAD**
  (`port_aim_lead`, OFF/ON, MODERN only — OFF in CLASSIC and RE-G2, turn 838: the original game has no lead) — the lead
  of the lock point. **AIM VIEW** (`port_aim_view`, OFF/ON, ON) — the shoulder
  aim camera (`PollAimCam`). **3D SHOTS** (`port_shot_3d`, OFF/ON, ON). **BULLET MAGNET** (`port_bullet_magnet`, OFF/ON,
  ON; turn 837, after AIM LEAD) — a shot at the locked body turns onto it in flight and lives long enough to reach it.
  Requirements: the first, AIM VIEW and 3D SHOTS need 3D VIEW; RANGE, LEAD and BULLET MAGNET need AIM ASSIST.
- **MODE** (GAME page, top row; `kPreset`, key `gl_preset`, turn 830): CLASSIC / RE-G2 / MODERN / CUSTOM (computed),
  one table `kModeValues[]` with three columns a row (`PresetValue::mValue[3]` = CLASSIC, RE-G2, MODERN): TRUE COLOUR,
  BLOOM, MODERN LIGHTING, TEXTURE FILTER, ANTI-ALIASING, SHADOWS, CAR HEADLIGHTS, LIGHT EFFECTS, AMBIENT OCCLUSION, FIRE
  EFFECTS, GUN EFFECTS, BLOOD (ORIGINAL/FULL/FULL), MOTION BLUR, LIGHTING (DUSK/CYCLE/CYCLE), CLOCK, WEATHER (0/0/1),
  3D VIEW, CHASE CAMERA, DISTANCE AT SPEED, LOOK AHEAD, HUD STYLE, FONTS, MINIMAP (0/0/1), SPEEDOMETER, DAMAGE FLASH,
  CROSSHAIR, RETICLE, AIM CAMERA, STRAFE ANIMATION, AIM ASSIST, AIM ASSIST RANGE (0/1/2), AIM LEAD (0/0/1), AIM VIEW, 3D SHOTS,
  CONTROLS (CLASSIC/HYBRID/HYBRID), SPRINT, JUMP ASSIST (0/0/1), PUNCH (0/0/1), WEAPON WHEEL, WHEEL SLOW, SAVE ANYWHERE,
  AUTOSAVE, RETRY, FRENZY RESPAWN, KEEP BODIES (0/0/1), BIG POOLS (0/0/100), LONGER BLOOD (0/0/1), FOOTPRINTS (0/3/3),
  SCORCH MARKS, DEBRIS (0/1/2), BLAST CLOUD (0/2/4 RANDOM), RADIO DIAL. **RE-G2 is the port's own set** — what a fresh
  profile and the welcome page get — and **MODERN everything at its most** (BLOOM `kMaxBloom` 5, AA 8, SHARP BILINEAR,
  FAR, weather, minimap, punch, jump assist, gore at 100 %, RANDOM); **CLASSIC** is the original game (every switch 0,
  BLOOD ORIGINAL, DUSK, CLASSIC controls and HUD, ORIGINAL fonts, the classic reticle). `SetMode()` writes the whole column
  and re-reads the lighting; `Change(kPreset)` cycles the three (from CUSTOM left is CLASSIC, right MODERN);
  `ScreenDefault` takes the rows from the last mode (`PresetDefault`) — the guessed one (`LastPreset`) when `gl_preset` is
  absent: MODERN where the settings are MODERN's, RE-G2 where they are the port's own, CLASSIC otherwise (`blood`,
  `lighting` and since turn 838 `aim lead` — an old RE-G2 default — are left out of the guess), and the guessed mode is then
  written whole. The GRAPHICS page has no PRESET; the first-run style page writes the same table, its right half RE-G2
  (`PortSettings::kReG2Style`). Values: r2_567 / r2_568 / r2_573 (helps), r2_572 "RE-G2".
- **Pages**: CONTROLS — CONTROLS / AIMING / PAD groups, CHASE CAMERA only on CAMERA now; CAMERA — 3D VIEW then 2D
  CAMERA; DISPLAY — SCREEN / HUD / MINIMAP; `kMaxItems` 32.
- **Garbage Truck (21)** (`build_cabbox`, `if garbage_hopper:`; turn 811): the refuse body is the sprite's own drawing —
  the trough is 38 % of the length (`hopper_len = length * 0.38`), its walls' inner faces stand at `rail_in =
  width * 0.270` so the deck over them wears the art's bright rim rail and paint, its floor is bare TRIM with a PAINT
  `add_deck_plate` inset 2 mm that wears the art's ribbed interior, and the lid carries three PAINT lobes
  (`add_roof_lobe`, the sprite's rows 67..91). The part map's boot ornaments are skipped for this style (they lie
  inside the bin).

### Turn 812 — gloss folding and the roof colour

- `car_livery.cpp`, `Analyze` (before the ridge pass): a **gloss pass** folds the artist's reflected light into the
  lacquer — detail pixels that are the paint lightened (saturated ≥ 0.15, value > 1.08× the segment's raw value,
  hue within 0.62 rad, saturation 0.75..1.25× of the segment) form 8-connected patches; a patch of ≥ 24 px with a
  soft rim (≥ half of the opaque ring pixels above `base + 0.45·(blob − base)`) becomes the segment's paint. Bright
  lines and objects of their own colour (the Hot Dog Van's mustard, the Ice-Cream Van's cone) fail those tests.
- `models3d_draw.cpp`, `BuildCarSheet`: in livery mode the roof's flat colour is always `mLivery.mTop` (the old
  centre-of-roof-band sample `mRoofColour` was the sheen).

### Turn 813 — the gloss window reaches the bright end

- The gloss pass's saturation window is **0.62..1.30×** the segment's (was 0.75..1.25×) and the soft-rim threshold
  **0.36** (was 0.50): a bright paint's sheen washes out towards white (the Taxi's yellow turning pale) and still
  folds into the lacquer. The saturation floor 0.15 keeps neutral colours — chrome, white stripes, roundels, panels —
  out, so the metal ornaments stay details.
- **Hood wings** (`build_car.py: wing_top_section`, turn 824 — replaces the turn 816 `add_bonnet_fenders` beams): the
  Medicar (34, `build_onebox`, `style == "medicar"`) and the Cop Car (12, `build_threebox`, `style == "police"`)
  sculpt the front wings into the body's own section over the bonnet rows instead of standing a part on the lid:
  `wing_top_section` re-spaces the section's upper run into a wing profile (steep outer wall, crest `wing_crest`
  above the bonnet's lid edge, crease at `wing_x` — 0.60 / 0.58 of the half width, the sprite's own bonnet columns —
  and the bonnet's lid back to the centre), blended in by `wing_k(z)` which fades the wing into the lid at the nose
  and the cowl. The rings keep the base's point count and order, the loft gets extra stations along the bonnet
  (clear of the arch's band), and PAINT under the plan uv paints each wing with the sprite's flank colour. The body's
  plan, wheel arches and flank are untouched (`fit_sprite_bounds` factors unchanged).

### Turn 817 — the ped model welded, the uv per vertex, and the jacket's neckline

- `build_ped.py` **`vert()` welds**: a `_vert_cache` keyed on the point (6 decimals) plus the sorted (bone, weight
  5 decimals) list, so a point that two pieces share is one vertex (`vert_weights` is a dict keyed by the BMVert
  now, `weights_of = [vert_weights[v] for v in bm.verts]`). `face()` falls back to copies of the vertices when
  `bm.faces.new` raises `ValueError` — the moustache is built three times on the same points (beard 1, 2 and 3, each
  in its own material) and the weld would have collapsed them into one face. Ped vertices 43 059 → 31 216, open
  boundary edges 32 243 → 9 327, file 2.64 → 2.00 MB.
- **The uv is per vertex** (the uv pass): the renderer only reads the uv as the coordinate into the tiling detail
  tiles (`UV_DENSITY = 16`, `ped_{skin,cloth,hair,leather}.rgba`), so `_uv_of[v]` is computed from the vertex normal
  alone (hair: `u` across the surface, `v` = z — the tile's strands run down the crown and the fringe; everything
  else the old dominant-axis projections) and every loop of a face takes its vertex's uv. That is what lets the
  exporter keep one vertex per (material, position, normal) instead of splitting it again per uv seam.
  `seam_normals()` sums the BMVert normals once per vertex and writes `out[v.index]`.
- **`jacket_shell(rows, sides=18, neck_rows=())`**: `neck_rows` are plain `(y, half width, half depth)` rings that
  carry the shoulder top (`0.0314 girth`, `torso[1] + 0.0745`) in to `0.0250 girth` at `torso[1] + 0.0782` — just
  outside the shirt's crew neck (`ped_collar_crew`, `0.0244 girth`) — and take no front rim. The shell's quads are
  oriented by their own slope (`radial · d.y − up · (d · radial)`) so a strip that climbs inward faces up. The blue
  ring of shirt shoulder round the throat seen from above is gone (blue pixels in the neck crop −36 / −50 / −55 % at
  −40 / −55 / −70°); what shows is the T-shirt's own crew band.
- **Cargo pocket flap and the zip** (the two z-fights the audit found): the flap box sits at `_pk_y + 0.0185`,
  0.0150 high — top 2 mm above the pocket's top cap (both were at `_pk_y + 0.024`, 84 coplanar pairs), bottom buried
  in the pocket; the zip's third station is `waist + 0.001` instead of `torso[1] − 0.010`, which on build 1 fell
  below the station before it and made the loft run back through itself (5 pairs). Coplanar-overlap sweep across the
  13 outfit looks: 89 pairs / 363 mm² → 0.

## Turn 819 — the port's languages: the new options' texts, HYBRID and CLOSE, the built diacritic letters

- **The texts** (`port/resources/translations/<code>_ui.txt`, `port/src/settings.cpp` `kTranslations`): `r2_545`..
  `r2_569` (AIM ASSIST, AIM ASSIST RANGE, AIM LEAD, AIM VIEW, 3D SHOTS, RETICLE, AIMING, PAD, 2D CAMERA, MODE, MODERN,
  FAR, the aim help lines, the MODE helps) now exist in all seven port languages; `r2_570` HYBRID and `r2_571` CLOSE
  added to `kTranslations` (the CONTROLS value HYBRID and the AIM ASSIST RANGE value CLOSE had no translation in any
  language). `python3 port/tools/ui_translations.py check` = 0 problems, 490 keys a file.
- **The diacritics** (`PortGlyphs::FromUnicode`, `port/src/glyph_compose.cpp` `kTable`/`kLetters`,
  `port/src/glyphs.cpp` `BuildEngineFace`): a letter the game's western map (160..255, 49 letters) lacks gets the
  glyph code U+E000 + its code point and is built from the font's own art — Latin: Ą Ć Ę Ł Ń Ś Ź Ż (both cases),
  Ã Õ; Cyrillic: А..Я, Ё, Є, І, Ї, Ґ and lower case; Turkish: İ ı Ğ ğ Ş ş. Built letters go into the engine-written
  face, so FONTS = NEW draws them from the same outline as the rest. **Every character** of the seven `_ui.txt` files
  and the game-text `*_txt` files is built or native (checked); the six languages' pause menus verified by screenshot.
- **Noted**: the shipped `assets/fonts/*.ttf` carry only the game's own slots, so the first diacritic of a font
  makes the engine write that font's face again (the log shows `[font] <key>: written by the engine`); the letters
  are right, the rewrite is the cost.

### Turn 820 — the belt sits on the waistband's knots

- `build_ped.py` belt (`BELT`, `belt_ring(y)` = `(hip_ellipse(y) + 0.0022) · girth`): rings at
  `pelvis[1] + 0.006, + 0.008, + 0.020, + 0.022, + 0.0236` instead of `+ 0.006, + 0.019`. The waistband stands
  2.4 mm proud of the shirt up to `+ 0.022` and rolls in at `+ 0.024`, so the old belt stopped 3 mm below its top
  edge and a band of trouser fabric showed above the belt — a hairline in the idle and a clear band in a run, from
  behind (the jacket's hem cannot cover it: the full-slack shell clears the waistband only above `+ 0.0205`).
  One ring per waistband knot keeps the belt 2.3 mm outside the trousers between knots (a single cone from
  `+ 0.006` to the top let the waistband come through in blue wedges); the top ring at `+ 0.0236` is where the
  waistband is already behind the shirt, so the belt's edge lies on the shirt. Belt 13 → 17.6 mm tall; trouser
  pixels above the belt in the back view 96 / 117 (jacket idle / run) and 167 / 214 (tee) → 0; +42 faces,
  27 282 per build.

### Turn 821 — the vest's back webbing curves with the vest

- `build_ped.py` `vest_band(wy, half_w, half_h, out, inn, stations=9)`: replaces the three straight `box()` webbing
  bands on the tactical vest's back. A band is swept along the vest's own ellipse
  (`hx, hz = (torso_section(wy) + VEST_SLACK)·girth`, `half_ang = asin(half_w / hx)`), nine stations, each a
  4-vertex section at `wy ± half_h` and `out` (2.4 mm proud) / `inn` (−1.6 mm, buried), all wound to their own
  outward (the sweep starts on the +x side: `a = π − half_ang` has `sin a > 0`; wrong signs on the two end caps also
  split their corner vertices in the export). Ends were **+6.1 mm off the vest's surface** as straight boxes and are
  now −1.8..+2.7 mm; triangles 50 165 → 50 081, vertices 31 254 → 31 212, audit and coplanar sweep unchanged (0).

## Turn 822 — the shipped font faces carry the port's built (diacritic) letters

- **`port/tools/font_face_build.cpp`**: writes `<style>_f<N>.ttf` with the game's slots **and** the letters
  `PortGlyphCompose` builds (glyph codes U+E000 + the code point: Polish Ą Ć Ę Ł Ń Ś Ź Ż, Ã Õ, Turkish İ ı Ğ ğ Ş ş,
  Cyrillic), using `port/src/font_face.cpp` — the face the engine itself writes. Usage in the file's header:
  `font_face_build data/<style>.sty assets/fonts [font ...]`.
- **`assets/fonts/*.ttf`** (27 faces, bil/fstyle/wil/ste) regenerated: the same glyph slots plus 100 built letters
  where the font has lower case, 50–51 where it has capitals only; base glyph outlines unchanged; 289 KB → 615 KB.
- **`port/renderer/gbh_api.cpp` `port_FontFaceHasGlyph`** + **`port/src/glyphs.cpp` `GetTexture`**: a built letter now
  uses the face file's glyph when it has it, so `InvalidateEngineFace` (and the engine rewriting the whole face on the
  first diacritic of a language) happens only where a face file lacks the letter. The `digits_*` faces are still
  written by the engine (HUD strip art).

### Turn 825 — the boot shaft sinks into the shoe (the trouser hem is covered)

- `build_ped.py`, the boot's shaft loft (`SHOES_BOOT`): a new bottom station at `ankle[1] − 0.0012`, half width
  0.0156·girth, and `ankle[1] + 0.006` at 0.0158·girth (the old 0.0164 / 0.0172 at +0.030 / +0.052 and the turned cuff
  are unchanged). The shaft used to start at `ankle[1] + 0.006`, 3–5 mm above the shoe's own top surface, and the
  trouser hem (full radius 0.0150 at `ankle[1] + 0.0013`, turning in at `ankle[1] − 0.0002`) hung in the gap as a
  band round the ankle (trouser pixels in the ankle crop 6 911 / 4 854 / 9 041 / 6 905 → 4 / 2 / 0 / 4). The shaft's
  foot now sinks into the shoe's upper; the low-shoe look is unaffected (the shaft is the `ped_shoes_boot` material).
  +24 triangles (27 228 faces a build), audit unchanged.

### Turn 826 — lit-sheen acceptance, the washed-out fringe, and the ridge pass over a fold

- `car_livery.cpp`, `Analyze` gloss pass: a patch whose rim is not soft (the Romero's boot band, half paint and half
  glass) still folds when it is **thick** (≥ 5 % interior pixels) and the paint within ±2 px is **lit** (median
  luminance ≥ 1.30× the segment's raw luminance) — the Hot Dog Van's mustard (lit-paint ratio 1.10) stays an object.
- Every fold then absorbs the **washed-out fringe**: adjacent detail pixels on the segment→white line (t 0.20..0.99,
  residual ≤ 0.15) become lacquer, but only where at least two of the four orthogonal neighbours were plain paint at
  labelling time (`glossFlat`), so a stripe keeps its body.
- The ridge pass skips folded pixels (`glossFold`) and the fringe absorption is re-run after it (`refill`), so a pale
  pixel the ridge promoted beside a fold is lacquered again instead of staying as a speck.

## Turn 832 — the weapon models as rounded meshes (builder only; rebuilt `wpn_0..10.glb` and pickups)

`tools/models/blender/build_weapon.py` — the triangle budget of one weapon is **2400** (was 900; the whole set is
14 920 triangles). New helpers: `_rrect(hx, hz, r, segs)` (rounded-rectangle section); `slab(..., round_r, segs,
end)` — rounded section with eased ends (`end` bevel, radius and bevel capped at 35 % of the section);
`bevel_box(x0,x1,y0,y1,z0,z1, material, c)` — all twelve edges cut (60 tris); `prism_z(levels, material, segs)` —
loft of rounded sections along z (the magazine and its base plate are one rounded bar + step); `profile_x(...,
edge_steps)` — the flank-to-wall edge is a quarter ellipse sampled `edge_steps` times (default 2, 3 on the slides
and the compensator), the rounded bands shade smooth, the outline unchanged; `pin(y, z, r, material, x, h, sides=6,
both=True)` — a round stud on both flanks (20 tris per side); `flank(..., c)` — beveled flank detail. `trigger_guard`
builds one rounded L-shaped `profile_x` extrusion (rolled corners, no seam), `trigger` a curved blade, `sights` three
`bevel_box` blocks. Main bodies rounded: wpn_1/8/9 receiver 3.2 mm, wpn_6 3.0 mm, wpn_10 slide 3.0 mm, wpn_0 slide
2.2 mm (3 steps), wpn_3 body 2.2 mm (3 steps); tubes raised to 12/14/16 sides (multiples of four keep both section
extents; the two wpn_7 tubes that were 10-sided keep their measured z extent with `rz × 0.9511`). Added detail:
knurl grooves in wpn_1's barrel nut, ferrule rings on wpn_7's handle, cooling slots and screws on wpn_3, a base plug
on wpn_5, an ejection port and pins on wpn_6, bolts on wpn_2, rivets/screws on wpn_0/1/8/9/10, 5 serrations on
wpn_0, a moulded foot ring on wpn_4, the grenade's pineapple now a smooth 12-sided ribbed tube. Unchanged: DIM
table, DIM8 `DESIGN_Z`, `PED_LIFT`, pickup export (`PICKUP_PX`, `pickup_green`, `pickup_cells`), SCALE and SUPPORT.

### Turn 834 — flat lacquer, the lacquered silhouette ring, the last sheen, a 16x sheet

- `models3d_draw.cpp`, `BuildCarSheet`: in the livery path the plan and the nose/tail band paint the **segment colour
  exactly** — the ±16 % luminance ratio of the art's shading (0.84..1.16) is gone, so the lacquer is one colour and
  the level's light shades the body (the old, non-livery path keeps the ratio).
- `car_livery.cpp`, end of `Analyze`: the silhouette ring (opaque, no detail bit, no label) takes the lacquer of the
  segment beside it (`mFillLabel`) — `mLabel`/`mPaint` set — instead of showing its averaged art pixel.
- Gloss pass: **fade rim** (>= 24 px, rim share >= 0.20) and **modest lightening** (>= 4 px, mean luminance <= 1.50x
  the segment's, rim share <= 0.50) fold too; the 24 px floor stays on the soft-rim (>= 0.36) path, which is what
  keeps the 30x24 skull emblem (its 14 px inner part has rim 0.88). The Hot Dog's two buns now fold together.
- `CarTextureTier`: a **16x** rung (up at exact > 9.6, down below 6.2); the sheet cap is computed from the sheet's own
  size (2048 texels per edge → 24x for a 60-px car, 12x for a 128-px one); `REG2_3D_CARTEXSCALE` accepts up to 16.
- The livery path skips the lacquer blur (`BlurPaintTextureMasked`): the lacquer is flat, the details stay sharp, and
  the 16x sheet builds in 66 ms instead of 146 ms. `REG2_3D_CARSHEETDBG` also prints the build time.
- **`REG2_3D_CARGLOSSDBG`**: one `[cargloss]` line per gloss candidate component with its metrics and verdict.

## Turn 837 — BULLET MAGNET, the lead solved as an intercept, the lock point without the ease

The code of this turn landed in commit `4b97059d6` (t835, the water pass) through the shared staging of the concurrent
sessions; the ledger entry keeps its own number.

- **The problem measured**: a bullet flies 0.2 of a cell a logic step and its definition's `mNextDefinitionTimer` 25
  removes it after 25 steps — **5 cells** — while the aim assist locks a body up to 10 cells away (13 keep), so a shot
  at a body 6 to 9 cells away faded before it arrived; and the lock point was eased to the body over 0.08 s, a steady
  lag of the body's speed × 0.08 s.
- **BULLET MAGNET** (`settings.cpp` `kBulletMagnet` / `port_bullet_magnet`, CONTROLS → AIMING after AIM LEAD, ON in
  RE-G2 and MODERN, OFF in CLASSIC, needs AIM ASSIST; `port/src/shot3d.cpp` `Steer`, `InterceptFlight`, `Register`,
  `AfterStep`): a shot fired while a body is locked (the player's own bullets on foot, models 265 and 254) turns its
  heading each step towards the intercept point of that body — solved over the distance to it, twice over — by at
  most `kMagnetTurn` 14 (3.5°), only while the body is ahead of the shot (`kMagnetAhead` 360 of the 1440-turn circle);
  its `mNextDefinitionTimer` is raised at the shot to the steps the body needs (+ `kMagnetMargin` 8, at most
  `kMagnetMaxSteps` 90) and topped up each step; a body that is dead (`get_health() <= 0`), gone or another body
  stops the pull. The game's own collision decides the hit. With 3D SHOTS off the shot is still recorded and
  `Register` answers false (`VerticalAssist`'s instant hit stays). `kMaxAge` 40 → 100 for the longer flights.
- **The lead** (`frame3d.cpp` `ResolveAimedPed`): the flight time is iterated over the distance to the intercept point
  (3 passes) instead of one distance/speed pass; `kAimLeadMax` 2.5 → 4.5 cells.
- **The lock point** (`frame3d.cpp`): the 0.08 s ease (`kAimLockEaseTau`, `sAimLockEaseX/Y/Z`, `sAimLockEaseValid`) is
  gone — it only delayed a moving body's lock point (never the jump onto a new one); `sAimLockX/Y` is body + lead.
- **Texts**: r2_574 "BULLET MAGNET", r2_575 / r2_576 its ON/OFF helps (4 built-in languages + the 7 `_ui.txt`).
- **Test API**: `weapon <kind> [<ammo>]` (`frame3d.cpp` `ApiCommand`) — the player on foot gets that weapon (100 = the
  weapon's default ammo), for aiming tests; the first level starts unarmed.

## Turn 838 — AIM LEAD is MODERN's alone

- The user: "aim lead daj na off też w reG2, to nie jest część reG2". `kModeValues[]` row `kAimLead` 0/**0**/1 (was
  0/1/1): CLASSIC and RE-G2 off, MODERN on; `port_bullet_magnet` stays 0/1/1.
- A profile from the old default: `MigrateDefaults` marker `port_aimlead_838` (one write) — a stored `port_aim_lead`
  other than 0 goes to 0 once when `gl_preset` reads RE-G2 (raw registry value; the read of a missing key stores its
  default, so it is read with -1 — a kClassic default there pinned a fresh profile to CLASSIC before the guess);
  MODERN's 1 stays, a later pick of ON stays.
- The guess (`ModeMatches`, `sModeGuessing`) also skips `kAimLead` besides `blood`/`lighting`.
- Measured (hidden runs, registry read after 22 s): fresh profile → `gl_preset` 1 (RE-G2), `port_aim_lead` 0; the old
  RE-G2 profile (gl_preset 1, port_aim_lead 1) → 0 and the mode kept; MODERN (gl_preset 2, port_aim_lead 1) → 1.

### Turn 839 — the 16x Lanczos table, sharpenable segment contours

- `models3d_draw.cpp`, `LanczosWeights`: the weight table holds **16** phases (`mW[16][6]`, `sTables[17]`). Before
  this the 16x tier (turn 834) indexed phases 8..15 of an 8-phase table, read garbage weights and, through the
  anti-ringing clamp, produced the block mosaic on the model. 8x and below are bit-identical to before.
- `car_livery.cpp`, `ColourAt`: the per-label bilinear weights are sharpened (`smoothstep(0.45, 0.55)`, then
  normalised) before blending the segment colours, so a lacquer segment boundary is a ~2-texel anti-aliased curve
  instead of a 1-source-texel (≈ 20 sheet texels at 16x) fade. A 3-label corner with no weight above 0.45 falls
  back to the plain bilinear blend.

### Turn 842 — the model viewer shows the runtime livery; the detail unsharp at one source-pixel radius

- `tools/audit/car_sheet_dump.py --out <folder> [--cars 0,56] [--skip-existing] [--scale 16]`: one game run per car
  on the model test stand (`REG2_3D_CARSHEETDBG`, `REG2_3D_CARTEXSCALE`), stores the test car's largest sheet build
  as `<folder>/livery_<sprite>.rgba` (the `[carsheet]` log line of the first sheet gives the test car's key pointer;
  every sprite is built first at 4x, then at the tier).
- `tools/models/modelviewer.py --livery <folder>` (auto-found in `$REG2_3D_LIVERY`, the per-user reG2 `livery`,
  `release/*/livery`, `assets/livery`, `/tmp/reg2-livery`): parses `TEXCOORD_0`, samples the sheet on the
  `car_paint*` faces, **Livery** button / `L` toggles, sheet size in the info panel, the folder re-scanned per
  `/api/models`.
- `car_livery.cpp`, `SharpenDetail`: the unsharp reach is one source pixel (`reach = scale`, was `scale / 2`).

## Turn 843 — the radar and the stamina bar above the dialog (brief), the new HUD's group a tenth bigger

- **The brief's band** (`PortMinimap::BriefBandTop`, `minimap.cpp`): the brief (the dialog at the HUD's bottom left)
  owns the layout's bottom band — its face spans y 412..474 (drawn at y 443, `Hud_Brief::DrawBrief`; the pause menu's
  transcript measures the same box) and its text lines climb from y 480 by `gBriefFont`'s line spacing (measured 25
  layout units: a 4-line brief reaches y 380). The function returns the band's top eased over 0.15 s
  (`kBriefSlideSeconds`, smoothstep on `timeGetTime`), 480 (the layout's bottom edge) with no brief.
- **The radar** (`minimap.cpp` `Draw`): its bottom keeps `kMargin` 6 above `BriefBandTop` — the corner position when
  no brief shows, slid up over a dialog while one does; the 0.3 alpha fade under a brief is gone (it is at full alpha
  above it). Measured at 2560×1440 (HUD scale 3.3): round radar top 1130 → 800 px with a 4-line brief (lift 100 layout
  = 330 px), 1-line brief → 68 layout (224 px). The aimed-car sprite above the radar (`tpphud.cpp`) follows the rect.
  Android's top placement and a HUD screen's own place are unchanged.
- **The stamina bar** (`playextras.cpp` `Draw`): moved from the top centre (it met the pickup text there) to the
  bottom centre — 80×6 layout units, its bottom `kMargin` 6 above `BriefBandTop` (6 above the bottom edge, the radar's
  own margin, with no brief), so it fits the classic and the new HUD alike. Measured: green fill y 1404..1416 px with
  no brief (bar 1400..1420, 20 px margin), fill 1151..1201 px wide at the centre.
- **The new HUD's top right group +10 %** (`hud_sa.cpp` `kGroupScale` 1.10, `MakeGroupCanvas`): weapon frame with its
  ammo, clock, armor and health bars, cash, wanted heads, lives and multiplier counters and the power-up icons scale
  about the corner (turn 411 grew the same group ~17 %); the bottom names and the speedometer keep the HUD's own
  scale, the gang bars their corner canvas; the CLASSIC HUD (the original layout) is untouched. Measured at
  2560×1440: health bar 135 → 148 px (41 layout × 3.3 × 1.10), clock digits 9×16.4 → 9.9×18 layout, weapon frame
  35 → 38.5 layout, the group's depth from the top 108.5 → 119.4 layout.
- **Test API** (`frame3d.cpp` `ApiCommand`): `brief <key>` shows a brief from the text table (e.g. `brief 2962`, the
  4-line Cop Station brief) for the HUD layout tests; also listed in `TEST-API.md` with `weapon`.

## Turn 844 — pad haptics: the surface rumble while driving and DualSense adaptive triggers

- **Surface rumble** (`port/src/haptics.cpp`, `PortHaptics::AfterStep`; `Source/winmain.cpp` `PortRunGameFrame`): the
  local player's car is classified every logic step by the tile's `CarPhysics::mBlockSpec` (`tile_spec::grass_dirt_floor`
  / `_wall` → grass and dirt, `water`, `wood_floor`, `metal_floor`) then the block type (`mSlopeType`: `PAVEMENT` =
  sidewalk and plazas, `FIELD` = open ground, `ROAD` = carriageway, silent). Speed comes from `Car::GetVelocity()` in
  km/h as the speedometer reads it, full at 85 km/h; the shake eases over ~0.1 s (`kSurfaceEase` 0.35 a step): grass
  0.30·s low / 0.10·s high, sidewalk 0.08·s / 0.25·s, field 0.20/0.15, metal 0.06/0.21, wood 0.16/0.12; water and air
  quiet. Crossing onto or off a rough surface above 8 km/h fires a 70 ms kerb bump (`port_Rumble`, 0.08..0.30).
  `PortRumble::ActivePed()` (`rumble.hpp`) is the VIBRATION / pause / replay / rollback gate the event shakes use.
- **Rumble mixer** (`port/compat/src/pad.cpp`): `port_SurfaceRumble` is the continuous channel under `port_Rumble`'s
  events (held 150 ms per refresh, mixed per motor with the stronger one winning, quantised to 1/64); `port_StopRumble`
  clears both channels and the trigger effects and `port_UpdatePad` calls it whenever `port_RumbleAllowed()` is false.
- **DualSense adaptive triggers** (`haptics.cpp` `UpdateTriggers`, `pad.cpp` `port_SetAdaptiveTriggers`): 11-byte
  trigger effect blocks (DualSense output report 0x02: 0x01 rigid, 0x02 section, 0x06 section + vibration, 0x05 zeroes
  off) in the 47-byte payload SDL's PS5 HIDAPI driver takes via `SDL_SendGamepadEffect` (enable bits 0x04|0x08, right
  block at 10, left at 21). Only a `SDL_GAMEPAD_TYPE_PS5` active pad gets them, only when the pair changes, forces in
  steps of 8. Driving: RT rigid `20 + (25 + 95·speed)·grip` (grip 1.0 road, 0.80 pavement/wood, 0.75 metal, 0.65
  field, 0.55 grass/dirt), LT rigid `20 + 130·speed`; wheels locked or handbrake on → LT section+vibration (60..230,
  30 Hz). On foot: LT aim break point in the 3D view (section 90..130, force 160), RT attack trigger break (section
  100..140, 160 armed / 64 bare-handed); everything else off.
- **Test harness** (`compat/src/test_input.cpp`): `GTA2_TEST_PAD=54c:ce6` (plus any `pad.` item in `GTA2_INPUT` to
  attach the virtual pad) makes SDL treat it as a PS5 pad; its `SendEffect` logs `GTA2_INPUT: triggers R <hex> L <hex>
  at <frame>`. `REG2_3D_HAPTICSDBG=1` prints the surface, speed, shake, event bumps and every trigger report.
- **Measured** (hidden test-map runs, virtual DualSense): road at 56.9 km/h → shake 0/0, R 0x70, L 0x70; onto the
  pavement ring at 58.2 → bump 0.161/0.081 (70 ms), R 0x60, pavement buzz 3071/9215 …; onto grass at 58.2 → bump
  0.231/0.115, R 0x48, shake 0.205/0.069 (rumble 13311/4095); pavement lot at 23 km/h → 0.021/0.066; 25 trigger
  reports across the road run. On foot TPP: `R 02 64 8c 40 L 02 5a 82 a0` (pistol: R `… a0`), pause cleared both to
  `05 …`, unpause re-sent them, `view 2d` cleared them.

### Turn 846 — the detail unsharp no longer invents shades (`SharpenDetail`, car_livery)

- `SharpenDetail` (car_livery.cpp) takes the sprite's own pixels (`pSource`, `sourceW`, `sourceH`; `BuildCarSheet`
  passes `art.data()`, `e.mSourceW`, `e.mSourceH`) and caps the 5-tap unsharp at the min/max of the 3x3 **source
  pixels** around each texel's own source pixel (opaque ones only; a source pixel with no opaque neighbour is not
  capped). A texel can be pulled back to the darkest/brightest pixel the artist painted around it, never past it —
  the black rims under thin dark details and the dark rims around pale detail are gone. Passing no source keeps the
  plain 0..255 clamp. Measured on the 16x sheets: Taxi 18.0 % of texels moved (p1 4 → 24, p99.5 255 → 254), Tanker
  15.7 % (p1 45 → 48), Container 23.5 % (p1 17 → 39, p99 184 → 159).
- Livery analysis measurement (no switch of its own — `REG2_3D_CARLIVDUMP` already writes the maps): the ridge pass
  supplies 39 % of the whole fleet's detail (14 109 of 35 846 px over 63 dumped sprites); per sprite the Container
  takes the most (1 841 of 2 098 detail px from the ridge pass, the corrugation dither). Documented in STATUS-3D
  turn 846 together with the four failed ways to tell that dither from drawn seams.

## Turn 847 — haptics tuned: the sidewalk in impulses, the triggers by car and speed

- **Impulse surfaces** (`port/src/haptics.cpp` `SurfaceFeel`/`Feel`/`AfterStep`): each surface has a continuous part
  and an impulsive one. Grass 0.30·s low / 0.10·s high and field 0.20/0.15 stay continuous; the sidewalk beats its
  slabs (one joint per ~1.25 m: `mPulseRate` 1/4.5 per km/h, 10 Hz cap, `mPulseLow` 0.30 / `mPulseHigh` 0.20 plus a
  thin roll 0.04/0.06), the metal floor clatters quicker (1/3.2 per km/h, 15 Hz, 0.10/0.26) and wood knocks lower
  (1/5.5, 8 Hz, 0.24/0.10). Cycles are whole logic steps (30 / k Hz, k ≥ 30/maxHz); the envelope `(1 − phase)^sharp`
  is not eased, only the surface change is, and the phase rests on a smooth surface so the first slab after the kerb
  lands at once. Kerb bumps and grass as in turn 844.
- **Triggers by vehicle and speed** (`haptics.cpp` `MassShare`/`MaxSpeedKmh`/`UpdateTriggers`): speed is the share of
  the car's **own** top speed (`Car::GetMaxSpeed()`, reduced as it is damaged), weight the share of `Car::GetMass()`
  (gci mass ×1.1, ×1.05 with the driver: Bug 7.3 t = 0, Romero 19 t = 0.25, Bus 35 t = 0.61, Tank 52 t = 1). Throttle:
  `12 + (18 + 78·load)·grip + 52·weight·(0.35 + 0.65·speed)`, `load = 0.5·speed + 0.5·speed³`; brake:
  `10 + (85 + 65·weight)·speed`; wheels locked / handbrake → section+vibration `120 + 45·weight` force,
  `70 + 25·weight` middle, `120 + 40·weight` pressed, `34 − 10·weight` Hz. On foot unchanged.
- **Measured** (hidden test-map runs, virtual DualSense): pavement impulses 4-step 7.5 Hz at 35.7 km/h
  (7167/6143 → 3071/3071 → 2047/2047 → 1023/2047) and 3-step 10 Hz at 41–48 km/h (8191/6143 → …); kerb bumps 0.210 /
  0.105 (pavement) and 0.300 / 0.150 (grass) at 106.9 km/h; triggers at each car's top on the road: Romero 120/112,
  Bus 128/128, Bug 112/96, GT-A1 120/104 — the GT-A1 at 52.6 km/h only 64/56; wheel-lock effect Romero
  `06 32 eb 80 00 50 80 1f`, Bus `06 32 eb 90 00 58 90 1b`.

### Turn 849 — glint islands folded into the lacquer (car_livery.cpp, Analyze)

- After the ridge pass, a detail island of ≤ 3 px lying wholly inside paint (all 8 neighbours opaque paint; the
  silhouette outline, unlabelled at that stage, blocks the fold) that is ≥ 20 % brighter and no more saturated than
  the panel's segment is folded into that segment — the artist's highlight on the bodywork ("pojedyncze jasne
  pixele", reflections are not details). Real details are larger, touch another detail or the outline, or are a
  colour of their own. Measured: detail 51 050 → 50 905 px over 63 sprites (26 sprites, up to −20 px), G4 Bank Van
  roof speck and Truck Cab pale flakes gone, Aniston's lamp dots kept (they lean on the outline).

## Turn 850 — the triggers kick with the ground's shake, DUALSENSE in the settings, no aim resistance or fists

- **Trigger kick coupled to the rumble** (`port/src/haptics.cpp` `UpdateTriggers`, passed the step's published surface
  shake `low + high`): throttle RT `+ 90·shake`, brake LT `+ 72·shake` (rigid) or `+ 45·shake` (wheel-lock section).
  The sidewalk's impulses bounce the trigger in the motors' 7.5/10 Hz rhythm (RT 80 → 72 → 64 at 33.2 km/h); grass and
  dirt hold the triggers firmer (+24 force at 55.5 km/h: RT 96 / LT 128 against 74 / 107 without the shake); the road
  (shake 0) keeps the turn 846 curve.
- **On foot**: no resistance on the aim trigger (LT); the attack trigger's break point (RT, twin stick, section
  100..140, force 160) only while `Player::GetCurrPlayerWeapon()` is non-NULL — fists cleared (`R 02 64 8c a0 L 05 …`
  with the pistol, nothing at all unarmed).
- **Settings — VIBRATION and DUALSENSE** (`settings.hpp` `kDualSense`; `settings.cpp` `port_dualsense`, default 1,
  not a MODE row; `menu.cpp` CONTROLS → PAD after VIBRATION): VIBRATION gates all rumble (events and surface),
  DUALSENSE gates the adaptive trigger effects. Text `DUALSENSE` and its two helps r2_577..579 in `kTranslations` and
  the seven `port/resources/translations/*_ui.txt`; `ui_translations.py check` 0 problems. With `port_dualsense = 0`
  in the registry: no trigger reports while driving, rumble still sent.
- **Measured**: pavement at 33.2 km/h RT 80 → 72 → 64 (LT 88 → 80 → 72) in the 10 Hz cycle; grass 55.5 km/h shake
  0.202/0.067 → RT 96 / LT 128 (road 56.0 km/h: 112 / 112); `port_dualsense = 0`: 0 trigger / 54 rumble reports.

### Turn 852 — light-patch fold (car_livery.cpp, Analyze)

- Widens the t849 glint pass: a detail component of up to 64 px is folded into the panel's segment when its mean
  colour is a shade of the panel's own paint (hue ±0.15 rad, saturation 0.80..1.20×, luminance 0.95..1.60×) or every
  pixel is near-white (saturation ≤ 0.18, ≥ 1.25× the panel's luminance) — the "jasniejsze plamy" (the lacquer is
  the paint at the 0.80 shade, so raw-paint details look like bright stains). Glass, lamps, chrome, other-coloured
  stripes and anything > 64 px stay. Measured over 71 sprites: detail 56 701 → 53 750 px (−5.2 %), 58 sprites.

**Turn 850 note — the working copy of the authoring atlases lives in `build/` (ignored by git).** The sprite
textures must not go into the public repository, and `build/` is already ignored (`/build/` in `.gitignore`), so
this checkout keeps them there:

```sh
REG2_3D_DUMPATLAS="$PWD/build/atlas-dump" ./reG23D      # raw dump (~222 MB: atlas_car*.rgba/json, atlas_car_deltas.json …)
python3 tools/atlas/build_atlases.py --dump build/atlas-dump --out build/atlases   # pages + manifests (~139 MB)
python3 tools/cars/cars.py --atlases build/atlases --cars assets/specs/cars/cars.json --dump-spec assets/specs/cars
```

Everything that measures sprites (`tools/cars/cars.py`, `spritescan.py`, `modelsheet.py --atlases …`) takes
`--atlases build/atlases`. `git status` stays clean — nothing under `build/` is tracked.

## Turn 854 — the gun fires after the DualSense trigger's break

- **`pad.cpp` `GunTriggerDown()`**: on foot in TWIN STICK the RT attack waits for the gun's trigger break. While the
  right trigger's effect on the active PS5 pad is the section (mode 0x02, haptics' gun break, section 100..140 = axis
  12849..17987), the attack control presses only once the trigger is pulled past the section's end + 1.5 % of the
  travel (axis 18467) and releases below the end − 1.5 %; the shot therefore comes after the block, not before it (the
  plain `CodeDown(11)` threshold of 12000 = 36.6 % fired inside the break). Fists, `port_dualsense = 0`, other pads and
  the keyboard keep the game's own threshold.
- **`REG2_3D_HAPTICSDBG=1`**: `[haptics] gun trigger down/up at <axis>` on every change of that state.
- **Test harness**: `GTA2_INPUT` sets `SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1`, so a virtual pad's trigger/stick
  pulls arrive in a hidden (unfocused) run too.

## Turn 855 — a train ride is top-down and locked

- **`frame3d.cpp` `RideInTrain()`**: the ped the camera follows (`ViewedPed`) is in a car whose `IsTrainModel()` is
  true — the Train, the Train Cab, the flat wagon or the boxcar. The trains run on rails, mostly underground (levels
  2's tubes) or on the elevated track, so the behind-the-back camera of the 3D view ended up inside the tunnel.
- **The state** (`sRide`, `sRideTopDown`, both in `PollToggle`): `sRide` = the ride this frame; `sRideTopDown` = the
  ride holds the top-down; `sTppOn = sView3DOn == 1 && !sRideTopDown`, `sTopDown3D = !sTppOn && !sClassic2D` as
  before. `sView3DOn` stays the view the player chose (3D VIEW, `V`), so the choice is not written or lost.
- **Getting in** (from the 3D view): the V key's dive back runs (`sSwoopDir = -1`) and its landing (`PresentTpp`) sets
  `sRideTopDown` instead of `sView3DOn = 0` + `SetView3DEnabled(false)`; from the top-down view anything else is
  locked at once. **In the ride**: the `V` key / touch CAMERA button block in `PollToggle` is skipped (`!sRide`), the
  GAME menu's 3D VIEW switch (`SetView3D`) stores the choice but keeps the ride's top-down (`sSwoop = 0`,
  `sRideTopDown = true`), the API's `view tpp` writes the setting only. **Getting out**: `sRideTopDown = false` and,
  when the chosen view is the 3D one, the dive into it (`sSwoop = 0`, `sSwoopDir = 1`, `sSnapYaw`, the veil).
- **The 3D view's own prop cards** (`PresentTpp`, the `HideSprite` loop over `gObject_2C_Pool`) are gated on `sTppOn`
  instead of `sView3DOn == 1`: the ride's top-down keeps the setting at 3D but draws the top-down frame, which must
  not get those cards.
- **Log**: `[render3d] view: in a train — top-down, the view locked for the ride (chosen view 3D)` /
  `[render3d] view: out of the train — behind the back (3D) again`.
- **Test API**: `state` now reports the view the frame is drawn in (`view=2d` during the ride though 3D VIEW is on)
  and `ride=1` in a train; new **`trains [board]`** — the level's carriages as `model@x,y` (`Train.mCarriages` of
  `gPublicTransport_181C`), and `trains board` sets the Enter key's own objective (`enter_train_37`) on the nearest.
- **`REG2_3D_TRAINTPP=1`**: keeps the behind-the-back camera in a train ride for an A/B. **`REG2_3D_RIDEDBG=1`**:
  once a second `[ridedbg] objective O status S state N/M car C ride R topdown T` of the camera-mode ped — what a
  script sees while it walks a hidden run onto a train.
- **Measured** (hidden runs, `skip_frontend` bil profile, 2560x1440): `trains` lists 22 carriages in bil; the
  Enter key next to a stopped carriage at station trak21 boarded it: `[render3d] view: in a train — top-down, the
  view locked for the ride (chosen view 3D)` → `top-down (sprites)` within the 0.6 s dive, `state` `view=2d ride=1`;
  `trains board` boarded the same way from the platform (it only works while the carriage is within the game's 4
  cells: when the train had left in the meantime the objective fails and the ped walks on — `trains board` replies
  `near X` for that); V pressed three times on the ride stayed `view=2d ride=1` and `port_view_3d` stayed 1 (without
  `REG2_3D_NOKEY` the same `key 47` toggle switched tpp→2d→tpp on foot, so the block is the ride's); pressing Enter
  at the next station got the player off: `[render3d] view: out of the train — behind the back (3D) again`,
  `view=tpp ride=0`, `port_view_3d` still 1. The ride's frame is the game's own high train camera (`[camdbg] eye …
  17.000 focus …`, the game's `ApplyCarVelocityCameraOffset` +8 in z) centred on the carriage, 0.6 cells of follow
  lag at 48 km/h.

## Turn 859 — the pad's movement stick steers the on-foot character

- **`frame3d.cpp`, the on-foot branch of `PresentTpp`'s camera** (the `else` of the car's chase follow): when the
  pad's movement stick is held, he is walking and the look input is at rest, `sYaw` eases toward the body's own
  facing (`pSprite->mRotation`): `sYaw += diff * (1 - expf(-sWalkDt / kFootFollowTau))`, `kFootFollowTau = 0.85 s`,
  the angle wrapped the way the car's chase follow does it. The gates: `!topDown3D`, `pSprite`,
  `port_MoveStickDeflected()`, `sLookAgo > kFootFollowIdle` (0.35 s), `pPed->mGameObject->mVelocity > 0`,
  `!TppAiming()`, no `mNowAttackPressed`, and `REG2_3D_NOFOLLOWPAD` unset.
- **`sLookAgo`** (a new global next to `sChasing`): `PollMouse` adds `sWalkDt` to it and clears it on the frames the
  right stick is deflected or the mouse actually moved, so a hand on the look input owns the view and the follow
  does not fight it.
- **`port_MoveStickDeflected()`** (`compat/src/pad.cpp`, declared in `port_platform.hpp`): the pad's left stick or
  d-pad is out of its dead zone. The keyboard's W/A/S/D (the `AltDown` in `port_TwinStickInput`) is **not** counted,
  so the keys keep their own frame: A and D strafe, and `REG2_3D_STRAFETEST` / `REG2_3D_WALKTEST` still hold
  `yaw 0.000`.
- **Why it feels like the console games**: the stick's frame is the camera's (`twin_stick.cpp`), so holding it left
  keeps the body turned off the view — he turns left, the view comes after him and he keeps curving. Standing the
  right stick still turns the view round him; aiming holds it on the crosshair.
- **`REG2_3D_NOFOLLOWPAD=1`**: the A/B (the old pad strafe, the view stays where it was).
- **Measured** (hidden run, 2560×1440, OPENGL, HYBRID + 3D VIEW, bil, virtual pad through `GTA2_INPUT`):
  `pad.leftx = 1` → `yaw` −1.7 rad/s, a circle of ~1.25 cells every 3.6 s (`rot` ≈ 90° off the view throughout);
  left stick + `pad.rightx = 1` → `yaw` −2.7 rad/s, the right stick's own rate, follow off; left stick +
  `pad.lefttrigger = 1` → `aim = 1.00`, `yaw`/`rot` frozen; `REG2_3D_NOFOLLOWPAD=1` → `yaw 0.000`, the old strafe
  (`pos.x` 44.50 → 42.19).

### Turn 861 — no lacquer on a window (car_livery.cpp, Analyze)

- `isClassGlass(at)` = the class map reads glass (material 1 or glass weight > 50 %) **and** saturation ≤ 0.40
  (the model also reads bright warm patches as glass — the Dementia Limousine's cream roof, the SWAT Van's
  lightbar, the Eddy's yellow patch — those stay paint highlights).
- The per-pixel gloss-step exemption (`IsHighlightOf` → paint) no longer applies to glass: a glass pixel is paint
  only when its colour is practically the segment's own (dist < 0.40) or the model reads ≥ 0.80 paint weight. The
  gloss candidate loop, `foldWashOut` growth and the t849/t852 glint/light-patch fold skip `isClassGlass`.
- Measured over 77 sprites: glass-class pixels ending as lacquer 1 628 → 798, detail 57 480 → 58 226 (+746);
  Tank 156 → 0, Truck Cab 122 → 12, Garbage Truck 49 → 2, 54 33 → 0, 38 32 → 0.

### Turn 862 — the beacon never lacquers (car_livery.cpp, Analyze)

- `isBeacon(at)`: material 7 (the emergency bar's lens, `MaterialIdOf == 7`) with paint weight < 0.5 — blocks the
  gloss-step exemption, the gloss candidate loop, `foldWashOut` growth and the glint / light-patch folds.
  Measured: emergency-bar pixels lacquered 151 → 0, detail 58 226 → 58 442; Cop Car +163, G4 Bank Van +38,
  SWAT Van +23.
- Not done on purpose: a veto over every non-paint class (chrome/trim/lens) turns 8 488 px into detail and brings
  the artist's sheen back (the class map reads bright washes as chrome/lens); a small-object rule is the next step.

### Turn 864 — the car's light cone sits at its lamp, and a headlight casts a shadow

- **The cone was placed from the road plane.** A car's beam light is submitted at the car's sprite z
  (`CarLights` in `port/src/lights.cpp`), so the light shaft `EmitLightShafts` draws along it sat at
  `light z + 0.22` with a flat quad of `0.30·range + 0.30` = 0.70 cells — taller than a low car's whole body
  (a 0.37-cell roof), so the cone hung over the bonnet on short cars and under it on tall ones.
- **`Model::mLampFront` / `mLampRear`** (`models3d.hpp`, filled by `Load` in `models3d.cpp`): the centroid of the
  front lamp ("lamp" material, not `lamp_rear`/`roofsign`) and of the tail lamp vertices in the model's space.
  `PortModels3DDraw::HeadlampNear(x, y, maxDist, &z)` (`models3d_draw.cpp`) places them with the instance's
  transform (scale, slope tilt, facing, offset — the vertex shader's own order) and returns the z of the nearest
  lit lamp of this frame's cars; `GatherFrameLights` uses it for every submitted beam (`mBeam > 0.5`), setting the
  light's z and its ceiling (`z + 0.5`, as `port_LampLight` set from the old z). Measured on bil traffic: z 2.00 →
  2.12–2.21 (a 0.12–0.24-cell lamp over the road), 3.14 for the cars on the level-2 ramp.
- **The shaft** (`EmitLightShafts`): centre z = light z + 0.02, and its height follows the lamp —
  `wide = 2·lampAbove·mist` (lampAbove = light z − `LampGroundZ`), so the quad spans from the road to twice the
  lamp height (0.29–0.49 cells instead of 0.70). `REG2_3D_LIGHTSHAFTDBG=1` also prints the first two cones'
  z, height over the road, length and width.
- **Headlight shadows** (`BeginLampShadows` in `pass3d.cpp`): beams get shadow tiles again (turn 186 had removed
  them as the suspected source of the amdgpu ring timeout; its real cause was the non-uniform derivative fixed in
  turn 185). Capped at 2 nearest beams within 14 cells (`kBeamShadowSlots`, `kBeamShadowReach`), `tan` 1.8
  instead of 2.4, seated behind the point lamps; `REG2_3D_BEAMSHADOW=0` for an A/B. Measured at the night traffic
  street: 2 beam slots active, lamp shadows 0.70 → 0.95–1.02 ms of CPU command time (+0.27 ms a frame), fps 144
  with and without, no `amdgpu ring gfx timeout` in the runs.
- `REG2_3D_HEADLAMPDBG=1`: `[headlampdbg]` per 60th beam light — matched / no lamp, nearest lamp distance, z.

### Turn 864 — a window is never a decoration (car_livery.cpp, Analyze)

- a window = the `isClassGlass` detail component that runs across the body (4-connected, ≥ 40 px, a row ≥ 35 % of
  the body's width); its pixels lose the detail bit and take the panel's lacquer (`mFillLabel`), so the sprite's
  window art no longer lands on the bonnet/roof/cockpit paint faces (the model's own glass faces keep their tint).
  Measured: detail 58 442 → 54 033 (−4 409, 21 sprites; Pickup 36 −389, Beamer 5 −386, Arachnid 38 −372, Maurice 35
  −372, Morton 34 −356, T-Rex 51 −323, Miara 32 −308, Meteor 41 −263, Michelli 47 −240, Tank 48 −215, Minx 12 −203,
  Eddy 13 −175, Truck Cab 57 −105, Taxi 50 −127, Taxi Xpress 56 −83, GT-A1 17 −135, Pacifier 3 −269).
- not ignored on purpose: small glass-class fittings (the Fire Truck's hose reel 104 px / 29 % of the body width,
  the vans' grilles) stay art — ignoring every glass-class pixel speckled the reel's lacquer.

### Turn 868 — sheen closed inside paint; averaged lacquer colour (car_livery.cpp, Analyze)

- gloss folding: `closedPaint` — a gloss patch `<= 32 px` whose opaque rim is `>= 80 %` labelled paint (≥ 6 rim
  pixels) and which is `>= 1.45×` brighter than its paint folds into the segment (`foldWashOut`). Measured: detail
  54 033 → 52 875 (−1 158 over 38 sprites; Pickup's bonnet chevrons −29, Spritzer −111, Bus −88, Arachnid −84).
  A lamp / grille / emblem sits on an outline or against glass, so its rim is not all paint.
- the segment's representative colour (`mRaw`) is now the average of its own pixels in HSV — circular mean of the
  hue, mean saturation, mean value, weighted by `sat² + 0.01`, over the 25th–85th luminance percentiles — turned
  back with `HsvToRgb` (was: weighted median of one histogram peak step; `WeightedMedianOf` removed). Examples:
  Bug raw 88,51,42 → 129,86,66; Cop Car 182,197,220/34,59,93 → 170,185,203/61,91,137; Tank 49,64,21 → 66,79,34.
  Together with the fold: total detail 54 033 → 52 372 (−1 661).

### Turn 869 — a car's lamp source in front of the nose, closer/lower camera, per-batch GL texture cache

- **Lamp lens = a band, not the material's centroid** (`Model::Load` in `models3d.cpp`). The `car_lamp` material
  carries more than the headlamps (a police car's roof light bar, marker lamps on the wings), so averaging the
  whole material put the "lamp" up to 0.44 cells behind the bumper, inside the body. The front lamp is now the
  centroid of the `car_lamp` vertices within `kLampBand` (0.12) of the model's front-most lamp vertex, the rear
  one the same at the rear-most `lamp_rear` vertex; `Model::mFrontZ` / `mBackZ` keep the front-most / rear-most
  vertex of the whole model. Fleet: lens 0.002–0.043 cells behind the nose, height 0.092–0.236.
- **The beam's source sits in front of the body** (`GatherFrameLights` in `frame3d.cpp`). A light inside the mesh
  is shadowed by its own car in the lamp shadow map. `HeadlampNear` now also returns the lens's ground position
  and `bodyAhead` (how far the body reaches past the lens along the beam); the light is pushed along the beam to
  `lens + bodyAhead + kHeadlampClear` (0.10 cells), only as far as needed. Measured: `[headlampdbg] light 51.67
  96.89 -> 51.67 97.09 (lamp 51.50 96.96, nose 0.03 ahead, pushed 0.194, z 2.145)`; lamp z 2.118–2.181.
- **Camera** (`frame3d.cpp`): `kCameraDistance` 0.78 → 0.74; on foot `kFootPitchRaise 0.04` is added to the view
  pitch (the eye drops 0.507 → 0.475 over the focus, the character a little larger and the camera lower —
  `footView` = TPP, not in a vehicle or tank, not top-down or the API's camera); in a vehicle the boom is
  0.74 × 2.2 = 1.63 (was 1.72), the chase pitch unchanged. `[camdbg] pitch -0.0200 view -0.0600 distance 0.740 eye
  50.000 94.260 2.475`.
- **World draw: each batch's GL textures resolved once per map change** (`world3d.cpp`). `sTextures[...]`,
  `sBumpTextures.find(...)` and `sSpecTextures.find(...)` per batch per pass became `sBatchGl/sBatchBump/sBatchSpec`
  arrays, rebuilt lazily (`ResolveBatchTextures`, `sBatchGlDirty` set by `ShowTile`, the batch build and `Reset`).
  `[prof]` world pass 0.36–0.43 → 0.26–0.29 ms, `[render3d] stats: world draw 0.19 ms/frame, 3690 batches/frame`
  (~51 ns a batch); near shadow 1.19–1.36 → 1.15–1.20, lamp shadows 0.72–0.99 → 0.68–0.78, models 1.12–1.47 →
  1.10–1.32 ms; night fps median 140 → 218 (part of that is the machine's parallel load at the baseline, the
  per-pass numbers are the isolated effect).

### Turn 878 — the glass canopy is the roof, not lacquer (car_livery.cpp Analyze, models3d_draw.cpp BuildCarSheet)

- the t864 window pass now skips a canopy: the glass-class component that spans ≥ 25 % of the body's length in rows
  and reaches ≥ 0.70 × the paint's raw luminance is the greenhouse the art paints as glass (Beamer 5, Minx 12,
  Morton 34, Maurice 35, Arachnid 38, T-Rex 51; 0.28–0.44 of the body long, 0.76–0.97 of the paint luminance).
  It stays detail — its colours are never lacquered or averaged into the body. The Pickup's cargo bed (0.34 long,
  0.60 luminance) is still ignored as before; the Tank (0.21) far under the quarter.
- new `Analysis::mRoof` = the sheet's roof tile colour: `mTop` normally, and on a canopy sprite the canopy band's
  mean colour × `mShade` (Beamer 55,53,61; T-Rex 61,59,69) — the roof tile used to wear the body's `mTop`
  (92,60,47). `BuildCarSheet` roof tile now calls `liveryToRgb(e.mLivery.mRoof, roofRgb)`.
- measured (77 sprites): detail 52 372 → 54 384 (+2 012, the six canopies only); all other sprites unchanged.

## Turn 879 — VIBRATION works on any pad (Xbox / XInput too); only the adaptive triggers are DualSense-only

- **The whole rumble path is pad-agnostic**: the event shakes (`port_Rumble`: a hit, an explosion, a crash, the kerb's
  bump) and the continuous surface rumble (`port_SurfaceRumble`) are mixed in `compat/src/pad.cpp`
  (`MixedRumble`/`ApplyRumble`) and sent with `SDL_RumbleGamepad(pPad, low, high, ms)` to the active pad
  (`sActivePad`, the last one that gave input). There is no pad-type test on it, so an Xbox 360 / Xbox One / Series
  pad gets it: on Windows SDL's XInput driver is `XInputSetState` (`SDL_xinputjoystick.c`
  `SDL_XINPUT_JoystickRumble` — low → `wLeftMotorSpeed`, high → `wRightMotorSpeed`), on Linux the same call goes to
  the evdev force-feedback.
- **Only these are DualSense-only** (PS5 hardware): the adaptive trigger effects (`port_SetAdaptiveTriggers` returns
  unless `SDL_GetGamepadType(pPad) == SDL_GAMEPAD_TYPE_PS5`) and the trigger break the shot waits on (`GunTriggerDown`:
  with no DS5 section effect armed it falls back to the plain `kThreshold / 2`). The DUALSENSE option therefore does
  nothing on an Xbox pad; VIBRATION (default ON in every MODE preset) gates all the rumble.
- **Measured** (hidden run, bil, virtual pad without `GTA2_TEST_PAD` — vendor/product 0 → `SDL_GAMEPAD_TYPE_STANDARD`,
  the non-PS5 path an Xbox pad takes; `tp 44.5 102 9` for a fall that hurts): `[haptics] event 0.285 0.228 for 120 ms`
  → the pad's rumble callback logged `GTA2_INPUT: rumble 18431 15359 at 3308` (0.281 low / 0.234 high of 65535 on the
  two motors) → `GTA2_INPUT: rumble 0 0 at 3318` on release; no `triggers …` report for this pad, as intended.

### Turn 880 — the folding roof is a livery segment, not glass (car_livery.cpp Analyze)

- the canopy branch of the window pass (turn 878) now turns the band into a livery segment of its own instead of
  keeping it as glass detail: colour = averaged band colour (circular mean hue / mean sat / mean value, `sat²`-
  weighted over the 25..85 luminance percentile), flat lacquer on the plan (`mLabel`, `mPaint` 255, `mDetail` 0),
  same colour in `mRoof` (the roof tile). Measured (77 sprites): detail 54 384 → 52 372 (−2 012), paint +2 012 —
  only the six soft-top cars: Beamer 5, Minx 12, Morton 34, Maurice 35, Arachnid 38, T-Rex 51. Roof colours:
  Beamer 56,55,65; Minx 51,50,58; Morton 62,60,72; Maurice 62,59,70; Arachnid 55,52,61; T-Rex 59,57,67.
- `MedianOf` (unused since turn 868) removed; `-Wall -Wextra` clean.

### Turn 881 — the ring round the soft-top roof goes with it (car_livery.cpp Analyze)

- on the six canopy sprites the canopy branch of the window pass now also takes the 2-5 px frame ring round the
  band: a bounded walk (6 steps, 8-connected) outward from the band's pixels through **detail pixels only**, each
  taken pixel becoming body lacquer (`mLabel = mFillLabel`, `mPaint` 255, `mDetail` 0). The growth stops at the
  ring, so the body's own art beyond it keeps its detail. Measured (77 sprites): detail 52 372 → 51 129 (−1 243),
  paint +1 243 — Beamer 5 −100, Minx 12 −228, Morton 34 −224, Maurice 35 −263, Arachnid 38 −217, T-Rex 51 −211.

### Turn 885 — hair: the crown rows, the receded corner, the mop's fringe, the ponytail

- **`hair_cap()` row heights** take an ease `ty = 1 − (1 − t)^1.25` (`kk` keeps its `t^1.4`): the cranium's last
  sections shrink fast (0.433·s at 0.0302 → 0.14·s at 0.0337) and rows evenly spaced in height left one chord
  spanning the dome — the skull showed through hair 1's crown (+0.79 mm on 21 cells of a 1 mm ray-cast grid → −0.40 mm,
  none). Every cap now clears the dome by ≥ 0.4 mm.
- **`hairline_curve(points)`** — a new helper: a hairline through (angle, height) stations with a monotone cubic
  Hermite (Fritsch-Carlson), zero slope at each station, no overshoot. The hero's cut `_RECEDE_EDGE` uses it
  (11 stations: 13.0 flat to 24°, peak 19.6 at 56°, 3.0 at 82°, nape −17.0): the temple corner is rounded where the
  four-point `hairline()` climbed 13 → 20.8 and back to 2 mm in two smoothsteps.
- **Hair 8 (mop)**: `_MOP_EDGE = hairline(0.0156, 0.0086, −0.0040, −0.0250)` (was 0.0138 / 0.0042 / −0.0080 /
  −0.0275), the fringe lock drop 0.0062 → 0.0042 (taper 0.0024), the temple lock 12.0 → 7.0 mm: the fringe ends
  1.3 mm above the brow at the centre instead of over the eyebrows and the eye's corner.
- **Hair 5 (ponytail)**: the two side locks hug the main one (x 0.0056 / 0.0100 / 0.0114 / 0.0092, radii 0.0026 /
  0.0036 / 0.0028 / 0.0009; the main lock 0.0066 / 0.0062 / 0.0048) — the tail is one clump, not three prongs.

## Turn 887 — the pickups a script generator spawns (the crusher's reward conveyor) and the briefcase get models

`port/3D/frame3d.cpp`: `IsModelledPickup` also accepts the base pickup definitions 64..108 — the definitions
`ObjectDefinitions.cpp` clones 200..244 from (`CloneDefinition(def_idx - 0x88, def_idx)`), the ones
`Handle_DECIDE_POWERUP` hands a generator via `kDecidePowerupGenTypes` (65..73 = weapon_type 1..9, 94..103 =
power_up_indices 2..11, fallback 65) — and object 175 (the briefcase). New `PickupModelIndex(objectIdx)`: 64..108 →
objectIdx + 136 (65 → `obj_201`, 97 → `obj_233`, 102 → `obj_238`), used by `StaticPropModel` before
`PortModels3D::FindObject`. New model `assets/models/objects/obj_175.glb` from
`tools/models/blender/build_pickup.py` (object 175 = `CodeObjectTemplate(175, 5, 2, ...)`, `animated_2`, five
`code_obj1` 10..14 frames, 16x16 px): a 148-triangle briefcase 0.25 cells across — `pck_brief` / `pck_brief_light`
leather, `pck_brass` latches, `pck_dark` handle. No new switch; nothing else in the pickup path changed
(`PICKUP_PX`, `pickup_cells`, the green paint, the spin/hover of `kPropPickup` are as before).

### Turn 889 — the helmet: the flare and the peak

- `build_ped.py` `helmet()`: rows `(-0.22, 1.180, 0.0032), (-0.06, 1.200, 0.0040), (0.08, 1.185, 0.0028),
  (0.28, 1.180, 0.0022), (0.52, 1.200, 0.0022), (0.76, 1.250, 0.0020), (1.00, 1.320, 0.0018)` and
  `peak = 0.0036·cos⁵(a)·(1 − 2.5t)` with no y-drop (was `1.230` / `0.0056` at the rim roll, peak `0.0090` with
  `−peak·0.30`). The helmet was a mushroom with a duckbill: 11 mm proud of the skull at the sides, 14 mm of peak in
  front whose 4.2 mm drop put the front rim at 6.97 mm above the head joint — below the brow strip's top (8.8 mm),
  so the eyebrows were hidden. Now 8.5 mm proud at the sides, a 3.6 mm visor, the front rim at 11.15 mm (2.4 mm
  above the brow) and the rim's front reach 53.75 → 43.7 mm. Triangles unchanged, coplanar sweep 0 pairs.
