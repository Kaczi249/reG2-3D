"""Poses a pedestrian model with the renderer's own walk and jump cycles, outside the game.

`tools/models/modelsheet.py` draws a .glb in its rest pose: enough for a car, not for a body whose whole point is the
animation. This poses the skinned ped through the same joint maths `port/renderer/models3d_draw.cpp` runs
(JointAnim/JumpAnim + BuildBones) and rasterizes the result with modelsheet's renderer, so a cycle can be judged in a
strip of frames without building the game or opening a window.

    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/walk.png walk
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/run.png run
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/vault.png vault
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/walk1.png walk1 --weapon-model 0
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/run2.png run2 --weapon-model 1
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/gun2.png gun2 --weapon-model 1
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/throw.png throw

The model is filtered the way the renderer draws it (models3d_draw.cpp): one hair style, one beard, one face shape and
the garment layers the outfit names. The defaults are the plain body a look without an outfit gets (hair 0, beard 0,
face 0, long sleeves, low shoes, no vest/gloves/duty belt/cargo pockets); pass --hair/--beard/--face/--outfit to pick
another look or --all to draw every variant at once.

Actions: walk, run (phase strips), walk1/run1 (pistol), walk2/run2 (two-handed gun), gun1/gun2 (aimed), rest1/rest2
(a carried gun in the rest hold, then standing and aimed), throw,
throwwalk, recoil, smoke (the cigarette drag, 0..1; pass `--outfit 256` to draw the cigarette), vault. The jump, the falls,
the fists and the car poses are the sprite clips of tools/models/pedclips.py. `--weapon-model N` attaches
assets/models/weapons/wpn_N.glb to the right hand the way the renderer does. The poses of the hand are
tools/models/blender/handmesh.py.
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

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "blender"))
import handmesh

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
MANNEQUIN = 1 << 11    # the undressed body in trunks (the NEKKID cheat's look): hides the clothes
VEST_BADGE = 1 << 12   # the SWAT chest star (the sketch-SWAT2 star on the vest)
PADS = 1 << 13         # the hi-vis vest's shoulder pads
HOODIE = 1 << 14       # the hooded sweatshirt: shell, hood down the back, kangaroo pocket, ribbed hem and cuffs
SWEATER = 1 << 15      # the knit sweater: closed pullover, ribbed hem, cuffs and crew neck
BOMBER = 1 << 16       # the bomber jacket: ribbed waistband and cuffs, zip, stand collar, welt pockets
COAT = 1 << 17         # the parka: closed, a short skirt over the seat, belt, lapels, buttons
OVERSHIRT = 1 << 18    # the open overshirt over the tee: open front, shirt collar, flap chest pockets
SHORTS = 1 << 19        # shorts to the knee over the bare leg instead of the long trousers
TALL_BOOTS = 1 << 20    # with SHORTS: knee-high boots, the shorts tucked into them as breeches
LONG_COAT = 1 << 21     # the special agent's leather coat to the calf, open over shirt and tie
SUIT = 1 << 22          # the suit jacket over shirt and tie
GLASSES = 1 << 23       # dark glasses
LAB = 1 << 24           # the scientist's mask, chest meter and belt
BALACLAVA = 1 << 25     # the SWAT's
LOONY = 1 << 26         # the round L badge and the eyes on springs
KRISHNA = 1 << 27       # the mark on the forehead and the tract on the coat
ZAIBATSU = 1 << 28      # the Z on the suit's breast
PLAID = 1 << 29         # the checks of the overshirt
GILET = 1 << 30         # the hero's sleeveless jacket, his arms bare from the shoulder
FORMAL = LONG_COAT | SUIT
OUTER = JACKET | HOODIE | SWEATER | BOMBER | COAT | OVERSHIRT
TEE = SHORT_SLEEVES | BARE_ARMS | OUTER
# Not an outfit bit in the game: the cigarette is drawn while Instance::mSmoke is on (models3d_draw.cpp PedWears),
# and a strip of a smoking body passes it here the same way (a bit above the outfit's own).
SMOKING = 1 << 31


def ped_visible(name, hair=0, beard=0, face=0, outfit=0):
    """PedWears / the variant filter in models3d_draw.cpp: whether this material is drawn for the instance."""
    if "ped_mannequin" in name:
        return bool(outfit & MANNEQUIN)
    if outfit & MANNEQUIN and not (name in ("ped_skin", "ped_eye", "ped_iris", "ped_pupil") or
                                   name.startswith(("ped_hair_", "ped_beard_", "ped_brow", "ped_lip", "ped_skin_f", "ped_seam_f", "ped_cig", "ped_ember"))):
        return False
    if (outfit & (HELMET | BALACLAVA)) and name.startswith("ped_hair_"):
        return False
    if "ped_helmet" in name:
        return bool(outfit & HELMET)
    if "ped_fingers" in name:
        return bool(outfit & BALACLAVA)
    if "ped_cig" in name or "ped_ember" in name:
        return bool(outfit & SMOKING)
    if name.startswith("ped_hair_"):
        return int(name[9:].split("_")[0]) == hair if name[9:].split("_")[0].isdigit() else True
    if name.startswith("ped_beard_") and len(name) > 10 and name[10].isdigit() and int(name[10]) != beard:
        return False
    if len(name) >= 3 and name[-3] == "_" and name[-2] == "f" and name[-1] in "0123456789":
        if int(name[-1]) != face:
            return False
    for _garment, _bit in (("longcoat", LONG_COAT), ("ped_sleeve_suit", SUIT), ("ped_suit", SUIT), ("ped_tie", FORMAL), ("ped_glasses", GLASSES),
                           ("ped_mask", LAB), ("ped_lab", LAB), ("ped_balaclava", BALACLAVA), ("ped_loony", LOONY),
                           ("ped_krishna", KRISHNA), ("ped_gilet", GILET), ("ped_zaibatsu", ZAIBATSU), ("ped_plaid", PLAID)):
        if _garment in name:
            return (outfit & _bit) != 0
    if "ped_cap" in name:                       # the redneck's, over the long hair only
        return hair == 1 and (outfit & PLAID) != 0
    if "ped_braces" in name:
        return (outfit & PLAID) != 0
    if "ped_tattoo" in name:                    # the Yakuza's: the suit without the Zaibatsu's Z
        return (outfit & (SUIT | ZAIBATSU)) == SUIT
    if "ped_skin_arm" in name:
        return (outfit & GILET) == 0 and (outfit & (SHORT_SLEEVES | BARE_ARMS | ROLLED_SLEEVES)) != 0
    if "ped_brow" in name and outfit & LAB:
        return False
    if "ped_sleeve_long" in name:
        return (outfit & (SHORT_SLEEVES | BARE_ARMS | OUTER | FORMAL | ROLLED_SLEEVES)) == 0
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
        return (outfit & (TEE | FORMAL)) == 0
    if "ped_collar_formal" in name:
        return (outfit & FORMAL) != 0
    if "ped_collar_crew" in name:
        return (outfit & TEE) != 0
    if "ped_collar" in name:
        return (outfit & (TEE | FORMAL)) == 0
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
    if "ped_pants_long" in name:
        return (outfit & SHORTS) == 0
    if "ped_pants_short" in name:
        return (outfit & SHORTS) != 0
    if "ped_skin_leg" in name:
        return (outfit & SHORTS) != 0 and (outfit & TALL_BOOTS) == 0
    if "ped_shoes_tall" in name:
        return (outfit & TALL_BOOTS) != 0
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
# Synced with models3d_draw.cpp kTwoHandCarry / kTwoHandAim. Turn 1068 solved every hold again with pedholds.py: the old
# ones had the elbows and the left upper arm up to 34 mm inside the chest.
TWO_HAND_CARRY = ((-0.656, -0.078, 0.373, 1.910, -1.084, 0.082), (1.490, 0.173, 1.011, 0.865, 0.219, -0.256))
TWO_HAND_AIM = ((-0.933, -0.008, 0.376, 1.699, -0.443, -0.906), (1.394, -0.024, 1.097, 0.826, -0.110, -0.237))
# The rocket launcher's own aim: its tube lies over the shoulder.
TUBE_AIM = ((-0.478, 0.009, 0.042, 2.172, -0.569, -0.477), (1.408, -0.321, 1.010, 0.949, -0.103, -0.398))
# The pistol in both hands before the chest: the right hand keeps the barrel's line, the left closes over it.
PISTOL_CARRY = ((-1.070, -0.107, 0.470, 1.521, -1.089, -0.850), (1.570, 0.191, 0.845, 1.518, 0.171, -0.176))
PISTOL_AIM = ((-0.987, -0.133, 0.854, 1.509, -0.819, -0.925), (1.257, 0.236, 1.007, 1.551, -0.039, -0.149))
# Turn 803: the two-handed gun at rest (the player's, not aiming) — lowered to the right thigh, the left arm free
# (TWO_HAND_REST's left row is unused: the left arm takes the free arm's pose). models3d_draw.cpp kTwoHandRest.
TWO_HAND_REST = ((-0.150, -0.100, 0.120, 0.320, 0.000, 0.050), (0.000, 0.000, 0.000, 0.160, 0.000, 0.000))
# Turn 803: per weapon type (weapon_type 0..10): {restSwing, runFold, aimSway, runLift} — how the weapon arm swings
# with the step at rest, how far a run tucks it up, the vertical give of the aimed gun and how far the run lifts the
# carried gun's muzzle off the road (models3d_draw.cpp kWeaponMotion; turn 979 added runLift).
WEAPON_MOTION = ((0.45, 0.75, 0.030, 0.30), (0.34, 0.36, 0.026, 0.44), (0.16, 0.22, 0.016, 0.30),
                 (0.45, 0.75, 0.030, 0.30), (0.55, 0.20, 0.030, 0.16), (0.55, 0.20, 0.030, 0.16),
                 (0.24, 0.28, 0.020, 0.42), (0.55, 0.70, 0.030, 0.30), (0.22, 0.26, 0.018, 0.44),
                 (0.30, 0.32, 0.024, 0.42), (0.42, 0.75, 0.030, 0.30))

# The cigarette drag (models3d_draw.cpp JointPose, the smoke branches): the right arm's pose with the cigarette at
# the lips — {twist, roll, lean, elbow, wrist, wrist_yaw}, the same layout as the two-hand hold — solved so the tip
# of the cigarette in the hand sits on the mouth (the white paper + ember are part of the ped model, weighted to
# Hand.R; tools/models/blender/build_ped.py).
SMOKE_POSE = (-0.952, 0.046, 0.814, 2.490, -0.239, -0.077)
# The cigarette's tip in the right hand's rest frame: the hand joint's own rest position less the offset the
# builder puts the tube at (build_ped.py: wr[0] + 0.0052, wr[1] - 0.0410, -0.0052).
CIGARETTE_TIP_OFFSET = (0.0052, -0.0410, -0.0052)

# The hand round a bottle or a grenade (models3d_draw.cpp kThrownGrip).
THROWN_GRIP = 0.75

FINGER_NAMES = handmesh.FINGERS + (handmesh.THUMB,)


def finger_pose(name, open_k, left):
    """A finger joint's turn (models3d_draw.cpp FingerPose): the poses are blender/handmesh.py's own."""
    turn = handmesh.pose(open_k)[name.split(".")[0]]
    out = np.eye(4)
    out[:3, :3] = handmesh.rotation(turn if left else (turn[0], -turn[1], -turn[2]))
    return out


# How far the aim points up (radians): both shoulders turn by it, arms and gun in one piece (models3d_draw.cpp mAimPitch).
AIM_PITCH = 0.0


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


# The legs' gait, solved from the feet by gait.py (which writes these tables and models3d_draw.cpp's): samples over a cycle
# that starts at the foot's heel strike, in degrees, first row a walk, second a run. hip is the thigh forward, knee the fold,
# pitch the sole against the road (toe up is positive; 0 is a planted foot), toe the toes bent up as the heel leaves the
# ground; GAIT_AIR, over half a cycle, how far the hips are over where the lower foot would hold them.
# gait.py > GAIT
GAIT = {
    "hip": ((37.9, 36.9, 34.1, 30.6, 26.8, 21.6, 15.4, 9.0, 2.1, -5.4, -9.2, -10.5, -12.1, -13.1, -14.4, -17.4, -20.9, -20.6, -16.6, -10.0, -2.1, 6.2, 14.4, 21.7, 27.8, 32.3, 35.5, 37.2, 37.9, 38.0, 38.1, 38.1),
        (30.0, 31.5, 27.9, 21.0, 14.4, 7.8, 0.5, -7.8, -21.7, -27.6, -23.7, -17.4, -12.1, -6.9, -0.2, 8.5, 18.3, 28.3, 37.5, 45.2, 51.5, 56.3, 59.8, 61.9, 62.7, 62.3, 60.8, 57.8, 53.2, 46.5, 38.4, 31.8)),
    "knee": ((22.6, 26.1, 27.0, 28.0, 29.5, 27.8, 24.0, 19.7, 14.1, 7.3, 7.8, 13.4, 18.1, 23.3, 27.3, 26.5, 23.6, 28.2, 38.8, 50.8, 59.6, 63.3, 63.2, 60.2, 55.3, 48.8, 40.3, 30.1, 20.0, 13.2, 12.4, 16.9),
        (21.7, 38.8, 47.3, 49.6, 51.0, 50.3, 46.4, 38.1, 16.3, 13.5, 32.6, 55.4, 72.4, 84.7, 94.1, 101.5, 106.8, 109.6, 109.7, 107.0, 102.0, 95.3, 87.5, 79.0, 70.4, 62.2, 54.8, 47.6, 39.7, 29.8, 19.3, 14.3)),
    "pitch": ((20.0, 10.6, 2.4, -0.4, 0.0, 0.1, 0.0, 0.0, 0.0, 0.1, -1.4, -4.1, -8.0, -14.3, -22.1, -31.6, -42.0, -50.2, -55.3, -57.3, -55.9, -51.6, -44.8, -36.4, -27.0, -17.3, -8.1, 0.1, 7.1, 13.4, 19.1, 22.5),
        (3.0, 0.0, 0.0, -0.2, -6.2, -16.1, -28.5, -42.7, -58.0, -70.7, -80.0, -86.6, -90.9, -92.6, -91.5, -87.6, -81.4, -73.4, -64.2, -54.3, -44.1, -34.2, -24.9, -16.7, -9.5, -3.5, 1.3, 4.8, 7.1, 8.1, 7.9, 6.3)),
    "toe": ((0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 1.4, 4.1, 8.0, 14.3, 22.2, 31.3, 38.0, 36.1, 27.7, 17.0, 8.3, 3.2, 0.8, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0),
        (0.0, 0.0, 0.0, 0.2, 6.2, 16.1, 28.5, 38.5, 38.0, 31.1, 18.6, 8.0, 2.4, 0.4, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0)),
}
GAIT_AIR = ((0.0, 0.0, 0.0, 0.0, 0.0001, 0.0001, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0001, 0.0002, 0.0, 0.0, 0.0),
            (0.0, 0.0, 0.0001, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0003, 0.0003, 0.0, 0.0, 0.0047, 0.0112, 0.0199, 0.0305, 0.037, 0.0352, 0.0328, 0.0299, 0.0262, 0.0222, 0.0179, 0.0136, 0.0094, 0.0056, 0.0024))
# gait.py < GAIT
# The leg in the model's own units (peds.py rest pose): thigh, shin, the ankle over the sole, the heel behind it and
# the ball of the foot in front.
THIGH_LEN, SHIN_LEN, ANKLE_H, HEEL_Z, BALL_Z = 0.0921, 0.0881, 0.0266, 0.018, 0.030


def gait(track, leg, run):
    """One leg's curve in radians at `leg` (pi/2 is the heel strike), eased between its samples and from walk to run."""
    c = ((leg - math.pi / 2.0) / (2.0 * math.pi)) % 1.0 * len(GAIT["hip"][0])
    i = int(c) % len(GAIT["hip"][0])
    t = c - math.floor(c)
    out = []
    for row in GAIT[track]:
        a, b, d, e = row[i - 1], row[i], row[(i + 1) % len(row)], row[(i + 2) % len(row)]
        out.append(b + 0.5 * t * (d - a + t * (2.0 * a - 5.0 * b + 4.0 * d - e + t * (3.0 * (b - d) + e - a))))
    return math.radians(out[0] + (out[1] - out[0]) * run)


