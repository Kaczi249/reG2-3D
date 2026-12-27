"""Poses a pedestrian model with the renderer's own walk and jump cycles, outside the game.

`tools/models/modelsheet.py` draws a .glb in its rest pose: enough for a car, not for a body whose whole point is the
animation. This poses the skinned ped through the same joint maths `port/renderer/models3d_draw.cpp` runs
(JointAnim/JumpAnim + BuildBones) and rasterizes the result with modelsheet's renderer, so a cycle can be judged in a
strip of frames without building the game or opening a window.

    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/walk.png walk
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/run.png run
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/jump.png jump
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/vault.png vault
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/walk1.png walk1 --weapon-model 0
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/run2.png run2 --weapon-model 1
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/gun2.png gun2 --weapon-model 1
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/punch.png punch
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/throw.png throw
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/prone.png prone --dir 1 --pose 0

The model is filtered the way the renderer draws it (models3d_draw.cpp): one hair style, one beard, one face shape and
the garment layers the outfit names. The defaults are the plain body a look without an outfit gets (hair 0, beard 0,
face 0, long sleeves, low shoes, no vest/gloves/duty belt/cargo pockets); pass --hair/--beard/--face/--outfit to pick
another look or --all to draw every variant at once.

Actions: walk, run (phase strips), walk1/run1 (pistol), walk2/run2 (two-handed gun), gun1/gun2 (aimed), rest1/rest2
(a carried gun in the rest hold, then standing and aimed), punch, throw,
throwwalk, recoil, smoke (the cigarette drag, 0..1; pass `--outfit 256` to draw the cigarette), jump, vault, airfall
(the flail of a body falling through the air, 0..1 over the game's seventeen frames) and prone (fall 0..1 with `--dir`
0 face down / 1 on the back and `--pose` 0 sprawl / 1 twisted; the strip shows the ground plane the vertex shader's
uProne lift puts the body on). `--weapon-model N` attaches
assets/models/weapons/wpn_N.glb to the right hand the way the renderer does. The fingers open per finger
(`FINGER_OPEN`: index 1.00, middle 0.94, ring 0.84, little 0.70 of `finger_open`) and the thumb opposes across the
palm about z (`THUMB_OPPOSE` 0.30 rad at finger_open 1) — the game's JointPose mirror is still the single
`fingerOpen` for all four fingers.
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)

import argparse
import math
import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import modelsheet as ms

# The look's garment bits (port/3D/models3d_draw.hpp, PedOutfitBits): the model carries every layer from
# build_ped.py and the renderer draws the ones the outfit names.
SHORT_SLEEVES = 1 << 0
BARE_ARMS = 1 << 1
VEST = 1 << 2
GLOVES = 1 << 3
DUTY_BELT = 1 << 4
BOOTS = 1 << 5
CARGO_PANTS = 1 << 6
HELMET = 1 << 7
JACKET = 1 << 8
ROLLED_SLEEVES = 1 << 9
WATCH = 1 << 10
MANNEQUIN = 1 << 11    # the store dummy (the NEKKID cheat's look): hides every other ped part
VEST_BADGE = 1 << 12   # the SWAT chest star (the sketch-SWAT2 star on the vest)
PADS = 1 << 13         # the hi-vis vest's shoulder pads
HOODIE = 1 << 14       # the hooded sweatshirt: shell, hood down the back, kangaroo pocket, ribbed hem and cuffs
SWEATER = 1 << 15      # the knit sweater: closed pullover, ribbed hem, cuffs and crew neck
BOMBER = 1 << 16       # the bomber jacket: ribbed waistband and cuffs, zip, stand collar, welt pockets
COAT = 1 << 17         # the long coat: closed to the hips, a skirt to the knee, belt, lapels, buttons
OVERSHIRT = 1 << 18    # the open overshirt over the tee: open front, shirt collar, flap chest pockets
OUTER = JACKET | HOODIE | SWEATER | BOMBER | COAT | OVERSHIRT
TEE = SHORT_SLEEVES | BARE_ARMS | OUTER
# Not an outfit bit in the game: the cigarette is drawn while Instance::mSmoke is on (models3d_draw.cpp PedWears),
# and a strip of a smoking body passes it here the same way (a bit above the outfit's own).
SMOKING = 1 << 16


def ped_visible(name, hair=0, beard=0, face=0, outfit=0):
    """PedWears / the variant filter in models3d_draw.cpp: whether this material is drawn for the instance."""
    if "ped_mannequin" in name:
        return bool(outfit & MANNEQUIN)
    if outfit & MANNEQUIN:
        return False
    if (outfit & HELMET) and name.startswith("ped_hair_"):
        return False
    if "ped_helmet" in name:
        return bool(outfit & HELMET)
    if "ped_cig" in name or "ped_ember" in name:
        return bool(outfit & SMOKING)
    if name.startswith("ped_hair_"):
        return int(name[9]) == hair if len(name) > 9 and name[9].isdigit() else True
    if name.startswith("ped_beard_") and len(name) > 10 and name[10].isdigit() and int(name[10]) != beard:
        return False
    if len(name) >= 3 and name[-3] == "_" and name[-2] == "f" and name[-1] in "01234567":
        if int(name[-1]) != face:
            return False
    if "ped_sleeve_long" in name:
        return (outfit & (SHORT_SLEEVES | BARE_ARMS | OUTER | ROLLED_SLEEVES)) == 0
    if "ped_sleeve_short" in name:
        return (outfit & SHORT_SLEEVES) != 0
    if "ped_sleeve_jacket" in name:
        return (outfit & JACKET) != 0 and (outfit & ROLLED_SLEEVES) == 0
    if "ped_sleeve_rolled" in name:
        return (outfit & ROLLED_SLEEVES) != 0
    for _sleeve, _bit in (("ped_sleeve_hoodie", HOODIE), ("ped_sleeve_sweater", SWEATER),
                          ("ped_sleeve_bomber", BOMBER), ("ped_sleeve_coat", COAT),
                          ("ped_sleeve_overshirt", OVERSHIRT)):
        if _sleeve in name:
            return (outfit & _bit) != 0
    if "ped_jacket" in name:
        return (outfit & JACKET) != 0
    for _garment, _bit in (("ped_hoodie", HOODIE), ("ped_sweater", SWEATER), ("ped_bomber", BOMBER),
                           ("ped_coat", COAT), ("ped_overshirt", OVERSHIRT)):
        if _garment in name:
            return (outfit & _bit) != 0
    if "ped_zip" in name:
        return (outfit & JACKET) != 0
    if "ped_placket" in name or "ped_button" in name:
        return (outfit & TEE) == 0
    if "ped_collar_crew" in name:
        return (outfit & TEE) != 0
    if "ped_collar" in name:
        return (outfit & TEE) == 0
    if "ped_watch" in name:
        return (outfit & WATCH) != 0
    if "ped_vest_badge" in name:
        return (outfit & VEST_BADGE) != 0
    if "ped_vest_pad" in name:
        return (outfit & PADS) != 0
    if "ped_vest" in name:
        return (outfit & VEST) != 0
    if "ped_gloves" in name:
        return (outfit & GLOVES) != 0
    if "ped_pouch" in name or "ped_holster" in name:
        return (outfit & DUTY_BELT) != 0
    if "ped_pants_pocket" in name:
        return (outfit & CARGO_PANTS) != 0
    if "ped_shoes_boot" in name:
        return (outfit & BOOTS) != 0
    if "ped_shoes_low" in name:
        return (outfit & BOOTS) == 0
    return True


def read_ped(path, hair=0, beard=0, face=0, outfit=0, draw_all=False):
    gltf, binary = ms.read_glb(path)
    nodes = gltf["nodes"]
    joints = list(gltf["skins"][0]["joints"])
    names = {i: nodes[i].get("name", "?") for i in joints}
    skin = gltf["skins"][0]
    ibm = ms.read_accessor(gltf, binary, skin["inverseBindMatrices"]).reshape(-1, 4, 4)
    prims = []
    for mesh in gltf["meshes"]:
        for prim in mesh["primitives"]:
            material = gltf["materials"][prim["material"]]
            mat = material.get("name", "?")
            if not draw_all and not ped_visible(mat, hair, beard, face, outfit):
                continue
            attrs = prim["attributes"]
            pos = ms.read_accessor(gltf, binary, attrs["POSITION"])
            nrm = ms.read_accessor(gltf, binary, attrs["NORMAL"])
            jt = ms.read_accessor(gltf, binary, attrs["JOINTS_0"]).astype(int)
            wt = ms.read_accessor(gltf, binary, attrs["WEIGHTS_0"])
            idx = ms.read_accessor(gltf, binary, prim["indices"]).astype(np.int64).ravel()
            colour = ms.material_colour(mat)
            if colour is None:
                factor = material.get("pbrMetallicRoughness", {}).get("baseColorFactor", [0.75, 0.75, 0.75, 1.0])
                colour = tuple(factor[:3])
            prims.append((pos, nrm, jt, wt, idx, mat, colour))
    parents = {}
    for i, n in enumerate(nodes):
        for c in n.get("children", []):
            parents[c] = i
    transl = {i: np.array(nodes[i].get("translation", [0, 0, 0]), dtype=np.float64) for i in range(len(nodes))}
    return {"gltf": gltf, "joints": joints, "names": names, "ibm": ibm, "prims": prims, "parents": parents,
            "transl": transl, "skinjoints": skin["joints"]}


def rot_x(a):
    c, s = math.cos(a), math.sin(a)
    m = np.eye(4)
    m[1, 1], m[1, 2], m[2, 1], m[2, 2] = c, -s, s, c
    return m


def rot_y(a):
    c, s = math.cos(a), math.sin(a)
    m = np.eye(4)
    m[0, 0], m[0, 2], m[2, 0], m[2, 2] = c, s, -s, c
    return m


def rot_z(a):
    c, s = math.cos(a), math.sin(a)
    m = np.eye(4)
    m[0, 0], m[0, 1], m[1, 0], m[1, 1] = c, -s, s, c
    return m


def twist_roll_lean(yaw, roll, lean):
    return rot_y(yaw) @ rot_z(roll) @ rot_x(lean)


def smoothstep01(e0, e1, v):
    t = 0.0 if v < e0 else (1.0 if v > e1 else (v - e0) / (e1 - e0))
    return t * t * (3.0 - 2.0 * t)


# The two-handed gun hold (models3d_draw.cpp JointPose, two-handed branch): the carry and the aim pose of each arm,
# {twist, roll, lean, elbow, wrist, wrist_yaw} — twist about the arm's own axis (a shoulder has it, and without it
# the hand cannot turn the gun upright), then the swing out (roll) and forward (lean), the elbow, and the hand's
# own bend (wrist) and sideways tilt (wrist_yaw: Rz about the hand's lateral axis, which swings the muzzle left and
# right without moving the arm). The right arm carries the weapon attached to Hand.R, the left palm sits on the
# weapon's fore-end (SUPPORT_POSED in tools/models/blender/build_weapon.py: 4.2 cm down the barrel, a little under
# the bore — the weapons are built at 0.72 of the icon design space). The aim pose points the barrel dead ahead of the body — at the crosshair — within a degree, level and
# upright; the carry holds it low with the muzzle down. Between the two poses the arms blend with the game's
# `attack` flag.
# Synced with models3d_draw.cpp kTwoHandCarry / kTwoHandAim (turn 753's re-solve: carry yaw 10.9 -> 0 deg, cant
# 72.9 -> 77.9, aim cant 87.4 -> 90, yaw 1.5 -> 0; the Python copy had kept the pre-753 numbers, turn 802).
TWO_HAND_CARRY = ((0.226, 0.436, -0.284, 2.792, -1.145, 0.463), (1.134, -1.030, 0.424, 0.475, 0.000, 0.000))
TWO_HAND_AIM = ((0.216, 0.733, 0.182, 2.661, -1.226, 0.812), (1.006, -1.271, 0.572, 0.295, 0.000, 0.000))
# Turn 803: the two-handed gun at rest (the player's, not aiming) — lowered to the right thigh, the left arm free
# (TWO_HAND_REST's left row is unused: the left arm takes the free arm's pose). models3d_draw.cpp kTwoHandRest.
TWO_HAND_REST = ((0.000, 0.140, 0.120, 0.320, 0.000, 0.000), (0.000, 0.000, 0.000, 0.160, 0.000, 0.000))
# Turn 803: per weapon type (weapon_type 0..10): {restSwing, runFold, aimSway, runLift} — how the weapon arm swings
# with the step at rest, how far a run tucks it up, the vertical give of the aimed gun and how far the run lifts the
# carried gun's muzzle off the road (models3d_draw.cpp kWeaponMotion; turn 979 added runLift).
WEAPON_MOTION = ((0.45, 0.30, 0.030, 0.36), (0.34, 0.36, 0.026, 0.44), (0.16, 0.22, 0.016, 0.30),
                 (0.45, 0.30, 0.030, 0.36), (0.55, 0.20, 0.030, 0.16), (0.55, 0.20, 0.030, 0.16),
                 (0.24, 0.28, 0.020, 0.42), (0.55, 0.30, 0.030, 0.22), (0.22, 0.26, 0.018, 0.44),
                 (0.30, 0.32, 0.024, 0.42), (0.42, 0.30, 0.030, 0.36))

# The cigarette drag (models3d_draw.cpp JointPose, the smoke branches): the right arm's pose with the cigarette at
# the lips — {twist, roll, lean, elbow, wrist, wrist_yaw}, the same layout as the two-hand hold — solved so the tip
# of the cigarette in the hand sits on the mouth (the white paper + ember are part of the ped model, weighted to
# Hand.R; tools/models/blender/build_ped.py).
SMOKE_POSE = (-1.074, 0.038, 0.746, 2.393, -0.213, -0.09)
# How far each finger follows `finger_open` (JointPose, the four-finger branch): the index opens fully, the middle,
# ring and little keep more of their curl, so an opened hand fans out instead of opening as one plate.
FINGER_OPEN = {"Index": 1.00, "Middle": 0.94, "Ring": 0.84, "Little": 0.70}
# The thumb's opposition across the palm as the hand opens (radians at finger_open 1, about z on top of the x opening).
THUMB_OPPOSE = 0.42
# The thumb's forward swing when the hand opens (about x, proximal and distal bone): a thumb hanging down
# along the palm's front face needs only a little, or it lifts off the palm like a horn.
THUMB_OPEN_PROX = 0.35
THUMB_OPEN_DIST = 0.25
# The cigarette's tip in the right hand's rest frame: the hand joint's own rest position less the offset the
# builder puts the tube at (build_ped.py: wr[0] + 0.0052, wr[1] - 0.0410, -0.0052).
CIGARETTE_TIP_OFFSET = (0.0052, -0.0410, -0.0052)


def arm_pose(twist, roll, lean):
    """A shoulder: the limb's own twist first — the arm hangs along -y, so a twist is a turn about y, and it is what
    rolls the palm (and the gun in it) — then the swing: `lean` forward and `roll` out to the side."""
    return rot_z(roll) @ rot_x(lean) @ rot_y(twist)


def blend_pose(a, b, t):
    """`a` to `b` by `t`: the rotations mixed and put back on the unit sphere (an nlerp: an exact slerp is not worth
    its cost for the under-a-radian turns a blend here joins), the translation mixed straight."""
    if t <= 0.0:
        return a
    if t >= 1.0:
        return b
    m = (1.0 - t) * a + t * b
    x = m[:3, 0]
    x = x / np.linalg.norm(x)
    y = m[:3, 1] - x * float(np.dot(x, m[:3, 1]))
    y = y / np.linalg.norm(y)
    out = np.eye(4)
    out[:3, 0], out[:3, 1], out[:3, 2] = x, y, np.cross(x, y)
    out[:3, 3] = m[:3, 3]
    return out


def skew_stride(leg):
    """The swing of a leg over the cycle, skewed the way a real step is: the stance (the foot on the road, the hip
    going from in front of the body to behind it) takes longer than the swing back round. A plain sine spends half
    the cycle on each, which is what made the legs look metronomic."""
    return math.sin(leg + 0.22 * math.sin(leg))


def joint_pose(name, phase, amp=1.0, run=0.0, weapon=0.0, attack=0.0, punch=-1.0, recoil=0.0, smoke=0.0, idle=0.0,
                rest=0.0, look=0.0, weapon_type=0):
    """One joint's pose for the body outside a fight (or inside one: `punch` >= 0). models3d_draw.cpp JointPose(),
    branch for branch. Phase 0 is the leg passing under the body going forward, pi/2 the heel strike, 3*pi/2 the
    toe-off; the other leg is half a cycle behind. `amp` is the stride size (0 a standing body), `run` how far the
    walk has turned into a run (0..1). Weapon classes mirror the renderer: 1 one-handed gun, 2 two-handed long gun,
    3 thrown weapon, 4 a pistol in each hand (weapon_type 10: both arms take the one-handed pose, the left mirrored);
    `punch` is the game's Punching_4 progress 0..1 (-1 when not fighting), `recoil` the shot's
    kick 0..1, `attack` the game's aim/fire flag, `smoke` the smoking drag, `idle` the clock (seconds) a body
    standing still breathes and shifts its weight on, `rest` how far a carried gun sits in the rest hold (1, the
    weapon lowered by the thigh) instead of the mid-height carry (0) — the player's AIM control raises it through
    `attack` — and `look` a world yaw (radians) the head is turned towards: the neck joints and the head share it
    (0.20 / 0.30 / 0.50), the glance a pedestrian throws after the player."""
    left = ".L" in name
    leg = phase if left else phase + math.pi
    stride = skew_stride(leg)
    run = max(0.0, min(1.0, run))
    amp = max(0.0, min(1.0, amp))
    swing = (0.56 + 0.28 * run) * amp * stride
    knee = 0.07 + (0.92 + 0.34 * run) * amp * max(0.0, math.sin(leg + 1.42)) + \
        0.17 * amp * max(0.0, math.sin(leg + 0.62))
    # The arm swings against its own side's leg, but a shade late: a real arm follows the leg instead of being
    # welded to it, and that small lag is most of what separates a body that walks from a puppet that ticks.
    arm_stride = -skew_stride(leg - 0.16)
    armed = 1.0 if weapon > 0.0 else 0.0
    arm_swing = 0.40 * amp * (1.0 + 0.55 * run) * arm_stride * (1.0 - 0.80 * armed)
    elbow = 0.42 * amp * (0.30 + 0.70 * max(0.0, math.sin(leg + math.pi + 1.15)))
    two_handed = 1.0 if 1.5 < weapon < 2.5 else 0.0
    throwable = 1.0 if 2.5 < weapon < 3.5 else 0.0
    paired = 1.0 if weapon > 3.5 else 0.0
    rc = max(0.0, min(1.4, recoil))
    p_ext = p_wind = 0.0
    if punch >= 0.0:
        t = min(1.0, punch)
        s = math.sin(math.pi * t)
        p_ext = s * s
        p_wind = 1.0 - smoothstep01(0.22, 0.55, t)
    # A body holding a gun on a target squares its shoulders on it: the chest takes back the torso's twist and roll
    # (see the Chest branch). `gun_aim` is how far the gun is up on the target (0 carried, 1 aimed).
    gun_aim = attack if (weapon > 0.0 and throwable < 0.5) else 0.0
    # Turn 790: the rest hold of a carried gun, and the aim stance — the feet apart, the left forward and the right
    # back, the knees softened, fading out with the stride as a running body has no time to plant them.
    rest = max(0.0, min(1.0, rest))
    # Turn 800: the head's look (a world yaw) goes to the joints negated: a positive joint yaw turns the face to the
    # body's right, while a positive world yaw goes to the body's left.
    look_yaw = -max(-1.2, min(1.2, look))
    # Turn 803: the weapon's own walk and run character, the rest hold of the carried gun, the swing of a step, and
    # the give of an aimed gun.
    rest_swing, run_fold, aim_sway, run_lift = WEAPON_MOTION[max(0, min(10, int(weapon_type)))]
    rest_hold = rest * (1.0 - attack)

    def two_hand(arm, k):
        return TWO_HAND_CARRY[arm][k] + (TWO_HAND_AIM[arm][k] - TWO_HAND_CARRY[arm][k]) * attack + \
            (TWO_HAND_REST[arm][k] - TWO_HAND_CARRY[arm][k]) * rest_hold

    step_swing = 0.40 * amp * (1.0 + 0.55 * run) * arm_stride
    # Turn 979: the carried gun's arm swings with the stride in a run as well as in a walk (the run used to cut its
    # swing in half, so the gun arm hung frozen on the chest while the legs and the free arm ran).
    rest_step = rest_hold * rest_swing * step_swing * (1.0 - 0.10 * run)
    aim_give = gun_aim * aim_sway * amp * math.sin(leg + math.pi)
    # Turn 803: the elbow lifts the lowered gun to the hip with the run and the step, and the wrist tips it back the
    # same amount — the carried gun keeps pointing at the road.
    rest_tuck = rest_hold * (run_fold * run + 0.35 * elbow)
    # Turn 979: ... and in a run the muzzle comes up off the road (run_lift: a runner does not carry his pistol aimed
    # at his own feet), with the elbow giving a little with each step (rest_bob: the hand rides the stride's bounce).
    rest_lift = rest_hold * run_lift * run
    rest_bob = rest_hold * 0.10 * amp * (1.0 + 0.5 * run) * max(0.0, math.sin(leg + math.pi + 1.15))
    # Turn 985: the pitch the carried gun's barrel takes from the step's swing of the whole arm (rest_step) and from
    # the shoulder's bob. The wrist takes it back, so the gun bobs with the hand at his side without waving at the
    # road: the pistol's barrel swept 30 degrees in a walk and 43 in a run, now 10 and 18.
    rest_line = rest_step + rest_hold * 0.05 * amp * math.sin(leg + math.pi)
    stance = gun_aim * (1.0 - 0.55 * amp)
    swing += (0.10 if left else -0.14) * stance
    knee += 0.11 * stance
    # The fingers (models3d_draw.cpp JointPose, `fingerOpen`): the hand mesh is modelled closed round a weapon's
    # grip, so the rest pose is a grip and the finger bones only open it — 0 shut, 1 a flat hand. A hand on a gun
    # stays shut; the throwing hand is shut while carried and opens as the throw releases (p_ext); a punch is a
    # fist; the cigarette hand barely opens; a bare hand hangs half open.
    finger_open = 0.55
    if weapon > 0.0 and throwable < 0.5:
        finger_open = 0.0
    elif throwable > 0.5 and not left:
        finger_open = 0.10 + 0.95 * p_ext if punch >= 0.0 else 0.0
    elif punch >= 0.0:
        finger_open = 0.0
    elif smoke > 0.01 and not left:
        finger_open = 0.55 * (1.0 - smoke) + 0.16 * smoke
    finger_open = 0.0 if finger_open < 0.0 else (1.0 if finger_open > 1.0 else finger_open)
    # A standing body is not a statue: it breathes, its weight drifts from foot to foot and it looks about. `still`
    # is how much of that shows (nothing while the legs are carrying him somewhere), and `idle` is the clock.
    still = 1.0 - 2.2 * amp - run
    still = 0.0 if still < 0.0 else (1.0 if still > 1.0 else still)
    breathe = math.sin(idle * 1.35)
    sway = math.sin(idle * 0.85)
    look = math.sin(idle * 0.31 + 0.7)
    if "Hip" in name:
        return twist_roll_lean(0.0,
                               (-0.055 * amp - 0.03 * run + 0.100 * stance) if left
                               else (0.055 * amp + 0.03 * run - 0.100 * stance), swing * 0.70)
    if "Thigh" in name:
        return twist_roll_lean(0.0, (-0.035 * amp + 0.050 * stance) if left else (0.035 * amp - 0.050 * stance),
                               swing * 0.30)
    if "Calf" in name:
        return rot_x(-knee)
    if "Foot" in name:
        heel = 0.20 * amp * max(0.0, math.sin(leg - 0.35))
        return rot_x(-(swing - knee) * 0.85 + heel)
    if "Toe" in name:
        return rot_x(0.34 * amp * max(0.0, math.sin(leg - 2.95)))
    if "UpperArm" in name:
        away = 0.085 * (0.55 + 0.45 * amp) + 0.07 * run
        bob = 0.05 * amp * math.sin(leg + math.pi)
        if smoke > 0.01 and not left and weapon <= 0.0 and punch < 0.0:
            return arm_pose(SMOKE_POSE[0] * smoke, away * (1.0 - smoke) + SMOKE_POSE[1] * smoke,
                            SMOKE_POSE[2] * smoke)
        if weapon > 0.0 and throwable < 0.5:
            if two_handed > 0.5:
                arm = 1 if left else 0
                if left and rest_hold > 0.001:
                    free_swing = arm_swing / max(1.0 - 0.80 * armed, 1e-6) * \
                        (1.0 - (0.45 - 0.25 * rest) * armed)
                    free_roll = away * (1.0 - 0.6 * attack)
                    free_lean = free_swing * (1.0 - 0.7 * attack) + 0.10 * attack
                    hold = 1.0 - rest_hold
                    return arm_pose(two_hand(1, 0) * hold, free_roll + (two_hand(1, 1) - free_roll) * hold,
                                    free_lean + (two_hand(1, 2) - free_lean) * hold)
                return arm_pose(two_hand(arm, 0), two_hand(arm, 1),
                                two_hand(arm, 2) + (0.0 if left else rest_step + aim_give))
            if left and paired < 0.5:
                free_swing = arm_swing / max(1.0 - 0.80 * armed, 1e-6) *                     (1.0 - (0.45 - 0.25 * rest) * armed)
                return twist_roll_lean(0.0, away * (1.0 - 0.6 * attack),
                                       free_swing * (1.0 - 0.7 * attack) + 0.10 * attack)
            # Waiting in a ready carry the pistol hangs lower and gives with the steps; raised to the aim it is
            # steady — the stride's bob came through the arm and pointed the barrel 10 degrees up every step. With
            # a pistol in each hand the left arm takes the same pose with its roll negated (the left arm's axis
            # points the other way, so the roll that brings the right hand in swings the left one out). Turn 790:
            # in the rest hold (`rest` 1, not aiming) the arm hangs almost straight and the gun points at the road by
            # the thigh instead of the mid-height carry.
            carry = 0.26 + 0.05 * amp * (1.0 - attack) - 0.14 * rest_hold
            roll = 0.10 + 0.03 * attack + 0.04 * rest_hold
            return twist_roll_lean(0.0, -roll if left else roll,
                                   carry + 0.20 * attack + bob * (1.0 - gun_aim) + 0.05 * rc +
                                   0.018 * still * breathe * rest_hold + rest_step + aim_give)
        if throwable > 0.5:
            if left:
                if punch >= 0.0:
                    return twist_roll_lean(0.0, -0.20, 0.40 + 0.55 * p_ext)
                return twist_roll_lean(0.0, away, arm_swing)
            bob = 0.04 * amp * math.sin(leg + math.pi)
            if punch >= 0.0:
                return twist_roll_lean(0.0, 0.18, 0.25 + 1.20 * p_ext + 0.45 * p_wind)
            return twist_roll_lean(0.0, 0.08, 0.22 + 0.10 * attack + bob + rest_step)
        if punch >= 0.0:
            if left:
                return twist_roll_lean(0.0, -0.28 - 0.10 * p_ext, 0.50 + 0.15 * p_ext)
            return twist_roll_lean(0.0, 0.10 + 0.12 * p_ext, 0.20 + 1.15 * p_ext)
        return twist_roll_lean(0.0, (away if left else -away) + 0.020 * still * breathe, arm_swing + 0.012 * still * breathe)
    if "Shoulder" in name:
        if punch >= 0.0 and not left:
            return twist_roll_lean(0.0, 0.0, 0.05 + 0.28 * p_ext)
        if weapon > 0.0 and throwable < 0.5:
            # The gun and both arms ride on the chest, and the chest leans into a run and into the aim; the
            # shoulders take that lean back out so the barrel keeps one pitch. The step's own sway is cut as the
            # sights come up: a steady aim, a loose carry. Turn 979: the carry's sway grows with the run (both
            # shoulder joints turn together, so the two hands stay on the gun) — the carried gun gave nothing with
            # the steps and read as frozen on a running body.
            return twist_roll_lean(0.0, 0.0, 0.09 * amp + 0.45 * run + 0.11 * attack +
                                   (0.03 * amp + 0.055 * run * amp) * math.sin(leg + math.pi) *
                                   (1.0 - 0.6 * gun_aim))
        roll = arm_swing * 0.15
        return twist_roll_lean(0.0, roll if left else -roll, 0.06 * amp * max(0.0, arm_stride) + 0.012 * still * breathe)
    if "ForeArm" in name:
        if weapon > 0.0 and throwable < 0.5:
            if two_handed > 0.5:
                arm = 1 if left else 0
                fold = two_hand(arm, 3) + 0.10 * rc * (0.0 if left else 1.0)
                if left and rest_hold > 0.001:
                    free_fold = 0.16 + 0.20 * amp + elbow + 0.55 * run + 0.10 * attack
                    fold = free_fold + (fold - free_fold) * (1.0 - rest_hold)
                elif not left:
                    fold += rest_tuck + rest_bob
                return rot_x(fold)
            if left and paired < 0.5:
                return rot_x(0.16 + 0.20 * amp + elbow + 0.55 * run + 0.10 * attack)
            return rot_x(0.62 - 0.30 * rest_hold + 0.45 * attack + 0.22 * rc +
                         0.10 * amp * (1.0 - attack) + 0.015 * still * breathe * rest_hold + rest_tuck + rest_bob)
        if throwable > 0.5:
            if left:
                if punch >= 0.0:
                    return rot_x(0.70 + 0.15 * p_ext)
                return rot_x(0.16 + 0.20 * amp + elbow + 0.55 * run)
            if punch >= 0.0:
                return rot_x(0.15 + 1.45 * p_wind)
            return rot_x(0.95 + 0.15 * attack + rest * (1.0 - attack) * run_fold * run)
        if punch >= 0.0:
            if left:
                return rot_x(1.40 - 0.15 * p_ext)
            return rot_x(0.15 + 1.15 * (1.0 - p_ext))
        if smoke > 0.01 and not left and weapon <= 0.0 and punch < 0.0:
            return rot_x((0.16 + 0.20 * amp + elbow) * (1.0 - smoke) + SMOKE_POSE[3] * smoke)
        return rot_x(0.16 + 0.20 * amp + elbow + 0.55 * run + 0.03 * still * breathe)
    if any(finger in name for finger in ("Index", "Middle", "Ring", "Little")):
        # The four fingers curl and uncurl about z — the knuckle row's own axis (tools/models/peds.py
        # `_finger_bones`); the distal bone folds further so the opened hand is flat. The left hand's axis points
        # the other way, so its angles are negated. The little finger keeps more of its curl than the index
        # (FINGER_OPEN): an opened hand fans out instead of opening like one plate.
        distal = "2." in name
        finger = next(key for key in FINGER_OPEN if name.startswith(key))
        open_k = finger_open * FINGER_OPEN[finger]
        angle = 1.75 * math.sqrt(open_k) if distal else 1.35 * open_k
        return rot_z(angle if left else -angle)
    if "Thumb" in name:
        # The thumb opens forwards, out of the palm, about x — the same on both hands — and opposes across the
        # palm about z as the hand opens (THUMB_OPPOSE).
        distal = "2." in name
        oppose = THUMB_OPPOSE * finger_open * (1.0 if left else -1.0)
        return rot_x(finger_open * (THUMB_OPEN_DIST if distal else THUMB_OPEN_PROX)) @ rot_z(oppose)
    if "Hand" in name:
        if smoke > 0.01 and not left and weapon <= 0.0 and punch < 0.0:
            return twist_roll_lean(0.0, SMOKE_POSE[5] * smoke,
                                   0.10 * amp * max(0.0, math.sin(leg + math.pi + 0.2)) * (1.0 - smoke) +
                                   SMOKE_POSE[4] * smoke)
        if punch >= 0.0:
            if left:
                return rot_x(0.10 - 0.10 * p_ext)
            if throwable > 0.5:
                return rot_x(0.25 - 0.35 * p_ext + 0.35 * p_wind)
            return rot_x(0.10 + 0.20 * p_ext)
        if weapon > 0.0 and throwable < 0.5 and two_handed > 0.5:
            arm = 1 if left else 0
            # Turn 979: the wrist takes back the elbow's tuck less the run's muzzle lift (rest_lift) and half the
            # step's bob (rest_bob), so the carried gun points forward-down instead of at the road and rides the
            # step. Turn 985: and the step's swing of the whole arm (rest_step), which swept the lowered muzzle.
            return twist_roll_lean(0.0, two_hand(arm, 5),
                                   two_hand(arm, 4) - (0.0 if left else rest_tuck + 0.5 * rest_bob - rest_lift + rest_step))
        # The wrist follows the forearm with a lag so the hand does not look welded on; holding a sight on a target
        # the wrist is what steadies the gun, so the lag goes out as the aim comes up. Turn 803: at rest the wrist
        # also takes back the elbow's tuck; turn 979 adds the run's muzzle lift and the step's bob; turn 985 the
        # step's swing of the arm (rest_line), which kept the pistol's muzzle sweeping.
        return rot_x(0.10 * amp * max(0.0, math.sin(leg + math.pi + 0.2)) * (1.0 - gun_aim) - rest_tuck -
                     0.5 * rest_bob + rest_lift - rest_line)
    if "Pelvis" in name:
        yaw = 0.10 * amp * stride
        if punch >= 0.0 and throwable < 0.5:
            yaw -= 0.10 * p_ext
        # The hip drops on the side of the leg that is off the ground (it is mid-swing at phase 0 for the left leg),
        # and the whole body drifts over the foot that is carrying it.
        m = twist_roll_lean(yaw, -0.055 * amp * math.cos(phase) + 0.014 * still * sway,
                            -0.05 * run + 0.015 * rc)
        m[1, 3] -= 0.0075 * amp * (1.0 - math.cos(2.0 * phase)) * (1.0 + 0.5 * run) + 0.005 * stance
        m[0, 3] += -0.0042 * amp * math.cos(phase) + 0.0016 * still * sway
        return m
    if "Spine3" in name:
        yaw = -0.04 * amp * stride
        if punch >= 0.0:
            yaw += (0.06 * p_wind - 0.05 * (1.0 - p_wind)) if throwable > 0.5 else -0.05 * p_ext
        return twist_roll_lean(yaw, 0.04 * amp * math.cos(phase) + 0.006 * still * sway,
                               -(0.02 * amp + 0.07 * run) + 0.004 * still * breathe)
    if "Spine2" in name:
        yaw = -0.04 * amp * stride
        if punch >= 0.0:
            yaw += (0.05 * p_wind - 0.04 * (1.0 - p_wind)) if throwable > 0.5 else -0.05 * p_ext
        return twist_roll_lean(yaw, 0.04 * amp * math.cos(phase) + 0.008 * still * sway,
                               -(0.02 * amp + 0.06 * run) + 0.02 * rc + 0.005 * still * breathe)
    if "Spine" in name:
        yaw = -0.05 * amp * stride
        if punch >= 0.0:
            yaw += (0.12 * p_wind - 0.10 * (1.0 - p_wind)) if throwable > 0.5 else -0.10 * p_ext
        return twist_roll_lean(yaw, 0.07 * amp * math.cos(phase) + 0.008 * still * sway,
                               -0.06 * run + 0.02 * rc + 0.006 * still * breathe)
    if "Chest" in name:
        yaw = -0.10 * amp * stride * (1.0 - 0.6 * armed)
        lean = -(0.05 * amp + 0.21 * run + 0.05 * attack)
        if weapon > 0.0 and throwable < 0.5:
            lean -= 0.06 * attack
            yaw += 0.06 * two_handed * attack
            lean += (0.05 + 0.06 * two_handed) * rc
        if punch >= 0.0:
            if throwable > 0.5:
                yaw += 0.32 * p_wind - 0.34 * p_ext
            else:
                yaw -= 0.34 * p_ext
            lean -= 0.12 * p_ext
        # Aiming squares the shoulders on the target: the chest takes back the yaw and the roll the hips and the
        # three spine joints have put on it at this stride (hips 0.10 - spines 0.13 = -0.03, and the chest's own
        # -0.10 * (1 - 0.6) = -0.04), so the gun riding on it keeps its line instead of sweeping ±5° with every step.
        yaw += gun_aim * 0.07 * amp * stride
        roll = -0.12 * amp * math.cos(phase) + 0.006 * still * sway + gun_aim * 0.025 * amp * math.cos(phase)
        return twist_roll_lean(yaw, roll, lean - 0.014 * still * breathe)
    if "Neck2" in name:
        yaw = 0.025 * amp * stride
        if punch >= 0.0:
            yaw += (-0.05 * p_wind + 0.05 * p_ext) if throwable > 0.5 else 0.05 * p_ext
        return twist_roll_lean(yaw + 0.030 * still * look + 0.20 * look_yaw, 0.015 * amp * math.cos(phase),
                               0.015 * amp + 0.004 * still * breathe + 0.10 * run + 0.02 * attack)
    if "Neck" in name:
        yaw = 0.04 * amp * stride
        if punch >= 0.0:
            yaw += (-0.12 * p_wind + 0.12 * p_ext) if throwable > 0.5 else 0.12 * p_ext
        return twist_roll_lean(yaw + 0.045 * still * look + 0.30 * look_yaw, 0.03 * amp * math.cos(phase),
                               0.03 * amp - 0.006 * still * breathe + 0.20 * run + 0.03 * attack)
    if "Head" in name:
        yaw = 0.05 * amp * stride
        if punch >= 0.0:
            yaw += (-0.10 * p_wind + 0.10 * p_ext) if throwable > 0.5 else 0.10 * p_ext
        return twist_roll_lean(yaw + 0.050 * still * look + 0.50 * look_yaw,
                               0.05 * amp * math.cos(phase) + 0.018 * still * sway,
                               0.02 * amp * (1.0 - math.cos(2.0 * phase)) - 0.12 * smoke - 0.012 * still * breathe
                               + 0.10 * run + 0.01 * attack)
    return np.eye(4)


def joint_anim(name, phase, amp=1.0, run=0.0, weapon=0.0, attack=0.0, punch=-1.0, recoil=0.0, smoke=0.0,
               idle=0.0, guard=None, rest=0.0, look=0.0, weapon_type=0):
    """models3d_draw.cpp JointAnim(): the pose of `joint_pose` plus the fighting pose (the punch, a thrown weapon's
    throw) blended over it by `guard` — a body raising its fists gets there over a few frames instead of snapping
    from the walk into a guard. `guard` defaults to 1 whenever `punch` is given, which is the plain punch pose.
    `rest` is the rest hold of a carried gun and `look` the head's own turn (joint_pose)."""
    base = joint_pose(name, phase, amp, run, weapon, attack, -1.0, recoil, smoke, idle, rest, look, weapon_type)
    if guard is None:
        guard = 1.0 if punch >= 0.0 else 0.0
    if guard <= 0.0:
        return base
    fighting = joint_pose(name, phase, amp, run, weapon, attack, 1.0 if punch < 0.0 else punch, 0.0, smoke, idle,
                          rest, look, weapon_type)
    return blend_pose(base, fighting, guard)


