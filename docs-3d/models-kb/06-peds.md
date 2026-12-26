# 06 — Pedestrians

The peds are one `.glb` per body build that carries **every look at once**: 8 face shapes, 10 hair cuts, 4 beards per
face, and every garment layer as its own material. The renderer picks the variant and the outfit bits per instance
(`ped_looks.hpp`, `PedWears` in `models3d_draw.cpp`) and colours the materials from the ped's own 2D sprite palette.

Files:

| file | role |
| --- | --- |
| `tools/models/peds.py` | the rig: 47 bones, rest pose, the three builds, the glTF writer of the *simple* body; `--dump-spec <ped_spec.json>` |
| `assets/specs/peds/ped_spec.json` | rest pose, bones, parents, builds, `ground_lift` (written by `peds.py --dump-spec`) |
| `tools/models/blender/build_ped.py` | the real model: body, head, hair, beard, hands, boots, clothes; run inside Blender |
| `tools/models/pedpose.py` | poses the skinned model with the renderer's own joint maths to PNG strips (no game, no window) |
| `assets/models/peds/ped_000.glb`, `ped_158.glb`, `ped_316.glb` | the three builds (60 989 triangles each, 106 materials) |
| `port/3D/ped_looks.hpp`, `port/3D/models3d_draw.cpp` | palette slots, outfit bits, `PedWears`, `PedSlot`, `JointPose`, `JointAnim`, `ProneAnim`, … |
| `assets/atlases/ped_*.rgba` | the tiling detail textures (`tools/atlas/detail_textures.py`: skin, cloth, hair, leather) |

## 1. Rig and builds

- **47 bones** (`tools/models/peds.py` `BONES`, `assert len(BONES) == 47`): **27 body** bones + **20 fingers**
  (4 fingers × 2 bones + 2 thumb bones, per hand, `_finger_bones`). The shader skinning palette takes `uBones[48]`.
  Body: `Root, Pelvis, Spine, Spine2, Spine3, Chest, Neck, Neck2, Head`, `Shoulder/UpperArm/ForeArm/Hand .L/.R`,
  `Hip/Thigh/Calf/Foot/Toe .L/.R`.
- Bone names are the renderer's API — `JointPose` / `JointAnim` / `ProneAnim` in `models3d_draw.cpp` address them
  by name and `pedpose.py` mirrors the maths. Renaming a bone breaks the game's animation.
- **Three builds** (`ped_spec.json` `builds`): 0 = slim (`girth 0.95`, `height_scale 1.00`, `ped_000`), 1 = broad
  (1.05 / 0.97, `ped_158`), 2 = cop (1.00 / 1.03, `ped_316`). Height `HEIGHT = 0.422` model units.
- **`ground_lift = 0.0196`**: the sole sits 19.6 mm below the origin in the un-lifted model; the builder adds the
  lift to every vertex and bone so a body stands with its soles on y = 0 (and `build_weapon.py` adds the same
  `PED_LIFT` so the grip stays in the fist). Added after the UV pass; the builder warns if the lowest vertex is not
  within 0.6 mm of y = 0.
- **Fingers**: the hand is modelled **closed round a weapon's grip** (grip channel `|x| 0.0584..0.0656`,
  `y 0.154..0.170`, `z −0.002..0.014`); the finger bones sit on that curl; the renderer opens them by rotating the
  proximal/distal bones about z (the thumb about x). `JointPose`/`pedpose` open with `THUMB_OPEN_PROX 0.35`,
  `THUMB_OPEN_DIST 0.25` (about x), `THUMB_OPPOSE 0.42` (about z). `FINGERS` = Index 0.97/0.98, Middle 1.00/1.00,
  Ring 0.93/0.95, Little 0.80/0.88 (length/thickness scales); `FINGER_OPEN` index 1.00, middle 0.94, ring 0.84,
  little 0.70.

## 2. What is in the model (`build_ped.py`)

