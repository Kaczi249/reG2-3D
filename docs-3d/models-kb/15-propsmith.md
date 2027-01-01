# 15 — propsmith: weapons, pickups, street props, the tree

`tools/models/propsmith/` draws every non-car, non-ped model the game really uses from its sprite. Plain Python + numpy,
a few seconds for all 55; no Blender. It replaces the output of `tools/models/blender/build_{weapon,pickup,phone,
traffic_light,crane_mast,props,tree}.py`; those stay only for models the game never shows.

```
python3 tools/models/propsmith/build.py                   # -> build/propsmith, the game does not read it
python3 tools/models/propsmith/build.py --only obj_0,wpn  # some of them
python3 tools/models/propsmith/build.py --install         # -> assets/models
python3 tools/atlas/veg_atlas.py                          # the leaves (assets/atlases/veg.rgba, 512 x 512)
```

| file | models |
| --- | --- |
| `kit.py` | the tools: `plate` (bevelled outline), `turned` (lathe), `rod`, `box`, `pipe`, `write`; on `carsmith/core.py` |
| `weapons.py` | `wpn_0..10` in the hand, `obj_200..210` and `obj_218` in the street: one drawing, two finishes; `wpn_26` a cigarette between a VR player's fingers, `wpn_27` the one thrown away |
| `pickups.py` | medals `obj_228..240`, `215` dynamite, `216` jerrycan, `217` mine, `266` token, `286` skull; `10` laid mine, `138` molotov, `183` grenade and `128` rocket in the air |
| `street.py` | `0` phone; for the headset `400` the booth with an empty hook, `401` the receiver on it, `402` a link of its cord, `wpn_25` the receiver in the fist; `2` bollard, `3` cone, `53` fallen cone, `21` roadblock, `137` crane mast, `142`/`150` crusher, `170`/`255` traffic light |
| `plants.py` | `tree_0` |

## Contracts the renderer relies on

- Cells, y up, lowest point at 0, front on -z (the phone's on -x). Thrown models (138, 183) and the rocket (128) are centred on their middle.
- `frame`, `handset`, `traffic_lamp` in a material name take the sprite's colours (`ObjSlot`): use them nowhere else.
- `wpn_` / `pwr_` / `pck_` prefixes make a pickup surface; anything else gets the grime of `models.frag.glsl`.
- The two-handed weapons (1, 2, 6, 8, 9) must pass within 8 mm of the left palm; `build.py` prints the gap.
- The lit lens (255) is hung .09375 in front of the hull: the hull's own lenses end at z -.088.
- A `u` below 0 is the material's colour; the tree's cards use tiles 0 and 1 of the leaf atlas.
- `plate` raises if an outline does not triangulate: usually a bevel wider than the narrowest part.

## Which definition shows which model (`StaticPropModel`, frame3d.cpp)

3 -> `obj_3`; 53, 155 -> `obj_53`; 10, 138, 183 -> their own (138 and 183 turn end over end); 128 the rocket, nose along its flight (`AddRocketModel`). A missing
file falls back to the sprite card.

Left alone because no level, script or code path places them: bushes 11/123, `tree_1`, `tree_2`, briefcase 175, the power
generator 281, the bin 7. (The scripts do name 7 in three Industrial generators, but those are the crane reward outlets:
they start with nothing to spawn and `DO_CRANE_POWERUP` gives them a pickup type first. The cones are real: ten in `ste.gmp`.) The gang badges 287..293 are drawn as roof decals, not models.