def prone_anim(name, t, pose=0, dir=0):
    """models3d_draw.cpp ProneAnim(): the limbs go limp over the fall (`t` 0..1) into the game's lying sprites
    (offsets 72/80/156/157): arms spread beside the body with elbows out, legs trailing; `pose` 1 is the twisted
    pair (left leg drawn up, right arm across the chest). `dir` 1 is a body on its back, 0 face down: the whole
    body is tipped over by the renderer's uProne, so a rotation towards the model's front is up on the back and
    down when face down — the arms and legs follow that side, or a face-down body's limbs push into the pavement
    and a body on its back waves in the air. The angles were read off the posed mesh against the ground plane
    (arm and foot heights within ~1 cm of the pavement)."""
    out = np.eye(4)
    k = max(0.0, min(1.0, t))
    if k <= 0.0:
        return out
    left = ".L" in name
    twist = 1.0 if pose else 0.0
    back = bool(dir)
    front = 1.0 if back else -1.0  # towards the model's front, read in the ground's frame
    # The collapse itself, models3d_draw.cpp ProneAnim: a body going down does not hinge at the ankles like a plank.
    # In the middle of the fall the knees give way and the pelvis sinks, the torso folds and the arms come down
    # towards the ground; the buckle peaks half way (0 at both ends), so the standing body and the lying pose are
    # unchanged and only the way the body gets there is different.
    buckle = math.sin(math.pi * k)
    if "Hip" in name:
        return twist_roll_lean(0.0, (-0.08 if left else 0.08) * k, 0.52 * buckle)
    if "Thigh" in name:
        roll = (-0.16 if left else 0.16) * k
        bend = ((0.42 if back else 0.15) if left else 0.0) * twist * k + 0.24 * buckle
        return twist_roll_lean(0.0, roll, bend)
    if "Calf" in name:
        if twist > 0.5 and left:
            knee = (1.20 if back else 0.80) * k
        else:
            knee = ((0.35 if back else 0.15) if not twist else (0.20 if back else 0.15)) * k
        return rot_x(-(knee + 0.95 * buckle))
    if "Foot" in name:
        return rot_x((0.16 if left else 0.22) * k * front - 0.18 * buckle)
    if "UpperArm" in name:
        if twist > 0.5:
            roll = 1.50 if left else 0.45
            lean = -0.45 if back else (-0.08 if left else 0.05)
        else:
            roll = 1.05 if left else -1.05
            lean = -0.42 if back else 0.22
        return twist_roll_lean(0.0, roll * k, lean * k + 0.42 * buckle)
    if "Shoulder" in name:
        return twist_roll_lean(0.0, 0.0, 0.10 * k * front)
    if any(finger in name for finger in ("Index", "Middle", "Ring", "Little")):
        # A lying body's fingers slacken a little more (models3d_draw.cpp ProneAnim).
        return rot_z((0.30 * k) if left else -(0.30 * k))
    if "Thumb" in name:
        return rot_x((0.15 if "2." in name else 0.25) * k)
    if "ForeArm" in name:
        elbow = (0.12 if back else 0.14) * k
        return rot_x(elbow + 0.55 * buckle)
    if "Hand" in name:
        return rot_x(0.15 * k * front)
    if "Spine3" in name:
        return twist_roll_lean(0.04 * twist * k, 0.0, 0.03 * k - 0.07 * buckle)
    if "Spine2" in name:
        return twist_roll_lean(0.06 * twist * k, 0.0, 0.05 * k - 0.09 * buckle)
    if "Chest" in name:
        return twist_roll_lean(0.12 * twist * k, 0.0, 0.06 * k - 0.13 * buckle)
    if "Neck2" in name:
        return twist_roll_lean(-0.08 * k, 0.0, -0.06 * buckle)
    if "Neck" in name:
        return twist_roll_lean(-0.20 * k, 0.0, -0.10 * buckle)
    if "Head" in name:
        return twist_roll_lean(-0.25 * k, 0.35 * k, 0.10 * k * front - 0.12 * buckle)
    if "Pelvis" in name:
        out = twist_roll_lean(0.0, 0.06 * twist * k, 0.0)
        out[1, 3] -= 0.075 * buckle
        return out
    return out