`MATERIALS` is the list of 104 names (101 appear in the exported GLB; `ped_shoes`, `ped_sleeve`, `ped_lip` are
list placeholders), everything else is keyed on the name:

- **Base**: `ped_shirt`, `ped_pants`, `ped_skin`, `ped_hair`, `ped_eye`, `ped_iris`, `ped_pupil`, `ped_lip`,
  `ped_buckle`, `ped_sole`, `ped_seam_f0..7`.
- **Faces 0..7** (`FACE_SHAPES`): 0..2 authored, 3..7 `blend_face(a, b, t, nose_len, nose_w_mul, mouth_mul)` mixes
  of the authored rings/nose/mouth. Materials per face: `ped_skin_f0..7`, `ped_lip_f0..7`, `ped_seam_f0..7`, and the
  beards `ped_beard_1..4_f0..7` (per face since t796).
- **Hair 0..9** (`ped_hair_0..9`): 0 short, 1 long, 2 cap, 3 buzz cut, 4 afro, 5 ponytail, 6 mohawk, 7 watch cap
  (beanie), 8 mop, 9 receding (the hero's cut; the player's default: hair 9, beard 4, face 1).
- **Beards 0..4**: 0 shaved, 1 moustache, 2 goatee, 3 full beard, 4 stubble.
- **Outfit layers** (each its own material; the renderer draws the layer the look's outfit bit names, see the table
  in [README-3D.md](../README-3D.md) "Ped clothing: layers and looks"): `ped_sleeve_long`, `ped_sleeve_short`,
  `ped_skin_arm`, `ped_sleeve_jacket`, `ped_sleeve_rolled`, `ped_jacket`, `ped_zip`, `ped_vest`, `ped_vest_strap`,
  `ped_vest_pouch`, `ped_collar`, `ped_placket`, `ped_button`, `ped_collar_crew`, `ped_watch`, `ped_watch_face`,
  `ped_belt`, `ped_pouch`, `ped_holster`, `ped_gloves`, `ped_shoes_low`, `ped_shoes_boot`, `ped_pants_pocket`,
  `ped_helmet`, `ped_cig`, `ped_ember`.
