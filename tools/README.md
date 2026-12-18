# tools/ — helper scripts

The build entry point is [`build3d.sh`](./build3d.sh) (the only file kept at the top). Everything else is in a
folder named after what it works on:

| folder | what it is for |
| --- | --- |
| [`atlas/`](./atlas) | sprite atlases, tiles and textures: the sheets the models and the top-down view read (`build_atlases.py`), the `.rgba` conversion the port loads (`atlas_to_rgba.py`), the tile, vegetation, player and detail-art sheets (`tile_atlas.py`, `veg_atlas.py`, `player_atlas.py`, `detail_textures.py`) and the shared atlas reader `atlas.py` |
| [`cars/`](./cars) | the car sprites and the car models' specs: measuring a sprite (`spritescan.py`, `spritesections.py`, `spriterim.py`, `spritemap.py`, `carparts.py`), the roster (`vehicle_types.py`), the side profile (`vehicle_profiles.py`), the anatomy document (`car_anatomy.py`), the door art (`doors.py`), the study (`sprite_study.py`), the atlas contact sheet (`atlas_sheet.py`) and the generator `cars.py` that writes the `car_spec_*.json` and the cars' `.glb` |
| [`models/`](./models) | building and looking at the models: `build_models.py` (runs the whole pipeline with Blender), the pedestrians' generator `peds.py`, the Blender builders in [`blender/`](./models/blender) (`build_car.py`, `build_ped.py`, `build_tree.py`, `build_weapon.py`, `build_phone.py`, `build_traffic_light.py`), the offline renderers/reviewers (`modelsheet.py`, `render_model.py`, `modelviewer.py`, `pedpose.py`) |
| [`audit/`](./audit) | checks that compare the 3D view with the game's own top-down frame (they start the game binary headless): `audit_textures.py`, `audit_colour.py`, `audit_map3d.py`, `suncheck.py`, the geometry audit of the car models `audit_car_models.py`, the game's command-socket client `gameapi.py` and the `rgba_to_png.py` dump converter |
| [`repo/`](./repo) | the repository itself: `sync_upstream.py` (fetch `gta2_re` + reG2 and merge, verifying none of our changes is lost) and `upstream_report.py` (the ledger of the files we change in upstream) |

The scripts share modules across folders (`cars/*.py` import `atlas` and `vehicle_types`), so each of them starts
with a three-line prelude that puts the other folders on `sys.path` (see [`_toolpaths.py`](./_toolpaths.py)). Run
them from the repository root, e.g.:

```sh
python3 tools/models/build_models.py --atlases "../GTA2 DATA/addons/atlases"
python3 tools/audit/audit_textures.py --step 32 --out /tmp/texaudit
python3 tools/repo/upstream_report.py --check
```

Older notes and the per-tool documentation live in `docs-3d/` (paths there are updated to these folders).