def leg_pose(leg, amp, run, stance, left):
    """(swing, knee, foot, toe) of one leg: the joint angles and the sole's own pitch against the road."""
    swing = gait("hip", leg, run) * amp + (0.10 if left else -0.14) * stance
    knee = 0.07 * (1.0 - amp) + gait("knee", leg, run) * amp + 0.11 * stance
    return swing, knee, gait("pitch", leg, run) * amp, gait("toe", leg, run) * amp


def leg_reach(swing, knee, pitch):
    """How far under the hip the lowest point of the foot is."""
    ankle = THIGH_LEN * math.cos(swing) + SHIN_LEN * math.cos(swing - knee)
    return ankle + ANKLE_H * math.cos(pitch) + max(BALL_Z * -math.sin(pitch), HEEL_Z * math.sin(pitch))


def pelvis_height(phase, amp, run, stance):
    """What keeps the lower foot on the road: the pelvis over its rest height, with a run's two flights a cycle."""
    reach = max(leg_reach(*leg_pose(phase + (0.0 if left else math.pi), amp, run, stance, left)[:3])
                for left in (True, False))
    c = ((phase - math.pi / 2.0) / math.pi) % 1.0
    n = len(GAIT_AIR[0])
    i, t = int(c * n) % n, c * n % 1.0
    walk, fast = (row[i] + (row[(i + 1) % n] - row[i]) * t for row in GAIT_AIR)
    air = (walk + (fast - walk) * run) * amp
    return reach - (THIGH_LEN + SHIN_LEN + ANKLE_H) + air


