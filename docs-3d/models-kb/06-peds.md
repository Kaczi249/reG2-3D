# 06 — Pedestrians

The peds are one `.glb` per body build that carries **every look at once**: 9 face shapes (8 of the street, 1 the hero's), 10 hair cuts, 4 beards per
face, and every garment layer as its own material. The renderer picks the variant and the outfit bits per instance
(`ped_looks.hpp`, `PedWears` in `models3d_draw.cpp`) and colours the materials from the ped's own 2D sprite palette.

Files:

| file | role |
| --- | --- |
| `tools/models/peds.py` | the rig: 57 bones, rest pose, the three builds, the glTF writer of the *simple* body; `--dump-spec <ped_spec.json>` |
| `tools/specs/peds/ped_spec.json` | rest pose, bones, parents, builds, `ground_lift` (written by `peds.py --dump-spec`) |
| `tools/models/blender/build_ped.py` | the real model: body, head, hair, beard, hands, boots, clothes; run inside Blender |
| `tools/models/blender/facemesh.py`, `face_base.npz`, `save_face_base.py` | the faces: a realistic head, its shaping into the ten faces, and the script that extracts it |
| `tools/models/pedpose.py` | poses the skinned model with the renderer's own joint maths to PNG strips (no game, no window) |
| `tools/models/blender/pedshoes.py` | the shoes, the ankle boots and their sole |
| `assets/models/peds/ped_000.glb`, `ped_158.glb`, `ped_316.glb` | the three builds (453 000–465 000 triangles each after `pedslim.py`, 207 materials, one look draws a part of them; 20 000–29 000 drawn per body) |
| `port/3D/ped_looks.hpp`, `port/3D/models3d_draw.cpp` | palette slots, outfit bits, `PedWears`, `PedSlot`, `JointPose`, `JointAnim`, `VaultAnim`, `ClipKeys`, … |
| `tools/models/pedclips.py` → `port/3D/ped_clips.hpp` | the action clips solved from the sprite frames (see §2b) |
| `assets/atlases/ped_*.rgba` | the tiling detail textures (`tools/atlas/detail_textures.py`: skin, cloth, denim, knit, hair, leather) |

## 1. Rig and builds

- **57 bones** (`tools/models/peds.py` `BONES`, `assert len(BONES) == 57`): **27 body** bones + **30 hand** bones
  (per hand: 4 fingers × 3 phalanges, and the thumb's metacarpal + 2 phalanges — the joints OpenXR has; `_finger_bones`
  takes them from `handmesh.py`). The palette takes **64** (`PortVkModels::kMaxBones`), sent as three rows a joint:
  `uniform vec4 uBones[192]`, so it costs no more than the 48 whole matrices did (the GLES floor is 256 vec4).
  Body: `Root, Pelvis, Spine, Spine2, Spine3, Chest, Neck, Neck2, Head`, `Shoulder/UpperArm/ForeArm/Hand .L/.R`,
  `Hip/Thigh/Calf/Foot/Toe .L/.R`.
- Bone names are the renderer's API — `JointPose` / `JointAnim` / `VaultAnim` in `models3d_draw.cpp` address them
  by name and `pedpose.py` mirrors the maths. Renaming a bone breaks the game's animation.
- **Three builds** (`ped_spec.json` `builds`): 0 = slim (`girth 0.95`, `height_scale 1.00`, `ped_000`), 1 = broad
  (1.05 / 0.97, `ped_158`), 2 = cop (1.00 / 1.03, `ped_316`). Height `HEIGHT = 0.422` model units.
- **`ground_lift = 0.0196`**: the sole sits 19.6 mm below the origin in the un-lifted model; the builder adds the
  lift to every vertex and bone so a body stands with its soles on y = 0 (and `build_weapon.py` adds the same
  `PED_LIFT` so the grip stays in the fist). Added after the UV pass; the builder warns if the lowest vertex is not
  within 0.6 mm of y = 0.
- **Hands**: `tools/models/blender/handmesh.py` + `hand_base.npz` — the realistic hand of Blender Studio's Human Base
  Meshes (CC0), ~6 000 triangles a hand, modelled **open**, the fingers down; the file holds the joints, the weights and
  the poses. `open` runs from −1 (a fist: punches) over 0 (round a weapon's grip, channel `|x| 0.0584..0.0656`,
  `y 0.154..0.170`, `z −0.002..0.014`) to 1 (flat); a bare hand hangs at 0.55. The same tables are in `FingerPose`
  (`models3d_draw.cpp`): **change both**. Rings of skin (`WRIST_SKIN`) join the hand to the forearm without a seam; the
  fingerless gloves are the palm's own faces pushed out. An old 47-bone glb with this executable has wrong fingers.
- **VR hands**: `tools/models/vr/hand_right.glb`, `hand_left.glb` (`build_vr_hand.py`) — the same mesh, metres, 26 384
  triangles, the 26 joints of `XR_EXT_hand_tracking` with OpenXR's axes: skin matrix = joint pose × inverse bind.
- **Night**: a body's own light (`uSelfLit`, `models.frag.glsl`) follows the level's ambient (`uAmbientLight`): all of it
  at noon, the sky's tint at dusk, about half as bright at night, so the lamps light the bodies.

## 2. What is in the model (`build_ped.py`)

`MATERIALS` lists the names (`ped_shoes`, `ped_sleeve`, `ped_lip`, `ped_hair` are placeholders that carry no faces),
everything else is keyed on the name:

- **Base**: `ped_shirt`, `ped_pants`, `ped_skin`, `ped_hair`, `ped_eye`, `ped_iris`, `ped_pupil`, `ped_lip`,
  `ped_buckle`, `ped_sole`, `ped_seam_f0..9`.
- **Faces 0..9** (`FACE_TABLES`): the jaw rings of the authored heads (`JAWS`) and of mixes between them, and
  `FACE_TRAITS` — the nose, the lips, the cheekbone, the chin, the mouth's width and the expression: `lids` (how far the
  eye is open), `tilt`, `droop` (the corners of the mouth), `fold` (nose to mouth), `frown`, `ridge` and `brow` (inner end
  lower, outer end higher, thickness). Materials per face: `ped_skin_f*`, `ped_lip_f*`, `ped_seam_f*`, `ped_brow_f*` (brows
  and lashes, the hair's colour darkened) and the beards `ped_beard_1..4_f*`.
- **Faces 8 and 9 are the hero's** (turn 1072), one for each CHARACTER MODEL; `PedHeadLook` gives them to the player only
  (the street's hash is `% 8`), without a beard. **8, CLASSIC**: the man of GTA2's cover: a slab of a jaw (`JAWS[3]`), brows
  drawn down over narrow eyes, deep folds, the corners of the mouth down; with hair 9. **9, NEW**: the man of GTA2's film
  (turn 1224): a long face with a square jaw (`JAWS[4]`), heavy straight brows low over narrowed eyes, hollow cheeks, a thin mouth; with hair 10. `DressHero` (`frame3d.cpp`) gives both a
  skin of 0.86, 0.655, 0.535, CLASSIC the sprite's dark brown hair and NEW a darker, greyer brown and a black jacket. Two traits are theirs alone (turn 1134, `skin_shade`): `stubble` darkens the jaw with a
  soft edge and `worn` draws bags and lines by the eyes.
- **The relief round the eyes** (turn 1139, `facemesh.shape`; 0 on every street face): `root` raises and narrows the root of the
  nose and notches it under the forehead, `orbit` sinks the skin beside the root and under the brow, so the crease of the upper lid
  shows, `turned` turns the midface back towards the ears. The heroes have all three, an outer corner of the eye a little below level
  (`tilt` under 0.012) and `cheek` below 1: these are what makes the two read as European. Wide cheekbones, a low root, narrow lids and
  a raised outer corner together undo it.
- **Hair 0..10** (`ped_hair_0..10`): 0 short, 1 long, 2 cap, 3 buzz cut, 4 afro, 5 ponytail, 6 mohawk, 7 watch cap
  (beanie), 8 mop, 9 the CLASSIC hero's very short crop with receding temples, a low rounded
  tuft over the forehead and sideburns to the ears (`HAIR_RECEDE`; turns 1200, 1203), 10 the NEW hero's short
  tousled hair, highest over the forehead, the sides clipped close (`HAIR_SWEPT`; turn 1224, `relief` of `hair_mass` scales the locks by place). The number of cuts and faces is `kPedHairCuts` / `kPedFaces`
  (`models3d_draw.hpp`); the shaven head is the number after the last cut.
- **Beards 0..4**: 0 shaved, 1 moustache, 2 goatee, 3 full beard, 4 stubble (the skin's colour under a shade baked
  into `COLOR_0` that fades out at the edge, so it has no outline; its shell never dips under the skin, turn 1058: where
  it did, the edge cut the cheek in a ragged line from the ear to the mouth).
- **Outfit layers** (each its own material; the renderer draws the layer the look's outfit bit names, see the table
  in [REFERENCE-3D.md](../REFERENCE-3D.md) "Ped clothing: layers and looks"): `ped_sleeve_long`, `ped_sleeve_short`,
  `ped_skin_arm`, `ped_sleeve_jacket`, `ped_sleeve_rolled`, `ped_jacket`, `ped_zip`, `ped_vest`, `ped_vest_strap`,
  `ped_vest_pouch`, `ped_collar`, `ped_placket`, `ped_button`, `ped_collar_crew`, `ped_watch`, `ped_watch_face`,
  `ped_belt`, `ped_pouch`, `ped_holster`, `ped_gloves`, `ped_shoes_low`, `ped_shoes_boot`, `ped_pants_pocket`,
  `ped_helmet`, `ped_helmet_visor`, `ped_helmet_glass`, `ped_fingers`, `ped_cig`, `ped_ember`, and the leg wear `ped_pants_long`, `ped_pants_short`, `ped_skin_leg`,
  `ped_shoes_tall` (`ped_pants` itself is only the hips). Turn 1039, "the wear of the concept art": `ped_longcoat`,
  `ped_suit`, `ped_tie`, `ped_glasses`, `ped_mask`, `ped_lab`, `ped_balaclava`, `ped_loony_*`, `ped_krishna_*`,
  `ped_zaibatsu*`, `ped_plaid`. On a letter or a sign, +x is on the right seen from the front.
  Added on 2026-12-29, without outfit bits of their own: `ped_cap`, `ped_cap_peak` (come with `kPedPlaid`, but only over
  hair 1, which the cap is cut to; the crown is the sprite's hair colour mixed with grey, as from above it stands where
  the sprite draws the red or blond hair), `ped_braces`, `ped_braces_clip` (`kPedPlaid`; laid on the overshirt by rays,
  with the cloth's own weights) and `ped_tattoo_ink/_blue/_red` (`kPedSuit` without `kPedZaibatsu`, so the Yakuza only:
  scales on the neck and the backs of the hands, 30 % of the skin's colour in the ink).
- **The special agent's two pistols** (2026-12-29) are not in the model: `HeldShape` (`frame3d.cpp`) draws the paired
  pistols (`wpn_10`, one in each hand, the pose of weapon class 4) for the silenced machine pistol the game gives him, as
  in `ConceptArts-GTA2-SpecialAgent2`. The weapon itself, its sound, its pace and the pickup a dead agent leaves stay
  the game's; an agent whose weapon is the shotgun is drawn with the shotgun. The game fires one barrel, so the muzzle
  flashes take the hands in turn (`FlashAtLeft`).
- The player's default look (block 158, look 25) is his sprite's: `kPedGilet | kPedBareArms | kPedDutyBelt | kPedBoots |
  kPedCargoPants | kPedWatch`. `ped_gilet` is a grey sleeveless jacket (`tailored_top` with no sleeves: the cloth ends at the
  armhole), `ped_gilet_skin` the whole arm with its shoulder (drawn instead of `ped_skin_arm`), `ped_gilet_zip` the zip,
  buttons and rivets (zipped up to the collar since turn 1072: the sprite shows no shirt), `ped_gilet_strap` the brown strap over the right shoulder. The sprite's frames of the body on its
  back (`tools/atlas/player-atlas/player_labelled.png`, +70..+72) show all of it.
- **CHARACTER MODEL** (GAME > PLAYER, registry `port_outfit`, 0 CLASSIC, 1 NEW; until turn 1072 OUTFIT, VEST or JACKET):
  NEW has its own head (above) and the black jacket of GTA2's film on the same trousers (turn 1224): `kPedJacket` with its long sleeves for the gilet's two bits, no watch, a
  stand-up collar open at the throat (`standing_collar`; the yellow scientist's coverall has it too); `DressHero` makes the T-shirt white and the jacket black. The sprite's arms are bare,
  so `SamplePedColours` would roll the sleeves up: the player's outfit is put back after it.
- The helmet hides the hair cuts (their shells would come through the dome); the brows stay.
- **The undressed body** (`ped_mannequin`, turn 1103; a shop dummy until then): the NEKKID cheat's look (remap 26, `kPedMannequin`), also
  what a mission puts on the street. A man in short trunks, without anatomical detail.
  - `bare_body()` lays a real man's body on the figure: `body_base.npz` holds Blender Studio's "Body Male - Realistic" (Human Base Meshes
    1.4.1, CC0), posed with the arms down and cut at the neck and the wrists; `save_body_base.py` makes it from the bundle, `bodymesh.py`
    fits it to the build's girth and height. It replaced a melted distance field with modelled feet. Its points are already in their
    final place (`SETTLED`), so `figure()` leaves them alone.
  - The same arms and legs are the skin under a short sleeve (`ped_skin_arm`), under shorts (`ped_skin_leg`) and beside the gilet
    (`ped_gilet_skin`), cut a little inside the cloth. Do not let them run further up: the build with the short thigh came through its shorts.
  - The trunks (`ped_mannequin_brief`, no colour slot: the file's dark cloth) are cloth relaxed over that body, with a waistband and
    turned edges. There is no skin under them, so nothing comes through in a stride.
  - The head, the hair, the beard, the neck and the hands are the ped's own: `PedPartOf` does not hide them under `kPedMannequin`. The
    throat and the wrists sink into that skin, so no edge shows. The skin colour is set in `DressHero`.
    `under_the_hand` (turn 1155) tucks the edge of a bare arm under the last ring of the hand: a dotted crack showed at the wrist.
  - `mend()` drops the faces without an area and turns the ones wound the wrong way, over the whole ped, at the end of the build.

Key builders inside `build_ped.py`: `body`, `loft`, `hood`, `box`, `sphere`, `trouser_shell`, `thigh_radius`,
`torso_section`, `CRANIUM`, `FACE_TRAITS`, `facemesh.shape`, `facemesh.on_skull`, `build_face`, `build_cranium`, `build_beard`,
`skull_at`, `bare_body`, `hair_mass`, `hair_cap`, `hair_strand`, `scalp`, `scalp_roots`, `hairline`, `hairline_curve`, `seam`, `front_patch`,
`bake_shade`, `helmet`, `belt_ring`, `tailored_top`, `vest_ring`, `vest_band`, `shoulder_strap`, `beater`, `sphere`, … and the
hands (`handmesh.fit`, `hand_faces`), `shoe` (5-station, 12-side loft), `sole` loft.

## 2b. Clothes and motion follow the sprites

- **Colours**: every ped look recolours the same palette runs (`frame3d.cpp` `kPedPartIndex`): 72–95 top, 96–129 the
  gang/cop trousers, 130–170 their jacket, 176–182 skin, 192–197 shoes, 206–212 the civilian's trousers, **216–223 his
  lower leg**, 224–232 sleeve, 240–249 hair. `SamplePedColours` averages the pixels of each run; no colour is authored.
- **Cut**: the same runs decide what the body wears (`HueApart` compares hues whatever the shade).
  Sleeve in the skin's hue → bare arms (short sleeves, or the jacket's rolled ones). Lower leg in the skin's hue →
  `kPedShorts` (remaps 15, 17, 20, 31, 32, 33, 48). Lower leg in the shoes' brown under trousers of another colour →
  `kPedShorts | kPedTallBoots` (35, 36). Hair in the skin's hue → a shaven head (the Krishnas).
  The garment itself (bomber, hoodie, parka …) is the concept art's, per look in `ped_looks.hpp`.
- **Clips**: `pedclips.py` holds the keys of 12 actions (jump, entering, seat, carjack, exit, pulled out, punches, both
  falls, the drop, lying, drowning) as pixel positions of the head, hands and feet read off the 158 frames of a block,
  and solves the rig's joints for them (worst error 1.3 px, 1 px = 1/64 cell). `frame3d.cpp` `PedClipUpdate` maps the
  game's animation state and frame counter to a place in a clip, so the pace is the original's.
  Getting in, getting out and being thrown out go through `port/3D/boarding.inl` (turn 1132): the place in the clip and the body's
  spot come from the game's frame, tick and the share of a tick (`PortInterp::DrawTime`), between the spots of
  `CarDoorAlignmentSolver` and the model's own seat. A key with `yaw=+H` is turned to the body's right, to the car at a left-hand door.
  After a change of the rig run `pedclips.py --write --check`.
  `DriveFar`, `DriveNear` and `Ride` are people in cars (`seated`): the first two are a grid of wheel positions that `AddRider`
  blends for each car, see 14-carsmith.md. The hands close round the rim itself with the grip that VR uses (`FitOf(kFitRim)`, turn 1134).
  `Initial_18` is a standing body (sprite 0), not the pulled-out one (state 8, sprite 36).
- **Clothes are tailored** (`tailor.py`, `tailored_top` / `tailored_trousers` in `build_ped.py`): a garment is one piece of
  cloth, torso with sleeves, hips with legs. It is a distance field cut with the arms 40° and the legs 12° away from the
  body, meshed evenly (`CLOTH_GRID` 4.2 mm), trimmed at the hem, cuffs, neckline, open front and armhole, its edges turned
  in, then laid onto the rest pose. The armhole and the line under the crotch part it into the materials the renderer
  colours (`ped_jacket` / `ped_sleeve_jacket` …), which share their vertices there; long, short and rolled sleeves are
  the same cloth cut at another length.
- **Folds** are `drape`: slanting furrows (from the armpit, the crotch, the bend of an elbow or a knee, puckers on a hem)
  with a ridge on either side. Rings round the body read as a tyre man. Under a fold there must be 2 mm of room.
- **What is sewn on** (pockets, zips, welts, buttons, seams) is laid on the cloth itself by rays: `front_of`, `around`, `over`.
- **The cloth's shade is baked in the cut** (`cloth_shade`), where the arm does not cover the flank; `bake_shade` adds only
  what lies on the cloth. In the rest pose the arms left a black patch on the flanks.
- The old shirt and trouser lofts (`BODY_FACES`) are deleted at the end: no look draws them.
- The parka (`ped_coat`) ends at the seat: the sprite shows the trousers under every coat.

## 2c. The figure (turn 1102)

The parts are cut for a body whose shoulder joints are 54 cm apart on a man of 1.75 m, with a flat shoulder line. `figure()`, at the end of
`build_ped.py`, draws the finished model in with one smooth map of space: trunk narrower and less deep, arms in by `ARM_IN` = 9.5 mm at
their own thickness, legs closer, shoulders sloping from the neck. All layers and the rig (`figure_joint`) go through the same map, so what
lies on something still lies on it. Heights, the neck and the head stay.

- **The map must be continuous where trunk and arm meet** (`_FIG_EDGE`). The trunk's scale returns to 1 towards the neck; over the shoulder
  that made a 3 mm step in every sleeve seam. The return now depends on the distance from the middle as well.
- **Weapons are authored for a hand at |x| = 0.062.** `WeaponIntoHand` (`models3d_draw.cpp`) and `weapon_shift` (`pedpose.py`) take the
  difference to the model's own hand joint. If `ARM_IN` changes, solve the hold tables again (`pedholds.py`), in both files.
- The coats are lifted 1.4 mm on the shoulders (`_COATS`), or a white shirt shows through a dark suit in specks.
- Stitches are left out of the baked shade's rays (`STITCHES`): they drew black dashes on the cloth beside them.

## 2e. The skeleton, the woman and the figures (2026-12-31)

**The skeleton is the body's own.** The limbs' joints are `bodymesh.JOINTS`, the joints of the scanned body, and no longer the wardrobe's
(`rig()` in `build_ped.py`; `figure_joint` still moves the hands and the clavicles). Against the old rig: shoulders 5.5 mm further in, hips 4 mm
higher, the ankle at the ankle (y .0266, it was at mid-shin, .0332), the toe joint in the sole, the spine 1-5 mm behind the middle. `p()` is still
the rest pose the garments are cut round: cut with `p()`, weigh and hang with `rig()`.

**`ped_400.glb` is a woman** (build 3 of `ped_spec.json`, `"sex": "female"`). The man and the woman of the Human Base Meshes are one mesh in
two shapes, so `body_base.npz` holds both (`points`, `points_f`). The build makes the man, and the block "the woman" carries every vertex over
by the way the skin next to it goes (`bodymesh.Carry`): any new garment fits her without work. Then the clothes are taken in to her
(`bodymesh.Skin.drawn_in`), the head (.95) and the hands (.93) follow in one piece, the joints go the same way. No beards, hero faces, hero cuts or gilet
in the file. The undressed look wears a sports top.

**The caps of the sleeves** are drawn in to the deltoid for both (they stood off like puffed sleeves). The bare arm (`ped_skin_arm`) is only
drawn under short, rolled or no sleeves: an elbow came through the long ones.

**Who is a woman** is `PortPedLooks::WomenIn` (about half of the street, medics and scientists; a quarter of the police, muggers, car thieves
and prisoners; no gangs, agents, army, SWAT or player). `FigureOf` in `frame3d.cpp` picks sex, figure and height (±3 %) from the person's own
address (`PersonKey`), so he or she is the same on foot, at the wheel and thrown out of the car.

**The figures** are `kPhysiques` in `models3d_draw.cpp`: average, lean, athletic, stocky, heavy, for both sexes, made at run time by the
girth of the bones (`ShapeBody`; the rednecks' and the Krishnas' builds are in the same table). A figure is part of `PoseKey`.

**What reads the skeleton:** `LegsOf` (leg lengths for the gait), `WeaponIntoHand` (the gun to the hand on all three axes; `kWeaponHand` is the
hand the weapon files were made for), `HoldRig` (the arms the two-handed holds were solved on: the left hand's place on the gun is read there
and every body brings its own arm to it). After a change of the rig run `pedclips.py --write --check` and `pedholds.py`.

Test switches: `REG2_3D_WOMEN=<percent>`, `REG2_3D_PHYSIQUE=<0..4>` for the whole town, `REG2_3D_TESTPEDMODEL=400` and
`REG2_3D_TESTPHYSIQUE=<0..4>` for the test body.

## 2d. The head and the neck (turn 1107)

- **Neck**: one table (`_neck`, five rows) and one function, `neck_radius(a, y)`, which adds the two cords from behind the ear to the collar bone,
  the larynx, the pit of the throat, the columns of the nape, and leans it all forward. `neck_shell` builds the skin, the mask's throat, the
  tattoos and the undressed body's throat from it, so what lies on the neck fits it. Change the neck there and nowhere else.
- **Head**: `HEAD_SHAPE` (0.910, 0.965, 1.0) narrows the finished head. `smooth_cap` ends in a dome (`dome`), not in a point.
- **Blood**: in the vertex shade of the *skin* the lower four fifths are the shade and the top fifth is redness (`skin_blood`: cheeks, nose, ears,
  knuckles). `models.frag.glsl` reads it where `uMatKind < -0.5`, which `Look::mPedSkin` sets: `ped_skin*`, `ped_mannequin` and `ped_gilet_skin`.
  No other material carries it. The list in `models3d_draw.cpp` and `skins` in `bake_shade` must name the same materials, and the peds must be rebuilt with it.

## 3. Rules learned on the ped thread (t717–t885)

- **Rig and mesh scale together**: `p(name)` applies `height_scale`; the armature loop must use `p(name)`, never the
  raw `rest[name]`, or a build's skeleton stands at a different height than its skin (caught in review; fixed).
- **Max 4 bones per vertex** (glTF `JOINTS_0`): the crotch mixed torso + both legs (up to 6) — keep the top 4 and
  renormalise.
- **Hand vs game coordinates**: normal vectors must be computed in the **game** space before `to_blender()`
  (subtracting a game-space vector from a Blender-space point flipped the mohawk's normals).
- **Weld + normals**: the model is welded (t717: 43 059 → 31 216 vertices, open edges 32 243 → 9 327), UV per
  vertex; variant shells (face vs cranium) are separate materials by design — smooth their seam with custom split
  normals at shared points, not by merging materials.
- **Loft ring frame**: `loft()` carries its ring frame from the previous station (`u·u_prev < 0 → u = −u`); the
  shoulder's quarter turn used to flip the frame and produce a bow-tie band (skin showing on a jacket shoulder,
  t747).
- **`deltoid()`** (the bare arm under the hero's gilet only) **is a quarter turn** of radius 0.018 about a centre 0.018 inboard/below the joint — an exact homothetic
  copy of the skin tube; a 30° corner folded the sleeve inside the skin (t743: visible shoulder skin 59/99 px → 0).
- **Lamp shadows on a body** (`gRoundBody`, `ShadowLampSlot` in `core.glsl`): where a surface runs along the lamp's light the shadow
  map's bias grew past the whole body, and bands of lamp light lay under the chest and down the arms. For a ped the normal now says what
  is in its own shade; the map gives the shadows of other things.
- **Hair caps clear the skull**: the cranium's last rings shrink fast; `hair_cap` rows are eased
  (`ty = 1 − (1 − t)^1.25`, `kk` with its own `t^1.4`) so the cap's chords never cut inside the dome (t885: hair 1
  skin above hair +0.79 mm / 21 cells → −0.40 mm / 0). `hair_cap` tucks a ring under its hairline (`k` 0.985).
  `hairline_curve(points)` (monotone cubic Hermite, Fritsch–Carlson) rounds a receding corner; `hairline()` for the
  simple cases.
- **The face is a real head** (2026-12-31): `face_base.npz` holds the man's and the woman's head of Blender Studio's Human
  Base Meshes 1.4.1 (CC0) on one topology, 8 400 points from the forehead to the top of the neck; `save_face_base.py`
  makes it from the bundle. `facemesh.py` lays it on the skull and shapes it: `shape()` applies `FACE_TRAITS` (add a feature
  there; `soft` 0..1 goes from the man's head towards the woman's), `on_skull()` brings it onto the skull's own sections above the
  brow and behind the cheeks, because the cranium, the hair, the helmets and the hats are cut to those. So from
  `FACE_TOP` (Y 0.41) up all faces are the same. The sculpted grid before it (`skin_point`, `grid_point`) is gone: its nose was a
  beam, its lids and lips were bent rows. The lid turns about the eyeball, so no trait opens a gap at the eye.
  A power of a negative number is a NaN and draws a black strip down the middle: keep `ax` at 0 or above.
- **The seam to the cranium**: the face is cut at `FACE_TOP` and its border laid on the straight edges of the cranium's first
  ring; a strip of the cranium runs on inside it (in `STITCHES`, so that it takes no shade).
- **Beards, masks and the balaclava are the face's own faces again** (`lay_on_face`), raised by a depth and cut exactly along the
  outline (`inside` above 0). Keep the outline function linear there: clamping it gives teeth.
- **Hair**: the full cuts (0, 1, 8, 9, 10) are `hair_mass`: one surface from the hairline to the crown. `volume(q)` is its depth over the
  scalp, `flow(q)` the combing direction, and each lock is a rounded ridge along the flow, drawn into the height; the highest one wins,
  so two locks meet in a groove. `ragged(a)` says where the edge hangs in points (nape, fringe) and where the hair is combed off the
  forehead. Below `fall` it leaves the scalp and hangs, closed on the inside by `tuck` rows. Loose blades on a cap, as before, read as scales.
  The close cut (5) is still a thin cap under small locks (`hair_strand`): `edge`/`over` stop a lock at the hairline,
  `under` is the first segment with an underside (a lock lying on the head needs none).
- **The rolled sleeve is the one long sleeve with the bare arm drawn inside it** (t1150). The arm is the body's own, laid in after the sleeve was
  cut round a tube, so the sleeve is fitted to it at the end: `_eased`, `_off_the_arm`, `_roll_over`, in that order. A crease narrower
  than `CLOTH_GRID` is teeth in the outline, not a fold.
- **What is sewn on follows its cloth**: any step that moves vertices one by one tears a thread off its seam. `THREADS` puts the threads of the
  armholes back at the end.
- **Collars** are one function, `turned_collar`: a stand, a fold and a leaf dropped by rays onto the garment under it
  (`over(materials)`), so it follows the shoulder. Pass everything the leaf can lie on, the T-shirt in the open throat too.
- **Ribbing** is `rib_band` (hems, cuffs, crew necks), stitching is `seam` / `ring_seam` / `hem_line` / `back_seam`, and the edge of a
  `front_patch` / `back_patch` is dark by itself.
- **Two pieces with the same shape** share points, and `face()` gives the second one copies per
  material (`_twins`). A copy per face made it flat shaded, square by square.
- **`creases` level off at `limit`**: furrows that meet used to add up to more than a jacket's slack and show the shirt.
- **Baked shade** (`bake_shade`): how much sky each vertex sees, written as `COLOR_0`. `models3d.cpp` folds it into the
  **length of the normal**, `models.vert.glsl` carries the length through the skinning and `models.frag.glsl` darkens
  the colour by it — no new vertex attribute in GL or Vulkan. Rays only meet what is worn together (`shade_group`,
  `SHADE_BASE`): a garment that is not drawn must not leave a shadow (the first version put every beard's shadow
  on every face and the long trousers' on the bare calves). `shade_of` lays shade on by hand: the roots of a lock,
  a furrow of a fold, a stitched seam.
- **An arm is shaded by the arm alone** (`on_arm`): in the rest pose it hangs beside the flank and the thigh, but it moves away from
  them, and in a headset it is held up before the eyes. The shade of the trunk was a brown stripe down its inner side.
- **No line along a smooth surface**: Blender splits the normals at an edge with more than two faces, and `vert()` welds the points of
  different materials (the 16-sided and the 18-sided arm share two lines), so `shared_edge_normals` gives each material its own
  smooth normal there. Where a surface runs from a vertex onto its copy (`_twins`), `split_twins` joins the normal and the shade.
- **UV**: the torso, the head and the limbs are wrapped round their own axis with a whole number of tiles; a planar
  projection chosen per vertex smeared the tile wherever two neighbours chose a different axis.
- **The hips run out in the legs**: the lowest rows of `trouser_shell` sink into the thighs at a shallow angle; a
  steeper end shows as the hem of a skirt.
- **Shoes** (turn 1205, `pedshoes.py`): `Last.at(t, v)` is the surface of a shoe, `t` round the footprint `PLAN` from the back of the heel by the
  outer side, `v` from the sole (0) to the collar (1) and up the boot's shaft (1.56). Everything sewn on is given in (t, v) and laid along the normal
  (`patch`, `stitch`, `cord`), so a change of the last carries it along. `LOW` and `BOOT` share the sole, as `ped_sole` is drawn with both. The knee
  boot's shaft (`build_ped.py`) goes over the ankle boot from 1.1 up, so keep it wider than the laces. The weights follow the foot (`foot_weights`):
  a sole hung on `Foot` alone pierced the toe when the toe bone bent.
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
  A change to a hold is solved with `pedholds.py --solve` (support point error, barrel level, cant, arms outside the
  trunk) and mirrored in both. First person keeps its own aim rows (`kEyeTwoHandAim`, `kEyePistolAim`); the launcher has
  `kTubeAim`.
- **Arms and the trunk** (turn 1068): `python3 tools/models/pedholds.py` prints for every weapon and gait how deep the arms
  and the gun are in the trunk (mm on the 404 mm body), and the barrel's pitch and yaw. An empty arm reads 2 mm, a good hold
  under 8. For the right arm a positive roll is **towards** the body: that sign was the fault behind the folded arms.
- **Walk and run**: the legs are motion capture (`kGait`); the rest of the body follows them, each joint a little later
  than the one it hangs on. `TorsoWave` (`kTorsoTwist`, `kTorsoNod`, `kTorsoRoll`) twists the shoulders against the hips,
  gives at each foot strike and drops the hip of the leg in the air; it fades out as a gun is aimed, so the barrel keeps
  its line. `FreeArm` swings an empty arm: a pendulum in a walk, bent and driven back in a run. The hip joint takes the
  pelvis' turn, roll and drift back out, so a foot on the road does not slide sideways. The same functions are in
  `pedpose.py` (`torso_wave`, `free_arm`): change both together.
- **The run** (2026-12-28): the whole body tips into it from the hips (Pelvis `-0.10 * run`; the shoulders of an armed
  body take `0.31 * run` back out). A free arm drives back and forth about a point behind the body with the elbow at
  about a right angle. A gun in one hand runs as an arm does (`restSwing` grows towards 0.9, `runFold` 0.75 bends the
  elbow, the wrist keeps the muzzle some 30 degrees down). A long gun is not run with in one hand: `port` takes the rest
  hold back to the two-hand carry as the walk turns into a run and the shoulders lower it across the chest
  (`-0.40 * port`); the same lowering takes a pedestrian's carried gun down from his face. `pedpose.py runrest1` /
  `runrest2` show the player's run with the gun down.
- **The jump** (turn 1134): the eight keys of `Jump` are solved from the hero's sprites 16..23 like the other clips: off the right foot with the left leg ahead, both legs
  ahead at the top, a long stride with the right leg ahead, down on the right foot. The places are measured from the hips and divided by 1.05 to 1.3, because the sprite is
  drawn larger the higher the body is. The trunk's fields are held near their written values (`firm`), or the solver bends the back double to reach a hand.
  A body with a weapon keeps its arms in the hold through the jump and the vault (`heldArm` / `heldHand` in
  `BuildBones`): the clip's arms let a two-handed gun hang from one hand. The vault's hand on the car is open with the
  wrist bent back, palm down (`VaultAnim` Hand.L -0.75; at +0.55 it curled up in front of the body).
- **The jump's height** (2026-12-29): the game's lift of 0.25 cells is a car bonnet's height; on the open road it read
  as a bounce off a trampoline. A plain jump is `kPlainJump` (0.44) of it, a peak of 0.11 cells; the whole lift is kept
  while the body is over a car (`overCar`) or `CarWithinStride` finds the nearest car's footprint under the body, up
  to 0.6 cells ahead of it or 0.3 behind (`frame3d.cpp`). Check with `REG2_3D_JUMPDBG=1` (`lift`, `target`).
- **A lying body on a ramp** (2026-12-29): a body off its feet used to lie level, so on a ramp or on stairs one end
  went into the surface and the other hung in the air. The `down` branch now calls `CarSlopeTilt` (half length 0.2,
  half width 0.08 cells times the body's scale, keyed by the sprite) and `AddCarTilt`, as a car does: the body takes the
  plane of the ground under it, about the point the game keeps on the height field. Test: `env REG2_3D_TESTGORE -1:me`
  over the test API kills the player where he stands (a frame below zero acts at once and clears the variable).
- **The head's size** (2026-12-29): `HEAD_SCALE` 0.86 in `build_ped.py` draws every vertex in by its Head weight about
  the crown, after the whole model is built. The head was 64 mm on a 404 mm body (1 : 6.3) with its chin level with
  the shoulders and under every collar's top, so no neck showed; it is 55 mm now (1 : 7.3), the chin 9 mm higher.
  The neck's top (`_neck`, radius 0.0146 then 0.0134, turn 1066; it was 0.0158 / 0.0150) is nine tenths of the drawn-in
  lower jaw: at the old radius it was as wide as the jaw, whose outline from the front was shading only.
  The body's height and the rig are as they were. The mouth moved, so the smoking arm was solved again
  (`kSmoke` / `SMOKE_POSE`).
- **Faces** (2026-12-28, replaced by the real head of 2026-12-31): a straighter nose bridge and rounder tip (`nose_ridge`), wider wings, the middle of the face
  standing forward of the cheeks, calmer lids (`lid_open`), ears closer to the head, and painted relief in `skin_shade`
  (sides of the nose, under its tip, the inner corner of the orbit, under the cheekbone): from the game's distance the
  sculpt alone read as a flat mask.
- **Poses**: `pedpose.py` is the place to see them (walk/run, walk1/run1 (pistol), walk2/run2 (two-handed),
  gun1/gun2, rest1/rest2, throw, throwwalk, recoil, smoke, vault); the actions are `pedclips.py --sheet`.

## 4. Tools

```sh
# the spec (rig numbers only)
python3 tools/models/peds.py --dump-spec tools/specs/peds/ped_spec.json
# the four builds (0 civilian, 1 character, 2 cop, 3 woman)
blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_ped.py -- \
    tools/specs/peds/ped_spec.json assets/models/peds/ped_000.glb 0      # 158 → 1, 316 → 2
python3 tools/models/pedslim.py --peds       # then thin them and add the far lists; run it once per build
python3 tools/models/pedshoulders.py <in.glb> <out.glb>   # last, once per file: spreads the shoulders (asset.extras.shoulders = 1)
# posed strips without the game
python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/walk.png walk
python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/gun2.png gun2 --weapon-model 1
python3 tools/models/pedclips.py --sheet /tmp/clips.png    # --write regenerates port/3D/ped_clips.hpp, --check the errors
python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/hairstrip.png walk --hair 9 --beard 4 --face 1
# static views with the variant filters
python3 tools/models/modelsheet.py --models assets/models --out /tmp/sheet --only ped_158 \
    --ped-hair 9 --ped-beard 4 --ped-face 1 --ped-outfit 0
python3 tools/models/render_model.py assets/models/peds/ped_158.glb --out /tmp/ped158
```

`pedpose.py` options: `model out what [--hair N] [--beard N] [--face N] [--outfit BITS] [--all] [--weapon-model N]
[--yaw DEG] [--pitch DEG] [--size PX]`.
`modelsheet.py` ped flags: `--ped-hair` (0..9 in the model; the CLI help still says 0..8 — outdated),
`--ped-beard 0..4`, `--ped-face 0..7` (help says 0..2 — outdated), `--ped-outfit <bits>` (1 short sleeves, 2 bare
arms, 4 vest, 8 gloves, 16 duty belt, 32 boots, 64 cargo pants, 128 helmet, 256 jacket, 512 rolled sleeves,
1024 watch, 1073741824 the hero's gilet; the rest as in `PedOutfitBits`), `--all-ped-variants`.

In-game test switches (hidden run, see [10](10-running-debugging.md)): `REG2_3D_TESTPEDMODEL=<addons index or model
number>`, `REG2_3D_TESTPED=<remap>`, `REG2_3D_TESTHAIR`, `REG2_3D_TESTBEARD`, `REG2_3D_TESTFACE`, `REG2_3D_TESTWEAPON`,
`REG2_3D_TESTWEAPONMODEL`, `REG2_3D_TESTMUZZLE`, `REG2_3D_TESTSMOKE`, `REG2_3D_TESTJUMP`, `REG2_3D_TESTWALK`,
`REG2_3D_TESTPUNCH`, `REG2_3D_TESTCLIP=<clip>,<key>[,<mirror>]`, `REG2_3D_CLIPDBG=1`, `REG2_3D_PLAYERHAIR/PLAYERBEARD/PLAYERFACE`.

## 5. Numbers and state (t885)

- `ped_000/158/316.glb`: **170 710 / 169 910 / 172 206 triangles** (24 000 drawn for a T-shirt look, 29 000 for a parka, a full beard and the mop; 19 000–22 000 before the remaster), **127 materials**; at t938 60 989 each, 106 materials (106 primitives, one per material; t934 added
  `ped_mannequin` to the 50 129 / 101 of t885, t935 cut 56 faces, t938 added the four `ped_mannequin_*` detail
  materials and rebuilt the feet/armpit); build 1 has 37 053 vertices (t885: 31 259); 0 degenerate, 0 duplicate
  triangles, 0 non-manifold; index-space boundary edges 9 375.
- Hair cuts are all in every file; one cut is drawn per instance (`PedWears`); hair is the largest single part of
  the mesh (≈13 000 tris of the 50 129 before the hair pass).
- Coplanar-overlap sweep on five looks (hero h9, cop h0, mop h8, tail h5, long h1): 0 pairs (t885).
- A hidden run at t885: `[models3d] 139 models, 765 962 triangles, 0 failed`.

### The heroes' faces and hair, and the gun on the gilet (turn 1193)

- Faces 8 (CLASSIC) and 9 (NEW) are `FACE_TRAITS`. What made them look worn and heavy was the wide nose, the sunken eyes and the
  deep folds: smaller, more open and calmer now. CLASSIC glares again since turn 1203, after the picture of GTA2's cover the owner gave: brows drawn
  down to the nose, narrow eyes, the corners of the mouth down, a broader jaw and nose. Keep `fold` between 1.3 and 1.6: at 2.2 the folds box the mouth in.
  The head is broad and short (turn 1206): all faces share one cranium, so `ShapeHead` in `models3d_draw.cpp` scales the head bone of face 8 by
  `kClassicHead` (1.12 across, 0.955 up, 1.05 front to back), and `build_face` makes the buried end of its neck narrower by as much.
  A close crop takes `deep_shade` near 1 in `hair_mass`; the 0.46 of the long cuts draws a black line along its edge.
- `hair_cap(thin=...)` lets a close cut grow out of the skin: its depth falls to nothing at the hairline. The clearance over
  the skin is scaled with it; left whole, it stands off the forehead as a visor.
- `slung_gun()` hangs a short submachine gun on the gilet's strap, on the right of the back, muzzle down, grip and magazine
  outwards. In the hero's sprite it is the two dark stubs at the strap (the lying frames +72 and +80 show it best). Its material is
  `ped_gilet_gun`, which belongs to the gilet: the gun goes when a disguise takes the gilet off, and it keeps the file's colour in the game.

### Soft edges: hairline, brows, stubble (turn 1196)

A hard edge between hair and skin reads as a cap or as paint. Three things on a head now fade out, all the same way: the renderer
gives the material a colour close to the skin, and the shade baked into the model (`shade_of`) darkens it where the hair is thick.
The colour and the shade belong together: change one and look at the other.

- `hair_fade()` lays `ped_hair_9_fade` and `ped_hair_10_fade` on the skin of faces 8 and 9 along the hairline. It goes by the same angle
  round the head as `hair_mass`. `skull_point`'s angle is another one: the two are apart at the temples.
- The brows (`build_brow`) are thin at the edges and the ends. This holds for every pedestrian, so all four models have to be built
  again when the colour in `models3d_draw.cpp` changes. `level` in `FACE_TRAITS` lays the heroes' brows down to a straight line.
- CLASSIC's stubble is a shade in his skin (`stubble` in `FACE_TRAITS`), and a weak one: a dark shade on skin reads as red. Beard 4 as a layer of
  its own was tried on him: its edge shows, and the thinned-out skin comes through it in specks.

Dark-haired people have brown irises (they were the hair's black), so the iris parts from the pupil. CLASSIC's cut is a `hair_mass` of 620 short locks, thin at the hairline (turn 1203).

Its shape and colour are the sprite's (block 158, remap 25): the hair runs from (17, 10, 4) to (42, 25, 0), and the frame of him lying on
his back (72) shows hair down to the ears. The temples recede: the owner's
word (turn 1200), do not close them again. Given to the renderer as drawn, that brown comes out
black: `DressHero` lifts it to 0.210, 0.125, 0.060.

### The gilet's armhole (turn 1161)

`seat_armholes()` in `build_ped.py` weights the hero's gilet and the skin under it together. Hung on the chest alone, the cloth let an arm held out to a wheel come through it; following the arm fully, it was drawn out into strips.
Now both go with the arm by at most `GILET_FOLLOWS` (0.36) on the armpit's side, the skin becomes the arm's own 0.026 further down, the weights are evened out over each surface, and the cloth stands off by 0.0016. Outwards of
|x| = 0.046 to 0.058 the skin is not held back: there the upper arm would cave in.

## 6. Open points on the peds

- the wrist gap in the jump pose (between the cuff and the palm) is the only skin left from the shoulder/wrist sweeps
  (t743);
- the remaining items from the review that were never taken: morph targets for the face shapes, a shared UV atlas
  for variants, vectorised skinning in `pedpose.py` (speed only), baked animation clips in the `.glb` (the renderer
  keeps its own procedural poses — see [11-external-reviews.md](11-external-reviews.md) for what was and was not
  adopted);
- the ped skeleton has 57 bones and the palette 64: seven are free.