def airfall_anim(name, t):
    """models3d_draw.cpp AirFallAnim(): a body falling through the air — the game's own Normal_Fall_11 / Lethal_Fall_12
    (sprite offsets 81..97, seventeen frames). The peds' own art shows him spread out with the arms wide and the legs
    running, so the 3D body keeps its feet down and flails: the back arches, the arms spread and windmill, the legs
    kick alternately. `t` runs 0..1 through the seventeen frames."""
    out = np.eye(4)
    left = ".L" in name
    cyc = 2.0 * math.pi * 1.5 * t          # a cycle and a half of flailing over the seventeen frames
    phi = cyc if left else cyc + math.pi   # the legs and arms alternate: the other side is half a cycle behind
    arch = 0.06 * math.sin(cyc)
    if "Pelvis" in name:
        return twist_roll_lean(0.0, arch, 0.14 + arch)
    if "Spine3" in name:
        return twist_roll_lean(0.03 * math.sin(phi), 0.0, 0.05)
    if "Spine2" in name:
        return twist_roll_lean(0.04 * math.sin(phi), 0.0, 0.05)
    if "Spine" in name:
        return twist_roll_lean(0.04 * math.sin(phi), 0.0, 0.04)
    if "Chest" in name:
        return twist_roll_lean(0.05 * math.sin(phi), 0.0, 0.06)
    if "Neck2" in name:
        return twist_roll_lean(0.0, 0.0, -0.04)
    if "Neck" in name:
        return twist_roll_lean(0.0, 0.0, -0.06)
    if "Head" in name:
        return twist_roll_lean(0.10 * math.sin(cyc), 0.06 * math.sin(cyc), 0.10)
    if "Shoulder" in name:
        return twist_roll_lean(0.0, 0.0, 0.10)
    if "UpperArm" in name:
        # Wide out to the side and circling: the arm comes up over the head and back down to the hip.
        roll = (1.24 if left else -1.24) + (0.22 if left else -0.22) * math.sin(phi)
        lean = 0.08 + 0.30 * math.cos(phi)
        return twist_roll_lean(0.0, roll, lean)
    if "ForeArm" in name:
        return rot_x(0.55 + 0.40 * math.sin(phi + 1.0))
    if "Hand" in name:
        return rot_x(0.12 * math.sin(phi + 0.4))
    if "Hip" in name:
        return twist_roll_lean(0.0, 0.24 if left else -0.24, 0.30 * math.sin(phi))
    if "Thigh" in name:
        return twist_roll_lean(0.0, 0.10 if left else -0.10, 0.14 * math.sin(phi))
    if "Calf" in name:
        return rot_x(-(0.30 + 0.42 * max(0.0, math.sin(phi + 1.2))))
    if "Foot" in name:
        return rot_x(-0.34)
    if "Toe" in name:
        return rot_x(0.10)
    if any(f in name for f in ("Index", "Middle", "Ring", "Little")):
        # The hands are open and clawing at the air (the same spread the jump gives them, a little wider).
        distal = "2." in name
        ang = (1.75 * 0.95) if distal else (1.35 * 0.88)
        return rot_z(ang if left else -ang)
    if "Thumb" in name:
        distal = "2." in name
        return rot_x(0.5 * (THUMB_OPEN_DIST if distal else THUMB_OPEN_PROX))
    return out