def free_arm(leg, amp, run, idle, left):
    """(swing, out, twist, elbow, wrist) of an arm with nothing to hold, over the stride. A walking arm is a pendulum hung
    from the shoulder: as far behind the body as ahead of it, nearly straight behind and folding as it comes forward, the
    forearm and the hand each a little later than the joint above. A running arm is carried bent at a right angle and
    driven back from the shoulder. The two arms never swing quite the same twice (`idle` is the clock)."""
    arm = leg + math.pi - 0.16
    s = -skew_stride(leg - 0.16)
    size = amp * (1.0 + 0.10 * math.sin(idle * 0.73 + (0.0 if left else 2.1)))
    forward = 0.5 + 0.5 * math.sin(arm - 0.45)
    swing = size * ((-0.02 + 0.42 * s) * (1.0 - run) + (-0.16 + 0.86 * s) * run)
    out = 0.047 + amp * (0.030 + 0.055 * run) - size * (0.022 + 0.050 * run) * math.sin(arm - 0.30)
    twist = amp * ((0.10 + 0.16 * forward) * (1.0 - run) + (0.16 + 0.24 * forward) * run)
    elbow = 0.16 + size * ((0.02 + 0.36 * forward * forward) * (1.0 - run) + (1.22 + 0.46 * forward) * run)
    wrist = size * (0.04 - (0.13 - 0.05 * run) * math.cos(arm - 0.55))
    return swing, out, twist, elbow, wrist


