# tools/ — helper scripts

The one build script is [`build.sh`](./build.sh): `tools/build.sh [linux|linux-portable|windows|android|all]`, trees in
`build/build-<target>`, output in `release/release-<target>`; `--help` lists the options (`--clean`, `--target`,
`--build-dir`, `--cmake-dir`). It is a POSIX shell script: on a Windows host run it from Git Bash
(`"C:\Program Files\Git\bin\sh.exe" tools/build.sh windows`), with `cmake`/`ninja` from `pip`; the llvm-mingw
toolchain lives in `build/tools/llvm-mingw-<host>` (`linux`/`win`) and is unpacked on demand from `build/tools/dl`
(see `docs-3d/REFERENCE-3D.md`, "building a release"). The same checkout builds on both systems; VS Code picks the
right host preset from [`port/CMakePresets.json`](../port/CMakePresets.json).
Everything else is in a folder named after what it works on:

| folder | what it is for |
| --- | --- |
| [`atlas/`](./atlas) | sprite atlases, tiles and textures: the sheets the models and tools read (`build_atlases.py`), the `.rgba` conversion the port loads (`atlas_to_rgba.py`), the tile, vegetation, player and detail-art sheets (`tile_atlas.py`, `veg_atlas.py`, `player_atlas.py`, `detail_textures.py`, `tile_relief_sheet.py` — contact sheets from `REG2_3D_DUMPBUMP`), the reference atlases of the pedestrians, weapons and vehicles (`ped_atlas.py`, `weapon_atlas.py`, `car_atlas.py` — four vehicle atlases from the style file: every car in its default paint, the paint variants, the door-opening frames and the damage frames) and the shared atlas reader `atlas.py` |
| [`cars/`](./cars) | the car sprites and the car models' specs: measuring a sprite (`spritescan.py` — scan/sections/rim/doors, with `sprite_study.py` for the study), the rebuilt pixel analysis (`spriteanalysis.py` — paint-model palette and the component lamp recogniser), the roster (`vehicle_types.py`), pixel parts (`carparts.py`) and `cars.py` that writes `car_spec_*.json` and `cars.json` (`--dump-spec`; the models are built from the specs by `models/carsmith`) |
| [`fonts/`](./fonts) | fonts: `sty_to_ttf.py` reconstructs TrueType `.ttf` fonts from the game's `.sty` bitmap fonts (each glyph's ink traced on the pixel lattice, stair steps simplified and corners rounded — `--corners`, `--simplify`, `--corners 0` gives pixel squares; the cell widths as advances, the game's extended character map as cmap; the faces ship in `assets/fonts/` since turn 550; `--install` writes them into `<style folder>/fonts/` where the game draws the style's glyphs from them; the engine writes the same faces itself when no file is installed, see REFERENCE-3D turn 520) |
| [`models/`](./models) | building and looking at the models: `build_models.py` (runs the whole pipeline with Blender), the pedestrians' generator `peds.py`, the car builder [`carsmith/`](./models/carsmith) (plain Python + numpy, docs-3d/models-kb/14-carsmith.md), the Blender builders of everything else in [`blender/`](./models/blender) (`build_ped.py`, `build_tree.py`, `build_weapon.py`, `build_phone.py`, `build_traffic_light.py`, `build_crane_mast.py`, `build_props.py`), the passes over the finished pedestrians, in this order: `pedslim.py` (triangles) and `pedshoulders.py` (the weights of the shoulders, once a file), the offline renderers/reviewers (`modelsheet.py`, `render_model.py`, `modelviewer.py`, `pedpose.py`) |
| [`editor3d/`](./editor3d) | the standalone 3D map editor: `mapeditor3d.py` is a PySide6 + QtOpenGL desktop app (no server, no web page) — a free-camera view of the map read straight from `<map>.gmp` (`gmpfile.py`), tiles from an atlas composed straight from the style's `.sty` (`TILE`+`PALX`+`PPAL`, cached per style; the game's `REG2_3D_TILEATLAS` dump is only a fallback), frustum-culled chunks, desktop GL, face picking, eyedropper, multi-select, rotate / mirror / copy / paste, a tile from the ceiling or the smart heuristic, the lid underside (flat bridges seen from below) and the slanted face of a diagonal wall, spawn markers, a model viewer for `assets/models/*.glb`, and a „Braki” work list of the faces the top-down picture never draws (tile 0, lid undersides, faces under a higher lid) with `N` to walk them, `H`/`G` view filters and a fill pass that only touches those, a bucket fill (`B`) over a whole wall run or deck, a strip of recently used tiles and gap markers (`M`) in the view; painting a face writes an English CSV row `x,y,level,face,tile,rotation,flip,slope,kind,source` to `facefills_<map>.csv` beside the map data: a correction laid over the faces the game finds by itself (`port/3D/face_fill.cpp`; the editor shows both, and a face removed here is a row with tile 0). The game reads it at runtime by column name (`REG2_3D_EDITS`; `slope=ramp` for a ramp block's face; older `edits3d_<map>.csv` files still read), never the `.gmp`/`.sty` themselves. `autofill.py --out <dir>` runs the game's rule in Python (`auto_fill`) over every `*.gmp` in the data folder, to compare it with the game's own answer (`REG2_3D_FILLDUMP`) |
| [`audit/`](./audit) | checks that compare the 3D view with the game's own top-down frame (they start the game binary headless): `audit_textures.py`, `audit_colour.py`, `audit_map3d.py`, `audit_undersides.py`, `suncheck.py`, the joint ranges of posed bodies `jointcheck.py`, a recorded game against its replay `replaycheck.py`, the car model geometry audits `audit_car_models.py` and `carcheck.py`, the game's command-socket client `gameapi.py` and the `rgba_to_png.py` dump converter; `audit_map_loader.py` compares the base map loader (`.gmp`/`.sty`) with the original gta2_re tree function by function and the editor's reader with the game's own block table (`REG2_3D_BLOCKDUMP`) |
| [`repo/`](./repo) | the repository itself: `setup_checkout.sh` (local git config for a fresh clone: remotes + hook), `sync_upstream.py` (fetch `gta2_re` + reG2 and merge, verifying none of our changes is lost), `upstream_report.py` (the ledger of the files we change in upstream), `rat_watch.py` (watches the rat and gta2-frontend-fix repos for changes in the fragments we implemented — `rat_watch.state`, `frontendfix_watch.state`) and `git-hooks/post-commit` (auto-push, enabled with `git config core.hooksPath tools/repo/git-hooks`) |
| [`specs/`](./specs) | the measurements the model builders read: `cars/` (`car_spec_NNN.json`, `cars.json`, `doors.json`, `car_anatomy.json`) and `peds/ped_spec.json`; not shipped |
| [`testmap/`](./testmap) | the synthetic test levels: `make_testmap.py` writes the element gallery, `make_testcity.py` a small island town with traffic, `make_archipelago.py` districts of the three original cities on islands joined by bridges, with a style of its own (needs numpy); `check_map.py` checks a map's traffic, things and junction graph (the two towns run it on themselves); `run_testmap.py --map gallery\|city\|archipelago` drives the game through one, `--play` opens it to play |
| [`android/`](./android) | `android-sign.sh` (the signing key, signing an APK) and `android-build-dir.gradle` (Gradle's build tree goes to `build/build-android`) |
| [`vulkan/`](./vulkan) | the CMake scripts that embed the shared GLSL and the Vulkan SPIR-V shaders into C++ headers (`text-to-header.cmake`, `spv-to-header.cmake`) |

`assets/` holds only what the game loads (`port/stage_assets.cmake` copies it into a build). What a script reads or
draws for people to look at lies beside it: `models/blender/src` (the scanned pedestrian), `models/hero/glb`,
`atlas/player-atlas`, `atlas/relief`. The scripts share modules
across folders (`cars/*.py` import `atlas` and `vehicle_types`), so each of them starts with a prelude that puts the
other folders on `sys.path` (see [`_toolpaths.py`](./_toolpaths.py)). Run them from the repository root, e.g.:

```sh
python3 tools/models/build_models.py --atlases "<folder with car_body.json>"   # rebuild specs + all models
python3 tools/models/modelviewer.py                                            # models in the browser (no PySide6 needed): assets/models, sprites: reG2 data
python3 tools/models/carsmith/lacquer.py --sheets /tmp/reg2-livery            # the cars' paint for the viewer
python3 tools/models/modelviewer.py --livery /tmp/reg2-livery                 # the viewer with the livery (L toggles)
python3 tools/audit/audit_textures.py --step 32 --out /tmp/texaudit
python3 tools/repo/upstream_report.py --check
```

The repository carries no GTA2 game data and does not assume a `GTA2 DATA` folder next to it. On first start the
game asks for the game folder/installer and installs the data into its own per-user folder (`~/.local/share/reG2-3D/data`
on Linux, `%APPDATA%\reG2-3D\data` on Windows, `~/Library/Application Support/reG2-3D/data` on macOS). The tools resolve
the same place from `$GTA2_DIR`, `$RECOMPLAUNCHER_DATA` or the per-user folder (`tools/_gamedata.py`); pass
`--data`/`--atlases` for an explicit path. Older notes and the per-tool documentation live in `docs-3d/` (paths there
are updated to these folders).
