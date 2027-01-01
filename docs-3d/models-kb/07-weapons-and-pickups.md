# 07 — Weapons, pickups and powerups

Two Blender scripts produce everything that spins on the street or sits in a hand:

* `tools/models/blender/build_weapon.py` → `assets/models/weapons/wpn_0..10.glb` **and** their street pickups
  `assets/models/objects/obj_200..210.glb` (+ `obj_218.glb`, the car SMG);
* `tools/models/blender/build_pickup.py` → the things with no hand shape: car weapons `obj_215..217.glb`, the 13
  powerup medals `obj_228..240.glb`, the briefcase `obj_175.glb`.

```sh
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_weapon.py [-- out_dir]
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_pickup.py [-- out_dir]
```

`build_models.py` does **not** run these two — run them by hand and copy the `.glb`s the same way.

## 1. Hand weapons (`wpn_<n>.glb`)

| `n` | `weapon_type` | weapon |
| ---: | --- | --- |
| 0 | pistol | user_085 |
| 1 | smg (compact machine pistol) | user_086 |
| 2 | rocket launcher | user_087 |
| 3 | shocker | user_088 |
| 4 | molotov | user_089 |
| 5 | grenade | user_090 |
| 6 | shotgun | user_091 |
| 7 | electro baton | user_092 |
| 8 | flamethrower | user_093 |
| 9 | silenced smg | user_094 |
| 10 | dual pistol | user_095 |

(the `user_085..095` sprites in the atlas are the HUD icons the shapes are measured from — and the reference in
`weapon_sheet.py --atlas`.)

### The rest-pose frame (the whole contract)

- Every weapon is authored in the **pedestrian rig's rest-pose frame** (`build_ped.py`): x lateral with the ped's
  left on +x, y up, front on −z. The right hand bone `Hand.R` rests at `(-0.062, 0.1799, 0)`; the fist hangs from
  y = 0.150 to 0.180.
- `HX = -0.062`, `HY = 0.164`, `HZ = 0.0`: the grip of every weapon is centred around this fist; `BZ = HZ - 0.006`
  — the bore rides above the hand, not through it.
- The barrel points **down along the hanging arm (−y)**; the gun's top (sights) faces −z, so it comes up facing
  the sky when the arm rises (the renderer draws the weapon with the hand bone's own skinning matrix
  `uAttachMatrix`).
- **`SCALE = 0.72`** (design space → life size, about the fist); the design space is the icon's pixels at its own
  mm/px (a weapon read at that scale came out life-size for a 4.2 m man — the icons are drawn oversized).
- **`PED_LIFT = 0.0196`** is added to every vertex after the scale (same lift as the ped: `ground_lift`), so the
  grip stays in the lifted fist.
- **`SUPPORT = (HX + 0.006, HY - 0.058, HZ + 0.008)`** — where the left hand holds a two-handed weapon (5.8 cm down
  the barrel from the fist, a little under the bore; 4.2 cm once scaled). `finish()` checks the distance from the
  palm's `SUPPORT_POSED_LIFTED` point to the nearest triangle — a gap > 8 mm prints
  `!! … the left palm's SUPPORT point is … mm from the gun` (a palm holding air). Every two-handed weapon
  (`wpn_1, 2, 6, 8, 9, 10`) carries the magazine/pump/fore-grip at this same point, because the renderer holds all of
  them with one solved pair of arm poses (`kTwoHandCarry` / `kTwoHandAim`).
- The two thrown weapons `wpn_4` (molotov) and `wpn_5` (grenade) stand across the fist: their up axis is -z (past the
  thumb), leant a little towards -y (`THROWN_FIST`, `THROWN_LEAN` in `propsmith/weapons.py`, which builds the shipped
  weapon files; turn 1041).
- A gun with its magazine out is a file of its own, numbered 30 higher (`OPEN` in `propsmith/weapons.py`). The place of the
  well is repeated in `WellOf` (`port/vr/vr_logic.cpp`): whoever moves a well in the drawing changes it there too (turn 1136).

### Geometry and budget