def throw_arm(joint, t):
    """The throwing arm at `t` of the throw: 0 the upper arm, 1 the elbow, 2 the wrist (models3d_draw.cpp ThrowArm)."""
    keys = ((1.423, -1.692, -0.049, 1.255, -0.30), (1.361, -2.434, 0.464, 0.637, -0.10), (-0.644, -0.435, 0.906, 0.777, 0.30))
    back, over, down = (arm_pose(*k[:3]) if joint == 0 else rot_x(k[2 + joint]) for k in keys)
    return blend_pose(blend_pose(back, over, smoothstep01(0.06, 0.36, t)), down, smoothstep01(0.34, 0.72, t))


def torso_wave(phase, amp, run, loose):
    """How far the trunk's own motion over a stride goes past the squared-up body of an aimed gun (`loose` 0): the
    extra twist (yaw) of Pelvis, Spine, Spine2, Spine3, Chest, Neck2, Neck, Head, each a little later than the one under
    it, and the nod (lean) of the same joints at each foot strike, which the neck and the head take back; and their roll, the
    hips dropping towards the leg in the air and the shoulders the other way."""
    k = amp * loose
    yaw = [k * (w + (r - w) * run) * -skew_stride(phase - lag) for w, r, lag in TORSO_TWIST]
    nod = [k * (w + (r - w) * run) * math.cos(2.0 * (phase - 0.5 * math.pi) - lag) for w, r, lag in TORSO_NOD]
    roll = [k * (w + (r - w) * run) * math.cos(phase - lag) for w, r, lag in TORSO_ROLL]
    return yaw, nod, roll


# {walk, run, lag} of torso_wave, joint by joint from the pelvis up (models3d_draw.cpp kTorsoTwist, kTorsoNod).
TORSO_TWIST = ((0.03, 0.08, 0.0), (-0.02, -0.05, 0.10), (-0.02, -0.05, 0.20), (-0.02, -0.05, 0.30),
               (-0.05, -0.08, 0.40), (0.02, 0.04, 0.45), (0.03, 0.06, 0.50), (0.03, 0.07, 0.55))
TORSO_NOD = ((0.0, 0.0, 0.0), (-0.006, -0.014, 0.6), (-0.006, -0.014, 0.8), (-0.006, -0.014, 1.0),
             (-0.008, -0.020, 1.2), (0.006, 0.014, 1.5), (0.008, 0.020, 1.7), (0.012, 0.026, 2.0))
TORSO_ROLL = ((-0.025, -0.020, 0.0), (0.018, 0.012, 0.15), (0.014, 0.010, 0.30), (0.014, 0.010, 0.45),
              (0.022, 0.012, 0.60), (-0.010, -0.006, 0.60), (-0.016, -0.010, 0.65), (-0.020, -0.012, 0.70))
# The leg from the hip to the sole, over which the hips' drift to the side is taken out again.
LEG_LEN = THIGH_LEN + SHIN_LEN + ANKLE_H