- The player's default look (block 158, look 25) is the leather-jacket look: `kPedJacket | kPedRolledSleeves |
  kPedDutyBelt | kPedBoots | kPedCargoPants | kPedWatch | kPedAuthoredColours` with `kPlayerColours`.
- The helmet hides the hair cuts (their shells would come through the dome); the brows stay.
- **Mannequin layer** (`ped_mannequin`, turn 934; waist t935; silhouette and face t938): the NEKKID cheat's look
  (remap 26, `kPedMannequin`) — the **base character body**, clothes to be laid over it separately. A copy of the
  body geometry in neutral plastic — torso (`ped_shirt`), hips (`ped_pants`, the trouser shell only up to the shirt
  hem, no waistband), legs (`ped_pants`, without the ankle hems), arms (the **long sleeve's own arm loft** — the
  fuller deltoid and forearm; the bare `ped_skin_arm` is the 0.84 copy cut to fit under sleeves), neck, cranium,
  ears, hands and eyelids (`ped_skin`), smooth face shape 0 with its nose (`ped_skin_f0`) — and its own face
  detail: eyeballs `ped_mannequin_eye`, irises/pupils `ped_mannequin_iris`, brows/lashes `ped_mannequin_brow`,
  lips/nostrils/mouth seam `ped_mannequin_lip`; plus built-in bare feet and armpit webbing below.
  Built at the end of `build_ped.py` (before the UV pass) by copying the faces of those materials onto new verts
  that keep the source points and weights (shared per source vert), with the cranium/face seam ring given the
  same averaged normal in `seam_normals()`. `PedWears` draws it alone: `kPedMannequin` hides every other ped part
  (the other ped_mannequin_* names match the same `has("ped_mannequin")` check; `PedSlot` keeps them at -1, so they
  take the file's own shades). Turn 938 additions:
  - **no waistband** (t935): the trouser shell is copied only up to the shirt's hem ring
    (`MANNEQUIN_WAIST_Y = pelvis + 0.012`) — its waistband rows dropped — and the shirt's hem ring is moved onto that
    last kept row, point for point (`trouser_section(-a, ...)`), with the hips' weights (`trouser_bone`) and a shared
    averaged normal in `seam_normals()`;
  - **slimmer hips**: the lower-body copies (shell rows + legs) are scaled horizontally about the centre line by
    `_mannequin_slim(y)` (1.0 at the waist ring down to `MANNEQUIN_SLIM = 0.86` 6 mm below, so hips peak 0.042
    half width against the 0.046 chest; before 0.048), and the legs get an extra 4.5 % pull-in over their top 25 mm
    (`_mannequin_leg(y)`) — the thigh top otherwise pokes through the 14-gon hip shell as a sliver;
  - **armpit webbing**: a vertical fillet (`_MQ_ARMPIT_ROWS`) filling the gap between the torso's flank and the arm's
    inner side from the shoulder down to the armpit fold (8 rows, 10 sides, `torso_section` / `_mannequin_arm_ring`
    quote both surfaces, weights blend torso→arm across the width, shared normals on the waist ring too);
  - **bare feet**: a loft along each foot (heel → toe, 9 stations, 14 sides, underside on `-ground_lift`) with the
    instep swallowing the leg's open bottom ring, plus five toe spheres (big toe inboard);
  - **face detail** materials as above.

Key builders inside `build_ped.py`: `body`, `loft`, `hood`, `box`, `sphere`, `trouser_shell`, `thigh_radius`,
`torso_section`, `CRANIUM`, `FACE_SHAPES`, `build_face`, `build_cranium`, `sculpt_offset`, `skull_at`, `skull_front`,
`nose_shell`, `hair_cap`, `hair_flow`, `hair_tuft`, `hair_lock`, `hair_blob`, `hair_crest`, `hairline`,
`hairline_curve`, `rows_with_rings`, `face_hair_shell`, `beard_angle`, `cheek_rows`, `moustache`, `chin_band`,
`helmet`, `belt_ring`, `jacket_shell`, `vest_ring`, `vest_band`, `shoulder_strap`, `beater`, `sphere`, … and the
hands loop (`THUMB`, `PALM`, `FINGERS`, knuckle spheres), `shoe` (5-station, 12-side loft), `sole` loft.

## 3. Rules learned on the ped thread (t717–t885)

- **Rig and mesh scale together**: `p(name)` applies `height_scale`; the armature loop must use `p(name)`, never the
  raw `rest[name]`, or a build's skeleton stands at a different height than its skin (caught in review; fixed).
- **Max 4 bones per vertex** (glTF `JOINTS_0`): the crotch mixed torso + both legs (up to 6) — keep the top 4 and
  renormalise.
- **Hand vs game coordinates**: normal vectors must be computed in the **game** space before `to_blender()`
  (`hair_tuft`: subtracting a game-space vector from a Blender-space point flipped the mohawk's normals).
- **Weld + normals**: the model is welded (t717: 43 059 → 31 216 vertices, open edges 32 243 → 9 327), UV per
  vertex; variant shells (face vs cranium) are separate materials by design — smooth their seam with custom split
  normals at shared points, not by merging materials.
- **Loft ring frame**: `loft()` carries its ring frame from the previous station (`u·u_prev < 0 → u = −u`); the
  shoulder's quarter turn used to flip the frame and produce a bow-tie band (skin showing on a jacket shoulder,
  t747).
- **`deltoid()` is a quarter turn** of radius 0.018 about a centre 0.018 inboard/below the joint — an exact homothetic
  copy of the skin tube; a 30° corner folded the sleeve inside the skin (t743: visible shoulder skin 59/99 px → 0).
- **Hair caps clear the skull**: the cranium's last rings shrink fast; `hair_cap` rows are eased
  (`ty = 1 − (1 − t)^1.25`, `kk` with its own `t^1.4`) so the cap's chords never cut inside the dome (t885: hair 1
  skin above hair +0.79 mm / 21 cells → −0.40 mm / 0). `hair_cap` tucks a ring under its hairline (`k` 0.985).
  `hairline_curve(points)` (monotone cubic Hermite, Fritsch–Carlson) rounds a receding corner; `hairline()` for the
  simple cases.
- **Fringe vs brow**: a fringe must end above the brow (mop 1.3 mm over the brow after t885 — it covered the eyes
  before).
- **Beards follow the face**: `rows_with_rings` uses the face's own ring heights, `beard_angle` solves the cheek
  edge in x by bisection against the face's mouth corner; a beard sized on `skull_at_widest()` poked through narrow
  chins (t796: skin in front of beard 3 213 → 60 px worst).
- **Face**: brow ridge `0.66 + 0.34·g(|X|, 0.34, 0.24)` and 0.072 skull radii forward; chin forward 0.058, muzzle
  0.020; nose width `nose_w·1.04`, depth 0.70 (t753). The eyes: iris 0.5 mm behind the lens plane, low roughness
  (0.08) on eye/iris/pupil; lash line as a hair-material arc; ear inner fold.
- **Boots and soles**: `shoe()` is a 5-station 12-side loft (heel, heel, instep, ball, toe) with a toe-cap band and a
  shaft; the sole is a segmented loft whose weights follow the shoe's own (`Foot` at the back, mix in the middle,
  `Toe` at the tip) — a single `Foot`-weighted sole box pierced the boot toe when the toe bone bent.
- **Watch**: the face position must include the wrist's x (`wr[0] + 0.0116·girth`), otherwise it floats inside the
  belly.
- **Cloth weights**: `chain_weights(chain, value, band)` blends across each joint (torso chain Pelvis→Chest, neck
  Chest→Neck2, arm, leg) — limbs bend instead of breaking at seams.
- **PBR/material parameters**: `MATERIAL_PBR` gives each material its own roughness/metallic (leather/shoes ≈0.38,
  skin ≈0.52, cloth ≈0.82, metal buckle/zip/watch ≈0.85 metallic 0.24, ember emission) — the review's point that
  everything had one flat 0.75.
- **Pose easing is the renderer's** (`frame3d.cpp`): `mFall`, `mAirFall`, `mClimbT`, `mSmoke`, `mPunch`, `mAttack`
  ease toward the game's frames; the two-hand hold, the rest hold and the smoke hold are solved tables in
  `JointPose` (`kTwoHandCarry`, `kTwoHandAim`, `kSmoke`, `kTwoHandRest`, `kWeaponMotion`), mirrored in `pedpose.py`.
  A change to a hold is solved with `pedpose.py` (support point error, barrel level, cant) and mirrored in both.
- **Poses**: `pedpose.py` is the place to see them (walk/run, walk1/run1 (pistol), walk2/run2 (two-handed),
  gun1/gun2, rest1/rest2, punch, throw, throwwalk, recoil, smoke, jump, vault, airfall, prone `--dir 0|1 --pose 0|1`).

## 4. Tools

```sh
# the spec (rig numbers only)
python3 tools/models/peds.py --dump-spec assets/specs/peds/ped_spec.json
# the three builds
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_ped.py -- \
    assets/specs/peds/ped_spec.json assets/models/peds/ped_000.glb 0      # 158 → 1, 316 → 2