- **`BUDGET = 2400`** triangles a weapon (was 700 → 900 at t738 → 2400 at t831: rounded sections, 2-step fillets,
  pins, serrations, ports). Current totals: 11 models, 14 920 tris, max `wpn_2` 1 860; `wpn_0` 1 224, `wpn_1` 1 656,
  `wpn_10` 1 436. `finish()` prints `!!` over budget.
- Everything is a **closed solid**: `tube(stations, material, sides=8, cap=(True, True), smooth=True)` caps both
  ends by default and splits a ring at creases over 35°; `profile_x(profile, material, …)` plates are closed
  slabs (auto-inset limited to 30 % of the thinnest point, `_outline_offset` / `_outline_min_thickness`);
  `bore(...)` is a dark inset disc; `coil(y0, y1, r_core, r_peak, material, bumps=3, sides=8, …)` is a wavy tube
  (not stacked rings).
- Helpers: `plain_box`, `slab` (chamfered/rounded), `bevel_box`, `tube`, `coil`, `wedge`, `wedge_z`, `prism_z`,
  `profile_x`, `flank`, `trigger_guard`, `trigger`, `weapon_frame`, `magazine_hanging`, `sights`, `pin`, `bore`,
  `ball`, `torus`, `make_materials`, `part(kind)` (counts triangles per part: `PARTS`, warns when `profile`/`coil`
  eat > 60 %), `start(names)`, `reset()`, `finish(bm, names, name, out_glb, dim)`.
- `finish()`: `recalc_face_normals` per shell (so winding is right from every side), triangulate n-gons
  (`EAR_CLIP`), export the pickup of the same weapon (§2), then scale by `SCALE` about the fist, add `PED_LIFT`,
  export `GLB` with `export_yup=True, export_apply=True, export_animations=False`, report unused material slots
  and the budget.
- Materials (`BASE_COLOUR`, `ROUGHNESS`, `METALLIC`): `wpn_metal` (bright steel), `wpn_blued` (blued steel),
  `wpn_dark`, `wpn_grip`, `wpn_wood`, `wpn_brass`, `wpn_bottle`, `wpn_rag`, `wpn_flame`, `wpn_coil`, `wpn_grenade`,
  `wpn_tank`, `wpn_hose`, `wpn_label`, `wpn_orange` / `wpn_orange_light` (the car SMG pickup).
- Readability under the GTA2 camera (review 9): the silhouette is what has to read at arm's length; the top
  surface (−z) and width (x) are what the camera sees. `wpn_blued` was lightened to (0.11, 0.12, 0.145) and
  `wpn_metal` to (0.32, 0.34, 0.37) so the gun is not a black strip.
- Weapon-specific rules that came from measured fixes: `wpn_6` the pump fore-end, trigger and guard must touch the
  receiver (a 4 mm gap = levitating wooden pump — t738/shift6); `wpn_2` both scope bells closed onto the tube, no
  coplanar back caps; `wpn_8` the whole gun lifted 21 mm in a `DESIGN_Z`-style coordinate shift (grip was through the
  thumb) and the fore-grip shortened to the `SUPPORT` point; `wpn_10` compensator ports inset; `wpn_0` ejection port
  on the top/side of the slide (they were buried inside the slide); `wpn_5` the pull ring is a torus; `wpn_9` the
  suppressor ring closed; `wpn_3`/`wpn_7` coils glow (`wpn_coil`); `wpn_4` rag/flame glow (`wpn_flame`).

## 2. Street pickups of the hand weapons (`obj_200..210`, `obj_218`)

`export_pickup(bm_src, names, name, weapon, object_idx, px, remap)` writes
`assets/models/objects/obj_<200+weapon_type>.glb` from the **same geometry**, before the hand scaling:

- **Frame**: `(x, -z, y)` — a pure +90° turn about x, so the gun's top is +y and the muzzle −z (a pickup spun about
  the vertical axis must show its flank, not its top); then **`PICKUP_PITCH = 25°`** (nose up) and
  **`PICKUP_ROLL = 18°`**; centred in x/z, lowest point on y = 0 (the renderer hovers and spins it about the
  vertical axis).
- **Size**: scaled to the `code_obj1` sprite's own longest side in cells:
  `pickup_cells(px) = 0.30 + (px/64 − 0.42) × 0.55` (turn 745; px = `PICKUP_PX` = 16..46) → **0.206 .. 0.464 cells**
  (was `0.40 + … × 0.70` → 0.281..0.609, too big).