def joint_pose(name, phase, amp=1.0, run=0.0, weapon=0.0, attack=0.0, punch=-1.0, recoil=0.0, smoke=0.0, idle=0.0,
                rest=0.0, look=0.0, weapon_type=0):
    """One joint's pose for the body outside a fight (or inside one: `punch` >= 0). models3d_draw.cpp JointPose(),
    branch for branch. Phase 0 is the leg swinging through under the body, pi/2 the heel strike, 3*pi/2 the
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
    # The arm swings against its own side's leg, but a shade late: a real arm follows the leg instead of being
    # welded to it, and that small lag is most of what separates a body that walks from a puppet that ticks.
    arm_stride = -skew_stride(leg - 0.16)
    armed = 1.0 if weapon > 0.0 else 0.0
    arm_swing = 0.40 * amp * (1.0 + 0.55 * run) * arm_stride * (1.0 - 0.80 * armed)
    elbow = 0.42 * amp * (0.30 + 0.70 * max(0.0, math.sin(leg + math.pi + 1.15)))
    # The one-handed guns are held in both hands as the sprites hold them (frames 37..52 and 139..142); the baton is not.
    pistol = 0.5 < weapon < 1.5 and int(weapon_type) != 7
    two_handed = 1.0 if 1.5 < weapon < 2.5 or pistol else 0.0
    carry_row, aim_row = (PISTOL_CARRY, PISTOL_AIM) if pistol else (TWO_HAND_CARRY, TWO_HAND_AIM)
    if two_handed > 0.5 and int(weapon_type) == 2:
        aim_row = TUBE_AIM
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
    # The trunk moves freely, less with a gun carried and not at all with one on a target.
    loose = (1.0 - gun_aim) * (1.0 - 0.5 * armed)
    wave_yaw, wave_nod, wave_roll = torso_wave(phase, amp, run, loose)
    # The hips over the stride. The leg takes their turn, roll and drift back out (Hip), so a foot on the road stays
    # where it was put.
    hip_yaw = 0.10 * amp * skew_stride(phase + math.pi) + wave_yaw[0]
    hip_roll = -0.055 * amp * math.cos(phase) + wave_roll[0]
    hip_shift = -0.0042 * amp * math.cos(phase)
    free_swing, free_out, free_twist, free_elbow, free_wrist = free_arm(leg, amp, run, idle, left)
    # Turn 800: the head's look (a world yaw) goes to the joints negated: a positive joint yaw turns the face to the
    # body's right, while a positive world yaw goes to the body's left.
    look_yaw = -max(-1.2, min(1.2, look))
    # Turn 803: the weapon's own walk and run character, the rest hold of the carried gun, the swing of a step, and
    # the give of an aimed gun.
    rest_swing, run_fold, aim_sway, run_lift = WEAPON_MOTION[max(0, min(10, int(weapon_type)))]
    # A long gun is not run with in one hand: as the walk turns into a run it comes up across the body in both hands
    # (`port`, the carry hold lowered by the shoulders), and goes back down to the thigh as he slows.
    port = (1.0 - attack) * smoothstep01(0.30, 0.85, run * amp) if (two_handed > 0.5 and not pistol) else 0.0
    rest_hold = rest * (1.0 - attack) * (1.0 - port)
    # A gun in one hand runs as an arm does: the swing of the step grows to nearly a free arm's.
    rest_swing += (min(0.90, 2.0 * rest_swing) - rest_swing) * run

    def two_hand(arm, k):
        return carry_row[arm][k] + (aim_row[arm][k] - carry_row[arm][k]) * attack + \
            (TWO_HAND_REST[arm][k] - carry_row[arm][k]) * rest_hold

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
    swing, knee, pitch, toe = leg_pose(leg, amp, run, stance, left)
    # The fingers (models3d_draw.cpp FingerPose): -1 a fist, 0 round a weapon's grip, 1 an open hand. A hand on a gun
    # stays on its grip; the throwing hand opens as the throw releases (p_ext); a punch is a fist; the cigarette hand
    # barely opens; a bare hand hangs half open.
    finger_open = 0.55
    if weapon > 0.0 and throwable < 0.5:
        finger_open = 0.0
    elif throwable > 0.5 and not left:
        finger_open = THROWN_GRIP + (1.0 - THROWN_GRIP) * p_ext if punch >= 0.0 else THROWN_GRIP
    elif punch >= 0.0:
        finger_open = -1.0
    elif smoke > 0.01 and not left:
        finger_open = 0.55 * (1.0 - smoke) + 0.16 * smoke
    else:
        # The hand closes loosely in a run.
        finger_open = 0.55 - 1.00 * run * amp + 0.08 * amp * math.sin(leg + math.pi - 0.9)
    finger_open = -1.0 if finger_open < -1.0 else (1.0 if finger_open > 1.0 else finger_open)
    # A standing body is not a statue: it breathes, its weight drifts from foot to foot and it looks about. `still`
    # is how much of that shows (nothing while the legs are carrying him somewhere), and `idle` is the clock.
    still = 1.0 - 2.2 * amp - run
    still = 0.0 if still < 0.0 else (1.0 if still > 1.0 else still)
    breathe = math.sin(idle * 1.35)
    # models3d_draw.cpp IdleShift: the weight rests on one leg for some seconds and goes over to the other.
    sway = math.tanh(1.9 * (math.sin(idle * 0.52) + 0.35 * math.sin(idle * 0.31 + 1.3))) if idle else 0.0
    drift = 1.0 - 0.75 * gun_aim
    look = math.sin(idle * 0.31 + 0.7)
    if "Hip" in name:
        splay = -0.030 * amp - 0.025 * run + 0.100 * stance
        return twist_roll_lean(-hip_yaw, (splay if left else -splay) - hip_roll - hip_shift / LEG_LEN, swing * 0.70)
    if "Thigh" in name:
        return twist_roll_lean(0.0, (-0.035 * amp + 0.050 * stance) if left else (0.035 * amp - 0.050 * stance),
                               swing * 0.30)
    if "Calf" in name:
        return rot_x(-knee)
    if "Foot" in name:
        # The ankle takes the leg's own angle out and puts the sole's pitch in: a planted foot lies flat.
        return rot_x(max(-0.75, min(0.60, pitch - (swing - knee))))
    if "Toe" in name:
        return rot_x(toe)
    if "UpperArm" in name:
        away = 0.085 * (0.55 + 0.45 * amp) + 0.03 * run
        bob = 0.05 * amp * math.sin(leg + math.pi)
        if smoke > 0.01 and not left and weapon <= 0.0 and punch < 0.0:
            return arm_pose(SMOKE_POSE[0] * smoke, away * (1.0 - smoke) + SMOKE_POSE[1] * smoke,
                            SMOKE_POSE[2] * smoke)
        if weapon > 0.0 and throwable < 0.5:
            if two_handed > 0.5:
                arm = 1 if left else 0
                if left and rest_hold > 0.001:
                    # The shoulders have taken the chest's lean out for the gun's sake: the free arm gives it back.
                    free_roll = free_out * (1.0 - 0.6 * attack)
                    free_lean = (free_swing - 0.09 * amp - 0.31 * run) * (1.0 - 0.7 * attack) + 0.10 * attack
                    hold = 1.0 - rest_hold
                    return arm_pose(free_twist * rest_hold + two_hand(1, 0) * hold, free_roll + (two_hand(1, 1) - free_roll) * hold,
                                    free_lean + (two_hand(1, 2) - free_lean) * hold)
                return arm_pose(two_hand(arm, 0), two_hand(arm, 1),
                                two_hand(arm, 2) + (0.0 if left else rest_step + aim_give - 0.30 * rest_hold * run))
            if left and paired < 0.5:
                return arm_pose(free_twist * (1.0 - attack), free_out * (1.0 - 0.6 * attack),
                                (free_swing - 0.09 * amp - 0.31 * run) * (1.0 - 0.7 * attack) + 0.10 * attack)
            # Waiting in a ready carry the pistol hangs lower and gives with the steps; raised to the aim it is
            # steady — the stride's bob came through the arm and pointed the barrel 10 degrees up every step. With
            # a pistol in each hand the left arm takes the same pose with its roll negated (the left arm's axis
            # points the other way, so the roll that brings the right hand in swings the left one out). Turn 790:
            # in the rest hold (`rest` 1, not aiming) the arm hangs almost straight and the gun points at the road by
            # the thigh instead of the mid-height carry.
            carry = 0.26 + 0.05 * amp * (1.0 - attack) - 0.14 * rest_hold
            roll = -0.06 + 0.03 * attack - 0.04 * rest_hold
            return twist_roll_lean(0.0, -roll if left else roll,
                                   carry + 0.20 * attack + bob * (1.0 - gun_aim) + 0.05 * rc +
                                   0.018 * still * breathe * rest_hold + rest_step + aim_give)
        if throwable > 0.5:
            if left:
                if punch >= 0.0:
                    return twist_roll_lean(0.0, -0.20, 0.40 + 0.55 * p_ext)
                return arm_pose(free_twist, free_out, free_swing)
            bob = 0.04 * amp * math.sin(leg + math.pi)
            if punch >= 0.0:
                return throw_arm(0, punch)
            return twist_roll_lean(0.0, -0.06, 0.22 + 0.10 * attack + bob + rest_step)
        if punch >= 0.0:
            if left:
                return twist_roll_lean(0.0, -0.28 - 0.10 * p_ext, 0.50 + 0.15 * p_ext)
            return twist_roll_lean(0.0, 0.10 + 0.12 * p_ext, 0.20 + 1.15 * p_ext)
        return arm_pose(free_twist if left else -free_twist, (free_out if left else -free_out) + 0.020 * still * breathe,
                        free_swing + 0.012 * still * breathe)
    if "Shoulder" in name:
        if punch >= 0.0 and not left:
            return twist_roll_lean(0.0, 0.0, 0.05 + 0.28 * p_ext)
        if weapon > 0.0 and throwable < 0.5:
            # The gun and both arms ride on the chest, and the chest leans into a run and into the aim; the
            # shoulders take that lean back out so the barrel keeps one pitch. The step's own sway is cut as the
            # sights come up: a steady aim, a loose carry. Turn 979: the carry's sway grows with the run (both
            # shoulder joints turn together, so the two hands stay on the gun) — the carried gun gave nothing with
            # the steps and read as frozen on a running body.
            return twist_roll_lean(0.0, 0.0, 0.09 * amp + 0.31 * run + 0.11 * attack - 0.40 * port + AIM_PITCH * gun_aim +
                                   (0.03 * amp + 0.055 * run * amp + 0.05 * port) * math.sin(leg + math.pi) *
                                   (1.0 - 0.6 * gun_aim))
        # The shoulder goes with its arm and gives at each foot strike.
        roll = free_swing * 0.12 - (0.020 + 0.025 * run) * amp * math.cos(2.0 * (phase - 0.5 * math.pi) - 0.9)
        return twist_roll_lean(0.0, roll if left else -roll,
                               (0.09 + 0.05 * run) * amp * arm_stride + 0.012 * still * breathe)
    if "ForeArm" in name:
        if weapon > 0.0 and throwable < 0.5:
            if two_handed > 0.5:
                arm = 1 if left else 0
                fold = two_hand(arm, 3) + 0.10 * rc * (0.0 if left else 1.0)
                if left and rest_hold > 0.001:
                    free_fold = free_elbow + 0.10 * attack
                    fold = free_fold + (fold - free_fold) * (1.0 - rest_hold)
                elif not left:
                    fold += rest_tuck + rest_bob
                return rot_x(fold)
            if left and paired < 0.5:
                return rot_x(free_elbow * (1.0 - attack) + (0.30 + 0.80 * run) * attack)
            return rot_x(0.62 - 0.30 * rest_hold + 0.45 * attack + 0.22 * rc +
                         0.10 * amp * (1.0 - attack) + 0.015 * still * breathe * rest_hold + rest_tuck + rest_bob)
        if throwable > 0.5:
            if left:
                if punch >= 0.0:
                    return rot_x(0.70 + 0.15 * p_ext)
                return rot_x(free_elbow)
            if punch >= 0.0:
                return throw_arm(1, punch)
            return rot_x(0.95 + 0.15 * attack + rest * (1.0 - attack) * run_fold * run)
        if punch >= 0.0:
            if left:
                return rot_x(1.40 - 0.15 * p_ext)
            return rot_x(0.15 + 1.15 * (1.0 - p_ext))
        if smoke > 0.01 and not left and weapon <= 0.0 and punch < 0.0:
            return rot_x((0.16 + 0.20 * amp + elbow) * (1.0 - smoke) + SMOKE_POSE[3] * smoke)
        return rot_x(free_elbow + 0.03 * still * breathe)
    if name.startswith(FINGER_NAMES):
        return finger_pose(name, finger_open, left)
    if "Hand" in name:
        if smoke > 0.01 and not left and weapon <= 0.0 and punch < 0.0:
            return twist_roll_lean(0.0, SMOKE_POSE[5] * smoke,
                                   0.10 * amp * max(0.0, math.sin(leg + math.pi + 0.2)) * (1.0 - smoke) +
                                   SMOKE_POSE[4] * smoke)
        if punch >= 0.0:
            if left:
                return rot_x(0.10 - 0.10 * p_ext)
            if throwable > 0.5:
                return throw_arm(2, punch)
            return rot_x(0.10 + 0.20 * p_ext)
        if weapon > 0.0 and throwable < 0.5 and two_handed > 0.5:
            arm = 1 if left else 0
            # Turn 979: the wrist takes back the elbow's tuck less the run's muzzle lift (rest_lift) and half the
            # step's bob (rest_bob), so the carried gun points forward-down instead of at the road and rides the
            # step. Turn 985: and the step's swing of the whole arm (rest_step), which swept the lowered muzzle.
            if left:
                hold = 1.0 - rest_hold
                return twist_roll_lean(0.0, two_hand(1, 5) * hold, two_hand(1, 4) * hold + free_wrist * rest_hold)
            return twist_roll_lean(0.0, two_hand(arm, 5),
                                   two_hand(arm, 4) - (rest_tuck + 0.5 * rest_bob - rest_lift + rest_step))
        if weapon <= 0.0 or (left and paired < 0.5):
            return rot_x(free_wrist * (1.0 - gun_aim))
        # The wrist follows the forearm with a lag so the hand does not look welded on; holding a sight on a target
        # the wrist is what steadies the gun, so the lag goes out as the aim comes up. Turn 803: at rest the wrist
        # also takes back the elbow's tuck; turn 979 adds the run's muzzle lift and the step's bob; turn 985 the
        # step's swing of the arm (rest_line), which kept the pistol's muzzle sweeping.
        return rot_x(0.10 * amp * max(0.0, math.sin(leg + math.pi + 0.2)) * (1.0 - gun_aim) - rest_tuck -
                     0.5 * rest_bob + rest_lift - rest_line + (0.35 if throwable > 0.5 else 0.0))
    if "Pelvis" in name:
        yaw = hip_yaw
        if punch >= 0.0 and throwable < 0.5:
            yaw -= 0.10 * p_ext
        # The hip drops on the side of the leg that is off the ground (it is mid-swing at phase 0 for the left leg),
        # and the whole body drifts over the foot that is carrying it.
        m = twist_roll_lean(yaw + 0.030 * still * sway * drift, hip_roll + 0.034 * still * sway * drift,
                            -0.10 * run + 0.015 * rc + wave_nod[0])
        m[1, 3] += pelvis_height(phase, amp, run, stance)
        m[0, 3] += hip_shift - 0.0058 * still * sway * drift
        return m
    if "Spine3" in name:
        yaw = -0.04 * amp * stride + wave_yaw[3]
        if punch >= 0.0:
            yaw += (0.06 * p_wind - 0.05 * (1.0 - p_wind)) if throwable > 0.5 else -0.05 * p_ext
        return twist_roll_lean(yaw, 0.04 * amp * math.cos(phase) + wave_roll[3] - 0.013 * still * sway * drift,
                               -(0.02 * amp + 0.04 * run) + wave_nod[3] + 0.004 * still * breathe)
    if "Spine2" in name:
        yaw = -0.04 * amp * stride + wave_yaw[2]
        if punch >= 0.0:
            yaw += (0.05 * p_wind - 0.04 * (1.0 - p_wind)) if throwable > 0.5 else -0.05 * p_ext
        return twist_roll_lean(yaw, 0.04 * amp * math.cos(phase) + wave_roll[2] - 0.013 * still * sway * drift,
                               -(0.02 * amp + 0.03 * run) + wave_nod[2] + 0.02 * rc + 0.005 * still * breathe)
    if "Spine" in name:
        yaw = -0.05 * amp * stride + wave_yaw[1]
        if punch >= 0.0:
            yaw += (0.12 * p_wind - 0.10 * (1.0 - p_wind)) if throwable > 0.5 else -0.10 * p_ext
        return twist_roll_lean(yaw, 0.07 * amp * math.cos(phase) + wave_roll[1] - 0.012 * still * sway * drift,
                               -0.03 * run + wave_nod[1] + 0.02 * rc + 0.006 * still * breathe)
    if "Chest" in name:
        yaw = -0.10 * amp * stride * (1.0 - 0.6 * armed) + wave_yaw[4]
        lean = -(0.05 * amp + 0.11 * run + 0.05 * attack) + wave_nod[4]
        if weapon > 0.0 and throwable < 0.5:
            lean -= 0.06 * attack
            yaw += 0.06 * two_handed * attack * (0.0 if pistol else 1.0)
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
        roll = -0.12 * amp * math.cos(phase) + wave_roll[4] - 0.014 * still * sway * drift + gun_aim * 0.025 * amp * math.cos(phase)
        return twist_roll_lean(yaw, roll, lean - 0.014 * still * breathe)
    if "Neck2" in name:
        yaw = 0.025 * amp * stride + wave_yaw[5]
        if punch >= 0.0:
            yaw += (-0.05 * p_wind + 0.05 * p_ext) if throwable > 0.5 else 0.05 * p_ext
        return twist_roll_lean(yaw + 0.030 * still * look + 0.20 * look_yaw, 0.015 * amp * math.cos(phase) + wave_roll[5],
                               0.015 * amp + 0.004 * still * breathe + 0.05 * run + 0.02 * attack + wave_nod[5])
    if "Neck" in name:
        yaw = 0.04 * amp * stride + wave_yaw[6]
        if punch >= 0.0:
            yaw += (-0.12 * p_wind + 0.12 * p_ext) if throwable > 0.5 else 0.12 * p_ext
        return twist_roll_lean(yaw + 0.045 * still * look + 0.30 * look_yaw, 0.03 * amp * math.cos(phase) + wave_roll[6],
                               0.03 * amp - 0.006 * still * breathe + 0.10 * run + 0.03 * attack + wave_nod[6])
    if "Head" in name:
        yaw = 0.05 * amp * stride + wave_yaw[7]
        if punch >= 0.0:
            yaw += (-0.10 * p_wind + 0.10 * p_ext) if throwable > 0.5 else 0.10 * p_ext
        return twist_roll_lean(yaw + 0.050 * still * look + 0.50 * look_yaw,
                               0.05 * amp * math.cos(phase) + wave_roll[7] + 0.018 * still * sway,
                               0.02 * amp * (1.0 - math.cos(2.0 * phase)) - 0.12 * smoke - 0.012 * still * breathe
                               + 0.07 * run + 0.01 * attack + wave_nod[7])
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


def joint_anim_vault(name, t, phase=0.0, amp=0.0, run=0.0):
    """models3d_draw.cpp VaultAnim() as BuildBones mixes it into the walk: the leap over a vehicle, blended over the
    standing or walking pose by sin(pi*t), t 0..1 through the game's own jump frames. The torso leans over the bonnet, the
    pelvis lifts and the tucked legs sweep to one side with the left arm reaching down. The plain jump, the falls, the
    fists and the car poses follow the sprites' frames: tools/models/pedclips.py."""
    left = ".L" in name

    out = None
    if "Hip" in name:
        out = twist_roll_lean(0.0, (-0.60 if left else -0.32) * 0.7,
                              (2.10 if left else 1.60) * 0.66)
    elif "Thigh" in name:
        out = twist_roll_lean(0.0, (-0.60 if left else -0.32) * 0.3,
                              (2.10 if left else 1.60) * 0.34)
    elif "Calf" in name:
        out = rot_x(-(0.15 + (2.00 if left else 1.70)))
    elif "Foot" in name:
        out = rot_x(-0.45)
    elif "Toe" in name:
        out = rot_x(0.10)
    elif "UpperArm" in name:
        out = twist_roll_lean(0.0, (-0.50 if left else -0.90),
                              (1.35 if left else 0.20))
    elif "Shoulder" in name:
        out = twist_roll_lean(0.0, 0.0, 0.10)
    elif name.startswith(FINGER_NAMES):
        out = finger_pose(name, 0.9 if left else 0.5, left)
    elif "ForeArm" in name:
        out = rot_x((0.25 if left else 0.85))
    elif "Hand" in name:
        out = rot_x((-0.75 if left else -0.10))
    elif "Pelvis" in name:
        out = twist_roll_lean(0.0, -0.16, -0.60)
        out[1, 3] += 0.160
    elif "Spine2" in name:
        out = twist_roll_lean(0.0, 0.0, -0.08)
    elif "Spine3" in name:
        out = twist_roll_lean(0.0, 0.0, -0.08)
    elif "Spine" in name:
        out = twist_roll_lean(0.0, 0.0, -0.10)
    elif "Chest" in name:
        out = twist_roll_lean(0.0, 0.0, -0.16)
    elif "Neck2" in name:
        out = twist_roll_lean(0.0, 0.0, 0.18)
    elif "Neck" in name:
        out = twist_roll_lean(0.0, 0.0, 0.20)
    elif "Head" in name:
        out = twist_roll_lean(0.0, 0.0, 0.35)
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