# posed strips without the game
python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/walk.png walk
python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/gun2.png gun2 --weapon-model 1
python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/prone.png prone --dir 1 --pose 0
python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/hairstrip.png walk --hair 9 --beard 4 --face 1
# static views with the variant filters
python3 tools/models/modelsheet.py --models assets/models --out /tmp/sheet --only ped_158 \
    --ped-hair 9 --ped-beard 4 --ped-face 1 --ped-outfit 0
python3 tools/models/render_model.py assets/models/peds/ped_158.glb --out /tmp/ped158
```

`pedpose.py` options: `model out what [--hair N] [--beard N] [--face N] [--outfit BITS] [--all] [--weapon-model N]
[--yaw DEG] [--pitch DEG] [--size PX]` (`--dir`, `--pose` for `prone`).
`modelsheet.py` ped flags: `--ped-hair` (0..9 in the model; the CLI help still says 0..8 — outdated),
`--ped-beard 0..4`, `--ped-face 0..7` (help says 0..2 — outdated), `--ped-outfit <bits>` (1 short sleeves, 2 bare
arms, 4 vest, 8 gloves, 16 duty belt, 32 boots, 64 cargo pants, 128 helmet, 256 jacket, 512 rolled sleeves,
1024 watch), `--all-ped-variants`.

In-game test switches (hidden run, see [10](10-running-debugging.md)): `REG2_3D_TESTPEDMODEL=<addons index or model
number>`, `REG2_3D_TESTPED=<remap>`, `REG2_3D_TESTHAIR`, `REG2_3D_TESTBEARD`, `REG2_3D_TESTFACE`, `REG2_3D_TESTWEAPON`,
`REG2_3D_TESTWEAPONMODEL`, `REG2_3D_TESTMUZZLE`, `REG2_3D_TESTSMOKE`, `REG2_3D_TESTJUMP`, `REG2_3D_TESTWALK`,
`REG2_3D_TESTPUNCH`, `REG2_3D_TESTPOSE` (1..5), `REG2_3D_TESTPRONE`, `REG2_3D_PLAYERHAIR/PLAYERBEARD/PLAYERFACE`.

## 5. Numbers and state (t885)

- `ped_000/158/316.glb`: **60 989 triangles** each, **106 materials** (106 primitives, one per material; t934 added
  `ped_mannequin` to the 50 129 / 101 of t885, t935 cut 56 faces, t938 added the four `ped_mannequin_*` detail
  materials and rebuilt the feet/armpit); build 1 has 37 053 vertices (t885: 31 259); 0 degenerate, 0 duplicate
  triangles, 0 non-manifold; index-space boundary edges 9 375.
- Hair cuts are all in every file; one cut is drawn per instance (`PedWears`); hair is the largest single part of
  the mesh (≈13 000 tris of the 50 129 before the hair pass).
- The mannequin layer (turn 938: `ped_mannequin` 9 772 + `ped_mannequin_eye` 280 + `iris` 144 + `brow` 288 + `lip`
  376 = **10 860 tris** visible): its feet stand on y = 0, min y 0.0, size 0.150 × 0.402 × 0.092; 0 degenerate, 12
  inverted-winding (the plain ped's), 292 open edges. Hidden run `REG2_3D_TESTPED=26`: `149 models, 783 817
  triangles, 0 failed`.
- Coplanar-overlap sweep on five looks (hero h9, cop h0, mop h8, tail h5, long h1): 0 pairs (t885).
- A hidden run at t885: `[models3d] 139 models, 765 962 triangles, 0 failed`.

## 6. Open points on the peds

- hair 0 shows the skin above the hair on 2 cells at the sideburn hairline under the `rip` notch (+2.25 mm) — not a
  hole in the render (t885);
- the wrist gap in the jump pose (between the cuff and the palm) is the only skin left from the shoulder/wrist sweeps
  (t743);
- the remaining items from the review that were never taken: morph targets for the face shapes, a shared UV atlas
  for variants, vectorised skinning in `pedpose.py` (speed only), baked animation clips in the `.glb` (the renderer
  keeps its own procedural poses — see [11-external-reviews.md](11-external-reviews.md) for what was and was not
  adopted);
- the ped skeleton bone list is contract-frozen at 47 (`uBones[48]`); new detail goes on the existing bones.