- **Colour**: the originals' pickup icons are green whatever the gun is — `pickup_green(names)` remaps every
  material to the shade of `pck_g_dark / pck_g_mid / pck_g_light / pck_g_bright` matching its own brightness;
  `PICKUP_KEEP = ("flame", "coil")` keep their glow colour (the sprite's orange flame tip and cyan coil).
  The gun **in the hand** keeps its own materials (not green).
- `obj_218.glb` (car SMG, `weapon_type 18`) is the SMG in the car-weapon brass: `{"wpn_blued": "wpn_orange",
  "wpn_metal": "wpn_orange_light"}`.
- Object numbers are the game's own object-definition indices (`Source/ObjectDefinitions.cpp`), so the renderer
  finds them with `FindObject(objectIdx)`.

## 3. Car weapons and powerup medals (`build_pickup.py`)

| output | what |
| --- | --- |
| `obj_215.glb` | car_bomb — dynamite bundle, two black straps, clock module, coloured wires |
| `obj_216.glb` | oil_stain — oil canister (slab with chamfer, olive gold, label, bow handle, angled cap) |
| `obj_217.glb` | car_mines — anti-tank mine (12/16-gon, conical armour, pressure plate, bright cross, 4 bolts) |
| `obj_228..240.glb` | 13 powerup medals, 0..12: Multiplier_0, ExtraLife_1, Health_2, Armor_3, JailCard_4, CopBribe_5, Invulnerability_6, DoubleDamage_7, FastReload_8, Electrofingers_9, Respect_10, Invisibility_11, InstantGang_12 |
| `obj_175.glb` | briefcase (code_obj1 10..14, animated_2, five turning frames) |

- **Space**: x lateral, y up, z depth (front −z), origin centred in x/z, lowest point on y = 0, in cells.
- **Medal base** (`medal_base`): 16-gon disc, `MEDAL_R = 0.230` (0.47 cells across — 30 px of sprite art), `MEDAL_H =
  0.050` thick (0.10 cells), bevel-risen rim; raised emblem both sides between `EMB_Z0 = 0.040` and `EMB_Z1 = 0.064`
  (each of the 13 emblems is its own `_emb()` using `emblem`/`prism_xy`/`bar`/`lathe`/`cyl`/`sphere`/`torus_xy`).
- Helpers: `box`, `slab`, `bar`, `prism_xy`, `cyl`, `lathe`, `sphere`, `torus_xy`, `mirror_z`, `emblem`, `make_materials`,
  `start(names)`, `finish(names, name, path, size_cells)`.
- Materials: `pwr_*` (gold, gold_dark, orange, orange_dark, orange_light, red, red_light, cyan, cyan_light, green,
  green_light, purple, lime, navy, blue_light, light, dark, steel, glow, glow_cyan) and `pck_*` (red, dark, steel,
  light, olive, olive_light, brass, wire_red, wire_green, plus the briefcase's `pck_brief`, `pck_brief_light`).
  `ROUGHNESS` / `METALLIC` dictionaries give the metals their own values.
- The letter placeholders (objects 211..214, 219..227, 241..244) are **not modelled**: the renderer keeps the
  `code_obj1` sprite card for them.

## 4. Runtime support (`port/3D/models3d_draw.cpp`, `frame3d.cpp`)

- The loader tags `wpn_*` as `mKind = 6`; `frame3d.cpp` passes `weapon_type` as `weaponModel`.
- **A non-hand weapon is empty-handed**: `weaponModel = type` only for `type <= dual_pistol`; car weapons 15..18
  (and anything else) get `weaponModel = -1`, `weapon = 0.0f`.
- `PickupMaterials()` (names starting `wpn_`/`pwr_`/`pck_`), `PickupSpec()` (spec/shininess), `PickupGlow()` (flame
  warm, coil cold blue-white, `pwr_glow*` own colour), `PickupSelfLit()` (0.70 glowing, 0.32 gold/brass/orange/light,
  0.28 rest; `pck_g` 0.44). The same table is applied to the hand weapon loop, which uploads `uSelfLit`/`uGlow`/
  `uGlowColour` per mesh and resets them afterwards — so the molotov's rag and the shocker's coil light up in the
  fist too.
- **Pickups on the street**: `IsModelledPickup()` = 200..210, 215..218, 228..240 → `StaticPropKind::kPropPickup`,
  `StaticPropModel` → `FindObject`; spun through the game's own animation phase (8 frames = one turn) and hovered
  `0.025 + 0.03` cells on a per-object-offset sine. A missing `.glb` falls back to the sprite card.
- **Hands**: the weapon is drawn with the hand bone's skinning matrix. `WeaponMuzzlePoint` = centre of the furthest
  vertices along −Y (cached per model) → shot flash / smoke / casings start at the muzzle (`PedMuzzle`).
- **Hold poses** (solved in `JointPose`, mirrored in `pedpose.py`): `kTwoHandCarry`, `kTwoHandAim` (support point,
  barrel level, cant), `kTwoHandRest` (t803: two-handed weapon lowered at rest), `kWeaponMotion[11][3]` per weapon
  (rest swing, run fold, aim sway), recoil scaled per weapon type (shotgun ×1.30, rocket ×1.50, others ×1.0, rapid
  guns 0.45; clamp 1.4), the pistol one-handed hold and the smoke hold `kSmoke`.
- **Dual pistol** (`wpn_10`): the left copy is the same model mirrored by the renderer (`pairedAttach`) — watch the
  winding when a pass culls backfaces.

### The lit parts and the concept art (item 46c)

The shipped `wpn_*.glb` and `obj_200..210` are built by `tools/models/propsmith/weapons.py` ([15-propsmith.md](15-propsmith.md)),
not by `build_weapon.py`. Build to a scratch folder and look before installing:
`python3 tools/models/propsmith/build.py --only wpn,obj_202,obj_203,obj_207 --out <dir>`, then
`weapon_sheet.py --models <dir>/weapons --weapons 3,7,2`.

- In the concept render sheet (`02-renders/ConceptArt-GTA2-Weapons.png`) only the ElectroGun is teal, and the teal is
  its own lamps' light on dark steel: lit pixels average (31, 170, 199). The pistol and the machine guns are dark
  olive steel with walnut grips and no cyan. So no receiver was repainted. Since turn 1122 the grips and the shotgun's
  pump are that walnut (`WOOD`, `wpn_wood`, 84, 53, 32, with the wood tile; the grips' ribs `CHECK` 96, 66, 42). The steel
  stays neutral: a weapon in the hand is not green. The baton's and the silenced gun's rings stay rubber (`GRIP`).
- `wpn_coil` is that cyan now, (48, 196, 240), was lavender (176, 196, 255); `PickupGlow()` tints the coil's glow
  (0.28, 0.84, 1.00), was blue-white (0.62, 0.86, 1.00). This shows on the shocker, the baton, the launcher's scope
  lens and their street pickups.
- The shocker (`wpn_3`, `obj_203`) has the art's lamps: a row of four on the round rear end and a strip along the
  lower frame, both `wpn_coil`. The art's lightning-bolt panel is not there: the icon has the open coil cage in
  that place and the icon's shape is kept.
- `Gun.spark()` ends in a small lit tip (`wpn_coil`), on the shocker and the baton. The muzzle point moves 0.1 icon
  pixel. The blue light of a shot was there already: `PortLights` gives every electric arc a light (`kElectric`).
- `tools/atlas/weapon_textures.py` still paints the coil tile from the old lavender; the tile is laid on as a
  difference from its own mean, so the colour in the game is the material's. `wpn_3` 5 736 -> 6 524 triangles,
  `wpn_7` 3 804 -> 3 864.

### Sights (turn 1144)

Every gun in `propsmith/weapons.py` has sights on one line, parallel to the barrel. `SIGHTS` holds its row and the column of the rear sight; `sight_point` turns them into the
file's measure. **`SightsOf` in `port/3D/models3d_draw.cpp` repeats these numbers: whoever moves a sight changes both.**

| gun | rear | front |
| --- | --- | --- |
| pistol, paired pistols, flamethrower | notch with two green dots (`notch`) | post with a red bead (`post`) |
| shocker | the same, cyan (`COIL`) | the same, cyan |
| SMG, silenced SMG | notch (`notch`), as on the pistol (turn 1155) | post with a dot |
| shotgun | wide ring | tall post on the barrel clamp |
| launcher | open tube with a lit cross, a range scale and a red dot | none |

- The marks are `wpn_sight_green` and `wpn_sight_red`. `PickupGlow` lights every material with `sight` in its name steadily in its own colour, so they are seen at night.
- The notch is 2.3 pixels wide and the post 1: a narrower notch leaves no light at the sides of the post at arm's length.
- Nothing of the gun may stand above the line between the eye and the front sight: the flamethrower's hose sets the height of its sights.
- The feet of the rings are `DARK`: blued steel there shone white towards the eye.
- The cap at the rear of the receiver is what a player sees most: a stepped rim, the slotted end of the bolt, two screws. Finger grooves round it, matt ribs along the top, a
  cocking handle on the SMGs and an ejection port on the pistols are new as well. The guns have 6 400 to 10 400 triangles.

## 5. Checks and sheets

```sh
python3 tools/models/weapon_sheet.py --out /tmp/weapons.png                     # side, top, 3/4 of every wpn_N
python3 tools/models/weapon_sheet.py --atlas /tmp/gta2-atlas --out /tmp/weapons.png   # + the HUD icons
python3 tools/models/weapon_sheet.py --weapons 0,10 --size 360 --out /tmp/two.png
python3 tools/models/weapon_sheet.py --pickups --out /tmp/pickups.png --atlas /tmp/gta2-atlas   # 8 yaws vs the 8 code_obj1 frames
python3 tools/models/modelsheet.py --models assets/models --out /tmp/sheet --only wpn_1
```

`weapon_sheet.py` renders through `modelsheet.py`'s software rasteriser with a gamma `c ** 0.55` and vertex normals
(so the smooth tubes shade and dark materials do not merge: the old `max(0.24, c*3)` flattened `wpn_dark`,
`wpn_grip`, `wpn_hose` into the same grey); `--atlas <REG2_3D_DUMPATLAS folder>` adds the sprite rows; `--pickups`
renders every pickup at one `--cellpx` scale with the eight `code_obj1` frames over the model at eight 45° yaws.
`modelsheet.py` itself reports per model: open edges, inverted winding, degenerate triangles — t742 measured
**open 0 / inverted 0 / degenerate 0** on all eleven `wpn_*.glb`; the weapons' closed-solid rule is "`edges_used_once
== 0`".

In-game previews: `REG2_3D_TESTWEAPON=<1|2|3>` with `REG2_3D_TESTMODEL=<ped>`, `REG2_3D_TESTWEAPONMODEL=<0..10>`
(which model), `REG2_3D_TESTMUZZLE=1` (flash at the recorded muzzle), `REG2_3D_GIVEWEAPON=<type>`.

## 6. Lessons that cost time

- **Don't draw a hand weapon as a street pickup**: its pivot is the fist, not the centre, its barrel points down −y
  and its top −z; without `export_pickup`'s rotation it would stand on its muzzle / spin in a circle.
- **Close every tube and triangulate n-gons in the builder** (`EAR_CLIP`): the exporter fanned n-gon caps against
  their own normal; the street pickup is seen from every side and in culled passes.
- **Crease-split rings at an abrupt radius change** (35°): smoothing across a collar produced "balloon" shading.
- **A solid must be solid**: a `cap=(False, False)` ring floating 0.3–2.6 mm over the body is a hole from the 3/4
  view and z-fights; put it in the tube's own station list.
- **`inset` must be ≤ 30 % of the thinnest part of a profile**: a 0.5 mm inset on a 0.8–1.1 mm spoon folded the
  polygon inside-out.
- **The support point is part of the contract**: moving a grip/fore-end without re-checking `SUPPORT_POSED` leaves
  the left palm holding air (the check in `finish()` catches it) — and the hold tables in C++/`pedpose.py` are
  solved against it.
- **Don't make the pickup smaller than the sprite**: the icon size in cells (`code_obj1`) is the reference; the
  in-world scale is `pickup_cells` and the hover/spin comes from the game's own phase.
- **Keep glow in a name**: the renderer's pickup table glows materials whose name holds `flame`, `coil`,
  `pwr_glow*` — a renamed glowing material stops glowing.