# The weapons are authored for a hand whose joint is here (|x|, y, z); what is between that and a body's own hand is taken
# out where a weapon is hung in it (models3d_draw.cpp kWeaponHand).
WEAPON_HAND = (0.062, 0.1995, 0.0)


def weapon_shift(ped, name="Hand.R"):
    """How far a weapon has to move to lie in the hand of this body's rest pose."""
    hand = next(j for j, node in enumerate(ped["skinjoints"]) if ped["names"][node] == name)
    at = -ped["ibm"][hand][3][:3].astype(float)
    return at - np.array([math.copysign(WEAPON_HAND[0], at[0]), WEAPON_HAND[1], WEAPON_HAND[2]])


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
            src = src + weapon_shift(ped, name)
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
    elif what in ("runrest1", "runrest2"):
        # The player running with his gun down (rest hold): what a run with a weapon looks like in the game.
        cls = 1.0 if what == "runrest1" else 2.0
        wt = max(0, args.weapon_model) if args.weapon_model >= 0 else (0 if what == "runrest1" else 1)
        poses = [("p %.2f" % p, lambda n, p=p: joint_anim(n, p * 2.0 * math.pi, 1.0, 1.0, cls, 0.0, -1.0, 0.0, 0.0,
                                                         0.0, None, 1.0, 0.0, wt)) for p in phases]
    elif what == "smoke":
        poses = [("s %.2f" % s, lambda n, s=s: joint_anim(n, 0.0, 0.0, 0.0, 0.0, 0.0, -1.0, 0.0, s)) for s in
                 (0.0, 0.25, 0.5, 0.75, 1.0)]
    elif what == "throw":
        poses = [("t %.2f" % t, lambda n, t=t: joint_anim(n, 0.0, 0.0, 0.0, 3.0, 0.0, t)) for t in strike]
    elif what == "throwwalk":
        poses = [("p %.2f" % p, lambda n, p=p: joint_anim(n, p * 2.0 * math.pi, 1.0, 0.0, 3.0, 0.0, -1.0))
                 for p in phases]
    elif what == "recoil":
        poses = [("r %.2f" % r, lambda n, r=r: joint_anim(n, 0.0, 0.0, 0.0, 2.0, 1.0, -1.0, r)) for r in strike]
    elif what == "vault":
        poses = [("t %.1f" % (i / 5.0), lambda n, i=i: joint_anim_vault(n, i / 5.0)) for i in range(6)]
    else:
        parser.error("no such action: %s (jump, falls, fists, car poses: tools/models/pedclips.py --sheet)" % what)
    strip(model, out, poses, hair=args.hair, beard=args.beard, face=args.face, outfit=args.outfit,
          draw_all=args.all, size=args.size, weapon_model=args.weapon_model, yaw=args.yaw,
          pitch=args.pitch)