def joint_anim_jump(name, t, vault, phase=0.0, amp=0.0, run=0.0):
    """models3d_draw.cpp JumpAnim() as BuildBones mixes it into the walk: the full jump pose blended over the
    standing or walking pose by sin(pi*t), t 0..1 through the game's own jump frames (0 the feet leave the road, 1
    they land, 0.5 the top of the tuck). `vault` is the weight of the over-the-vehicle jump (0 plain jump .. 1 the
    vault; frame3d eases it over real time). A plain jump tucks both legs under the body; a vault over a vehicle
    leans the torso forward over the bonnet, lifts the pelvis and sweeps the tucked legs to one side with the left
    arm reaching down.

    Turn 895: the body is lifted and tucked — the game's z arc puts the body 0.25 above the road at the hang, and a
    car is 0.31-0.37 tall, so a body standing at its origin went through the car. The pelvis rises 0.16 of the 0.42
    body on a vault (0.06 on a plain jump) with the knees tucked: the lowest point is 0.19 above the origin at the
    vault's hang (0.44 over the road). The signs match the walk: an upright chain (the spine) leans forward with a
    negative X angle and a hanging limb (thigh, arm) swings forward with a positive one."""
    left = ".L" in name
    v = max(0.0, min(1.0, float(vault)))

    def mix(plain, over):
        return plain + (over - plain) * v

    out = None
    if "Hip" in name:
        out = twist_roll_lean(0.0, mix(-0.07 if left else 0.07, -0.60 if left else -0.32) * 0.7,
                              mix(1.30, 2.10 if left else 1.60) * 0.66)
    elif "Thigh" in name:
        out = twist_roll_lean(0.0, mix(-0.07 if left else 0.07, -0.60 if left else -0.32) * 0.3,
                              mix(1.30, 2.10 if left else 1.60) * 0.34)
    elif "Calf" in name:
        out = rot_x(-(0.15 + mix(1.50, 2.00 if left else 1.70)))
    elif "Foot" in name:
        out = rot_x(-mix(0.35, 0.45))
    elif "Toe" in name:
        out = rot_x(0.10)
    elif "UpperArm" in name:
        out = twist_roll_lean(0.0, mix(0.40 if left else -0.40, -0.50 if left else -0.90),
                              mix(0.75, 1.35 if left else 0.20))
    elif "Shoulder" in name:
        out = twist_roll_lean(0.0, 0.0, 0.10)
    elif any(finger in name for finger in ("Index", "Middle", "Ring", "Little")):
        angle = 1.75 * math.sqrt(0.5) if "2." in name else 1.35 * 0.5
        out = rot_z(angle if left else -angle)
    elif "Thumb" in name:
        out = rot_x(0.5 * (THUMB_OPEN_DIST if "2." in name else THUMB_OPEN_PROX))
    elif "ForeArm" in name:
        out = rot_x(mix(0.55, 0.15 if left else 0.85))
    elif "Hand" in name:
        out = rot_x(mix(0.15, 0.55 if left else -0.20))
    elif "Pelvis" in name:
        out = twist_roll_lean(0.0, mix(0.0, -0.16), mix(-0.12, -0.60))
        out[1, 3] += mix(0.060, 0.160)
    elif "Spine2" in name:
        out = twist_roll_lean(0.0, 0.0, -mix(0.03, 0.08))
    elif "Spine3" in name:
        out = twist_roll_lean(0.0, 0.0, -mix(0.03, 0.08))
    elif "Spine" in name:
        out = twist_roll_lean(0.0, 0.0, -mix(0.04, 0.10))
    elif "Chest" in name:
        out = twist_roll_lean(0.0, 0.0, -mix(0.07, 0.16))
    elif "Neck2" in name:
        out = twist_roll_lean(0.0, 0.0, mix(0.05, 0.18))
    elif "Neck" in name:
        out = twist_roll_lean(0.0, 0.0, mix(0.06, 0.20))
    elif "Head" in name:
        out = twist_roll_lean(0.0, 0.0, mix(0.12, 0.35))
    else:
        out = np.eye(4)
    weight = math.sin(math.pi * max(0.0, min(1.0, t)))
    return blend_pose(joint_anim(name, phase, amp, run), out, weight)

