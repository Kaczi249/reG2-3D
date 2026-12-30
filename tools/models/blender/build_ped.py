# Builds a pedestrian in Blender from the spec `tools/peds.py --dump-spec` writes.
#
#   blender -b --factory-startup --python tools/blender/build_ped.py -- <ped_spec.json> <out.glb> [build 0|1|2]
#
# The body is lofted torso and limbs, a head with jaw, ears and a hair cap, hands with four fingers wrapped round
# the weapon's grip channel and a thumb over it, feet with a toe — assembled here in bmesh from the spec's rest
# pose. The body lofts quote their own silhouette (half width and half depth per ring, see `body()`), so the torso
# is narrower than the arms that hang beside it: `tools/peds.py` builds its own, older body for measuring only. Blender also builds the rig: an armature with the 57 bones the renderer's
# walk and jump cycles address by name (27 for the body and 20 for the fingers: four fingers and a thumb, two bones
# each, per hand — placed by `_finger_bones` in tools/models/peds.py), vertex groups with weights blended across
# each joint (so the limbs bend instead of breaking at the seams), and the GLB export that carries the skin.
#
# Axes: the game reads glTF (up +Y, forward -Z); Blender is up +Z, forward +Y, and the exporter converts. The rig's
# bones point straight up with roll 0, so a joint's local X is the model's left-right axis — which is what the
# renderer's JointAnim rotates to bend a hip, knee or elbow.
import bisect
import copy
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import handmesh
import tailor

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
if len(args) < 2:
    raise SystemExit("usage: build_ped.py -- <ped_spec.json> <out.glb> [build]")
spec_path, glb_out = args[0], args[1]
build = int(args[2]) if len(args) > 2 else 0
with open(spec_path, "r", encoding="utf-8") as handle:
    spec = json.load(handle)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'

FACE_COUNT = 10     # eight faces of the street and the hero's two (8 with the vest, 9 with the jacket)
MATERIALS = ["ped_shirt", "ped_pants", "ped_skin", "ped_hair", "ped_shoes", "ped_sleeve", "ped_eye",
             "ped_lip", "ped_iris", "ped_buckle", "ped_sole"] + ["ped_hair_%d" % i for i in range(11)] + \
            ["ped_beard_%d_f%d" % (b, i) for b in range(1, 5) for i in range(FACE_COUNT)] + \
            ["ped_skin_f%d" % i for i in range(FACE_COUNT)] + ["ped_lip_f%d" % i for i in range(FACE_COUNT)] + \
            ["ped_seam_f%d" % i for i in range(FACE_COUNT)] + ["ped_brow_f%d" % i for i in range(FACE_COUNT)] + \
            ["ped_sleeve_long", "ped_sleeve_short", "ped_skin_arm", "ped_vest", "ped_vest_pouch",
             "ped_vest_strap", "ped_belt", "ped_pouch", "ped_holster", "ped_gloves", "ped_shoes_low",
             "ped_shoes_boot", "ped_pants_pocket", "ped_helmet", "ped_helmet_visor", "ped_helmet_badge",
             "ped_vest_stripe", "ped_vest_pad", "ped_vest_badge", "ped_cig", "ped_ember", "ped_pupil",
             "ped_jacket", "ped_sleeve_jacket", "ped_sleeve_rolled", "ped_zip", "ped_collar", "ped_collar_crew",
             "ped_placket", "ped_button", "ped_watch", "ped_watch_face", "ped_mannequin",
             "ped_mannequin_brief",
             "ped_hoodie", "ped_sleeve_hoodie", "ped_sweater", "ped_sleeve_sweater",
             "ped_bomber", "ped_sleeve_bomber", "ped_coat", "ped_sleeve_coat",
             "ped_overshirt", "ped_sleeve_overshirt", "ped_bomber_zip", "ped_coat_trim",
             "ped_pants_long", "ped_pants_short", "ped_skin_leg", "ped_shoes_tall",
             "ped_suit", "ped_sleeve_suit", "ped_longcoat", "ped_sleeve_longcoat", "ped_tie", "ped_collar_formal", "ped_glasses", "ped_glasses_lens",
             "ped_mask", "ped_balaclava", "ped_lab", "ped_lab_sign", "ped_lab_dial", "ped_loony_red", "ped_loony_white",
             "ped_loony_head_band", "ped_loony_head_wire", "ped_loony_head_eye", "ped_loony_head_pupil",
             "ped_krishna_mark", "ped_krishna_paper", "ped_krishna_ink", "ped_zaibatsu", "ped_zaibatsu_z", "ped_plaid"] + \
            ["ped_mask_f%d" % i for i in range(FACE_COUNT)] + ["ped_balaclava_f%d" % i for i in range(FACE_COUNT)] + \
            ["ped_cap", "ped_cap_peak", "ped_braces", "ped_braces_clip", "ped_tattoo_ink", "ped_tattoo_blue", "ped_tattoo_red"] + \
            ["ped_gilet", "ped_gilet_skin", "ped_gilet_zip", "ped_gilet_strap", "ped_helmet_glass", "ped_fingers"]
SHIRT, PANTS, SKIN, HAIR, SHOES, SLEEVE, EYE, LIP, IRIS, BUCKLE, SOLE = range(11)
(HAIR_SHORT, HAIR_LONG, HAIR_CAP, HAIR_BUZZ, HAIR_AFRO, HAIR_TAIL, HAIR_MOHAWK, HAIR_BEANIE,
 HAIR_MOP, HAIR_RECEDE, HAIR_SWEPT) = range(11, 22)
# The clothing layers: each garment is its own material so the renderer draws only the ones a look's outfit names
# (models3d_draw.cpp, kPedShortSleeves / kPedVest / ... — read from port/src/ped_looks.hpp). The layer rule keys on
# the name, so `ped_sleeve_long` / `ped_sleeve_short` / `ped_skin_arm` all take the sleeve's or the skin's colour.
SLEEVE_LONG = MATERIALS.index("ped_sleeve_long")
SLEEVE_SHORT = MATERIALS.index("ped_sleeve_short")
SKIN_ARM = MATERIALS.index("ped_skin_arm")
JACKET = MATERIALS.index("ped_jacket")
SLEEVE_JACKET = MATERIALS.index("ped_sleeve_jacket")
SLEEVE_ROLLED = MATERIALS.index("ped_sleeve_rolled")
# Turn 977: the second outfit on the same body — a hooded sweatshirt, a knit sweater, a bomber jacket, a long coat
# and an open overshirt, each its own garment with its own sleeves (port/3D/models3d_draw.hpp kPedHoodie ...).
HOODIE = MATERIALS.index("ped_hoodie")
SLEEVE_HOODIE = MATERIALS.index("ped_sleeve_hoodie")
SWEATER = MATERIALS.index("ped_sweater")
SLEEVE_SWEATER = MATERIALS.index("ped_sleeve_sweater")
BOMBER = MATERIALS.index("ped_bomber")
SLEEVE_BOMBER = MATERIALS.index("ped_sleeve_bomber")
COAT = MATERIALS.index("ped_coat")
SLEEVE_COAT = MATERIALS.index("ped_sleeve_coat")
OVERSHIRT = MATERIALS.index("ped_overshirt")
SLEEVE_OVERSHIRT = MATERIALS.index("ped_sleeve_overshirt")
# The bomber's zip, pull and welt pockets and the coat's buttons and buckle are each garment's own metal: sharing
# ped_zip / ped_buckle would draw the leather jacket's zip and the belt's buckle on every garment that is worn.
BOMBER_ZIP = MATERIALS.index("ped_bomber_zip")
COAT_TRIM = MATERIALS.index("ped_coat_trim")
ZIP = MATERIALS.index("ped_zip")
COLLAR = MATERIALS.index("ped_collar")
COLLAR_CREW = MATERIALS.index("ped_collar_crew")
PLACKET = MATERIALS.index("ped_placket")
BUTTON = MATERIALS.index("ped_button")
WATCH = MATERIALS.index("ped_watch")
WATCH_FACE = MATERIALS.index("ped_watch_face")
VEST = MATERIALS.index("ped_vest")
VEST_POUCH = MATERIALS.index("ped_vest_pouch")
VEST_STRAP = MATERIALS.index("ped_vest_strap")
VEST_STRIPE = MATERIALS.index("ped_vest_stripe")
VEST_PAD = MATERIALS.index("ped_vest_pad")
VEST_BADGE = MATERIALS.index("ped_vest_badge")
BELT = MATERIALS.index("ped_belt")
POUCH = MATERIALS.index("ped_pouch")
HOLSTER = MATERIALS.index("ped_holster")
GLOVES = MATERIALS.index("ped_gloves")
SHOES_LOW = MATERIALS.index("ped_shoes_low")
SHOES_BOOT = MATERIALS.index("ped_shoes_boot")
PANTS_POCKET = MATERIALS.index("ped_pants_pocket")
# The leg wear the sprite's lower-leg run tells apart (frame3d.cpp SamplePedColours): long trousers, shorts with the
# bare leg under them, or breeches (the shorts) in knee-high boots. ped_pants itself is only the hips.
PANTS_LONG = MATERIALS.index("ped_pants_long")
PANTS_SHORT = MATERIALS.index("ped_pants_short")
SKIN_LEG = MATERIALS.index("ped_skin_leg")
SHOES_TALL = MATERIALS.index("ped_shoes_tall")
# Turn 1039: what the concept art dresses the gangs and the law in.
SUIT, SLEEVE_SUIT, LONGCOAT, SLEEVE_LONGCOAT = (MATERIALS.index("ped_" + n) for n in ("suit", "sleeve_suit", "longcoat", "sleeve_longcoat"))
TIE, GLASSES, GLASSES_LENS, PLAID = (MATERIALS.index("ped_" + n) for n in ("tie", "glasses", "glasses_lens", "plaid"))
LAB, LAB_SIGN, LAB_DIAL = (MATERIALS.index("ped_" + n) for n in ("lab", "lab_sign", "lab_dial"))
LOONY_RED, LOONY_WHITE = (MATERIALS.index("ped_" + n) for n in ("loony_red", "loony_white"))
KRISHNA_PAPER, KRISHNA_INK = (MATERIALS.index("ped_" + n) for n in ("krishna_paper", "krishna_ink"))
ZAIBATSU, ZAIBATSU_Z = (MATERIALS.index("ped_" + n) for n in ("zaibatsu", "zaibatsu_z"))
# The cigarette in the right hand and its lit end: the renderer draws them only while its body is smoking
# (models3d_draw.cpp, PedWears: Instance::mSmoke), so a non-smoker carries none.
CIG = MATERIALS.index("ped_cig")
EMBER = MATERIALS.index("ped_ember")
# The pupil: its own dark material, independent of the hair slot (a blond or ginger ped used to get yellow pupils
# because the pupil took ped_hair).
PUPIL = MATERIALS.index("ped_pupil")
# ped_lip, ped_iris and ped_sole are shades of the skin, hair and shoe the pedestrian is wearing (the renderer
# derives them, models3d_draw.cpp); these are the stand-ins for the file and for tools/modelsheet.py. The buckle is
# brass on everybody. The garments' stand-ins are the hero render's palette (docs-3d/reference/hero-3d-target.png).
MATERIAL_BASE = {"ped_eye": (0.62, 0.61, 0.58),
                 "ped_lip": (0.42, 0.22, 0.20),
                 "ped_iris": (0.22, 0.15, 0.10),
                 "ped_pupil": (0.015, 0.015, 0.020),
                 "ped_buckle": (0.58, 0.47, 0.22),
                 "ped_sole": (0.10, 0.10, 0.11),
                 "ped_vest": (0.106, 0.110, 0.122),
                 "ped_vest_pouch": (0.095, 0.099, 0.110),
                 "ped_vest_strap": (0.095, 0.099, 0.110),
                 "ped_belt": (0.10, 0.10, 0.11),
                 "ped_pouch": (0.085, 0.088, 0.097),
                 "ped_holster": (0.075, 0.078, 0.085),
                 "ped_gloves": (0.075, 0.078, 0.085),
                 "ped_shoes_low": (0.10, 0.09, 0.08),
                 "ped_shoes_boot": (0.09, 0.09, 0.10),
                 "ped_pants_pocket": (0.17, 0.18, 0.20),
                 "ped_pants_long": (0.17, 0.18, 0.20), "ped_pants_short": (0.17, 0.18, 0.20),
                 "ped_skin_leg": (0.75, 0.52, 0.38), "ped_shoes_tall": (0.09, 0.09, 0.10),
                 "ped_helmet": (0.13, 0.15, 0.18),
                 "ped_helmet_visor": (0.86, 0.66, 0.18),
                 "ped_helmet_badge": (0.80, 0.78, 0.70),
                 "ped_helmet_glass": (0.030, 0.034, 0.042),
                 "ped_fingers": (0.075, 0.078, 0.085),
                 "ped_vest_stripe": (0.80, 0.82, 0.84),
                 "ped_vest_pad": (0.85, 0.63, 0.21),
                 "ped_vest_badge": (0.82, 0.84, 0.82),
                 "ped_cig": (0.86, 0.85, 0.80),
                 "ped_ember": (0.95, 0.42, 0.10),
                 "ped_jacket": (0.115, 0.120, 0.130),
                 "ped_sleeve_jacket": (0.115, 0.120, 0.130),
                 "ped_sleeve_rolled": (0.115, 0.120, 0.130),
                 "ped_hoodie": (0.28, 0.33, 0.38), "ped_sleeve_hoodie": (0.28, 0.33, 0.38),
                 "ped_sweater": (0.42, 0.40, 0.35), "ped_sleeve_sweater": (0.42, 0.40, 0.35),
                 "ped_bomber": (0.47, 0.17, 0.12), "ped_sleeve_bomber": (0.47, 0.17, 0.12),
                 "ped_coat": (0.40, 0.33, 0.24), "ped_sleeve_coat": (0.40, 0.33, 0.24),
                 "ped_overshirt": (0.36, 0.42, 0.40), "ped_sleeve_overshirt": (0.36, 0.42, 0.40),
                 "ped_bomber_zip": (0.30, 0.30, 0.33),
                 "ped_coat_trim": (0.58, 0.47, 0.22),
                 "ped_zip": (0.30, 0.30, 0.33),
                 "ped_button": (0.30, 0.26, 0.18),
                 "ped_watch": (0.085, 0.072, 0.062),
                 "ped_watch_face": (0.38, 0.39, 0.42),
                 "ped_mannequin": (0.66, 0.46, 0.34),
                 "ped_mannequin_brief": (0.13, 0.14, 0.17),
                 # the pieces with a colour of their own on every look (PedSlot -1): the renderer takes these
                 "ped_suit": (0.055, 0.058, 0.070), "ped_sleeve_suit": (0.055, 0.058, 0.070),
                 "ped_longcoat": (0.050, 0.052, 0.060), "ped_sleeve_longcoat": (0.050, 0.052, 0.060),
                 "ped_tie": (0.030, 0.034, 0.055), "ped_plaid": (0.60, 0.66, 0.42),
                 "ped_glasses": (0.060, 0.060, 0.065), "ped_glasses_lens": (0.020, 0.050, 0.058),
                 "ped_mask": (0.035, 0.040, 0.050), "ped_balaclava": (0.050, 0.070, 0.120),
                 **{"ped_mask_f%d" % i: (0.035, 0.040, 0.050) for i in range(FACE_COUNT)},
                 **{"ped_balaclava_f%d" % i: (0.050, 0.070, 0.120) for i in range(FACE_COUNT)},
                 "ped_lab": (0.060, 0.066, 0.078), "ped_lab_sign": (0.86, 0.70, 0.06), "ped_lab_dial": (0.78, 0.76, 0.64),
                 "ped_loony_red": (0.70, 0.045, 0.040), "ped_loony_white": (0.86, 0.85, 0.82),
                 "ped_loony_head_band": (0.70, 0.045, 0.040), "ped_loony_head_wire": (0.42, 0.44, 0.46),
                 "ped_loony_head_eye": (0.84, 0.84, 0.82), "ped_loony_head_pupil": (0.02, 0.02, 0.025),
                 "ped_krishna_mark": (0.86, 0.82, 0.74), "ped_krishna_paper": (0.80, 0.74, 0.62), "ped_krishna_ink": (0.42, 0.13, 0.05),
                 "ped_zaibatsu": (0.030, 0.030, 0.034), "ped_zaibatsu_z": (0.88, 0.70, 0.10),
                 "ped_cap": (0.16, 0.11, 0.08), "ped_cap_peak": (0.085, 0.090, 0.100),
                 "ped_braces": (0.045, 0.095, 0.270), "ped_braces_clip": (0.200, 0.130, 0.075),
                 "ped_gilet": (0.200, 0.200, 0.200), "ped_gilet_skin": (0.75, 0.52, 0.38),
                 "ped_gilet_zip": (0.30, 0.30, 0.33), "ped_gilet_strap": (0.200, 0.120, 0.050),
                 "ped_tattoo_ink": (0.090, 0.110, 0.150), "ped_tattoo_blue": (0.150, 0.280, 0.440), "ped_tattoo_red": (0.500, 0.130, 0.080),
                 **{"ped_hair_%d" % i: (0.16, 0.11, 0.08) for i in range(9)},
                 **{"ped_beard_%d_f%d" % (b, i): (0.16, 0.11, 0.08) for b in range(1, 4) for i in range(FACE_COUNT)},
                 **{"ped_beard_4_f%d" % i: (0.38, 0.30, 0.24) for i in range(FACE_COUNT)},
                 **{"ped_lip_f%d" % i: (0.42, 0.22, 0.20) for i in range(FACE_COUNT)},
                 **{"ped_seam_f%d" % i: (0.16, 0.11, 0.08) for i in range(FACE_COUNT)},
                 **{"ped_brow_f%d" % i: (0.13, 0.09, 0.06) for i in range(FACE_COUNT)}}

rest = spec["rest_pose"]
parents = spec.get("parents", {})
bones = spec["bones"]
bone_index = {name: i for i, name in enumerate(bones)}
info = next((b for b in spec["builds"] if b["build"] == build), None)
if info is None:
    raise SystemExit("no build %d in %s (expected one of %s)"
                     % (build, spec_path, ", ".join(str(b["build"]) for b in spec["builds"])))
girth = info["girth"]
height_scale = info["height_scale"]


def p(name):
    x, y, z = rest[name]
    return Vector((x, y * height_scale, z))


def chain_weights(chain, value, band):
    """Weights along a bone chain at `value` on its joint axis (every chain stands on the game's Y axis in the rest
    pose): each joint blends the bone above and below it over ±band, and the weights sum to one. The result is the
    smooth skinning the renderer's shader blends (models.vert.glsl: four joints per vertex)."""
    joints = [joint for _bone, joint in chain]
    sign = 1.0 if joints[-1] > joints[0] else -1.0
    steps = []
    for i in range(1, len(chain)):
        t = ((value - joints[i]) * sign + band) / (2.0 * band)
        t = 0.0 if t < 0.0 else (1.0 if t > 1.0 else t)
        steps.append(t * t * (3.0 - 2.0 * t))
    out = {}
    for i, (name, _joint) in enumerate(chain):
        lower = steps[i - 1] if i > 0 else 1.0
        upper = 1.0 - steps[i] if i < len(steps) else 1.0
        weight = lower * upper
        if weight > 1e-4:
            out[name] = out.get(name, 0.0) + weight
    return out


# The torso blends through the spine joints (the small bones are 7-8 mm apart, so the band is just as narrow; the
# shirt, placket, vest and its pouches all read the same function, so every layer bends together).
TORSO_CHAIN = [(name, p(name)[1]) for name in ("Pelvis", "Spine", "Spine2", "Spine3", "Chest")]
NECK_CHAIN = [(name, p(name)[1]) for name in ("Chest", "Neck", "Neck2")]


def torso_weights(y):
    return chain_weights(TORSO_CHAIN, y, 0.007)


def neck_weights(y):
    return chain_weights(NECK_CHAIN, y, 0.010)


def arm_weights(side):
    chain = [(name + side, p(name + side)[1]) for name in ("UpperArm", "ForeArm", "Hand")]
    return lambda y: chain_weights(chain, y, 0.024)


def leg_weights(side):
    chain = [(name + side, p(name + side)[1]) for name in ("Hip", "Thigh", "Calf", "Foot")]
    return lambda y: chain_weights(chain, y, 0.020)


def to_blender(v):
    """Game/glTF axes (up +Y, forward -Z) -> Blender (up +Z, forward +Y)."""
    return Vector((v[0], -v[2], v[1]))


# What each material is made of, for the Blender viewport: the renderer takes a ped's colour from its look and its
# highlight from its own per-material table (models3d_draw.cpp uSpecStrength/uShininess), it never reads these — the
# GLB carries them for whoever opens the model. (metallic, roughness); the rest is matte cloth at (0.0, 0.80).
MATERIAL_PBR = {
    "ped_eye": (0.0, 0.10), "ped_iris": (0.0, 0.10), "ped_pupil": (0.0, 0.08),
    "ped_skin": (0.0, 0.55), "ped_skin_arm": (0.0, 0.58), "ped_lip": (0.0, 0.42),
    "ped_hair": (0.0, 0.62), "ped_beard": (0.0, 0.66),
    "ped_gilet": (0.0, 0.38), "ped_gilet_skin": (0.0, 0.58), "ped_gilet_zip": (0.82, 0.26), "ped_gilet_strap": (0.0, 0.38),
    "ped_jacket": (0.0, 0.38), "ped_holster": (0.0, 0.38),
    "ped_hoodie": (0.0, 0.88), "ped_sleeve_hoodie": (0.0, 0.88), "ped_sweater": (0.0, 0.92),
    "ped_sleeve_sweater": (0.0, 0.92), "ped_bomber": (0.0, 0.72), "ped_sleeve_bomber": (0.0, 0.72),
    "ped_coat": (0.0, 0.86), "ped_sleeve_coat": (0.0, 0.86), "ped_overshirt": (0.0, 0.90),
    "ped_sleeve_overshirt": (0.0, 0.90),
    "ped_bomber_zip": (0.80, 0.30), "ped_coat_trim": (0.80, 0.28),
    "ped_shoes": (0.0, 0.42), "ped_shoes_boot": (0.0, 0.42), "ped_shoes_low": (0.0, 0.42),
    "ped_buckle": (0.85, 0.24), "ped_zip": (0.82, 0.26), "ped_watch_face": (0.80, 0.20),
    "ped_helmet_visor": (0.05, 0.42), "ped_helmet_glass": (0.0, 0.08), "ped_helmet_badge": (0.80, 0.30), "ped_vest_badge": (0.80, 0.30),
    "ped_longcoat": (0.0, 0.34), "ped_sleeve_longcoat": (0.0, 0.34), "ped_glasses_lens": (0.0, 0.08), "ped_glasses": (0.6, 0.30),
    "ped_watch": (0.0, 0.30), "ped_button": (0.55, 0.35),
    "ped_mannequin": (0.0, 0.55),
}

bm = bmesh.new()
vert_weights = {}  # BMVert -> {bone: weight}: the skin the GLB carries (a dict since turn 817: the weld reuses verts)
for name in MATERIALS:
    mat = bpy.data.materials.new(name)
    r, g, b = MATERIAL_BASE.get(name, (0.8, 0.8, 0.8))
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        key = name
        while key not in MATERIAL_PBR and "_" in key:
            key = key.rsplit("_", 1)[0]
        metallic, roughness = MATERIAL_PBR.get(key, (0.0, 0.80))
        bsdf.inputs["Base Color"].default_value = (r, g, b, 1.0)
        bsdf.inputs["Metallic"].default_value = metallic
        bsdf.inputs["Roughness"].default_value = roughness
    mat.diffuse_color = (r, g, b, 1.0)


# Turn 817: the weld. The builder calls vert() for every ring of every loft and every corner of every box, so a
# point that two pieces share (a ring where a loft ends and the next starts, a box resting on a loft, the two halves
# of a symmetry seam) was two vertices in the file, and the glTF exporter split every vertex again for its uv. A
# vertex that is created at exactly the same place with the same skin weights is the same vertex — return the one
# already made. (The uv is per vertex since this turn too, see the uv pass, so the exporter now keeps one vertex per
# (material, position, normal): the model's 43 059 vertices became ~28 500.)
_vert_cache = {}
strand_uv = {}   # BMVert -> (u, v): the locks carry their own uv, along the lock
blood_of = {}    # BMVert -> 0..1: how red the skin is there (the face, the ears)
shade_of = {}    # BMVert -> 0..1: shade laid on by hand (the roots of a lock, the ribs of a knit), times the baked one
UV_DENSITY = 16.0  # tiles of the detail textures per metre


def vert(point, bone):
    """A vertex at `point` (game axes). `bone` is a bone name, a {bone: weight} dict, or a callable taking the
    point's height and returning one (the chain helpers above): the weights are normalised here."""
    if callable(bone):
        bone = bone(point.y)
    if isinstance(bone, str):
        weights = {bone: 1.0}
    else:
        weights = {name: float(weight) for name, weight in bone.items() if weight > 0.0}
        total = sum(weights.values())
        if total <= 0.0:
            raise ValueError("vertex without a bone weight")
        weights = {name: weight / total for name, weight in weights.items()}
    key = (round(point.x, 6), round(point.y, 6), round(point.z, 6),
           tuple(sorted((name, round(weight, 5)) for name, weight in weights.items())))
    v = _vert_cache.get(key)
    if v is not None:
        return v
    v = bm.verts.new(to_blender(point))
    vert_weights[v] = weights
    _vert_cache[key] = v
    return v


_twins = {}      # (material, BMVert) -> its copy for a second garment on the same points
_twin_of = {}


def face(verts, material, outward, smooth=True):
    """One face, wound so its normal points along `outward` (game axes)."""
    try:
        f = bm.faces.new(verts)
    except ValueError:
        # Turn 817: the same points already carry a face of another material — the moustache is built once for the
        # moustache beard, once for the goatee and once for the full beard, all on the same points, in their own
        # materials. Now that vert() welds the points into one vertex, give this face copies of them.
        # One copy per material, shared by its faces: a copy per face left the sleeves of the garments that share a shape
        # flat shaded, square by square.
        for v in verts:
            if (material, v) not in _twins:
                nv = _twins[(material, v)] = bm.verts.new(v.co)
                vert_weights[nv] = vert_weights[v]
                _twin_of[nv] = v
        copies = [_twins[(material, v)] for v in verts]
        try:
            f = bm.faces.new(copies)
        except ValueError:          # the same piece twice in one material
            return next(iter(set(copies[0].link_faces).intersection(*(c.link_faces for c in copies[1:]))))
    f.material_index = material
    f.smooth = smooth
    f.normal_update()
    if f.normal.dot(to_blender(outward)) < 0.0:
        f.normal_flip()
    return f


def fold_shade(depth):
    """A furrow `depth` metres deep lies in its own shadow: too narrow for bake_shade's rays, so it is laid on here."""
    return 1.0 - 0.38 * min(1.0, depth / 0.0020)


tube_uv = {}     # BMFace -> {BMVert: (u, v)}: the cloth of a tube runs along it, round the shoulder's bend too


def loft(profiles, material, bone, sides=12, cap=True, width=1.0, depth=1.0, fold=None, turns=0):
    """A smooth tube through (point, radius) profiles, with flat fan caps: the shape of the torso and limbs.

    `width` and `depth` scale the cross-section along the body's own left-right (x) and front-back (z) axes, so a
    torso can be a chest's shape instead of a barrel. The limbs keep the round section. A profile may carry its own
    `width` and `depth` (a four-element tuple), which is how the body lofts below quote the silhouette directly:
    a ring of half width 0.050 and half depth 0.041 at a given height, whatever the ring is called. `cap` is a
    bool or a (start, end) pair: an end that meets another loft (elbow, knee, waist, neck) leaves its fan cap out
    so there is no hidden disc inside the joint to cross the neighbouring rings when the limb bends."""
    count = len(profiles)
    if count < 2:
        return []
    frames = []
    for i, profile in enumerate(profiles):
        point = profile[0]
        nxt = Vector(profiles[min(i + 1, count - 1)][0])
        prv = Vector(profiles[max(i - 1, 0)][0])
        d = nxt - prv
        d = d / d.length if d.length else Vector((0.0, 1.0, 0.0))
        up = Vector((0.0, 1.0, 0.0)) if abs(d.y) < 0.9 else Vector((1.0, 0.0, 0.0))
        u = d.cross(up)
        u = u / u.length if u.length else Vector((1.0, 0.0, 0.0))
        # Turn 747: carry the ring's frame over from the previous station. The up vector switches at |d.y| = 0.9,
        # and u = d x up then flips sign: the shoulder's quarter turn starts going outboard and ends going straight
        # down, so the switch falls between the last two stations of the arc and turns those quads half a turn
        # (a bow-tie band across the tube) — the sleeve's twisted quad and the arm's own crossed there and the bare
        # arm showed through the jacket at the shoulder. An even-sided ring is the same polygon either way, so
        # keeping u in the previous frame's hemisphere only re-indexes the vertices and untwists the band.
        if frames and u.dot(frames[-1][0]) < 0.0:
            u = -u
        frames.append((u, d.cross(u), d))
    rings = []
    for i, profile in enumerate(profiles):
        point, radius = profile[0], profile[1]
        ring_width = profile[2] if len(profile) > 2 else width
        ring_depth = profile[3] if len(profile) > 3 else depth
        # A profile may name its own bone (a fifth element): a layer that spans several spine bones — the vest over
        # the shirt — has to bend with the shirt at each height, or the shirt turns out through it.
        ring_bone = profile[4] if len(profile) > 4 else bone
        u, v, _d = frames[i]
        pts, vs = [], []
        for s in range(sides):
            ang = 2.0 * math.pi * s / sides
            off = (u * math.cos(ang) + v * math.sin(ang)) * radius
            off = Vector((off.x * ring_width, off.y, off.z * ring_depth))
            deep = 0.0
            if fold is not None:
                # a fold only ever sinks the cloth, so what is laid on the garment stays on top of it
                deep = fold(point[1], math.atan2(off.x, -off.z))
                off *= 1.0 - min(0.4, deep / max(off.length, 1e-6))
            gp = Vector(point) + off
            pts.append(gp)
            vs.append(vert(gp, ring_bone))
            if fold is not None:
                shade_of[vs[-1]] = fold_shade(deep)
        rings.append((pts, vs))
    built = []
    along = [0.0]
    for a, b in zip(profiles, profiles[1:]):
        along.append(along[-1] - (Vector(b[0]) - Vector(a[0])).length * UV_DENSITY)
    for i in range(count - 1):
        mid = (Vector(profiles[i][0]) + Vector(profiles[i + 1][0])) * 0.5
        for s in range(sides):
            j = (s + 1) % sides
            quad = [rings[i][1][s], rings[i][1][j], rings[i + 1][1][j], rings[i + 1][1][s]]
            pts = [rings[i][0][s], rings[i][0][j], rings[i + 1][0][j], rings[i + 1][0][s]]
            centre = (pts[0] + pts[1] + pts[2] + pts[3]) * 0.25
            built.append(face(quad, material, centre - mid))
            if turns:
                u0, u1 = turns * s / sides, turns * (s + 1) / sides
                tube_uv[built[-1]] = dict(zip((q if q in built[-1].verts else _twins.get((material, q), q) for q in quad), ((u0, along[i]), (u1, along[i]), (u1, along[i + 1]), (u0, along[i + 1]))))
    if cap:
        cap_ends = cap if isinstance(cap, (tuple, list)) else (cap, cap)
        for end, sign, wanted in ((0, -1.0, cap_ends[0]), (count - 1, 1.0, cap_ends[1])):
            if not wanted:
                continue
            point = profiles[end][0]
            outward = frames[end][2] * sign
            centre = vert(Vector(point), profiles[end][4] if len(profiles[end]) > 4 else bone)
            vs = rings[end][1]
            for s in range(sides):
                j = (s + 1) % sides
                built.append(face([centre, vs[s], vs[j]], material, outward))
    return built


def creases(marks, limit=0.0024):
    """The folds of a garment as a function (y, angle) -> depth in metres, the angle 0 at the front and pi/2 at +x.
    A mark is (height, half height, depth, angle, tilt[, reach]): a furrow round the limb, deepest at `angle`, climbing
    `tilt` metres to either side of it and fading out by `reach` (1 is half way round, 3 a short pucker). Where furrows meet
    they level off at `limit`: the sum of four of them went through the slack of a jacket and showed the shirt."""
    def depth(y, a):
        d = 0.0
        for mark in marks:
            yc, half, deep, at, tilt = mark[:5]
            reach = mark[5] if len(mark) > 5 else 1.0
            side = 0.5 + 0.5 * math.cos(a - at)
            t = (y - yc - tilt * (1.0 - side) * 2.0) / half
            if abs(t) < 3.0:
                d += deep * math.exp(-t * t) * side ** reach
        return limit * (1.0 - math.exp(-d / limit))
    return depth


def cloth_tube(stations, material, bone, sides=14, step=0.0050, depth=1.0, cap=True, fold=None):
    """loft() with the stations joined by a smooth curve and a ring every `step`, so a sleeve or a trouser leg has the
    rings to bend with at the joint and to carry its folds. Stations are loft profiles."""
    full = []
    for st in stations:
        full.append((Vector(st[0]), st[1], st[2] if len(st) > 2 else 1.0, st[3] if len(st) > 3 else depth,
                     st[4] if len(st) > 4 else bone))

    def weights(b, y):
        b = b(y) if callable(b) else b
        return {b: 1.0} if isinstance(b, str) else b

    def curve(a, b, c, d, t):
        return b + (c - a) * (0.5 * t) + (a * 2.0 - b * 5.0 + c * 4.0 - d) * (0.5 * t * t) + \
            (b * 3.0 - a - c * 3.0 + d) * (0.5 * t * t * t)

    out = []
    for i in range(len(full) - 1):
        p0, p1, p2, p3 = full[max(0, i - 1)], full[i], full[i + 1], full[min(len(full) - 1, i + 2)]
        n = max(1, int(round((p2[0] - p1[0]).length / step)))
        for k in range(n):
            t = k / n
            at = p1[0].lerp(p2[0], t)
            w = {}
            for b, share in ((p1[4], 1.0 - t), (p2[4], t)):
                for name, val in weights(b, at.y).items():
                    w[name] = w.get(name, 0.0) + val * share
            w = dict(sorted(w.items(), key=lambda kv: -kv[1])[:4])
            lo, hi = min(p1[1], p2[1]), max(p1[1], p2[1])
            r = max(lo * 0.985, min(hi * 1.015, curve(p0[1], p1[1], p2[1], p3[1], t)))
            out.append((at, r, p1[2] + (p2[2] - p1[2]) * t, p1[3] + (p2[3] - p1[3]) * t, w))
    out.append(full[-1])
    return loft(out, material, bone, sides=sides, cap=cap, fold=fold, turns=2)


def hood(rings, material, bone, t0=0.9, t1=None, sides=20, crown=True):
    """A shell over part of the head: rings of (y, radius) — or (y, half width, half depth[, z centre]) for a section
    that is not round, the skull being wider front to back than side to side — swept from angle t0 to t1 and open on
    the side that is not swept. Angle 0 is the front of the model and pi the back of the head (the same convention
    loft() uses for its rings), so the default arc leaves the face open and covers the sides, the back and the
    crown.

    `t0` may be one angle or one per ring: the hairline leaves the face open at the temples and comes round over
    the brow, so the rings above the eyes sweep from a narrower angle than the ones at the nape — a single wide arc
    left the front of the crown bare and a short cut read as a receding hairline (bald from the front)."""
    count = len(rings)
    starts = list(t0) if isinstance(t0, (list, tuple)) else [t0] * count
    ring_vs = []
    ring_pts = []
    for i, ring in enumerate(rings):
        y, rx = ring[0], ring[1]
        rz = ring[2] if len(ring) > 2 else rx
        zc = ring[3] if len(ring) > 3 else 0.0
        # With no t1 the arc closes symmetrically about the back of the head, 2*pi - t0: a hairline given per ring
        # is a hairline on both sides, and a fixed end angle left the hair open on one side of the parting.
        end = 2.0 * math.pi - starts[i] if t1 is None else t1
        angles = [starts[i] + (end - starts[i]) * s / sides for s in range(sides + 1)]
        pts = [Vector((-math.sin(a) * rx, y, zc - math.cos(a) * rz)) for a in angles]
        ring_pts.append(pts)
        ring_vs.append([vert(gp, bone) for gp in pts])
    for i in range(count - 1):
        for s in range(sides):
            quad = [ring_vs[i][s], ring_vs[i][s + 1], ring_vs[i + 1][s + 1], ring_vs[i + 1][s]]
            pts = [ring_pts[i][s], ring_pts[i][s + 1], ring_pts[i + 1][s + 1], ring_pts[i + 1][s]]
            centre = (pts[0] + pts[1] + pts[2] + pts[3]) * 0.25
            face(quad, material, Vector((centre.x, 0.0, centre.z)))
    # The crown: a fan over the arc's last ring, or the top of the head would be a hole when looked down on. A
    # fringe arc that lies across the front of the head has no crown to cover and asks for none.
    if not crown:
        return
    top_y = rings[-1][0]
    centre = vert(Vector((0.0, top_y, 0.0)), bone)
    for s in range(sides):
        face([centre, ring_vs[-1][s], ring_vs[-1][s + 1]], material, Vector((0.0, 1.0, 0.0)))


def box(centre, size, material, bone, tilt=0.0, sides=12, power=4.0):
    """A slab: a superelliptic cross-section (a rounded rectangle, `power` 4 is a chamfered plan) swept vertically
    with its top and bottom edges chamfered, or turned `tilt` radians about the vertical through its centre (a
    shirt collar point lying against the chest is not square to it). The vest pouches, cargo pockets, holster,
    buckle, belt loops and zip pull all go through here; a raw 8-vertex box (24 loose vertices, no chamfer,
    flat shaded) read as a brick lying on a lofted body."""
    cx, cy, cz = centre
    hx, hy, hz = size[0] / 2.0, size[1] / 2.0, size[2] / 2.0
    bevel = min(0.35 * min(hx, hz), 0.35 * hy)
    cos_t, sin_t = (math.cos(tilt), math.sin(tilt)) if tilt else (1.0, 0.0)

    def ring(y, ix, iz):
        pts = []
        for s_ in range(sides):
            a = 2.0 * math.pi * s_ / sides
            ca, sa = math.cos(a), math.sin(a)
            px = math.copysign(abs(sa) ** (2.0 / power), sa) * ix
            pz = math.copysign(abs(ca) ** (2.0 / power), ca) * iz
            pts.append(Vector((cx + px * cos_t - pz * sin_t, y, cz + px * sin_t + pz * cos_t)))
        return pts

    rings = []
    for y, ix, iz in ((cy - hy, hx - bevel, hz - bevel), (cy - hy + bevel, hx, hz),
                      (cy + hy - bevel, hx, hz), (cy + hy, hx - bevel, hz - bevel)):
        pts = ring(y, max(ix, 0.2 * hx), max(iz, 0.2 * hz))
        rings.append((pts, [vert(p, bone) for p in pts]))
    for i in range(len(rings) - 1):
        for s_ in range(sides):
            j = (s_ + 1) % sides
            quad = [rings[i][1][s_], rings[i][1][j], rings[i + 1][1][j], rings[i + 1][1][s_]]
            pts = [rings[i][0][s_], rings[i][0][j], rings[i + 1][0][j], rings[i + 1][0][s_]]
            centre4 = (pts[0] + pts[1] + pts[2] + pts[3]) * 0.25
            face(quad, material, centre4 - Vector((cx, centre4.y, cz)))
    for end, sign, cap_y in ((0, -1.0, cy - hy), (len(rings) - 1, 1.0, cy + hy)):
        centre_v = vert(ring(cap_y, 0.0, 0.0)[0], bone)
        vs = rings[end][1]
        for s_ in range(sides):
            j = (s_ + 1) % sides
            face([centre_v, vs[s_], vs[j]], material, Vector((0.0, sign, 0.0)))


def sphere(centre, radius, material, bone, rings=6, sides=10, scale=(1.0, 1.0, 1.0)):
    cx, cy, cz = centre

    def point(phi, theta):
        return Vector((cx + math.sin(phi) * math.cos(theta) * radius * scale[0],
                       cy + math.cos(phi) * radius * scale[1],
                       cz + math.sin(phi) * math.sin(theta) * radius * scale[2]))

    top = vert(point(0.0, 0.0), bone)
    bottom = vert(point(math.pi, 0.0), bone)
    centre_vec = Vector(centre)
    ring_vs: list = []
    ring_pts: list = []
    for r in range(1, rings):
        phi = math.pi * r / rings
        pts = [point(phi, 2.0 * math.pi * s / sides) for s in range(sides)]
        ring_pts.append(pts)
        ring_vs.append([vert(gp, bone) for gp in pts])
    for s in range(sides):
        j = (s + 1) % sides
        face([top, ring_vs[0][s], ring_vs[0][j]], material, ring_pts[0][s] + ring_pts[0][j] - centre_vec * 2)
        face([bottom, ring_vs[-1][j], ring_vs[-1][s]], material,
             ring_pts[-1][s] + ring_pts[-1][j] - centre_vec * 2)
    for r in range(len(ring_vs) - 1):
        for s in range(sides):
            j = (s + 1) % sides
            quad = [ring_vs[r][s], ring_vs[r][j], ring_vs[r + 1][j], ring_vs[r + 1][s]]
            pts = [ring_pts[r][s], ring_pts[r][j], ring_pts[r + 1][j], ring_pts[r + 1][s]]
            face(quad, material, (pts[0] + pts[1] + pts[2] + pts[3]) * 0.25 - centre_vec)


# ---- the body, part for part as tools/peds.py builds it ----
pelvis = p("Pelvis")
spine = p("Spine")
torso = p("Chest")
neck = p("Neck")
head = p("Head")

# The body lofts quote their silhouette directly: (half width left-right, height, half depth front-back). The arms
# hang at x = 0.062 (the rig's own shoulder joints) with a radius of 0.014, so a chest wider than about 0.050 puts
# the upper arms inside the torso and the body reads as one slab with the hands stuck on its sides. The waistband is
# the narrowest ring of the whole body and the hips under it are only as wide as the thighs need: the belt used to
# be the widest thing on a pedestrian.
def body(rings, material, bone, sides=14, cap=True):
    """A loft of (half_x, y, half_z[, bone]) rings about the body's centre line; a ring without a bone follows the
    loft's own."""
    profiles = []
    for ring in rings:
        half_x, y, half_z = ring[0], ring[1], ring[2]
        profiles.append((Vector((0.0, y, 0.0)), 1.0, half_x * girth, half_z * girth,
                         ring[3] if len(ring) > 3 else bone))
    loft(profiles, material, bone, sides=sides, cap=cap)


waist = spine[1] + 0.020
# The shirt's own silhouette, before the build's girth: (height, half width, half depth) from the hem to the
# shoulder line. Slimmed down from the chest that made every pedestrian a slab — the chest still is the widest ring
# of the body (a shoulder's breadth) but it stands only a little wider than the hips now, and the vest, the placket
# and the belt all quote this table instead of keeping their own numbers that drifted off the body.
# The shirt is tucked into the trousers: its hem starts just above the pelvis inside the waistband (hidden), and the
# first visible ring is at the trousers' top edge. The old hem hung 27 mm below that edge and the trousers were
# wider than the shirt all the way up, so the two tubes crossed in a sawtooth ring round the hips.
SHIRT_PROFILE = [
    (pelvis[1] + 0.012, 0.0374, 0.0310),  # hem, inside the trousers' waistband
    (pelvis[1] + 0.022, 0.0392, 0.0325),  # at the waistband's top edge: the first ring that shows
    (waist, 0.0402, 0.0324),
    (waist + 0.014, 0.0444, 0.0348),
    (torso[1] + 0.026, 0.0472, 0.0366),
    (torso[1] + 0.042, 0.0508, 0.0384),
    (torso[1] + 0.056, 0.0526, 0.0376),
    (torso[1] + 0.064, 0.0512, 0.0342),
    (torso[1] + 0.070, 0.0460, 0.0302),   # the shoulders slope from the neck to the arm (the trapezius)
    (torso[1] + 0.0745, 0.0374, 0.0270),
    (torso[1] + 0.0780, 0.0290, 0.0244),
]


# The trousers: the hips' ellipse that the waistband and the belt quote, from the hip line up. Below the hip line the
# trouser shell is not an ellipse at all — it is the two thighs' own sections grown by a millimetre and a half (see
# trouser_shell below): the legs of the trousers. The waistband stands 2.4 mm proud of the shirt at its top edge and
# rolls back in under it, so the edge is a clean ring and the opening is hidden by the shirt.
PANTS_PROFILE = [
    (pelvis[1] - 0.018, 0.0450, 0.0372),  # the hips, the widest ellipse
    (pelvis[1] - 0.010, 0.0452, 0.0374),
    (pelvis[1] + 0.008, 0.0442, 0.0364),
    (pelvis[1] + 0.020, 0.0430, 0.0354),  # the waistband, under the belt
    (pelvis[1] + 0.022, 0.0416, 0.0340),  # its top edge (the shirt there is 0.0392 / 0.0325: 2.4 mm inside)
    (pelvis[1] + 0.024, 0.0372, 0.0306),  # rolled back in, hidden under the shirt
]


# The ellipse's own bottom end: the crotch web between the legs, 22 mm half width and 20 mm half depth at
# pelvis - 0.045. Below the hip line PANTS_PROFILE no longer applies as written — the ellipse there narrows down
# to this (the hips are carried by the leg sections, see trouser_shell).
CROTCH_Y = pelvis[1] - 0.045
CROTCH_HALF = (0.0220, 0.0205)


def hip_ellipse(y):
    """The trousers' own ellipse (half width, half depth) at height y: PANTS_PROFILE (hips to the waistband) and
    below the hip line the narrowing to the crotch web."""
    if y >= PANTS_PROFILE[0][0]:
        for (y0, x0, z0), (y1, x1, z1) in zip(PANTS_PROFILE, PANTS_PROFILE[1:]):
            if y <= y1:
                t = (y - y0) / (y1 - y0)
                return x0 + (x1 - x0) * t, z0 + (z1 - z0) * t
        return PANTS_PROFILE[-1][1], PANTS_PROFILE[-1][2]
    t = (y - CROTCH_Y) / (PANTS_PROFILE[0][0] - CROTCH_Y)
    t = 0.0 if t < 0.0 else (1.0 if t > 1.0 else t)
    return (CROTCH_HALF[0] + (PANTS_PROFILE[0][1] - CROTCH_HALF[0]) * t,
            CROTCH_HALF[1] + (PANTS_PROFILE[0][2] - CROTCH_HALF[1]) * t)


pants_section = hip_ellipse


THIGH_CX = p("Thigh.L")[0]
THIGH_HIP_Y = p("Thigh.L")[1]
THIGH_KNEE_Y = p("Calf.L")[1]
THIGH_TOP_Y = THIGH_HIP_Y + 0.012        # the thigh loft's top ring: above it the legs are inside the hips
WAISTBAND_Y = pelvis[1] + 0.022          # the trousers' top edge: the torso's weights from here up
TROUSER_MARGIN = 0.0018 * girth


# The trouser leg (height, radius before the girth): straight and wide, the cut of the artwork's work trousers, down
# to a hem that breaks over the shoe; and the leg itself inside it — thigh, knee, calf muscle, ankle.
_ankle_y = p("Foot.L")[1]
TROUSER_LEG = ((_ankle_y + 0.0030, 0.0206), (_ankle_y + 0.0120, 0.0204), (_ankle_y + 0.0300, 0.0200),
               (THIGH_KNEE_Y - 0.0200, 0.0204), (THIGH_KNEE_Y, 0.0208), (THIGH_KNEE_Y + 0.0200, 0.0218),
               (THIGH_HIP_Y - 0.0350, 0.0233), (THIGH_HIP_Y - 0.0100, 0.0242), (THIGH_TOP_Y, 0.0248))
BARE_LEG = ((_ankle_y - 0.0020, 0.0106, 0.0010), (_ankle_y + 0.0100, 0.0108, 0.0008),
            (_ankle_y + 0.0280, 0.0134, 0.0016), (THIGH_KNEE_Y - 0.0260, 0.0166, 0.0030),
            (THIGH_KNEE_Y - 0.0120, 0.0160, 0.0016), (THIGH_KNEE_Y, 0.0156, -0.0008),
            (THIGH_KNEE_Y + 0.0120, 0.0172, -0.0008), (THIGH_KNEE_Y + 0.0400, 0.0204, 0.0),
            (THIGH_HIP_Y - 0.0200, 0.0226, 0.0), (THIGH_TOP_Y, 0.0236, 0.0))
SHORTS_HEM_Y = THIGH_KNEE_Y + 0.0100


def thigh_radius(y):
    """The trouser leg's own radius at height y (before the girth)."""
    if y <= TROUSER_LEG[0][0]:
        return TROUSER_LEG[0][1]
    for (y0, r0), (y1, r1) in zip(TROUSER_LEG, TROUSER_LEG[1:]):
        if y <= y1:
            return r0 + (r1 - r0) * (y - y0) / (y1 - y0)
    return TROUSER_LEG[-1][1]


def thigh_shrink(y):
    """How far the trouser leg's section has shrunk into the hip ellipse above the thigh's top ring: 0 below it, 1
    (gone) 20 mm up, so the trousers run from the legs to the hips without a step."""
    if y <= THIGH_TOP_Y:
        return 0.0
    u = min(1.0, (y - THIGH_TOP_Y) / 0.020)
    return u * u * (3.0 - 2.0 * u)


def trouser_section(a, y, grow=1.0):
    """One point of the trouser shell at angle a and height y: the ellipse of the hips unioned with the two thigh
    sections (see trouser_shell) grown by `grow` margins. Also used by the mannequin layer for its hips."""
    sx, sz = math.sin(a), -math.cos(a)
    hx0, hz0 = hip_ellipse(y)
    hx, hz = hx0 * girth, hz0 * girth
    t = 1.0 / math.sqrt((sx / hx) ** 2 + (sz / hz) ** 2)
    if y <= THIGH_TOP_Y + 0.020:
        r = max(0.0, thigh_radius(min(y, THIGH_TOP_Y)) * (1.0 - thigh_shrink(y)))
        rx, rz = r * girth + TROUSER_MARGIN * grow, r * 0.94 * girth + TROUSER_MARGIN * grow
        if rx > 1e-5:
            for sign in (1.0, -1.0):
                A = (sx / rx) ** 2 + (sz / rz) ** 2
                B = -2.0 * sx * sign * THIGH_CX / (rx * rx)
                C = (THIGH_CX / rx) ** 2 - 1.0
                disc = B * B - 4.0 * A * C
                if disc >= 0.0:
                    t = max(t, (-B + math.sqrt(disc)) / (2.0 * A))
    return Vector((sx * t, y, sz * t))


def leg_panel(material, side, phi0, phi1, ya, yb, thick, cols=8, rows=5, taper0=0.30, taper1=0.30, edge=0.0007):
    """A curved panel on the thigh's own section (the leg loft's ellipse, `thigh_radius`): phi 0 is the front of
    the leg and pi/2 its outer side. The outer face bows `thick` out of the leg in the middle of the panel and the
    rim turns 2.5 mm into the trousers, so the panel's boundary is buried in the leg and only its face shows.
    `taper0` / `taper1` are the shares of the height over which the thickness falls off at the bottom and the top
    (0 keeps the full thickness to the edge, for a flap's straight lower hem). Turn 985: the cargo pockets and the
    holster were flat boxes standing on the thigh's widest point; on a leg this round a box touches it along a
    single line, so both read as slabs floating beside the leg with a gap under the edge that opened as it swung."""
    cx = p("Thigh" + side)[0]
    sign = 1.0 if side == ".L" else -1.0
    weights = leg_weights(side)

    def on_leg(phi, y, lift):
        rx = thigh_radius(y) * girth
        rz = rx * 0.94
        nx, nz = sign * math.sin(phi) / rx, -math.cos(phi) / rz
        nl = math.hypot(nx, nz)
        return Vector((cx + sign * math.sin(phi) * rx + nx / nl * lift, y,
                       -math.cos(phi) * rz + nz / nl * lift))

    def grid(lift_of):
        return [[on_leg(phi0 + (phi1 - phi0) * i / cols, ya + (yb - ya) * j / rows, lift_of(i / cols, j / rows))
                 for i in range(cols + 1)] for j in range(rows + 1)]

    def lift(iu, iv):
        fv = 1.0
        if taper0 > 0.0:
            fv = min(fv, iv / taper0)
        if taper1 > 0.0:
            fv = min(fv, (1.0 - iv) / taper1)
        return edge + thick * math.sqrt(4.0 * iu * (1.0 - iu)) * math.sqrt(max(0.0, fv))

    outer = grid(lift)
    inner = grid(lambda iu, iv: -0.0025)
    vs = [[vert(pt, weights) for pt in row] for row in outer]
    ivs = [[vert(pt, weights) for pt in row] for row in inner]
    built = []
    for j in range(rows):
        for i in range(cols):
            quad = [vs[j][i], vs[j][i + 1], vs[j + 1][i + 1], vs[j + 1][i]]
            pts = [outer[j][i], outer[j][i + 1], outer[j + 1][i + 1], outer[j + 1][i]]
            centre = (pts[0] + pts[1] + pts[2] + pts[3]) * 0.25
            built.append(face(quad, material, centre - Vector((cx, centre.y, 0.0))))
    for i in range(cols):                      # the bottom and the top rim
        for j, ny in ((0, -1.0), (rows, 1.0)):
            quad = [vs[j][i], vs[j][i + 1], ivs[j][i + 1], ivs[j][i]]
            built.append(face(quad, material, Vector((0.0, ny, 0.0))))
    for j in range(rows):                      # the two side rims, facing out of the panel's arc
        for i, nz in ((0, -1.0), (cols, 1.0)):
            quad = [vs[j][i], vs[j + 1][i], ivs[j + 1][i], ivs[j][i]]
            built.append(face(quad, material, Vector((0.0, 0.0, nz))))
    return built


def trouser_bone(point):
    """The trouser shell's skin weights at a point: the legs blend into the torso over the 20 mm below the
    waistband's top edge (the mannequin's hips take the same weights)."""
    y = point.y
    t = (y - THIGH_TOP_Y) / (WAISTBAND_Y - THIGH_TOP_Y)
    t = 0.0 if t < 0.0 else (1.0 if t > 1.0 else t)
    t = t * t * (3.0 - 2.0 * t)
    out = {}
    if t > 0.0:
        for name, weight in torso_weights(y).items():
            out[name] = out.get(name, 0.0) + weight * t
    if t < 1.0:
        if abs(point.x) < 1e-4:
            halves = ((leg_weights(".L")(y), 0.5), (leg_weights(".R")(y), 0.5))
        else:
            halves = ((leg_weights(".L" if point.x > 0.0 else ".R")(y), 1.0),)
        for weights, share in halves:
            for name, weight in weights.items():
                out[name] = out.get(name, 0.0) + weight * share * (1.0 - t)
    # glTF's JOINTS_0 carries four bones per vertex. On the symmetry seam of the crotch the torso blend, both
    # legs' chains could add up to six; keep the four largest and renormalise, or the exporter drops the
    # smallest and pinches one side of the crotch when the legs swing.
    if len(out) > 4:
        top = sorted(out.items(), key=lambda kv: -kv[1])[:4]
        total = sum(w for _name, w in top)
        out = {name: weight / total for name, weight in top}
    return out


def trouser_weights_y(y):
    """trouser_bone for a detail that crosses the middle of the hips: by height alone."""
    return trouser_bone(Vector((0.0, y, 0.0)))


def trouser_shell(material, sides=24):
    """The trousers from the crotch to the waistband. Every ring below the hip line is the union of the hip ellipse
    and the two thighs' own sections (hip +/- THIGH_CX, the thigh radius and the same 0.94 depth the leg lofts use)
    grown by a millimetre and a half, sampled at `sides` angles — so the shell wraps the legs as their own outline.
    The old pelvis loft was one ellipse from pelvis - 0.045 to + 0.022: narrower than the thigh tubes at the sides
    and wider than them at the crotch, so the two surfaces crossed at a grazing angle and showed a ring of spikes
    round the hips and another under them. Above the thigh's top ring the leg sections shrink into the hip ellipse
    over 20 mm (`thigh_shrink`), so the side of the hip is one smooth surface and not a step.

    The weights blend from the legs to the torso over the 20 mm below the waistband's top edge: the low rows carry
    the same leg_weights(y) the thigh loft carries at that height, so a trouser leg and the thigh inside it move as
    one, and the waistband (where the belt sits) is the torso's own. Returns the faces it built (the mannequin
    layer drops the waistband rows of its copy). The lowest rows sink into the legs, so the shell runs out in them
    instead of ending in a ledge over the thighs."""
    rows = [(CROTCH_Y, -0.7), (pelvis[1] - 0.040, -0.3), (pelvis[1] - 0.034, 0.1), (pelvis[1] - 0.026, 0.55),
            (pelvis[1] - 0.016, 0.9), (pelvis[1] - 0.006, 1.0), (pelvis[1] + 0.004, 1.0),
            (pelvis[1] + 0.012, 1.0), (pelvis[1] + 0.017, 1.0), (pelvis[1] + 0.020, 1.0),
            (pelvis[1] + 0.022, 1.0), (pelvis[1] + 0.024, 1.0)]
    ring_pts, ring_vs = [], []
    for y, grow in rows:
        pts = [trouser_section(2.0 * math.pi * i / sides, y, grow) for i in range(sides)]
        ring_pts.append(pts)
        ring_vs.append([vert(gp, trouser_bone(gp)) for gp in pts])
    built = []
    for i in range(len(rows) - 1):
        for k in range(sides):
            j = (k + 1) % sides
            quad = [ring_vs[i][k], ring_vs[i][j], ring_vs[i + 1][j], ring_vs[i + 1][k]]
            pts = [ring_pts[i][k], ring_pts[i][j], ring_pts[i + 1][j], ring_pts[i + 1][k]]
            centre = (pts[0] + pts[1] + pts[2] + pts[3]) * 0.25
            built.append(face(quad, material, centre - Vector((0.0, centre.y, 0.0))))
    # The bottom: the crotch web between the legs, closed with a fan.
    bottom = ring_vs[0]
    centre = vert(Vector((0.0, rows[0][0], 0.0)), trouser_bone(Vector((0.0, rows[0][0], 0.0))))
    for k in range(sides):
        j = (k + 1) % sides
        built.append(face([centre, bottom[k], bottom[j]], material, Vector((0.0, -1.0, 0.0))))
    return built


def torso_section(y):
    """The shirt's (half width, half depth) at height y, interpolated from SHIRT_PROFILE."""
    if y <= SHIRT_PROFILE[0][0]:
        return SHIRT_PROFILE[0][1], SHIRT_PROFILE[0][2]
    for (y0, x0, z0), (y1, x1, z1) in zip(SHIRT_PROFILE, SHIRT_PROFILE[1:]):
        if y <= y1:
            t = (y - y0) / (y1 - y0)
            return x0 + (x1 - x0) * t, z0 + (z1 - z0) * t
    return SHIRT_PROFILE[-1][1], SHIRT_PROFILE[-1][2]


_shirt_rows = []
for _a, _b in zip(SHIRT_PROFILE, SHIRT_PROFILE[1:]):         # a ring every 4 mm, as the mannequin bends
    _n = max(1, int(round((_b[0] - _a[0]) / 0.0040)))
    _shirt_rows += [tuple(u + (v - u) * k / _n for u, v in zip(_a, _b)) for k in range(_n)]
# (these two lofts are the mannequin's body only: the clothes are cut in the tailor's shop below)
body([(x, y, z) for y, x, z in _shirt_rows + [SHIRT_PROFILE[-1]]], SHIRT, torso_weights, sides=24, cap=(False, True))     # 24: the mannequin's waist joins the trouser shell's 24
TROUSER_FACES = set(trouser_shell(PANTS))
BODY_FACES = {f for f in bm.faces if f.material_index in (SHIRT, PANTS)}
# The neck is thinner than the jaw it carries: at the old 0.021 radius it was wider than the chin, so the bottom of
# the head stood inside the neck and the face read as a ball with no jaw at all. Its girth follows the body's only
# partly — a heavy build has a thick neck, not a jaw swallowed by it — and the two lofts blend along the chain
# (Chest → Neck → Neck2) so the throat bends with the chest and the head's own tilt.
# (Turn 1066: 0.0158 / 0.0150 at the top were the jaw's own width once HEAD_SCALE drew the head in, so from the front
# the jaw had no outline: the neck under it is now nine tenths of the lower jaw.)
neck_girth = 1.0 + 0.35 * (girth - 1.0)
_neck = ((torso[1] + 0.050, 0.0265), (torso[1] + 0.060, 0.0222), (torso[1] + 0.074, 0.0178), (neck[1] + 0.000, 0.0148), (neck[1] + 0.011, 0.0138))
_neck_rings = []
for (_y0, _r0), (_y1, _r1) in zip(_neck, _neck[1:]):        # a ring every 2 mm, for the shade under the chin to fall across
    _n = max(1, int(round((_y1 - _y0) / 0.0022)))
    _neck_rings += [(Vector((0.0, _y0 + (_y1 - _y0) * _k / _n, 0.0)), (_r0 + (_r1 - _r0) * _k / _n) * neck_girth)
                    for _k in range(_n)]
_neck_rings += [(Vector((0.0, _neck[-1][0], 0.0)), _neck[-1][1] * neck_girth)]
_neck_plain = ([float(q.y) for q, _r in _neck_rings], [float(r) for _q, r in _neck_rings])


def neck_radius(a, y):
    """The neck's surface: how far it stands off its axis at the angle `a` (0 the front, pi the nape) and height `y`.
    On the plain tube of _neck lie the two cords that run from behind the ears to the pit of the throat, the hollows
    beside them, the larynx and the windpipe under it, the two columns of the nape and the slope of the trapezius.
    Everything that lies on the neck (masks, ink, the undressed body) reads it. Takes numbers or numpy arrays."""
    y = np.asarray(y, float)
    a = np.abs(np.mod(np.asarray(a, float) + math.pi, 2.0 * math.pi) - math.pi)

    def hill(v, c, w):
        return np.exp(-((v - c) / w) ** 2)

    r = np.interp(y, *_neck_plain)
    low, high = torso[1] + 0.066, neck[1] + 0.004
    t = np.clip((y - low) / (high - low), 0.0, 1.0)
    cord = 0.20 + 1.72 * t ** 0.80                           # where the cord is at this height
    r = r - 0.0016 * np.cos(a) * (1.0 - t)                      # it leans forward off the shoulders
    r = r + 0.00215 * hill(a, cord, 0.21) * (0.45 + 0.55 * np.sin(math.pi * np.clip(0.15 + 0.75 * t, 0.0, 1.0)))
    r = r - 0.00150 * hill(a, cord - 0.46, 0.23) * t * (1.0 - 0.4 * t)              # beside the windpipe
    r = r - 0.00150 * hill(a, cord + 0.55, 0.30) * (1.0 - t) ** 0.7 * np.clip(t * 6.0, 0.0, 1.0)     # over the collarbone
    r = r + 0.00165 * hill(a, 0.0, 0.17) * hill(y, neck[1] - 0.0045, 0.0038)        # the larynx
    r = r + 0.00045 * hill(a, 0.0, 0.26) * hill(y, neck[1] - 0.0120, 0.0080)
    r = r - 0.00150 * hill(a, 0.0, 0.24) * hill(y, low + 0.0010, 0.0036)            # the pit of the throat
    r = r + 0.00100 * hill(a, 2.72, 0.24) - 0.00110 * hill(a, math.pi, 0.17) * t    # the nape
    return r + 0.0040 * hill(a, 2.00, 0.62) * np.clip(1.0 - t * 1.7, 0.0, 1.0) ** 2  # the trapezius


def neck_shell(material, low, lift, top=None, sides=60):
    """The neck's surface from the height `low` up, `lift` off it, as a tube of its own."""
    ys = [y for y in _neck_plain[0] if y >= low and (top is None or y <= top)]
    lines, made = [], []

    def hill(v, c, w):
        return math.exp(-((v - c) / w) ** 2)

    for y in ys:
        around = [2.0 * math.pi * k / sides for k in range(sides)]
        lines.append([Vector((math.sin(a) * r, y, -math.cos(a) * r))
                      for a, r in zip(around, (float(neck_radius(a, y)) + lift for a in around))])
        made.append([vert(q, neck_weights(y)) for q in lines[-1]])
        if lift == 0.0:                                      # the hollows lie in a shade finer than the baked one
            t = max(0.0, min(1.0, (y - torso[1] - 0.066) / (neck[1] + 0.004 - torso[1] - 0.066)))
            cord = 0.20 + 1.72 * t ** 0.80
            for a, v in zip(around, made[-1]):
                a = min(a, 2.0 * math.pi - a)
                shade_of[v] = 1.0 - 0.15 * hill(a, cord - 0.44, 0.24) * t - 0.13 * hill(a, cord + 0.46, 0.28) * (1.0 - 0.6 * t) \
                    - 0.12 * hill(a, 0.0, 0.20) * hill(y, torso[1] + 0.067, 0.0036)
    for i in range(len(ys) - 1):
        for k in range(sides):
            j = (k + 1) % sides
            centre = (lines[i][k] + lines[i + 1][j]) * 0.5
            face([made[i][k], made[i][j], made[i + 1][j], made[i + 1][k]], material, Vector((centre.x, 0.0, centre.z)))
    return made


neck_shell(SKIN, _neck_plain[0][0], 0.0)

# The head is a seventh of the body's height (0.0305 radius against the 0.422 rig): 0.0325 was a head and a half
# too big next to the shoulders and made the figure read as a child in a coat.
#
# The skin is lofted as a stack of skull sections, not as a ball: the chin stands forward of the neck, the
# cheekbones are the widest ring, the brow is a ridge over the eyes and the back of the head is round — and the
# sections are an ellipse, half as wide again front to back as side to side, because a head is not a football. On
# that shell sit the features that make it a face: an eyeball with an iris and a pupil under a lid, a brow of hair,
# a nose that reaches past the cheek, lips and ears. The old face was a sphere with two flat boxes stuck on it, one
# for the eye and one for the brow: a mask, and it read as one from every angle but dead ahead.
skull_r = 0.0305 * (1.0 + 0.03 * build)
s = skull_r
h0 = head[1]
# (height above the head joint in metres, half width, half depth, z centre) — the last three in skull radii.
# The same from the cheekbones up in every shape: the nine hair styles quote the widest skull with skull_at_widest()
# and the beards their own face's sections with skull_at(), and the hairline runs at the temples (-0.012), so
# anything above that must be common to all of them.
CRANIUM = [
    (-0.0120, 0.70, 0.815, -0.115),   # below the cheekbones, at the hairline
    (-0.0070, 0.76, 0.885, -0.055),   # cheekbones
    (-0.0020, 0.78, 0.925, -0.02),  # under the eyes
    (+0.0005, 0.788, 0.938, -0.008),   # the socket floor (Y 0.01 of sculpt_offset), the recess's own height
    (+0.0030, 0.80, 0.95, 0.00),    # eye line, the temples
    (+0.0055, 0.795, 0.9475, 0.005),    # the upper socket rim, under the brow (Y 0.15)
    (+0.0080, 0.79, 0.945, 0.01),   # brow
    (+0.0125, 0.78, 0.94, 0.02),    # forehead
    (+0.0215, 0.72, 0.87, 0.04),    # upper forehead
    (+0.0250, 0.634, 0.768, 0.047), # rounding to the crown
    (+0.0280, 0.56, 0.68, 0.05),    # crown
    (+0.0302, 0.433, 0.528, 0.05),
    (+0.0325, 0.30, 0.37, 0.05),    # top
    (+0.0337, 0.14, 0.18, 0.05),    # the dome closes instead of ending in a flat fan
]
# Eight faces: the rings below the hairline — the jaw and the chin — of three authored heads and of mixes between them;
# the cranium above is common. What else tells the faces apart is in FACE_TRAITS.
JAWS = [
    # an oval face: a soft jaw, a medium chin
    [(-0.0305, 0.25, 0.30, -0.485),  # under the chin
     (-0.0260, 0.44, 0.51, -0.395),  # chin
     (-0.0215, 0.55, 0.625, -0.295), # lower jaw
     (-0.0190, 0.596, 0.660, -0.236),    # the hollow under the cheekbone
     (-0.0170, 0.64, 0.70, -0.20),   # jaw, at the mouth
     (-0.0145, 0.68, 0.77, -0.16)],  # cheek, under the hairline
    # a square face: a wide flat jaw and chin (the hero's)
    [(-0.0295, 0.37, 0.34, -0.44),
     (-0.0250, 0.56, 0.55, -0.375),
     (-0.0212, 0.66, 0.64, -0.27),
     (-0.0190, 0.676, 0.672, -0.213),
     (-0.0170, 0.69, 0.71, -0.18),
     (-0.0145, 0.69, 0.76, -0.15)],
    # a long narrow face: a longer chin, a narrower jaw
    [(-0.0325, 0.21, 0.285, -0.53),
     (-0.0272, 0.38, 0.49, -0.46),
     (-0.0225, 0.50, 0.60, -0.325),
     (-0.0190, 0.545, 0.645, -0.248),
     (-0.0170, 0.58, 0.68, -0.22),
     (-0.0145, 0.63, 0.76, -0.18)],
    # the hero's (8, turn 1072): the man of GTA2's cover: a slab of a jaw as wide as the cheekbones, a broad square chin
    [(-0.0308, 0.360, 0.352, -0.462),
     (-0.0258, 0.545, 0.562, -0.392),
     (-0.0214, 0.640, 0.648, -0.278),
     (-0.0190, 0.664, 0.676, -0.218),
     (-0.0170, 0.680, 0.712, -0.184),
     (-0.0145, 0.692, 0.766, -0.152)],
    # the hero's with the jacket (9): the man of GTA III: a long, lean face, straight down to a flat, squared chin
    [(-0.0318, 0.305, 0.315, -0.478),
     (-0.0268, 0.458, 0.530, -0.408),
     (-0.0220, 0.560, 0.625, -0.292),
     (-0.0190, 0.604, 0.660, -0.224),
     (-0.0170, 0.636, 0.700, -0.190),
     (-0.0145, 0.672, 0.762, -0.156)],
]


def blend_jaw(a, b, t):
    """A jaw between two of the authored ones: a mix of two valid ring tables is a valid shell."""
    return [tuple(u + (v - u) * t for u, v in zip(ra, rb)) for ra, rb in zip(JAWS[a], JAWS[b])]


FACE_TABLES = [rings + CRANIUM for rings in JAWS[:3] + [blend_jaw(0, 1, 0.50), blend_jaw(1, 2, 0.50), blend_jaw(0, 2, 0.50),
                                                    blend_jaw(0, 1, 0.30), blend_jaw(2, 1, 0.35), JAWS[3], JAWS[4]]]
HEAD_RINGS = FACE_TABLES[0]


def section_curve(table):
    """The skull's half width, half depth and centre as smooth curves of the height, through a ring table (a monotone
    cubic, so the sections bend evenly between two rings instead of in facets)."""
    ys = [ring[0] for ring in table]
    gaps = [b - a for a, b in zip(ys, ys[1:])]
    curves = []
    for k in (1, 2, 3):
        vs = [ring[k] for ring in table]
        d = [(b - a) / g for a, b, g in zip(vs, vs[1:], gaps)]
        m = [d[0]] + [0.0] * (len(vs) - 2) + [d[-1]]
        for i in range(1, len(vs) - 1):
            if d[i - 1] * d[i] > 0.0:
                w1, w2 = 2.0 * gaps[i] + gaps[i - 1], gaps[i] + 2.0 * gaps[i - 1]
                m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i])
        curves.append((vs, m))

    def at(y):
        y = max(ys[0], min(ys[-1], y))
        i = min(len(gaps) - 1, max(0, bisect.bisect_right(ys, y) - 1))
        g, t = gaps[i], (y - ys[i]) / gaps[i]
        return tuple(((2.0 * t ** 3 - 3.0 * t ** 2 + 1.0) * vs[i] + (t ** 3 - 2.0 * t ** 2 + t) * g * m[i]
                      + (-2.0 * t ** 3 + 3.0 * t ** 2) * vs[i + 1] + (t ** 3 - t ** 2) * g * m[i + 1]) * s
                     for vs, m in curves)
    return at


_curves = {}
_curve_tables = []      # keeps the tables alive, so an id is never reused


def skull_at(y, rings=None):
    """Half width, half depth and z centre (metres) of the skull at height y above the head joint."""
    table = rings if rings is not None else HEAD_RINGS
    curve = _curves.get(id(table))
    if curve is None:
        curve = _curves[id(table)] = section_curve(table)
        _curve_tables.append(table)
    return curve(y)


def skull_at_widest(y):
    """The widest of the eight faces at height y: the hair is shared by all of them, so it has to clear the widest
    jaw and not only the one this ped happens to wear (the beards, built per face since turn 795, quote their own
    section table instead)."""
    return tuple(max(v) for v in zip(*(skull_at(y, table) for table in FACE_TABLES)))


# ---- the face -----------------------------------------------------------------------------------------------------
# One surface: the skull's sections with the features sculpted into it (skin_point), sampled on a grid whose rows run
# round the lids and the lips and whose columns pass through the corners of the eyes and of the mouth. The upper
# lip, the lid and the wing of the nose are therefore edges of the skin itself and nothing is laid on the face. All
# lengths of this section are in skull radii (X across, Y up from the head joint, Z back), like the ring tables.
#
# What tells the eight faces apart besides the jaw and the chin of their rings: the nose (bridge height, width,
# length, tip), the lips, the cheekbone, the hollow under it, the chin and the mouth's half width. Everything from
# the brow up is the same in all of them, because the brows, the eyes and the hair are shared.
# The expression is the face's own too: `lids` is how far the eye is open, `tilt` how much higher its outer corner stands,
# `droop` how far the corners of the mouth hang, `fold` the crease from the nose to the mouth, `frown` the furrows
# between the brows, `ridge` the weight of the brow ridge and `brow` the brow itself: how much lower its inner end lies,
# how much higher its outer one, how thick it is.
FACE_TRAITS = [
    dict(bridge=1.00, nose_w=1.00, nose_len=1.00, tip=1.00, lips=1.00, cheek=1.0, hollow=0.8, chin=1.0, mouth=0.245),
    dict(bridge=1.05, nose_w=1.16, nose_len=0.98, tip=1.02, lips=0.85, cheek=1.2, hollow=0.7, chin=1.3, mouth=0.275,
         lids=0.92, droop=0.25, fold=1.3, frown=0.3, ridge=1.25, brow=(0.012, 0.0, 1.20)),
    dict(bridge=1.20, nose_w=0.88, nose_len=1.08, tip=1.12, lips=0.80, cheek=1.1, hollow=1.6, chin=1.1, mouth=0.225,
         lids=0.90, droop=0.35, fold=1.5, frown=0.2, brow=(0.004, 0.006, 0.80)),
    dict(bridge=0.90, nose_w=1.10, nose_len=1.00, tip=0.95, lips=1.15, cheek=0.8, hollow=0.4, chin=0.9, mouth=0.255,
         lids=1.06, droop=-0.25, brow=(-0.012, -0.004, 1.05)),
    dict(bridge=1.30, nose_w=1.00, nose_len=1.05, tip=1.00, lips=0.90, cheek=1.4, hollow=1.3, chin=1.2, mouth=0.245,
         lids=0.88, tilt=0.020, fold=1.2, frown=0.45, ridge=1.3, brow=(0.018, 0.010, 1.25)),
    dict(bridge=0.95, nose_w=0.92, nose_len=0.96, tip=0.90, lips=1.10, cheek=1.2, hollow=1.0, chin=0.8, mouth=0.235,
         lids=1.08, tilt=0.018, droop=-0.2, fold=0.7, brow=(-0.006, 0.010, 0.78)),
    dict(bridge=0.75, nose_w=1.28, nose_len=0.97, tip=1.05, lips=1.35, cheek=1.0, hollow=0.5, chin=0.9, mouth=0.265,
         fold=1.2, ridge=1.15, brow=(0.0, 0.0, 1.15)),
    dict(bridge=1.10, nose_w=1.12, nose_len=1.06, tip=1.15, lips=0.95, cheek=0.9, hollow=1.2, chin=1.4, mouth=0.255,
         lids=0.86, tilt=0.004, droop=0.5, fold=1.8, frown=0.5, ridge=1.3, brow=(0.008, -0.014, 1.35)),
    # the hero (8): the glare of GTA2's cover (turn 1072): heavy brows drawn down over narrow eyes, deep folds from a
    # broad nose to a wide mouth whose corners hang
    dict(bridge=1.22, nose_w=1.20, nose_len=1.00, tip=1.04, lips=0.76, cheek=1.6, hollow=1.0, chin=1.6, mouth=0.275,
         lids=0.66, tilt=0.030, droop=1.05, fold=2.5, frown=1.0, ridge=1.9, brow=(0.046, 0.012, 1.30)),
    # the hero with the jacket (9): the man of GTA III: a calm face, straight thick brows close over the eyes, a straight nose,
    # a thin level mouth
    dict(bridge=1.18, nose_w=0.98, nose_len=1.05, tip=1.02, lips=0.74, cheek=1.0, hollow=1.35, chin=1.25, mouth=0.250,
         lids=0.80, tilt=0.004, droop=0.15, fold=0.9, frown=0.18, ridge=1.35, brow=(0.022, -0.016, 1.45)),
]
FACE_DEFAULTS = dict(lids=1.0, tilt=0.012, droop=0.0, fold=1.0, frown=0.0, ridge=1.0, brow=(0.0, 0.0, 1.0))
for _t in FACE_TRAITS:
    for _k, _v in FACE_DEFAULTS.items():
        _t.setdefault(_k, _v)
EYE_X, EYE_Y, EYE_HALF = 0.330, 0.130, 0.165     # the eye's centre and half width
EYEBALL_R, EYEBALL_Z = 0.230, -0.612             # the ball under the lids and its centre
SEAM_Y = -0.545                                  # where the lips meet
LIP_UP, LIP_DOWN = 0.070, 0.088                  # the lips' heights at the middle
FACE_TOP = 0.0125 / s                            # the face shells end here, the shared cranium goes on


def _jitter(i, seed):
    """A deterministic number in 0..1 for a lock index: so a head of hair is uneven the same way on every build."""
    v = math.sin(i * 12.9898 + seed * 78.233) * 43758.5453
    return v - math.floor(v)


def step(a, b, x):
    t = max(0.0, min(1.0, (x - a) / (b - a)))
    return t * t * (3.0 - 2.0 * t)


def bell(v, c, w):
    return math.exp(-((v - c) / w) ** 2)


def smooth_min(a, b, k):
    h = max(0.0, min(1.0, 0.5 + 0.5 * (b - a) / k))
    return b + (a - b) * h - k * h * (1.0 - h)


def mouth_drop(t, ax):
    """How far the line between the lips has sunk at |x|: nothing in the middle, the most at the corner."""
    m = ax / t["mouth"]
    return 0.050 * t["droop"] * min(1.0, m) ** 2.2 * (1.0 - step(1.0, 1.6, m))


def skin_shade(face_id, x, Y):
    """The shade a crease of the face lies in (the baked one is too coarse for them): 1 is none."""
    t, ax = FACE_TRAITS[face_id], abs(x)
    if Y > 0.40:
        return 1.0
    d = 0.42 * t["frown"] * bell(ax, 0.080, 0.022) * bell(Y, 0.255, 0.070)
    d += 0.16 * t["frown"] * bell(Y, 0.150, 0.020) * bell(ax, 0.0, 0.10)
    fold_x = 0.177 + 0.15 * step(-0.27, -0.56, Y)
    d += 0.15 * min(2.4, t["fold"]) * bell(ax, fold_x, 0.030) * step(-0.64, -0.50, Y) * (1.0 - step(-0.32, -0.22, Y))
    d += 0.16 * bell(Y, -0.695, 0.035) * bell(x, 0.0, 0.17)                                        # under the lip
    d += (0.10 + 0.10 * (t["ridge"] - 1.0)) * bell(ax, 0.20, 0.11) * bell(Y, 0.195, 0.045)         # over the lid
    d += 0.10 * bell(ax, 0.30, 0.13) * bell(Y, 0.045, 0.022)                                       # under the eye
    # What gives a face its relief from the game's distance, where the sculpt alone reads as a flat mask: the sides of
    # the nose, the shadow under its tip, the inner corner of the orbit and the hollow under the cheekbone.
    d += 0.13 * bell(ax, 0.108 * t["nose_w"], 0.030) * step(-0.30, -0.20, Y) * (1.0 - step(0.04, 0.16, Y))
    d += 0.20 * bell(Y, -0.405, 0.024) * bell(ax, 0.055, 0.075)
    d += 0.12 * bell(ax, 0.155, 0.050) * bell(Y, 0.150, 0.060)
    d += 0.07 * t["hollow"] * bell(ax, 0.47, 0.13) * bell(Y, -0.36, 0.12)
    d += 0.14 * max(0.0, t["droop"]) * bell(ax, t["mouth"] * 1.12, 0.035) * bell(Y, SEAM_Y - 0.075, 0.050)
    return 1.0 - min(0.55, d)


def skin_blood(face_id, x, Y):
    """How much blood shows through the skin there (0..1): the cheeks, the tip and the wings of the nose, the lids and
    the chin are redder than the forehead (models.frag.glsl reads it from the top fifth of the baked shade)."""
    t, ax = FACE_TRAITS[face_id], abs(x)
    b = 0.62 * bell(ax, 0.43, 0.17) * bell(Y, -0.17, 0.16)
    b += 0.80 * bell(ax, 0.0, 0.13 * t["nose_w"]) * bell(Y, -0.25, 0.10)
    b += 0.40 * bell(ax, EYE_X, 0.17) * bell(Y, 0.07, 0.035)
    b += 0.35 * bell(ax, 0.0, 0.16) * bell(Y, -0.84, 0.10)
    return min(1.0, b)


def skin_point(face_id, a, Y):
    """The skin at ring angle `a` (0 = front) and height Y of a face, in skull radii."""
    hx, hz, zc = (v / s for v in skull_at(Y * s, FACE_TABLES[face_id]))
    X, Z = math.sin(a) * hx, zc - math.cos(a) * hz
    front = max(0.0, math.cos(a)) ** 0.6 if math.cos(a) > 0.0 else 0.0
    if front <= 0.0 or Y > 0.62:
        return X, Y, Z
    t = FACE_TRAITS[face_id]
    ax, sx = abs(X), (1.0 if X >= 0.0 else -1.0)
    # the brow ridge over the eyes, the glabella between them, and the temple falling away behind its end
    low = 0.030 * (t["ridge"] - 1.0)
    Z -= (0.040 * t["ridge"] * bell(Y, 0.285 - low, 0.085) * (1.0 - step(0.33, 0.405, Y) * step(1.0, 1.2, t["ridge"]))
          * (bell(ax, 0.30, 0.22) + 0.35 * bell(ax, 0.0, 0.14)) * front)
    # the frown: a furrow either side of the glabella, the brow's muscle gathered beside it
    Z += t["frown"] * 0.020 * bell(ax, 0.080, 0.022) * bell(Y, 0.255, 0.065)
    Z -= t["frown"] * 0.018 * bell(ax, 0.155, 0.045) * bell(Y, 0.235, 0.050)
    # the orbit: the skin falls back to one plane across the eye whatever the skull's curve does there
    w = step(0.085, 0.185, ax) * (1.0 - step(0.50, 0.66, ax)) * step(-0.06, 0.09, Y) * (1.0 - step(0.165, 0.285, Y))
    Z += (-0.800 + 0.10 * max(0.0, ax - 0.40) - Z) * w * 0.92
    # the lids: the skin goes over the eyeball, so it bulges round the opening and folds in above it
    dx, dy = ax - EYE_X, Y - EYE_Y
    lid = EYEBALL_R + (0.024 if dy > 0.0 else 0.017)
    rr = lid * lid - dx * dx - 1.35 * dy * dy
    if rr > 0.0:
        Z = smooth_min(Z, EYEBALL_Z - math.sqrt(rr), 0.018)
    # the cheekbone, the hollow under it, the cheek's fat beside the mouth and the fold from the nose to its corner
    cheek = bell(ax, 0.50, 0.17) * bell(Y, -0.07, 0.115) * front * t["cheek"]
    Z -= 0.036 * cheek
    X += sx * 0.022 * cheek
    Z += 0.030 * bell(ax, 0.47, 0.13) * bell(Y, -0.42, 0.15) * front * t["hollow"]
    X -= sx * 0.022 * step(0.45, 0.62, ax) * bell(Y, -0.40, 0.17) * t["hollow"]
    fold_x = 0.165 + 0.15 * step(-0.27, -0.56, Y)
    Z += 0.013 * t["fold"] * bell(ax, fold_x + 0.012, 0.028) * step(-0.62, -0.50, Y) * (1.0 - step(-0.36, -0.24, Y))
    Z -= 0.010 * t["fold"] * bell(ax, fold_x + 0.070, 0.050) * step(-0.60, -0.48, Y) * (1.0 - step(-0.30, -0.18, Y))
    # the middle of the face stands forward of the cheeks' sides: without it the face is a mask bent round a cylinder
    Z -= 0.022 * bell(Y, -0.20, 0.24) * bell(ax, 0.20, 0.22) * front
    # the root of the nose lies back under the brow, the temples and the plane under the cheekbone fall away
    Z += 0.030 * bell(Y, 0.150, 0.075) * bell(ax, 0.0, 0.115) * front
    X -= sx * 0.026 * step(0.52, 0.70, ax) * bell(Y, 0.30, 0.15) * front
    Z += 0.020 * bell(ax, 0.585, 0.10) * bell(Y, -0.30, 0.16) * front
    # the crease over the lid, the bag and the hollow of the tear under the eye
    crease = EYE_Y + t["lids"] * lid_open((ax - EYE_X) / EYE_HALF, True) + 0.036 + 0.010 * (ax - EYE_X) / EYE_HALF
    Z += 0.014 * bell(Y, crease, 0.012) * (1.0 - step(0.80, 1.15, abs(ax - EYE_X) / EYE_HALF)) * front
    Z -= 0.008 * bell(Y, 0.055, 0.020) * bell(ax, 0.31, 0.11) * front
    Z += 0.012 * bell(Y + 0.35 * (ax - 0.22), 0.000, 0.020) * bell(ax, 0.23, 0.085) * front
    # the edge of the jaw: the face turns under it along one line from the ear to the chin
    jaw_y = -0.80 + 0.62 * step(0.20, 0.72, ax) ** 1.3
    X += sx * 0.020 * bell(Y, jaw_y + 0.05, 0.075) * step(0.20, 0.42, ax) * t["chin"] ** 0.5
    # the muzzle, the chin and the crease between it and the lower lip
    Z -= 0.052 * bell(Y, -0.53, 0.17) * bell(X, 0.0, 0.27)
    Z -= 0.058 * bell(Y, -0.845, 0.11) * bell(X, 0.0, 0.20) * t["chin"]
    Z += 0.030 * bell(Y, -0.695, 0.045) * bell(X, 0.0, 0.20)
    # the nose
    n = EYE_Y + 0.04 + (Y - EYE_Y - 0.04) / t["nose_len"]
    if -0.42 < n < 0.30 and ax < 0.42:
        ridge = nose_ridge(n)
        ridge = (ridge * (t["bridge"] if n > -0.12 else 1.0 + (t["bridge"] - 1.0) * step(-0.24, -0.12, n))
                 * (1.0 + (t["tip"] - 1.0) * bell(n, -0.26, 0.07)))
        half = (0.074 + 0.030 * step(0.12, -0.10, n) + 0.014 * bell(n, -0.255, 0.06)) * t["nose_w"]
        Z -= ridge * math.exp(-(ax / half) ** 2.4)
        wing = bell(ax, 0.118 * t["nose_w"], 0.056) * bell(n, -0.283, 0.052)
        under = step(-0.362, -0.322, n)
        Z -= 0.106 * wing * under
        Z += 0.012 * bell(ax, 0.185 * t["nose_w"], 0.022) * bell(n, -0.285, 0.05)
    # the groove under the nose and the lips themselves (lip_open: how far the lip reaches at this X)
    Z += 0.012 * bell(X, 0.0, 0.030) * bell(Y, -0.425, 0.040)
    m = ax / t["mouth"]
    if m < 1.45:
        open_ = lip_open(m)
        line = SEAM_Y - mouth_drop(t, ax)
        o = (Y - line) / max(0.12, open_)
        fade = 1.0 - step(0.75, 1.15, m)
        Z -= 0.040 * bell(o, 0.030, 0.030) * fade * (0.7 + 0.3 * t["lips"])
        Z -= 0.050 * bell(o, -0.045, 0.036) * fade * (0.35 + 0.65 * t["lips"])
        Z += 0.030 * bell(Y, line, 0.010) * (1.0 - step(0.9, 1.15, m))
        Z += 0.016 * bell(m, 1.05, 0.14) * bell(Y, line, 0.05)
    return X, Y, Z


def nose_ridge(n):
    """How far the ridge of the nose stands off the face at height n: the root between the eyes, the bridge, the tip
    and the step back to the upper lip."""
    # (a straighter bridge and a rounder tip than the first sculpt, whose nose was a ski jump in profile)
    marks = ((-0.40, 0.0), (-0.372, 0.022), (-0.345, 0.108), (-0.315, 0.180), (-0.275, 0.216), (-0.235, 0.214),
             (-0.16, 0.182), (-0.05, 0.137), (0.06, 0.084), (0.15, 0.040), (0.22, 0.014), (0.30, 0.0))
    for (n0, r0), (n1, r1) in zip(marks, marks[1:]):
        if n <= n1:
            return r0 + (r1 - r0) * max(0.0, (n - n0) / (n1 - n0))
    return 0.0


def lip_open(m):
    """The lips' height at m = |x| / the mouth's half width, 1 in the middle: closed at the corner, and the rows open
    again beyond it."""
    if m <= 1.0:
        return max(0.10, (1.0 - m ** 2.3) ** 0.75)
    return 0.10 + 0.90 * step(1.0, 1.7, m)


def lid_open(e, upper):
    """The lid's height over the line of the corners at e (-1 the inner corner, 1 the outer)."""
    if abs(e) >= 1.0:
        return 0.0
    c = e + (0.12 if upper else -0.14) * (1.0 - e * e)     # the upper lid peaks inwards, the lower one outwards
    return (0.058 if upper else 0.037) * max(0.0, 1.0 - abs(c) ** 2.2) ** 0.85     # (a relaxed eye: wider open it stares)


# The grid. Columns: X at the eye line for the front of the face, then ring angles round to the back of the head.
_COLUMN_X = (0.0, 0.040, 0.080, 0.122, 0.165, 0.205, 0.247, 0.288, 0.330, 0.372, 0.413, 0.455, 0.495, 0.550, 0.615,
             0.680, 0.745)
_COLUMN_A = tuple(math.asin(x / 0.800) for x in _COLUMN_X) + tuple(math.radians(d) for d in (81, 94, 109, 126, 144, 162))
FACE_COLUMNS = [-a for a in reversed(_COLUMN_A[1:])] + list(_COLUMN_A) + [math.pi]
LIP_ROWS_DOWN = (-0.088, -0.060, -0.030, -0.006)
LIP_ROWS_UP = (0.006, 0.026, 0.048, 0.070)
FACE_ROWS = ([-0.90, -0.84, -0.785, -0.735, -0.690, -0.655]
             + [SEAM_Y + o for o in LIP_ROWS_DOWN] + [SEAM_Y] + [SEAM_Y + o for o in LIP_ROWS_UP]
             + [-0.440, -0.405, -0.375, -0.353, -0.332, -0.305, -0.270, -0.230, -0.185, -0.135, -0.085, -0.035, 0.010,
                0.050, 0.085, 0.110]
             + [0.124, 0.127, 0.133, 0.136]
             + [0.155, 0.175, 0.200, 0.230, 0.265, 0.305, 0.350, FACE_TOP])
ROW_LID_LOW = FACE_ROWS.index(0.127)     # the lower lid's inner edge; the upper lid's is the next row
ROW_LIPS = (FACE_ROWS.index(SEAM_Y + LIP_ROWS_DOWN[0]), FACE_ROWS.index(SEAM_Y + LIP_ROWS_UP[-1]))
ROW_SEAM = FACE_ROWS.index(SEAM_Y)


def grid_point(face_id, column, row):
    """The skin at a grid node: the row bent round the lids and the lips, the column drawn to the corner of the mouth."""
    a, Y = FACE_COLUMNS[column], FACE_ROWS[row]
    t = FACE_TRAITS[face_id]
    if abs(a) > 1.5:
        return skin_point(face_id, a, Y)
    if -0.40 < Y < 0.0:          # the nose's own rows go with its length
        Y = max(-0.398, 0.17 + (Y - 0.17) * (1.0 + (t["nose_len"] - 1.0) * step(0.0, -0.10, Y)))
    # the column of X 0.33 at the eye line goes to the corner of the mouth, the ones either side with it
    near = bell(Y, SEAM_Y, 0.16)
    hx = skull_at(Y * s, FACE_TABLES[face_id])[0] / s
    corner = math.asin(min(0.95, t["mouth"] / hx))
    at = _COLUMN_A[8]
    pull = corner / at
    aa = abs(a)
    bent = aa * pull if aa <= at else corner + (aa - at) * (1.3 - corner) / (1.3 - at) if aa < 1.3 else aa
    a = math.copysign(aa + (bent - aa) * near, a)
    X = math.sin(a) * hx
    ax = abs(X)
    o = Y - SEAM_Y
    if -0.19 < o < 0.14:
        open_ = lip_open(ax / t["mouth"])
        edge = LIP_UP if o > 0.0 else -LIP_DOWN
        limit = 0.14 if o > 0.0 else -0.19
        size = open_ * (0.72 + 0.28 * t["lips"])
        if abs(o) <= abs(edge):
            o *= size
        else:
            o = edge * size + (o - edge) * (limit - edge * size) / (limit - edge)
        if o > 0.0:              # the bow of the upper lip
            o += 0.010 * (bell(ax, 0.055, 0.035) - 1.3 * bell(ax, 0.0, 0.028)) * step(0.0, 0.05, o)
        sag = mouth_drop(t, ax) * (1.0 - step(0.45, 1.0, abs(o / limit)))
        Y = SEAM_Y + o - 0.006 * step(0.6, 1.1, ax / t["mouth"]) - sag
    e = (ax - EYE_X) / EYE_HALF
    if -1.45 < e < 1.45 and -0.05 < Y < 0.30:
        fall = (1.0 - (Y - 0.133) / 0.167) if Y > EYE_Y else (1.0 - (0.127 - Y) / 0.177)
        fall = max(0.0, min(1.0, fall))
        Y += t["lids"] * (lid_open(e, True) * fall if Y > EYE_Y else -lid_open(e, False) * fall)
        Y += t["tilt"] * max(-1.0, min(1.0, e)) * fall * (1.0 - step(1.0, 1.45, abs(e)))
    x, y, z = skin_point(face_id, a, Y)
    if row in (ROW_LID_LOW, ROW_LID_LOW + 1) and abs(e) < 1.0:
        # the lid's inner edge, back on the eyeball
        dx, dy = ax - EYE_X, Y - EYE_Y
        z = EYEBALL_Z - math.sqrt(max(0.0, (EYEBALL_R + 0.004) ** 2 - dx * dx - 1.35 * dy * dy))
    return x, y, z


def to_head(q):
    return Vector((q[0] * s, h0 + q[1] * s, q[2] * s))


def grid_normals(points):
    """The outward normal of every node of a closed-round grid points[row][column]."""
    out = []
    count = len(points[0])
    for r in range(len(points)):
        line = []
        for c in range(count):
            du = points[r][(c + 1) % count] - points[r][c - 1]
            dv = points[min(r + 1, len(points) - 1)][c] - points[max(r - 1, 0)][c]
            n = dv.cross(du)
            line.append(n.normalized() if n.length > 1e-12 else Vector((0.0, -1.0, 0.0)))
        out.append(line)
    return out


def grid_faces(points, vs, material_of, skip=None):
    """The quads of a closed-round grid, columns running from -x over the front to +x and the back."""
    count = len(points[0])
    for r in range(len(points) - 1):
        for c in range(count):
            j = (c + 1) % count
            if skip is not None and skip(r, c):
                continue
            quad = [points[r][c], points[r][j], points[r + 1][j], points[r + 1][c]]
            n = (quad[3] - quad[0]).cross(quad[1] - quad[0]) + (quad[1] - quad[2]).cross(quad[3] - quad[2])
            if n.length < 1e-14:
                continue
            face([vs[r][c], vs[r][j], vs[r + 1][j], vs[r + 1][c]], material_of(r, c), n)


SEAM_RINGS = []
STITCHES = set()        # the threads' vertices: half sunk in the cloth, so the rays would find them buried and ink them black
SHADE_FREE = set()      # faces that cast no baked shade: a relief finer than the grid of the cloth under it
FACE_GRIDS = []      # per face (points, normals): the beards are laid on the same nodes


def build_face(face_id):
    skin = MATERIALS.index("ped_skin_f%d" % face_id)
    lip = MATERIALS.index("ped_lip_f%d" % face_id)
    seam = MATERIALS.index("ped_seam_f%d" % face_id)
    count = len(FACE_COLUMNS)
    bottom = FACE_TABLES[face_id][0][0] / s
    rows = [to_head(skin_point(face_id, a, bottom)) for a in FACE_COLUMNS]
    points = [rows] + [[to_head(grid_point(face_id, c, r)) for c in range(count)] for r in range(len(FACE_ROWS))]
    normals = grid_normals(points)
    FACE_GRIDS.append((points, normals))
    vs = [[vert(q, "Head") for q in line] for line in points]
    for q_line, v_line in zip(points, vs):
        for a, q, v in zip(FACE_COLUMNS, q_line, v_line):
            if abs(a) < 1.2:
                shade_of[v] = skin_shade(face_id, q.x / s, (q.y - h0) / s)
                blood_of[v] = skin_blood(face_id, q.x / s, (q.y - h0) / s)
    corner = {c for c, a in enumerate(FACE_COLUMNS) if abs(a) < _COLUMN_A[8] - 1e-6}      # columns inside the mouth
    first = {c for c, a in enumerate(FACE_COLUMNS) if abs(a) < _COLUMN_A[8] + 1e-6}
    eye_cells = {c for c, a in enumerate(FACE_COLUMNS)
                 if _COLUMN_A[4] - 1e-6 <= a < _COLUMN_A[12] - 1e-6 or -_COLUMN_A[12] - 1e-6 <= a < -_COLUMN_A[4] - 1e-6}

    def material_of(r, c):
        r -= 1
        if c in first and (c + 1) in first and ROW_LIPS[0] <= r < ROW_LIPS[1]:
            return lip
        return skin

    grid_faces(points, vs, material_of, skip=lambda r, c: r - 1 == ROW_LID_LOW and c in eye_cells)
    zc = sum((q.z for q in rows), 0.0) / count
    centre = vert(Vector((0.0, rows[0].y - 0.0006, zc)), "Head")
    for c in range(count):
        face([centre, vs[0][c], vs[0][(c + 1) % count]], skin, Vector((0.0, -1.0, 0.0)))
    SEAM_RINGS.append(vs[-1])
    # the line between the lips: a dark thread in the crease
    line = [points[ROW_SEAM + 1][c] + Vector((0.0, 0.0, -0.0001)) for c in sorted(first)]
    loft([(q, 0.0080 * s * (1.0 - 0.7 * abs(i / (len(line) - 1.0) * 2.0 - 1.0) ** 3)) for i, q in enumerate(line)],
         seam, "Head", sides=5, cap=False)
    # the nostrils: two dark hollows under the tip
    t = FACE_TRAITS[face_id]
    for side in (1.0, -1.0):
        x = 0.062 * t["nose_w"]
        y = 0.17 + (-0.341 - 0.17) * t["nose_len"]
        hx = skull_at(y * s, FACE_TABLES[face_id])[0] / s
        q = skin_point(face_id, math.asin(x / hx), y)
        sphere((side * x * s, h0 + (y - 0.002) * s, (q[2] + 0.010) * s), s, seam, "Head", rings=4, sides=8,
               scale=(0.024, 0.013, 0.036))


def build_cranium():
    """The skull above the brow, shared by every face, on the same columns."""
    heights = [FACE_TOP, 0.50, 0.60, 0.705, 0.80, 0.88, 0.95, 1.01, 1.06, 1.095]
    points = [[to_head(skin_point(0, a, y)) for a in FACE_COLUMNS] for y in heights]
    vs = [[vert(q, "Head") for q in line] for line in points]
    grid_faces(points, vs, lambda r, c: SKIN)
    top = vert(Vector((0.0, h0 + 1.108 * s, 0.05 * s)), "Head")
    for c in range(len(FACE_COLUMNS)):
        face([top, vs[-1][c], vs[-1][(c + 1) % len(FACE_COLUMNS)]], SKIN, Vector((0.0, 1.0, 0.0)))
    return vs[0]


for _fi in range(len(FACE_TABLES)):
    build_face(_fi)
CRANIUM_SEAM = build_cranium()

# The eyes: a ball behind the lids, the iris and the pupil on it as discs of the same curvature, and a point of light
# in the pupil's upper corner. The lash line runs along the edge of the upper lid, the brow lies on the brow ridge.


def ball_point(sx, x, y, lift):
    dx, dy = x - EYE_X, y - EYE_Y
    return Vector((sx * x * s, h0 + y * s,
                   (EYEBALL_Z - math.sqrt(max(0.0, (EYEBALL_R + lift) ** 2 - dx * dx - 1.35 * dy * dy))) * s))


def eye_disc(sx, x, y, radius, lift, material, sides):
    centre = vert(ball_point(sx, x, y, lift + 0.002), "Head")
    ring = [vert(ball_point(sx, x + radius * math.cos(2.0 * math.pi * k / sides),
                            y + radius * math.sin(2.0 * math.pi * k / sides), lift), "Head") for k in range(sides)]
    for k in range(sides):
        face([centre, ring[k], ring[(k + 1) % sides]], material, Vector((0.0, 0.0, -1.0)))


for sx in (1.0, -1.0):
    cols = [EYE_X + EYE_HALF * 1.08 * (k / 4.0 - 1.0) for k in range(9)]
    lines = [EYE_Y + 0.085 * (k / 2.0 - 1.0) for k in range(5)]
    grid = [[vert(ball_point(sx, x, y, 0.0), "Head") for x in cols] for y in lines]
    for r in range(4):
        for c in range(8):
            face([grid[r][c], grid[r][c + 1], grid[r + 1][c + 1], grid[r + 1][c]], EYE, Vector((0.0, 0.0, -1.0)))
    gaze = EYE_X - 0.006
    eye_disc(sx, gaze, EYE_Y + 0.006, 0.066, 0.006, IRIS, 16)
    eye_disc(sx, gaze, EYE_Y + 0.006, 0.030, 0.010, PUPIL, 12)
    eye_disc(sx, gaze + 0.018, EYE_Y + 0.028, 0.010, 0.014, EYE, 6)

# The brows and the lashes, per face: they carry most of its expression. The brow is a patch of hair with ragged edges on
# the brow ridge, thinner towards both ends.
def build_brow(face_id):
    t = FACE_TRAITS[face_id]
    material = MATERIALS.index("ped_brow_f%d" % face_id)
    low, high, thick = t["brow"]
    for sx in (1.0, -1.0):
        lash = []
        for k in range(9):
            e = -0.96 + 1.98 * k / 8.0
            x = EYE_X + EYE_HALF * e
            y = EYE_Y + t["lids"] * lid_open(e, True) + t["tilt"] * e + 0.003
            q = ball_point(sx, min(x, EYE_X + EYE_HALF), y, 0.026)
            lash.append((q, (0.0055 + 0.0055 * step(-1.0, 0.7, e)) * s * (1.0 if k < 8 else 0.4)))
        loft(lash, material, "Head", sides=5, cap=(True, True))
        marks = ((0.094, 0.240, 0.014), (0.122, 0.254, 0.027), (0.165, 0.267, 0.032), (0.215, 0.279, 0.032),
                 (0.255, 0.288, 0.031), (0.300, 0.298, 0.030), (0.345, 0.305, 0.028), (0.390, 0.309, 0.026),
                 (0.435, 0.307, 0.023), (0.480, 0.301, 0.019), (0.525, 0.288, 0.015), (0.580, 0.266, 0.006))
        patch = []
        for i, (x, y, half) in enumerate(marks):
            out_ = (x - 0.094) / 0.486
            y += -low * (1.0 - out_) ** 1.6 + high * out_
            half *= thick * (1.0 + 0.16 * (-1.0) ** i)
            line = []
            for k in range(5):
                f = k / 2.0 - 1.0
                yy = y + f * half + 0.006 * (_jitter(i, 7 + face_id) - 0.5)
                q = skin_point(face_id, math.asin(x / (skull_at(yy * s)[0] / s)), yy)
                lift = 0.022 * (1.0 - f * f) * min(1.0, 0.45 + 0.25 * i) - 0.006
                line.append(vert(Vector((sx * q[0] * s, h0 + q[1] * s, (q[2] - lift) * s)), "Head"))
            patch.append(line)
        for i in range(len(patch) - 1):
            for k in range(4):
                face([patch[i][k], patch[i][k + 1], patch[i + 1][k + 1], patch[i + 1][k]], material,
                     Vector((0.3 * sx, 0.0, -1.0)))


for _fi in range(len(FACE_TABLES)):
    build_brow(_fi)

# The ears: a shell on rings about the ear's own centre, from the bowl at the canal over the inner fold and the
# groove to the rolled rim, which dies away into the cheek at the front and into the lobe below.
EAR_Y, EAR_Z = -0.045, 0.120
for sx in (1.0, -1.0):
    sides = 28
    radii = (0.16, 0.34, 0.48, 0.60, 0.70, 0.80, 0.89, 0.96, 1.00, 0.90)
    ears = []
    for q_r in radii:
        line = []
        for k in range(sides):
            th = 2.0 * math.pi * k / sides           # 0 up, a quarter turn is towards the back
            up, back = math.cos(th), math.sin(th)
            # the rolled rim runs from over the canal round the back and dies out above the lobe
            rim = step(-0.80, -0.20, back + 0.80 * max(0.0, up)) * step(-0.80, -0.35, up + 0.25 * max(0.0, back))
            lobe = step(0.45, 0.85, -up)
            if q_r is radii[-1]:
                h = -0.075
            else:
                h = (-0.030 * (1.0 - step(0.15, 0.50, q_r)) * (1.0 - lobe)                                      # the bowl
                     + rim * (0.050 * bell(q_r, 0.56, 0.10) * (1.0 - 0.35 * max(0.0, up)) - 0.012 * bell(q_r, 0.78, 0.08)
                              + 0.058 * bell(q_r, 0.93, 0.075))
                     + 0.046 * bell(back, -0.95, 0.42) * bell(q_r, 0.46, 0.20) * bell(up, -0.10, 0.42)           # the tragus
                     + 0.034 * lobe * step(0.25, 0.70, q_r) * (1.0 - 0.6 * step(0.85, 1.0, q_r)))
            tall = 0.225 if up > 0.0 else 0.215
            wide = (0.128 if back > 0.0 else 0.112) * (1.0 + 0.10 * up - 0.28 * lobe)
            y = EAR_Y + up * q_r * tall + 0.02 * back * q_r
            z = EAR_Z + back * q_r * wide + 0.20 * (y - EAR_Y)                          # it leans back
            skull_x = skull_at(y * s)[0] / s * math.sqrt(max(0.05, 1.0 - (z / 0.95) ** 2))
            line.append(Vector((sx * (skull_x + 0.012 + h + 0.006 + 0.24 * max(-0.06, z - EAR_Z + 0.05)) * s,
                                h0 + y * s, z * s)))
        ears.append(line)
    vs = [[vert(q, "Head") for q in line] for line in ears]
    mid = vert(Vector((sum((q.x for q in ears[0]), 0.0) / sides - sx * 0.010 * s, h0 + EAR_Y * s, EAR_Z * s)), "Head")
    shade_of[mid] = 0.50
    for q_r, line in zip(radii, vs):
        for k, v in enumerate(line):
            up = math.cos(2.0 * math.pi * k / sides)
            shade_of[v] = 1.0 - (0.42 * bell(q_r, 0.16, 0.22) + 0.24 * bell(q_r, 0.78, 0.07)) * (1.0 - step(0.45, 0.85, -up))
            blood_of[v] = 0.55 * step(0.40, 0.95, q_r)
    for k in range(sides):
        j = (k + 1) % sides
        face([mid, vs[0][k], vs[0][j]], SKIN, Vector((sx, 0.0, 0.0)))
        for r in range(len(radii) - 1):
            out_ = Vector((sx, 0.0, 0.0)) if r < 7 else (ears[r][k] - Vector((ears[r][k].x, h0 + EAR_Y * s, EAR_Z * s)))
            if r == 8:
                out_ = out_ - Vector((sx * 0.01, 0.0, 0.0))
            face([vs[r][k], vs[r][j], vs[r + 1][j], vs[r + 1][k]], SKIN, out_)

# ---- the hair ---------------------------------------------------------------------------------------------------
# The hair is a hood over the head, not a cap on top of it: the skin shell is the whole skull, so a second shell that
# covered only its crown left the back of the head bare — from behind a pedestrian had a smooth patch of skin where
# the hair should be. Each hood ring is the skull's own section at that height (skull_at) scaled by a factor, so the
# hair hugs the head whatever the head is shaped like, and `t0` per ring is the hairline: the rings at the nape and
# the temples leave the face open, the ones above the brow come round over the forehead.
# Nine cuts, one material each (ped_hair_0..8): the renderer draws only the one an instance wears, so a street is
# not nine identical heads. The colour comes from the pedestrian's own sprite palette (PedSlot reads "ped_hair" in
# the name), so the style is geometry and the shade stays the art's.
# Turn 543: the cuts are detailed — combed ridges on every cap (`comb`), a ragged hairline (`rip`), sideburns, a real
# peaked cap (a curved visor, not a box), a lumpy afro of overlapping lobes, a ponytail tie and a tapering tail of
# three locks, a mohawk of separate spikes, a ribbed knitted watch cap with a turned cuff and a top knob, and a
# shaggy mop whose fringe hangs in separate locks over the brow and the temples.



def smile(a, b, x):
    t = 0.0 if x <= a else (1.0 if x >= b else (x - a) / (b - a))
    return t * t * (3.0 - 2.0 * t)


def hairline(front, temple, side, nape, front_a=0.55, temple_a=1.18, side_a=1.64, nape_a=2.30):
    """A hairline curve as a function of the angle around the head (0 = the front of the face, pi = the back):
    the height above the head joint where the hair starts — across the forehead (`front`, flat to `front_a`), at
    the temple (`temple` at `temple_a`), `side` above the ear (the ear spans 81..94 deg and its top is 0.0056
    above the joint) and `nape` at the back. The drops are smoothsteps, so the edge is a rounded arc across the
    forehead instead of the V-shaped widow's peak the per-ring `t0` lists of `hood()` gave.

    Turn 954: `temple_a` 1.00 -> 1.18 and `side_a` 1.50 -> 1.64 spread the temple drop over three columns instead
    of two (one column of it read as a horn at the temple corner), hold `side` level across the whole ear and
    reach `nape` by `nape_a` (132 deg; a smoothstep all the way to 180 deg left the mastoid bare). The styles pass
    `side` 0.0060: the old 0.000 / -0.002 left the top of the ear poking into the hair, a wedge of skin in the
    cap."""
    def edge(a):
        aa = abs(((a + math.pi) % (2.0 * math.pi)) - math.pi)
        if aa <= front_a:
            return front
        if aa <= temple_a:
            return front + (temple - front) * smile(front_a, temple_a, aa)
        if aa <= side_a:
            return temple + (side - temple) * smile(temple_a, side_a, aa)
        if aa <= nape_a:
            return side + (nape - side) * smile(side_a, nape_a, aa)
        return nape
    return edge


def hairline_curve(points):
    """A hairline as a function of the angle around the head, through (angle, height) control points metres above
    the head joint, with a monotone cubic Hermite (Fritsch-Carlson) through them (turn 885). The four-point
    `hairline()` leaves a corner wherever the rise meets the drop: the receding cut's temple went from 13 to 21 mm
    and back to 2 mm in two smoothsteps, which read as a scissor-cut V instead of the rounded sweep a hairline draws.
    Zero slope at each end (the front is flat, the nape meets its mirror), no overshoot between stations."""
    xs = [float(p[0]) for p in points]
    ys = [float(p[1]) for p in points]
    n = len(points)
    h = [xs[i + 1] - xs[i] for i in range(n - 1)]
    d = [(ys[i + 1] - ys[i]) / h[i] for i in range(n - 1)]
    m = [0.0] * n
    for i in range(1, n - 1):
        if d[i - 1] * d[i] > 0.0:
            w1 = 2.0 * h[i] + h[i - 1]
            w2 = h[i] + 2.0 * h[i - 1]
            m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i])

    def edge(a):
        aa = abs(((a + math.pi) % (2.0 * math.pi)) - math.pi)
        if aa <= xs[0]:
            return ys[0]
        if aa >= xs[-1]:
            return ys[-1]
        for i in range(n - 1):
            if aa <= xs[i + 1]:
                t = (aa - xs[i]) / h[i]
                return ((2.0 * t ** 3 - 3.0 * t ** 2 + 1.0) * ys[i]
                        + (t ** 3 - 2.0 * t ** 2 + t) * h[i] * m[i]
                        + (-2.0 * t ** 3 + 3.0 * t ** 2) * ys[i + 1]
                        + (t ** 3 - t ** 2) * h[i] * m[i + 1])
        return ys[-1]

    return edge


def hair_cap(edge, material, k=1.045, k_top=1.13, out=0.0007, top=0.0348, sides=28, rows=7, bone="Head",
             comb=0.0, comb_n=12, comb_phase=0.0, rip=0.0, rip_n=9, clearance=0.0003, shade=1.0, dome=None):
    """A cap of hair over the skull: its lower edge follows the hairline curve `edge(a)` and the rows climb the
    skull's own sections (the widest of the three faces, so the cap clears a square jaw) to a ring near the crown,
    closed with a fan. A row stands `k` times the section plus `out` metres off the skull, growing to `k_top`
    towards the crown for volume. Building in angle rows rather than height rings is what keeps the hairline
    smooth: every column around the head has its own bottom height.

    `comb` cuts `comb_n` combed ridges round the head (a fraction of the radius: 0.04 is a combed head, 0 smooth):
    the ridges follow the strands from the hairline to the crown against a fine secondary wave. `rip` roughens
    the hairline itself by `rip` metres (`rip_n` steps, a fixed uneven pattern), so the bottom edge reads as a cut
    of hair instead of an arc.

    Turn 954: the cap never cuts inside the skull. The rows are heights the ease picks, not the cranium's own
    rings, and the cranium shrinks fast at the crown (0.37 s -> 0.18 s over 1.2 mm), so a chord between two rows
    ran inside the skull there — the buzz cut showed a skin arc across the crown, the beanie and afro small dots.
    Every chord between rows is now sampled against the skull's section and the upper ring pushed out just enough
    (`clearance` metres of hair over the skin); rows above the skull's flat top (0.0337) need none.

    `dome` (turn 1072) is a height over the head joint above which every column bulges out to its own convex
    outline: short hair on the skull's flat top otherwise reads as a knob."""
    def ridge(a):
        if comb <= 0.0:
            return 1.0
        r = 0.72 * math.cos(comb_n * a + comb_phase) + 0.28 * math.cos((2 * comb_n + 1) * a + 1.3 + comb_phase)
        return 1.0 + comb * r

    def ripple(a):
        if rip <= 0.0:
            return 0.0
        return 0.62 * math.sin(rip_n * a + 0.4) + 0.38 * math.sin((2 * rip_n + 1) * a + 1.9)

    def cap_point(a, y, rr, roff, extra):
        hx, hz, zc = skull_at_widest(y)
        return Vector((math.sin(a) * (hx * rr + roff + extra), h0 + y,
                       zc - math.cos(a) * (hz * rr + roff + extra)))

    # Per column and row: [a, height above the head joint, radial factor, offset, extra lift].
    table = []
    for r in range(-1, rows):
        if r < 0:
            # The edge tucked under the skin: without it the cap is an open shell whose hairline is a paper edge
            # standing a few millimetres off the forehead and floating free over the temples.
            t, kk, roff, tail = 0.0, 0.985, 0.0, True
        else:
            t = r / (rows - 1.0)
            kk = k + (k_top - k) * (t ** 1.4)
            roff, tail = out, False
        # Turn 885: the rows stand denser towards the crown (ty, an ease from the same t) — the cranium's last
        # sections shrink fast (0.433s at 0.0302 -> 0.14s at 0.0337) and rows evenly spaced in height left one
        # quad spanning that whole dome, whose chord cut up to 1 mm inside it at the back of the head: the skin
        # showed through the hair over the crown on the long cut.
        ty = 1.0 - (1.0 - t) ** 1.25
        row = []
        for sidx in range(sides):
            a = 2.0 * math.pi * sidx / sides
            y = edge(a) + rip * (1.0 - t) * ripple(a) + (top - edge(a)) * ty
            row.append([a, y, kk if tail else kk * ridge(a), roff, 0.0])
        table.append(row)

    for sidx in range(sides):
        for r in range(2, len(table)):
            lo, hi = table[r - 1][sidx], table[r][sidx]
            p_lo = cap_point(lo[0], lo[1], lo[2], lo[3], lo[4])
            p_hi = cap_point(hi[0], hi[1], hi[2], hi[3], hi[4])
            need = 0.0
            for k in range(1, 10):
                f = 0.1 * k
                y = lo[1] + (hi[1] - lo[1]) * f
                if y > 0.0337:
                    break
                pm = p_lo + (p_hi - p_lo) * f
                hx, hz, zc = skull_at_widest(y)
                rho_m = math.hypot(pm.x, pm.z - zc)
                rho_s = math.hypot(math.sin(lo[0]) * hx, math.cos(lo[0]) * hz)
                deficit = rho_s + clearance - rho_m
                if deficit > 0.0:
                    need = max(need, deficit / f)
            if need > 0.0:
                hi[4] = min(0.0025, hi[4] + need)

    if dome is not None:
        for sidx in range(sides):
            column = [row[sidx] for row in table[1:] if row[sidx][1] >= dome]
            line = []
            for a, y, rr, roff, extra in column:
                p = cap_point(a, y, rr, roff, extra)
                line.append((y, math.hypot(p.x, p.z - skull_at_widest(y)[2])))
            line.append((top + 0.0004, 0.0))
            for i, cell in enumerate(column):
                y, rho = line[i]
                wide = max((r0 + (r1 - r0) * (y - y0) / (y1 - y0) for y0, r0 in line[:i] for y1, r1 in line[i + 1:]),
                           default=rho)
                cell[4] += max(0.0, wide - rho)

    ring_vs, ring_pts = [], []
    for row in table:
        pts = [cap_point(a, y, rr, roff, extra) for a, y, rr, roff, extra in row]
        ring_pts.append(pts)
        ring_vs.append([vert(gp, bone) for gp in pts])
        shade_of.update((v, shade * (0.86 + 0.24 * _jitter(i, 41 + len(ring_vs)))) for i, v in enumerate(ring_vs[-1]))
    for r in range(len(ring_vs) - 1):
        for sidx in range(sides):
            j = (sidx + 1) % sides
            quad = [ring_vs[r][sidx], ring_vs[r][j], ring_vs[r + 1][j], ring_vs[r + 1][sidx]]
            pts = [ring_pts[r][sidx], ring_pts[r][j], ring_pts[r + 1][j], ring_pts[r + 1][sidx]]
            centre = (pts[0] + pts[1] + pts[2] + pts[3]) * 0.25
            zc = skull_at_widest(centre.y - h0)[2]
            face(quad, material, centre - Vector((0.0, centre.y, zc)))
    top_pts = ring_pts[-1]
    cz = sum(p.z for p in top_pts) / len(top_pts)
    centre = vert(Vector((0.0, h0 + top + 0.0004, cz)), bone)
    shade_of[centre] = shade
    for sidx in range(sides):
        j = (sidx + 1) % sides
        face([centre, ring_vs[-1][sidx], ring_vs[-1][j]], material, Vector((0.0, 1.0, 0.0)))


# ---- the locks ----------------------------------------------------------------------------------------------------
# A head of hair is a thin cap on the scalp (hair_cap, whose edge is the hairline) under a hundred or so locks: each
# one a tapering ridge that starts sunk in the hair below it, follows a direction field over the scalp and ends on
# top of the next. `flow(p)` gives the combing direction at a point of the scalp in skull radii.
SCALP_C = Vector((0.0, 0.25, 0.03))      # the point the scalp is looked at from
_SCALP = [tuple(v / s for v in skull_at_widest((-1.10 + 0.005 * i) * s)) for i in range(441)]


def scalp_inside(q):
    if q.y >= 1.105:
        return False
    f = max(0.0, min(439.999, (q.y + 1.10) / 0.005))
    i = int(f)
    hx, hz, zc = (_SCALP[i][k] + (_SCALP[i + 1][k] - _SCALP[i][k]) * (f - i) for k in range(3))
    return (q.x / hx) ** 2 + ((q.z - zc) / hz) ** 2 < 1.0


def scalp(q):
    """The scalp under a point (skull radii): (the point on the skin, the outward normal)."""
    d = (q - SCALP_C).normalized()
    lo, hi = 0.3, 1.8
    for _ in range(16):
        mid = 0.5 * (lo + hi)
        if scalp_inside(SCALP_C + d * mid):
            lo = mid
        else:
            hi = mid
    at = SCALP_C + d * lo
    return at, Vector((at.x / 0.64, (at.y - 0.25) / 0.74, (at.z - 0.03) / 0.90)).normalized()


def scalp_angle(q):
    return math.atan2(q.x, -(q.z - 0.02))


def scalp_roots(count, edge, margin=0.0, seed=0):
    """`count` points spread evenly over the scalp above the hairline, uneven by a little."""
    out = []
    total = int(count * 1.9)
    for i in range(total):
        up = 1.0 - (i + 0.5) / total * 1.62
        around = i * 2.399963 + 0.7 * (_jitter(i, seed) - 0.5)
        r = math.sqrt(max(0.0, 1.0 - up * up))
        at, _n = scalp(SCALP_C + Vector((math.sin(around) * r, up, -math.cos(around) * r)))
        if at.y * s > edge(scalp_angle(at)) + margin * s:
            out.append(at)
    return out


def hair_strand(material, root, flow, length, width, lift=(0.02, 0.10, 0.05), segments=5, seed=0, hang=-9.0,
                edge=None, over=0.05, thick=0.055, droop=0.0, ear=0.0, under=9):
    """One lock from `root`: `lift` is its height over the scalp at the root, in the middle and at the tip, `hang` the
    height below which it leaves the scalp and falls free, `under` the first segment that needs an underside, `edge` and `over` stop it that far under the hairline."""
    u, v = _jitter(seed, 5), _jitter(seed, 9)
    length *= 0.80 + 0.40 * u
    width *= 0.80 + 0.40 * v
    path, normals = [], []
    q, n = scalp(root)
    free = False
    for i in range(segments + 1):
        t = i / float(segments)
        h = lift[0] + (lift[1] - lift[0]) * step(0.0, 0.45, t) + (lift[2] - lift[1]) * step(0.55, 1.0, t)
        h += ear * bell(q.y, 0.0, 0.26) * bell(q.z, 0.12, 0.26) * step(0.45, 0.7, abs(q.x))
        path.append((q if free else q + n * h, t))
        normals.append(n)
        d = flow(q)
        d = d + Vector(((_jitter(seed, 13) - 0.5) * 0.35, 0.0, (_jitter(seed, 17) - 0.5) * 0.35))
        if not free:
            d = d - n * d.dot(n)
        d = d.normalized() if d.length > 1e-6 else Vector((0.0, -1.0, 0.0))
        if free:
            d = Vector((d.x * 0.18, -1.0, d.z * 0.18 + droop)).normalized()
        nq = (q + n * (h if nq_free(q, hang) and not free else 0.0)) + d * (length / segments)
        if nq.y < hang:
            free = True
            q = nq
            n = Vector((nq.x, 0.0, nq.z)).normalized()
        else:
            q, n = scalp(nq)
        if edge is not None and not free and q.y * s < edge(scalp_angle(q)) - over * s and i >= 2:
            # the tip: end here, on the hairline
            low = (edge(scalp_angle(q)) - over * s) / s
            q, n = scalp(Vector((q.x, low, q.z)))
            path.append((q + n * lift[2], 1.0))
            normals.append(n)
            break
    rows = []
    for i, (q, _t) in enumerate(path):
        t = i / (len(path) - 1.0)
        d = path[min(i + 1, len(path) - 1)][0] - path[max(i - 1, 0)][0]
        side = d.cross(normals[i])
        side = side.normalized() if side.length > 1e-9 else Vector((1.0, 0.0, 0.0))
        w = width * 0.5 * (0.62 + 0.38 * step(0.0, 0.35, t)) * (1.0 - 0.88 * step(0.45, 1.0, t))
        th = thick * (1.0 - 0.75 * step(0.5, 1.0, t))
        left, right = q - side * w - normals[i] * th, q + side * w - normals[i] * th
        line = [vert(to_head(v3), "Head") for v3 in (left, q, right, q - normals[i] * th * 1.25)]
        for k, v3 in enumerate(line):
            strand_uv[v3] = ((seed * 0.37 % 1.0) + (0.0, 0.5, 1.0, 0.5)[k] * width * s * UV_DENSITY,
                             (seed * 0.61 % 1.0) + t * length * s * UV_DENSITY)
            shade_of[v3] = (0.72, 1.08, 0.72, 0.60)[k] * (0.78 + 0.22 * step(0.0, 0.5, t))
        rows.append((line, q, normals[i]))
    for i, ((l0, q0, n0), (l1, q1, n1)) in enumerate(zip(rows, rows[1:])):
        side = (q1 - q0).cross(n0)
        face([l0[0], l0[1], l1[1], l1[0]], material, n0 - side * 2.0)
        face([l0[1], l0[2], l1[2], l1[1]], material, n0 + side * 2.0)
        if i < under:
            continue
        face([l0[2], l0[3], l1[3], l1[2]], material, -n0 + side)
        face([l0[3], l0[0], l1[0], l1[3]], material, -n0 - side)


def nq_free(q, hang):
    return q.y - 0.12 < hang


def comb(whorl, down=0.0, back=0.0, side=0.0):
    """A combing direction: away from the whorl, plus a pull down, back and to one side."""
    def flow(q):
        away = q - Vector(whorl)
        away = away.normalized() if away.length > 1e-6 else Vector((0.0, 0.0, 1.0))
        return away + Vector((side, -down, back))
    return flow


def smooth_cap(edge, material, k=1.022, k_top=1.050, out=0.0005, sides=40, rows=8, rip=0.0004, rip_n=9, **more):
    more.setdefault("dome", 0.0200)                  # a round crown: without it the last rows end in a point
    hair_cap(edge, material, k=k, k_top=k_top, out=out, sides=sides, rows=max(rows, 13), rip=rip, rip_n=rip_n, **more)


# 0 — a short cut with a side parting: the sides and the back lie down, the top is combed over from the parting
_SHORT_EDGE = hairline_curve([(0.00, 0.0190), (0.40, 0.0186), (0.72, 0.0172), (0.95, 0.0142), (1.12, 0.0090),
                              (1.26, 0.0010), (1.40, 0.0008), (1.50, 0.0066), (1.72, 0.0066), (1.95, 0.0010),
                              (2.30, -0.0100), (math.pi, -0.0128)])
smooth_cap(_SHORT_EDGE, HAIR_SHORT, shade=0.72)


def _short_flow(q):
    side = comb((0.0, 1.10, 0.30), down=0.9, back=0.25)(q)
    top = Vector((1.0, 0.15, -0.35 if q.z > -0.45 else 0.35))
    if q.x < -0.36:
        top = Vector((-0.8, -0.6, 0.25))
    w = step(0.55, 0.85, q.y) * (1.0 - step(0.25, 0.65, q.z))
    return side.normalized() * (1.0 - w) + top.normalized() * w


for _i, _q in enumerate(scalp_roots(125, _SHORT_EDGE, seed=3)):
    _top = step(0.6, 0.95, _q.y)
    hair_strand(HAIR_SHORT, _q, _short_flow, 0.46 + 0.16 * _top, 0.20, (0.02, 0.075 + 0.075 * _top, 0.045), seed=_i,
                edge=_SHORT_EDGE, over=0.02)

# 1 — long: a centre parting, the hair falling behind the ears and over the collar
_LONG_EDGE = hairline_curve([(0.00, 0.0205), (0.30, 0.0192), (0.62, 0.0165), (0.90, 0.0125), (1.12, 0.0060),
                             (1.30, -0.0030), (1.60, -0.0060), (1.95, -0.0150), (2.40, -0.0230), (math.pi, -0.0250)])
smooth_cap(_LONG_EDGE, HAIR_LONG, k=1.030, k_top=1.065, shade=0.72)


def _long_flow(q):
    sx = 1.0 if q.x >= 0.0 else -1.0
    top = Vector((sx * 1.0, -0.12, 0.30))
    front = step(-0.10, -0.45, q.z)
    fall = Vector((sx * (0.10 + 0.9 * front), -1.0 + 0.4 * front, (0.15 if q.z < 0.35 else 0.0) + 0.75 * front))
    w = step(0.95, 0.70, q.y)
    return top * (1.0 - w) + fall * w


for _i, _q in enumerate(scalp_roots(118, _LONG_EDGE, seed=11)):
    _reach = _q.y + 1.55 + 0.25 * _jitter(_i, 2) - (0.35 if _q.z < -0.2 else 0.0)
    hair_strand(HAIR_LONG, _q, _long_flow, max(0.6, _reach * 1.05), 0.29, (0.02, 0.13, 0.10), segments=6, seed=_i, under=3,
                hang=-0.55, thick=0.06, droop=0.10, ear=0.15)
for _i in range(34):                      # the first row, tucked back from the forehead to either side of the parting
    _a = -1.10 + 2.20 * _i / 33.0
    _q = Vector((math.sin(_a) * 0.8, _LONG_EDGE(_a) / s + 0.03 + 0.16 * (_i % 2), -math.cos(_a) * 0.9))
    hair_strand(HAIR_LONG, _q, _long_flow, 1.5, 0.21, (0.0, 0.115, 0.10), segments=6, seed=400 + _i, under=3, hang=-0.55, thick=0.05,
                droop=0.10, ear=0.15)

for _i in range(15):                      # the curtain over the nape and the collar
    _a = math.pi + (_i - 7) * 0.185
    _w = 1.0 - abs(_i - 7) / 9.0
    _path = [Vector((math.sin(_a) * _rx, _y, -math.cos(_a) * _rz + 0.02)) for _y, _rx, _rz in (
        (0.16, 0.80, 0.90), (-0.20, 0.86, 0.93), (-0.60, 0.80, 0.86), (-1.00, 0.76, 0.80),
        (-1.42 - 0.20 * _w - 0.12 * _jitter(_i, 41), 0.78, 0.84))]
    loft([(to_head(q), r_ * s, 1.0, 1.0) for q, r_ in zip(_path, (0.07, 0.115, 0.115, 0.095, 0.012))], HAIR_LONG, "Head",
         sides=6, cap=(False, True))

# 2 — a flat cap with a peak: the crown stands off the skull, the hairline sits low over the forehead and comes
# down behind the ear, and a curved visor projects from the front with a rounded nose and a top button.
hair_cap(hairline(0.0172, 0.0125, 0.0062, -0.0105), HAIR_CAP, k=1.095, k_top=1.165, sides=36, rows=9, comb=0.0)
_hx_c, _hz_c, _zc_c = skull_at_widest(0.0172)
hood([(h0 + 0.0172, _hx_c * 1.078, _hz_c * 1.078, _zc_c),      # root under the cap's front edge
      (h0 + 0.0168, _hx_c * 1.150, _hz_c * 1.42, _zc_c),       # the peak running forward
      (h0 + 0.0160, _hx_c * 1.10, _hz_c * 1.64, _zc_c),        # its nose
      (h0 + 0.0155, _hx_c * 0.95, _hz_c * 1.60, _zc_c)], HAIR_CAP, "Head", t0=-0.92, t1=0.92, sides=20,
     crown=False)
sphere((0.0, h0 + 0.0352, 0.0016), 0.0022, HAIR_CAP, "Head", rings=3, sides=8)      # the button

# 3 — a buzz cut: a cap a breath off the scalp with a natural hairline and sideburns
_BUZZ_EDGE = hairline_curve([(0.00, 0.0182), (0.42, 0.0180), (0.74, 0.0172), (0.96, 0.0140), (1.12, 0.0086),
                             (1.26, 0.0008), (1.40, 0.0006), (1.50, 0.0066), (1.74, 0.0066), (1.98, 0.0010),
                             (2.32, -0.0110), (math.pi, -0.0150)])
smooth_cap(_BUZZ_EDGE, HAIR_BUZZ, k=1.016, k_top=1.042, out=0.0004, top=0.0352, sides=52, rows=12, clearance=0.0005)

# 4 — an afro: one round mass of curls, its surface broken into rounded clumps
_AFRO_EDGE = hairline_curve([(0.00, 0.0180), (0.50, 0.0172), (0.90, 0.0140), (1.15, 0.0070), (1.34, 0.0000),
                             (1.50, 0.0040), (1.80, 0.0010), (2.30, -0.0130), (math.pi, -0.0150)])
_curls = [Vector((math.sqrt(1.0 - _u * _u) * math.sin(_i * 2.399963), _u, -math.sqrt(1.0 - _u * _u) * math.cos(_i * 2.399963)))
          for _i, _u in ((_i, 1.0 - (_i + 0.5) / 150.0 * 1.75) for _i in range(150))]


def _afro_point(a, t):
    y0 = _AFRO_EDGE(a) / s
    base, _n = scalp(Vector((math.sin(a) * 0.8, y0, -math.cos(a) * 0.9)))
    low = (base - SCALP_C).normalized()
    phi0 = math.acos(max(-1.0, min(1.0, low.y)))
    phi = phi0 * (1.0 - t)
    d = Vector((math.sin(a) * math.sin(phi), math.cos(phi), -math.cos(a) * math.sin(phi)))
    near = max(d.dot(c) for c in _curls)
    lump = 0.095 * max(0.0, 1.0 - (math.acos(min(1.0, near)) / 0.17) ** 2)
    r0 = (base - SCALP_C).length
    puff = step(0.0, 0.16, t)
    r = (r0 - 0.02) * (1.0 - puff) + (1.20 + lump) * puff
    if t > 0.0:
        r = max(r, (scalp(SCALP_C + d)[0] - SCALP_C).length + 0.04)
    return SCALP_C + d * r, 0.62 + 0.38 * lump / 0.095


_rows = []
for _r in range(17):
    _line = []
    for _c in range(52):
        _q, _shade = _afro_point(-math.pi + 2.0 * math.pi * (_c + 0.5 * (_r % 2)) / 52.0, (_r / 16.5) ** 0.9)
        _v = vert(to_head(_q), "Head")
        shade_of[_v] = _shade
        _line.append((_q, _v))
    _rows.append(_line)
grid_faces([[to_head(q) for q, _v in line] for line in _rows], [[v for _q, v in line] for line in _rows],
           lambda r, c: HAIR_AFRO)
_v = vert(to_head(SCALP_C + Vector((0.0, 1.28, 0.0))), "Head")
for _c in range(52):
    face([_v, _rows[-1][_c][1], _rows[-1][(_c + 1) % 52][1]], HAIR_AFRO, Vector((0.0, 1.0, 0.0)))

# 5 — a ponytail: the hair combed back from the hairline to a tie at the back of the crown, and the tail
_TAIL_EDGE = hairline_curve([(0.00, 0.0205), (0.40, 0.0200), (0.72, 0.0178), (0.98, 0.0140), (1.15, 0.0085),
                             (1.28, 0.0030), (1.42, 0.0040), (1.55, 0.0068), (1.80, 0.0050), (2.10, -0.0050),
                             (2.50, -0.0130), (math.pi, -0.0140)])
smooth_cap(_TAIL_EDGE, HAIR_TAIL, k=1.022, k_top=1.048, shade=0.75)
_TIE = Vector((0.0, 0.36, 1.02))


def _tail_flow(q):
    return (_TIE - q).normalized()


for _i, _q in enumerate(scalp_roots(115, _TAIL_EDGE, seed=17)):
    _far = (_TIE - _q).length
    if _far > 0.30:
        hair_strand(HAIR_TAIL, _q, _tail_flow, min(0.75, _far), 0.17, (0.01, 0.060, 0.040), seed=_i, thick=0.045)
for _i in range(30):                      # the hairline's own row, so the edge is combed hair and not a cut
    _a = -1.15 + 2.30 * _i / 29.0
    _q = Vector((math.sin(_a) * 0.8, _TAIL_EDGE(_a) / s + 0.01, -math.cos(_a) * 0.9))
    hair_strand(HAIR_TAIL, _q, _tail_flow, 0.60, 0.15, (0.0, 0.055, 0.04), seed=200 + _i, thick=0.045)
loft([(to_head(_TIE + Vector((0.0, 0.10, -0.06))), 0.0048), (to_head(_TIE + Vector((0.0, 0.03, 0.04))), 0.0062),
      (to_head(_TIE + Vector((0.0, -0.05, 0.12))), 0.0052)], HAIR_TAIL, "Head", sides=12, cap=True)
for _i in range(17):
    _th = _i * 2.399963
    _rad = 0.030 * math.sqrt(_i + 0.4)
    _sx, _sz = math.cos(_th) * _rad, math.sin(_th) * _rad
    _ln = 1.25 - 0.25 * _jitter(_i, 31)
    _path = [_TIE + Vector((_sx * 0.7, -0.02, 0.09 + _sz * 0.6)), _TIE + Vector((_sx * 1.3, -0.22, 0.20 + _sz)),
             _TIE + Vector((_sx * 1.5, -0.50, 0.23 + _sz)), _TIE + Vector((_sx * 1.4, -0.80, 0.17 + _sz)),
             _TIE + Vector((_sx * 1.0, -_ln, 0.08 + _sz * 0.7))]
    loft([(to_head(q), r * s) for q, r in zip(_path, (0.045, 0.062, 0.060, 0.045, 0.008))], HAIR_TAIL, "Head", sides=6,
         cap=(False, True))

# 6 — a mohawk: shaved sides and a crest of overlapping blades from the forehead over the crown to the nape


def _crest_blade(i, along, off):
    """One spike: `along` is the angle over the head from the front (0) to the nape."""
    root = Vector((off, 0.25 + math.sin(along) * 0.9, 0.03 - math.cos(along) * 0.95))
    at, n = scalp(root)
    n = Vector((off * 2.2, n.y, n.z)).normalized()
    lean = Vector((0.0, 0.10, 0.55)) if along < 2.2 else Vector((0.0, 0.25, 0.30))
    height = 0.60 * (0.62 + 0.38 * math.sin(max(0.0, min(math.pi, (along - 0.25) * 1.15)))) * (0.80 + 0.4 * _jitter(i, 7))
    rows = []
    for k in range(5):
        t = k / 4.0
        c = at - n * 0.03 + (n + lean * 0.40 * t).normalized() * height * t
        w, d = 0.085 * (1.0 - t ** 1.6) + 0.003, 0.150 * (1.0 - t ** 1.4) + 0.003
        fwd = Vector((0.0, -n.z, n.y)).normalized()
        line = [c + fwd * d, c + Vector((w, 0.0, 0.0)), c - fwd * d, c - Vector((w, 0.0, 0.0))]
        vs = [vert(to_head(q), "Head") for q in line]
        for j, v3 in enumerate(vs):
            shade_of[v3] = 0.55 + 0.45 * step(0.0, 0.55, t)
            strand_uv[v3] = (i * 0.37 + j * 0.03, i * 0.61 + t * height * s * UV_DENSITY)
        rows.append((line, vs, c))
    for (l0, v0, c0), (l1, v1, c1) in zip(rows, rows[1:]):
        for j in range(4):
            m = (j + 1) % 4
            face([v0[j], v0[m], v1[m], v1[j]], HAIR_MOHAWK, (l0[j] + l0[m]) * 0.5 - c0)


for _i in range(46):
    _crest_blade(_i, 0.38 + 2.42 * _i / 45.0, (-0.035, 0.030, -0.010, 0.040)[_i % 4])

# 7 — a knitted watch cap: a ribbed dome over a turned-up cuff
_BEANIE_EDGE = hairline(0.0178, 0.0120, 0.0064, -0.0110, temple_a=1.00, side_a=1.50)
hair_cap(_BEANIE_EDGE, HAIR_BEANIE, k=1.075, k_top=1.150, top=0.0372, sides=64, rows=8, comb=0.012, comb_n=21)
_cuff = []
for _t, _out in ((-0.0030, 1.060), (-0.0034, 1.125), (0.0010, 1.150), (0.0056, 1.150), (0.0074, 1.120), (0.0070, 1.060)):
    _line = []
    for _c in range(64):
        _a = -math.pi + 2.0 * math.pi * _c / 64.0
        _y = _BEANIE_EDGE(_a) + _t
        _hx, _hz, _zc = skull_at_widest(_y)
        _k = _out * (1.0 + (0.012 if _c % 2 else -0.012) * (1.0 if _out > 1.10 else 0.0))
        _line.append(Vector((math.sin(_a) * (_hx * _k + 0.0006), h0 + _y, _zc - math.cos(_a) * (_hz * _k + 0.0006))))
    _cuff.append(_line)
_cuff_vs = [[vert(q, "Head") for q in line] for line in _cuff]
for _r, _line in enumerate(_cuff_vs):
    for _c, _v in enumerate(_line):
        shade_of[_v] = 1.0 if _c % 2 else 0.74
grid_faces(_cuff, _cuff_vs, lambda r, c: HAIR_BEANIE)

# 8 — a mop: heavy straight hair from a whorl at the crown, a fringe over the forehead and the ears covered
_MOP_EDGE = hairline_curve([(0.00, 0.0168), (0.50, 0.0162), (0.90, 0.0110), (1.15, 0.0030), (1.35, -0.0060),
                            (1.80, -0.0100), (2.30, -0.0180), (math.pi, -0.0200)])
smooth_cap(_MOP_EDGE, HAIR_MOP, k=1.045, k_top=1.090, shade=0.70)
_mop_flow = comb((0.06, 1.12, 0.22), down=0.55, side=0.10)
for _i, _q in enumerate(scalp_roots(135, _MOP_EDGE, seed=23)):
    hair_strand(HAIR_MOP, _q, _mop_flow, 0.80, 0.23, (0.03, 0.15, 0.105), segments=5, seed=_i, under=3, edge=_MOP_EDGE,
                over=0.03, thick=0.065, ear=0.13)

# 9 — the hero's cut: cropped to a few millimetres, the hairline climbed at the temples (the man of GTA2's cover; turn 1058 had
# given him a tousled crop, turn 1072 took it back)
_RECEDE_EDGE = hairline_curve([(0.00, 0.0190), (0.26, 0.0195), (0.50, 0.0217), (0.74, 0.0228), (0.94, 0.0198),
                               (1.10, 0.0126), (1.24, 0.0018), (1.40, 0.0006), (1.50, 0.0066), (1.74, 0.0064),
                               (1.98, 0.0010), (2.32, -0.0110), (math.pi, -0.0150)])
smooth_cap(_RECEDE_EDGE, HAIR_RECEDE, k=1.014, k_top=1.045, out=0.0008, top=0.0349, sides=52, rows=16, clearance=0.0008,
           shade=0.80, dome=0.0200)


def _recede_flow(q):
    w = max(step(0.45, 0.85, q.y), step(-0.30, -0.55, q.z) * step(0.30, 0.50, q.y))
    return Vector((0.10 * q.x, -1.0, 0.45)) * (1.0 - w) + Vector((0.35 * q.x, 0.05, 1.0)) * w


for _i, _q in enumerate(scalp_roots(420, _RECEDE_EDGE, margin=0.02, seed=29)):
    _top = step(0.55, 0.9, _q.y)
    hair_strand(HAIR_RECEDE, _q, _recede_flow, 0.14 + 0.05 * _top, 0.070, (0.0, 0.018 + 0.016 * _top, 0.012), segments=2,
                seed=_i, edge=_RECEDE_EDGE, over=0.0, thick=0.022)
for _i in range(84):
    _a = -1.90 + 3.80 * _i / 83.0
    _r = Vector((math.sin(_a) * 0.8, _RECEDE_EDGE(_a) / s - 0.010 + 0.022 * _jitter(_i, 3), -math.cos(_a) * 0.9))
    hair_strand(HAIR_RECEDE, _r, lambda q: Vector((0.0, 1.0, 0.35)), 0.11 if abs(_a) < 0.95 else 0.07, 0.048,
                (-0.004, 0.016, 0.010), segments=2, seed=300 + _i, thick=0.016)

# 10 — the hero's with the jacket (turn 1072, the man of GTA III): full and swept over from a side parting, standing up a little
# along the forehead, with sideburns down to the lobe of the ear
_SWEPT_EDGE = hairline_curve([(0.00, 0.0196), (0.40, 0.0200), (0.72, 0.0194), (0.90, 0.0168), (1.05, 0.0112),
                              (1.18, -0.0010), (1.25, -0.0105), (1.36, -0.0118), (1.43, -0.0040), (1.50, 0.0066),
                              (1.74, 0.0066), (1.98, 0.0005), (2.32, -0.0130), (math.pi, -0.0165)])
smooth_cap(_SWEPT_EDGE, HAIR_SWEPT, k=1.010, k_top=1.085, out=0.0005, top=0.0368, sides=96, rows=12, clearance=0.0005, shade=0.72)


def _swept_flow(q):
    side = comb((0.0, 1.10, 0.30), down=1.0, back=0.35)(q)
    top = Vector((1.0, 0.25 + 0.75 * step(-0.35, -0.60, q.z), 0.30 if q.z < -0.30 else 0.65))
    if q.x < -0.42 and q.z > -0.45:                      # the short side of the parting
        top = Vector((-0.7, -0.5, 0.6))
    w = step(0.52, 0.82, q.y) * (1.0 - step(0.35, 0.75, q.z))
    return side.normalized() * (1.0 - w) + top.normalized() * w


for _i, _q in enumerate(scalp_roots(300, _SWEPT_EDGE, margin=0.05, seed=37)):
    _top = step(0.55, 0.92, _q.y)
    _fore = _top * step(0.05, -0.55, _q.z)
    hair_strand(HAIR_SWEPT, _q, _swept_flow, 0.24 + 0.24 * _top, 0.105 + 0.035 * _top,
                (0.0, 0.018 + 0.075 * _top + 0.050 * _fore, 0.016 + 0.050 * _top), segments=4, seed=_i, edge=_SWEPT_EDGE,
                over=0.0, thick=0.030)
for _i in range(60):                     # the quiff: a front row swept up and over
    _a = -0.80 + 1.60 * _i / 59.0
    _r = Vector((math.sin(_a) * 0.8, _SWEPT_EDGE(_a) / s + 0.035 + 0.030 * _jitter(_i, 3), -math.cos(_a) * 0.9))
    hair_strand(HAIR_SWEPT, _r, lambda q: Vector((0.75, 0.9, 0.35)), 0.34, 0.090, (0.012, 0.085, 0.060), segments=4, seed=500 + _i,
                thick=0.030)
for _i in range(44):                     # the sideburns
    _sx = 1.0 if _i % 2 else -1.0
    _a = 1.24 + 0.14 * _jitter(_i, 7)
    _y = 0.10 - 0.42 * (_i // 2) / 21.0
    hair_strand(HAIR_SWEPT, Vector((_sx * math.sin(_a) * 0.8, _y, -math.cos(_a) * 0.9)), lambda q: Vector((0.0, -1.0, 0.10)), 0.12, 0.055,
                (0.0, 0.020, 0.006), segments=2, seed=700 + _i, thick=0.016)

# ---- the beards ------------------------------------------------------------------------------------------------
# Facial hair, one material per style and face (ped_beard_1_f0..7 a moustache, 2 a goatee, 3 a full beard, 4 a
# five o'clock shadow; 0 is clean-shaven). A beard is the face's own grid again, raised by `beard_depth`: positive
# inside the beard's outline, negative outside it, so the hair rises out of the skin along the outline instead of
# ending in a cut edge. The renderer takes the colour from the hair slot, and mixes ped_beard_4 towards the skin.


def beard_depth(style, face_id, x, y, a):
    """How far the beard stands off the skin at a point of the face (skull radii)."""
    mouth = FACE_TRAITS[face_id]["mouth"]
    ax, aa = abs(x), abs(a)
    # the lips stay free
    lips = (math.sqrt((ax / (mouth * 1.04)) ** 2.0 + ((y - SEAM_Y) / (0.078 if y > SEAM_Y else 0.098)) ** 2) - 1.0) * 0.09
    base = 0.17 + (-0.362 - 0.17) * FACE_TRAITS[face_id]["nose_len"]
    if style == 1:
        d = min(base - 0.010 - 0.13 * max(0.0, ax - 0.10) - y, y - (SEAM_Y + 0.045 - 0.14 * (ax / mouth) ** 3),
                mouth * 1.22 - ax)
        return max(-0.10, min(0.042, 0.95 * min(d, lips + 0.012)))
    if style == 2:
        d = min(base - 0.010 - 0.30 * max(0.0, ax - 0.15) - y, mouth * 1.30 - 0.10 * step(-0.70, -0.95, y) - ax, lips)
        return max(-0.10, min(0.055, 0.95 * d))
    marks = ((0.0, base - 0.012), (0.20, base - 0.020), (0.42, -0.440), (0.62, -0.400), (0.85, -0.290), (1.05, -0.130),
             (1.18, 0.030), (1.27, 0.200), (1.60, 0.250))
    top = marks[-1][1]
    for (a0, y0), (a1, y1) in zip(marks, marks[1:]):
        if aa <= a1:
            top = y0 + (y1 - y0) * step(a0, a1, aa)
            break
    back = (1.43 + 0.35 * step(-0.25, -0.75, y) - aa) * 0.7
    d = min(top - y, back, lips, (0.17 - y) * 0.6)
    if style == 4:
        return d
    return max(-0.10, min(0.050 + 0.030 * bell(y, -0.85, 0.25), 0.80 * d))


def build_beard(style, face_id):
    material = MATERIALS.index("ped_beard_%d_f%d" % (style, face_id))
    points, normals = FACE_GRIDS[face_id]
    count = len(FACE_COLUMNS)
    last = 1 + FACE_ROWS.index(0.200)
    depth, raised, dark = [], [], {}
    for r in range(last):
        dl, pl = [], []
        for c in range(count):
            q, n = points[r][c], normals[r][c]
            a = FACE_COLUMNS[c]
            d = beard_depth(style, face_id, q.x / s, (q.y - h0) / s, a)
            dark.setdefault(r, []).append(1.0 - 0.38 * step(-0.030, 0.210, d) * (0.90 + 0.10 * _jitter(r * 53 + c, 4)))
            if style == 4:
                d = max(-0.10, min(0.0050, 0.35 * (d + 0.012)))
            if d > 0.02:         # uneven like hair, not a moulded shell
                d *= 0.86 + 0.28 * _jitter(r * 53 + c, style)
            dl.append(d)
            # (stubble never dips under the skin: its edge cut the cheek in a ragged line from the ear to the mouth;
            # it ends where its shade has faded to the skin's instead)
            pl.append(q + n * ((max(0.0042, d) if style == 4 else d) * s))
        depth.append(dl)
        raised.append(pl)
    vs = {}

    def node(r, c):
        if (r, c) not in vs:
            v = bm.verts.new(to_blender(raised[r][c]))
            vert_weights[v] = {"Head": 1.0}
            # stubble is the skin's colour under a shade that fades out at its edge
            shade_of[v] = dark[r][c] if style == 4 else 0.70 + 0.30 * step(0.0, 0.035, depth[r][c])
            vs[(r, c)] = v
        return vs[(r, c)]

    for r in range(last - 1):
        for c in range(count):
            j = (c + 1) % count
            cell = ((r, c), (r, j), (r + 1, j), (r + 1, c))
            if max(depth[k][m] for k, m in cell) <= 0.0:
                continue
            quad = [raised[k][m] for k, m in cell]
            n = (quad[3] - quad[0]).cross(quad[1] - quad[0]) + (quad[1] - quad[2]).cross(quad[3] - quad[2])
            face([node(k, m) for k, m in cell], material, n)
    under = [c for c in range(count) if depth[0][c] > 0.0]
    if under:
        mid = sum((raised[0][c] for c in range(count)), Vector((0.0, 0.0, 0.0))) / count
        centre = bm.verts.new(to_blender(mid - Vector((0.0, 0.0010, 0.0))))
        vert_weights[centre] = {"Head": 1.0}
        for c in under:
            j = (c + 1) % count
            if depth[0][j] > 0.0:
                face([centre, node(0, c), node(0, j)], material, Vector((0.0, -1.0, 0.0)))


for _fi in range(len(FACE_TABLES)):
    for _style in (1, 2, 3, 4):
        build_beard(_style, _fi)

# ---- the helmet (the police and army looks) ----------------------------------------------------------------------
# A steel-pot helmet: a dome from above the brows round the temples and the nape to the crown, standing further off
# the head than any hair, with a turned rim flaring at its edge and a short peak over the brow. Its own material
# (ped_helmet) is the look's layer — the renderer draws it only for the looks that wear one and then leaves the hair
# styles out (models3d_draw.cpp, kPedHelmet) — and its colour is the helmet slot (8: the shirt in dark leather on
# a sampled look, the uniform's navy on the blue police).
HELMET_EDGE = hairline(0.0128, 0.0052, -0.0125, -0.0165, front_a=0.50, temple_a=0.86, side_a=1.30)
HELMET_TOP = 0.0412
# (t along the dome, section scale, metres off the skull): t < 0 is the rim lip below the edge. A pot helmet is
# widest at the rim and rolls in over the crown.
# Turn 889: the flare was a sun hat's. The rim row stood 11 mm proud of the skull at the sides (1.230) and the
# peak added 14 mm in front, with its 4.2 mm y-drop pulling the front rim down to 7.0 mm above the head joint —
# below the brow (8.8) — so the brows vanished and the profile read as a duckbill. The flare is now 1.18-1.20
# (8.5 mm proud at the sides), the peak is 3.6 mm with no drop, and the front rim sits at 11.15 mm (2.4 mm
# above the brow strip's top).
HELMET_ROWS = ((-0.22, 1.180, 0.0032), (-0.06, 1.200, 0.0040), (0.08, 1.185, 0.0028),
               (0.28, 1.180, 0.0022), (0.45, 1.195, 0.0022), (0.58, 1.195, 0.0022), (0.71, 1.195, 0.0022), (0.83, 1.195, 0.0022),
               (0.93, 1.195, 0.0022), (0.985, 1.195, 0.0022))
HELMET_DOME = 0.45      # from here up the pot is a dome of its own: the skull has a flat top, and a pot along it a knob


def helmet_swell(a, t):
    """How much further the pot stands off (metres): a peak over the brow and a shell over each ear, as in the police
    sketches (ConceptArt-GTA2-Sketch-Cop1..3)."""
    aa = abs(((a + math.pi) % (2.0 * math.pi)) - math.pi)
    low = max(0.0, 1.0 - max(t, 0.0) * 2.5)
    return (0.0066 * max(0.0, math.cos(aa)) ** 4 * low, 0.0040 * math.exp(-((aa - 1.62) / 0.42) ** 2) * low ** 0.7)


def helmet_skull(a, t):
    """(half width, half depth, middle) of what the pot stands on at (a, t), and the dome's share of its reach there."""
    edge = HELMET_EDGE(a)
    hx, hz, zc = skull_at_widest(edge + (HELMET_TOP - edge) * min(max(t, 0.0), HELMET_DOME) + (t * 0.0075 if t < 0.0 else 0.0))
    up = min(max((t - HELMET_DOME) / (1.0 - HELMET_DOME), 0.0), 1.0)
    return hx, hz, zc, math.sqrt(max(1.0 - up ** 2.3, 0.0))


def helmet_section(t):
    """The dome's (section scale, metres off the skull) at dome parameter t, interpolated between HELMET_ROWS."""
    rows = HELMET_ROWS
    if t <= rows[0][0]:
        return rows[0][1], rows[0][2]
    for r0, r1 in zip(rows, rows[1:]):
        if t <= r1[0]:
            k = (t - r0[0]) / (r1[0] - r0[0])
            return r0[1] + (r1[1] - r0[1]) * k, r0[2] + (r1[2] - r0[2]) * k
    return rows[-1][1], rows[-1][2]


def helmet_point_y(a, y, lift=0.0):
    """A point `lift` off the dome at ring angle a (0 = front) and height y above the head joint: a horizontal ring,
    unlike the dome's own rows which follow the rim line. A detail laid on the pot (the goggles, the badge) quotes
    this so it follows the surface the helmet is built from."""
    edge = HELMET_EDGE(a)
    t = (y - edge) / (HELMET_TOP - edge)
    kk, out = helmet_section(t)
    hx, hz, zc, dome = helmet_skull(a, t)
    peak, shell = helmet_swell(a, t)
    out += shell
    return Vector((math.sin(a) * ((hx * kk + out) * dome + lift), h0 + y,
                   zc - math.cos(a) * ((hz * kk + out) * dome + lift) - peak))


def helmet(material, sides=36):
    edge = HELMET_EDGE
    top = HELMET_TOP
    rows = HELMET_ROWS
    ring_vs, ring_pts = [], []
    for t, kk, out in rows:
        pts = []
        for sidx in range(sides):
            a = 2.0 * math.pi * sidx / sides
            y = edge(a) + (top - edge(a)) * max(t, 0.0) + (t * 0.0075 if t < 0.0 else 0.0)
            hx, hz, zc, dome = helmet_skull(a, t)
            peak, shell = helmet_swell(a, t)
            pts.append(Vector((math.sin(a) * (hx * kk + out + shell) * dome, h0 + y,
                               zc - math.cos(a) * (hz * kk + out + shell) * dome - peak)))
        ring_pts.append(pts)
        ring_vs.append([vert(gp, "Head") for gp in pts])
    for r in range(len(rows) - 1):
        for sidx in range(sides):
            j = (sidx + 1) % sides
            quad = [ring_vs[r][sidx], ring_vs[r][j], ring_vs[r + 1][j], ring_vs[r + 1][sidx]]
            pts = [ring_pts[r][sidx], ring_pts[r][j], ring_pts[r + 1][j], ring_pts[r + 1][sidx]]
            centre = (pts[0] + pts[1] + pts[2] + pts[3]) * 0.25
            zc = skull_at_widest(centre.y - h0)[2]
            face(quad, material, centre - Vector((0.0, centre.y, zc)))
    # The rim's underside: a ring closing the lip in to the skull, so the helmet is not two skins with a gap under
    # the edge when a body is looked at from below.
    inner = []
    for sidx in range(sides):
        a = 2.0 * math.pi * sidx / sides
        y = edge(a) - 0.0012
        hx, hz, zc = skull_at_widest(y)
        inner.append(vert(Vector((math.sin(a) * (hx * 1.02), h0 + y, zc - math.cos(a) * (hz * 1.02))), "Head"))
    for sidx in range(sides):
        j = (sidx + 1) % sides
        face([ring_vs[0][sidx], inner[sidx], inner[j], ring_vs[0][j]], material,
             Vector((ring_pts[0][sidx].x, -1.0, ring_pts[0][sidx].z)))
    top_pts = ring_pts[-1]
    cz = sum(p.z for p in top_pts) / len(top_pts)
    centre = vert(Vector((0.0, h0 + top + 0.0003, cz)), "Head")
    for sidx in range(sides):
        j = (sidx + 1) % sides
        face([centre, ring_vs[-1][sidx], ring_vs[-1][j]], material, Vector((0.0, 1.0, 0.0)))


helmet(MATERIALS.index("ped_helmet"))

HELMET_VISOR = MATERIALS.index("ped_helmet_visor")
HELMET_BADGE = MATERIALS.index("ped_helmet_badge")


def helmet_lens(material, a0, a1, y0, y1, lift, bulge, stations):
    """A lens laid across the front of the dome between angles a0..a1 and heights y0..y1: its top and bottom edges
    sit on the surface and its middle stands `lift` proud with a crown `bulge` (the goggles band, the badge)."""
    ym = (y0 + y1) * 0.5
    rows = []
    for i in range(stations):
        a = a0 + (a1 - a0) * i / (stations - 1)
        rows.append([vert(helmet_point_y(a, y0, 0.0002), "Head"),
                     vert(helmet_point_y(a, ym, lift + bulge), "Head"),
                     vert(helmet_point_y(a, y1, 0.0002), "Head")])
    for i in range(stations - 1):
        a_mid = a0 + (a1 - a0) * (i + 0.5) / (stations - 1)
        n = Vector((math.sin(a_mid), 0.0, -math.cos(a_mid)))
        face([rows[i][0], rows[i][1], rows[i + 1][1], rows[i + 1][0]], material, n)
        face([rows[i][1], rows[i][2], rows[i + 1][2], rows[i + 1][1]], material, n)
    for ring, a, sign in ((rows[0], a0, -1.0), (rows[-1], a1, 1.0)):
        face([ring[0], ring[1], ring[2]], material, Vector((math.cos(a), 0.0, math.sin(a))) * sign)


HELMET_GLASS = MATERIALS.index("ped_helmet_glass")


def goggle(side, centre=0.43, wide=0.335, tall=0.0050, y0=0.0212, sides=26):
    """One eye of the goggles pushed up on the pot: a glass in a thick padded frame. Rings about its middle, each
    (share of the opening, metres off the pot, material of the band up to it)."""
    rings = ((0.55, 0.0036, HELMET_GLASS), (1.00, 0.0030, HELMET_GLASS), (1.03, 0.0056, HELMET_VISOR),
             (1.20, 0.0060, HELMET_VISOR), (1.36, 0.0042, HELMET_VISOR), (1.42, 0.0002, HELMET_VISOR))

    def at(share, th, lift):
        c, s = math.cos(th), math.sin(th)
        round_ = (abs(c) ** 3.0 + abs(s) ** 3.0) ** (-1.0 / 3.0)
        frame = max(0.0, share - 1.0)       # the frame is as thick above the glass as beside it
        a = side * centre + c * round_ * (wide * min(share, 1.0) + frame * 0.235)
        return helmet_point_y(a, y0 + s * round_ * (tall * min(share, 1.0) + frame * 0.0056), lift), a

    middle, a_mid = at(0.0, 0.0, 0.0037)
    hub, last = vert(middle, "Head"), None
    out = Vector((math.sin(a_mid), 0.15, -math.cos(a_mid)))
    for n, (share, lift, material) in enumerate(rings):
        pts = [at(share, 2.0 * math.pi * k / sides, lift)[0] for k in range(sides)]
        ring = [vert(p, "Head") for p in pts]
        for k in range(sides):
            j = (k + 1) % sides
            if last is None:
                face([hub, ring[k], ring[j]], material, out)
            else:
                # the wall round the glass looks inwards, the frame's outer slope outwards
                away = ((pts[k] + pts[j]) * 0.5 - middle).normalized()
                face([last[k], last[j], ring[j], ring[k]], material,
                     out if n in (1, 3) else (-away if n == 2 else away + out * (1.0 if n == 4 else 0.3)))
        last = ring


# The goggles, their strap and the shield badge of the police helmet (ConceptArt-GTA2-Sketch-Cop1/2/3, the SWAT3
# close-up, the Police Chase and ElectroGun renders).
goggle(-1.0)
goggle(1.0)
helmet_lens(HELMET_GLASS, 0.88, 2.0 * math.pi - 0.88, 0.0180, 0.0235, 0.0009, 0.0002, 41)
helmet_lens(HELMET_BADGE, -0.15, 0.15, 0.0292, 0.0345, 0.0005, 0.0008, 7)

# The belt: a band at the waistband, and only just proud of the shirt above it and the trousers below it. Its buckle
# is the one piece of brass on the figure. The belt itself is the gear colour, not the hair's (the belt used to be
# built in the hair material, so a dark-haired ped had a brown belt and a redhead a rust one).
# The belt rides the waistband, 2.2 mm proud of the trousers at both its rings (before, its rings were narrower
# than the trousers and it sat inside them, barely peeking out at one height).
def belt_ring(y, slack=0.0022):
    hx, hz = pants_section(y)
    return (hx + slack, y, hz + slack)


# Turn 820: the belt's top edge sits at the waistband's own top edge (+0.0225, was +0.019). The waistband stood
# 2.4 mm proud of the shirt and its top edge rolled in 3 mm ABOVE the belt, so a band of trouser fabric showed
# between the belt and the jacket's hem (the jacket's hem is 4.2 mm off the shirt: it clears the waistband only
# above +0.0205) — visible from behind as a light line at the waist, widening as the jacket lifts in a run.
# its rings sit on the waistband's own knots (+0.008, +0.020, +0.022): a single span from +0.006 to the top was a
# straight cone while the waistband profile bulges between its knots, and the waistband came through the belt in
# blue wedges (the belt is exactly 2.2 mm outside the trousers ring for ring)
body([belt_ring(pelvis[1] + 0.0100, 0.0002), belt_ring(pelvis[1] + 0.0104, 0.0022), belt_ring(pelvis[1] + 0.012, 0.0026), belt_ring(pelvis[1] + 0.020),
      belt_ring(pelvis[1] + 0.022), belt_ring(pelvis[1] + 0.0236)], BELT, torso_weights, sides=24, cap=False)
_belt_z = pants_section(pelvis[1] + 0.017)[1] + 0.0022
box((0.0, pelvis[1] + 0.017, -(_belt_z * girth + 0.0010)), (0.0128, 0.0108, 0.0034), BUCKLE,
    torso_weights(pelvis[1] + 0.017))
# POUCH_ANCHOR

# ---- the clothes ------------------------------------------------------------------------------------------------
# What makes a pedestrian read as dressed rather than as a lofted mannequin: a collar standing round the neck and
# open at the throat, a shirt front with a placket and its buttons, a cuff where each sleeve ends, a turned hem on
# the trousers and a sole under each shoe. All of it is a millimetre or two of geometry on top of the body lofts.
# The collar is the hair hood's own arc, reused: rings about the neck from the back round to the throat, open across
# the front, so the neck shows in the opening the way an open collar leaves it.
# The collar stands on the shirt's shoulder shelf and hugs the neck: the old one (radius 0.0318·girth at the base,
# its first ring 2.5 mm under the shelf) flared out over the shoulder and took the whole space the vest's straps
# need beside the neck.
# (built with the other turned collars, further down: turned_collar)
# The crew neck of a T-shirt (a short-sleeve look or the jacket over it): a low round band round the base of the
# neck, where the popped shirt collar would stand — the tee has no collar to pop.
body([(0.0318, torso[1] + 0.0764, 0.0262), (0.0304, torso[1] + 0.0792, 0.0254), (0.0278, torso[1] + 0.0812, 0.0240),
      (0.0252, torso[1] + 0.0814, 0.0226), (0.0232, torso[1] + 0.0796, 0.0210)], COLLAR_CREW, "Chest", sides=24, cap=False)


def seam(points, material, bone, radius=0.00038, shade=0.64):
    """A line of stitching: a thread lying on the cloth, half sunk in it and darker than it."""
    built = loft([(Vector(q), radius) for q in points], material, bone, sides=4, cap=False)
    for f_ in built:
        shade_of.update((v, 0.45 + 0.55 * shade) for v in f_.verts)
        STITCHES.update(f_.verts)
        SHADE_FREE.add(f_)
    return built


def ring_seam(cx, y, radius, depth, material, bone, n=16):
    """A line of stitching round a sleeve or a leg."""
    return seam([(cx + math.cos(2.0 * math.pi * k / n) * radius, y, math.sin(2.0 * math.pi * k / n) * radius * depth)
                 for k in range(n + 1)], material, bone, radius=0.00036, shade=0.66)


def rib_band(rows, material, bone, ribs, centre=(0.0, 0.0), relief=0.0006, dark=0.60):
    """Knitted ribbing: a band of (height, half width, half depth) rings whose surface goes up and down `ribs` times to
    the turn, dark in the grooves."""
    n = 2 * ribs
    grid, pts = [], []
    widest = max(range(len(rows)), key=lambda i: rows[i][1])
    beside = min(widest + 1, len(rows) - 1)
    way = 1.0 if rows[beside][0] > rows[beside - 1][0] else -1.0     # the rows climb on the outside, or go down
    for y, hx, hz in rows:
        line = []
        for k in range(n):
            a, r = 2.0 * math.pi * k / n, -relief if k % 2 else 0.0
            line.append(Vector((centre[0] - math.sin(a) * (hx + r), y, centre[1] - math.cos(a) * (hz + r))))
        pts.append(line)
        grid.append([vert(q, bone) for q in line])
        for k in range(1, n, 2):
            shade_of[grid[-1][k]] = dark
    for i in range(len(rows) - 1):
        for k in range(n):
            j = (k + 1) % n
            c = (pts[i][k] + pts[i][j] + pts[i + 1][j] + pts[i + 1][k]) * 0.25
            radial = Vector((c.x - centre[0], 0.0, c.z - centre[1])).normalized()
            d = (pts[i + 1][k] + pts[i + 1][j] - pts[i][k] - pts[i][j]) * way
            SHADE_FREE.add(face([grid[i][k], grid[i][j], grid[i + 1][j], grid[i + 1][k]], material,
                                radial * d.y - Vector((0.0, 1.0, 0.0)) * d.dot(radial)))


def garment_section(y, slack):
    """(half width, half depth) of an outer garment shell at height y: the shirt's own section with `slack` of air
    above the shirt's hem; below it the trousers' outline (the hips ellipse or the two thighs' sections, whichever
    is wider) with the same slack — a garment that hangs past the waistband wraps the trousers, not the shirt
    (turn 977: the older jacket_section clamped to the shirt's hem ring, so a hip-length shell would have been
    narrower than the hips it hangs over)."""
    if y >= SHIRT_PROFILE[0][0]:
        hx, hz = torso_section(y)
        return hx * girth + slack, hz * girth + slack
    pts = [trouser_section(2.0 * math.pi * i / 48, y) for i in range(48)]
    return max(abs(pt.x) for pt in pts) + slack, max(abs(pt.z) for pt in pts) + slack


_DRAPE_TOP = torso[1] + 0.026
_DRAPE_BOT = pelvis[1] - 0.014


def loose_section(y, slack):
    """(half width, half depth) of a loose garment's shell at height y: the shirt's own section above the chest and
    the trousers' below the hips, and between the two the wider of the body's section and the straight line
    between them. A sweatshirt, a bomber or a coat drapes from the chest to the hips; following the shirt's own
    profile would pinch the shell in at the narrow waist (0.040 against the chest's 0.047 and the hips' 0.053) and
    read as a peplum, and the belt buckle (0.041 forward at the waistband) poked through it."""
    hx, hz = garment_section(y, slack)
    if y >= _DRAPE_TOP or y <= _DRAPE_BOT:
        return hx, hz
    tx, tz = garment_section(_DRAPE_TOP, slack)
    bx, bz = garment_section(_DRAPE_BOT, slack)
    u = (_DRAPE_TOP - y) / (_DRAPE_TOP - _DRAPE_BOT)
    return max(hx, tx + (bx - tx) * u), max(hz, tz + (bz - tz) * u)


def over(materials):
    """The outer surface of what is built so far in these materials, to lay a piece of cloth on."""
    keep = [f for f in bm.faces if f.material_index in materials and f not in BODY_FACES]
    points, index, tris = [], {}, []
    for f in keep:
        tri = []
        for v in f.verts:
            if v not in index:
                index[v] = len(points)
                points.append((v.co.x, v.co.z, -v.co.y))            # game axes
            tri.append(index[v])
        tris.append(tri)
    return BVHTree.FromPolygons(points, tris)


# ---- the tailor's shop ------------------------------------------------------------------------------------------
# Every garment is one piece of cloth, the torso with its sleeves and the hips with their legs (tailor.py): cut with the
# limbs held a little away from the body, then laid onto the rest pose. The renderer colours the sleeves and the
# trouser legs on their own, so a garment is parted along the armhole and under the crotch into materials that share their
# vertices, and the variants of a sleeve (long, short, rolled) are the same cloth cut at another length.
CLOTH_GRID = 0.0042      # metres between the cloth's vertices: fine enough for a fold of 3 mm
ARM_SPREAD = math.radians(40.0)
LEG_SPREAD = math.radians(12.0)
cloth_shade = {}        # BMVert -> how much sky it sees in the cut, where the arm does not cover the flank (bake_shade)
TAILORED = set()        # the faces cut here
_sh, _el, _wr = p("UpperArm.L"), p("ForeArm.L"), p("Hand.L")
SHOULDER_DROP = 0.0150    # the middle of the arm's top under the joint: the shoulder slopes down from the neck to it
SHORT_CUFF_Y = _sh[1] - (_sh[1] - _el[1]) * 0.56
ROLL_Y = _el[1] - (_el[1] - _wr[1]) * 0.24


def drape(lines, marks=(), around_=0.042, limit=0.0024, ridge=0.45):
    """How cloth falls: a function (y, angle) -> depth, negative where it stands up. A line is a furrow (angle, height, angle,
    height, half width, depth) from one point to the other, deepest near its first end — where the cloth hangs from or is
    held — running out towards the second, with a ridge along either side; `around_` is the limb's radius, to measure across
    it. `marks` are creases()'s own, the rings of a bent elbow or knee."""
    rings = creases(marks, limit) if marks else None

    def depth(y, a):
        d = 0.0
        for a0, y0, a1, y1, half, deep in lines:
            da = (a - a0 + math.pi) % (2.0 * math.pi) - math.pi
            px, py = da * around_, y - y0
            lx, ly = (a1 - a0) * around_, y1 - y0
            length = math.hypot(lx, ly)
            t = (px * lx + py * ly) / (length * length)
            if t < -0.35 or t > 1.3:
                continue
            # a slight sag: no fold is a ruled line
            off = abs((px * ly - py * lx) / length + 0.06 * length * math.sin(math.pi * max(0.0, min(1.0, t))))
            if off > 3.6 * half:
                continue
            u = off / half
            fall = step(-0.35, 0.12, t) * (1.0 - step(0.35, 1.3, t))
            d += deep * fall * (math.exp(-u * u) - ridge * math.exp(-((u - 1.9) / 0.75) ** 2))
        d = limit * math.tanh(d / limit)
        return d + (rings(y, a) if rings else 0.0)
    return depth


def lay_out(cloth, rest_of, piece_materials, extra=None, thick=0.0010, turn_in=0.0036, only=None):
    """Turn the finished cut into faces. `rest_of(points, normals)` lays it on the body: (points, normals, weights,
    furrow depth). `piece_materials` maps a piece of the cloth to its material; pieces in `only` are built, the others
    are there for their edges' sake. Open edges are turned in: `thick` of cloth, then `turn_in` back under it.
    `extra(points, rest)` is one more lift off the surface. Returns the armhole lines, as lists of (point, weights)."""
    cloth.finish()
    pts = cloth.points
    nrm = tailor.gradient(cloth.field, pts)
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-9)
    rest, rest_n, weights, deep = rest_of(pts, nrm)
    lift = -deep + (extra(pts, rest) if extra is not None else 0.0)
    rest = rest + rest_n * lift[:, None]
    flat = pts + nrm * lift[:, None]
    # the sky each vertex sees, with the limbs held out
    tree = BVHTree.FromPolygons([tuple(q) for q in flat], cloth.polys)
    fine = tailor.normals(flat, cloth.polys)
    made = {}
    shared = {k for poly, piece in zip(cloth.polys, cloth.piece) if piece == 0 for k in poly}

    def bm_vert(k):
        if k in made:
            return made[k]
        if only is None or k in shared:
            v = vert(Vector(rest[k]), weights[k])
        else:                                       # a variant of a piece already built: its own copy of the points
            v = bm.verts.new(to_blender(Vector(rest[k])))
            vert_weights[v] = dict(weights[k])
        made[k] = v
        if v not in cloth_shade:
            n = Vector(fine[k])
            t1 = n.orthogonal().normalized()
            t2 = n.cross(t1)
            at = Vector(flat[k]) + n * 0.0006
            dark = 0.0
            for x, y, z in CLOTH_RAYS:
                hit = tree.ray_cast(at, t1 * x + t2 * y + n * z, 0.030)
                if hit[0] is not None:
                    dark += 1.0 - hit[3] / 0.030
            cloth_shade[v] = 1.0 - dark / len(CLOTH_RAYS)
            shade_of[v] = 1.0 - 0.30 * max(0.0, min(1.0, float(deep[k]) / 0.0018))
        return v

    rest_fine = tailor.normals(rest, cloth.polys)
    for poly, piece in zip(cloth.polys, cloth.piece):
        if only is not None and piece not in only:
            continue
        TAILORED.add(face([bm_vert(k) for k in poly], piece_materials[piece], Vector(rest_fine[poly].sum(0))))
    # the turned edges
    open_edges = tailor.boundary(cloth.polys)
    inward, edge_of = {}, {}
    ends = {k for (a, b), _i in open_edges for k in (a, b)}
    for poly in cloth.polys:
        middle = rest[poly].mean(0)
        for k in poly:
            if k in ends:
                inward[k] = inward.get(k, 0.0) + (middle - rest[k])
    for k, d in inward.items():
        d = d - rest_fine[k] * (d @ rest_fine[k])
        d = d / max(np.linalg.norm(d), 1e-9)
        a = rest[k] - rest_fine[k] * thick - d * 0.0002
        b = rest[k] - rest_fine[k] * (thick + 0.0003) + d * turn_in
        edge_of[k] = (a, b)
    for (a, b), i in open_edges:
        piece = cloth.piece[i]
        if only is not None and piece not in only:
            continue
        ring = [bm_vert(a), bm_vert(b)]
        for j, dark in ((0, 0.62), (1, 0.45)):
            nxt = [vert(Vector(edge_of[k][j]), weights[k]) for k in (a, b)]
            for v in nxt:
                shade_of.setdefault(v, dark)
                cloth_shade.setdefault(v, 1.0)
            corners = list(dict.fromkeys((ring[0], ring[1], nxt[1], nxt[0])))
            mid = (rest[a] + rest[b]) * 0.5
            out = -(inward[a] + inward[b]) if j == 0 else -(rest_fine[a] + rest_fine[b])
            if len(corners) > 2:
                TAILORED.add(face(corners, piece_materials[piece], Vector(out)))
            ring = nxt
    # where the pieces meet
    lines = []
    for piece in sorted(set(cloth.piece) - {0}):
        other = [q == piece for q in cloth.piece]
        free = {e for e, _i in open_edges}
        inner = [e for e, _i in tailor.boundary(cloth.polys, other) if e not in free]
        lines += [[(Vector(rest[k]), weights[k]) for k in line] for line in tailor.loops(inner)]
    return lines


CLOTH_RAYS = []
for _i in range(22):
    _z = math.sqrt((_i + 0.5) / 22)
    _r, _a = math.sqrt(1.0 - _z * _z), _i * 2.399963
    CLOTH_RAYS.append((_r * math.cos(_a), _r * math.sin(_a), _z))


def four(weights):
    top = sorted(weights.items(), key=lambda kv: -kv[1])[:4]
    total = sum(w for _n, w in top)
    return {n: w / total for n, w in top}


def tailored_top(section, hem, sleeve, neck, material, sleeves, folds, arm_folds, gap=None, trunk_bone=None,
                 power=2.12, drop=0.0, melt=0.0100, thick=0.0010, stitched=True, vent=None):
    """A shirt, a jacket, a coat. `section(y)` is the torso's (half width, half depth), `hem` the height it ends at,
    `sleeve` the sleeve's (height, radius) from the shoulder down, `neck` the half width and depth of the neckline's
    ellipse, `sleeves` a list of (material, height of the cuff, flare), empty for a garment that ends at the armhole, `gap(y)` half the front's opening, `vent(y)` half the
    slit in the back, `drop` how far
    the armhole lies out on the arm, `melt` how softly the sleeve runs into the torso."""
    top_y = SHIRT_PROFILE[-1][0]

    def closing(y):                      # above the shoulders the cloth goes on in to the neck, for the neckline to be cut in
        hx, hz = section(min(y, top_y))
        k = max(0.0, y - top_y) * 2.6
        return max(0.010, hx - k), max(0.010, hz - k)

    trunk = tailor.Trunk(closing, hem - 0.03, top_y + 0.04, power, smooth=0.0016)
    arm = tailor.Limb((_sh[0], _sh[1]), _sh[0], _sh[1] - SHOULDER_DROP, sleeve, ARM_SPREAD)
    shoulder = arm.turn(np.array([[_sh[0], _sh[1] - SHOULDER_DROP, 0.0]]), np.array([ARM_SPREAD]))[0]
    r0 = float(arm.r(_sh[1] - SHOULDER_DROP))

    def half(q):
        a = tailor.smooth_union(arm(q), tailor.capsule(q, (0.034, _sh[1] - 0.0062 + 1.15 * (r0 - 0.0133 * girth), 0.0), shoulder, 0.0133, r0, 1.16), 0.006)
        return tailor.smooth_union(trunk(q), a, melt)

    field = tailor.mirrored(half)
    # the armhole: down over the shoulder to the armpit, and on between the arm and the flank
    s0, s1 = np.array([0.0600 + drop, _sh[1] + 0.006]), np.array([0.0555 + drop, _sh[1] - 0.0210])
    along = (s0 - s1) / np.linalg.norm(s0 - s1)
    beta = ARM_SPREAD * 0.5

    def beyond(pts):
        """How far a point is out on the arm's side of the armhole."""
        x, y = np.abs(pts[:, 0]) - s1[0], pts[:, 1] - s1[1]
        return np.minimum(x * along[1] - y * along[0], x * math.cos(beta) + y * math.sin(beta))

    def on_arm(pts):
        q = pts.copy()
        q[:, 0] = np.abs(q[:, 0])
        return arm.turn(q, np.full(len(q), -ARM_SPREAD))

    def share(pts):
        return tailor.smoothstep(-0.0095, 0.0115, beyond(pts))

    def rest_of(pts, nrm):
        w = share(pts)
        sign = np.where(pts[:, 0] < 0.0, -1.0, 1.0)
        q = pts * np.stack([sign, np.ones_like(sign), np.ones_like(sign)], 1)
        n = nrm * np.stack([sign, np.ones_like(sign), np.ones_like(sign)], 1)
        r = arm.turn(q, -ARM_SPREAD * w)
        c, s = np.cos(-ARM_SPREAD * w), np.sin(-ARM_SPREAD * w)
        rn = np.stack([c * n[:, 0] - s * n[:, 1], s * n[:, 0] + c * n[:, 1], n[:, 2]], 1)
        r[:, 0] *= sign
        rn[:, 0] *= sign
        deep = np.zeros(len(pts))
        out = []
        for i, (x, y, z) in enumerate(r):
            d = 0.0
            side = ".L" if sign[i] > 0.0 else ".R"
            if w[i] < 1.0:
                fade = step(torso[1] + 0.070, torso[1] + 0.058, y) if y > torso[1] + 0.058 else 1.0
                d += (1.0 - w[i]) * folds(y, math.atan2(x, -z)) * fade
            if w[i] > 0.0:
                d += w[i] * arm_folds(y, math.atan2((x - sign[i] * _sh[0]) * sign[i], -z) + (0.0 if sign[i] > 0 else 0.7))
            deep[i] = d
            skin = {}
            clav = 0.42 * 4.0 * w[i] * (1.0 - w[i])
            body_w = trunk_bone(Vector((x, y, z))) if trunk_bone else torso_weights(pts[i][1])
            for name, val in body_w.items():
                skin[name] = skin.get(name, 0.0) + val * (1.0 - w[i]) * (1.0 - clav)
            for name, val in arm_weights(side)(y).items():
                skin[name] = skin.get(name, 0.0) + val * w[i] * (1.0 - clav)
            if clav > 0.0:
                skin["Shoulder" + side] = clav
            out.append(four({k: v for k, v in skin.items() if v > 1e-4}))
        return r, rn, out, deep

    lowest = min([c for _m, c, _f in sleeves] or [_sh[1] - 0.050])
    reach = 0.075 + (_sh[1] - lowest) * math.sin(ARM_SPREAD) + 0.030
    low = min(hem, _sh[1] - (_sh[1] - lowest) * math.cos(ARM_SPREAD)) - 0.016
    cloth = tailor.Cloth(field, (-reach, low, -0.075), (reach, torso[1] + 0.090, 0.075), CLOTH_GRID)
    cloth.trim(lambda q: np.where(beyond(q) > 0.012, 1.0, q[:, 1] - hem))
    ax, az = neck

    def neckline(q):
        r = np.sqrt((q[:, 0] / ax) ** 2 + (q[:, 2] / az) ** 2)
        return np.where(q[:, 1] > torso[1] + 0.060, (r - 1.0) * min(ax, az), 1.0)

    cloth.trim(neckline)
    if gap is not None:
        cloth.trim(lambda q: np.where((q[:, 2] < 0.0) & (np.abs(q[:, 0]) < 0.04),
                                      np.abs(q[:, 0]) - np.array([gap(y) for y in q[:, 1]]), 1.0))
    if vent is not None:
        cloth.trim(lambda q: np.where((q[:, 2] > 0.0) & (np.abs(q[:, 0]) < 0.04),
                                      np.abs(q[:, 0]) - np.array([vent(y) for y in q[:, 1]]), 1.0))
    if not sleeves:
        cloth.trim(lambda q: -(beyond(q) - 0.0015))
        lay_out(cloth, rest_of, {0: material}, thick=thick)
        return field
    cloth.trim(lambda q: -(beyond(q) - 0.0015), label=1)
    lines = []
    for i, (sleeve_material, cuff, flare) in enumerate(sleeves):
        cut = copy.deepcopy(cloth)
        cut.trim(lambda q: np.where(beyond(q) > 0.004, on_arm(q)[:, 1] - cuff, 1.0))

        def wide(pts, rest, cuff=cuff, flare=flare):
            return flare * share(pts) * tailor.smoothstep(cuff + 0.030, cuff + 0.002, rest[:, 1])
        found = lay_out(cut, rest_of, {0: material, 1: sleeve_material}, extra=wide if flare else None, thick=thick,
                        only=None if i == 0 else {1})
        lines = lines or found
    if stitched:
        for line in lines:
            if len(line) > 8:
                thread(line, material)
    return field


def thread(line, material, radius=0.00034, shade=0.74):
    """seam() along the cloth's own vertices, with their weights."""
    for f_ in loft([(q, radius, 1.0, 1.0, w) for q, w in line], material, None, sides=4, cap=False):
        shade_of.update((v, 0.45 + 0.55 * shade) for v in f_.verts)
        STITCHES.update(f_.verts)
        SHADE_FREE.add(f_)


def around(tree, a, y, lift=0.0, centre=(0.0, 0.0), sign=1.0, reach=0.12):
    """The point of the cloth `tree` (over()) at angle `a` (0 in front, pi / 2 at +x, times `sign`) and height y."""
    d = Vector((math.sin(a) * sign, 0.0, -math.cos(a)))
    hit = tree.ray_cast(Vector((centre[0], y, centre[1])) + d * reach, -d, reach)
    if hit[0] is None:
        raise SystemExit("around: nothing at angle %.2f, height %.4f" % (a, y))
    return Vector(hit[0]) + d * lift


def front_of(materials):
    """front(x, y, slack) of the cloth itself, for what is sewn onto it."""
    tree = over(materials)

    def front(x, y, slack=0.0):
        hit = tree.ray_cast(Vector((x, y, -0.2)), Vector((0.0, 0.0, 1.0)), 0.2)
        if hit[0] is None:                       # in the open front: the nearest cloth
            near = tree.find_nearest(Vector((x, y, -0.045)))
            return near[0].z
        return hit[0].z
    return front


def sleeve_radii(upper, elbow, mid, wrist, cuff):
    """The sleeve's radius down the arm, before the girth: full to the top of the cuff and taken in there."""
    return [(_sh[1] - 0.0120, upper * girth), (_sh[1] - 0.0360, upper * girth), (_el[1] + 0.0140, elbow * girth),
            (_el[1], elbow * 0.97 * girth), ((_el[1] + _wr[1]) * 0.5, mid * girth), (cuff + 0.0080, wrist * girth),
            (cuff + 0.0020, (wrist - 0.0006) * girth), (cuff - 0.0010, (wrist - 0.0018) * girth), (cuff - 0.02, (wrist - 0.0018) * girth)]


# Where cloth creases. A sleeve: pulled from the armpit across the arm, broken in the bend of the elbow, and in short
# slanting puckers where it stands on the cuff.
def arm_drape(amount, cuff):
    k, e, c = 0.0015 * amount, _el[1], cuff
    return drape([
        (-1.6, _sh[1] - 0.026, 0.2, _sh[1] - 0.044, 0.0032, 1.1 * k), (-1.9, _sh[1] - 0.036, -3.4, _sh[1] - 0.052, 0.0032, k),
        (1.9, _sh[1] - 0.034, 0.7, _sh[1] - 0.052, 0.0034, 0.8 * k),
        (0.2, e + 0.004, 1.7, e + 0.020, 0.0028, 1.5 * k), (-0.1, e + 0.003, -1.6, e + 0.018, 0.0028, 1.4 * k),
        (0.3, e - 0.004, 1.8, e - 0.019, 0.0028, 1.3 * k), (-0.3, e - 0.006, -1.7, e - 0.022, 0.0030, 1.3 * k),
        (2.7, e - 0.010, 4.0, e - 0.026, 0.0032, 0.9 * k),
        (0.5, c + 0.004, 1.5, c + 0.019, 0.0026, 1.3 * k), (2.3, c + 0.004, 3.1, c + 0.020, 0.0026, 1.3 * k),
        (4.0, c + 0.004, 4.9, c + 0.018, 0.0026, 1.3 * k), (5.4, c + 0.004, 6.1, c + 0.016, 0.0024, 1.1 * k)],
        [(e, 0.0034, 1.1 * k, 0.0, 0.005, 1.6)], around_=0.0142, limit=0.0019)


def torso_drape(amount, hem, gather=1.0):
    """The torso: drag lines from the armpits over the chest and the shoulder blades, a slanting fold in the flanks, and the
    puckers standing on the hem (`gather`: how much cloth is taken in there)."""
    k, g, t = 0.0016 * amount, hem, torso[1]
    lines = [
        (1.30, t + 0.049, 0.45, t + 0.030, 0.0036, 1.1 * k), (-1.30, t + 0.050, -0.52, t + 0.033, 0.0036, 1.1 * k),
        (1.42, t + 0.041, 0.80, t + 0.008, 0.0040, 1.1 * k), (-1.42, t + 0.040, -0.70, t + 0.012, 0.0040, 1.0 * k),
        (1.62, t + 0.030, 1.35, t - 0.008, 0.0040, 0.8 * k), (-1.65, t + 0.028, -1.95, t - 0.010, 0.0040, 0.8 * k),
        (1.85, t + 0.049, 2.75, t + 0.026, 0.0038, 1.0 * k), (-1.85, t + 0.050, -2.65, t + 0.022, 0.0038, 1.0 * k),
        (1.75, t + 0.038, 2.45, t + 0.002, 0.0042, 0.9 * k), (-1.75, t + 0.036, -2.50, t - 0.002, 0.0042, 0.9 * k),
        (1.25, g + 0.010, 0.35, g + 0.030, 0.0036, 0.9 * k), (-1.10, g + 0.012, -0.30, g + 0.029, 0.0036, 0.8 * k),
        (2.30, g + 0.012, 3.20, g + 0.030, 0.0038, 0.9 * k), (-2.20, g + 0.010, -2.95, g + 0.026, 0.0038, 0.9 * k)]
    for i in range(15):                      # none of them alike, none in line with the next
        a = 0.20 + 2.0 * math.pi * (i + 0.28 * math.sin(i * 2.4)) / 15.0
        lines.append((a, g + 0.0015, a + 0.16 * math.sin(i * 1.7 + 1.0), g + 0.0125 + 0.0050 * math.sin(i * 3.1), 0.0026,
                      gather * k * (0.85 + 0.35 * math.sin(i * 4.3))))
    return drape(lines, limit=0.0019)


# --- the shirt (a T-shirt with the short sleeves, a uniform's or a dress shirt with the long): tucked into the trousers
# and bloused a little over the belt.
def shirt_section(y):
    hx, hz = torso_section(y)
    full = 0.0009 * bell(y, waist + 0.0005, 0.0060)
    return hx * girth + full, hz * girth + full


tailored_top(shirt_section, pelvis[1] + 0.0170, sleeve_radii(0.0133, 0.0135, 0.0121, 0.0116, _wr[1] + 0.0080),
             (0.0246 * girth, 0.0220 * girth), SHIRT,
             [(SLEEVE_LONG, _wr[1] + 0.0080, 0.0), (SLEEVE_SHORT, SHORT_CUFF_Y - 0.0045, 0.0010)],
             torso_drape(0.85, waist - 0.006), arm_drape(0.85, _wr[1] + 0.0080), melt=0.0090)
SHIRT_FRONT = front_of({SHIRT})


# --- the trousers: the hips and both legs, the long ones to a hem that breaks over the shoe, the short ones above the knee.
def tailored_trousers():
    trunk = tailor.Trunk(lambda y: tuple(v * girth for v in hip_ellipse(y)), CROTCH_Y - 0.03, pelvis[1] + 0.04, 2.0, smooth=0.0012)
    leg = tailor.Limb((THIGH_CX, THIGH_HIP_Y), THIGH_CX, THIGH_HIP_Y - 0.002, [(y, r * girth) for y, r in TROUSER_LEG], LEG_SPREAD)

    def half(q):
        hips = np.maximum(trunk(q), CROTCH_Y + 0.004 - q[:, 1])
        return tailor.smooth_union(hips, leg(q), 0.0080)

    field = tailor.mirrored(half)
    split = CROTCH_Y - 0.0060
    long_hem = _ankle_y + 0.0026
    folds = {}
    for side, sign, flip in ((".L", 1.0, 0.35), (".R", -1.0, -0.2)):
        hip_y, knee_y = THIGH_HIP_Y, THIGH_KNEE_Y
        a_, k_ = _ankle_y, 0.0014
        folds[side] = drape([
            (-sign * 1.2, hip_y - 0.030, sign * 0.5, hip_y - 0.006, 0.0040, 1.1 * k_),        # out of the crotch, over the thigh
            (-sign * 1.1, hip_y - 0.040, sign * 0.7, hip_y - 0.026, 0.0040, 0.9 * k_),
            (-sign * 1.9, hip_y - 0.032, -sign * 3.5, hip_y - 0.014, 0.0042, 1.1 * k_),       # and under the seat
            (-sign * 2.0, hip_y - 0.044, -sign * 3.7, hip_y - 0.034, 0.0042, 0.8 * k_),
            (3.0 + flip, knee_y + 0.006, 1.3 + flip, knee_y + 0.022, 0.0034, 1.2 * k_),        # the back of the knee
            (3.3 + flip, knee_y + 0.004, 4.9 + flip, knee_y + 0.020, 0.0034, 1.2 * k_),
            (3.1 - flip, knee_y - 0.004, 1.5 - flip, knee_y - 0.020, 0.0034, 1.1 * k_),
            (3.2 - flip, knee_y - 0.006, 4.8 - flip, knee_y - 0.024, 0.0034, 1.1 * k_),
            (0.3 + flip, a_ + 0.026, 2.2 + flip, a_ + 0.041, 0.0034, 1.2 * k_),                # the break over the shoe
            (-0.2 + flip, a_ + 0.023, -2.1 + flip, a_ + 0.036, 0.0034, 1.2 * k_),
            (2.8 + flip, a_ + 0.014, 0.9 + flip, a_ + 0.026, 0.0032, 1.3 * k_),
            (3.4 + flip, a_ + 0.013, 5.2 + flip, a_ + 0.024, 0.0032, 1.2 * k_),
            (0.0 - flip, a_ + 0.010, 1.7 - flip, a_ + 0.017, 0.0030, 1.2 * k_),
            (-0.4 - flip, a_ + 0.011, -2.0 - flip, a_ + 0.019, 0.0030, 1.1 * k_)],
            [(knee_y + 0.001, 0.0038, 0.0009, 3.14, 0.006, 1.6)], around_=0.0215, limit=0.0021)

    def rest_of(pts, nrm):
        ax = np.abs(pts[:, 0])
        w = tailor.smoothstep(THIGH_HIP_Y + 0.012, THIGH_HIP_Y - 0.026, pts[:, 1]) * tailor.smoothstep(0.0, 0.0100, ax)
        sign = np.where(pts[:, 0] < 0.0, -1.0, 1.0)
        flipx = np.stack([sign, np.ones_like(sign), np.ones_like(sign)], 1)
        q, n = pts * flipx, nrm * flipx
        r = leg.turn(q, -LEG_SPREAD * w)
        r[:, 0] = np.maximum(r[:, 0], np.minimum(ax, 0.0006))
        c, s = np.cos(-LEG_SPREAD * w), np.sin(-LEG_SPREAD * w)
        rn = np.stack([c * n[:, 0] - s * n[:, 1], s * n[:, 0] + c * n[:, 1], n[:, 2]], 1)
        r, rn = r * flipx, rn * flipx
        deep, out = np.zeros(len(pts)), []
        for i, (x, y, z) in enumerate(r):
            side = ".L" if sign[i] > 0.0 else ".R"
            deep[i] = folds[side](y, math.atan2(x - sign[i] * THIGH_CX, -z)) * step(THIGH_HIP_Y + 0.004, THIGH_HIP_Y - 0.010, y) \
                * step(0.001, 0.008, ax[i])
            own = 0.5 + 0.5 * step(0.0, 0.0060, ax[i])
            t = step(THIGH_TOP_Y - 0.004, WAISTBAND_Y - 0.004, y)
            skin = {}
            for name, val in torso_weights(y).items():
                skin[name] = skin.get(name, 0.0) + val * t
            for tail, part in ((side, own), (".R" if side == ".L" else ".L", 1.0 - own)):
                for name, val in leg_weights(tail)(y).items():
                    skin[name] = skin.get(name, 0.0) + val * (1.0 - t) * part
            out.append(four({k: v for k, v in skin.items() if v > 1e-4}))
        return r, rn, out, deep

    def on_leg(q):
        a = q.copy()
        a[:, 0] = np.abs(a[:, 0])
        return leg.turn(a, np.full(len(a), -LEG_SPREAD))

    reach = THIGH_CX + 0.034 + (THIGH_HIP_Y - long_hem) * math.sin(LEG_SPREAD)
    cloth = tailor.Cloth(field, (-reach, long_hem - 0.012, -0.05), (reach, pelvis[1] + 0.030, 0.05), CLOTH_GRID)
    cloth.trim(lambda q: pelvis[1] + 0.0225 - q[:, 1])
    cloth.trim(lambda q: q[:, 1] - split, label=1)
    for i, (material, hem, flare) in enumerate(((PANTS_LONG, long_hem, 0.0), (PANTS_SHORT, SHORTS_HEM_Y, 0.0026))):
        cut = copy.deepcopy(cloth)
        cut.trim(lambda q: on_leg(q)[:, 1] - hem)

        def wide(pts, rest, hem=hem, flare=flare):
            return flare * tailor.smoothstep(split - 0.004, hem + 0.012, rest[:, 1])
        lay_out(cut, rest_of, {0: PANTS, 1: material}, extra=wide if flare else None, thick=0.0011, only=None if i == 0 else {1})
    for material, y in ((PANTS_LONG, long_hem + 0.0062), (PANTS_SHORT, SHORTS_HEM_Y + 0.0060)):        # the hems' stitching
        tree = over({material})
        for sign in (1.0, -1.0):
            seam([around(tree, 2.0 * math.pi * k / 24, y, 0.00015, (sign * THIGH_CX, 0.0), reach=0.0260) for k in range(25)], material,
                 leg_weights(".L" if sign > 0.0 else ".R"), radius=0.00036, shade=0.66)


tailored_trousers()
TROUSER_CLOTH = over({PANTS, PANTS_LONG})
for _sign, _tail in ((1.0, ".L"), (-1.0, ".R")):          # the T-shirt sleeve's hem
    _tree = over({SLEEVE_SHORT})
    seam([around(_tree, 2.0 * math.pi * _k / 20, SHORT_CUFF_Y + 0.0025, 0.00015, (_sign * _sh[0], 0.0), reach=0.030) for _k in range(21)],
         SLEEVE_SHORT, arm_weights(_tail), radius=0.00036, shade=0.66)

# The placket: a strip down the shirt front, following its curve, with buttons down it. It lies only about a
# millimetre and a half off the shirt, and takes the shirt's own blended spine weights at each height, so it travels
# with the shirt under the vest instead of turning out through it on a walk (it was 5-8 mm proud and rigid on the
# chest).
placket = [(y * height_scale, r) for y, r in (
    (0.2940, 0.0068),
    (0.2770, 0.0070),
    (0.2470, 0.0070),
    (0.2332, 0.0068),
    (0.2185, 0.0064),
)]
loft([(Vector((0.0, y, -(torso_section(y)[1] - 0.0020) * girth)), r * girth, 1.55, 0.42) for y, r in placket],
     PLACKET, torso_weights, sides=8)
# The buttons sit on the placket, about 2 mm proud of the shirt: less, and the vest (VEST_SLACK below) does not
# cover them and they turn up in the middle of the carrier; more, and they are a second row on top of the shirt.
for y in (0.2865 * height_scale, 0.2700 * height_scale, 0.2535 * height_scale, 0.2380 * height_scale):
    sphere((0.0, y, -((torso_section(y)[1] + 0.0010) * girth)), 0.0052, BUTTON, torso_weights(y), rings=3, sides=8,
           scale=(1.0, 1.0, 0.22))


# ---- the hand both arms wear (handmesh.py) ----------------------------------------------------------------------------
WRIST_R, WRIST_FLAT = 0.0071, 0.80        # the wrist: half its breadth front to back, and its thickness to that
# the skin from the hand's edge up the forearm: height over the joint, half thickness, half breadth
WRIST_SKIN = ((0.0070, 0.0058, 0.0071), (0.0100, 0.0062, 0.0073), (0.0130, 0.0069, 0.0076), (0.0160, 0.0076, 0.0080),
              (0.0190, 0.0083, 0.0084))
HAND_P, HAND_F, _hand_uv, _hand_nail, HAND_W = handmesh.fit(1)


def _fit_wrist():
    """The hand's end is brought to the arm's own section, all of it at the joint and nothing 7 mm further down."""
    p = HAND_P
    ring = p[np.abs(p[:, 1]) < 0.0012]
    mid = 0.5 * (ring.min(0) + ring.max(0))
    half = 0.5 * (ring.max(0) - ring.min(0))
    t = np.clip((p[:, 1] + 0.0070) / 0.0070, 0.0, 1.0)
    t = (t * t * (3.0 - 2.0 * t))[:, None]
    want = np.array([WRIST_R * WRIST_FLAT * girth, 1.0, WRIST_R * girth])
    q = (p - mid) * (want / half)
    # above the joint the section turns into the wrist's plain oval, for the skin that goes on from there
    oval = want / np.maximum(np.hypot(q[:, 0:1] / want[0], q[:, 2:3] / want[2]), 1e-6) / want
    q *= 1.0 + (oval - 1.0) * np.clip(p[:, 1:2] / 0.0035, 0.0, 1.0)
    q[:, 1] = p[:, 1]
    return p + (q - p) * t


HAND_P = _fit_wrist()
HAND_KEEP = (HAND_P[HAND_F][:, :, 1] < 0.0046).all(1)
_hand_n = np.zeros_like(HAND_P)
for _k in range(4):
    _a, _b, _c = (HAND_P[HAND_F[:, (_k + d) % 4]] for d in (3, 0, 1))
    np.add.at(_hand_n, HAND_F[:, _k], np.cross(_c - _b, _a - _b))
_hand_n /= np.maximum(np.linalg.norm(_hand_n, axis=1, keepdims=True), 1e-12)
# the nails: the fold of skin round one lies in shade
HAND_SHADE = np.ones(len(HAND_P))
HAND_SHADE[np.intersect1d(HAND_F[_hand_nail], HAND_F[~_hand_nail])] = 0.74
_first = sum(HAND_W[:, handmesh.BONES.index(n + "1")] for n in handmesh.FINGERS)
_past = sum(HAND_W[:, handmesh.BONES.index(n + str(k))] for n in handmesh.FINGERS for k in (2, 3)) + \
    HAND_W[:, handmesh.BONES.index("Thumb2")] * 0.5 + HAND_W[:, handmesh.BONES.index("Thumb3")]
_web = np.array([handmesh.JOINTS[n][0] * 0.45 + handmesh.JOINTS[n][1] * 0.55 for n in handmesh.FINGERS])
_along = np.array([_web[int(np.argmin(np.abs(_web[:, 2] - z))), 1] for z in HAND_P[:, 2]])
HAND_GLOVED = HAND_KEEP & ((_past < 0.35) & ((_first < 0.5) | (HAND_P[:, 1] > _along)))[HAND_F].all(1)
HAND_GLOVE = HAND_P + _hand_n * 0.00075


def _wrist_skin():
    """Rings of skin from the hand's open edge up to the forearm's own section, one point over another."""
    global HAND_P, HAND_F, HAND_W, HAND_SHADE, HAND_KEEP, HAND_GLOVED
    kept = HAND_F[HAND_KEEP]
    edges = {(int(q[i]), int(q[(i + 1) % 4])) for q in kept for i in range(4)}
    rim = [(a, b) for a, b in edges if (b, a) not in edges]
    points = sorted({a for e in rim for a in e})
    angle = np.arctan2(HAND_P[points, 0], HAND_P[points, 2])
    # Two points of the edge that lie next to each other may come out the wrong way round by their angles, and the strip of skin
    # over them was turned inside out: a dark slit up the wrist. Along the edge the angle only goes one way.
    after, where, order = dict(rim), {i: k for k, i in enumerate(points)}, [rim[0][0]]
    while after[order[-1]] != order[0]:
        order.append(after[order[-1]])
    order = [where[i] for i in order]
    turn = np.unwrap(angle[order])
    way = 1.0 if turn[-1] > turn[0] else -1.0
    start = int(np.argmin(way * turn))
    order, turn = order[start:] + order[:start], np.concatenate([turn[start:], turn[:start] + way * 2.0 * np.pi]) * way
    for k in range(1, len(turn)):
        turn[k] = max(turn[k], turn[k - 1] + 0.004)
    angle[order] = turn * way
    below, faces, rings = {i: i for i in points}, [], []
    for up, thick, broad in WRIST_SKIN:
        ring = np.stack([np.sin(angle) * thick * girth, np.full(len(points), up), np.cos(angle) * broad * girth], 1)
        now = {i: len(HAND_P) + len(rings) * len(points) + k for k, i in enumerate(points)}
        faces += [[below[b], below[a], now[a], now[b]] for a, b in rim]
        rings.append(ring)
        below = now
    new = np.concatenate(rings)
    whole = np.zeros((len(new), HAND_W.shape[1]))
    whole[:, 0] = 1.0
    HAND_P, HAND_W = np.concatenate([HAND_P, new]), np.concatenate([HAND_W, whole])
    HAND_SHADE = np.concatenate([HAND_SHADE, np.ones(len(new))])
    HAND_F = np.concatenate([HAND_F, np.array(faces)])
    HAND_KEEP = np.concatenate([HAND_KEEP, np.ones(len(faces), bool)])
    HAND_GLOVED = np.concatenate([HAND_GLOVED, np.zeros(len(faces), bool)])


_wrist_skin()

for side, sign in ((".L", 1.0), (".R", -1.0)):
    sh = p("UpperArm" + side)
    shb = p("Shoulder" + side)
    el = p("ForeArm" + side)
    wr = p("Hand" + side)
    arm_w = arm_weights(side)

    # The shoulder: a tube that comes out of the chest under the slope of the trapezius and turns down into the arm
    # over the joint, so its top carries the line from the neck on; it is deepest where it leaves the chest, so the
    # armhole is a shallow seam and the sleeve does not stand on the chest like a balloon. It turns on a curve wider than its own radius (a
    # tighter one folds the sleeve inside the arm). The weights run chest -> clavicle -> upper arm along the turn and
    # on down the first 36 mm of the arm, so the shoulder rolls and the armpit stretches when the arm comes up.
    def deltoid(scale):
        sink = 0.0030 if scale <= 1.0 else 0.0      # a jacket's shoulder stands on the shirt's
        a0 = Vector((sh[0] - sign * 0.0290, sh[1] - 0.0038 - sink, 0.0))
        a1 = Vector((sh[0] - sign * 0.0030, sh[1] - sink, 0.0))
        a2 = Vector((sh[0] - sign * 0.0008, sh[1] - 0.0230, 0.0))
        chest = (1.00, 0.78, 0.56, 0.38, 0.25, 0.17, 0.12, 0.10)
        clav = (0.00, 0.22, 0.36, 0.42, 0.40, 0.30, 0.16, 0.04)
        out = []
        for i in range(8):
            t = i / 7.0
            c = a0 * (1.0 - t) ** 2 + a1 * (2.0 * t * (1.0 - t)) + a2 * t * t
            bone = {"Chest": chest[i], "Shoulder" + side: clav[i],
                    "UpperArm" + side: max(0.0, 1.0 - chest[i] - clav[i])}
            grow = 1.0 - (1.0 - t) ** 2
            out.append((c, (0.0114 + 0.0020 * grow) * scale * girth, 1.0, 0.92 + 0.42 * (1.0 - t) ** 1.5 + 0.45 * bell(t, 0.42, 0.20), bone))
        out.append((Vector((sh[0], sh[1] - 0.0360, 0.0)), 0.0133 * scale * girth, 1.0, 0.94,
                    {"Chest": 0.04, "UpperArm" + side: 0.96}))
        return out

    # The arm itself: skin from the shoulder to the wrist, a shade thinner than the sleeves that may cover it. The
    # model carries every sleeve variant at once and the renderer draws the one the body's outfit names, so an arm
    # with a short sleeve or none at all is a whole arm underneath and not a hole where the sleeve was cut off.
    # One loft from shoulder to wrist: the arm_weights blend around the elbow anyway, and two lofts left an
    # unwelded ring there whose normals broke in a visible crease.
    bare = [
        (Vector((el[0], el[1] + 0.022, 0.0)), 0.0124 * girth),      # the biceps
        (Vector((el[0], el[1] + 0.004, 0.0)), 0.0103 * girth),
        (Vector((el[0], el[1] - 0.010, 0.0)), 0.0108 * girth),      # the forearm's muscle under the elbow
        (Vector((el[0] + (wr[0] - el[0]) * 0.5, el[1] + (wr[1] - el[1]) * 0.5, 0.0)), 0.0098 * girth),
        # the wrist's skin belongs to the hand (WRIST_SKIN): the arm ends in the same section, under the hand's last ring
        (Vector((wr[0], wr[1] + WRIST_SKIN[-1][0], 0.0)), WRIST_SKIN[-1][2] * girth, WRIST_SKIN[-1][1] / WRIST_SKIN[-1][2], 1.0),
        (Vector((wr[0], wr[1] + WRIST_SKIN[-1][0] - 0.0020, 0.0)), WRIST_SKIN[-1][2] * girth * 0.94, WRIST_SKIN[-1][1] / WRIST_SKIN[-1][2], 1.0),
    ]
    # (its top is inside the short sleeve: no look goes without one)
    cloth_tube([(Vector((sh[0], SHORT_CUFF_Y + 0.0120, 0.0)), 0.0118 * girth)] + bare, SKIN_ARM, arm_w, sides=16, depth=0.94, cap=(False, False))

    # The bare arm from the shoulder down, for what has no sleeve at all (the hero's gilet); drawn instead of SKIN_ARM.
    cloth_tube(deltoid(0.98) + bare, MATERIALS.index("ped_gilet_skin"), arm_w, sides=18, depth=0.94, cap=(True, False))

    # The long sleeve: the shoulder cap over the joint where the arm leaves the chest, the arm to the wrist and the
    # cuff turned back there.
    loft([
        (Vector((wr[0], wr[1] + 0.0090, 0.0)), 0.0126 * girth),
        (Vector((wr[0], wr[1] + 0.0015, 0.0)), 0.0121 * girth),
    ], SLEEVE_LONG, arm_w, sides=14, depth=0.92)

    # The leather jacket sleeve: the shoulder cap a shade fuller than the shirt's (it has to cover the jacket's
    # shoulder, JACKET_SLACK over the shirt), the arm to the wrist and a plain cuff turned back there.
    loft([
        (Vector((wr[0], wr[1] + 0.0095, 0.0)), 0.0136 * girth),
        (Vector((wr[0], wr[1] + 0.0015, 0.0)), 0.0131 * girth),
    ], SLEEVE_JACKET, arm_w, sides=14, depth=0.92)

    # The rolled sleeve (the hero's look): the jacket sleeve ends just below the elbow in a thick turned-up roll, so
    # the forearms are the bare skin arm under it.
    roll_y, roll_x = ROLL_Y, el[0]
    loft([
        (Vector((roll_x, roll_y + 0.0105, 0.0)), 0.0130 * girth),
        (Vector((roll_x, roll_y + 0.0075, 0.0)), 0.0152 * girth),
        (Vector((roll_x, roll_y + 0.0010, 0.0)), 0.0160 * girth),
        (Vector((roll_x, roll_y - 0.0055, 0.0)), 0.0152 * girth),
        (Vector((roll_x, roll_y - 0.0085, 0.0)), 0.0130 * girth),
    ], SLEEVE_ROLLED, arm_w, sides=14, depth=0.92)

    # Turn 977: the sleeves of the second outfit — the hoodie, the knit sweater, the bomber, the long coat and the
    # open overshirt. The same deltoid cap and one tube to the wrist as the long sleeve, in the garment's own
    # colour, gathering into a cuff band at the wrist: a ribbed cuff on the hoodie, the sweater and the bomber
    # (the sleeve swells and is taken in before the band), a plain turned cuff on the coat and the overshirt.
    def garment_cuff(material, cuff, ribs=0):
        """`cuff` is the band from its top to the wrist; the sleeve (tailored) blouses over its top."""
        rows = [(wr[1] + dy, rr * girth) for dy, rr in cuff]
        if ribs:
            rib_band([(y, r, r * 0.92) for y, r in rows], material, arm_w, ribs, centre=(wr[0], 0.0))
        else:
            loft([(Vector((wr[0], y, 0.0)), r) for y, r in rows], material, arm_w, sides=16, depth=0.92, cap=False)
            ring_seam(wr[0], rows[1][0] - 0.0020, rows[1][1] * 1.004, 0.92, material, arm_w)

    garment_cuff(SLEEVE_HOODIE, (
        (0.0165, 0.0112), (0.0130, 0.0113), (0.0060, 0.0108), (0.0008, 0.0099), (0.0014, 0.0086)), ribs=20)
    garment_cuff(SLEEVE_SWEATER, (
        (0.0165, 0.0106), (0.0130, 0.0107), (0.0060, 0.0103), (0.0008, 0.0095), (0.0014, 0.0084)), ribs=20)
    garment_cuff(SLEEVE_BOMBER, (
        (0.0160, 0.0115), (0.0125, 0.0116), (0.0060, 0.0111), (0.0008, 0.0101), (0.0014, 0.0088)), ribs=20)
    garment_cuff(SLEEVE_COAT, (
        (0.0170, 0.0124), (0.0166, 0.0131), (0.0012, 0.0127), (0.0002, 0.0122), (0.0010, 0.0100)))
    garment_cuff(SLEEVE_OVERSHIRT, (
        (0.0150, 0.0113), (0.0146, 0.0119), (0.0012, 0.0114), (0.0002, 0.0109), (0.0010, 0.0090)))
    for _dy in (0.0045, 0.0105):                             # the overshirt's cuff buttons
        sphere((wr[0] + sign * 0.0118 * girth, wr[1] + _dy, 0.0), 0.0018, SLEEVE_OVERSHIRT, arm_w(wr[1]), rings=3, sides=7,
               scale=(0.4, 1.0, 1.0))
    # the hems' stitching: the T-shirt's sleeve and the jacket's two sleeves
    ring_seam(roll_x, roll_y + 0.0062, 0.01545 * girth, 0.92, SLEEVE_ROLLED, arm_w)
    ring_seam(wr[0], wr[1] + 0.0075, 0.01350 * girth, 0.92, SLEEVE_JACKET, arm_w)

    # The shoulder pad of the tactical/hi-vis vest (the coloured cop of ConceptArt-GTA2-Sketch-Sheet: a big amber
    # pad over the upper arm; the SWAT2 art's tan one): a short band round the upper arm, 2.5-3 mm proud of the long
    # sleeve, its ends rolled in onto the sleeve. Drawn with kPedVest (PedWears), in the vest's own colour.
    _pad = 0.0145 * girth
    loft([
        (Vector((sh[0], sh[1] - 0.021, 0.0)), _pad * 0.93),
        (Vector((sh[0], sh[1] - 0.024, 0.0)), _pad * 1.16),
        (Vector((sh[0], sh[1] - 0.040, 0.0)), _pad * 1.19),
        (Vector((sh[0], sh[1] - 0.054, 0.0)), _pad * 1.15),
        (Vector((sh[0], sh[1] - 0.058, 0.0)), _pad * 0.82),
    ], VEST_PAD, arm_w, sides=14, depth=0.92)

    if side == ".L":
        # The wristwatch (the hero's look, kPedWatch): a strap round the forearm above the wrist and a flat face on
        # the back of the wrist (the outer side in the rest pose, +x on the left hand).
        wy = wr[1] + 0.0170
        loft([
            (Vector((wr[0], wy + 0.0042, 0.0)), 0.0102 * girth),
            (Vector((wr[0], wy + 0.0020, 0.0)), 0.0110 * girth),
            (Vector((wr[0], wy - 0.0020, 0.0)), 0.0110 * girth),
            (Vector((wr[0], wy - 0.0042, 0.0)), 0.0102 * girth),
        ], WATCH, arm_w, sides=10, depth=0.92, cap=(False, False))
        # The face is on the wrist itself: the strap is centred on the Hand joint's own x (wr[0]) and the face has
        # to sit on top of that ring, not at the model's centre line (it hung inside the belly before).
        sphere((wr[0] + 0.0116 * girth, wy, 0.0), 0.0072 * girth, WATCH_FACE, arm_w, rings=4, sides=10,
               scale=(0.34, 1.05, 1.15))

    # ---- the hand ------------------------------------------------------------------------------------------------
    # A realistic hand (handmesh.py, hand_base.npz), modelled open and hanging: the palm faces the thigh, the fingers stack
    # front to back, the index at -z. The poses close it round the grip of a weapon — |x| 0.0584..0.0656, y 0.154..0.170,
    # z -0.002..0.014 (build_weapon.py) — or into a fist, three bones to a finger.
    def hand_vert(at, w):
        bone = {name + side: float(share) for name, share in zip(handmesh.BONES[1:], w[1:]) if share > 0.0}
        for name, share in arm_w(wr[1] + at[1]).items():
            bone[name] = bone.get(name, 0.0) + share * float(w[0])
        bone = dict(sorted(((n, x) for n, x in bone.items() if x > 0.004), key=lambda kv: -kv[1])[:4])
        return vert(Vector((wr[0] + sign * at[0], wr[1] + at[1], at[2])), bone)

    def hand_faces(points, quads, material, shade=None):
        made = {}
        for q in quads:
            c = points[q]
            n = np.cross(c[2] - c[0], c[3] - c[1])
            for i in q:
                if i not in made:
                    made[i] = hand_vert(points[i], HAND_W[i])
                    if shade is not None:
                        shade_of[made[i]] = shade[i]
            face([made[i] for i in q], material, Vector((sign * n[0], n[1], n[2])))

    hand_faces(HAND_P, HAND_F[HAND_KEEP], SKIN, HAND_SHADE)
    if side == ".R":
        # The cigarette: a slim paper tube between the fingers of the right hand, its lit end out past the knuckles
        # (visible from y = 0.156 down to 0.139, the rest buried in the fist). The renderer draws it only while the
        # body is smoking, and the smoking arm pose (models3d_draw.cpp JointPose, SMOKE_POSE) brings this tip up to
        # the lips. Its tip is the point tools/models/pedpose.py solves against: CIGARETTE_TIP.
        cig_x = wr[0] + 0.0052
        cig_z = -0.0052
        loft([(Vector((cig_x, wr[1] - 0.0120, cig_z)), 0.00095),
              (Vector((cig_x, wr[1] - 0.0385, cig_z)), 0.00095)], CIG, "Hand.R", sides=8, cap=(False, False))
        loft([(Vector((cig_x, wr[1] - 0.0385, cig_z)), 0.00100),
              (Vector((cig_x, wr[1] - 0.0410, cig_z)), 0.00080)], EMBER, "Hand.R", sides=8, cap=(False, True))
    # Fingerless gloves: a shell of leather over the palm and the first half of the fingers' first phalanx.
    hand_faces(HAND_GLOVE, HAND_F[HAND_GLOVED], GLOVES)
    # The rest of the glove, for a look whose fingers are covered too (the SWAT of ConceptArts-GTA2-Sketch-SWAT2).
    _covered = HAND_KEEP & ~HAND_GLOVED & (HAND_F < len(HAND_GLOVE)).all(1)
    hand_faces(HAND_GLOVE, HAND_F[_covered], MATERIALS.index("ped_fingers"))


# The trousers' tailoring: the fly, the slanted mouths of the front pockets, two patch pockets on the seat and the
# belt loops over the waistband.
def on_trousers(a, y, lift=0.0002):
    return around(TROUSER_CLOTH, a, y, lift)


SEAM_FACES = []
SEAM_FACES += seam([on_trousers(0.17 * step(-0.030, -0.018, d), pelvis[1] + d) for d in (-0.030, -0.027, -0.023, -0.018, -0.006, 0.005)],
                   PANTS, trouser_weights_y)
for _s in (1.0, -1.0):
    SEAM_FACES += seam([on_trousers(_s * (0.62 + 0.62 * k / 6.0), pelvis[1] + 0.006 - 0.019 * (k / 6.0) ** 1.6) for k in range(7)],
                       PANTS, trouser_weights_y, radius=0.00055)
    _pocket = [(0.32, 0.000), (0.32, -0.018), (0.34, -0.0215), (0.56, -0.0240), (0.78, -0.0215), (0.80, -0.018), (0.80, 0.000), (0.32, 0.000)]
    _line = []
    for (a0, y0), (a1, y1) in zip(_pocket, _pocket[1:]):
        _line += [on_trousers(math.pi - _s * (a0 + (a1 - a0) * k / 3.0), pelvis[1] + y0 + (y1 - y0) * k / 3.0) for k in range(3)]
    SEAM_FACES += seam(_line + [_line[0]], PANTS, trouser_weights_y)

for side, sign in ((".L", 1.0), (".R", -1.0)):
    hip = p("Thigh" + side)
    knee = p("Calf" + side)
    ankle = p("Foot" + side)
    leg_w = leg_weights(side)
    # The leg itself, for the shorts (and the mannequin): in the long trousers it is hidden.
    cloth_tube([(Vector((hip[0], y, z)), r * girth) for y, r, z in reversed(BARE_LEG)], SKIN_LEG, leg_w, sides=16,
               depth=0.96, cap=(True, False))
    # the outer seam, from the pocket to the hem
    seam([around(TROUSER_CLOTH, math.pi / 2.0, y, 0.0, (hip[0], 0.0), sign) for y in
          [hip[1] - 0.004 - (hip[1] - 0.004 - _ankle_y - 0.004) * k / 16.0 for k in range(17)]], PANTS_LONG, leg_w,
         shade=0.62)
    # The knee-high boot of the looks whose lower leg is the shoe's brown: its shaft goes up inside the breeches' hem.
    cloth_tube([(Vector((ankle[0], y, z)), r * girth) for y, r, z in (
        (SHORTS_HEM_Y + 0.004, 0.0186, 0.0), (knee[1], 0.0192, 0.0), (knee[1] - 0.012, 0.0196, 0.0010),
        (knee[1] - 0.026, 0.0194, 0.0022), (_ankle_y + 0.030, 0.0170, 0.0010), (_ankle_y + 0.018, 0.0176, 0.0),
        (_ankle_y + 0.0045, 0.0176, 0.0))], SHOES_TALL, leg_w, sides=18, depth=0.96, cap=(False, False),
        fold=creases([(_ankle_y + 0.031, 0.0040, 0.0012, 0.0, 0.004, 1.0),
                      (_ankle_y + 0.022, 0.0038, 0.0013, 0.5 * sign, 0.004, 1.0)]))
    # The cargo pocket: a bellows pocket wrapped round the outside of each thigh, a little forward of the leg's
    # centre line so it clears the holster on the right thigh (the hero render's cargo trousers). Turn 985: the
    # pocket was a flat box standing on the leg's widest point. A box on a thigh this round only touches it along
    # one line — the pocket stood 13 mm proud of the curve and hung 20 mm clear of the leg at both edges, so from
    # behind it read as a slab floating beside the leg, and the gap opened and closed as the leg swung. It is now
    # a panel on the leg loft's own ellipse (thigh_radius, the same section the leg is built from), 5 mm thicker
    # in the middle and its rim turned 2.5 mm into the trousers, where the leg hides it; the flap is the same
    # panel, a shade prouder and 10 mm wider, lying over its top edge.
    leg_panel(PANTS_POCKET, side, 0.44, 1.62, knee[1] + 0.028, hip[1] - 0.022, 0.0052, 8, 5)
    leg_panel(PANTS_POCKET, side, 0.36, 1.70, hip[1] - 0.032, hip[1] - 0.012, 0.0072, 10, 3, taper0=0.0, taper1=0.55)
    # ---- the shoes and the boots: one shell of horizontal sections, sole to shaft ---------------------------
    # Each section is the shoe's plan at one height above the ground: an egg-shaped superellipse in the x-z plane,
    # the toe reaching F ahead of the ankle joint (-z), the heel B behind it (+z), half width W at the ball and the
    # heel narrowed by `taper`. At the sole it is the whole foot; climbing, the toe box closes (F falls) and the
    # heel tapers into the boot's shaft, whose ellipse is the loop once F = B = r and W = 0.94 r — the shaft loft
    # carries on from that ring with the same vertices, so there is no seam at the ankle (the old boot was a foot
    # blob and a shaft cylinder: the two surfaces cut each other in a ragged ring).
    FOOT_GROUND = -float(spec.get("ground_lift", 0.0))   # the mesh frame's ground plane (the lift below)
    FOOT_SIDES = 22

    # The boot: the toe box, the instep, the heel counter into the shaft ellipse at 0.0380.
    BOOT_SECTIONS = (
        (0.0042, 0.0536, 0.0190, 0.0158, 0.80, 2.40),   # the bottom, on the sole
        (0.0080, 0.0530, 0.0190, 0.0160, 0.80, 2.40),
        (0.0126, 0.0504, 0.0189, 0.0158, 0.82, 2.35),   # the toe box rounds down
        (0.0164, 0.0452, 0.0188, 0.0158, 0.85, 2.30),
        (0.0204, 0.0374, 0.0187, 0.0161, 0.88, 2.28),   # the instep
        (0.0246, 0.0298, 0.0186, 0.0166, 0.92, 2.24),
        (0.0288, 0.0240, 0.0184, 0.0172, 0.96, 2.18),
        (0.0330, 0.0198, 0.0180, 0.0178, 1.00, 2.10),
        (0.0372, 0.0156, 0.0156, 0.0166, 1.00, 2.00),   # the collar's own ellipse: x half r, z half 0.94 r
    )
    # The low shoe stays under the trouser hem (its bottom edge is 0.0347 above the ground): the ankle part is
    # cut low and only the toe box rises.
    LOW_SECTIONS = (
        (0.0042, 0.0500, 0.0185, 0.0150, 0.78, 2.40),
        (0.0080, 0.0495, 0.0185, 0.0152, 0.78, 2.40),
        (0.0130, 0.0468, 0.0182, 0.0150, 0.80, 2.35),
        (0.0175, 0.0415, 0.0178, 0.0148, 0.82, 2.30),
        (0.0220, 0.0360, 0.0176, 0.0146, 0.85, 2.30),
        (0.0260, 0.0320, 0.0176, 0.0146, 0.88, 2.30),
        (0.0300, 0.0296, 0.0178, 0.0148, 0.90, 2.30),
        (0.0335, 0.0286, 0.0182, 0.0150, 0.92, 2.30),   # the top edge, under the hem's bottom
        (0.0344, 0.0240, 0.0150, 0.0110, 1.00, 2.00),   # rolled in onto the leg, hidden by the trousers
    )
    # The boot's collar: an ankle boot, not a tall rubber shaft. The shaft that climbed to 0.0790 with a turned-over
    # cuff read as a wellington ("kalosz"); a combat boot ends just above the ankle and the trousers leave it there
    # (the hem cuff sits inside the collar). The last ring rolls in onto the trouser leg, so the cap is hidden.
    # the first ring is the boot's own top section (0.0166 at 0.0372) so the collar starts on the same vertices:
    # an earlier version of this ring was narrower than the section below and left a visible step at the ankle.
    BOOT_SHAFT = ((0.0372, 0.0166), (0.0410, 0.0162), (0.0450, 0.0161), (0.0492, 0.0161),
                  (0.0502, 0.0159), (0.0508, 0.0130))

    def shoe_at(sections, y):
        """(F, B, W, taper, p) at height y above the ground, between the sections; held at the ends."""
        if y <= sections[0][0]:
            return sections[0][1:]
        for a, b in zip(sections, sections[1:]):
            if y <= b[0]:
                t = (y - a[0]) / (b[0] - a[0])
                return tuple(a[k] + (b[k] - a[k]) * t for k in range(1, 6))
        return sections[-1][1:]

    def foot_bone(z):
        """The Foot/Toe blend along the foot: the ball (z -0.030..-0.012) mixes the two bones."""
        t = 0.0 if z >= -0.0120 else (1.0 if z <= -0.0300 else (-0.0120 - z) / 0.0180)
        t = t * t * (3.0 - 2.0 * t)
        if t <= 0.0:
            return {"Foot" + side: 1.0}
        if t >= 1.0:
            return {"Toe" + side: 1.0}
        return {"Foot" + side: 1.0 - t, "Toe" + side: t}

    def foot_weights(pt):
        """Foot/Toe along the foot, swinging into the leg chain (leg_weights by height) as the shell climbs from
        the instep into the shaft."""
        h = pt.y - FOOT_GROUND
        shaft = 0.0 if h <= 0.0250 else (1.0 if h >= 0.0380 else (h - 0.0250) / 0.0130)
        shaft = shaft * shaft * (3.0 - 2.0 * shaft)
        w = {}
        if shaft < 0.999:
            for name, val in foot_bone(pt.z).items():
                w[name] = w.get(name, 0.0) + val * (1.0 - shaft)
        if shaft > 0.001:
            for name, val in leg_w(pt.y).items():
                w[name] = w.get(name, 0.0) + val * shaft
        return w

    def foot_weights_y(y):
        """foot_weights on the instep, by height alone: the toe cap bends with the toe, the lacing with the foot."""
        return foot_weights(Vector((ankle[0], y, -0.036 + 1.1 * max(0.0, y - FOOT_GROUND - 0.0090))))

    def shoe_shell(sections, material, sides=FOOT_SIDES, caps=(True, True)):
        """A shoe shell stacked in horizontal rings: sections as (height above the ground, F, B, W, taper, p)."""
        ring_pts, ring_vs, ring_c = [], [], []
        for y, F, B, W, taper, p in sections:
            low = max(0.0, min(1.0, (0.0372 - y) / 0.0100))
            F, W = F * (1.0 - 0.09 * low), W * (1.0 - 0.07 * low)      # a foot is a seventh of the height
            pts = []
            for k in range(sides):
                a = 2.0 * math.pi * k / sides
                c, s = math.cos(a), math.sin(a)
                w_k = W * (1.0 - (1.0 - taper) * max(0.0, -c) ** 2) * girth
                px = math.copysign(abs(s) ** (2.0 / p), s) * w_k
                pz = math.copysign(abs(c) ** (2.0 / p), c) * (F if c >= 0.0 else B) * girth
                pts.append(Vector((ankle[0] + px, y + FOOT_GROUND, -pz)))
            ring_pts.append(pts)
            ring_vs.append([vert(pt, foot_weights(pt)) for pt in pts])
            ring_c.append((sum(p.x for p in pts) / sides, sum(p.z for p in pts) / sides))
        for i in range(len(sections) - 1):
            for k in range(sides):
                j = (k + 1) % sides
                quad = [ring_vs[i][k], ring_vs[i][j], ring_vs[i + 1][j], ring_vs[i + 1][k]]
                pts = [ring_pts[i][k], ring_pts[i][j], ring_pts[i + 1][j], ring_pts[i + 1][k]]
                c = (pts[0] + pts[1] + pts[2] + pts[3]) * 0.25
                cx = 0.5 * (ring_c[i][0] + ring_c[i + 1][0])
                cz = 0.5 * (ring_c[i][1] + ring_c[i + 1][1])
                face(quad, material, Vector((c.x - cx, 0.0, c.z - cz)))
        for end, sign, wanted in ((0, -1.0, caps[0]), (len(sections) - 1, 1.0, caps[1])):
            if not wanted:
                continue
            y = sections[end][0] + FOOT_GROUND
            cv = vert(Vector((ring_c[end][0], y, ring_c[end][1])), foot_weights(Vector((ankle[0], y, 0.0))))
            vs = ring_vs[end]
            for k in range(sides):
                j = (k + 1) % sides
                face([cv, vs[k], vs[j]], material, Vector((0.0, sign, 0.0)))

    def sole_sections(upper):
        """The sole: one rubber slab under the whole foot, a welt's width proud of the upper, the bottom rounded
        and the top tucked into the upper."""
        f0 = shoe_at(upper, 0.0042)
        ft = shoe_at(upper, 0.0078)
        welt = tuple(v + 0.0009 for v in f0[:3]) + f0[3:]
        small = tuple(v - 0.0004 for v in welt[:3]) + welt[3:]
        tucked = tuple(v - 0.0002 for v in ft[:3]) + ft[3:]
        return ((0.0002,) + small, (0.0010,) + welt, (0.0028,) + welt, (0.0044,) + welt, (0.0058,) + tucked)

    shoe_shell(LOW_SECTIONS, SHOES_LOW)
    # the low shoe's lacing over the instep, the eyelet rows either side of it and the seam of the toe cap
    def on_shoe(x, y, lift=0.0004):
        F, _B, W, taper, power = shoe_at(LOW_SECTIONS, y)
        low = max(0.0, min(1.0, (0.0372 - y) / 0.0100))
        F, W = F * (1.0 - 0.09 * low), W * (1.0 - 0.07 * low) * taper
        z = F * (1.0 - min(0.98, abs(x) / W) ** power) ** (1.0 / power)
        return Vector((ankle[0] + x * girth, y + FOOT_GROUND + lift, -z * girth - lift))
    for _i in range(5):
        _y = 0.0165 + 0.0036 * _i
        for f_ in loft([(on_shoe(_x, _y + 0.0012 * (_x / 0.0065 if _i % 2 else -_x / 0.0065)), 0.00080)
                        for _x in (-0.0065, -0.0035, 0.0, 0.0035, 0.0065)], SHOES_LOW, foot_weights_y, sides=5):
            shade_of.update((v, 1.35) for v in f_.verts)
    for _s in (1.0, -1.0):
        seam([on_shoe(_s * 0.0078, 0.0150 + 0.0170 * k / 5.0, 0.0002) for k in range(6)], SHOES_LOW, foot_weights_y)
    seam([on_shoe(0.0125 * (k / 4.0 - 1.0), 0.0128 - 0.0040 * (k / 4.0 - 1.0) ** 2, 0.0001) for k in range(9)], SHOES_LOW,
         foot_weights_y)
    shoe_shell(BOOT_SECTIONS, SHOES_BOOT, caps=(True, False))
    shoe_shell(sole_sections(BOOT_SECTIONS), SOLE)
    # the heel block: its own rubber block under the back of the boot, so the profile has a step at the arch
    box((ankle[0], 0.0034 + FOOT_GROUND, 0.0122), (0.0166 * girth, 0.0034, 0.0094), SOLE, "Foot" + side)

    loft([(Vector((ankle[0], y + FOOT_GROUND, 0.0)), r * girth) for y, r in BOOT_SHAFT], SHOES_BOOT, leg_w,
         sides=FOOT_SIDES, depth=0.94, cap=(False, True))

    def shaft_radius(h):
        for (y0, r0), (y1, r1) in zip(BOOT_SHAFT, BOOT_SHAFT[1:]):
            if h <= y1:
                return (r0 + (r1 - r0) * (h - y0) / (y1 - y0)) * girth
        return BOOT_SHAFT[-1][1] * girth

    # Laces: five cords up the front of the collar, each following the collar's own curve a shade proud of it
    # (the old bars were flat boxes: they floated off the round shaft at their ends).
    for _lh in (0.0390, 0.0415, 0.0440, 0.0465, 0.0490):
        _lr = shaft_radius(_lh)
        _rz = _lr * 0.94
        loft([(Vector((ankle[0] + _t * _lr * 0.62, _lh + FOOT_GROUND,
                       -_rz * math.sqrt(1.0 - (_t * 0.62) ** 2) - 0.0005)), 0.00072, 1.0, 1.0)
              for _t in (-1.0, -0.5, 0.0, 0.5, 1.0)], SHOES_BOOT, leg_w, sides=6, cap=(True, True))

# ---- the leather jacket (the hero's look: the GTA 2 protagonist's reference sheet and render) ---------------------
# A shell over the shirt from a hem just above the belt to the shoulder top and round the neck, open at the front in
# a V that is zipped shut up to the chest (so the T-shirt shows at the throat): a turned collar round the neck, the
# zip and its pull on the closed part, a slanted zip pocket on the left chest and a yoke seam across the back. Its
# own material (ped_jacket, the outfit bit kPedJacket) comes with its own sleeves — the long ped_sleeve_jacket or the
# rolled ped_sleeve_rolled — so the jacket and its sleeves take one colour (PedSlot slot 6, outerwear) and one
# leather tile. The shell stands JACKET_SLACK off the shirt: a leather jacket is a thick garment, and the slack has
# to clear the placket and the buttons the shirt carries under it.
JACKET_SLACK = 0.0042


def jacket_section(y, slack=JACKET_SLACK):
    return garment_section(y, slack)


def loose_cut(slack, extra=()):
    """A loose garment's section(y): `slack` over the body, and more of it in the `extra` places (height, spread, amount) —
    the cloth that bags over a ribbed hem or is drawn in by a belt."""
    def section(y):
        hx, hz = loose_section(y, slack)
        more = sum(amount * bell(y, at, wide) for at, wide, amount in extra)
        # over the shoulders the slack thins out: the coat hangs from them
        more -= 0.35 * slack * step(torso[1] + 0.052, torso[1] + 0.074, y)
        return hx + more, hz + more
    return section


def welt(points, front, material, bone=torso_weights, wide=0.0034, high=0.0012, dark=0.55):
    """A narrow strip of cloth or metal sewn along a line of (x, y): a pocket's welt, a zip."""
    line = []
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        n = max(1, int(round(math.hypot(x1 - x0, y1 - y0) / 0.0040)))
        line += [(x0 + (x1 - x0) * k / n, y0 + (y1 - y0) * k / n) for k in range(n)]
    line.append(points[-1])
    built = loft([(Vector((x, y, front(x, y) - 0.0003)), wide * 0.5, 1.0, high / (wide * 0.5)) for x, y in line], material, bone, sides=8)
    return built


def cloth_seam(points, tree_front, material, bone=torso_weights, radius=0.00042, shade=0.5, step_=0.0035):
    """A line of stitching through the (x, y) points on a garment's front."""
    line = []
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        n = max(1, int(round(math.hypot(x1 - x0, y1 - y0) / step_)))
        line += [(x0 + (x1 - x0) * k / n, y0 + (y1 - y0) * k / n) for k in range(n)]
    line.append(points[-1])
    return seam([(x, y, tree_front(x, y)) for x, y in line], material, bone, radius=radius, shade=shade)


def back_seam(tree, y, material, a0=2.05, dip=0.004, n=22):
    """The yoke's seam across the shoulder blades."""
    seam([around(tree, a0 + (2.0 * math.pi - 2.0 * a0) * k / n, y - dip * math.sin(math.pi * k / n)) for k in range(n + 1)],
         material, torso_weights, shade=0.5)


def hem_line(tree, y, material, gap=0.0, bone=torso_weights, n=44):
    """The stitching round a garment's hem, `gap` the angle left open in front."""
    seam([around(tree, gap + (2.0 * math.pi - 2.0 * gap) * k / n, y) for k in range(n + 1)], material, bone, shade=0.6)


def patch_rows(rows):
    """A patch's outline with a row every 5 mm and a last one right beside each end, where the edge turns down."""
    dense = []
    for a, b in zip(rows, rows[1:]):
        n = max(1, int(round(abs(b[0] - a[0]) / 0.0050)))
        dense += [tuple(u + (v - u) * k / n for u, v in zip(a, b)) for k in range(n)]
    dense.append(rows[-1])

    def beside(a, b):
        k = min(0.4, 0.0009 / max(1e-6, abs(b[0] - a[0])))
        return tuple(u + (v - u) * k for u, v in zip(a, b))
    return [dense[0], beside(dense[0], dense[1])] + dense[1:-1] + [beside(dense[-1], dense[-2]), dense[-1]]


def patch_columns(cols, half):
    """Where a patch's columns lie (-1..1): even across it, and one a millimetre inside each side."""
    k = 1.0 - min(0.3, 0.0009 / half)
    return [-1.0] + [k * (2.0 * i / (cols - 2) - 1.0) for i in range(cols - 1)] + [1.0]


def front_patch(material, rows, slack, lift, bone=None, cols=8, *, front):
    """A raised panel lying on a garment shell's front — a kangaroo pocket, a chest pocket, a placket: rows of
    (y, x centre, half width) from the bottom to the top; every point sits on the shell's own ellipse at that x,
    lifted `lift` metres forward. Along its outline the panel turns down over a millimetre and ends inside the shell,
    the edge of a piece of cloth sewn on."""
    if bone is None:
        bone = lambda pt: torso_weights(pt.y)
    rows = patch_rows(rows)
    n = len(rows)
    grid_pts, grid_vs = [], []
    for i, (y, xc, halfw) in enumerate(rows):
        pts = []
        for k, t in enumerate(patch_columns(cols, halfw)):
            x = xc + t * halfw
            f = 0.0 if i in (0, n - 1) or k in (0, cols) else 1.0
            pts.append(Vector((x, y, front(x, y, slack) - lift * f + 0.0012 * (1.0 - f))))
        grid_pts.append(pts)
        grid_vs.append([vert(pt, bone(pt)) for pt in pts])
        for k, v in enumerate(grid_vs[-1]):         # the edge of the piece lies in its own shade, like a stitched seam
            if i in (0, n - 1) or k in (0, cols):
                shade_of[v] = 0.42
    for i in range(n - 1):
        for k in range(cols):
            quad = [grid_vs[i][k], grid_vs[i][k + 1], grid_vs[i + 1][k + 1], grid_vs[i + 1][k]]
            c = (grid_pts[i][k] + grid_pts[i][k + 1] + grid_pts[i + 1][k + 1] + grid_pts[i + 1][k]) * 0.25
            face(quad, material, Vector((c.x * 0.6, 0.0, -1.0)))


def back_patch(material, rows, slack, lift, bone=None, cols=10, section=None, tree=None):
    """A raised panel on a garment shell's back — the hoodie's hood lying down the back, a back sail: rows of
    (y, half arc) from the bottom to the top, in radians about the spine (0 is the middle of the back); the edges
    fade back into the shell the way front_patch's do."""
    if bone is None:
        bone = lambda pt: torso_weights(pt.y)
    section = section or garment_section
    rows = patch_rows(rows)
    n = len(rows)
    grid_pts, grid_vs = [], []
    for i, (y, half_arc) in enumerate(rows):
        hx, hz = section(y, slack)
        pts = []
        for k, t in enumerate(patch_columns(cols, half_arc * hx)):
            a = math.pi - t * half_arc
            f = 0.0 if i in (0, n - 1) or k in (0, cols) else 1.0
            l = lift * f - 0.0012 * (1.0 - f)
            pts.append(Vector((-math.sin(a) * (hx + l), y, -math.cos(a) * (hz + l))) if tree is None else around(tree, -a, y, l))
        grid_pts.append(pts)
        grid_vs.append([vert(pt, bone(pt)) for pt in pts])
        for k, v in enumerate(grid_vs[-1]):         # the edge of the piece lies in its own shade, like a stitched seam
            if i in (0, n - 1) or k in (0, cols):
                shade_of[v] = 0.42
    for i in range(n - 1):
        for k in range(cols):
            quad = [grid_vs[i][k], grid_vs[i][k + 1], grid_vs[i + 1][k + 1], grid_vs[i + 1][k]]
            c = (grid_pts[i][k] + grid_pts[i][k + 1] + grid_pts[i + 1][k + 1] + grid_pts[i + 1][k]) * 0.25
            face(quad, material, Vector((c.x, 0.0, c.z)))


def turned_collar(material, shell, stand, fold_back, fold_front, throat, leaf, tip, lift=0.0026, cols=34):
    """A shirt's or a jacket's collar: a stand round the neck, folded over along its top edge, whose leaf lies down on the
    shoulders and ends in a point on either side of the open throat. `stand` is its (half width, half depth), `throat`
    the angle it opens at, `fold_back` / `fold_front` the heights of the fold, `leaf` how far the leaf reaches out, `tip`
    the (x, y) of the point. The leaf is dropped onto the garment (`shell`, over()), so it follows its slope."""
    hx, hz = stand

    def drop(q, a, front, extra):
        """`q` raised off the garment to `extra` at least, looking down and in at the shoulder or, in front, back at the chest."""
        d = Vector((0.55 * math.sin(a), -1.0, 0.55 * math.cos(a))) * (1.0 - front) + Vector((0.0, -0.25, 1.0)) * front
        d = d.normalized()
        hit = shell.ray_cast(q - d * 0.05, d, 0.12)
        if hit[0] is None or abs(Vector(hit[0]).dot(d) - q.dot(d)) > 0.016:
            return q, None
        return q, Vector(hit[0]) - d * extra

    grid = []
    angles = [throat + (2.0 * math.pi - 2.0 * throat) * i / (cols - 1.0) for i in range(cols)]
    angles = [angles[0]] + angles + [angles[-1]]
    for i, a in enumerate(angles):
        closed = i in (0, len(angles) - 1)              # the leaf's cut edge at the throat, turned in
        side = min(a, 2.0 * math.pi - a)
        f = 1.0 - step(throat, throat + 0.95, side)
        top = fold_front + (fold_back - fold_front) * step(throat, 2.0, side)
        dx, dz = -math.sin(a), -math.cos(a)
        foot = torso[1] + 0.0722
        line = [Vector((dx * hx, foot, dz * hz)), Vector((dx * (hx - 0.0006), top - 0.0012, dz * (hz - 0.0006))),
                Vector((dx * (hx + 0.0008), top, dz * (hz + 0.0008))),
                Vector((dx * (hx + 0.0026), top - 0.0010, dz * (hz + 0.0026)))]
        out_ = Vector((dx * (hx + leaf), torso[1] + 0.070, dz * (hz + leaf * 0.92)))
        point = Vector((math.copysign(tip[0], dx), tip[1], -0.050))
        end = out_.lerp(point, f ** 1.25)
        _q, laid = drop(end, a, step(0.15, 0.6, f), lift)
        end = laid if laid is not None else end
        for k in (1, 2, 3):
            u = k / 3.0
            q = line[3].lerp(end, u) + Vector((dx * 0.3, 0.55, dz * 0.3)) * (0.0016 * math.sin(math.pi * u))
            _q, laid = drop(q, a, step(0.15, 0.6, f), lift)
            if laid is not None and k < 3 and (laid - q).dot(Vector((dx * 0.5, 1.0, dz * 0.5))) > 0.0:
                q = laid
            line.append(q if k < 3 else end)
        inward = drop(end, a, step(0.15, 0.6, f), -0.0006)[1]
        line.append(inward if inward is not None else end - Vector((0.0, lift, 0.0)))
        if closed:
            for k in (2, 3):
                line[k] = line[1].copy()
            for k in (4, 5, 6):
                low = drop(line[k], a, step(0.15, 0.6, f), -0.0024)[1]
                line[k] = low if low is not None else line[1]
        grid.append(line)
    vs = [[vert(q, torso_weights(min(q.y, torso[1] + 0.074))) for q in line] for line in grid]
    for i, line in enumerate(vs):
        shade_of[line[-1]] = 0.45
        shade_of[line[0]] = 0.6
        if i in (0, len(vs) - 1):
            shade_of.update((v, 0.85) for v in line[2:])
    mid = len(grid) // 2
    n = (grid[mid + 1][5] - grid[mid][5]).cross(grid[mid][6] - grid[mid][5])
    turn = 1.0 if n.y > 0.0 else -1.0
    for i in range(len(grid) - 1):
        for k in range(len(grid[0]) - 1):
            q = (grid[i][k], grid[i + 1][k], grid[i + 1][k + 1], grid[i][k + 1])
            n = (q[2] - q[0]).cross(q[3] - q[1]) * turn
            if n.length < 1e-12:
                continue
            corners = list(dict.fromkeys((vs[i][k], vs[i + 1][k], vs[i + 1][k + 1], vs[i][k + 1])))
            if len(corners) > 2:
                face(corners, material, n)


turned_collar(COLLAR, over({SHIRT}), (0.0262 * girth, 0.0236 * girth), torso[1] + 0.0862, torso[1] + 0.0785, 0.50, 0.0068,
              (0.0168 * girth, torso[1] + 0.0560), lift=0.0020)

def vee(closed, points):
    """Half the opening of a front that is shut up to `closed`, then runs through the (height, half width) points."""
    knots = [(closed, 0.0)] + list(points)

    def gap(y):
        if y <= closed:
            return 0.0
        for (y0, g0), (y1, g1) in zip(knots, knots[1:]):
            if y <= y1:
                return g0 + (g1 - g0) * (y - y0) / (y1 - y0)
        return knots[-1][1]
    return gap


_jk_hem, _jk_cuff = waist - 0.0165, _wr[1] + 0.0085
tailored_top(lambda y: tuple(v + 0.0010 * bell(y, waist - 0.004, 0.006) for v in jacket_section(y)),
             _jk_hem, sleeve_radii(0.0147, 0.0146, 0.0132, 0.0126, _jk_cuff), (0.0322 * girth, 0.0290 * girth), JACKET,
             [(SLEEVE_JACKET, _jk_cuff, 0.0), (SLEEVE_ROLLED, ROLL_Y, 0.0)],
             torso_drape(1.15, _jk_hem), arm_drape(1.2, _jk_cuff), drop=0.0015,
             gap=vee(torso[1] + 0.006, ((torso[1] + 0.014, 0.0040), (torso[1] + 0.034, 0.0118), (torso[1] + 0.054, 0.0178),
                                        (torso[1] + 0.069, 0.0208))), thick=0.0014)
jacket_front = front_of({JACKET})
_jacket_tree = over({JACKET})

# the collar: turned down over the shoulders, its points on the chest either side of the V (the official render)
turned_collar(JACKET, over({JACKET, SLEEVE_JACKET, SHIRT, COLLAR_CREW}), (0.0318 * girth, 0.0286 * girth), torso[1] + 0.0890, torso[1] + 0.0790,
              0.60, 0.0082, (0.0262 * girth, torso[1] + 0.0500), lift=0.0018)

# the zip on the closed part of the front and its pull at the top
welt([(0.0, _jk_hem + 0.0010), (0.0, torso[1] + 0.0110)], jacket_front, ZIP, wide=0.0046, high=0.0014)
for _sx in (1.0, -1.0):                                     # the leather turned back beside it, and its stitching up the V
    cloth_seam([(_sx * 0.0052, _jk_hem + 0.002), (_sx * 0.0052, torso[1] + 0.006), (_sx * 0.0100, torso[1] + 0.018), (_sx * 0.0158, torso[1] + 0.034)],
               jacket_front, JACKET)
_pull_y = torso[1] + 0.0075
box((0.0, _pull_y, jacket_front(0.0, _pull_y) - 0.0020), (0.0036, 0.0085, 0.0020), ZIP, torso_weights(_pull_y))
# the slanted chest zip pocket on the left of the chest (the reference sheet's left breast)
_px0, _py0 = 0.0215 * girth, torso[1] + 0.0225
_px1, _py1 = 0.0285 * girth, torso[1] + 0.0430
welt([(_px0, _py0), (_px1, _py1)], jacket_front, ZIP, wide=0.0036)
box((_px1 + 0.0004, _py1 + 0.0010, jacket_front(_px1, _py1) - 0.0018), (0.0030, 0.0062, 0.0018), ZIP, torso_weights(_py1), tilt=-0.20)
for _sx in (1.0, -1.0):                                     # the hand pockets' welts
    welt([(_sx * 0.0235 * girth, waist - 0.0020), (_sx * 0.0325 * girth, waist + 0.0180)], jacket_front, JACKET, wide=0.0046, high=0.0015)
    cloth_seam([(_sx * 0.0207 * girth, waist - 0.0015), (_sx * 0.0297 * girth, waist + 0.0185)], jacket_front, JACKET, radius=0.0006, shade=0.4)
back_seam(_jacket_tree, torso[1] + 0.0440, JACKET)
hem_line(_jacket_tree, _jk_hem + 0.0065, JACKET, gap=0.10)

# ---- the second outfit: hoodie, sweater, bomber, long coat and overshirt (turn 977) -----------------------------
# Five more garments, tailored the way the leather jacket is (tailored_top), with their collars, ribs, pockets and seams
# laid onto the cloth itself (front_of, around). Every
# garment material is the outerwear slot 6 (models3d_draw.cpp PedSlot), so a look's palette paints the whole
# garment one colour the way the sprite art paints its jacket or hoodie, and the renderer draws only the one its
# outfit bit names (kPedHoodie, kPedSweater, kPedBomber, kPedCoat, kPedOvershirt).

# --- the hooded sweatshirt: a closed pullover, its hem over the hips with a ribbed band, a kangaroo pocket on the
# belly, the hood lying down the upper back (a raised saddle from the collar to the shoulder blades), drawstrings
# from the neckline and a ribbed crew neck.
HOODIE_SLACK = 0.0050
_hoodie_hem = pelvis[1] - 0.012
_hd_top, _hd_cuff = _hoodie_hem + 0.0165, _wr[1] + 0.0165       # the tops of its ribbed hem and cuffs: the cloth bags over them
tailored_top(loose_cut(HOODIE_SLACK, ((_hd_top + 0.0045, 0.0060, 0.0024),)), _hd_top - 0.0014,
             sleeve_radii(0.0149, 0.0152, 0.0139, 0.0137, _hd_cuff), (0.0258 * girth, 0.0244 * girth), HOODIE,
             [(SLEEVE_HOODIE, _hd_cuff - 0.0016, 0.0)], torso_drape(1.3, _hd_top), arm_drape(1.35, _hd_cuff), drop=0.0035,
             melt=0.0130, thick=0.0018)
hoodie_front = front_of({HOODIE})


def hem_ribs(material, y0, y1, slack, ribs=52):
    rib_band([(y, *loose_section(y, slack + d)) for y, d in ((y0 - 0.0004, -0.0016), (y0, 0.0004), ((y0 + y1) * 0.5, 0.0010),
                                                            (y1, 0.0006), (y1 + 0.0008, -0.0022))],
             material, torso_weights, ribs)


hem_ribs(HOODIE, _hoodie_hem - 0.0005, _hd_top, HOODIE_SLACK - 0.0006)
_hoodie_tree = over({HOODIE})
back_patch(HOODIE, [                                        # the hood, lying on the back: a bag that ends in a blunt point
    (torso[1] + 0.0300, 0.10), (torso[1] + 0.0330, 0.34), (torso[1] + 0.0390, 0.60), (torso[1] + 0.0480, 0.80),
    (torso[1] + 0.0580, 0.86), (torso[1] + 0.0680, 0.74)], 0.0, 0.0046, cols=16, tree=_hoodie_tree)
turned_collar(HOODIE, over({HOODIE, SLEEVE_HOODIE}), (0.0300 * girth, 0.0280 * girth), torso[1] + 0.0900, torso[1] + 0.0800,
              0.30, 0.0175, (0.0125 * girth, torso[1] + 0.0610), lift=0.0050)       # and its opening, rolled round the neck
front_patch(HOODIE, [                                       # the kangaroo pocket
    (_hoodie_hem + 0.012, 0.0, 0.026 * girth),
    (_hoodie_hem + 0.019, 0.0, 0.031 * girth),
    (_hoodie_hem + 0.028, 0.0, 0.033 * girth),
    (_hoodie_hem + 0.038, 0.0, 0.032 * girth),
    (_hoodie_hem + 0.048, 0.0, 0.028 * girth),
    (_hoodie_hem + 0.056, 0.0, 0.021 * girth),
], HOODIE_SLACK, 0.0022, cols=14, front=hoodie_front)
for _sx in (1.0, -1.0):                                     # its slanted mouths are stitched twice
    cloth_seam([(_sx * 0.0215 * girth, _hoodie_hem + 0.0540), (_sx * 0.0300 * girth, _hoodie_hem + 0.0400)], lambda x, y: hoodie_front(x, y) - 0.0021, HOODIE)
for _sx in (1.0, -1.0):                                     # the two drawstrings from the neckline
    _dx0 = _sx * 0.0108 * girth
    _dz0 = -0.0274 * girth * math.sqrt(max(0.0, 1.0 - (_dx0 / (0.0316 * girth)) ** 2)) - 0.0014
    loft([(Vector((_dx0, torso[1] + 0.0748, _dz0)), 0.0012),
          (Vector((_dx0 * 1.06, torso[1] + 0.0580,
                   hoodie_front(_dx0 * 1.06, torso[1] + 0.0580) - 0.0009)), 0.0012),
          (Vector((_dx0 * 1.12, torso[1] + 0.0390,
                   hoodie_front(_dx0 * 1.12, torso[1] + 0.0390) - 0.0008)), 0.0010)],
         HOODIE, torso_weights, sides=5, cap=(True, True))
rib_band([(torso[1] + _y, _r * girth, _r * 1.04 * girth) for _y, _r in (   # the ribbed crew neck
    (0.0744, 0.0318), (0.0802, 0.0312), (0.0846, 0.0298), (0.0860, 0.0284), (0.0850, 0.0268), (0.0800, 0.0262))],
    HOODIE, "Chest", 34)

# --- the knit sweater: the same pullover pattern, no hood and no pocket: a taller ribbed hem, a ribbed hem and
# cuffs, a thick ribbed crew neck and a raised cable band down the middle of the chest.
SWEATER_SLACK = 0.0042
_sweater_hem = pelvis[1] - 0.010
_sw_top, _sw_cuff = _sweater_hem + 0.0205, _wr[1] + 0.0165
tailored_top(loose_cut(SWEATER_SLACK, ((_sw_top + 0.0040, 0.0055, 0.0020),)), _sw_top - 0.0014,
             sleeve_radii(0.0144, 0.0147, 0.0133, 0.0130, _sw_cuff), (0.0252 * girth, 0.0240 * girth), SWEATER,
             [(SLEEVE_SWEATER, _sw_cuff - 0.0016, 0.0)], torso_drape(1.0, _sw_top), arm_drape(1.15, _sw_cuff), drop=0.0010,
             thick=0.0016)
sweater_front = front_of({SWEATER})
hem_ribs(SWEATER, _sweater_hem - 0.0005, _sw_top, SWEATER_SLACK - 0.0002)
rib_band([(torso[1] + _y, _r * girth, _r * 1.04 * girth) for _y, _r in (
    (0.0740, 0.0312), (0.0808, 0.0305), (0.0860, 0.0290), (0.0874, 0.0276), (0.0862, 0.0262), (0.0800, 0.0256))],
    SWEATER, "Chest", 34)
for _xc in (-0.0150, 0.0, 0.0150):                         # three knitted cables down the chest: two plaited strands each
    for _phase in (0.0, math.pi):
        _cable = []
        for _k in range(23):
            _y = waist + 0.002 + (torso[1] + 0.056 - waist - 0.002) * _k / 22.0
            _x = _xc * girth + 0.0026 * math.sin(_k * 1.05 + _phase)
            _cable.append((Vector((_x, _y, sweater_front(_x, _y) - 0.0004 - 0.0007 * math.cos(_k * 1.05 + _phase))),
                           0.0021))
        SHADE_FREE.update(loft(_cable, SWEATER, torso_weights, sides=5, cap=False))

# --- the bomber jacket: hip length, a ribbed waistband and cuffs, a zip closed to the chest and open in a V at the
# throat, a ribbed stand collar, a left-chest zip pocket and two slanted welt pockets.
BOMBER_SLACK = 0.0054
_bomber_hem = pelvis[1] - 0.004
_bm_top, _bm_cuff = _bomber_hem + 0.0205, _wr[1] + 0.0160
tailored_top(loose_cut(BOMBER_SLACK, ((_bm_top + 0.0060, 0.0080, 0.0034),)), _bm_top - 0.0014,
             sleeve_radii(0.0152, 0.0160, 0.0147, 0.0146, _bm_cuff), (0.0262 * girth, 0.0244 * girth), BOMBER,
             [(SLEEVE_BOMBER, _bm_cuff - 0.0016, 0.0)], torso_drape(1.35, _bm_top), arm_drape(1.4, _bm_cuff), drop=0.0025,
             melt=0.0120, gap=vee(torso[1] + 0.044, ((torso[1] + 0.056, 0.0062), (torso[1] + 0.070, 0.0128), (torso[1] + 0.080, 0.0150))),
             thick=0.0016)
bomber_front = front_of({BOMBER})
_bomber_tree = over({BOMBER})
hem_ribs(BOMBER, _bomber_hem - 0.0005, _bm_top, BOMBER_SLACK)
bomber_front = front_of({BOMBER})
hood([                                                      # the ribbed stand collar, open at the throat
    (torso[1] + 0.0718, 0.0320 * girth, 0.0288 * girth),
    (torso[1] + 0.0774, 0.0336 * girth, 0.0302 * girth),
    (torso[1] + 0.0834, 0.0332 * girth, 0.0298 * girth),
    (torso[1] + 0.0862, 0.0314 * girth, 0.0282 * girth),
], BOMBER, "Chest", t0=0.82, sides=14, crown=False)
welt([(0.0, _bomber_hem + 0.0005), (0.0, torso[1] + 0.0480)], bomber_front, BOMBER_ZIP, wide=0.0044, high=0.0014)
for _sx in (1.0, -1.0):
    cloth_seam([(_sx * 0.0056, _bm_top + 0.0030), (_sx * 0.0056, torso[1] + 0.044), (_sx * 0.0120, torso[1] + 0.058)], bomber_front, BOMBER)
    # the player's red jacket of the concept sketch: two patch pockets on the chest with pointed, buttoned flaps
    _px = _sx * 0.0255 * girth
    front_patch(BOMBER, [(torso[1] + 0.0110, _px, 0.0112 * girth), (torso[1] + 0.0135, _px, 0.0130 * girth), (torso[1] + 0.0330, _px, 0.0130 * girth)],
                0.0, 0.0014, cols=8, front=bomber_front)
    front_patch(BOMBER, [(torso[1] + 0.0225, _px, 0.0020 * girth), (torso[1] + 0.0262, _px, 0.0136 * girth), (torso[1] + 0.0355, _px, 0.0138 * girth)],
                0.0, 0.0026, cols=10, front=bomber_front)
    sphere((_px, torso[1] + 0.0262, bomber_front(_px, torso[1] + 0.0262) - 0.0028), 0.0017, BOMBER_ZIP, torso_weights(torso[1] + 0.0262),
           rings=3, sides=8, scale=(1.0, 1.0, 0.4))
    # and the slanted welts of the hand pockets
    welt([(_sx * 0.0240 * girth, _bm_top + 0.0040), (_sx * 0.0335 * girth, _bm_top + 0.0240)], bomber_front, BOMBER, wide=0.0046, high=0.0015)
    cloth_seam([(_sx * 0.0212 * girth, _bm_top + 0.0045), (_sx * 0.0307 * girth, _bm_top + 0.0245)], bomber_front, BOMBER, radius=0.0006, shade=0.4)
box((0.0, torso[1] + 0.0445, bomber_front(0.0, torso[1] + 0.0430) - 0.0020), (0.0036, 0.0085, 0.0020), BOMBER_ZIP, torso_weights(torso[1] + 0.0445))
back_seam(_bomber_tree, torso[1] + 0.0440, BOMBER)

# --- the parka: closed from the neck to the hips and a short skirt over the seat, no longer: the sprite draws the
# trousers striding out from under every coat (its weights blend from the torso chain to the thighs), a
# raised button placket, a belt with a brass buckle, a wide turned collar with lapels and two welt pockets.
COAT_SLACK = 0.0050
_coat_y0 = pelvis[1] + 0.002
_coat_y1 = pelvis[1] - 0.034
_coat_hx0, _coat_hz0 = loose_section(_coat_y0, COAT_SLACK)
_coat_hx1, _coat_hz1 = _coat_hx0 + 0.0048, _coat_hz0 + 0.0044


def coat_bone(point):
    """The coat's skin weights: the torso chain above the hips; below them the skirt follows the thigh on its own
    side (half and half on the centre line), blending in over 70 mm — a rigid skirt is walked through at the
    knee, and a skirt welded to both legs folds along the middle."""
    y = point.y
    t = (_coat_y0 - y) / 0.070
    t = 0.0 if t < 0.0 else (1.0 if t > 1.0 else t)
    t = t * t * (3.0 - 2.0 * t) * 0.78
    out = {}
    if t < 1.0:
        for name, weight in torso_weights(y).items():
            out[name] = out.get(name, 0.0) + weight * (1.0 - t)
    if t > 0.0:
        sx = 0.5 + 0.5 * max(-1.0, min(1.0, point.x / 0.014))
        sx = sx * sx * (3.0 - 2.0 * sx)
        out["Thigh.L"] = out.get("Thigh.L", 0.0) + t * sx
        out["Thigh.R"] = out.get("Thigh.R", 0.0) + t * (1.0 - sx)
    return out


def coat_section(y):
    if y >= _coat_y0:
        hx, hz = loose_cut(COAT_SLACK)(y)
    else:
        u = min(1.0, (_coat_y0 - y) / (_coat_y0 - _coat_y1))
        hx, hz = _coat_hx0 + (_coat_hx1 - _coat_hx0) * u, _coat_hz0 + (_coat_hz1 - _coat_hz0) * u
    drawn = 0.0022 * bell(y, waist, 0.0075) - 0.0012 * bell(y, waist + 0.019, 0.0085) - 0.0008 * bell(y, waist - 0.018, 0.0080)
    return hx - drawn, hz - drawn               # drawn in by its belt, full above and below it


_ct_cuff = _wr[1] + 0.0150
tailored_top(coat_section, _coat_y1 - 0.0010, sleeve_radii(0.0152, 0.0151, 0.0138, 0.0128, _ct_cuff), (0.0326 * girth, 0.0294 * girth), COAT,
             [(SLEEVE_COAT, _ct_cuff, 0.0)], torso_drape(1.1, waist + 0.004), arm_drape(1.2, _ct_cuff), drop=0.0025, melt=0.0120,
             trunk_bone=coat_bone, thick=0.0018)
coat_front = front_of({COAT})
_coat_tree = over({COAT})
back_seam(_coat_tree, torso[1] + 0.0430, COAT)

front_patch(COAT, [                                         # the raised button placket
    (waist - 0.008, 0.0, 0.0092 * girth),
    (torso[1] + 0.036, 0.0, 0.0092 * girth),
    (torso[1] + 0.061, 0.0, 0.0092 * girth),
], COAT_SLACK, 0.0018, cols=8, front=coat_front)
for _by in (torso[1] + 0.008, torso[1] + 0.026, torso[1] + 0.044):   # three buttons above the belt
    box((0.0, _by, coat_front(0.0, _by) - 0.0024), (0.0062 * girth, 0.0062 * girth, 0.0030),
        COAT_TRIM, torso_weights(_by))
_belt_n = 40                                                # the belt round the waist, drawn tight on the cloth
_belt_r = [around(_coat_tree, 2.0 * math.pi * _k / _belt_n, waist) - Vector((0.0, waist, 0.0)) for _k in range(_belt_n)]
_belt_r = [(_belt_r[_k - 1] + _belt_r[_k] * 2.0 + _belt_r[(_k + 1) % _belt_n]) * 0.25 for _k in range(_belt_n)]
_belt_rows = [[vert(Vector((_q.x, waist + _dy, _q.z)) + _q.normalized() * _out, torso_weights(waist + _dy)) for _q in _belt_r]
              for _dy, _out in ((-0.0064, -0.0010), (-0.0062, 0.0020), (-0.0052, 0.0026), (0.0052, 0.0026), (0.0062, 0.0020), (0.0064, -0.0010))]
for _i in range(5):
    for _k in range(_belt_n):
        _j = (_k + 1) % _belt_n
        _f = face([_belt_rows[_i][_k], _belt_rows[_i][_j], _belt_rows[_i + 1][_j], _belt_rows[_i + 1][_k]], COAT,
                  _belt_r[_k] * (1.0 if _i in (1, 2, 3) else 0.25) + Vector((0.0, (-0.03, 0.0, 0.0, 0.0, 0.03)[_i], 0.0)))
box((0.0, waist, _belt_r[0].z - 0.0036), (0.0140 * girth, 0.0125, 0.0030), COAT_TRIM, torso_weights(waist))
turned_collar(COAT, over({COAT, SLEEVE_COAT}), (0.0322 * girth, 0.0290 * girth), torso[1] + 0.0915, torso[1] + 0.0800,
              0.40, 0.0100, (0.0252 * girth, torso[1] + 0.0500), lift=0.0020)
for _sx in (1.0, -1.0):                                     # the two chest pockets and their flaps
    front_patch(COAT, [(torso[1] + 0.014, _sx * 0.0262 * girth, 0.0096 * girth),
                       (torso[1] + 0.036, _sx * 0.0262 * girth, 0.0100 * girth)],
                COAT_SLACK, 0.0016, cols=7, front=coat_front)
    front_patch(COAT, [(torso[1] + 0.0305, _sx * 0.0262 * girth, 0.0070 * girth),
                       (torso[1] + 0.0325, _sx * 0.0262 * girth, 0.0108 * girth),
                       (torso[1] + 0.0400, _sx * 0.0262 * girth, 0.0108 * girth)],
                COAT_SLACK, 0.0028, cols=7, front=coat_front)
for _sx in (1.0, -1.0):                                     # the two patch pockets under the belt
    front_patch(COAT, [(pelvis[1] + _dy, _sx * 0.0270 * girth, _hw * girth) for _dy, _hw in (
        (0.0040, 0.0095), (0.0080, 0.0112), (0.0180, 0.0115), (0.0225, 0.0118), (0.0255, 0.0112))],
        COAT_SLACK, 0.0022, cols=8, front=coat_front)

# --- the open overshirt: an unbuttoned shirt worn over the tee — hip length, the front open all the way down (a
# gap that widens a little from the hem to the neckline), a pointed shirt collar, two flap chest pockets on the
# chest and the yoke across the back; the tee shows in the opening.
OVERSHIRT_SLACK = 0.0044
_os_hem, _os_cuff = pelvis[1] - 0.010, _wr[1] + 0.0130
_os_gap = vee(_os_hem - 0.030, ((_os_hem, 0.0046), (waist - 0.004, 0.0056), (torso[1] + 0.008, 0.0082), (torso[1] + 0.024, 0.0106),
                                (torso[1] + 0.042, 0.0140), (torso[1] + 0.058, 0.0176), (torso[1] + 0.068, 0.0200)))
tailored_top(loose_cut(OVERSHIRT_SLACK), _os_hem, sleeve_radii(0.0146, 0.0145, 0.0131, 0.0124, _os_cuff), (0.0310 * girth, 0.0280 * girth),
             OVERSHIRT, [(SLEEVE_OVERSHIRT, _os_cuff, 0.0)], torso_drape(1.2, _os_hem + 0.006), arm_drape(1.25, _os_cuff), drop=0.0015, gap=_os_gap)
overshirt_front = front_of({OVERSHIRT})
_overshirt_tree = over({OVERSHIRT})
turned_collar(OVERSHIRT, over({OVERSHIRT, SLEEVE_OVERSHIRT, SHIRT, COLLAR_CREW}), (0.0306 * girth, 0.0276 * girth), torso[1] + 0.0870,
              torso[1] + 0.0780, 0.60, 0.0070, (0.0252 * girth, torso[1] + 0.0530), lift=0.0015)
for _sx in (1.0, -1.0):                                     # the two flap chest pockets
    _px = _sx * 0.0270 * girth
    front_patch(OVERSHIRT, [
        (torso[1] + 0.0215, _px, 0.0110 * girth),
        (torso[1] + 0.0245, _px, 0.0142 * girth),
        (torso[1] + 0.0450, _px, 0.0142 * girth),
    ], 0.0, 0.0014, cols=8, front=overshirt_front)
    front_patch(OVERSHIRT, [(torso[1] + 0.0385, _px, 0.0020 * girth), (torso[1] + 0.0410, _px, 0.0140 * girth),
                            (torso[1] + 0.0425, _px, 0.0152 * girth), (torso[1] + 0.0490, _px, 0.0152 * girth)],
                0.0, 0.0026, cols=10, front=overshirt_front)
    sphere((_px, torso[1] + 0.0412, overshirt_front(_px, torso[1] + 0.0412) - 0.0029), 0.0019, OVERSHIRT,
           torso_weights(torso[1] + 0.0412), rings=3, sides=8, scale=(1.0, 1.0, 0.4))
back_seam(_overshirt_tree, torso[1] + 0.0440, OVERSHIRT)
hem_line(_overshirt_tree, _os_hem + 0.0048, OVERSHIRT, gap=0.16)
for _sx in (1.0, -1.0):                                     # the button band down either edge
    cloth_seam([(_sx * (_os_gap(_y) + 0.0068), _y) for _y in (_os_hem + 0.006, waist - 0.004, torso[1] + 0.008, torso[1] + 0.024, torso[1] + 0.042)],
               overshirt_front, OVERSHIRT)
for _k in range(6):                                         # its buttons
    _y = _os_hem + 0.010 + (torso[1] + 0.046 - _os_hem - 0.010) * _k / 5.0
    _x = -(_os_gap(_y) + 0.0036)
    sphere((_x, _y, overshirt_front(_x, _y) - 0.0004), 0.0016, OVERSHIRT, torso_weights(_y), rings=3, sides=8, scale=(1.0, 1.0, 0.45))


# ---- the wear of the concept art (turn 1039) ---------------------------------------------------------------------
# What the box art and the concept sheets (01-concepts, 02-renders) dress the gangs and the law in: the special agent's
# long leather coat, the Z-Men's and the Yakuza's suit and tie, dark glasses, the scientist's mask and his rig, the SWAT's
# balaclava, the Loonies' round badge and their eyes on springs, the Krishnas' mark, the rednecks' checks. Each belongs to
# an outfit bit of its own (kPedLongCoat ... kPedPlaid).


def ramp(points):
    """A line through (height, value) points, level past both ends."""
    def at(y):
        if y <= points[0][0]:
            return points[0][1]
        for (y0, v0), (y1, v1) in zip(points, points[1:]):
            if y <= y1:
                return v0 + (v1 - v0) * (y - y0) / (y1 - y0)
        return points[-1][1]
    return at


def on_front(front, material, lift, bone=None):
    """stroke(x0, y0, x1, y1, w): a flat bar of `material` lying on a garment's front, for a letter or a sign;
    disc(cx, cy, r): a round of it."""
    bone = bone or (lambda q: torso_weights(q.y))

    def at(x, y):
        q = Vector((x, y, front(x, y) - lift))
        return vert(q, bone(q))

    def stroke(x0, y0, x1, y1, w):
        n = max(1, int(math.ceil(math.hypot(x1 - x0, y1 - y0) / 0.003)))
        d = math.hypot(x1 - x0, y1 - y0)
        ox, oy = -(y1 - y0) / d * w * 0.5, (x1 - x0) / d * w * 0.5
        rows = [[at(x0 + (x1 - x0) * k / n + sg * ox, y0 + (y1 - y0) * k / n + sg * oy) for sg in (-1.0, 1.0)] for k in range(n + 1)]
        for a, b in zip(rows, rows[1:]):
            face([a[0], b[0], b[1], a[1]], material, Vector((0.0, 0.0, -1.0)), smooth=False)

    def disc(cx, cy, r, sides=20):
        mid = at(cx, cy)
        inner = [at(cx + 0.55 * r * math.cos(2.0 * math.pi * k / sides), cy + 0.55 * r * math.sin(2.0 * math.pi * k / sides)) for k in range(sides)]
        rim = [at(cx + r * math.cos(2.0 * math.pi * k / sides), cy + r * math.sin(2.0 * math.pi * k / sides)) for k in range(sides)]
        for k in range(sides):
            j = (k + 1) % sides
            face([mid, inner[k], inner[j]], material, Vector((0.0, 0.0, -1.0)))
            face([inner[k], rim[k], rim[j], inner[j]], material, Vector((0.0, 0.0, -1.0)))
    return stroke, disc


# --- the suit: a single-breasted jacket over the shirt and tie, closed by one button and cut away under it
_su_hem, _su_cuff, _su_button = pelvis[1] - 0.012, _wr[1] + 0.0075, torso[1] - 0.004
_su_open = vee(_su_button, ((_su_button + 0.012, 0.0052), (torso[1] + 0.030, 0.0116), (torso[1] + 0.054, 0.0170), (torso[1] + 0.069, 0.0204)))
tailored_top(loose_cut(0.0040), _su_hem, sleeve_radii(0.0142, 0.0141, 0.0128, 0.0121, _su_cuff), (0.0318 * girth, 0.0286 * girth), SUIT,
             [(SLEEVE_SUIT, _su_cuff, 0.0)], torso_drape(0.8, _su_hem, gather=0.35), arm_drape(0.9, _su_cuff), drop=0.0015, thick=0.0013,
             gap=lambda y: max(_su_open(y), 0.0105 * step(_su_button - 0.010, _su_hem, y)))
suit_front = front_of({SUIT})
_suit_tree = over({SUIT})
turned_collar(SUIT, over({SUIT, SLEEVE_SUIT, SHIRT}), (0.0312 * girth, 0.0280 * girth), torso[1] + 0.0862, torso[1] + 0.0770, 0.60, 0.0056,
              (0.0226 * girth, torso[1] + 0.0350), lift=0.0014)
for _sx in (1.0, -1.0):                                     # the lapels under the collar, down to the button, and the pocket flaps
    _lap = [(_su_button + 0.004, 0.0020), (_su_button + 0.014, 0.0050), (torso[1] + 0.028, 0.0085), (torso[1] + 0.0400, 0.0100)]
    front_patch(SUIT, [(_y, _sx * (_su_open(_y) + _w * 0.5 + 0.0008), _w * 0.5) for _y, _w in _lap], 0.0, 0.0018, cols=4, front=suit_front)
    front_patch(SUIT, [(pelvis[1] + 0.0045, _sx * 0.0300 * girth, 0.0100 * girth), (pelvis[1] + 0.0060, _sx * 0.0300 * girth, 0.0108 * girth),
                       (pelvis[1] + 0.0130, _sx * 0.0300 * girth, 0.0108 * girth)], 0.0, 0.0018, cols=7, front=suit_front)
welt([(0.0195 * girth, torso[1] + 0.0190), (0.0325 * girth, torso[1] + 0.0215)], suit_front, SUIT, wide=0.0040, high=0.0013)
sphere((0.0010, _su_button - 0.0015, suit_front(0.0010, _su_button - 0.0015) - 0.0004), 0.0022, SUIT, torso_weights(_su_button), rings=3, sides=10,
       scale=(1.0, 1.0, 0.45))
back_seam(_suit_tree, torso[1] + 0.0440, SUIT)

# the tie, under the suit and the long coat: the knot in the shirt's collar and the blade down the shirt's front; and the
# buttoned collar itself, small enough to stay inside the jacket's (the open one lies out over the shoulders)
turned_collar(MATERIALS.index("ped_collar_formal"), over({SHIRT}), (0.0242 * girth, 0.0218 * girth), torso[1] + 0.0880, torso[1] + 0.0795, 0.20, 0.0030,
              (0.0118 * girth, torso[1] + 0.0610), lift=0.0014)
front_patch(TIE, [(waist - 0.004, 0.0, 0.0010), (waist + 0.004, 0.0, 0.0078), (torso[1] + 0.020, 0.0, 0.0066), (torso[1] + 0.062, 0.0, 0.0040),
                  (torso[1] + 0.066, 0.0, 0.0036)], 0.0, 0.0024, cols=4, front=SHIRT_FRONT)
_knot_z = SHIRT_FRONT(0.0, torso[1] + 0.066)
loft([(Vector((0.0, torso[1] + 0.0630, _knot_z - 0.0018)), 0.0032, 1.0, 0.75), (Vector((0.0, torso[1] + 0.0660, _knot_z - 0.0024)), 0.0046, 1.0, 0.70),
      (Vector((0.0, torso[1] + 0.0730, _knot_z - 0.0006)), 0.0056, 1.0, 0.62), (Vector((0.0, torso[1] + 0.0748, _knot_z + 0.0012)), 0.0046, 1.0, 0.55)],
     TIE, "Chest", sides=10)

# --- the special agent's coat: black leather to the calf, worn open, slit at the back so that each half goes with its leg
_lc_top, _lc_slit = pelvis[1] + 0.004, pelvis[1] - 0.026
_lc_hem = THIGH_KNEE_Y - (THIGH_KNEE_Y - _ankle_y) * 0.42
_lc_hx, _lc_hz = loose_cut(0.0052)(_lc_top)
_lc_cuff = _wr[1] + 0.0090


def longcoat_section(y):
    if y >= _lc_top:
        return loose_cut(0.0052)(y)
    u = (_lc_top - y) / (_lc_top - _lc_hem)
    return _lc_hx + 0.0100 * u, _lc_hz + 0.0105 * u


def longcoat_bone(q):
    """The torso's chain to the hips; the skirt then hangs from the pelvis and the thigh of its own side, and under the
    knee it follows the calf by half: leather swings after the leg, it is not wrapped round it."""
    t = step(_lc_top, _lc_top - 0.055, q.y) * 0.80
    out = {name: w * (1.0 - t) for name, w in torso_weights(q.y).items()}
    if t > 0.0:
        wide = 0.020 - 0.018 * step(_lc_slit + 0.030, _lc_slit, q.y)
        left = step(-wide, wide, q.x)
        calf = 0.50 * step(THIGH_KNEE_Y + 0.016, THIGH_KNEE_Y - 0.026, q.y)
        for side, share in ((".L", left), (".R", 1.0 - left)):
            if share > 1e-3:
                out["Thigh" + side] = t * share * (1.0 - calf)
                out["Calf" + side] = t * share * calf
    return four({k: w for k, w in out.items() if w > 1e-4})


_lc_drape = torso_drape(1.25, waist - 0.004, gather=0.5)


def longcoat_folds(y, a):
    skirt = step(_lc_top + 0.010, _lc_hem + 0.020, y)       # the long pipes of the skirt, deeper towards the hem
    pipes = math.sin(5.0 * a + 0.6) * 0.6 + math.sin(8.0 * a + 2.1) * 0.4
    return (_lc_drape(y, a) if y > _lc_top - 0.006 else 0.0) + 0.0021 * skirt * pipes


tailored_top(longcoat_section, _lc_hem, sleeve_radii(0.0154, 0.0153, 0.0141, 0.0136, _lc_cuff), (0.0328 * girth, 0.0296 * girth), LONGCOAT,
             [(SLEEVE_LONGCOAT, _lc_cuff, 0.0008)], longcoat_folds, arm_drape(1.6, _lc_cuff), drop=0.0030, melt=0.0120, thick=0.0018,
             trunk_bone=longcoat_bone,
             gap=ramp(((_lc_hem, 0.0230), (_lc_slit, 0.0135), (waist, 0.0100), (torso[1] + 0.030, 0.0135), (torso[1] + 0.069, 0.0205))),
             vent=lambda y: 0.0035 * step(_lc_slit, _lc_slit - 0.030, y))
longcoat_front = front_of({LONGCOAT})
_longcoat_tree = over({LONGCOAT})
turned_collar(LONGCOAT, over({LONGCOAT, SLEEVE_LONGCOAT, SHIRT}), (0.0322 * girth, 0.0290 * girth), torso[1] + 0.0925, torso[1] + 0.0800, 0.56, 0.0096,
              (0.0284 * girth, torso[1] + 0.0400), lift=0.0018)
back_seam(_longcoat_tree, torso[1] + 0.0430, LONGCOAT)
for _sx in (1.0, -1.0):                                     # the hand pockets, slanted, with their flaps
    welt([(_sx * 0.0290 * girth, pelvis[1] + 0.0020), (_sx * 0.0385 * girth, pelvis[1] + 0.0220)], longcoat_front, LONGCOAT, wide=0.0062, high=0.0018)

# --- the dark glasses: one pair for every face, clear of the heaviest brow
_gl_xs = [0.02 * i for i in range(8, 27)]
_gl_line = []
for _x in _gl_xs:
    _gl_line.append(min(skin_point(_fi, math.asin(min(0.98, _x / (skull_at(_y * s, FACE_TABLES[_fi])[0] / s))), _y)[2]
                        for _fi in range(len(FACE_TABLES)) for _y in (-0.02, 0.06, 0.13, 0.20, 0.27)) - 0.030)
_gl_in, _gl_out = min(_gl_line[:9]), min(_gl_line[-5:])


def glasses_z(x):
    u = max(0.0, min(1.0, (abs(x) - 0.12) / 0.40))
    return _gl_in + (_gl_out - _gl_in) * u * u - 0.004


def head_at(x, y, z):
    return Vector((x * s, h0 + y * s, z * s))


for _sx in (1.0, -1.0):
    _rim = []
    for _k in range(24):
        _t = 2.0 * math.pi * _k / 24
        _cx, _cy = math.cos(_t), math.sin(_t)
        _rx = 0.178 * math.copysign(abs(_cx) ** 0.80, _cx)
        _ry = (0.105 if _cy > 0.0 else 0.150 - 0.030 * _cx) * math.copysign(abs(_cy) ** 0.85, _cy)      # an aviator's drop, outwards
        _rim.append((EYE_X + _rx, EYE_Y + 0.030 + _ry))
    _rings = []
    for _f in (0.35, 0.70, 1.0):
        _rings.append([vert(head_at(_sx * (EYE_X + (_x - EYE_X) * _f), EYE_Y + 0.02 + (_y - EYE_Y - 0.02) * _f,
                                    glasses_z(EYE_X + (_x - EYE_X) * _f) - 0.018 * (1.0 - _f * _f)), "Head") for _x, _y in _rim])
    _mid = vert(head_at(_sx * EYE_X, EYE_Y + 0.02, glasses_z(EYE_X) - 0.018), "Head")
    for _k in range(24):
        _j = (_k + 1) % 24
        face([_mid, _rings[0][_k], _rings[0][_j]], GLASSES_LENS, Vector((0.0, 0.0, -1.0)))
        for _r in range(2):
            face([_rings[_r][_k], _rings[_r + 1][_k], _rings[_r + 1][_j], _rings[_r][_j]], GLASSES_LENS, Vector((0.0, 0.0, -1.0)))
    loft([(head_at(_sx * _x, _y, glasses_z(_x)), 0.013 * s) for _x, _y in _rim + _rim[:1]], GLASSES, "Head", sides=5, cap=False)
    loft([(head_at(_sx * _x, _y, _z), 0.016 * s) for _x, _y, _z in
          ((EYE_X + 0.165, EYE_Y + 0.085, glasses_z(EYE_X + 0.165)), (0.60, EYE_Y + 0.075, -0.640), (0.735, EYE_Y + 0.055, -0.440), (0.815, EYE_Y + 0.030, -0.150),
           (0.835, EYE_Y - 0.010, 0.040))], GLASSES, "Head", sides=6)
_gl_bridge = min(skin_point(_fi, 0.0, EYE_Y + 0.070)[2] for _fi in range(len(FACE_TABLES))) - 0.022
loft([(head_at(_x, EYE_Y + _y, _z), 0.014 * s) for _x, _y, _z in ((-0.140, 0.060, glasses_z(0.14)), (-0.060, 0.078, _gl_bridge + 0.02), (0.0, 0.082, _gl_bridge),
                                                                 (0.060, 0.078, _gl_bridge + 0.02), (0.140, 0.060, glasses_z(0.14)))], GLASSES, "Head", sides=6)


# --- the mask and the balaclava: black cloth on the face's own nodes, like the beards
def mask_depth(q):
    """The scientist's domino: over the brows and the cheekbones, a hole for either eye, a strap round the head."""
    x, y, a = q
    ax = abs(x)
    low = 0.150 + 0.060 * bell(ax, 0.34, 0.16) - 0.10 * step(0.12, 0.0, ax) - 0.085 * step(0.55, 0.85, abs(a))
    d = min(y - (EYE_Y - low), (EYE_Y + 0.245 - 0.055 * step(0.55, 0.85, abs(a)) - 0.05 * step(0.10, 0.0, ax)) - y)
    hole = math.sqrt(((ax - EYE_X) / 0.205) ** 2 + ((y - EYE_Y) / (0.095 if y > EYE_Y else 0.085)) ** 2) - 1.0
    return min(d, hole * 0.10)


def hood_depth(q):
    """The SWAT's balaclava: all of the head but the face from the brow to the chin."""
    x, y, a = q
    u = abs(a) / 0.98
    v = (y + 0.22) / (0.68 if y < -0.22 else 0.61)
    return ((u ** 3 + abs(v) ** 3) ** (1.0 / 3.0) - 1.0) * 0.45


def face_cloth(face_id, material, depth_of, thick, ear=0.0):
    points, normals = FACE_GRIDS[face_id]
    count = len(FACE_COLUMNS)
    deep, laid, vs = [], [], {}
    for r in range(len(points)):
        dl, pl = [], []
        for c in range(count):
            q = points[r][c]
            d = max(-0.030, min(thick, depth_of((q.x / s, (q.y - h0) / s, FACE_COLUMNS[c])) - 0.004))
            if ear and d > 0.0:                             # stretched over the ears
                d += ear * bell(abs(FACE_COLUMNS[c]), 1.66, 0.34) * bell((q.y - h0) / s, EAR_Y, 0.24)
            dl.append(d)
            pl.append(q + normals[r][c] * (d * s))
        deep.append(dl)
        laid.append(pl)

    def node(r, c):
        if (r, c) not in vs:
            v = vs[(r, c)] = bm.verts.new(to_blender(laid[r][c]))
            vert_weights[v] = {"Head": 1.0}
        return vs[(r, c)]

    for r in range(len(points) - 1):
        for c in range(count):
            j = (c + 1) % count
            cell = ((r, c), (r, j), (r + 1, j), (r + 1, c))
            if max(deep[k][m] for k, m in cell) <= 0.0:
                continue
            quad = [laid[k][m] for k, m in cell]
            n = (quad[3] - quad[0]).cross(quad[1] - quad[0]) + (quad[1] - quad[2]).cross(quad[3] - quad[2])
            if n.length > 1e-14:
                face([node(k, m) for k, m in cell], material, n)
    if ear:                                                 # and closed under the jaw, where the neck goes in
        mid = sum(laid[0], Vector((0.0, 0.0, 0.0))) / count
        centre = vert(mid - Vector((0.0, 0.0012, 0.0)), "Head")
        for c in range(count):
            face([centre, node(0, c), node(0, (c + 1) % count)], material, Vector((0.0, -1.0, 0.0)))


for _fi in range(len(FACE_TABLES)):
    face_cloth(_fi, MATERIALS.index("ped_mask_f%d" % _fi), mask_depth, 0.030)
    face_cloth(_fi, MATERIALS.index("ped_balaclava_f%d" % _fi), hood_depth, 0.040, ear=0.150)
_hood_rows = [[to_head(skin_point(0, a, y)) for a in FACE_COLUMNS] for y in (FACE_TOP, 0.50, 0.60, 0.705, 0.80, 0.88, 0.95, 1.01, 1.06, 1.095)]
_hood_rows = [[q + n * (0.036 * s) for q, n in zip(line, normals)] for line, normals in zip(_hood_rows, grid_normals(_hood_rows))]     # and over the crown
_hood_vs = [[vert(q, "Head") for q in line] for line in _hood_rows]
grid_faces(_hood_rows, _hood_vs, lambda r, c: MATERIALS.index("ped_balaclava"))
for _c in range(len(FACE_COLUMNS)):
    face([vert(Vector((0.0, h0 + 1.145 * s, 0.05 * s)), "Head"), _hood_vs[-1][_c], _hood_vs[-1][(_c + 1) % len(FACE_COLUMNS)]],
         MATERIALS.index("ped_balaclava"), Vector((0.0, 1.0, 0.0)))
for _name, _low, _lift in (("ped_mask", torso[1] + 0.0815, 0.0012), ("ped_balaclava", torso[1] + 0.0700, 0.0014)):      # round the neck
    neck_shell(MATERIALS.index(_name), _low, _lift)

# --- the scientist's rig: the black meter on the chest with its yellow sign, the wide belt with the dial, the hose
_lab_y = torso[1] + 0.0190
_lab_z = jacket_front(0.0, _lab_y)
box((0.0, _lab_y, _lab_z - 0.0040), (0.0400, 0.0290, 0.0110), LAB, torso_weights(_lab_y))
_plate = _lab_z - 0.0100
face([vert(Vector((_x * 0.0108, _lab_y + _y * 0.0108, _plate)), torso_weights(_lab_y)) for _x, _y in ((0, 1), (1, 0), (0, -1), (-1, 0))], LAB_SIGN,
     Vector((0.0, 0.0, -1.0)), smooth=False)
for _k in range(3):                                         # the trefoil
    _a = math.pi * 0.5 + 2.0 * math.pi * _k / 3.0 + math.pi
    _p = [(0.0012, _a - 0.5), (0.0056, _a - 0.52), (0.0060, _a), (0.0056, _a + 0.52), (0.0012, _a + 0.5)]
    face([vert(Vector((_r * math.cos(_t), _lab_y + _r * math.sin(_t), _plate - 0.0004)), torso_weights(_lab_y)) for _r, _t in _p], LAB,
         Vector((0.0, 0.0, -1.0)), smooth=False)
_lab_n = 36
_lab_ring = [around(_jacket_tree, 2.0 * math.pi * _k / _lab_n, waist - 0.002) for _k in range(_lab_n)]
_lab_rows = [[vert(Vector((_q.x, waist - 0.002 + _dy, _q.z)) + Vector((_q.x, 0.0, _q.z)).normalized() * _out, torso_weights(waist - 0.002 + _dy)) for _q in _lab_ring]
             for _dy, _out in ((-0.0105, -0.0012), (-0.0100, 0.0030), (-0.0080, 0.0040), (0.0080, 0.0040), (0.0100, 0.0030), (0.0105, -0.0012))]
for _i in range(5):
    for _k in range(_lab_n):
        _j = (_k + 1) % _lab_n
        face([_lab_rows[_i][_k], _lab_rows[_i][_j], _lab_rows[_i + 1][_j], _lab_rows[_i + 1][_k]], LAB,
             Vector((_lab_ring[_k].x, (-0.03, 0.0, 0.0, 0.0, 0.03)[_i], _lab_ring[_k].z)))
_dial_z = _lab_ring[0].z - 0.0070
box((0.0, waist - 0.002, _dial_z), (0.0260, 0.0170, 0.0070), LAB, torso_weights(waist))
box((0.0, waist - 0.001, _dial_z - 0.0034), (0.0170, 0.0100, 0.0016), LAB_DIAL, torso_weights(waist))
box((0.0020, waist - 0.0015, _dial_z - 0.0044), (0.0007, 0.0070, 0.0006), LAB, torso_weights(waist), tilt=0.5)
loft([(Vector((_x, _y, _z)), 0.0019) for _x, _y, _z in ((0.0150, _lab_y - 0.0120, _lab_z - 0.0060), (0.0190, _lab_y - 0.0200, _lab_z - 0.0085),
                                                       (0.0185, waist + 0.0150, _lab_z - 0.0080), (0.0120, waist + 0.0070, _dial_z))],
     LAB, torso_weights, sides=7)

# --- the Loonies: the red badge with its L on the heart, and a pair of eyes on springs
_bx, _by = 0.0245 * girth, torso[1] + 0.0330
_hoodie_face = front_of({HOODIE})
on_front(_hoodie_face, LOONY_RED, 0.0010)[1](_bx, _by, 0.0112)
_stroke = on_front(_hoodie_face, LOONY_WHITE, 0.0015)[0]
_stroke(_bx - 0.0018, _by + 0.0064, _bx - 0.0034, _by - 0.0050, 0.0028)      # seen from the front +x is on the right
_stroke(_bx - 0.0046, _by - 0.0048, _bx + 0.0046, _by - 0.0036, 0.0028)
loft([(head_at(0.985 * math.sin(_t), 0.10 + 1.165 * math.cos(_t), 0.06), 0.050 * s, 0.45, 1.0) for _t in (math.radians(-98 + 14 * _k) for _k in range(15))],
     MATERIALS.index("ped_loony_head_band"), "Head", sides=8)
for _sx in (1.0, -1.0):
    _arc = [(0.24, 1.17, 0.05), (0.27, 1.50, 0.00), (0.33, 1.78, -0.10), (0.43, 1.95, -0.26), (0.54, 1.96, -0.42)]
    loft([(head_at(_sx * _x, _y, _z), 0.026 * s) for _x, _y, _z in _arc], MATERIALS.index("ped_loony_head_wire"), "Head", sides=6)
    _x, _y, _z = _arc[-1]
    sphere(head_at(_sx * _x, _y - 0.06, _z - 0.08), 0.150 * s, MATERIALS.index("ped_loony_head_eye"), "Head", rings=8, sides=14)
    sphere(head_at(_sx * _x, _y - 0.06, _z - 0.185), 0.055 * s, MATERIALS.index("ped_loony_head_pupil"), "Head", rings=5, sides=10)

# --- the Hare Krishnas: the tilak on the forehead and the tract pinned to the coat
for _sx in (1.0, -1.0):
    _rows = []
    for _k in range(9):
        _y = 0.300 + 0.40 * _k / 8.0
        _xc = 0.018 + 0.045 * step(0.300, 0.420, _y)
        _line = []
        for _x in (_xc - 0.018, _xc + 0.018):
            _z = min(skin_point(_fi, math.asin(max(-0.9, min(0.9, _x / (skull_at(_y * s, FACE_TABLES[_fi])[0] / s)))), _y)[2] for _fi in range(len(FACE_TABLES)))
            _line.append(vert(head_at(_sx * _x, _y, _z - 0.010), "Head"))
        _rows.append(_line)
    for _a, _b in zip(_rows, _rows[1:]):
        face([_a[0], _a[1], _b[1], _b[0]], MATERIALS.index("ped_krishna_mark"), Vector((0.0, 0.2, -1.0)))
_coat_face = front_of({COAT})
_kx, _ky = 0.0262 * girth, torso[1] + 0.0225
_stroke = on_front(_coat_face, KRISHNA_PAPER, 0.0008)[0]
_stroke(_kx, _ky - 0.0080, _kx, _ky + 0.0075, 0.0170)
_stroke = on_front(_coat_face, KRISHNA_INK, 0.0014)[0]
_stroke(_kx, _ky + 0.0050, _kx, _ky - 0.0010, 0.0032)
_stroke(_kx - 0.0050, _ky - 0.0005, _kx + 0.0004, _ky - 0.0062, 0.0018)
_stroke(_kx + 0.0050, _ky - 0.0005, _kx - 0.0004, _ky - 0.0062, 0.0018)

# --- the Zaibatsu's Z on the suit's breast
_zx, _zy = 0.0262 * girth, torso[1] + 0.0290
on_front(suit_front, ZAIBATSU, 0.0011)[0](_zx, _zy - 0.0062, _zx, _zy + 0.0062, 0.0130)
_stroke = on_front(suit_front, ZAIBATSU_Z, 0.0016)[0]
_stroke(_zx - 0.0042, _zy + 0.0036, _zx + 0.0042, _zy + 0.0036, 0.0018)
_stroke(_zx + 0.0036, _zy + 0.0034, _zx - 0.0036, _zy - 0.0034, 0.0020)
_stroke(_zx - 0.0042, _zy - 0.0036, _zx + 0.0042, _zy - 0.0036, 0.0018)


# --- the rednecks' checks: the lighter lines of the weave, laid on the overshirt and its sleeves with the cloth's own skin
class ClothSkin:
    def __init__(self, materials):
        self.faces = [f for f in bm.faces if f.material_index in materials]
        points, index, tris = [], {}, []
        for f in self.faces:
            for v in f.verts:
                if v not in index:
                    index[v] = len(points)
                    points.append(Vector((v.co.x, v.co.z, -v.co.y)))
            tris.append([index[v] for v in f.verts])
        self.points, self.index = points, index
        self.tree = BVHTree.FromPolygons(points, tris)

    def at(self, a, y, centre, reach, lift):
        d = Vector((math.sin(a), 0.0, -math.cos(a)))
        q, _n, i, _d = self.tree.ray_cast(Vector((centre, y, 0.0)) + d * reach, -d, reach)
        if q is None:
            return None
        out, total = {}, 0.0
        for v in self.faces[i].verts:
            w = 1.0 / ((self.points[self.index[v]] - q).length + 1e-5)
            total += w
            for name, k in vert_weights[v].items():
                out[name] = out.get(name, 0.0) + k * w
        return vert(q + d * lift, four(out)), q


def checks(cloth, centre, reach, low, high, step_y, turns, half=0.00065, lift=0.00060):
    def band(rows):
        for a, b in zip(rows, rows[1:]):
            if None in a or None in b or (a[0][1] - b[0][1]).length > 0.008 or (a[1][1] - b[1][1]).length > 0.008:
                continue
            corners = list(dict.fromkeys((a[0][0], a[1][0], b[1][0], b[0][0])))
            if len(corners) == 4:
                q = a[0][1]
                SHADE_FREE.add(face(corners, PLAID, Vector((q.x - centre, 0.0, q.z))))

    n = 72 if reach > 0.05 else 28
    y = low
    while y < high:
        band([[cloth.at(2.0 * math.pi * k / n, y + dy, centre, reach, lift) for dy in (-half, half)] for k in range(n + 1)])
        y += step_y
    m = int((high - low) / 0.0030)
    for k in range(turns):
        a = 2.0 * math.pi * (k + 0.5) / turns
        wide = half / (0.045 if reach > 0.05 else 0.0145)
        band([[cloth.at(a + da, low + (high - low) * i / m, centre, reach, lift) for da in (-wide, wide)] for i in range(m + 1)])


checks(ClothSkin({OVERSHIRT}), 0.0, 0.12, _os_hem + 0.0040, torso[1] + 0.0700, 0.0092, 30)
_os_sleeves = ClothSkin({SLEEVE_OVERSHIRT})
for _sx in (1.0, -1.0):
    checks(_os_sleeves, _sx * _sh[0], 0.032, _os_cuff + 0.0030, _sh[1] - 0.0100, 0.0092, 10)


# --- the rest of the concept art's rednecks and Yakuza: a cap over the long hair and braces over the open shirt; ink on the
# neck and the hands that come out of the suit (the render's man is tattooed all over, the sprite's wears his jacket)
class HeadShell:
    """How far the head and a haircut reach from the middle of the skull, by (angle, elevation); smoothed."""
    def __init__(self, materials, centre):
        self.tree, self.centre = over(materials), centre

    def reach(self, a, e):
        d = Vector((math.sin(a) * math.cos(e), math.sin(e), -math.cos(a) * math.cos(e)))
        hit = self.tree.ray_cast(self.centre + d * 3.0 * s, -d, 3.0 * s)
        return (hit[0] - self.centre).length if hit[0] is not None else 0.0


CAP, CAP_PEAK = MATERIALS.index("ped_cap"), MATERIALS.index("ped_cap_peak")
_cap_c = Vector((0.0, h0 + 0.25 * s, 0.03 * s))
_cap_shell = HeadShell({HAIR_LONG, SKIN}, _cap_c)
_cap_n, _cap_m = 48, 9


def cap_rim(a):
    """The elevation of the cap's lower edge: over the brow, over the ears, down on the nape."""
    return 0.34 - 0.24 * step(0.55, 1.45, abs(a)) - 0.22 * step(1.75, 2.70, abs(a))


_cap_r = []
for _r in range(_cap_m + 1):
    _line = []
    for _c in range(_cap_n):
        _a = -math.pi + 2.0 * math.pi * _c / _cap_n
        _e0 = cap_rim(_a)
        _e = _e0 + (math.pi * 0.5 - _e0) * _r / _cap_m
        _line.append(max(_cap_shell.reach(_a + _da, min(1.57, _e + _de)) for _da in (-0.09, 0.0, 0.09) for _de in (-0.05, 0.0, 0.07)))
    _cap_r.append(_line)
for _pass in range(3):                                      # cloth spans the hollows between the locks
    _cap_r = [[max(_cap_r[_r][_c], 0.25 * (_cap_r[_r][_c - 1] + _cap_r[_r][(_c + 1) % _cap_n] + _cap_r[max(0, _r - 1)][_c] + _cap_r[min(_cap_m, _r + 1)][_c]))
               for _c in range(_cap_n)] for _r in range(_cap_m + 1)]
_cap_rows, _cap_vs = [], []
for _r in range(-1, _cap_m):
    _line = []
    for _c in range(_cap_n):
        _a = -math.pi + 2.0 * math.pi * _c / _cap_n
        _k = max(0, _r)
        _e0 = cap_rim(_a)
        _e = _e0 + (math.pi * 0.5 - _e0) * _k / _cap_m
        _rad = _cap_r[_k][_c] + (0.030 if _r >= 0 else -0.045) * s + 0.045 * s * bell(_e, 0.85, 0.40) * step(1.9, 0.4, abs(_a))     # the stiff front panel
        _line.append(_cap_c + Vector((math.sin(_a) * math.cos(_e), math.sin(_e), -math.cos(_a) * math.cos(_e))) * _rad)
    _cap_rows.append(_line)
    _cap_vs.append([vert(q, "Head") for q in _line])
    if _r <= 0:
        for _v in _cap_vs[-1]:
            shade_of[_v] = 0.72
grid_faces(_cap_rows, _cap_vs, lambda r, c: CAP_PEAK if r < 2 else CAP)
_cap_top = _cap_c + Vector((0.0, max(_cap_r[_cap_m]) + 0.030 * s, 0.0))
_cap_tip = vert(_cap_top, "Head")
for _c in range(_cap_n):
    face([_cap_tip, _cap_vs[-1][_c], _cap_vs[-1][(_c + 1) % _cap_n]], CAP, Vector((0.0, 1.0, 0.0)))
sphere(_cap_top, 0.052 * s, CAP_PEAK, "Head", rings=4, sides=10, scale=(1.0, 0.55, 1.0))
for _c in range(0, _cap_n, 8):                              # its six panels
    seam([_cap_rows[_r][_c] + (_cap_rows[_r][_c] - _cap_c).normalized() * 0.0001 for _r in range(1, len(_cap_rows))] + [_cap_top], CAP, "Head")


def peak_point(u, v, under):
    """The peak: u -1..1 across, v 0..1 from the cap's edge to its own; bent down at the sides, the tip up a little."""
    a = u * 0.98
    c = (a + math.pi) / (2.0 * math.pi) * _cap_n
    i = int(c) % _cap_n
    q = _cap_rows[1][i].lerp(_cap_rows[1][(i + 1) % _cap_n], c - int(c))
    out = 0.78 * s * math.sqrt(max(0.0, 1.0 - abs(u) ** 2.6)) * v
    drop = (0.10 * v - 0.13 * v * v + 0.20 * u * u * v) * s
    thick = (0.040 - 0.020 * v) * s
    return q + Vector((0.18 * out * u, -drop + (-thick if under else 0.0) + 0.010 * s, -out + (0.020 * s if v == 0.0 else 0.0)))


_pk_u, _pk_v = 20, 6
_pk = {(k, i, j): peak_point(-1.0 + 2.0 * i / _pk_u, j / _pk_v, k) for k in (0, 1) for i in range(_pk_u + 1) for j in range(_pk_v + 1)}
_pkv = {key: vert(q, "Head") for key, q in _pk.items()}


def peak_face(keys, out):
    ring = list(dict.fromkeys(_pkv[k] for k in keys))
    if len(ring) > 2:
        face(ring, CAP_PEAK, out)


for _i in range(_pk_u):
    for _j in range(_pk_v):
        for _k, _up in ((0, 1.0), (1, -1.0)):
            peak_face([(_k, _i, _j), (_k, _i + 1, _j), (_k, _i + 1, _j + 1), (_k, _i, _j + 1)], Vector((0.0, _up, 0.0)))
    peak_face([(0, _i, _pk_v), (0, _i + 1, _pk_v), (1, _i + 1, _pk_v), (1, _i, _pk_v)], Vector((0.0, 0.0, -1.0)))

# the braces: up the front of the open shirt, over the shoulders beside the collar and together on the back, fixed under its
# hem; every point takes the cloth's own weights, so they bend with it
BRACES, BRACES_CLIP = MATERIALS.index("ped_braces"), MATERIALS.index("ped_braces_clip")
_br_skin = ClothSkin({OVERSHIRT, SLEEVE_OVERSHIRT})


def cloth_hit(q, d, lift, reach=0.10, skin=_br_skin, square=False):
    """The point of the shirt (or of another ClothSkin) under `q` against the direction `d`, and its weights; `square`: lifted
    square off the cloth, for a place that falls away from `d`."""
    h, n, i, _dist = skin.tree.ray_cast(q + d * reach, -d, reach * 1.2)
    if h is None:
        return None
    out, total = {}, 0.0
    for v in skin.faces[i].verts:
        w = 1.0 / ((skin.points[skin.index[v]] - h).length + 1e-5)
        total += w
        for name, k in vert_weights[v].items():
            out[name] = out.get(name, 0.0) + k * w
    if square:
        n = n if n.dot(d) > 0.0 else -n
        d = (n + d * 0.25).normalized()
    return h + d * lift, four(out)


_br_y0, _br_top = _os_hem + 0.0012, torso[1] + 0.0500
_br_front = ramp(((_br_y0, 0.0190 * girth), (_br_top, 0.0315 * girth)))
_br_cross = torso[1] + 0.0060                               # where the two meet on the back
_br_back = ramp(((_br_cross, 0.0), (_br_top, 0.0315 * girth)))
_br_half = 0.0031
for _sx in (1.0, -1.0):
    _way = []
    for _k in range(26):
        _y = _br_y0 + (_br_top - _br_y0) * _k / 25.0
        _way.append((_br_front(_y), _y, Vector((0.0, 0.0, -1.0))))
    for _k in range(1, 20):
        _t = math.pi * _k / 20.0
        _way.append((0.0315 * girth, _br_top, Vector((0.0, math.sin(_t), -math.cos(_t)))))
    for _k in range(26):
        _y = _br_top - (_br_top - (_br_y0 if _sx > 0.0 else _br_cross)) * _k / 25.0
        _way.append((_br_back(_y), _y, Vector((0.0, 0.0, 1.0))))
    _rows = []
    for _x, _y, _d in _way:
        _row = [cloth_hit(Vector((_sx * _x + _o * _br_half, _y, 0.0)), _d, _l) for _o, _l in ((-1.0, 0.0004), (-0.80, 0.0017), (0.0, 0.0019), (0.80, 0.0017), (1.0, 0.0004))]
        if None not in _row:
            _rows.append((_row, _d))
    _vs = [[vert(q, w) for q, w in row] for row, _d in _rows]
    for (_va, _vb, (_ra, _da)) in zip(_vs, _vs[1:], _rows):
        for _k in range(4):
            SHADE_FREE.add(face([_va[_k], _va[_k + 1], _vb[_k + 1], _vb[_k]], BRACES, _da))
    for _row, _d in (_rows[0],) + ((_rows[-1],) if _sx > 0.0 else ()):                  # the clip that holds it at the hem
        _q, _w = _row[2]
        box(_q + _d * 0.0004 + Vector((0.0, 0.0030, 0.0)), (0.0074, 0.0066, 0.0020), BRACES_CLIP, _w)
    for _i in (15,):                                        # and the buckle it is let out with
        _q, _w = _rows[_i][0][2]
        box(_q + _rows[_i][1] * 0.0003, (0.0078, 0.0056, 0.0016), BRACES_CLIP, _w)

_q, _w = cloth_hit(Vector((0.0, _br_cross + 0.0010, 0.0)), Vector((0.0, 0.0, 1.0)), 0.0012)
box(_q, (0.0120, 0.0125, 0.0030), BRACES_CLIP, _w)           # the leather that joins them

# ---- the hero's gilet: the sprite's own wear (block 158, best seen in the frames of the body on its back) -----------
# A grey sleeveless jacket, closed in front, with a pocket on either side of the chest, the arms bare from the shoulder
# (ped_gilet_skin) and a brown strap over the right shoulder that comes round under the arm.
GILET, GILET_ZIP, GILET_STRAP = (MATERIALS.index("ped_gilet" + _n) for _n in ("", "_zip", "_strap"))
_gl_hem = waist - 0.0165
tailored_top(lambda y: tuple(v + 0.0010 * bell(y, waist - 0.004, 0.006) for v in jacket_section(y)),
             _gl_hem, sleeve_radii(0.0145, 0.0146, 0.0132, 0.0126, _jk_cuff), (0.0246 * girth, 0.0230 * girth), GILET, [],
             torso_drape(1.0, _gl_hem), arm_drape(1.0, _jk_cuff), drop=0.0015, thick=0.0014)
gilet_front = front_of({GILET})
_gilet_tree = over({GILET})
_gilet_skin = ClothSkin({GILET})
# (Turn 1072: zipped up to the collar, as the sprite is; it stood open on a blue shirt nobody sees there.)
turned_collar(GILET, over({GILET}), (0.0232 * girth, 0.0216 * girth), torso[1] + 0.0870, torso[1] + 0.0800,
              0.10, 0.0085, (0.0150 * girth, torso[1] + 0.0610), lift=0.0022)
welt([(0.0, _gl_hem + 0.0010), (0.0, torso[1] + 0.0690)], gilet_front, GILET_ZIP, wide=0.0044, high=0.0014)
box((0.0, torso[1] + 0.0655, gilet_front(0.0, torso[1] + 0.0655) - 0.0020), (0.0036, 0.0085, 0.0020), GILET_ZIP,
    torso_weights(torso[1] + 0.0655))
for _sx in (1.0, -1.0):
    cloth_seam([(_sx * 0.0054, _gl_hem + 0.002), (_sx * 0.0054, torso[1] + 0.066)], gilet_front, GILET)
    _px = _sx * 0.0186 * girth
    front_patch(GILET, [(torso[1] + 0.0060, _px, 0.0086 * girth), (torso[1] + 0.0085, _px, 0.0102 * girth), (torso[1] + 0.0300, _px, 0.0102 * girth)],
                0.0, 0.0014, cols=8, front=gilet_front)
    front_patch(GILET, [(torso[1] + 0.0205, _px, 0.0020 * girth), (torso[1] + 0.0240, _px, 0.0107 * girth), (torso[1] + 0.0325, _px, 0.0108 * girth)],
                0.0, 0.0026, cols=10, front=gilet_front)
    sphere((_px, torso[1] + 0.0238, gilet_front(_px, torso[1] + 0.0238) - 0.0028), 0.0017, GILET_ZIP, torso_weights(torso[1] + 0.0238),
           rings=3, sides=8, scale=(1.0, 1.0, 0.4))
    welt([(_sx * 0.0235 * girth, waist - 0.0020), (_sx * 0.0325 * girth, waist + 0.0180)], gilet_front, GILET, wide=0.0046, high=0.0015)
back_seam(_gilet_tree, torso[1] + 0.0440, GILET)
hem_line(_gilet_tree, _gl_hem + 0.0065, GILET, gap=0.10)


def gilet_strap(way, half=0.0056):
    """A leather strap along `way`: (a point inside the body, the way out to the cloth, the way across the strap)."""
    rows = []
    for q, d, across in way:
        row = [cloth_hit(q + across * (o * half), d, l, skin=_gilet_skin, square=True)
               for o, l in ((-1.0, 0.0002), (-0.88, 0.0022), (0.0, 0.0026), (0.88, 0.0022), (1.0, 0.0002))]
        if None not in row:
            rows.append((row, d))
    vs = [[vert(q, w) for q, w in row] for row, _d in rows]
    for va, vb, (_row, d) in zip(vs, vs[1:], rows):
        for k in range(4):
            SHADE_FREE.add(face([va[k], va[k + 1], vb[k + 1], vb[k]], GILET_STRAP, d))
    return rows


_gs_x, _gs_low, _gs_top = -0.0415 * girth, torso[1] - 0.0010, torso[1] + 0.0480
_gs_across = Vector((1.0, 0.0, 0.0))
_gs_at = ramp(((_gs_low, -0.0365 * girth), (_gs_top, _gs_x)))     # drawn in towards the ribs, off the body's side
_gs_ys = [_gs_low - 0.0048 + (_gs_top - _gs_low + 0.0048) * _k / 16.0 for _k in range(16)]
_gs_way = [(Vector((_gs_at(_y), _y, 0.0)), Vector((0.0, 0.0, -1.0)), _gs_across) for _y in _gs_ys]
_gs_way += [(Vector((_gs_x, _gs_top, 0.0)), Vector((0.0, math.sin(math.pi * _k / 24.0), -math.cos(math.pi * _k / 24.0))), _gs_across)
            for _k in range(25)]
_gs_way += [(Vector((_gs_at(_y), _y, 0.0)), Vector((0.0, 0.0, 1.0)), _gs_across) for _y in reversed(_gs_ys)]
_gs_rows = gilet_strap(_gs_way)
# round the flank, from the front end to the back one
_gs_a = math.atan2(-_gs_at(_gs_low), -_gs_rows[0][0][2][0].z)
gilet_strap([(Vector((0.0, _gs_low, 0.0)), Vector((-math.sin(_a), 0.0, -math.cos(_a))), Vector((0.0, 1.0, 0.0)))
             for _a in (_gs_a + (math.pi - 2.0 * _gs_a) * _k / 18.0 for _k in range(19))], half=0.0048)
for _row, _d in (_gs_rows[1], _gs_rows[-2]):                  # the rivets that join the two
    _q, _w = _row[2]
    sphere(_q, 0.0019, GILET_ZIP, _w, rings=4, sides=10, scale=(1.0, 1.0, 0.5))

# the ink: the scales and waves of a Yakuza's tattoo, in the skin's own shape a hair over it
TATTOO = {n: MATERIALS.index("ped_tattoo_" + n) for n in ("ink", "blue", "red")}


def irezumi(u, v, size):
    """What is drawn at (u, v): rows of scales, each a dark arc round a blue or a red field, with bare skin between."""
    row = math.floor(v / (size * 0.55))
    best = None
    for r in (row + 1, row, row - 1):                       # an upper scale lies over the one beneath it
        c = (math.floor(u / size - 0.5 * (r % 2) + 0.5) + 0.5 * (r % 2)) * size
        d = math.hypot(u - c, v - r * size * 0.55) / (0.5 * size)
        if d < 1.04 and v >= r * size * 0.55 - 1e-9:
            best = (d, r, round(c / size * 2.0))
            break
    if best is None:
        return "ink"
    d, r, c = best
    if d > 0.80:
        return "ink"
    kind = (r + 2 * (c // 2)) % 4
    if kind == 0:                                           # a field of colour, bare scales with a curl, and so on
        return "red" if d < 0.62 else None
    if kind == 2:
        return "blue" if d < 0.66 else None
    return "ink" if 0.34 < d < 0.50 else None


_tn, _tm = 132, 36
_t_low, _t_high = torso[1] + 0.0780, _neck[-1][0]
_t_edge = lambda a: _t_low + (_t_high - _t_low) * (0.55 * step(0.45, 1.5, abs(a)) + 0.20 + 0.20 * abs(math.sin(2.5 * a)) * step(0.4, 1.0, abs(a)))     # open at the throat
_t_grid = {}


def neck_ink(k, r):
    k %= _tn
    if (k, r) not in _t_grid:
        a, y = -math.pi + 2.0 * math.pi * k / _tn, _t_low + (_t_high - _t_low) * r / _tm
        rad = float(neck_radius(a, y)) + 0.00034
        _t_grid[(k, r)] = vert(Vector((math.sin(a) * rad, y, -math.cos(a) * rad)), neck_weights(y))
    return _t_grid[(k, r)]


for _k in range(_tn):
    for _r in range(_tm):
        _a = -math.pi + 2.0 * math.pi * (_k + 0.5) / _tn
        _y = _t_low + (_t_high - _t_low) * (_r + 0.5) / _tm
        _what = irezumi(_a * 0.0165, _y, 2.0 * math.pi * 0.0165 / 10.0) if _y < _t_edge(_a) else None
        if _what:
            face([neck_ink(_k, _r), neck_ink(_k + 1, _r), neck_ink(_k + 1, _r + 1), neck_ink(_k, _r + 1)], TATTOO[_what],
                 Vector((math.sin(_a), 0.0, -math.cos(_a))))

_ink_n = np.zeros_like(HAND_P)
for _k in range(4):
    _a, _b, _c = (HAND_P[HAND_F[:, (_k + _d) % 4]] for _d in (3, 0, 1))
    np.add.at(_ink_n, HAND_F[:, _k], np.cross(_c - _b, _a - _b))
_ink_n /= np.maximum(np.linalg.norm(_ink_n, axis=1, keepdims=True), 1e-12)
_ink_p = HAND_P + _ink_n * 0.00022
_ink_of = {n: [] for n in TATTOO}
_ink_mid = {}
_ink_points, _ink_w, _ink_shade = [q for q in _ink_p], [w for w in HAND_W], [k for k in HAND_SHADE]


def ink_mid(ids):
    """The point between some of the hand's own, with what it carries: the pattern is finer than the hand's faces."""
    key = tuple(sorted(int(i) for i in ids))
    if key not in _ink_mid:
        _ink_mid[key] = len(_ink_points)
        _ink_points.append(_ink_p[list(key)].mean(0))
        _ink_w.append(HAND_W[list(key)].mean(0))
        _ink_shade.append(HAND_SHADE[list(key)].mean())
    return _ink_mid[key]


for _q in HAND_F[HAND_KEEP]:
    _nx, _m = _ink_n[_q].mean(0)[0], ink_mid(_q)
    _e = [ink_mid((_q[_k], _q[(_k + 1) % 4])) for _k in range(4)]
    for _k in range(4):
        _cell = [int(_q[_k]), _e[_k], _m, _e[_k - 1]]
        _x, _y, _z = np.mean([_ink_points[_i] for _i in _cell], axis=0)
        _low = -0.0170 - 0.0050 * abs(math.sin(_z * 420.0))         # the back of the hand, in tongues to the knuckles, and the wrist
        if _y < _low or (_nx < 0.20 and _y < 0.0040):
            continue
        _what = irezumi(_z if _y < 0.0040 else math.atan2(_z, _x) * 0.0085, _y, 0.0098)
        if _what:
            _ink_of[_what].append(_cell)
_ink_points, _ink_shade = np.array(_ink_points), np.array(_ink_shade)
HAND_W = np.array(_ink_w)                                   # hand_faces() reads the weights from here
for side, sign in ((".L", 1.0), (".R", -1.0)):
    wr = p("Hand" + side)
    arm_w = arm_weights(side)
    for _what, _quads in _ink_of.items():
        hand_faces(_ink_points, np.array(_quads), TATTOO[_what], _ink_shade)


# ---- the tactical vest (hero render: a plate carrier over the shirt, pouches, straps, webbing) -------------------
# A shell over the shirt torso, from just above the waistband to the chest: its hem and its chest edge are rolled in
# onto the shirt, so the whole surface is visible against the shirt (the old hem ring and collar line were hidden
# inside the shirt, and the straight top ring crossed the shirt's shoulder shelf). The shoulder straps are separate
# pads laid on the shirt's own shoulder surface (shoulder_strap below): over the shelf, between the collar and the
# sleeve, and they come out from under the vest's chest edge. Every ring takes the shirt's own blended spine weights
# at its height (torso_weights — Spine at the waist, Spine2, Spine3, Chest above the shoulder line): the vest then
# twists and leans with the shirt under it. The vest stands VEST_SLACK off the shirt everywhere, which is more than
# the placket (1 mm) and the buttons (2 mm) the shirt carries under it.
VEST_SLACK = 0.0033


def vest_ring(y, slack=VEST_SLACK, shrink=1.0):
    """A vest ring `slack` off the shirt at height y: the vest is the shirt's own silhouette with a layer on it, so
    it can never stand wider than the shoulder sleeves that hang beside it."""
    hx, hz = torso_section(y)
    return (hx * shrink + slack, y, hz * shrink + slack)


vest_rings = [
    vest_ring(waist - 0.016, 0.0004, 0.980),     # hem, rolled in onto the shirt
    vest_ring(waist - 0.012),
    vest_ring(waist),
    vest_ring(waist + 0.007),
    vest_ring(waist + 0.014),                    # the shirt's own bone seam, kept so the vest bends with it
    vest_ring(torso[1] + 0.026),
    vest_ring(torso[1] + 0.042),
    vest_ring(torso[1] + 0.050),
    vest_ring(torso[1] + 0.052, 0.0004, 0.970),  # chest edge, rolled in onto the shirt
]
body(vest_rings, VEST, torso_weights, sides=36, cap=False)


def shoulder_strap(xc, half_w, lift, edge_lift, sink):
    """A padded shoulder strap: a band laid column by column on the shirt's own surface, up the chest, over the
    shirt's shoulder shelf (the loft's top ring) and down the back. Every point of the band is lifted off that
    surface along its normal, so the strap wraps the shoulder instead of cutting through it; the old loft was a
    straight tube at one height and the shirt's shoulder shelf swallowed it whole. `lift` is the band's height on
    its centre column and `edge_lift` on its two edges (a padded strap is crowned). The two ends stop 2 mm under the
    vest's chest edge, inside its surface, so the strap comes out from under the vest and has no loose end."""
    tree = over({SHIRT, SLEEVE_LONG})
    across = (-1.0, -0.75, 0.0, 0.75, 1.0)
    rows = []
    for i in range(23):
        a = math.pi * i / 22.0
        row = []
        for u in across:
            c, d = Vector((xc + u * half_w, torso[1] + 0.0500, 0.0)), Vector((0.0, math.sin(a), -math.cos(a)))
            hit = tree.ray_cast(c + d * 0.09, -d, 0.09)
            row.append((Vector(hit[0]), d))
        rows.append(row)
    rows = [[(sum((rows[max(0, min(22, i + k))][j][0] * w for k, w in ((-1, 0.25), (0, 0.5), (1, 0.25))), Vector()), rows[i][j][1])
             for j in range(5)] for i in range(23)]           # drawn tight: it bridges the shirt's folds
    lifts = [-sink, edge_lift, lift, edge_lift, -sink]
    outer = [[vert(q + d * (lifts[j] * (0.35 if i in (0, 22) else 1.0)), torso_weights(q.y)) for j, (q, d) in enumerate(row)]
             for i, row in enumerate(rows)]
    for i in range(22):
        for j in range(4):
            face([outer[i][j], outer[i][j + 1], outer[i + 1][j + 1], outer[i + 1][j]], VEST_STRAP,
                 rows[i][j][1] + Vector(((-1.5, 0.0, 0.0, 1.5)[j], 0.0, 0.0)))


# The straps run beside the collar (0.0268·girth at its base) and inside the shoulder shelf's rim (0.0442·girth).
for sx in (1.0, -1.0):
    shoulder_strap(sx * 0.0358 * girth, 0.0054 * girth, 0.0036 * girth, 0.0028 * girth, 0.0006 * girth)
# The magazine pouches across the belly and the two chest pouches, standing proud of the vest's front.
for px_ in (-0.020, 0.0, 0.020):
    _vy = waist + 0.014
    box((px_ * girth, _vy, -((torso_section(_vy)[1] + VEST_SLACK) * girth + 0.0036)), (0.019, 0.034, 0.010),
        VEST_POUCH, torso_weights(_vy))
for px_ in (-0.026, 0.026):
    _vy = waist + 0.040
    box((px_ * girth, _vy, -((torso_section(_vy)[1] + VEST_SLACK) * girth + 0.0036)), (0.024, 0.022, 0.010),
        VEST_POUCH, torso_weights(_vy))
def vest_band(wy, half_w, half_h, out, inn, stations=9):
    """A webbing band across the vest's back, curved to the vest's own ellipse (turn 821). It was a straight box:
    0.4 mm proud of the vest at the middle of the back and 3.3 mm behind its surface at both ends (the vest curves
    away from a straight line), where the two ends read from the side as tabs floating off the back."""
    hx = (torso_section(wy)[0] + VEST_SLACK) * girth
    hz = (torso_section(wy)[1] + VEST_SLACK) * girth
    half_ang = math.asin(max(-1.0, min(1.0, half_w / hx)))
    cols = []
    for i in range(stations):
        a = math.pi - half_ang + 2.0 * half_ang * i / (stations - 1.0)
        px_, pz_ = math.sin(a) * hx, -math.cos(a) * hz
        n = Vector((math.sin(a) / hx, 0.0, -math.cos(a) / hz)).normalized()
        ring = [vert(Vector((px_ + n.x * off, wy + dy, pz_ + n.z * off)), torso_weights(wy))
                for dy, off in ((half_h, out), (half_h, inn), (-half_h, inn), (-half_h, out))]
        cols.append((ring, n))
    for i in range(stations - 1):
        c0, n0 = cols[i]
        c1, n1 = cols[i + 1]
        n = (n0 + n1) * 0.5
        face([c0[0], c0[3], c1[3], c1[0]], VEST_STRAP, n)
        face([c0[0], c0[1], c1[1], c1[0]], VEST_STRAP, Vector((0.0, 1.0, 0.0)))
        face([c0[3], c1[3], c1[2], c0[2]], VEST_STRAP, Vector((0.0, -1.0, 0.0)))
        face([c0[1], c0[2], c1[2], c1[1]], VEST_STRAP, -n)
    # the sweep starts on the +x side (a = pi - half_ang has sin a > 0) and ends on -x: the end faces point outwards
    for ring, n, sign in ((cols[0][0], cols[0][1], 1.0), (cols[-1][0], cols[-1][1], -1.0)):
        face([ring[0], ring[1], ring[2], ring[3]], VEST_STRAP, Vector((n.z, 0.0, -n.x)) * sign)


# The webbing on the back: three horizontal bands the straps cross, each on the vest bone at its own height, the
# highest just under the vest's chest edge.
for wy in (0.242 * height_scale, 0.258 * height_scale, 0.274 * height_scale):
    vest_band(wy, 0.022 * girth, 0.0045, 0.0024, -0.0016)


def vest_front_stripe(wy, half_ang, half_h, out, inn, stations=15):
    """A reflective stripe across the front of the vest, curved to the vest's own ellipse: two pale bands low on the
    belly, below the magazine pouches, the hi-vis vest of the Police Chase and ElectroGun renders."""
    hx = (torso_section(wy)[0] + VEST_SLACK) * girth
    hz = (torso_section(wy)[1] + VEST_SLACK) * girth
    cols = []
    for i in range(stations):
        a = -half_ang + 2.0 * half_ang * i / (stations - 1.0)
        px_, pz_ = math.sin(a) * hx, -math.cos(a) * hz
        n = Vector((math.sin(a) / hx, 0.0, -math.cos(a) / hz)).normalized()
        ring = [vert(Vector((px_ + n.x * off, wy + dy, pz_ + n.z * off)), torso_weights(wy))
                for dy, off in ((half_h, out), (half_h, inn), (-half_h, inn), (-half_h, out))]
        cols.append((ring, n))
    for i in range(stations - 1):
        c0, n0 = cols[i]
        c1, n1 = cols[i + 1]
        n = (n0 + n1) * 0.5
        face([c0[0], c0[3], c1[3], c1[0]], VEST_STRIPE, n)
        face([c0[0], c0[1], c1[1], c1[0]], VEST_STRIPE, Vector((0.0, 1.0, 0.0)))
        face([c0[3], c1[3], c1[2], c0[2]], VEST_STRIPE, Vector((0.0, -1.0, 0.0)))
        face([c0[1], c0[2], c1[2], c1[1]], VEST_STRIPE, -n)
    for ring, n, sign in ((cols[0][0], cols[0][1], 1.0), (cols[-1][0], cols[-1][1], -1.0)):
        face([ring[0], ring[1], ring[2], ring[3]], VEST_STRIPE, Vector((n.z, 0.0, -n.x)) * sign)


# The two pale reflective bands of the hi-vis vest (ConceptArts-GTA2-Render-PoliceChase, Render-ElectroGun): low on the
# belly between the hem and the magazine pouches, 60 degrees either side of the front. The pouches stand 8.6 mm proud
# and hide the vest ~5 mm under them, so both stripes sit in the strip the belt leaves open: 1.7 mm above the belt
# top, 1.4 mm of amber between them, the upper one 6 mm below the pouch bottoms.
for wy in (waist - 0.0141, waist - 0.0103):
    vest_front_stripe(wy, 1.05, 0.0012, 0.0010, -0.0025)


def vest_point(x, y, lift=0.0):
    """A point `lift` off the front of the vest at (x, height y): the vest's own ellipse section there."""
    hx = (torso_section(y)[0] + VEST_SLACK) * girth
    hz = (torso_section(y)[1] + VEST_SLACK) * girth
    t = max(-1.0, min(1.0, x / hx))
    z = hz * math.sqrt(max(0.0, 1.0 - t * t))
    n = Vector((x / (hx * hx), 0.0, z / (hz * hz))).normalized()
    return Vector((x, y, -z)) + n * lift, n


def vest_star(cx, cy, radius, material, points=5):
    """The SWAT chest star of ConceptArts-GTA2-Sketch-SWAT2 (a five-point star on the right half of the vest chest):
    a flat star conformed to the vest ellipse, its centre 1.1 mm proud and the points on the surface."""
    centre, n0 = vest_point(cx, cy, 0.0011)
    rim = []
    for k in range(points * 2):
        ang = math.pi * 0.5 + math.pi * k / points
        r = radius if k % 2 == 0 else radius * 0.42
        rim.append(vest_point(cx + math.cos(ang) * r, cy + math.sin(ang) * r, 0.0002))
    cv = vert(centre, torso_weights(cy))
    rv = [vert(p, torso_weights(cy)) for p, _n in rim]
    for k in range(len(rim)):
        j = (k + 1) % len(rim)
        face([cv, rv[k], rv[j]], material, (n0 + rim[k][1] + rim[j][1]).normalized())


# The SWAT star sits between the two chest pouches (their inner edges at +/-0.014*girth), its top under the vest's
# chest edge. Only the SWAT look wears it (kPedVestBadge).
vest_star(-0.005 * girth, waist + 0.044, 0.0075 * girth, VEST_BADGE)

# ---- the duty belt, its pouches and the holster ------------------------------------------------------------------
_belt_hx, _belt_hz = pants_section(pelvis[1] + 0.017)
for px_ in (-0.020, 0.020):
    box((px_ * girth, pelvis[1] + 0.017, -(_belt_hz * girth + 0.0090)), (0.019, 0.027, 0.011), POUCH,
        torso_weights(pelvis[1] + 0.017))
for sx in (1.0, -1.0):
    box((sx * (_belt_hx * girth + 0.0086), pelvis[1] + 0.017, 0.010), (0.010, 0.027, 0.026), POUCH,
        torso_weights(pelvis[1] + 0.017))
# The two rear pouches, either side of the spine on the back of the belt (the reference sheet's back view).
for px_ in (-0.022, 0.022):
    box((px_ * girth, pelvis[1] + 0.017, (_belt_hz * girth + 0.0090)), (0.021, 0.026, 0.011), POUCH,
        torso_weights(pelvis[1] + 0.017))
# The holster hangs off the right thigh (the hero render's drop-leg holster), on the outside of the leg. Turn 985:
# it was two flat boxes on the leg's widest point like the cargo pockets — a slab standing clear of the thigh with
# a gap under its bottom edge — so the holster body is now a panel on the thigh's own section (leg_panel), over the
# outer-back quarter of the leg, with its mouth open at the top; the pistol's grip stands proud of the leather there
# and two straps hold the rig round the thigh.
_hip = p("Thigh.R")
leg_panel(HOLSTER, ".R", 1.72, 2.52, _hip[1] - 0.092, _hip[1] - 0.026, 0.0080, 6, 5, taper0=0.22, taper1=0.0)
# The pistol in the holster: the grip and the slide's top stand proud of the leather at the holster's mouth.
_mouth_r = thigh_radius(_hip[1] - 0.026) * girth
box((_hip[0] - (math.sin(2.12) * _mouth_r + 0.0050), _hip[1] - 0.020, 0.012), (0.0120, 0.030, 0.0130),
    HOLSTER, "Thigh.R", tilt=-0.18)
# The two straps round the thigh (the drop-leg rig): one under the holster, one at the hip holding it up, on the
# trouser leg's own outline.
for _strap_y in (_hip[1] - 0.086, _hip[1] - 0.030):
    _strap_r = thigh_radius(_strap_y) * girth + TROUSER_MARGIN + 0.0014
    loft([
        (Vector((_hip[0], _strap_y + 0.0045, 0.0)), _strap_r),
        (Vector((_hip[0], _strap_y - 0.0045, 0.0)), _strap_r),
    ], HOLSTER, leg_weights(".R"), sides=10, depth=0.94, cap=(False, False))

# ---- the undressed body (the NEKKID cheat's look) ----------------------------------------------------------------
# The naked-dummy look (port/3D/ped_looks.hpp, remap 26 -> kPedMannequin) is a man in short trunks: the body in the
# look's own skin colour, with the muscles a body has and nothing drawn on it, and the trunks in a dark cloth of their own.
# The trunk, the neck, the arms and the legs are one surface cut in the tailor's shop (dummy_body); the bare feet are built
# below. The head, the hair, the beard and the hands are the ped's own: PedWears draws them with it and hides the clothes.
MANNEQUIN = MATERIALS.index("ped_mannequin")
MANNEQUIN_BRIEF = MATERIALS.index("ped_mannequin_brief")


def dummy_body():
    def section(y):
        """The waist runs into the hips and the hips into the legs without a belt line."""
        k = step(pelvis[1] + 0.034, pelvis[1] - 0.004, y)
        (ax, az), (bx, bz) = torso_section(max(y, waist)), hip_ellipse(min(y, pelvis[1] - 0.004))
        return (ax + (bx * 0.955 - ax) * k) * girth, (az + (bz * 0.93 - az) * k) * girth

    top_y = SHIRT_PROFILE[-1][0]
    ty = torso[1]

    def closing(y):
        hx, hz = section(min(y, top_y))
        k = max(0.0, y - top_y) * 1.5
        return max(0.010, (hx - k) * (1.0 - 0.085 * bell(y, waist + 0.004, 0.020))), max(0.010, (hz - k) * (1.0 - 0.05 * bell(y, waist + 0.004, 0.020)))

    # the throat: a hair over the neck's own skin where it leaves the shoulders, and under it again below the jaw
    neck_top = _neck[-1][0] - 0.0020
    def throat(q):
        return (neck_radius(np.arctan2(q[:, 0], -q[:, 2]), np.clip(q[:, 1], _neck[1][0], neck_top + 0.010))
                + 0.0010 - 0.0016 * tailor.smoothstep(_neck[1][0], neck_top, q[:, 1]))

    trunk = tailor.Trunk(closing, CROTCH_Y - 0.03, top_y + 0.04, 2.08, smooth=0.0050)
    arm = tailor.Limb((_sh[0], _sh[1]), _sh[0], _sh[1] - SHOULDER_DROP,
                      [(y, k * girth) for y, k in ((_sh[1] - 0.0120, 0.0134), (_sh[1] - 0.0340, 0.0122), (_el[1] + 0.0140, 0.0102),
                                                   (_el[1], 0.0098), (_el[1] - 0.0140, 0.0104), (_wr[1] + 0.0260, 0.0088), (_wr[1] + 0.0215, 0.0085), (_wr[1] + 0.0170, 0.0077), (_wr[1] + 0.0120, 0.0066))],
                      ARM_SPREAD, smooth=0.0016)     # it ends inside the hand's own skin (WRIST_SKIN)
    leg = tailor.Limb((THIGH_CX, THIGH_HIP_Y), THIGH_CX, THIGH_HIP_Y - 0.002, [(y, k * girth) for y, k, _z in BARE_LEG], LEG_SPREAD,
                      smooth=0.0050)
    shoulder = arm.turn(np.array([[_sh[0], _sh[1] - SHOULDER_DROP, 0.0]]), np.array([ARM_SPREAD]))[0]
    r0 = float(arm.r(_sh[1] - SHOULDER_DROP))

    def half(q):
        body_ = np.maximum(trunk(q), CROTCH_Y + 0.004 - q[:, 1])
        body_ = tailor.smooth_union(body_, leg(q), 0.0130)
        a = tailor.smooth_union(arm(q), tailor.capsule(q, (0.034, _sh[1] - 0.0062, 0.0), shoulder, 0.0133, r0, 1.16), 0.008)
        body_ = tailor.smooth_union(body_, a, 0.0130)
        up = np.maximum(np.hypot(q[:, 0], q[:, 2]) - throat(q), ty + 0.045 - q[:, 1])
        return tailor.smooth_union(body_, up, 0.0110) - 1.35 * muscles(q)

    def muscles(q):
        """How far the flesh stands out of the plain body (below zero: a hollow). The front is -z."""
        x, y, z = q[:, 0], q[:, 1], q[:, 2]

        def b(u, u0, su, v, v0, sv):
            return np.exp(-((u - u0) / su) ** 2 - ((v - v0) / sv) ** 2)
        out = np.zeros(len(q))
        front, back = tailor.smoothstep(-0.004, -0.018, z), tailor.smoothstep(0.004, 0.018, z)
        torso_ = tailor.smoothstep(0.060, 0.050, x)
        for amp, x0, sx, y0, sy in (
                (0.0030, 0.0220, 0.0150, ty + 0.0470, 0.0115),      # the chest
                (-0.0011, 0.0230, 0.0130, ty + 0.0310, 0.0036),     # its lower edge
                (-0.0012, 0.0, 0.0036, ty + 0.0440, 0.0170),        # the breastbone
                (-0.0013, 0.0, 0.0050, ty + 0.0690, 0.0045),        # the hollow of the throat
                (0.0009, 0.0090, 0.0065, waist + 0.0160, 0.0300),   # the belly's two straps
                (-0.0008, 0.0, 0.0030, waist + 0.0180, 0.0260),     # and the line between them
                (-0.0008, 0.0195, 0.0040, waist + 0.0120, 0.0240),  # and beside them
                (0.0012, 0.0330, 0.0080, pelvis[1] + 0.0200, 0.0080)):   # over the hip bone
            out += amp * front * torso_ * b(x, x0, sx, y, y0, sy)
        line = np.clip((x - 0.006) / 0.032, 0.0, 1.0)               # the collarbone
        out += 0.0011 * front * np.exp(-((y - (ty + 0.0640 + 0.0060 * line)) / 0.0026) ** 2) * tailor.smoothstep(0.004, 0.010, x) * tailor.smoothstep(0.046, 0.036, x)
        for amp, x0, sx, y0, sy in (
                (0.0017, 0.0230, 0.0110, ty + 0.0460, 0.0140),      # the shoulder blade
                (-0.0009, 0.0220, 0.0120, ty + 0.0270, 0.0050),     # under it
                (0.0015, 0.0370, 0.0090, ty + 0.0220, 0.0170),      # the broad muscle of the back
                (-0.0019, 0.0, 0.0044, ty + 0.0080, 0.0420),        # the spine
                (0.0011, 0.0105, 0.0060, waist + 0.0020, 0.0220),   # and the ropes beside it
                (0.0030, 0.0190, 0.0130, pelvis[1] - 0.0180, 0.0140)):   # the seat
            out += amp * back * torso_ * b(x, x0, sx, y, y0, sy)
        # the limbs, in their own rest pose
        for limb, spread, own, bulges in (
                (arm, ARM_SPREAD, tailor.smoothstep(0.050, 0.064, x) * tailor.smoothstep(THIGH_HIP_Y - 0.010, THIGH_HIP_Y + 0.010, y + 0.9 * (x - 0.050)), (
                    (0.0010, 0.9, 0.0, _sh[1] - 0.0240, 0.0130),    # amount, way out, way back, height, reach: the deltoid
                    (0.0018, 0.0, -1.0, _sh[1] - 0.0380, 0.0110),   # the biceps
                    (0.0015, 0.2, 1.0, _sh[1] - 0.0330, 0.0130),    # the triceps
                    (0.0013, 0.8, -0.5, _el[1] - 0.0130, 0.0100),   # the forearm
                    (0.0008, 0.0, 1.0, _el[1], 0.0040))),           # the elbow
                (leg, LEG_SPREAD, tailor.smoothstep(THIGH_HIP_Y - 0.004, THIGH_HIP_Y - 0.026, y), (
                    (0.0020, 0.35, -1.0, THIGH_KNEE_Y + 0.0480, 0.0220),    # the front of the thigh
                    (0.0014, -0.9, -0.7, THIGH_KNEE_Y + 0.0150, 0.0080),    # its drop inside the knee
                    (0.0010, 0.9, -0.6, THIGH_KNEE_Y + 0.0230, 0.0100),     # and outside
                    (0.0013, 0.0, -1.0, THIGH_KNEE_Y + 0.0010, 0.0052),     # the knee cap
                    (-0.0009, 0.0, 1.0, THIGH_KNEE_Y, 0.0080),              # the hollow behind it
                    (0.0014, 0.0, 1.0, THIGH_KNEE_Y + 0.0380, 0.0180),      # the back of the thigh
                    (0.0030, 0.25, 1.0, THIGH_KNEE_Y - 0.0270, 0.0145),     # the calf
                    (-0.0010, 0.0, 1.0, _ankle_y + 0.0250, 0.0090)))):      # the tendon above the heel
            r = limb.turn(q, np.full(len(q), -spread))
            ax, az = r[:, 0] - limb.cx, r[:, 2]
            far = np.maximum(np.hypot(ax, az), 1e-6)
            for amp, wx, wz, y0, sy in bulges:
                w = math.hypot(wx, wz)
                way = np.clip((ax * wx + az * wz) / (far * w), 0.0, 1.0)
                out += amp * own * way ** 2 * np.exp(-((r[:, 1] - y0) / sy) ** 2)
        return out

    s1 = np.array([0.0555, _sh[1] - 0.0210])
    along = np.array([0.0600, _sh[1] + 0.006]) - s1
    along /= np.linalg.norm(along)
    beta = ARM_SPREAD * 0.5

    def rest_of(pts, nrm):
        sign = np.where(pts[:, 0] < 0.0, -1.0, 1.0)
        flip = np.stack([sign, np.ones_like(sign), np.ones_like(sign)], 1)
        q, n = pts * flip, nrm * flip
        x, y = q[:, 0] - s1[0], q[:, 1] - s1[1]
        out_ = np.minimum(x * along[1] - y * along[0], x * math.cos(beta) + y * math.sin(beta))
        # wide enough that the armpit, some 28 mm from the pivot, does not fold over itself on the way down
        on_arm = tailor.smoothstep(-0.0170, 0.0190, out_) * tailor.smoothstep(THIGH_HIP_Y, THIGH_HIP_Y + 0.020, q[:, 1] + 1.2 * np.maximum(x, 0.0))
        on_leg = tailor.smoothstep(THIGH_HIP_Y + 0.012, THIGH_HIP_Y - 0.026, q[:, 1]) * tailor.smoothstep(0.0, 0.0100, q[:, 0]) * (on_arm <= 0.0)
        rest_, rn = q.copy(), n.copy()
        for limb, w, spread in ((arm, on_arm, ARM_SPREAD), (leg, on_leg, LEG_SPREAD)):
            use = w > 0.0
            c, s_ = np.cos(-spread * w[use]), np.sin(-spread * w[use])
            rest_[use] = limb.turn(q[use], -spread * w[use])
            rn[use] = np.stack([c * n[use, 0] - s_ * n[use, 1], s_ * n[use, 0] + c * n[use, 1], n[use, 2]], 1)
        # what the turns still pinch, at the armpits and between the legs, is eased out among the neighbours of the cut
        ease = np.where((q[:, 1] > s1[1] - 0.040) & (q[:, 0] > 0.012), 1.0 - tailor.smoothstep(0.016, 0.032, np.abs(out_)), 0.0)
        ease = np.maximum(ease, 1.0 - tailor.smoothstep(0.012, 0.026, np.hypot(q[:, 0], q[:, 1] - CROTCH_Y - 0.008)))
        near = np.nonzero(ease > 0.0)[0]
        gap2 = ((pts[near][:, None, :] - pts[near][None, :, :]) ** 2).sum(-1)
        pull = np.exp(-gap2 / (2.0 * 0.0038 ** 2)) * (gap2 < 0.0100 ** 2)
        pull /= pull.sum(1, keepdims=True)
        # a neighbour across the middle is on the other side of the body: averaged as it stands, not mirrored
        r3, n3 = rest_ * flip, rn * flip
        for _ in range(4):
            r3[near] += (pull @ r3[near] - r3[near]) * ease[near, None]
            n3[near] += (pull @ n3[near] - n3[near]) * ease[near, None]
        # the turn leaves a corner where the shoulder's top runs into the hanging arm: rounded the same way
        round_ = 1.0 - tailor.smoothstep(0.009, 0.024, np.hypot(np.abs(r3[:, 0]) - (_sh[0] + r0), r3[:, 1] - (_sh[1] - 0.0080)))
        at = np.nonzero(round_ > 0.0)[0]
        gap2 = ((pts[at][:, None, :] - pts[at][None, :, :]) ** 2).sum(-1)
        pull = np.exp(-gap2 / (2.0 * 0.0045 ** 2)) * (gap2 < 0.0120 ** 2)
        pull /= pull.sum(1, keepdims=True)
        for _ in range(5):
            r3[at] += (pull @ r3[at] - r3[at]) * round_[at, None]
            n3[at] += (pull @ n3[at] - n3[at]) * round_[at, None]
        rest_, rn = r3 * flip, n3 * flip
        rn /= np.maximum(np.linalg.norm(rn, axis=1, keepdims=True), 1e-9)
        rest_[:, 0] = np.maximum(rest_[:, 0], np.minimum(q[:, 0], 0.0006))
        rest_, rn = rest_ * flip, rn * flip
        throat_ = tailor.smoothstep(ty + 0.056, ty + 0.072, pts[:, 1]) * tailor.smoothstep(0.034, 0.022, np.abs(pts[:, 0]))
        skins = []
        for i in range(len(pts)):
            side, other = (".L", ".R") if sign[i] > 0.0 else (".R", ".L")
            y_, w = rest_[i, 1], float(on_arm[i])
            t = max(step(THIGH_TOP_Y - 0.004, WAISTBAND_Y - 0.004, y_), min(1.0, w * 50.0))
            own = 0.5 + 0.5 * step(0.0, 0.0060, q[i, 0])
            clav = 0.42 * 4.0 * w * (1.0 - w)
            skin = {}
            for part, share_ in ((torso_weights(pts[i, 1]), t * (1.0 - w) * (1.0 - clav) * (1.0 - throat_[i])),
                                 (neck_weights(pts[i, 1]), t * (1.0 - w) * (1.0 - clav) * throat_[i]),
                                 (arm_weights(side)(y_), w * (1.0 - clav)),
                                 (leg_weights(side)(y_), (1.0 - t) * own), (leg_weights(other)(y_), (1.0 - t) * (1.0 - own)),
                                 ({"Shoulder" + side: 1.0}, clav)):
                for name, val in part.items():
                    skin[name] = skin.get(name, 0.0) + val * share_
            skins.append(four({k: v for k, v in skin.items() if v > 1e-4}))
        return rest_, rn, skins, np.zeros(len(pts))

    reach = 0.105 + (_sh[1] - _wr[1]) * math.sin(ARM_SPREAD)
    foot_y = _ankle_y + 0.0010
    lo, hi = (-reach, foot_y - 0.016, -0.060), (reach, neck_top + 0.010, 0.060)
    brim, hem = pelvis[1] + 0.0100, THIGH_HIP_Y - 0.0300          # the trunks

    def end(limb, spread, y0, inside):
        def g(q):
            a = q.copy()
            a[:, 0] = np.abs(a[:, 0])
            return np.where(inside(a), limb.turn(a, np.full(len(a), -spread))[:, 1] - y0, 1.0)
        return g

    def in_trunks(q, margin):
        """Above zero inside the trunks, `margin` short of their edges."""
        a = q.copy()
        a[:, 0] = np.abs(a[:, 0])
        d = np.minimum(brim - margin - a[:, 1], leg.turn(a, np.full(len(a), -LEG_SPREAD))[:, 1] - hem - margin)
        return np.where(a[:, 0] < 0.070, d, -1.0)

    cloth = tailor.Cloth(tailor.mirrored(half), lo, hi, 0.0032)
    cloth.trim(lambda q: np.where(np.abs(q[:, 0]) < 0.030, neck_top - q[:, 1], 1.0))
    cloth.trim(end(arm, ARM_SPREAD, _wr[1] + 0.0165, lambda a: a[:, 0] > 0.0800))
    cloth.trim(end(leg, LEG_SPREAD, foot_y, lambda a: a[:, 1] < THIGH_KNEE_Y))
    cloth.trim(lambda q: -in_trunks(q, 0.0060))                   # nothing under them that a stride could bring out
    lay_out(cloth, rest_of, {0: MANNEQUIN}, thick=0.0008, turn_in=0.0020)
    brief = tailor.Cloth(tailor.mirrored(lambda q: half(q) - 0.0015), (-0.075, hem - 0.030, -0.060), (0.075, brim + 0.012, 0.060), 0.0034)
    brief.trim(lambda q: in_trunks(q, 0.0))
    lay_out(brief, rest_of, {0: MANNEQUIN_BRIEF}, thick=0.0010, turn_in=0.0030)


bm.normal_update()
# The plain body has served: from here on ped_shirt and ped_pants are the tailored clothes alone.
# So has the top of the bare leg, which no shorts leave uncovered and which came out at the hip in a long stride.
bmesh.ops.delete(bm, geom=list(BODY_FACES) + [f for f in bm.faces if f.material_index == SKIN_LEG and f not in BODY_FACES and
                                              min(v.co.z for v in f.verts) > SHORTS_HEM_Y + 0.022], context='FACES')
BODY_FACES = set()
_vert_cache = {k: v for k, v in _vert_cache.items() if v.is_valid}
shade_of = {v: k for v, k in shade_of.items() if v.is_valid}

# Its bare feet: one more surface from the shin to the toes, cut in the foot's own place. The ankle stands a hair outside the
# shin at the joint and under its skin 12 mm higher, so the two run into each other. The sole is flat on the ground plane
# (the ground_lift below lifts the whole model onto y = 0).
_MQ_GROUND = -float(spec.get("ground_lift", 0.0))


def bare_foot(q):
    """The left foot about the ankle's vertical: x outwards, y up, toes to -z."""
    x, y, z = q[:, 0], q[:, 1] - _MQ_GROUND, q[:, 2]

    def ball(cx, cy, cz, rx, ry, rz):
        return (np.sqrt(((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 + ((z - cz) / rz) ** 2) - 1.0) * min(rx, ry, rz)

    def rod(a, b, ra, rb, flat=1.0):
        a, b = np.array(a) * (1.0, 1.0 / flat, 1.0), np.array(b) * (1.0, 1.0 / flat, 1.0)
        p_ = np.stack([x, y / flat, z], 1)
        t = np.clip(((p_ - a) @ (b - a)) / ((b - a) @ (b - a)), 0.0, 1.0)
        return np.linalg.norm(p_ - a - t[:, None] * (b - a), axis=1) - (ra + (rb - ra) * t)
    up = _ankle_y - _MQ_GROUND
    shin = 0.0107 * girth
    ankle = np.maximum(np.hypot(x, z / 0.94) - (shin + 0.0006 - 0.0024 * tailor.smoothstep(up, up + 0.0120, y)), up * 0.55 - y)
    d = tailor.smooth_union(ankle, ball(0.0, 0.0085, 0.0050, 0.0088, 0.0092, 0.0112), 0.0070)                     # the heel
    d = tailor.smooth_union(d, rod((-0.0005, up * 0.72, -0.0040), (-0.0025, 0.0070, -0.0360), 0.0088, 0.0066), 0.0070)  # the instep
    d = tailor.smooth_union(d, rod((-0.0030, 0.0085, 0.0030), (-0.0058, 0.0066, -0.0310), 0.0068, 0.0052), 0.0070)  # the arch's inner side
    d = tailor.smooth_union(d, ball(0.0004, 0.0052, -0.0340, 0.0122, 0.0060, 0.0115), 0.0060)                     # the ball
    d = tailor.smooth_union(d, rod((0.0052, 0.0050, 0.0020), (0.0078, 0.0044, -0.0330), 0.0050, 0.0044), 0.0050)  # the outer edge
    for sx, cy in ((-1.0, up + 0.0030), (1.0, up + 0.0008)):                                                      # the ankle bones
        d = tailor.smooth_union(d, ball(sx * 0.0088 * girth, cy, 0.0004, 0.0032, 0.0036, 0.0038), 0.0040)
    toes = None
    for x0, x1, z1, r in ((-0.0066, -0.0070, -0.0520, 0.0043), (-0.0014, -0.0012, -0.0528, 0.0033), (0.0026, 0.0032, -0.0508, 0.0031),
                          (0.0060, 0.0070, -0.0478, 0.0029), (0.0088, 0.0102, -0.0440, 0.0027)):
        toe = rod((x0, r + 0.0006, -0.0380), (x1, r, z1), r, r * 0.96)
        toes = toe if toes is None else tailor.smooth_union(toes, toe, 0.0007)
    return np.maximum(tailor.smooth_union(d, toes, 0.0030), -y)


for side, sign in ((".L", 1.0), (".R", -1.0)):
    def _foot_rest(pts, nrm, side=side):
        skins = []
        for x_, y_, z_ in pts:
            skin = dict(leg_weights(side)(y_))
            own = skin.pop("Foot" + side, 0.0)
            toe = 0.95 * step(-0.0140, -0.0400, z_)
            skin["Foot" + side], skin["Toe" + side] = own * (1.0 - toe), own * toe
            skins.append(four({k: v for k, v in skin.items() if v > 1e-4}))
        return pts + np.array([p("Foot" + side)[0], 0.0, 0.0]), nrm, skins, np.zeros(len(pts))

    # the right one is cut from the mirrored field: a mirrored mesh would be inside out
    _bare = tailor.Cloth(lambda q, sign=sign: bare_foot(q * np.array([sign, 1.0, 1.0])), (-0.022, _MQ_GROUND - 0.004, -0.064), (0.022, _ankle_y + 0.018, 0.064), 0.0021)
    _bare.trim(lambda q: _ankle_y + 0.0120 - q[:, 1])
    lay_out(_bare, _foot_rest, {0: MANNEQUIN}, thick=0.0006, turn_in=0.0010)


_foot_verts = {v for f in bm.faces if f.material_index == MANNEQUIN for v in f.verts}
dummy_body()
# The foot was shaded alone and the shin beside the other one: at the ankle the foot takes the shin's shade, or a line shows.
_shin = [v for v in {v for f in bm.faces if f.material_index == MANNEQUIN for v in f.verts} - _foot_verts
         if v in cloth_shade and _ankle_y + 0.0060 < v.co.z < _ankle_y + 0.0220 and shade_of.get(v, 1.0) > 0.9]
for _v in _foot_verts:
    _k = step(_ankle_y - 0.0100, _ankle_y + 0.0060, _v.co.z)
    if _k > 0.0 and _v in cloth_shade:
        _near = sorted((((_u.co - _v.co).length_squared, cloth_shade[_u]) for _u in _shin), key=lambda e: e[0])[:6]
        cloth_shade[_v] += (sum(e[1] for e in _near) / len(_near) - cloth_shade[_v]) * _k

# ---- the head's size ---------------------------------------------------------------------------------------------
# The head was built 64 mm high on a 404 mm body, a head to 6.3 where a grown man is one to 7.5, and its chin hung 12 mm
# under the neck joint, level with the shoulders and below the top of every collar: seen from behind, which is how the
# game shows the body, a ball stood on the jacket with no neck under it. Everything that is the head — the skull, the
# faces, the ears, the hair, the beards, what is worn on it — is drawn in to HEAD_SCALE about the crown, so the body
# keeps its height, the chin rises 9 mm off the collar and the neck that was inside the jaw shows. A vertex follows by
# its Head weight, so what hangs from the head onto the shoulders (long hair) stays on them.
HEAD_SCALE = 0.86
HEAD_SHAPE = (0.910, 0.965, 1.0)                     # a head is 155 mm wide, 195 deep and 230 high: it was a wide one
_crown = Vector((0.0, 0.0, head[1] + 0.0337))        # Blender axes: up is z
for _v in bm.verts:
    _w = vert_weights.get(_v, {}).get("Head", 0.0)
    if _w > 0.0:
        _d = _v.co - _crown
        _v.co = _crown + Vector([_d[_i] * (1.0 + (HEAD_SCALE * HEAD_SHAPE[_i] - 1.0) * _w) for _i in range(3)])

# ---- the uv layer: the pedestrian detail textures ---------------------------------------------------------------
# The skin pores, cloth weave, hair strands and leather grain are the renderer's own tiling tiles
# (tools/atlas/detail_textures.py -> assets/atlases/ped_skin.rgba, ped_cloth.rgba, ped_hair.rgba, ped_leather.rgba),
# bound per material slot by models3d_draw.cpp (PedDetail). The model carries the uv that addresses them: every face
# is planar-projected from its own dominant normal axis at one texel density (UV_DENSITY tiles per metre), so the
# grain is the same size on the shirt, the face and the trousers and nothing is stretched. The sampler repeats
# (GL_REPEAT), so a face crossing a tile edge shows no seam.
HAIR_UV = set(i for i, name in enumerate(MATERIALS) if name.startswith(("ped_hair", "ped_brow")))
# Turn 817: the uv is per vertex, not per face corner. Per face it was a planar projection from the face's own
# dominant axis, which gave every corner of a shared vertex a different uv — the glTF exporter then split the vertex
# once per corner, and 43 059 vertices in the file described 26 247 points (the detail tiles are tiling noise with
# GL_REPEAT, so a corner seam has no meaning: the grain is the same pattern either way). With one uv per vertex from
# the vertex's own normal, a vertex is exported once per (material, position, normal): ~28 500 vertices.
bm.normal_update()
uv_layer = bm.loops.layers.uv.new("UVMap")
_hair_verts = set()
for _face in bm.faces:
    if _face.material_index in HAIR_UV:
        _hair_verts.update(_face.verts)
_uv_of = {}
for _v in bm.verts:
    _n = _v.normal
    _co = _v.co
    _ax, _ay, _az = abs(_n.x), abs(_n.y), abs(_n.z)
    if _v in _hair_verts:
        # The hair tile's strands run down its v: on hair, v is the model's up axis on every vertex and u the
        # horizontal direction the surface runs across, so the strands fall down the crown and the fringe instead
        # of lying sideways wherever a normal turns to the front.
        _u, _v2 = (_co.y if _ax >= _ay else _co.x), _co.z
    elif _az >= _ax and _az >= _ay:
        _u, _v2 = _co.x, _co.y
    elif _ax >= _ay:
        _u, _v2 = _co.y, _co.z
    else:
        _u, _v2 = _co.x, _co.z
    _uv_of[_v] = strand_uv.get(_v) or (_u * UV_DENSITY, _v2 * UV_DENSITY)
# The torso, the head and the limbs are wrapped instead: u runs round the part's own axis, a whole number of tiles to the
# turn, so the weave follows the sleeve and nothing smears where a planar projection changes its axis from one vertex
# to the next. Hands, feet and hair keep the projection above.
_WRAP = {"Head": (0.0, 0.0, 3), "Torso": (0.0, 0.0, 5)}
for _side in (".L", ".R"):
    _WRAP["Arm" + _side] = (p("ForeArm" + _side)[0], p("ForeArm" + _side)[2], 2)
    _WRAP["Leg" + _side] = (p("Calf" + _side)[0], p("Calf" + _side)[2], 2)


def _wrap_part(v):
    name = max(vert_weights[v].items(), key=lambda kv: kv[1])[0]
    tail = name[-2:] if name[-2:] in (".L", ".R") else ""
    if name.startswith(("UpperArm", "ForeArm")):
        return "Arm" + tail
    if name.startswith(("Thigh", "Calf")):
        return "Leg" + tail
    if name in ("Head", "Neck", "Neck2"):
        return "Head"
    if name in ("Pelvis", "Spine", "Spine2", "Spine3", "Chest") or name.startswith(("Hip", "Clavicle", "Shoulder")):
        return "Torso"
    return None


for _face in bm.faces:
    if _face in tube_uv and all(_v in tube_uv[_face] for _v in _face.verts):
        for _loop in _face.loops:
            _loop[uv_layer].uv = tube_uv[_face][_loop.vert]
        continue
    _parts = [_wrap_part(_v) for _v in _face.verts]
    _part = max(set(_parts), key=lambda k: (_parts.count(k), str(k)))
    if _part is None or None in _parts or any(_v in _hair_verts for _v in _face.verts):
        for _loop in _face.loops:
            _loop[uv_layer].uv = _uv_of[_loop.vert]
        continue
    _cx, _cz, _turns = _WRAP[_part]
    _angles = [math.atan2(_l.vert.co.x - _cx, _l.vert.co.y + _cz) for _l in _face.loops]
    if max(_angles) - min(_angles) > math.pi:
        _angles = [_a + 2.0 * math.pi if _a < 0.0 else _a for _a in _angles]
    for _loop, _a in zip(_face.loops, _angles):
        _loop[uv_layer].uv = (_a / (2.0 * math.pi) * _turns, _loop.vert.co.z * UV_DENSITY)

# ---- the figure: a man's proportions ------------------------------------------------------------------------------
# The parts above are cut for a body whose shoulder joints stand 54 cm apart (on a man of 1.75 m; a real one's are under
# 40), with a chest 33 cm deep and a shoulder line as flat as a shelf: a wedge with tubes hung beside it. Instead of
# cutting forty garments again, the finished model is drawn in here by one smooth map of the space around it, so what
# lies on something else still lies on it: the trunk goes in at the sides and in depth, the arms come in with it in their
# own thickness, the legs stand closer, and the shoulders slope from the neck and end round. The rig goes through the
# same map (figure_joint), so the skin still bends about its own joints. Heights stay, and so do the head and the neck.
# The weapons are authored for the hand of the old rig: the renderer takes the difference out (BuildBones).
ARM_IN = 0.0095                       # how far an arm comes in
_FIG_EDGE = 0.0500                    # at the shoulder: inside it the trunk's cloth, outside it the arm's
_fig_sh, _fig_hip = p("UpperArm.L"), p("Hip.L")
_fig_knee = p("Calf.L")[1]
_FIG_LEG = p("Thigh.L")[0]
_FIG_ARM_BONES = ("UpperArm", "ForeArm", "Hand", "Index", "Middle", "Ring", "Little", "Pinky", "Thumb")


def _fig_table(y, knots):
    if y <= knots[0][0]:
        return knots[0][1]
    for (y0, v0), (y1, v1) in zip(knots, knots[1:]):
        if y <= y1:
            u = (y - y0) / (y1 - y0)
            return v0 + (v1 - v0) * u * u * (3.0 - 2.0 * u)
    return knots[-1][1]


_FIG_WIDE = [(pelvis[1] - 0.010, 0.86), (waist, 0.90), (torso[1] + 0.024, 0.83), (torso[1] + 0.040, 1.0 - ARM_IN / _FIG_EDGE),
             (torso[1] + 0.068, 1.0 - ARM_IN / _FIG_EDGE), (torso[1] + 0.084, 1.0)]
_FIG_DEEP = [(_fig_knee, 1.0), (pelvis[1] - 0.030, 0.90), (waist, 0.88), (torso[1] + 0.030, 0.90), (torso[1] + 0.066, 0.92),
             (torso[1] + 0.084, 1.0)]


# How far the top of the shoulder comes down at |x|: measured off the flat shelf of the T-shirt (77 mm over the chest joint at
# 32 mm out, still 73 at 64) against a line that falls from the neck to the arm and rounds over it.
_FIG_SLOPE = [(0.026, 0.0), (0.036, 0.0006), (0.044, 0.0024), (0.052, 0.0042), (0.058, 0.0056), (0.064, 0.0072), (0.071, 0.0090), (0.082, 0.0098)]


def _fig_slope(a):
    a = min(max(a, _FIG_SLOPE[0][0]), _FIG_SLOPE[-1][0])
    for (a0, d0), (a1, d1) in zip(_FIG_SLOPE, _FIG_SLOPE[1:]):
        if a <= a1:
            return d0 + (d1 - d0) * (a - a0) / (a1 - a0)
    return _FIG_SLOPE[-1][1]


def figure(x, y, z, arm):
    """Where a point (game axes, before the ground lift) goes; `arm` is how much of its skin the arm's bones carry."""
    a = abs(x)
    wide = _fig_table(y, _FIG_WIDE)
    if y > torso[1] + 0.068:              # the neck keeps its width, but the shoulder beside it still meets the arm
        wide += (1.0 - ARM_IN / _FIG_EDGE - wide) * step(0.016, 0.050, a)
    # the trunk and the thighs are drawn in; from the knee down the leg is moved whole, or the shin and the boot grow thin
    trunk = a * wide
    if y < pelvis[1]:
        whole = a - _FIG_LEG * (1.0 - wide)
        trunk += (whole - trunk) * step(_fig_hip[1] - 0.030, _fig_knee, y)
    # near the shoulder the place alone decides, so every layer agrees; lower down, where a sleeve hangs beside the coat, its skin
    near = step(_fig_sh[1] - 0.034, _fig_sh[1] - 0.016, y)
    by_place = trunk if a < _FIG_EDGE else a - ARM_IN * (1.0 - step(torso[1] + 0.084, torso[1] + 0.110, y))
    by_skin = trunk + (a - ARM_IN - trunk) * arm
    out = by_skin + (by_place - by_skin) * near
    beside = max(arm * (1.0 - near), near * step(0.044, 0.056, a))
    deep = _fig_table(y, _FIG_DEEP)
    deep += (1.0 - deep) * beside
    # the slope of the shoulders and the round of the deltoid
    high = step(_fig_sh[1] - 0.034, _fig_sh[1] + 0.006, y)
    drop = _fig_slope(a) * high
    out -= 0.0040 * step(0.056, 0.080, a) * step(_fig_sh[1] - 0.026, _fig_sh[1] + 0.008, y)
    return math.copysign(out, x), y - drop, z * deep


def figure_joint(name):
    """The joint's own place in the drawn-in body: across only, the poses are solved for the old heights."""
    q = p(name)
    side = 1.0 if q.x > 0.0 else -1.0
    if name.startswith(_FIG_ARM_BONES):
        return Vector((q.x - side * ARM_IN, q.y, q.z))
    if name.startswith("Shoulder"):
        return Vector((q.x * (1.0 - ARM_IN / _FIG_EDGE), q.y, q.z))
    if name.startswith(("Hip", "Thigh", "Calf", "Foot", "Toe")):
        return Vector((q.x - side * _FIG_LEG * (1.0 - _FIG_WIDE[0][1]) * min(1.0, abs(q.x) / _FIG_LEG), q.y, q.z))
    return q


for _v in bm.verts:
    _w = vert_weights.get(_v, {})
    if _w.get("Head", 0.0) > 0.999:
        continue
    _arm = sum(k for name, k in _w.items() if name.startswith(_FIG_ARM_BONES))
    _x, _y, _z = figure(_v.co.x, _v.co.z, -_v.co.y, _arm)
    _v.co = Vector((_x, -_z, _y))
# On the shoulders a coat lies a millimetre over the shirt, less than the sag of its own facets once they are bent into
# the slope: it is lifted a little there, or the shirt's white shows through a dark suit in specks.
_COATS = {SUIT, SLEEVE_SUIT, LONGCOAT, SLEEVE_LONGCOAT, JACKET, SLEEVE_JACKET, BOMBER, SLEEVE_BOMBER}
bm.normal_update()
_lifted = [(_v, _v.normal.copy()) for _v in {_v for _f in bm.faces if _f.material_index in _COATS for _v in _f.verts}]
for _v, _n in _lifted:
    _v.co += _n * (0.0014 * step(0.024, 0.032, abs(_v.co.x)) * step(torso[1] + 0.040, torso[1] + 0.052, _v.co.z))

# ---- the ground: the soles stand on y = 0 ------------------------------------------------------------------------
# The boot soles reached 19.6 mm below the rig's origin while the renderer stands a body with its origin on the
# pavement (models.vert.glsl: the prone tilt turns a body about y = 0, and the lift there is the body's own
# thickness), so every pedestrian had a quarter of his boots under the road. The whole model, mesh and bones
# together, is lifted by the spec's ground_lift; the weapons take the same constant (build_weapon.py PED_LIFT) so the
# grip stays in the fist, and every pose that is defined in model space (the two-handed hold, the cigarette hand)
# moves with the body and needs no change.
ground_lift = float(spec.get("ground_lift", 0.0))
if ground_lift:
    for _v in bm.verts:
        _v.co.z += ground_lift
_lowest = min(_v.co.z for _v in bm.verts)
if abs(_lowest) > 0.0006:
    print("!! the lowest vertex is at y %+.4f, not on the ground plane: set ground_lift in %s to %+.4f and rebuild the "
          "weapons (build_weapon.py PED_LIFT)" % (_lowest, spec_path, ground_lift - _lowest))

bm.verts.index_update()


def seam_normals():
    """The custom vertex normals of the face/cranium seam, keyed by vertex index: the summed normal of every vertex
    that sits on the seam ring (the three face shells' top rings and the cranium's first ring, all at CRANIUM[0],
    y = h0 - 0.0120). Each shell averages only its own faces otherwise, which draws a crease across the cheeks and
    the temples even though all the rings sit exactly on top of one another; and since the renderer draws the
    cranium (ped_skin) together with any one of the three face shells (ped_skin_f0..2), every one of them takes the
    same normal — one shared vector, so no shape sees a crease."""
    bm.normal_update()
    bm.verts.index_update()
    out = {}
    for k, b in enumerate(CRANIUM_SEAM):
        # Turn 817: the seam ring may be one welded vertex shared by both shells now (vert() returns an existing
        # vertex at the same point and weights), so sum each vertex of the ring once instead of once per shell.
        ring = {b} | {r[k] for r in SEAM_RINGS}
        n = Vector((0.0, 0.0, 0.0))
        for v in ring:
            n += v.normal
        if n.length > 1e-9:
            n.normalize()
            for v in ring:
                out[v.index] = tuple(n)
    # The bare foot narrows into the shin, so its skin looks up where the shin's looks down: over the ankle it takes the
    # normals of the shin beside it.
    at = _ankle_y + ground_lift
    shin = [v for v in _shin if v.is_valid]
    for v in _foot_verts:
        k = step(at - 0.0060, at + 0.0060, v.co.z) if v.is_valid else 0.0
        if k > 0.0 and v.normal.dot(Vector((v.co.x - p("Foot.L" if v.co.x > 0.0 else "Foot.R")[0], v.co.y, 0.0))) > 0.0:
            n = Vector((0.0, 0.0, 0.0))
            for u in sorted(shin, key=lambda u: (u.co - v.co).length_squared)[:4]:
                n += u.normal
            if n.length > 1e-9:
                out[v.index] = tuple((v.normal * (1.0 - k) + n.normalized() * k).normalized())
    return out


seam_vertex_normals = seam_normals()


def shared_edge_normals():
    """{(vertex index, material): normal} where two materials' surfaces run along one edge.

    vert() welds equal points, so the bare arm and the arm under a short sleeve (18 and 16 sides over the same rings) share
    the line down their front and back. Blender takes an edge with more than two faces for a sharp one and splits the normals
    there, and a line stood along the whole forearm. The renderer draws the materials apart, so each gets the smooth normal of
    its own faces. An edge that is open or crossed within one material keeps what Blender makes of it."""
    out = {}
    for v in {v for e in bm.edges if len(e.link_faces) > 2 for v in e.verts}:
        if v.index in seam_vertex_normals:
            continue
        for material in {f.material_index for f in v.link_faces}:
            own = [[f for f in e.link_faces if f.material_index == material] for e in v.link_edges]
            if any(len(fs) > 2 for fs in own) or not any(len(fs) == 2 and len(e.link_faces) > 2 for fs, e in zip(own, v.link_edges)):
                continue
            loops = [lp for lp in v.link_loops if lp.face.material_index == material]
            if not all(lp.face.smooth for lp in loops):
                continue
            n = Vector((0.0, 0.0, 0.0))
            for lp in loops:
                n += lp.face.normal * lp.calc_angle()
            if n.length > 0.5 * sum(lp.calc_angle() for lp in loops):       # not the two sides of one sheet
                out[(v.index, material)] = tuple(n.normalized())
    return out


def split_twins():
    """[(copy, source, material)] where one material's surface runs from a vertex's copy onto the vertex itself.

    face() copies the points only for the faces that are there already, so the skin of the later faces was cut in two before
    the ears: each half had its own normals and its own baked shade. The two are one point of the surface."""
    def wears(v, material):
        return any(f.material_index == material for f in v.link_faces)
    return [(copy, v, material) for (material, v), copy in _twins.items()
            if copy.is_valid and v.is_valid and wears(copy, material) and wears(v, material)]


shared_normals = shared_edge_normals()
print("normals joined along shared edges: %d" % len(shared_normals))
twin_pairs = split_twins()
twin_normals = {}        # vertex -> the normal its shade is baked about
for _copy, _source, _material in twin_pairs:
    _loops = [_lp for _v in (_copy, _source) for _lp in _v.link_loops if _lp.face.material_index == _material]
    _n = sum((_lp.face.normal * _lp.calc_angle() for _lp in _loops), Vector((0.0, 0.0, 0.0)))
    if _n.length > 0.5 * sum(_lp.calc_angle() for _lp in _loops) and all(_lp.face.smooth for _lp in _loops):
        _n = _n.normalized()
        twin_normals[_copy] = _n
        twin_normals.setdefault(_source, _n)
        shared_normals[(_copy.index, _material)] = shared_normals[(_source.index, _material)] = tuple(_n)
print("points joined with their copies: %d of %d, %s" % (len(twin_normals), len(twin_pairs), sorted({MATERIALS[m] for _, _, m in twin_pairs})))


# ---- the baked shade ----------------------------------------------------------------------------------------------
# How much of the sky every vertex sees, as a vertex colour (COLOR_0): rays over the half-space of its normal, no
# longer than SHADE_REACH, against the body and the garment the vertex belongs to — never against another garment,
# because the renderer draws one outfit out of the many in the file. models3d.cpp folds it into the normal's length.
SHADE_REACH = 0.026
SHADE_RAYS = 18
SHADE_BASE = [SHIRT, PANTS, PANTS_LONG, SKIN, COLLAR_CREW, SHOES_LOW]
SHADE_HEAD = [SKIN, SHIRT, COLLAR_CREW]


def shade_group(name):
    """The materials that are drawn together with this one and stand close to it."""
    tail = name.rsplit("_", 1)[-1]
    if tail[:1] == "f" and tail[1:].isdigit() and not any(w in name for w in ("beard", "mask", "balaclava")):
        return ("face", tail[1:])
    for word in ("longcoat", "suit", "jacket", "hoodie", "sweater", "bomber", "coat", "overshirt", "vest", "gilet", "mannequin"):
        if word in name:
            return ("wear", word)
    if name.startswith("ped_helmet"):
        return ("wear", "helmet")
    return ("own", name)


def on_arm(v):
    """How far a vertex is out on an arm, 0..1. In the rest pose the arm hangs a finger's breadth from the flank and the thigh; it moves
    away from both, and in a headset it is held up before the eyes: the shade they threw on it was a brown stripe down its inner side."""
    w = sum(k for name, k in vert_weights[v].items()
            if name.startswith(("UpperArm", "ForeArm", "Hand", "Index", "Middle", "Ring", "Little", "Thumb")))
    return step(0.55, 0.95, w)


def bake_shade():
    skins = {i for i, name in enumerate(MATERIALS) if name.startswith("ped_skin") or name in ("ped_mannequin", "ped_gilet_skin")}
    bm.normal_update()
    bm.verts.ensure_lookup_table()
    coords = [v.co.copy() for v in bm.verts]
    by_group = {}
    sewn = {}
    home = {}
    out_on = [on_arm(v) for v in bm.verts]
    limbs = {}          # the arms alone, by material: what an arm is shaded by
    for f in bm.faces:
        if f in SHADE_FREE:
            continue
        g = shade_group(MATERIALS[f.material_index])
        tri = tuple(v.index for v in f.verts)
        by_group.setdefault(g, []).append(tri)
        if f not in TAILORED and not any(w in MATERIALS[f.material_index] for w in ("sleeve", "gilet_skin")):     # the arm hangs against the flank only at rest
            sewn.setdefault(g, []).append(tri)
        by_group.setdefault(("mat", f.material_index), []).append(tri)
        if min(out_on[k] for k in tri) > 0.0:
            limbs.setdefault(f.material_index, []).append(tri)
        for v in f.verts:
            home.setdefault(v.index, (g, f.material_index))
    base = BVHTree.FromPolygons(coords, [t for m in SHADE_BASE for t in by_group[("mat", m)]])
    head = BVHTree.FromPolygons(coords, [t for m in SHADE_HEAD for t in by_group[("mat", m)]])
    face0 = by_group[("mat", MATERIALS.index("ped_skin_f0"))]
    jaw = BVHTree.FromPolygons(coords, by_group[("mat", SKIN)] + face0)      # no shirt: the undressed body wears none
    skull = BVHTree.FromPolygons(coords, [t for m in SHADE_HEAD for t in by_group[("mat", m)]] + face0)
    own = {}
    sewn = {g: BVHTree.FromPolygons(coords, tris) for g, tris in sewn.items() if g[0] == "wear"}
    rays = []
    for i in range(SHADE_RAYS):
        z = math.sqrt((i + 0.5) / SHADE_RAYS)           # cosine weighted over the half-space
        r, a = math.sqrt(1.0 - z * z), i * 2.399963
        rays.append((r * math.cos(a), r * math.sin(a), z))
    shade = [1.0] * len(coords)
    limb = {m: BVHTree.FromPolygons(coords, tris + (limbs[SKIN] if m != SKIN else [])) for m, tris in limbs.items()}
    for v in bm.verts:
        if v.index not in home or v.normal.length < 0.5 or v in STITCHES:
            continue
        g, material = home[v.index]
        name = MATERIALS[material]
        if g not in own:
            own[g] = BVHTree.FromPolygons(coords, by_group[g])
        if v in cloth_shade:             # shaded in the cut: only what is sewn or laid onto the cloth is missing
            trees = (sewn[g],) if g in sewn else ((jaw,) if material == MANNEQUIN and v.co.z > torso[1] + 0.050 else ())     # the jaw over the throat
        elif g[0] == "face":
            trees = (own[g], head)
        elif g == ("wear", "mannequin"):
            trees = (own[g],)
        elif name.startswith(("ped_beard", "ped_shoes", "ped_sole", "ped_skin_leg", "ped_pants", "ped_shirt")):
            trees = (own[g],)            # the long trousers of SHADE_BASE are not worn over these, and
                                         # the hips, the legs and the shirt run into each other as one garment
        elif name.startswith(("ped_hair", "ped_eye", "ped_iris", "ped_pupil")) or name.startswith("ped_helmet"):
            trees = (own[g], skull)
        else:
            trees = (own[g], base)
        n = twin_normals.get(v, v.normal)
        t1 = n.orthogonal().normalized()
        t2 = n.cross(t1)
        at = v.co + n * 0.0007

        def seen(trees):
            dark = 0.0
            for x, y, z in rays:
                d = t1 * x + t2 * y + n * z
                near = SHADE_REACH
                for tree in trees:
                    hit = tree.ray_cast(at, d, near)
                    if hit[0] is not None:
                        near = hit[3]
                dark += 1.0 - near / SHADE_REACH
            return 1.0 - dark / SHADE_RAYS
        far = out_on[v.index] if v not in cloth_shade and material in limb else 0.0
        open_ = far * seen((limb[material],)) if far > 0.0 else 0.0
        shade[v.index] = (open_ + ((1.0 - far) * seen(trees) if far < 1.0 else 0.0)) * cloth_shade.get(v, 1.0)
    soft = list(shade)                                  # one round of smoothing takes the rays' own noise out
    for v in bm.verts:
        near = [shade[o.index] for o in (e.other_vert(v) for e in v.link_edges) if o.normal.dot(v.normal) > 0.45]
        if near:
            soft[v.index] = 0.5 * shade[v.index] + 0.5 * sum(near) / len(near)
    out = []
    for k, v in zip(soft, bm.verts):
        g, material = home.get(v.index, (None, SHIRT))
        gain = 1.25
        if g is not None and (g[0] == "face" or material in (SKIN, MANNEQUIN)):
            # skin scatters the light into its own shadows; behind the jaw the grid is too coarse for the ear's
            side = step(0.62, 0.74, abs(v.co.x) / s) if v.co.z > h0 - 0.02 else 0.0
            gain = 0.75 - 0.45 * side
        dim = max(0.25, min(1.0, max(k, 0.05) ** gain * shade_of.get(v, 1.0)))
        if material in skins:            # the top fifth of the range is the blood under the skin
            dim *= 0.8 * (1.0 + 0.25 * blood_of.get(v, 0.0))
        out.append(dim)
    joined = {}
    for copy, source, _material in twin_pairs:
        if copy in twin_normals:
            joined.setdefault(source.index, []).append(copy.index)
    for source, copies in joined.items():
        mean = (out[source] + sum(out[k] for k in copies)) / (1 + len(copies))
        for k in [source] + copies:
            out[k] = mean
    return out


for _copy, _source in _twin_of.items():
    if _source in shade_of:
        shade_of.setdefault(_copy, shade_of[_source])
vertex_shade = bake_shade()
weights_of = [vert_weights[v] for v in bm.verts]
me = bpy.data.meshes.new("Ped")
bm.to_mesh(me)
bm.free()
if seam_vertex_normals or shared_normals:
    me.normals_split_custom_set([seam_vertex_normals.get(me.loops[k].vertex_index) or
                                 shared_normals.get((me.loops[k].vertex_index, poly.material_index), (0.0, 0.0, 0.0))
                                 for poly in me.polygons for k in poly.loop_indices])
_shade_layer = me.color_attributes.new("Shade", 'FLOAT_COLOR', 'POINT')
_shade_layer.data.foreach_set("color", [c for k in vertex_shade for c in (k, k, k, 1.0)])
me.color_attributes.active_color = _shade_layer
for name in MATERIALS:
    me.materials.append(bpy.data.materials[name])
body = bpy.data.objects.new("Ped", me)
scene.collection.objects.link(body)

groups = {name: body.vertex_groups.new(name=name) for name in bones}
for i, weights in enumerate(weights_of):
    for name, weight in weights.items():
        groups[name].add([i], weight, 'REPLACE')

# ---- the rig: one bone per joint, all pointing up, parented as the spec says ----
arm_data = bpy.data.armatures.new("PedRig")
arm = bpy.data.objects.new("PedRig", arm_data)
scene.collection.objects.link(arm)
bpy.context.view_layer.objects.active = arm
bpy.ops.object.mode_set(mode='EDIT')
for name in bones:
    eb = arm_data.edit_bones.new(name)
    eb.head = to_blender(figure_joint(name)) + Vector((0.0, 0.0, ground_lift))
    eb.tail = eb.head + Vector((0.0, 0.0, 0.05))
    eb.roll = 0.0
for name in bones:
    parent = parents.get(name)
    if parent:
        arm_data.edit_bones[name].parent = arm_data.edit_bones[parent]
        arm_data.edit_bones[name].use_connect = False
bpy.ops.object.mode_set(mode='OBJECT')

body.parent = arm
modifier = body.modifiers.new("Armature", 'ARMATURE')
modifier.object = arm

bpy.ops.object.select_all(action='SELECT')
bpy.ops.export_scene.gltf(filepath=glb_out, export_format='GLB', use_selection=True, export_yup=True,
                          export_apply=True, export_animations=False, export_vertex_color='ACTIVE')
print("built %s -> %s (build %d, %d faces)" % (spec_path, glb_out, build, len(me.polygons)))