def build_bones(ped, anim_of):
    """pose(joint) * inverse bind, in the model's own order."""
    skins = ped["skinjoints"]
    names = ped["names"]
    order = sorted(range(len(skins)), key=lambda j: depth(ped, skins[j]))
    glob = {}
    for j in order:
        node = skins[j]
        local = np.eye(4)
        local[:3, 3] = ped["transl"][node]
        anim = anim_of(names[node])
        local = local @ anim
        p = ped["parents"].get(node)
        # the parent chain may contain non-joint nodes (the root): walk up to the nearest posed joint
        while p is not None and p not in skins:
            p = ped["parents"].get(p)
        if p is None:
            glob[node] = local
        else:
            glob[node] = glob[p] @ local
    return [glob[skins[j]] @ ped["ibm"][j].T for j in range(len(skins))]


def depth(ped, node):
    d = 0
    p = ped["parents"].get(node)
    while p is not None:
        d += 1
        p = ped["parents"].get(p)
    return d


def read_weapon(path):
    """A weapon .glb (no rig: tools/models/blender/build_weapon.py) as model-space triangles in the ped's rest pose."""
    gltf, binary = ms.read_glb(path)
    tris, normals, colours = [], [], []
    for mesh in gltf["meshes"]:
        for prim in mesh["primitives"]:
            attrs = prim["attributes"]
            pos = ms.read_accessor(gltf, binary, attrs["POSITION"])
            nrm = ms.read_accessor(gltf, binary, attrs["NORMAL"]) if "NORMAL" in attrs else None
            idx = ms.read_accessor(gltf, binary, prim["indices"]).astype(np.int64).ravel()
            idx = idx[:(len(idx) // 3) * 3].reshape(-1, 3)
            mat = gltf["materials"][prim["material"]]
            name = mat.get("name", "?")
            colour = ms.material_colour(name)
            if colour is None:
                colour = tuple(mat.get("pbrMetallicRoughness", {}).get("baseColorFactor", [0.3, 0.3, 0.32, 1.0])[:3])
            tris.append(pos[idx])
            normals.append(nrm[idx] if nrm is not None else np.zeros_like(pos[idx]))
            colours.extend([colour] * len(idx))
    return np.concatenate(tris), np.concatenate(normals), colours


def pose_triangles(ped, anim_of, weapon=None, paired=False):
    """Skinned triangles and their posed vertex normals: the renderer's linear blend skinning, vectorised by joint
    (positions and normals are blended by the same weights, so the shading follows the bend). `weapon`, when given
    (read_weapon()), is carried by the right hand's skinning matrix the way models3d_draw.cpp attaches it."""
    mats = build_bones(ped, anim_of)
    tris, normals, colours = [], [], []
    for pos, nrm, jt, wt, index, mat, colour in ped["prims"]:
        v = np.concatenate([pos, np.ones((len(pos), 1))], axis=1)
        w = wt / np.maximum(wt.sum(axis=1, keepdims=True), 1e-12)
        out = np.zeros((len(pos), 3))
        nout = np.zeros((len(pos), 3))
        for k in range(4):
            active = w[:, k] > 0.0
            if not active.any():
                continue
            for jj in np.unique(jt[active, k]):
                sel = active & (jt[:, k] == jj)
                m = mats[jj]
                out[sel] += (v[sel] @ m.T)[:, :3] * w[sel, k, None]
                nout[sel] += (nrm[sel] @ m[:3, :3].T) * w[sel, k, None]
        lengths = np.linalg.norm(nout, axis=1)
        nout = np.divide(nout, lengths[:, None], out=np.zeros_like(nout), where=lengths[:, None] > 1e-9)
        faces = index[:(len(index) // 3) * 3].reshape(-1, 3)
        if len(faces) == 0:
            continue
        tris.append(out[faces])
        normals.append(nout[faces])
        colours.extend([colour] * len(faces))
    if weapon is not None:
        wtris, wnormals, wcolours = weapon
        # The right hand holds the gun as authored; with `paired` (weapon_type 10) the left holds the same model
        # mirrored about the body's centre line, the way models3d_draw.cpp attaches it.
        hands = ["Hand.R", "Hand.L"] if paired else ["Hand.R"]
        for name in hands:
            hand = next(j for j, node in enumerate(ped["skinjoints"]) if ped["names"][node] == name)
            m = mats[hand]
            src, nsrc = wtris, wnormals
            if name == "Hand.L":
                src = wtris * np.array([-1.0, 1.0, 1.0])
                nsrc = wnormals * np.array([-1.0, 1.0, 1.0])
            v = np.concatenate([src.reshape(-1, 3), np.ones((src.size // 3, 1))], axis=1)
            o = (v @ m.T)[:, :3].reshape(src.shape)
            n = (nsrc.reshape(-1, 3) @ m[:3, :3].T).reshape(nsrc.shape)
            nl = np.linalg.norm(n, axis=-1, keepdims=True)
            n = np.divide(n, nl, out=np.zeros_like(n), where=nl > 1e-9)
            tris.append(o)
            normals.append(n)
            colours.extend(wcolours)
    return np.concatenate(tris), colours, np.concatenate(normals)


def shader_prone(tris, normals, u_prone):
    """The vertex shader's prone transform (models.vert.glsl): the body tips about its feet by `u_prone` and is lifted
    by the model's own thickness (0.052 * |sin|), returned in the file's own y-up space so it can be rendered."""
    if abs(u_prone) < 1e-4:
        return tris, normals
    cs, sn = math.cos(u_prone), math.sin(u_prone)
    lift = 0.052 * abs(sn)

    def turn(p):
        x, y, z = p[..., 0], p[..., 1], p[..., 2]
        return np.stack([x, y * cs + z * sn + lift, -y * sn + z * cs], axis=-1)

    return turn(tris), turn(normals)


def ground_quad(extent=0.35, y=0.0):
    """A flat grey quad on the pavement plane (y = 0) so the pose strip shows whether a lying body rests on it."""
    corners = np.array([[-extent, y, -extent], [extent, y, -extent], [extent, y, extent], [-extent, y, extent]])
    tris = np.array([[corners[0], corners[1], corners[2]], [corners[0], corners[2], corners[3]]])
    normals = np.tile(np.array([0.0, 1.0, 0.0]), (2, 3, 1))
    return tris, [(0.26, 0.26, 0.27)] * 2, normals


def strip(path, out, poses, yaw=62.0, hair=0, beard=0, face=0, outfit=0, draw_all=False, size=220,
          weapon_model=-1, ground=False, pitch=-14.0):
    ped = read_ped(path, hair=hair, beard=beard, face=face, outfit=outfit, draw_all=draw_all)
    weapon = None
    if weapon_model >= 0:
        weapon_dir = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "..", "assets",
                                  "models", "weapons")
        weapon = read_weapon(os.path.join(weapon_dir, "wpn_%d.glb" % weapon_model))
    images = []
    for label, anim in poses:
        u_prone = anim[0] if isinstance(anim, tuple) else 0.0
        anim_of = anim[1] if isinstance(anim, tuple) else anim
        tris, colours, normals = pose_triangles(ped, anim_of, weapon=weapon, paired=weapon_model == 10)
        if u_prone:
            tris, normals = shader_prone(tris, normals, u_prone)
        if ground:
            gt, gc, gn = ground_quad()
            tris = np.concatenate([tris, gt])
            normals = np.concatenate([normals, gn])
            colours = list(colours) + gc
        img, _s, _e = ms.render_view(tris, colours, yaw, pitch, size, vertex_normals=normals)
        images.append((label, Image.fromarray(np.clip(img * 255, 0, 255).astype(np.uint8))))
    sheet = Image.new("RGB", (size * len(images), size))
    for i, (label, im) in enumerate(images):
        sheet.paste(im, (i * size, 0))
    sheet.save(out)
    print(out)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("model")
    parser.add_argument("out")
    parser.add_argument("what", nargs="?", default="walk")
    parser.add_argument("--hair", type=int, default=0)
    parser.add_argument("--beard", type=int, default=0)
    parser.add_argument("--face", type=int, default=0)
    parser.add_argument("--outfit", type=lambda v: int(v, 0), default=0)
    parser.add_argument("--size", type=int, default=220, help="pixels per frame")
    parser.add_argument("--all", action="store_true", help="draw every variant and garment layer")
    parser.add_argument("--weapon-model", type=int, default=-1, help="attach assets/models/weapons/wpn_N.glb")
    parser.add_argument("--yaw", type=float, default=62.0)
    parser.add_argument("--pitch", type=float, default=-14.0)
    parser.add_argument("--dir", type=int, default=0, help="prone: 0 face down, 1 on the back")
    parser.add_argument("--pose", type=int, default=0, help="prone: 0 sprawl, 1 twisted")
    args = parser.parse_args()
    model, out, what = args.model, args.out, args.what
    phases = [i / 8.0 for i in range(8)]
    strike = [i / 7.0 for i in range(8)]

    def armed(name, weapon, attack=0.0, run=0.0):
        # The paired pistols (weapon model 10) are weapon class 4: both arms take the one-handed gun's pose.
        cls = 4.0 if (weapon == 1.0 and args.weapon_model == 10) else weapon
        wt = max(0, args.weapon_model)
        return [("p %.2f" % p,
                 lambda n, p=p: joint_anim(n, p * 2.0 * math.pi, 1.0, run, cls, attack, weapon_type=wt))
                for p in phases]

    ground = False
    if what == "walk":
        poses = [("phase %.2f" % p, lambda n, p=p: joint_anim(n, p * 2.0 * math.pi, 1.0)) for p in phases]
    elif what == "run":
        poses = [("phase %.2f" % p, lambda n, p=p: joint_anim(n, p * 2.0 * math.pi, 1.0, 1.0)) for p in phases]
    elif what == "walk1":
        poses = armed("walk1", 1.0, 0.0, 0.0)
    elif what == "run1":
        poses = armed("run1", 1.0, 0.0, 1.0)
    elif what == "walk2":
        poses = armed("walk2", 2.0, 0.0, 0.0)
    elif what == "run2":
        poses = armed("run2", 2.0, 0.0, 1.0)
    elif what == "gun1":
        poses = armed("gun1", 1.0, 1.0, 0.0)
    elif what == "gun2":
        poses = armed("gun2", 2.0, 1.0, 0.0)
    elif what in ("rest1", "rest2"):
        # Turn 790: a carried gun in the rest hold (the player's when he is not aiming), walking and standing.
        cls = 1.0 if what == "rest1" else 2.0
        wt = max(0, args.weapon_model) if args.weapon_model >= 0 else (0 if what == "rest1" else 1)
        poses = [("p %.2f" % p, lambda n, p=p: joint_anim(n, p * 2.0 * math.pi, 1.0, 0.0, cls, 0.0, -1.0, 0.0, 0.0,
                                                         0.0, None, 1.0, 0.0, wt)) for p in phases] + \
                [("still", lambda n: joint_anim(n, 0.0, 0.0, 0.0, cls, 0.0, -1.0, 0.0, 0.0, 0.0, None, 1.0, 0.0, wt)),
                 ("aim", lambda n: joint_anim(n, 0.0, 0.0, 0.0, cls, 1.0, -1.0, 0.0, 0.0, 0.0, None, 1.0, 0.0, wt))]
    elif what == "smoke":
        poses = [("s %.2f" % s, lambda n, s=s: joint_anim(n, 0.0, 0.0, 0.0, 0.0, 0.0, -1.0, 0.0, s)) for s in
                 (0.0, 0.25, 0.5, 0.75, 1.0)]
    elif what == "punch":
        poses = [("t %.2f" % t, lambda n, t=t: joint_anim(n, 0.0, 0.0, 0.0, 0.0, 0.0, t)) for t in strike]
    elif what == "throw":
        poses = [("t %.2f" % t, lambda n, t=t: joint_anim(n, 0.0, 0.0, 0.0, 3.0, 0.0, t)) for t in strike]
    elif what == "throwwalk":
        poses = [("p %.2f" % p, lambda n, p=p: joint_anim(n, p * 2.0 * math.pi, 1.0, 0.0, 3.0, 0.0, -1.0))
                 for p in phases]
    elif what == "recoil":
        poses = [("r %.2f" % r, lambda n, r=r: joint_anim(n, 0.0, 0.0, 0.0, 2.0, 1.0, -1.0, r)) for r in strike]
    elif what == "airfall":
        poses = [("t %.2f" % tt, lambda n, tt=tt: airfall_anim(n, tt)) for tt in (0.0, 0.2, 0.4, 0.6, 0.8, 1.0)]
    elif what == "prone":
        ground = True
        sign = -1.0 if args.dir else 1.0
        poses = []
        for f in (0.15, 0.35, 0.55, 0.75, 0.9, 1.0):
            def anim_of(n, f=f, d=args.dir, p=args.pose):
                return prone_anim(n, f, p, d) @ joint_anim(n, 0.0, 0.0)
            poses.append(("fall %.2f" % f, (sign * f * 1.5707963, anim_of)))
        poses.append(("lying", (sign * 1.5707963, lambda n: prone_anim(n, 1.0, args.pose, args.dir))))
    else:
        vault = what == "vault"
        poses = [("t %.1f" % (i / 5.0), lambda n, i=i, v=vault: joint_anim_jump(n, i / 5.0, v)) for i in range(6)]
    strip(model, out, poses, hair=args.hair, beard=args.beard, face=args.face, outfit=args.outfit,
          draw_all=args.all, size=args.size, weapon_model=args.weapon_model, ground=ground, yaw=args.yaw,
          pitch=args.pitch)
