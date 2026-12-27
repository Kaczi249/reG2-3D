# Builds a pedestrian in Blender from the spec `tools/peds.py --dump-spec` writes.
#
#   blender -b --factory-startup --python tools/blender/build_ped.py -- <ped_spec.json> <out.glb> [build 0|1|2]
#
# The body is lofted torso and limbs, a head with jaw, ears and a hair cap, hands with four fingers wrapped round
# the weapon's grip channel and a thumb over it, feet with a toe — assembled here in bmesh from the spec's rest
# pose. The body lofts quote their own silhouette (half width and half depth per ring, see `body()`), so the torso
# is narrower than the arms that hang beside it: `tools/peds.py` builds its own, older body for measuring only. Blender also builds the rig: an armature with the 47 bones the renderer's
# walk and jump cycles address by name (27 for the body and 20 for the fingers: four fingers and a thumb, two bones
# each, per hand — placed by `_finger_bones` in tools/models/peds.py), vertex groups with weights blended across
# each joint (so the limbs bend instead of breaking at the seams), and the GLB export that carries the skin.
#
# Axes: the game reads glTF (up +Y, forward -Z); Blender is up +Z, forward +Y, and the exporter converts. The rig's
# bones point straight up with roll 0, so a joint's local X is the model's left-right axis — which is what the
# renderer's JointAnim rotates to bend a hip, knee or elbow.
import json
import math
import sys

import bmesh
import bpy
from mathutils import Vector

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

MATERIALS = ["ped_shirt", "ped_pants", "ped_skin", "ped_hair", "ped_shoes", "ped_sleeve", "ped_eye",
             "ped_lip", "ped_iris", "ped_buckle", "ped_sole"] + ["ped_hair_%d" % i for i in range(10)] + \
            ["ped_beard_%d_f%d" % (b, i) for b in range(1, 5) for i in range(8)] + \
            ["ped_skin_f%d" % i for i in range(8)] + ["ped_lip_f%d" % i for i in range(8)] + \
            ["ped_seam_f%d" % i for i in range(8)] + \
            ["ped_sleeve_long", "ped_sleeve_short", "ped_skin_arm", "ped_vest", "ped_vest_pouch",
             "ped_vest_strap", "ped_belt", "ped_pouch", "ped_holster", "ped_gloves", "ped_shoes_low",
             "ped_shoes_boot", "ped_pants_pocket", "ped_helmet", "ped_helmet_visor", "ped_helmet_badge",
             "ped_vest_stripe", "ped_vest_pad", "ped_vest_badge", "ped_cig", "ped_ember", "ped_pupil",
             "ped_jacket", "ped_sleeve_jacket", "ped_sleeve_rolled", "ped_zip", "ped_collar", "ped_collar_crew",
             "ped_placket", "ped_button", "ped_watch", "ped_watch_face", "ped_mannequin",
             "ped_mannequin_eye", "ped_mannequin_iris", "ped_mannequin_brow", "ped_mannequin_lip",
             "ped_hoodie", "ped_sleeve_hoodie", "ped_sweater", "ped_sleeve_sweater",
             "ped_bomber", "ped_sleeve_bomber", "ped_coat", "ped_sleeve_coat",
             "ped_overshirt", "ped_sleeve_overshirt", "ped_bomber_zip", "ped_coat_trim",
             ]
SHIRT, PANTS, SKIN, HAIR, SHOES, SLEEVE, EYE, LIP, IRIS, BUCKLE, SOLE = range(11)
(HAIR_SHORT, HAIR_LONG, HAIR_CAP, HAIR_BUZZ, HAIR_AFRO, HAIR_TAIL, HAIR_MOHAWK, HAIR_BEANIE,
 HAIR_MOP, HAIR_RECEDE) = range(11, 21)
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
MATERIAL_BASE = {"ped_eye": (0.84, 0.84, 0.80),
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
                 "ped_helmet": (0.13, 0.15, 0.18),
                 "ped_helmet_visor": (0.86, 0.66, 0.18),
                 "ped_helmet_badge": (0.80, 0.78, 0.70),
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
                 "ped_mannequin": (0.80, 0.78, 0.74),
                 "ped_mannequin_eye": (0.90, 0.89, 0.86),
                 "ped_mannequin_iris": (0.26, 0.24, 0.22),
                 "ped_mannequin_brow": (0.44, 0.39, 0.35),
                 "ped_mannequin_lip": (0.69, 0.60, 0.56),
                 **{"ped_hair_%d" % i: (0.16, 0.11, 0.08) for i in range(9)},
                 **{"ped_beard_%d_f%d" % (b, i): (0.16, 0.11, 0.08) for b in range(1, 4) for i in range(8)},
                 **{"ped_beard_4_f%d" % i: (0.38, 0.30, 0.24) for i in range(8)},
                 **{"ped_lip_f%d" % i: (0.42, 0.22, 0.20) for i in range(8)},
                 **{"ped_seam_f%d" % i: (0.16, 0.11, 0.08) for i in range(8)}}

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
    "ped_jacket": (0.0, 0.38), "ped_holster": (0.0, 0.38),
    "ped_hoodie": (0.0, 0.88), "ped_sleeve_hoodie": (0.0, 0.88), "ped_sweater": (0.0, 0.92),
    "ped_sleeve_sweater": (0.0, 0.92), "ped_bomber": (0.0, 0.72), "ped_sleeve_bomber": (0.0, 0.72),
    "ped_coat": (0.0, 0.86), "ped_sleeve_coat": (0.0, 0.86), "ped_overshirt": (0.0, 0.90),
    "ped_sleeve_overshirt": (0.0, 0.90),
    "ped_bomber_zip": (0.80, 0.30), "ped_coat_trim": (0.80, 0.28),
    "ped_shoes": (0.0, 0.42), "ped_shoes_boot": (0.0, 0.42), "ped_shoes_low": (0.0, 0.42),
    "ped_buckle": (0.85, 0.24), "ped_zip": (0.82, 0.26), "ped_watch_face": (0.80, 0.20),
    "ped_helmet_visor": (0.15, 0.14), "ped_helmet_badge": (0.80, 0.30), "ped_vest_badge": (0.80, 0.30),
    "ped_watch": (0.0, 0.30), "ped_button": (0.55, 0.35),
    "ped_mannequin": (0.0, 0.42),
    "ped_mannequin_eye": (0.0, 0.14), "ped_mannequin_iris": (0.0, 0.14),
    "ped_mannequin_brow": (0.0, 0.55), "ped_mannequin_lip": (0.0, 0.45),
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


def face(verts, material, outward, smooth=True):
    """One face, wound so its normal points along `outward` (game axes)."""
    try:
        f = bm.faces.new(verts)
    except ValueError:
        # Turn 817: the same points already carry a face of another material — the moustache is built once for the
        # moustache beard, once for the goatee and once for the full beard, all on the same points, in their own
        # materials. Now that vert() welds the points into one vertex, give this face copies of them.
        copies = []
        for v in verts:
            nv = bm.verts.new(v.co)
            vert_weights[nv] = vert_weights[v]
            copies.append(nv)
        f = bm.faces.new(copies)
    f.material_index = material
    f.smooth = smooth
    f.normal_update()
    if f.normal.dot(to_blender(outward)) < 0.0:
        f.normal_flip()
    return f


def loft(profiles, material, bone, sides=12, cap=True, width=1.0, depth=1.0):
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
            gp = Vector(point) + Vector((off.x * ring_width, off.y, off.z * ring_depth))
            pts.append(gp)
            vs.append(vert(gp, ring_bone))
        rings.append((pts, vs))
    built = []
    for i in range(count - 1):
        mid = (Vector(profiles[i][0]) + Vector(profiles[i + 1][0])) * 0.5
        for s in range(sides):
            j = (s + 1) % sides
            quad = [rings[i][1][s], rings[i][1][j], rings[i + 1][1][j], rings[i + 1][1][s]]
            pts = [rings[i][0][s], rings[i][0][j], rings[i + 1][0][j], rings[i + 1][0][s]]
            centre = (pts[0] + pts[1] + pts[2] + pts[3]) * 0.25
            built.append(face(quad, material, centre - mid))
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
    (waist, 0.0382, 0.0316),
    (waist + 0.014, 0.0446, 0.0352),
    (torso[1] + 0.026, 0.0472, 0.0366),
    (torso[1] + 0.042, 0.0498, 0.0378),
    (torso[1] + 0.062, 0.0500, 0.0350),
    (torso[1] + 0.072, 0.0474, 0.0290),   # the shoulder line: a flat shelf out to the sleeve, not a bottle neck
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


def thigh_radius(y):
    """The thigh loft's own radius at height y (pre-girth, the same rings the leg lofts below use): 0.0248 at the
    top ring, 0.0236 at hip - 0.020, then the knee loft's taper to 0.0200."""
    if y >= THIGH_HIP_Y - 0.020:
        return 0.0236 + 0.0012 * min(1.0, (y - (THIGH_HIP_Y - 0.020)) / 0.032)
    span = (THIGH_HIP_Y - 0.020) - (THIGH_KNEE_Y + 0.020)
    return 0.0200 + 0.0036 * max(0.0, min(1.0, (y - (THIGH_KNEE_Y + 0.020)) / span))


def thigh_shrink(y):
    """How far the trouser leg's section has shrunk into the hip ellipse above the thigh's top ring: 0 below it, 1
    (gone) 20 mm up, so the trousers run from the legs to the hips without a step."""
    if y <= THIGH_TOP_Y:
        return 0.0
    u = min(1.0, (y - THIGH_TOP_Y) / 0.020)
    return u * u * (3.0 - 2.0 * u)


def trouser_half_width(y):
    """The trouser shell's own half width at height y (its widest point, at the side): the hip ellipse or the thigh
    section grown by the margin, whichever is wider — for the cargo pocket and the holster to sit on."""
    hx0, _hz0 = hip_ellipse(y)
    width = hx0 * girth
    if y <= THIGH_TOP_Y:
        leg = (thigh_radius(y) * 1.0 + TROUSER_MARGIN / girth) * girth
        width = max(width, THIGH_CX + leg * (1.0 - thigh_shrink(y)))
    return width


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


def trouser_shell(material, sides=14):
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
    layer drops the waistband rows of its copy)."""
    rows = [(CROTCH_Y, 1.0), (pelvis[1] - 0.040, 1.0), (pelvis[1] - 0.034, 1.0), (pelvis[1] - 0.026, 1.0),
            (pelvis[1] - 0.016, 1.0), (pelvis[1] - 0.006, 1.0), (pelvis[1] + 0.004, 1.0),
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


body([(x, y, z) for y, x, z in SHIRT_PROFILE], SHIRT, torso_weights, cap=(False, True))
TROUSER_FACES = set(trouser_shell(PANTS))
# The neck is thinner than the jaw it carries: at the old 0.021 radius it was wider than the chin, so the bottom of
# the head stood inside the neck and the face read as a ball with no jaw at all. Its girth follows the body's only
# partly — a heavy build has a thick neck, not a jaw swallowed by it — and the two lofts blend along the chain
# (Chest → Neck → Neck2) so the throat bends with the chest and the head's own tilt.
neck_girth = 1.0 + 0.35 * (girth - 1.0)
loft([
    (Vector((0.0, torso[1] + 0.060, 0.0)), 0.0225 * neck_girth),
    (Vector((0.0, torso[1] + 0.076, 0.0)), 0.0190 * neck_girth),
    (Vector((0.0, neck[1] + 0.002, 0.0)), 0.0158 * neck_girth),
], SKIN, neck_weights, sides=12, cap=False)
loft([
    (Vector((0.0, neck[1] + 0.002, 0.0)), 0.0158 * neck_girth),
    (Vector((0.0, neck[1] + 0.011, 0.0)), 0.0150 * neck_girth),
], SKIN, neck_weights, sides=12, cap=False)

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
face_z = -skull_r
s = skull_r
h0 = head[1]
# (height above the head joint in metres, half width, half depth, z centre) — the last three in skull radii.
# The same from the cheekbones up in every shape: the nine hair styles quote the widest skull with skull_at_widest()
# and the beards their own face's sections with skull_at(), and the hairline runs at the temples (-0.012), so
# anything above that must be common to all of them.
CRANIUM = [
    (-0.0120, 0.70, 0.80, -0.13),   # below the cheekbones, at the hairline
    (-0.0070, 0.76, 0.88, -0.06),   # cheekbones
    (-0.0020, 0.78, 0.915, -0.03),  # under the eyes
    (+0.0005, 0.782, 0.9185, -0.027),   # the socket floor (Y 0.01 of sculpt_offset), the recess's own height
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
# Three faces: the jaw, the chin, the nose and the mouth differ, the cranium above does not.
# (rings, nose profiles, nose width, nostril, mouth half width); nose rings are (height, z centre, radius) in
# skull radii, from the root under the brow to the base between the nostrils.
FACE_SHAPES = [
    # 0 — an oval face: a soft jaw, a medium chin, a straight nose
    ([(-0.0305, 0.25, 0.30, -0.485),  # under the chin
      (-0.0260, 0.44, 0.51, -0.395),  # chin
      (-0.0215, 0.55, 0.625, -0.295), # lower jaw
      (-0.0190, 0.596, 0.660, -0.236),    # the hollow under the cheekbone (Y -0.51)
      (-0.0170, 0.64, 0.70, -0.20),   # jaw, at the mouth
      (-0.0145, 0.68, 0.77, -0.16)],  # cheek, under the hairline
     [(+0.0042, -0.908, 0.048),
      (+0.0010, -0.932, 0.052),
      (-0.0022, -0.960, 0.068),
      (-0.0048, -0.984, 0.084),
      (-0.0070, -0.998, 0.100),
      (-0.0088, -0.986, 0.108),
      (-0.0102, -0.966, 0.082),
      (-0.0108, -0.948, 0.036)], 1.25, (0.062, -0.0088, -0.990), 0.25),
    # 1 — a square face: a wide flat jaw and chin, a wider and shorter nose, a wider mouth
    ([(-0.0295, 0.37, 0.34, -0.44),
      (-0.0250, 0.56, 0.55, -0.375),
      (-0.0212, 0.66, 0.64, -0.27),
      (-0.0190, 0.676, 0.672, -0.213),
      (-0.0170, 0.69, 0.71, -0.18),
      (-0.0145, 0.69, 0.76, -0.15)],
     [(+0.0040, -0.906, 0.050),
      (+0.0008, -0.930, 0.056),
      (-0.0024, -0.957, 0.073),
      (-0.0050, -0.980, 0.090),
      (-0.0072, -0.993, 0.105),
      (-0.0090, -0.982, 0.112),
      (-0.0104, -0.962, 0.086),
      (-0.0110, -0.944, 0.038)], 1.38, (0.070, -0.0090, -0.984), 0.29),
    # 2 — a long narrow face: a longer chin, a narrower jaw, a long narrow nose, a small mouth
    ([(-0.0325, 0.21, 0.285, -0.53),
      (-0.0272, 0.38, 0.49, -0.46),
      (-0.0225, 0.50, 0.60, -0.325),
      (-0.0190, 0.545, 0.645, -0.248),
      (-0.0170, 0.58, 0.68, -0.22),
      (-0.0145, 0.63, 0.76, -0.18)],
     [(+0.0044, -0.910, 0.043),
      (+0.0012, -0.936, 0.048),
      (-0.0022, -0.966, 0.062),
      (-0.0052, -0.992, 0.078),
      (-0.0076, -1.006, 0.090),
      (-0.0096, -0.994, 0.098),
      (-0.0110, -0.974, 0.074),
      (-0.0116, -0.956, 0.032)], 1.18, (0.055, -0.0096, -0.998), 0.21),
]
def blend_face(a, b, t, nose_len=1.0, nose_w_mul=1.0, mouth_mul=1.0):
    """A face shape mixed between two of the authored ones: every ring, nose section, nose width, nostril and mouth
    width is a linear mix, then the nose is stretched down from its root (`nose_len`), widened (`nose_w_mul`) and
    the mouth scaled (`mouth_mul`). A convex mix of two valid ring tables is itself a valid shell, so the generated
    shapes need no hand checking, and the three authored ones (0, 1, 2) stay exactly as they were — the hero wears 1.
    Turn 764: the model carries eight faces instead of three."""
    rings = [tuple(a[0][i][k] + (b[0][i][k] - a[0][i][k]) * t for k in range(4)) for i in range(len(a[0]))]
    root_y = a[1][0][0] + (b[1][0][0] - a[1][0][0]) * t
    nose = []
    for i, (ay, az, ar) in enumerate(a[1]):
        by, bz, br = b[1][i]
        y = ay + (by - ay) * t
        nose.append((root_y + (y - root_y) * nose_len, az + (bz - az) * t, (ar + (br - ar) * t) * nose_w_mul))
    nose_w = (a[2] + (b[2] - a[2]) * t) * nose_w_mul
    ny = a[3][1] + (b[3][1] - a[3][1]) * t
    nostril = (a[3][0] + (b[3][0] - a[3][0]) * t, root_y + (ny - root_y) * nose_len, a[3][2] + (b[3][2] - a[3][2]) * t)
    mouth_w = (a[4] + (b[4] - a[4]) * t) * mouth_mul
    return (rings, nose, nose_w, nostril, mouth_w)


FACE_SHAPES = FACE_SHAPES + [
    blend_face(FACE_SHAPES[0], FACE_SHAPES[1], 0.50, nose_len=1.02, mouth_mul=1.04),            # 3 oval-square
    blend_face(FACE_SHAPES[1], FACE_SHAPES[2], 0.50, nose_len=0.97, mouth_mul=0.96),            # 4 square-narrow
    blend_face(FACE_SHAPES[0], FACE_SHAPES[2], 0.50, nose_len=1.04, nose_w_mul=0.94),           # 5 oval-narrow
    blend_face(FACE_SHAPES[0], FACE_SHAPES[1], 0.30, nose_len=1.06, nose_w_mul=1.06, mouth_mul=0.95),   # 6
    blend_face(FACE_SHAPES[2], FACE_SHAPES[1], 0.35, nose_len=0.95, nose_w_mul=1.08, mouth_mul=1.06),   # 7
]
HEAD_RINGS = FACE_SHAPES[0][0] + CRANIUM


def skull_at(y, rings=None):
    """Half width, half depth and z centre (metres) of the skull at height y above the head joint: the ring table
    read between two sections, so the hair and the ears can quote the head rather than guess at it."""
    table = rings if rings is not None else HEAD_RINGS
    if y <= table[0][0]:
        ring = table[0]
        return ring[1] * s, ring[2] * s, ring[3] * s
    for lower, upper in zip(table, table[1:]):
        if y <= upper[0]:
            t = (y - lower[0]) / (upper[0] - lower[0])
            return tuple((lower[k] + (upper[k] - lower[k]) * t) * s for k in (1, 2, 3))
    ring = table[-1]
    return ring[1] * s, ring[2] * s, ring[3] * s


def skull_at_widest(y):
    """The widest of the eight faces at height y: the hair is shared by all of them, so it has to clear the widest
    jaw and not only the one this ped happens to wear (the beards, built per face since turn 795, quote their own
    section table instead)."""
    return tuple(max(v) for v in zip(*(skull_at(y, shape[0] + CRANIUM) for shape in FACE_SHAPES)))


def sculpt_offset(x, y_rel, a):
    """Small displacements (metres) that turn the elliptical skull section into a face: a brow ridge over the eyes,
    a recessed socket around each eye, cheekbones, a hollow under them, a muzzle carrying the lips and a chin.
    `a` is the ring angle (0 = front), so only the face side is touched; the back of the head stays the clean
    ellipse the hair quotes."""
    front = max(0.0, math.cos(a))
    if front <= 1e-6:
        return 0.0, 0.0
    X, Y = x / s, y_rel / s

    def g(v, c, w):
        return math.exp(-((v - c) / w) ** 2)

    dx = dz = 0.0
    # The brow ridge runs over the eyes, not over the bridge of the nose (the old ridge was centred on X = 0 and sat
    # at the forehead ring): it is strongest above each eye, so the brow overhangs the socket and throws it into
    # shade, and the forehead above it stays a plain dome.
    brow = g(Y, 0.32, 0.16) * (0.66 + 0.34 * g(abs(X), 0.34, 0.24)) * front
    dz -= 0.072 * brow
    for side in (1.0, -1.0):
        # The eye socket is a deep, flat-bottomed recess following the orbital plane, not the skull's ellipse: the
        # ellipse curves forward towards the nose, so a Gaussian recess left the inner side of the eye buried in
        # skin and the pupil read as looking at the nose (cross-eyed). `orbit` is the height the ellipse stands
        # forward of its own value at the eye centre; adding it back inside keeps the socket floor level across the
        # whole eye, wide towards the nose and narrow to the temple. The recess is narrow in height (wy) so the
        # brow ring above and the cheek ring below stay out and form the socket's rim.
        d = X - side * 0.33
        wx = math.exp(-(d / (0.27 if d * side < 0.0 else 0.23)) ** 4)
        wy = g(Y, 0.10, 0.13)
        # `orbit` is the height the ellipse stands off its own value at the eye centre (positive towards the nose,
        # negative towards the temple); adding it back over the eye's whole width levels the socket floor in x, so a
        # flat eye lens sits inside the recess instead of poking out at its outer corner.
        orbit = 0.95 * (math.sqrt(max(0.0, 1.0 - (X / 0.80) ** 2)) - 0.911)
        socket = wx * wy * front
        dz += 0.105 * socket + orbit * min(1.0, wx * 1.2) * wy * front
        # The cheekbone: a ridge under the outer half of the eye, out and forward; and the hollow under it, so the
        # cheek has a bone and a shadow line instead of one smooth balloon from the eye to the jaw.
        cheek = g(X, side * 0.50, 0.17) * g(Y, -0.16, 0.11) * front
        dz -= 0.038 * cheek
        dx += side * 0.030 * cheek
        hollow = g(X, side * 0.40, 0.16) * g(Y, -0.50, 0.16) * front
        dz += 0.034 * hollow
    muzzle = g(Y, -0.61, 0.18) * g(X, 0.0, 0.26) * front
    dz -= 0.020 * muzzle
    chin = g(Y, -0.85, 0.16) * g(X, 0.0, 0.24) * front
    dz -= 0.058 * chin
    return dx * s, dz * s


def skull_front(x, y_rel, rings=None):
    """The sculpted skin's front z at (x, height above the head joint): the ring section plus sculpt_offset()."""
    hx, hz, zc = skull_at(y_rel, rings)
    t = max(-1.0, min(1.0, x / max(hx, 1e-9)))
    a = math.asin(t)
    z = zc - hz * math.sqrt(max(0.0, 1.0 - t * t))
    _dx, dz = sculpt_offset(x, y_rel, a)
    return z + dz


def head_shell(rings, material, bone, sides=24, caps=(True, True)):
    """The skull: a closed stack of the face sections (each given as (height, half width, half depth, z centre) in
    metres) with the facial planes of sculpt_offset() pushed into the front half. Sections rather than a loft along
    a path, because loft() builds its rings square to the path and a section that steps forward for the chin would
    tilt the one above it."""
    ring_vs, ring_pts = [], []
    for y, hx, hz, zc in rings:
        angles = [2.0 * math.pi * i / sides for i in range(sides)]
        pts = []
        for a in angles:
            x = math.sin(a) * hx
            z = zc - math.cos(a) * hz
            dx, dz = sculpt_offset(x, y - h0, a)
            pts.append(Vector((x + dx, y, z + dz)))
        ring_pts.append(pts)
        ring_vs.append([vert(gp, bone) for gp in pts])
    for i in range(len(rings) - 1):
        mid_z = 0.5 * (rings[i][3] + rings[i + 1][3])
        for k in range(sides):
            j = (k + 1) % sides
            quad = [ring_vs[i][k], ring_vs[i][j], ring_vs[i + 1][j], ring_vs[i + 1][k]]
            pts = [ring_pts[i][k], ring_pts[i][j], ring_pts[i + 1][j], ring_pts[i + 1][k]]
            centre = (pts[0] + pts[1] + pts[2] + pts[3]) * 0.25
            face(quad, material, centre - Vector((0.0, centre.y, mid_z)))
    for end, sign, wanted in ((0, -1.0, caps[0]), (len(rings) - 1, 1.0, caps[1])):
        if not wanted:
            continue
        y, _hx, _hz, zc = rings[end]
        centre = vert(Vector((0.0, y, zc)), bone)
        vs = ring_vs[end]
        for k in range(sides):
            j = (k + 1) % sides
            face([centre, vs[k], vs[j]], material, Vector((0.0, sign, 0.0)))
    return ring_vs


# The top ring of each of the three face shells (all three at CRANIUM[0]) and the cranium's own first ring: the two
# sides meet there in separate vertices — they have to, the renderer picks the face shape by material (ped_skin_f0..2
# against ped_skin) — and `seam_normals()` below gives the seam the normal of both sides' faces together.
SEAM_RINGS = []


def nose_shell(profiles, material, bone, nose_w, sides=16, depth=0.82):
    """The nose: a stack of horizontal elliptical sections (height above the head joint, z centre and radius in
    skull radii), built the way the skull is. A loft along the sloped bridge tilted its rings and folded the tip
    (three inverted faces per shape); horizontal sections keep every ring square to the face and let the ridge run
    from the root under the brow to a rounded tip and a flat base between the nostrils."""
    angles = [2.0 * math.pi * i / sides for i in range(sides)]
    ring_vs, ring_pts = [], []
    for y_rel, z_s, r in profiles:
        y = h0 + y_rel
        rx = r * nose_w * s
        rz = r * depth * s
        zc = z_s * s
        pts = [Vector((math.sin(a) * rx, y, zc - math.cos(a) * rz)) for a in angles]
        ring_pts.append(pts)
        ring_vs.append([vert(gp, bone) for gp in pts])
    for i in range(len(profiles) - 1):
        mid_y = h0 + 0.5 * (profiles[i][0] + profiles[i + 1][0])
        mid_z = 0.5 * (profiles[i][1] + profiles[i + 1][1]) * s
        for k in range(sides):
            j = (k + 1) % sides
            quad = [ring_vs[i][k], ring_vs[i][j], ring_vs[i + 1][j], ring_vs[i + 1][k]]
            pts = [ring_pts[i][k], ring_pts[i][j], ring_pts[i + 1][j], ring_pts[i + 1][k]]
            centre = (pts[0] + pts[1] + pts[2] + pts[3]) * 0.25
            face(quad, material, centre - Vector((0.0, mid_y, mid_z)))
    for end, sign in ((0, 1.0), (len(profiles) - 1, -1.0)):
        y_rel, z_s, _r = profiles[end]
        y = h0 + y_rel
        zc = z_s * s
        centre = vert(Vector((0.0, y, zc)), bone)
        vs = ring_vs[end]
        for k in range(sides):
            j = (k + 1) % sides
            face([centre, vs[k], vs[j]], material, Vector((0.0, sign, 0.0)))


def build_face(shape, index):
    """One face shape: the sculpted skull shell, the nose with its wings and nostrils, the lips and the seam of the
    mouth. Every one of them is drawn in this shape's own skin and lip materials (ped_skin_f0..2, ped_lip_f0..2),
    which is how the renderer draws the shape an instance was given and leaves the other two out."""
    skin = MATERIALS.index("ped_skin_f%d" % index)
    lip = MATERIALS.index("ped_lip_f%d" % index)
    seam = MATERIALS.index("ped_seam_f%d" % index)
    rings, nose, nose_w, nostril, mouth_w = shape
    # Only the rings below the hairline differ between the three faces: the cranium above them is built once, in
    # the shared skin material (build_cranium below), instead of being copied into all three ped_skin_f0..2 shells.
    table = rings + [CRANIUM[0]]
    rings_vs = head_shell([(h0 + y, hx * s, hz * s, zc * s) for y, hx, hz, zc in table], skin, "Head", sides=28,
                          caps=(True, False))
    SEAM_RINGS.append(rings_vs[-1])

    def at_face(xs, y_rel, inset=0.0):
        """A point on this face's skin at x = xs * s, `inset` * s in front of the surface."""
        x = xs * s
        return Vector((x, h0 + y_rel, skull_front(x, y_rel, table) - inset * s))

    # The nose: a tapered ridge from the root under the brow through the bridge to a rounded tip and a base between
    # the nostrils; the wing spheres give it alae, so it is a nose and not a stick on a flat cheek.
    nose_shell(nose, skin, "Head", nose_w * 1.04, depth=0.78)
    for side in (1.0, -1.0):
        # Turn 950: with the tip rolled under, the nostrils are dark openings tucked beneath it instead of two
        # lip-coloured beads hanging off a flat base, and the wings sit a little fuller beside the tip.
        sphere((side * (nostril[0] + 0.045) * s, h0 + nostril[1] - 0.0006, nostril[2] * s + 0.020 * s),
               0.056 * s, skin, "Head", rings=4, sides=8, scale=(0.92, 0.78, 0.95))
        sphere((side * nostril[0] * 0.95 * s, h0 + nostril[1] - 0.0022, nostril[2] * s - 0.020 * s), 0.032 * s,
               seam, "Head", rings=3, sides=8, scale=(1.0, 0.50, 0.80))

    # The mouth: two lips that meet at the corners over a dark seam. A loft's `depth` squashes the cross-section
    # across the path and `width` front to back, so the first version's `depth=0.34` made two 0.8 mm tall ridges
    # standing 1.2 mm off the face, and their paths stayed 4.8 mm apart all the way out — the lips never touched and
    # the corners of the mouth were an open gap. Now each lip's path climbs/falls to the seam line at the corners
    # (`dy * (1 - t**1.8)`), the radius is the lip's height with `width=0.55` giving only the protrusion, so the two
    # tubes touch along the whole seam and meet in a corner, and the seam tube sits a hair proud of the crease.
    # Turn 737: the lips sat 2 mm proud of the chin in a side view — a muzzle instead of a mouth. They are flatter
    # now (0.42 of the tube's radius in front of the face, not 0.55), the corners roll back into the skin
    # (`tuck`, squared towards the corners), and the seam is a finer dark crease.
    lip_columns = (-1.0, -0.76, -0.42, 0.0, 0.42, 0.76, 1.0)
    seam_y = -0.0166

    def lip_loft(dy, height, factors, bow=0.0, tuck=0.014):
        pts = []
        for x, k in zip(lip_columns, factors):
            t = abs(x)
            y = seam_y + dy * (1.0 - t ** 1.9)
            if bow:
                y -= bow * (1.0 - min(1.0, t / 0.6))
            pts.append((at_face(x * mouth_w, y, 0.0002 + tuck * t * t), height * k * s))
        loft(pts, lip, "Head", sides=10, width=0.42, depth=1.0, cap=False)

    lip_loft(+0.0010, 0.034, (0.26, 0.80, 1.00, 0.92, 1.00, 0.80, 0.26), bow=0.0004)   # the upper lip, cupid's bow
    lip_loft(-0.0011, 0.040, (0.26, 0.80, 1.00, 1.08, 1.00, 0.80, 0.26))                 # the lower, fuller in front
    seam_xs = (-0.94, -0.72, -0.38, 0.0, 0.38, 0.72, 0.94)
    seam_f = (0.26, 0.80, 0.95, 1.0, 0.95, 0.80, 0.26)
    loft([(at_face(x * mouth_w, seam_y, 0.0004 + 0.016 * x * x), 0.012 * k * s) for x, k in zip(seam_xs, seam_f)],
         seam, "Head", sides=6, width=0.80, depth=1.0, cap=False)


def build_cranium():
    """The skull above the hairline: the same eleven sections in every face shape, one shell in ped_skin (28 sides
    and a ring at the socket floor and under the brow rim, so sculpt_offset's eye socket and brow ridge are sampled
    where they change)."""
    return head_shell([(h0 + y, hx * s, hz * s, zc * s) for y, hx, hz, zc in CRANIUM], SKIN, "Head", sides=28,
                      caps=(False, True))[0]


for shape_index, shape in enumerate(FACE_SHAPES):
    build_face(shape, shape_index)
CRANIUM_SEAM = build_cranium()

# The eyes: a white lens lofted along the socket floor, an iris and a pupil on it, an eyelid over each edge in skin
# and a brow on the brow ridge. The socket floor lies ~3 mm behind the brow ring and ~2 mm behind the cheek ring, so
# the eye sits in a socket; the lens is 0.6 mm proud of the floor and follows its curve (an ellipsoid lens that flat
# sank into the floor on the nose side, and the pupil read as looking inwards), the lids crop the white to an almond
# and give the eye an edge. Eyes, brows and ears are shared by the three shapes: they sit at the eye line, above
# everything the shapes disagree about.
eye_x = 0.33 * s
eye_y = h0 + 0.0040
eye_floor = skull_front(eye_x, 0.0040)
eye_front = eye_floor - 0.026 * s
for sx in (1.0, -1.0):
    ex = sx * eye_x
    loft([(Vector((ex + t * 0.145 * s, eye_y, skull_front(ex + t * 0.145 * s, 0.0040) - 0.010 * s)),
           r * s, 1.0, 0.016 / r)
          for t, r in ((-1.0, 0.016), (-0.72, 0.038), (-0.40, 0.054), (0.0, 0.060),
                       (0.40, 0.054), (0.72, 0.038), (1.0, 0.016))],
         EYE, "Head", sides=10)
    sphere((ex, eye_y, eye_front + 0.006 * s), s, IRIS, "Head", rings=3, sides=10,
           scale=(0.053, 0.053, 0.010))
    sphere((ex, eye_y, eye_front - 0.002 * s), s, PUPIL, "Head", rings=3, sides=8,
           scale=(0.024, 0.024, 0.006))
    # The lids: a tube over each edge of the lens, its inner edge following the lip of the lid down to the corner
    # (|t| = 1 at the canthus), placed in front of the socket skin and of the white it crops.
    for sign, cover, r_mid, r_end in ((1.0, 0.044, 0.017, 0.010), (-1.0, 0.048, 0.015, 0.010)):
        profiles = []
        for t in (-1.0, -0.72, -0.38, 0.0, 0.38, 0.72, 1.0):
            a = abs(t)
            r = (r_mid + (r_end - r_mid) * a ** 1.6) * s
            x = ex + t * 0.175 * s
            y = eye_y + sign * (cover * (1.0 - a ** 1.35) * s + r * 0.9)
            z = min(skull_front(x, y - h0) - 0.004 * s, eye_front + r * 0.80 - 0.0001)
            profiles.append((Vector((x, y, z)), r))
        loft(profiles, SKIN, "Head", sides=8, depth=0.80, cap=False)
    # Turn 756: the upper lid's inner rim carries a lash line. The lid was plain skin from the white up to the
    # crease, so at any distance the eye read as a white almond with nothing but a brow above it; a thin dark tube
    # (the hair's own colour, since a lash is the hair's colour) follows the same arc a shade lower and a shade
    # forward of the lid tube's lower edge, and stops at the canthi.
    lash = []
    for t in (-0.94, -0.70, -0.38, 0.0, 0.38, 0.70, 0.94):
        a = abs(t)
        r = (0.0125 - 0.0052 * a ** 1.6) * s
        x = ex + t * 0.170 * s
        y = eye_y + (0.044 * (1.0 - a ** 1.35)) * s - 0.0022 * s
        # In front of the white, not behind it: the white's front plane is eye_front and the lid's tube touches it
        # (its centre stands r*0.8 back and its depth 0.8 r brings the face of it level), so a lash centred at
        # eye_front + r*0.8 was buried inside the lid.
        z = min(skull_front(x, y - h0) - 0.004 * s, eye_front - 1.1 * r)
        lash.append((Vector((x, y, z)), r))
    loft(lash, HAIR, "Head", sides=6, depth=0.70, cap=(True, True))
    # The brow: a thick low strip of hair on the brow ridge, its inner end sitting down on the bridge (the scowl of
    # the reference sheet's face), the arch above the pupil and the tail dropping towards the temple.
    loft([
        (Vector((sx * x * s, h0 + y, skull_front(sx * x * s, y) - 0.0022 * s)), r * s)
        for x, y, r in ((0.12, 0.0052, 0.016), (0.26, 0.0074, 0.024), (0.40, 0.0088, 0.026),
                        (0.53, 0.0082, 0.021), (0.62, 0.0066, 0.012))
    ], HAIR, "Head", sides=6, depth=0.72)

# The ears: flattened against the sides of the head and a couple of millimetres proud of it, tall enough to read
# as an ear under the hair instead of a shard. Turn 737: an oval plate with a rolled helix rim around its top and
# back edge (a small tube along the outline, 0.9 mm proud) — a flat disc had no ear in it at all.
for sx in (1.0, -1.0):
    _ey, _ez, _ry, _rz = h0 - 0.0010, 0.008 * s, 0.188 * 1.12 * s, 0.188 * 0.58 * s
    sphere((sx * 0.795 * s, _ey, _ez), 0.188 * s, SKIN, "Head", rings=5, sides=12,
           scale=(0.30, 1.12, 0.58))
    rim_pts = []
    for k in range(11):
        ang = -1.15 + (k / 10.0) * 4.05       # from the front of the lobe, over the top, round the back
        # Turn 950: the tube tapers to the lobe and the back so its ends roll into the plate instead of standing
        # there as two beads.
        rim_pts.append((Vector((sx * (0.795 * s + 0.0010),
                                _ey + math.cos(ang) * _ry,
                                _ez + math.sin(ang) * _rz)),
                        0.00045 + 0.00062 * math.sin(math.pi * k / 10.0) ** 0.5))
    loft(rim_pts, SKIN, "Head", sides=6, cap=(True, True))
    # Turn 756: an inner fold (the antihelix) and the lobe. The rim made the outline of an ear and the plate inside
    # was a bare oval: the antihelix is a second, shorter arc of the same tube a third of the way in from the rim
    # (from the top of the ear down the back to the lobe), and the lobe a small swelling at the bottom front,
    # both in skin so the shading does the work.
    anti = []
    for k in range(7):
        ang = 0.55 + (k / 6.0) * 2.30           # from above the canal, round the back, down to the lobe
        anti.append((Vector((sx * (0.795 * s + 0.0022),
                             _ey + math.cos(ang) * _ry * 0.58,
                             _ez + math.sin(ang) * _rz * 0.60)),
                     0.00032 + 0.00058 * math.sin(math.pi * k / 6.0) ** 0.5))
    loft(anti, SKIN, "Head", sides=6, cap=(True, True))
    sphere((sx * (0.795 * s + 0.0012), _ey - _ry * 0.86, _ez - _rz * 0.10), 0.0031, SKIN, "Head", rings=3, sides=8,
           scale=(0.62, 1.05, 0.95))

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
def hair_ring(y, k, out=0.0005):
    """A hood ring at height y above the head joint: the skull's section there, k times over and `out` metres more.
    The widest of the three faces, so a hood clears the square jaw as well as the narrow one."""
    hx, hz, zc = skull_at_widest(y)
    return (h0 + y, hx * k + out, hz * k + out, zc)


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


def skull_pt(a, y, k=1.0, out=0.0, z_off=0.0):
    """The point on the (widest) skull at angle a and height y above the head joint, k times over and `out` metres
    off the skin; angle 0 is the front of the face and pi the back of the head."""
    hx, hz, zc = skull_at_widest(y)
    return Vector((math.sin(a) * (hx * k + out), h0 + y, zc + z_off - math.cos(a) * (hz * k + out)))


def hair_cap(edge, material, k=1.045, k_top=1.13, out=0.0007, top=0.0348, sides=28, rows=7, bone="Head",
             comb=0.0, comb_n=12, comb_phase=0.0, rip=0.0, rip_n=9, clearance=0.0003):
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
    (`clearance` metres of hair over the skin); rows above the skull's flat top (0.0337) need none."""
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

    ring_vs, ring_pts = [], []
    for row in table:
        pts = [cap_point(a, y, rr, roff, extra) for a, y, rr, roff, extra in row]
        ring_pts.append(pts)
        ring_vs.append([vert(gp, bone) for gp in pts])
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
    for sidx in range(sides):
        j = (sidx + 1) % sides
        face([centre, ring_vs[-1][sidx], ring_vs[-1][j]], material, Vector((0.0, 1.0, 0.0)))


def _jitter(i, seed):
    """A deterministic number in 0..1 for a lock index: so a head of hair is uneven the same way on every build."""
    v = math.sin(i * 12.9898 + seed * 78.233) * 43758.5453
    return v - math.floor(v)


def hair_flow(edge, material, count=20, k=1.045, k_top=1.13, out=0.0016, top=0.0348, bone="Head", seed=0,
              t_end=-0.045, radius=0.0031, width=1.30, depth=0.42, sweep=0.0, sides=5, flare=0.030):
    """Combed clumps of hair lying over a hair_cap(): `count` flattened locks, each laid along a meridian of the
    skull from near the crown (`t` 0.92) down over the hairline (`t` 0, and past it to `t_end` — the uneven edge),
    each with its own length, thickness and sideways drift (`sweep`, radians of angle drift from the crown to the
    tip, so the locks lie combed to one side instead of radiating). They stand 1-2 mm proud of the cap, so the hair
    reads as strands over the scalp instead of a smooth helmet with a hard rim."""
    for i in range(count):
        u = _jitter(i, seed)
        v = _jitter(i + 37, seed)
        w = _jitter(i + 91, seed)
        a = 2.0 * math.pi * (i + 0.5 + 0.45 * (u - 0.5)) / count
        a = a + sweep * (0.55 + 0.45 * w)
        end_t = t_end - 0.050 * v
        lift = out * (0.75 + 0.55 * w)
        rad = radius * (0.72 + 0.52 * v)
        ts = (0.92, 0.74, 0.54, 0.34, 0.14, 0.0, end_t * 0.55, end_t)
        radii = (0.46, 0.80, 1.00, 0.96, 0.80, 0.62, 0.42, 0.16)
        pts = []
        for t, rk in zip(ts, radii):
            y = edge(a) + (top - edge(a)) * t
            tt = max(0.0, t)
            kk = k + (k_top - k) * (tt ** 1.4) + flare * (1.0 - tt) * (0.6 + 0.4 * w)
            pts.append((skull_pt(a, y, kk, lift + 0.0004 * (1.0 - tt)), rad * rk, width, depth))
        loft(pts, material, bone, sides=sides, cap=(False, True))


def hair_tuft(base, normal, along, height, half_along, half_side, material, bone="Head"):
    """One pointed tuft of hair: a four-sided blade standing on the scalp at `base` and rising `height` metres out
    along `normal` (half depth `half_along` in the scalp direction `along`, half breadth `half_side` across it),
    with one smaller mid ring so the blade narrows instead of being a raw pyramid and a tip vertex."""
    n = normal.normalized()
    across = along.cross(n).normalized()

    def ring(h, s_along, s_side):
        c = base + n * h
        pts = [c - along * (half_along * s_along) - across * (half_side * s_side),
               c + along * (half_along * s_along) - across * (half_side * s_side),
               c + along * (half_along * s_along) + across * (half_side * s_side),
               c - along * (half_along * s_along) + across * (half_side * s_side)]
        return pts, [vert(p, bone) for p in pts]

    l_pts, lower = ring(0.0, 1.0, 1.0)
    u_pts, upper = ring(0.55 * height, 0.56, 0.48)
    tip_pt = base + n * height
    tip = vert(tip_pt, bone)
    for i in range(4):
        j = (i + 1) % 4
        # The outward vector is computed in game space (the ring points), not from the BMVerts' Blender-space .co:
        # subtracting a game-space vector from .co and letting face() convert it again pointed the normals of the
        # mohawk spikes at random.
        out1 = (l_pts[i] + l_pts[j] + u_pts[j] + u_pts[i]) * 0.25 - (base + n * (0.24 * height))
        face([lower[i], lower[j], upper[j], upper[i]], material, out1)
        out2 = (u_pts[i] + u_pts[j] + tip_pt) / 3.0 - (base + n * (0.78 * height))
        face([upper[i], upper[j], tip], material, out2)


def hair_crest(material):
    """A mohawk: eleven separate pointed blades along the sagittal midline from the forehead over the crown to the
    back, each standing on the skull's own surface and pointing out along its radial normal, over a low shaved base
    ridge so the scalp shows between the spikes but not a gap under them."""
    stations = ((0.0116, 'f', 0.0036, 0.20), (0.0160, 'f', 0.0078, 0.23), (0.0208, 'f', 0.0125, 0.25),
                (0.0258, 'f', 0.0158, 0.26), (0.0298, 'f', 0.0172, 0.26), (0.0320, 't', 0.0178, 0.26),
                (0.0298, 'b', 0.0168, 0.25), (0.0258, 'b', 0.0146, 0.24), (0.0208, 'b', 0.0112, 0.23),
                (0.0156, 'b', 0.0068, 0.21), (0.0108, 'b', 0.0030, 0.19))
    ridge_rows = []
    for y_rel, where, h, w in stations:
        hx, hz, zc = skull_at_widest(y_rel)
        z = zc - hz if where == 'f' else (zc + hz if where == 'b' else zc)
        n = Vector((0.0, y_rel - 0.006, z)).normalized()
        tang = Vector((0.0, -n.z, n.y))
        base = Vector((0.0, h0 + y_rel, z))
        hair_tuft(base, n, tang, h, w * s * 0.5, 0.055 * s, material)
        hh = 0.34 * h
        ridge_rows.append(([vert(Vector((side * w * 0.95 * s * 0.5, h0 + y_rel, z)), "Head") for side in (-1.0, 1.0)],
                           [vert(Vector((side * w * 0.50 * s * 0.5, h0 + y_rel + n.y * hh, z + n.z * hh)), "Head")
                            for side in (-1.0, 1.0)], n))
    for i in range(len(ridge_rows) - 1):
        (b0, t0, n0), (b1, t1, n1) = ridge_rows[i], ridge_rows[i + 1]
        face([t0[0], t0[1], t1[1], t1[0]], material, (n0 + n1) * 0.5)
        face([b0[0], t0[0], t1[0], b1[0]], material, Vector((-1.0, 0.0, 0.0)))
        face([b0[1], b1[1], t1[1], t0[1]], material, Vector((1.0, 0.0, 0.0)))
    for end, sign in ((0, 1.0), (len(ridge_rows) - 1, -1.0)):
        base, top, normal = ridge_rows[end]
        face([base[0], base[1], top[1], top[0]], material, normal * sign)


def hair_lock(path, radii, material, sides=6, width=1.0, depth=1.0, bone="Head", cap=(False, True)):
    """One hanging lock of hair: a tapered loft through `path` (points), radius `radii` at each point."""
    loft([(Vector(p), r, width, depth) for p, r in zip(path, radii)], material, bone, sides=sides, cap=cap)


# 0 — a short crop: the hairline runs behind the ears and straight across the forehead above the brows. Combed
# ridges round the head with a ragged cut edge and a sideburn each side. This is the cut the player wears.
_SHORT_EDGE = hairline(0.0152, 0.0085, 0.0060, -0.0155)
hair_cap(_SHORT_EDGE, HAIR_SHORT, k=1.036, k_top=1.095, sides=28, rows=7,
         comb=0.0228, comb_n=6, rip=0.0006, rip_n=6)
hair_flow(_SHORT_EDGE, HAIR_SHORT, count=26, k=1.036, k_top=1.095, out=0.0010, seed=3, t_end=0.001,
          radius=0.0034, sweep=0.20, flare=0.006)
for sx in (1.0, -1.0):
    a = sx * 1.34
    loft([(skull_pt(a, 0.0110, 1.035, 0.0004), 0.0024, 1.0, 0.85), (skull_pt(a, 0.0062, 1.030, 0.0004), 0.0020, 1.0, 0.80),
          (skull_pt(a, 0.0018, 1.022, 0.0003), 0.0011, 1.0, 0.75)], HAIR_SHORT, "Head", sides=6)

# 1 — long: the hairline lower at the temples and a curtain of separate locks from the nape down past the collar,
# the middle locks longer than the ones at the sides.
_LONG_EDGE = hairline(0.0150, 0.0072, 0.0060, -0.0340)
hair_cap(_LONG_EDGE, HAIR_LONG, k=1.055, k_top=1.140, sides=28, rows=7,
         comb=0.0204, comb_n=7, rip=0.0005, rip_n=6)
hair_flow(_LONG_EDGE, HAIR_LONG, count=24, k=1.055, k_top=1.140, out=0.0018, seed=11, t_end=-0.024,
          radius=0.0033, sweep=-0.10, flare=0.018)
# the curtain down the back: a wide row from ear to ear, the middle locks longest, each of its own length and
# thickness, hanging 1-2 cm below the nape and curling out at the ends
for k in range(13):
    a = math.pi + (k - 6) * 0.24
    mid = 1.0 - abs(k - 6) / 6.0
    back = 1.0 - mid * 0.42
    ln = 0.010 + 0.014 * _jitter(k, 21)
    pts = [skull_pt(a, 0.0040, 1.045, 0.0004)]
    pts.append(skull_pt(a, -0.0070, 1.068, 0.0010))
    pts.append(skull_pt(a, -0.0210, 1.090, 0.0018) + Vector((0.0, 0.0, 0.010 * back)))
    pts.append(skull_pt(a, -0.0340 * back - 0.008, 1.086, 0.0016) + Vector((0.0, 0.0, 0.016 * back)))
    pts.append(Vector((0.0, h0 - 0.0430 * back - ln, 0.0)) +
               Vector((skull_pt(a, -0.040, 1.0, 0.0).x * 1.10, 0.0, skull_pt(a, -0.040, 1.0, 0.0).z * 1.06 +
                       0.016 * back)))
    hair_lock(pts, [0.0050, 0.0056, 0.0048, 0.0038, 0.0013], HAIR_LONG, sides=6, width=1.12, depth=0.58)
# two locks in front of the ears, framing the face
for sx in (1.0, -1.0):
    a = sx * 1.50
    pts = [skull_pt(a, 0.0075, 1.05, 0.0004), skull_pt(a, -0.0040, 1.078, 0.0010),
           skull_pt(a, -0.0150, 1.082, 0.0014), skull_pt(a, -0.0240, 1.062, 0.0012)]
    hair_lock(pts, [0.0038, 0.0044, 0.0036, 0.0012], HAIR_LONG, sides=6, width=1.10, depth=0.55)

# 2 — a flat cap with a peak: the crown stands off the skull, the hairline sits low over the forehead and comes
# down behind the ear, and a curved visor projects from the front with a rounded nose and a top button.
hair_cap(hairline(0.0172, 0.0125, 0.0062, -0.0105), HAIR_CAP, k=1.095, k_top=1.165, sides=28, rows=7,
         comb=0.0)
_hx_c, _hz_c, _zc_c = skull_at_widest(0.0172)
hood([(h0 + 0.0172, _hx_c * 1.078, _hz_c * 1.078, _zc_c),      # root under the cap's front edge
      (h0 + 0.0168, _hx_c * 1.150, _hz_c * 1.42, _zc_c),       # the peak running forward
      (h0 + 0.0160, _hx_c * 1.10, _hz_c * 1.64, _zc_c),        # its nose
      (h0 + 0.0155, _hx_c * 0.95, _hz_c * 1.60, _zc_c)], HAIR_CAP, "Head", t0=-0.92, t1=0.92, sides=12,
     crown=False)
sphere((0.0, h0 + 0.0352, 0.0016), 0.0030, HAIR_CAP, "Head", rings=3, sides=8)      # the button

# 3 — a buzz cut: the cap only a breath off the skull, with a fine clipped texture. Nine rows and a wider k than the
# other caps: at five rows and k 1.026 the crown's own curve sat outside the straight quads between two rows and
# diamond patches of scalp came through the hair (the hero wears this cut).
hair_cap(hairline(0.0142, 0.0072, 0.0060, -0.0170), HAIR_BUZZ, k=1.036, k_top=1.074, out=0.0006, sides=28,
         rows=9, comb=0.004, comb_n=13, rip=0.0, rip_n=11)

# 4 — an afro: a full cap under a mass of overlapping rounded lobes (not one ball) so the outline is lumpy.
hair_cap(hairline(0.0158, 0.0085, 0.0060, -0.0150), HAIR_AFRO, k=1.075, k_top=1.160, sides=28, rows=7)
# The afro's mass: one lumpy dome (a jittered sphere) instead of fourteen overlapping balls: the same silhouette from
# the GTA2 camera for a fraction of the triangles.
def hair_blob(centre, radius, material, scale=(1.0, 1.0, 1.0), rings=6, sides=12, jitter=0.16, seed=0,
              bone="Head"):
    cx, cy, cz = centre

    def point(phi, theta, w):
        return Vector((cx + math.sin(phi) * math.cos(theta) * radius * scale[0] * w,
                       cy + math.cos(phi) * radius * scale[1] * w,
                       cz + math.sin(phi) * math.sin(theta) * radius * scale[2] * w))

    top = vert(point(0.0, 0.0, 1.0), bone)
    bottom = vert(point(math.pi, 0.0, 1.0), bone)
    centre_vec = Vector(centre)
    ring_vs, ring_pts = [], []
    for r in range(1, rings):
        phi = math.pi * r / rings
        pts = []
        for s in range(sides):
            theta = 2.0 * math.pi * s / sides
            k = (r * 7 + s * 13 + seed * 31) % 11
            pts.append(point(phi, theta, 1.0 + (k / 10.0 - 0.5) * jitter))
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


# Turn 737: the mass was one tall narrow dome (0.72 of the radius in height, 1.0 wide) that read as a chef's hat
# from every angle. Now the afro is a low wide dome with a second, smaller lobe over the crown so the outline is
# round and uneven, and the locks of the cap show under its rim.
hair_blob((0.0, h0 + 0.0245, 0.0030), 0.0330, HAIR_AFRO, scale=(1.06, 0.70, 1.02), rings=6, sides=14,
          jitter=0.20, seed=4)
hair_blob((0.0, h0 + 0.0318, 0.0055), 0.0235, HAIR_AFRO, scale=(1.02, 0.78, 0.96), rings=5, sides=12,
          jitter=0.26, seed=9)

# 5 — a ponytail: the short cut, a tie band at the back of the crown and a tail of three locks falling to the nape.
_TAIL_EDGE = hairline(0.0152, 0.0085, 0.0060, -0.0155)
hair_cap(_TAIL_EDGE, HAIR_TAIL, k=1.040, k_top=1.125, sides=28, rows=7,
         comb=0.0204, comb_n=6, rip=0.0005, rip_n=6)
hair_flow(_TAIL_EDGE, HAIR_TAIL, count=24, k=1.040, k_top=1.125, out=0.0014, seed=17, t_end=-0.008,
          radius=0.0029, sweep=0.0, flare=0.010)
tail_root = Vector((0.0, h0 + 0.0085, 0.93 * s))
loft([(tail_root + Vector((0.0, 0.0045, 0.0)), 0.0062, 1.0, 1.0),
      (tail_root + Vector((0.0, -0.0025, 0.004)), 0.0070, 1.0, 1.0),
      (tail_root + Vector((0.0, -0.0095, 0.008)), 0.0058, 1.0, 1.0)], HAIR_TAIL, "Head", sides=10)
# Turn 885: the two side locks hug the main one (they started +-8 mm off the tail's axis and splayed to +-16.5 mm
# by its end, so from behind the tail read as three separate fat prongs with gaps between them).
hair_lock([tail_root + Vector((0.0, -0.0050, 0.004)), Vector((0.0, h0 - 0.0060, 1.045 * s)),
           Vector((0.0, h0 - 0.0210, 1.085 * s)), Vector((0.0, h0 - 0.0350, 1.055 * s)),
           Vector((0.0, h0 - 0.0430, 0.980 * s))],
          [0.0038, 0.0066, 0.0062, 0.0048, 0.0014], HAIR_TAIL, sides=8, width=1.0, depth=1.0)
for sx in (1.0, -1.0):
    hair_lock([Vector((sx * 0.0056, h0 - 0.0045, 1.008 * s)), Vector((sx * 0.0100, h0 - 0.0170, 1.048 * s)),
               Vector((sx * 0.0114, h0 - 0.0300, 1.020 * s)), Vector((sx * 0.0092, h0 - 0.0365, 0.965 * s))],
              [0.0026, 0.0036, 0.0028, 0.0009], HAIR_TAIL, sides=6)

# 6 — a mohawk: the sides stay skin (the skull shell), a crest of separate spikes runs from the forehead over the
# crown to the back.
hair_crest(HAIR_MOHAWK)

# 7 — a knitted watch cap: the cap's band is the hairline, a turned-up ribbed cuff sits at the brim, the dome is
# ribbed and a small knob tops it.
hair_cap(hairline(0.0178, 0.0090, -0.0140, -0.0235, temple_a=1.00, side_a=1.50), HAIR_BEANIE, k=1.090,
         k_top=1.185, top=0.0365, sides=28,
         rows=7, comb=0.0252, comb_n=7, comb_phase=0.0)
# the cuff: a band a touch wider than the cap, round the brim (the hairline curve at k=1.10)
cuff_rows, cuff_cols = 3, 14
band_pts = []
for r in range(cuff_rows):
    t = r / (cuff_rows - 1.0)
    row = []
    for sidx in range(cuff_cols):
        a = 2.0 * math.pi * sidx / cuff_cols
        y = hairline(0.0178, 0.0090, -0.0140, -0.0235, temple_a=1.00, side_a=1.50)(a) + 0.0045 - t * 0.0080
        hx, hz, zc = skull_at_widest(y)
        kk = 1.105 + 0.012 * math.sin(math.pi * t)
        rr = kk * (1.0 + 0.038 * math.cos(6 * a))
        row.append(Vector((math.sin(a) * (hx * rr + 0.0008), h0 + y, zc - math.cos(a) * (hz * rr + 0.0008))))
    band_pts.append(row)
band_vs = [[vert(p, "Head") for p in row] for row in band_pts]
for r in range(cuff_rows - 1):
    for sidx in range(cuff_cols):
        j = (sidx + 1) % cuff_cols
        quad = [band_vs[r][sidx], band_vs[r][j], band_vs[r + 1][j], band_vs[r + 1][sidx]]
        centre = (band_pts[r][sidx] + band_pts[r][j] + band_pts[r + 1][j] + band_pts[r + 1][sidx]) * 0.25
        zc = skull_at_widest(centre.y - h0)[2]
        face(quad, HAIR_BEANIE, centre - Vector((0.0, centre.y, zc)))
# the bottom edge of the cuff rolls under to meet the head
for sidx in range(cuff_cols):
    j = (sidx + 1) % cuff_cols
    a0, a1 = 2.0 * math.pi * sidx / cuff_cols, 2.0 * math.pi * j / cuff_cols
    inner = [skull_pt(a0, hairline(0.0178, 0.0090, -0.0140, -0.0235, temple_a=1.00, side_a=1.50)(a0) - 0.0035,
                     1.070, 0.0000),
             skull_pt(a1, hairline(0.0178, 0.0090, -0.0140, -0.0235, temple_a=1.00, side_a=1.50)(a1) - 0.0035,
                     1.070, 0.0000)]
    iv = [vert(p, "Head") for p in inner]
    quad = [band_vs[-1][sidx], band_vs[-1][j], iv[1], iv[0]]
    centre = (band_pts[-1][sidx] + band_pts[-1][j] + inner[0] + inner[1]) * 0.25
    face(quad, HAIR_BEANIE, Vector((centre.x, -0.6, centre.z - skull_at_widest(centre.y - h0)[2])))
sphere((0.0, h0 + 0.0392, 0.0016 * s), 0.0034, HAIR_BEANIE, "Head", rings=4, sides=8)  # the top knob

# 8 — a mop: a heavy cap with a row of separate hanging locks across the forehead and down the temples.
# Turn 885: the fringe and the temple lock were shortened and the hairline raised (0.0138 -> 0.0156 at the front,
# 0.0042 -> 0.0086 at the temple, -0.0080 -> -0.0040 beside the ear): the centre lock hung to 7.6 mm above the head
# joint, over the eyebrows (their arch is at 9.0 mm) and into the eye's upper lid, and the temple locks hung to the
# outer corner of the eye. The locks now end 1.3 mm above the brow at the centre, and the outer ones taper shorter.
_MOP_EDGE = hairline(0.0156, 0.0086, 0.0060, -0.0250)
hair_cap(_MOP_EDGE, HAIR_MOP, k=1.075, k_top=1.160, sides=28, rows=7,
         comb=0.0180, comb_n=7, rip=0.0006, rip_n=6)
hair_flow(_MOP_EDGE, HAIR_MOP, count=26, k=1.075, k_top=1.160, out=0.0022, seed=23, t_end=-0.046,
          radius=0.0035, sweep=0.0, flare=0.034)
for i in range(9):
    a = (i - 4) * 0.34
    edge_y = _MOP_EDGE(a)
    drop = 0.0042 - 0.0024 * abs(i - 4) / 4.0
    pts = [skull_pt(a, edge_y + 0.0042, 1.075, 0.0006), skull_pt(a, edge_y - 0.0014, 1.085, 0.0014),
           skull_pt(a, edge_y - drop * 0.65, 1.080, 0.0020), skull_pt(a, edge_y - drop, 1.060, 0.0016)]
    hair_lock(pts, [0.0042, 0.0046, 0.0034, 0.0011], HAIR_MOP, sides=6, width=1.0, depth=0.62)
for sx in (1.0, -1.0):
    a = sx * 1.30
    edge_y = _MOP_EDGE(a)
    hair_lock([skull_pt(a, edge_y + 0.0030, 1.075, 0.0006), skull_pt(a, edge_y - 0.0030, 1.085, 0.0014),
               skull_pt(a, edge_y - 0.0070, 1.070, 0.0014)], [0.0040, 0.0038, 0.0012], HAIR_MOP, sides=6,
              width=1.0, depth=0.60)

# 9 — the hero's cut (turn 764): a buzz cut with the temples receded — the hairline climbs from the forehead to a
# high corner over each temple before it drops back to the sideburn, the M a receding hairline draws. The reference
# render's head is a near-crop with a high, pushed-back hairline at the corners and the hair only a breath off the
# skull, so this is the buzz cut's own shell with the front of `hairline` narrowed (`front_a` 0.55 -> 0.40) and its
# temple raised from 0.0072 to 0.0230 (the forehead front stays at 0.0135, just above the buzz cut's 0.0142 is the
# highest the cap can sit before the skin shows above the brows).
_RECEDE_EDGE = hairline_curve([(0.00, 0.0136), (0.38, 0.0138), (0.62, 0.0158), (0.84, 0.0174), (1.02, 0.0172),
                               (1.18, 0.0146), (1.34, 0.0092), (1.52, 0.0064), (1.74, 0.0062), (1.98, 0.0012),
                               (2.28, -0.0060), (2.65, -0.0132), (math.pi, -0.0168)])
# Turn 885: the corners are rounded (hairline_curve, monotone cubic through the stations): the four-point hairline
# climbed 13 -> 21 mm and back to 2 mm in two smoothsteps — a scissor-cut V over the temple. The peak stays just as
# high (19.6 mm over the temple at 56 deg), and the line is away from the brow's tail by 82 deg instead of 75 deg.
hair_cap(_RECEDE_EDGE, HAIR_RECEDE, k=1.036, k_top=1.082, out=0.0006, sides=44, rows=10, comb=0.004, comb_n=14,
         rip=0.0, rip_n=12)
# The one strand that never recedes: a low tuft left on the forehead's centre (the widow's peak), so the middle of
# the hairline sits below the corners instead of the whole front rising in one arc.
# Turn 950: the three fat locks stood off the forehead as separate rolls. One flat, low lock lies on the skin
# along the centre of the hairline: a widow's peak a fraction of a millimetre proud of the forehead.
hair_lock([skull_pt(0.0, 0.0182, 1.036, 0.0002), skull_pt(0.0, 0.0160, 1.038, 0.0006),
           skull_pt(0.0, 0.0138, 1.036, 0.0006), skull_pt(0.0, 0.0120, 1.030, 0.0003)],
          [0.0010, 0.0014, 0.0012, 0.0004], HAIR_RECEDE, sides=8, width=3.4, depth=0.14)

# ---- the beards ------------------------------------------------------------------------------------------------
# Facial hair, one material per style — a moustache (1), a goatee (2), a full beard (3), a five o'clock shadow (4);
# 0 is clean-shaven and has no geometry — and since turn 795 one per face shape as well (ped_beard_1_f0..7 …
# ped_beard_4_f0..7, the _f suffix as the skin and lip materials carry): the eight faces differ by up to 5 mm at the
# jaw, by 4 mm at the chin and in the half width of the mouth (0.29 to 0.40 skull radii), so a shell shared by all
# of them had to be sized for the widest and floated off the narrowest like a mask, and the mouth corner of the
# square face stood outside a moustache cut for the narrow one — a wedge of skin between the moustache and the
# cheek beard. The renderer draws the one of the face an instance wears (models3d_draw.cpp, PedWears) and shades
# it from the ped's hair slot, except ped_beard_4: a stubble is a shadow, so it is mixed towards the skin.
#
# Every one of them is a thin shell on the face's own skull sections (face_hair_shell), through sculpt_offset(),
# not a `k` factor over the widest skull: the shell has a row on every section height of the face's table, because
# the skin's sections are where its faces bend — a row between two of them takes the height and angle the table
# interpolates to, but sculpt_offset() at that height is not what the flat skin face between the sections holds
# (under the chin and in the hollow of the cheek the flat face stands outside the sculpted surface), so the shell
# cut behind the skin there and showed a band of it across the chin.

MOUTH_LIP_Y = -0.0132      # the moustache's own line, just above the upper lip: its underside meets the lip
LIP_BOTTOM_Y = -0.0196     # the lowest point of the lower lip: the chin beard stops just under it
BEARD_LINE_Y = -0.0126     # the end of the moustache: the cheek beard's front edge starts there, on the mouth corner
BEARD_TOP_Y = 0.0030       # the top of the cheek patch, under the hair at the temple
BEARD_TOP_A = 1.30         # ... at this angle round the skull (the sideburn)
BEARD_SIDE_A = 1.52        # the back edge of the cheek patch, in front of the ear
CHEEK_BOTTOM_Y = -0.0280   # the cheek patch's lowest row (the chin band carries the beard below it)


def rows_with_rings(rows, table):
    """`rows` — (height above the head joint, start angle, end angle) — with the face's own skull sections added
    as rows between its first and its last: the angles are interpolated at the section's height, so the shell's
    bands follow the skin's own sections instead of chording across them."""
    lo, hi = rows[0][0], rows[-1][0]
    ys = sorted({y for y, _a0, _a1 in rows} | {r[0] for r in table if lo < r[0] < hi})
    out = []
    for y in ys:
        if y <= lo:
            out.append((y, rows[0][1], rows[0][2]))
        elif y >= hi:
            out.append((y, rows[-1][1], rows[-1][2]))
        else:
            for r0, r1 in zip(rows, rows[1:]):
                if r0[0] <= y <= r1[0]:
                    t = (y - r0[0]) / (r1[0] - r0[0])
                    out.append((y, r0[1] + (r1[1] - r0[1]) * t, r0[2] + (r1[2] - r0[2]) * t))
                    break
    return out


def face_hair_shell(table, material, rows, sides=12, out=0.0005):
    """One face shape's facial hair: rows of (height above the head joint, start angle, end angle) on the face's own
    skull sections, through sculpt_offset() and `out` metres proud of it. A strip of the face, open at both edges."""
    ring_vs, ring_pts = [], []
    for y_rel, a0, a1 in rows:
        y = h0 + y_rel
        hx, hz, zc = skull_at(y_rel, table)
        pts = []
        for k in range(sides + 1):
            a = a0 + (a1 - a0) * k / sides
            x = math.sin(a) * hx
            z = zc - math.cos(a) * hz
            dx, dz = sculpt_offset(x, y_rel, a)
            pts.append(Vector((x + dx + math.sin(a) * out, y, z + dz - math.cos(a) * out)))
        ring_pts.append(pts)
        ring_vs.append([vert(pt, "Head") for pt in pts])
    for i in range(len(rows) - 1):
        mid_z = skull_at(0.5 * (rows[i][0] + rows[i + 1][0]), table)[2]
        for k in range(sides):
            quad = [ring_vs[i][k], ring_vs[i][k + 1], ring_vs[i + 1][k + 1], ring_vs[i + 1][k]]
            pts = [ring_pts[i][k], ring_pts[i][k + 1], ring_pts[i + 1][k + 1], ring_pts[i + 1][k]]
            centre = (pts[0] + pts[1] + pts[2] + pts[3]) * 0.25
            face(quad, material, centre - Vector((0.0, centre.y, mid_z)))


def beard_angle(table, y_rel, x_target, out):
    """The angle at height y_rel where the face's hair shell (`out` metres proud of the sculpted skin) passes
    x = x_target. The beard line is laid out in x, not in angle: the skull narrows from the mouth down to the chin,
    so one angle for all the rows put the edge in a different place on every face shape, and the mouth corner —
    a fixed fraction of the skull's width — stopped lining up with it."""
    lo, hi = 0.0, BEARD_SIDE_A
    for _ in range(48):
        a = 0.5 * (lo + hi)
        hx, _hz, _zc = skull_at(y_rel, table)
        x = math.sin(a) * hx
        dx, _dz = sculpt_offset(x, y_rel, a)
        if x + dx + math.sin(a) * out < x_target:
            lo = a
        else:
            hi = a
    return 0.5 * (lo + hi)


def cheek_rows(table, mouth_x, out):
    """The cheek patch's rows for one side: the beard line stands on the mouth corner (`mouth_x`, the face's own
    mouth half width) below BEARD_LINE_Y and climbs to the sideburn at the temple, and every row takes the angle
    the face's hair shell passes that x at — with a row on each of the face's section heights. Turn 800: the line
    bows — `smile` in x, so it leaves the mouth corner almost straight up, sweeps across the cheek and turns up
    into the sideburn. A straight interpolation put a ruler-straight diagonal on the cheek, which read as a mask
    cut out of a card rather than a beard line."""
    top_hx = skull_at(BEARD_TOP_Y, table)[0]
    x_top = math.sin(BEARD_TOP_A) * (top_hx + out)
    ys = sorted({CHEEK_BOTTOM_Y, BEARD_LINE_Y, BEARD_TOP_Y} |
                {r[0] for r in table if CHEEK_BOTTOM_Y < r[0] < BEARD_TOP_Y})
    rows = []
    for y in ys:
        t = min(1.0, max(0.0, (y - BEARD_LINE_Y) / (BEARD_TOP_Y - BEARD_LINE_Y)))
        t = t * t * (3.0 - 2.0 * t)
        x = mouth_x + (x_top - mouth_x) * t
        rows.append((y, beard_angle(table, y, x, out), BEARD_SIDE_A))
    return rows


def moustache(material, table, mouth_w):
    """A moustache lying on the sculpted muzzle above the upper lip: five columns across this face's mouth, the ends
    drooping a little, carried by its own skin surface. Across the mouth corner it meets the cheek beard, so no
    strip of skin is left between them."""
    profiles = []
    for x, r in zip((-1.0, -0.53, 0.0, 0.53, 1.0), (0.026, 0.040, 0.046, 0.040, 0.026)):
        xw = x * mouth_w * s
        z = skull_front(xw, MOUTH_LIP_Y, table) - 0.006 * s
        profiles.append((Vector((xw, h0 + MOUTH_LIP_Y - 0.0014 * abs(x), z)), r * s))
    loft(profiles, material, "Head", sides=8, depth=0.55, cap=False)


def chin_band(table, material, bottom, sides, out, top=LIP_BOTTOM_Y - 0.0006, half=1.45):
    """A band round the chin and the jaw from `bottom` (a little under the lowest section, so the beard wraps the
    underside of the chin) up to `top`, `half` radians either side of the front."""
    face_hair_shell(table, material, rows_with_rings([(bottom - 0.0017, -half, half), (top, -half, half)], table),
                    sides=sides, out=out)


for _fi, _shape in enumerate(FACE_SHAPES):
    _stable = _shape[0] + CRANIUM
    _mouth_w = _shape[4]
    _mouth_x = _mouth_w * s
    _bottom = _shape[0][0][0]

    # 1 — a moustache on this face's own muzzle
    moustache(MATERIALS.index("ped_beard_1_f%d" % _fi), _stable, _mouth_w)

    # 2 — a goatee: the moustache and a patch on the chin, from under the lower lip round the chin
    _goat = MATERIALS.index("ped_beard_2_f%d" % _fi)
    moustache(_goat, _stable, _mouth_w)
    chin_band(_stable, _goat, _bottom, sides=10, out=0.0012, half=0.60)

    # 3 — a full beard: the moustache, the chin and the jaw, the cheeks and the sideburns. The chin band stops under
    # the lower lip so the mouth stays a mouth; the cheek patches carry it up the sides of the face.
    _full = MATERIALS.index("ped_beard_3_f%d" % _fi)
    moustache(_full, _stable, _mouth_w)
    chin_band(_stable, _full, _bottom, sides=12, out=0.0012)
    for _side in (1.0, -1.0):
        face_hair_shell(_stable, _full,
                        [(y, _side * a0, _side * a1) for y, a0, a1 in cheek_rows(_stable, _mouth_x, 0.0015)],
                        sides=8, out=0.0015)

    # 4 — stubble (ped_beard_4): a five o'clock shadow of clipped beard on the jaw, the chin, the upper lip and the
    # lower cheeks. A breath off the skin (0.5 mm) rather than a shell of hair, and the same per-face build: the
    # three authored faces differ by up to 5 mm at the jaw, and one shell sized for the widest floated off the
    # narrow face like a mask and cut behind the chin ring of the others.
    _stub = MATERIALS.index("ped_beard_4_f%d" % _fi)
    loft([(Vector((x * _mouth_w * s, h0 + MOUTH_LIP_Y - 0.0014 * abs(x),
                   skull_front(x * _mouth_w * s, MOUTH_LIP_Y, _stable) - 0.0022 * s)), r * s)
          for x, r in zip((-1.0, -0.53, 0.0, 0.53, 1.0), (0.015, 0.021, 0.025, 0.021, 0.015))],
         _stub, "Head", sides=8, depth=0.55, cap=False)
    # the jaw, chin and the sides of the mouth down from the lip to under the chin
    _jaw = [(-0.0312, -1.02, 1.02), (-0.0272, -1.20, 1.20), (-0.0232, -1.26, 1.26),
            (-0.0192, -1.24, 1.24), (-0.0158, -1.10, 1.10)]
    face_hair_shell(_stable, _stub,
                    rows_with_rings([(_bottom - 0.0017, -0.72, 0.72)] +
                                    [r for r in _jaw if r[0] > _bottom + 0.0005], _stable),
                    sides=12)
    # the cheek patches and a short sideburn either side, in front of the ear, on the same beard line as the beard
    for _side in (1.0, -1.0):
        face_hair_shell(_stable, _stub,
                        [(y, _side * a0, _side * a1) for y, a0, a1 in cheek_rows(_stable, _mouth_x, 0.0008)],
                        sides=8, out=0.0008)

# ---- the helmet (the police and army looks) ----------------------------------------------------------------------
# A steel-pot helmet: a dome from above the brows round the temples and the nape to the crown, standing further off
# the head than any hair, with a turned rim flaring at its edge and a short peak over the brow. Its own material
# (ped_helmet) is the look's layer — the renderer draws it only for the looks that wear one and then leaves the hair
# styles out (models3d_draw.cpp, kPedHelmet) — and its colour is the helmet slot (8: the shirt in dark leather on
# a sampled look, the uniform's navy on the blue police).
HELMET_EDGE = hairline(0.0128, 0.0052, -0.0030, -0.0110, front_a=0.50, temple_a=0.95, side_a=1.45)
HELMET_TOP = 0.0392
# (t along the dome, section scale, metres off the skull): t < 0 is the rim lip below the edge. A pot helmet is
# widest at the rim and rolls in over the crown.
# Turn 889: the flare was a sun hat's. The rim row stood 11 mm proud of the skull at the sides (1.230) and the
# peak added 14 mm in front, with its 4.2 mm y-drop pulling the front rim down to 7.0 mm above the head joint —
# below the brow (8.8) — so the brows vanished and the profile read as a duckbill. The flare is now 1.18-1.20
# (8.5 mm proud at the sides), the peak is 3.6 mm with no drop, and the front rim sits at 11.15 mm (2.4 mm
# above the brow strip's top).
HELMET_ROWS = ((-0.22, 1.180, 0.0032), (-0.06, 1.200, 0.0040), (0.08, 1.185, 0.0028),
               (0.28, 1.180, 0.0022), (0.52, 1.200, 0.0022), (0.76, 1.250, 0.0020), (1.00, 1.320, 0.0018))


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
    hx, hz, zc = skull_at_widest(y)
    peak = 0.0036 * max(0.0, math.cos(a)) ** 5 * max(0.0, 1.0 - t * 2.5)
    return Vector((math.sin(a) * (hx * kk + out + lift), h0 + y,
                   zc - math.cos(a) * (hz * kk + out + lift) - peak))


def helmet(material, sides=24):
    edge = HELMET_EDGE
    top = HELMET_TOP
    rows = HELMET_ROWS
    ring_vs, ring_pts = [], []
    for t, kk, out in rows:
        pts = []
        for sidx in range(sides):
            a = 2.0 * math.pi * sidx / sides
            y = edge(a) + (top - edge(a)) * max(t, 0.0) + (t * 0.0075 if t < 0.0 else 0.0)
            hx, hz, zc = skull_at_widest(y)
            peak = 0.0036 * max(0.0, math.cos(a)) ** 5 * max(0.0, 1.0 - t * 2.5)
            pts.append(Vector((math.sin(a) * (hx * kk + out), h0 + y,
                               zc - math.cos(a) * (hz * kk + out) - peak)))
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
    centre = vert(Vector((0.0, h0 + top + 0.0006, cz)), "Head")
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


# The goggles band and the shield badge of the police helmet (ConceptArt-GTA2-Sketch-Cop1/2/3, the SWAT3 close-up,
# the Police Chase and ElectroGun renders): a wide amber visor across the front of the dome just over the rim, and
# the small badge on the forehead above it. The band wraps 74 degrees either side of the front, the badge spans 9 mm.
helmet_lens(HELMET_VISOR, -1.30, 1.30, 0.0150, 0.0215, 0.0010, 0.0009, 25)
helmet_lens(HELMET_BADGE, -0.15, 0.15, 0.0250, 0.0310, 0.0005, 0.0008, 7)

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
body([belt_ring(pelvis[1] + 0.006), belt_ring(pelvis[1] + 0.008), belt_ring(pelvis[1] + 0.020),
      belt_ring(pelvis[1] + 0.022), belt_ring(pelvis[1] + 0.0236)], BELT, torso_weights, cap=False)
_belt_z = pants_section(pelvis[1] + 0.017)[1] + 0.0022
box((0.0, pelvis[1] + 0.017, -(_belt_z * girth + 0.0010)), (0.0150, 0.0120, 0.0036), BUCKLE,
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
hood([
    (torso[1] + 0.0715, 0.0268 * girth),
    (torso[1] + 0.0790, 0.0254 * girth),
    (torso[1] + 0.0855, 0.0224 * girth),
], COLLAR, "Chest", t0=0.66, t1=5.62, sides=14, crown=False)
# The two collar points lying on the chest either side of the opening.
collar_y = 0.3000 * height_scale
for sx in (1.0, -1.0):
    box((sx * 0.0140 * girth, collar_y, -((torso_section(collar_y)[1] + 0.0016) * girth)),
        (0.0190, 0.0165, 0.0040), COLLAR, torso_weights(collar_y), tilt=sx * 0.35)
# The crew neck of a T-shirt (a short-sleeve look or the jacket over it): a low round band round the base of the
# neck, where the popped shirt collar would stand — the tee has no collar to pop.
loft([
    (Vector((0.0, torso[1] + 0.0695, 0.0)), 0.0268 * girth, 1.0, 1.06),
    (Vector((0.0, torso[1] + 0.0735, 0.0)), 0.0258 * girth, 1.0, 1.06),
    (Vector((0.0, torso[1] + 0.0775, 0.0)), 0.0244 * girth, 1.0, 1.06),
], COLLAR_CREW, "Chest", sides=14, cap=False)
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

# The mannequin layer (further down) takes its arms from the long sleeve's own arm loft — the fuller deltoid and
# forearm (the bare arm is the 0.84 copy the sleeves are cut to leave room for), and leaves the ankle hems out.
SLEEVE_ARM_FACES = set()
for side, sign in ((".L", 1.0), (".R", -1.0)):
    sh = p("UpperArm" + side)
    shb = p("Shoulder" + side)
    el = p("ForeArm" + side)
    wr = p("Hand" + side)
    arm_w = arm_weights(side)

    # The shoulder: a deltoid loft that starts inside the shirt's shoulder shelf and swells over the arm's joint
    # into the arm's own ring 18 mm below it. The old shoulder was a ball centred on the joint — a rotation about
    # the joint leaves a ball where it is (which is why a sprawled lying body never tore it off), but it also stood
    # 10 mm above the shirt's shoulder line with 7 mm of air between it and the torso, a ball joint over a gap.
    # The loft's upper rings take the chest's and the clavicle's weights (the Shoulder bone) and blend into the arm,
    # so the shoulder rolls over the joint instead of turning a rigid lump inside the chest when the arm comes up.
    def deltoid(scale):
        # Turn 743: the shoulder cap has to turn the quarter from the shirt's shoulder shelf down the arm without
        # folding. The old stations swept outboard to the arm (dx 21.5 -> 2.0 mm) and then dropped 18 mm over one
        # 3.9 mm segment: a ~30 degree corner carried by a 14.5 mm ring. A tube cannot turn tighter than its own
        # ring radius — the inside of the bend passes through itself, and the sleeve's quads came out *inside* the
        # arm's own skin (the skin is the 0.84 copy of the same tube), so the bare arm showed at the top of the
        # shoulder in every sleeved look. The ring centres now ride a quarter circle of radius 0.018 about a centre
        # 0.018 inboard of and below the joint (the widest ring, the jacket sleeve at 14.7 mm, is smaller than the
        # 18 mm turn, so nothing can fold), and the 0.0180 ring at the end of it takes the tube straight down the
        # arm. The radii grow linearly along the turn so the top of the tube stays under the shirt's shelf at
        # 0.3076 all the way to the neck side. Turn 976: the turn starts at 0.42 of the arm's radius, not 0.12 —
        # the first ring was a 1.8 mm point, so the cap came out as a cone hung under the shelf with a 5 mm notch
        # between it and the shoulder and the arm read as a ball joint (a hinge) rather than a shoulder.
        arc = (0.42, 0.49, 0.57, 0.64, 0.71, 0.79, 0.86, 0.93, 1.0)     # ring radius / the arm's own
        chest = (0.70, 0.60, 0.48, 0.34, 0.20, 0.10, 0.05, 0.0, 0.0)
        clav = (0.30, 0.36, 0.40, 0.42, 0.40, 0.36, 0.25, 0.15, 0.0)
        # The shirt's shoulder shelf is torso[1] + 0.072: the rig scales with height_scale and that 0.072 does not,
        # so on the tallest build (1.03) the joint lands at 0.3148 with the shelf at 0.3147 and the top of the tube
        # came out 1.6 mm above the shirt — a sliver of bare shoulder over the collar in every plain-shirt look.
        # Drop the whole cap so its top stays under the shelf on every build (the jacket body rides 4.2 mm higher,
        # so it clears by more).
        drop = max(0.0, sh[1] - (SHIRT_PROFILE[-1][0] - 0.0006) + 0.0145 * arc[0] * 1.07 * girth)
        out = []
        n = len(arc)
        for i in range(n - 1):
            th = math.radians(90.0 * (1.0 - i / (n - 1.0)))     # 90 degrees at the shelf, 0 at the arm's top
            cx = sh[0] - sign * 0.018 * (1.0 - math.cos(th))
            cy_ = sh[1] - drop - 0.018 * (1.0 - math.sin(th))
            bone = {}
            if chest[i] > 0.0:
                bone["Chest"] = chest[i]
            if clav[i] > 0.0:
                bone["Shoulder" + side] = clav[i]
            bone["UpperArm" + side] = max(0.0, 1.0 - chest[i] - clav[i])
            # the shoulder's own depth: a deltoid wrapping the side of the chest, not a tube end (turn 976)
            full = (1.0 - i / (n - 1.0)) ** 1.5
            out.append((Vector((cx, cy_, 0.0)), 0.0145 * arc[i] * scale * girth, 1.0 + 0.8 * full, 0.92, bone))
        out.append((Vector((sh[0], sh[1] - drop - 0.0180, 0.0)), 0.0145 * scale * girth, 1.0, 0.92,
                    "UpperArm" + side))
        # Turn 976: the blend runs on below the cap — two more rings of the same tube whose weights fade from the
        # chest to the upper arm over 22 mm. The cap's own last ring was already 100% upper arm, so the whole
        # shoulder turned on that one ring (the arm swung off the flank like a hinge); with the blend carried
        # down the top of the arm the shoulder bends over 40 mm and the armpit stretches instead of splitting.
        for _dy, _chest, _r in ((0.0240, 0.20, 0.975), (0.0360, 0.10, 0.950)):
            out.append((Vector((sh[0], sh[1] - drop - _dy, 0.0)), 0.0145 * _r * scale * girth, 1.0, 0.92,
                        {"Chest": _chest, "UpperArm" + side: 1.0 - _chest}))
        return out

    # The arm itself: skin from the shoulder to the wrist, a shade thinner than the sleeves that may cover it. The
    # model carries every sleeve variant at once and the renderer draws the one the body's outfit names, so an arm
    # with a short sleeve or none at all is a whole arm underneath and not a hole where the sleeve was cut off.
    # One loft from shoulder to wrist: the arm_weights blend around the elbow anyway, and two lofts left an
    # unwelded ring there whose normals broke in a visible crease.
    loft(deltoid(0.84) + [
        (Vector((el[0], el[1] + 0.014, 0.0)), 0.0119 * girth),
        (Vector((el[0], el[1], 0.0)), 0.0106 * girth),
        (Vector((el[0] + (wr[0] - el[0]) * 0.5, el[1] + (wr[1] - el[1]) * 0.5, 0.0)), 0.0097 * girth),
        (Vector((wr[0], wr[1], 0.0)), 0.0079 * girth),
    ], SKIN_ARM, arm_w, sides=10, depth=0.92, cap=(True, False))

    # The long sleeve: the shoulder cap over the joint where the arm leaves the chest, the arm to the wrist and the
    # cuff turned back there.
    SLEEVE_ARM_FACES.update(loft(deltoid(1.0) + [
        (Vector((el[0], el[1] + 0.014, 0.0)), 0.0132 * girth),
        (Vector((el[0], el[1], 0.0)), 0.0118 * girth),
        (Vector((el[0] + (wr[0] - el[0]) * 0.5, el[1] + (wr[1] - el[1]) * 0.5, 0.0)), 0.0108 * girth),
        (Vector((wr[0], wr[1], 0.0)), 0.0088 * girth),
    ], SLEEVE_LONG, arm_w, sides=10, depth=0.92, cap=(True, False)))
    loft([
        (Vector((wr[0], wr[1] + 0.0090, 0.0)), 0.0126 * girth),
        (Vector((wr[0], wr[1] + 0.0015, 0.0)), 0.0121 * girth),
    ], SLEEVE_LONG, arm_w, sides=10, depth=0.92)

    # The short sleeve: the shoulder cap and half the upper arm, with a hem turned back at its end; the forearm is
    # the arm itself. (The hero render: a T-shirt sleeve ends just above the elbow.) The turned hem is a fold that
    # starts a couple of millimetres *above* the sleeve's end and a shade wider, so it wraps the sleeve's end: the
    # old hem began 2 mm below the end of the sleeve and only 0.4 mm wider, and the ring of slot left all round the
    # arm showed the skin through — a green band between the sleeve and its cuff.
    cuff_y = sh[1] - (sh[1] - el[1]) * 0.56
    loft(deltoid(1.0) + [
        (Vector((sh[0], cuff_y + 0.008, 0.0)), 0.0142 * girth),
    ], SLEEVE_SHORT, arm_w, sides=10, depth=0.92, cap=(True, False))
    loft([
        (Vector((sh[0], cuff_y + 0.010, 0.0)), 0.0150 * girth),
        (Vector((sh[0], cuff_y + 0.003, 0.0)), 0.0158 * girth),
        (Vector((sh[0], cuff_y - 0.003, 0.0)), 0.0150 * girth),
        (Vector((sh[0], cuff_y - 0.007, 0.0)), 0.0134 * girth),
    ], SLEEVE_SHORT, arm_w, sides=10, depth=0.92)

    # The leather jacket sleeve: the shoulder cap a shade fuller than the shirt's (it has to cover the jacket's
    # shoulder, JACKET_SLACK over the shirt), the arm to the wrist and a plain cuff turned back there.
    loft(deltoid(1.07) + [
        (Vector((el[0], el[1] + 0.014, 0.0)), 0.0144 * girth),
        (Vector((el[0], el[1], 0.0)), 0.0130 * girth),
        (Vector((el[0] + (wr[0] - el[0]) * 0.5, el[1] + (wr[1] - el[1]) * 0.5, 0.0)), 0.0118 * girth),
        (Vector((wr[0], wr[1], 0.0)), 0.0096 * girth),
    ], SLEEVE_JACKET, arm_w, sides=10, depth=0.92, cap=(True, False))
    loft([
        (Vector((wr[0], wr[1] + 0.0095, 0.0)), 0.0136 * girth),
        (Vector((wr[0], wr[1] + 0.0015, 0.0)), 0.0131 * girth),
    ], SLEEVE_JACKET, arm_w, sides=10, depth=0.92)

    # The rolled sleeve (the hero's look): the jacket sleeve ends just below the elbow in a thick turned-up roll, so
    # the forearms are the bare skin arm under it.
    roll_y = el[1] - (el[1] - wr[1]) * 0.24
    roll_x = el[0] + (wr[0] - el[0]) * 0.24
    loft(deltoid(1.07) + [
        (Vector((el[0], el[1] + 0.014, 0.0)), 0.0144 * girth),
        (Vector((el[0], el[1], 0.0)), 0.0136 * girth),
        (Vector((roll_x, roll_y, 0.0)), 0.0132 * girth),
    ], SLEEVE_ROLLED, arm_w, sides=10, depth=0.92, cap=(True, False))
    loft([
        (Vector((roll_x, roll_y + 0.0105, 0.0)), 0.0130 * girth),
        (Vector((roll_x, roll_y + 0.0075, 0.0)), 0.0152 * girth),
        (Vector((roll_x, roll_y + 0.0010, 0.0)), 0.0160 * girth),
        (Vector((roll_x, roll_y - 0.0055, 0.0)), 0.0152 * girth),
        (Vector((roll_x, roll_y - 0.0085, 0.0)), 0.0130 * girth),
    ], SLEEVE_ROLLED, arm_w, sides=10, depth=0.92)

    # Turn 977: the sleeves of the second outfit — the hoodie, the knit sweater, the bomber, the long coat and the
    # open overshirt. The same deltoid cap and one tube to the wrist as the long sleeve, in the garment's own
    # colour, gathering into a cuff band at the wrist: a ribbed cuff on the hoodie, the sweater and the bomber
    # (the sleeve swells and is taken in before the band), a plain turned cuff on the coat and the overshirt.
    _midx, _midy = el[0] + (wr[0] - el[0]) * 0.5, el[1] + (wr[1] - el[1]) * 0.5

    def garment_sleeve(material, scale, elbow, elbow0, mid, gathered, cuff):
        loft(deltoid(scale) + [
            (Vector((el[0], el[1] + 0.014, 0.0)), elbow * girth),
            (Vector((el[0], el[1], 0.0)), elbow0 * girth),
            (Vector((_midx, _midy, 0.0)), mid * girth),
            (Vector((wr[0], wr[1] + 0.036, 0.0)), gathered * girth),
            (Vector((wr[0], wr[1] + 0.024, 0.0)), gathered * 0.90 * girth),
        ], material, arm_w, sides=10, depth=0.92, cap=(True, False))
        loft([(Vector((wr[0], wr[1] + dy, 0.0)), rr * girth) for dy, rr in cuff],
             material, arm_w, sides=10, depth=0.92)

    garment_sleeve(SLEEVE_HOODIE, 1.10, 0.0158, 0.0144, 0.0134, 0.0114, (
        (0.0265, 0.0106), (0.0210, 0.0118), (0.0090, 0.0114), (0.0010, 0.0098)))
    garment_sleeve(SLEEVE_SWEATER, 1.06, 0.0148, 0.0136, 0.0126, 0.0106, (
        (0.0245, 0.0099), (0.0195, 0.0111), (0.0085, 0.0107), (0.0010, 0.0092)))
    garment_sleeve(SLEEVE_BOMBER, 1.13, 0.0168, 0.0154, 0.0146, 0.0126, (
        (0.0285, 0.0118), (0.0225, 0.0134), (0.0105, 0.0128), (0.0010, 0.0108)))
    garment_sleeve(SLEEVE_COAT, 1.07, 0.0152, 0.0139, 0.0129, 0.0119, (
        (0.0150, 0.0130), (0.0020, 0.0124)))
    garment_sleeve(SLEEVE_OVERSHIRT, 1.06, 0.0147, 0.0135, 0.0124, 0.0107, (
        (0.0230, 0.0110), (0.0170, 0.0126), (0.0065, 0.0121), (0.0010, 0.0108)))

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
    ], VEST_PAD, arm_w, sides=10, depth=0.92)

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
    # A flattened palm, four fingers wrapped round the weapon's grip channel and a thumb over its front corner.
    # In the rest frame the palm faces the thigh (+x for the right hand, -x for the left) and the fingers stack
    # front-to-back, the index at -z. Every weapon's grip sits in this same channel of the fist — |x| 0.0584..0.0656,
    # y 0.154..0.170, z -0.002..0.014 (tools/models/blender/build_weapon.py) — so the palm presses the grip's
    # outboard face with its skin at |x| 0.0646, the fingers come from the knuckles over the grip's underside and up
    # its inboard face, and the thumb closes over the front-top corner. The hand this replaces was a tapered cone
    # 18.6 mm thick in x and only 14.8 mm across z — thicker side to side than front to back — with a box for a thumb.
    def hp(ax, y, z):
        """A hand point from |x|: the hand is the same shape on both sides."""
        return Vector((sign * ax, y, z))

    # the palm: from the forearm's end ring (which it wraps) down to the knuckle row, tapering out of the wrist and
    # thicker at the knuckles. `loft` scales a ring by its radius in the ring's own plane and by `depth` along z, so
    # every hand ring reads (point, half thickness in x, 1.0, breadth across z / that thickness).
    PALM = [(0.0624, 0.0016, 0.0004, 0.0080 * girth, 0.0074 * girth),
            (0.0632, -0.0008, 0.0008, 0.0070, 0.0076),
            (0.0650, -0.0036, 0.0018, 0.0056, 0.0082),
            (0.0668, -0.0072, 0.0026, 0.0044, 0.0086),
            (0.0678, -0.0112, 0.0034, 0.0038, 0.0088),
            (0.0680, -0.0152, 0.0040, 0.0035, 0.0088),
            (0.0680, -0.0184, 0.0044, 0.0034, 0.0086),
            (0.0678, -0.0204, 0.0046, 0.0032, 0.0082),
            # Turn 784: a rounded knuckle end. The palm used to stop at dy 20.4 mm on a flat fan the whole breadth of
            # the hand, so from the back it read as a board with a cut edge and the fingers left it through a slot.
            # Two shrinking rings past the knuckle line (22.5 mm) round that edge off and fill the gaps between the
            # finger roots with a web, while staying inside the finger row (the palm is narrower than they are).
            (0.0674, -0.0218, 0.0046, 0.0024, 0.0074),
            (0.0668, -0.0228, 0.0046, 0.0015, 0.0060)]
    loft([(hp(ax, wr[1] + dy, z), hx, 1.0, hz / hx) for ax, dy, z, hx, hz in PALM], SKIN, arm_w, sides=16,
         cap=(False, True))
    # The knuckle row: one ridge across the four finger roots (weighted to the hand, so it rides with the palm and
    # hides the seam where the fingers leave it), swelling over each knuckle instead of four loose beads, and the
    # thenar pad at the thumb's root.
    # Turn 784: the ridge was written 0.0046 + (k - 2) * 0.0021 over nine stations, i.e. centred 4.2 mm behind the
    # finger row and reaching z 0.0172 — 6 mm past the little finger's own 0.0109, a flat tab sticking out behind
    # the hand. Centred on the row now (k - 4): z -0.0038 .. 0.0130, a 2 mm margin round the four fingers.
    # Turn 784: that ridge was a tube at |x| 0.0672, i.e. inside the palm's own slab (its back face is 0.0714 there)
    # and never seen at all; lifted out to 0.0700 it became a ragged frill across the back of the hand. Four round
    # knuckles instead, one over each finger root (z -0.0017 / 0.0025 / 0.0067 / 0.0109, 4.2 mm apart), 0.3..0.7 mm
    # proud of the back of the hand and overlapping in z into one row, all on the hand bone.
    # Turn 948: the four knuckle spheres are gone — they were weighted to the Hand bone, so with the fingers open
    # (the bare hand in the walk) they stood out as four loose beads on the back of the palm. The knuckles are the
    # palm's own rounded end and the fingers' swelling at the knuckle ring, which turns with the finger.
    # The thenar pad under the thumb's root: the palm's inner face is |x| 0.0597 there, so the pad swells 3.6 mm
    # inboard of it and runs 10 mm down from the wrist, merging into the thumb's root (Turn 784: it sat on the old
    # outboard thumb root at |x| 0.0646 and read as a ball on the palm's side).
    sphere((sign * 0.0590, wr[1] - 0.0035, -0.0025), 0.0040, SKIN, "Hand" + side, rings=4, sides=8,
           scale=(0.66, 1.25, 0.80))
    # the four fingers: roots inside the palm, a swelling at the knuckle, the PIP and the DIP joint (the bones' own
    # joints — <Name>1 at station 2, <Name>2 at station 8), round the grip's underside and up its inboard face, the
    # tips curling back onto the grip's top corner. (|x|, depth below the wrist, half radius)
    # Turn 948: the tip keeps its width almost to the end and only then rounds off (the old taper ran down to a
    # 0.62 mm ring, so an opened hand showed four pointed claws).
    FINGER = [(0.0678, 0.0177, 0.00190), (0.0677, 0.0199, 0.00194), (0.0674, 0.0225, 0.00208),
              (0.0664, 0.0246, 0.00188), (0.0650, 0.0261, 0.00182), (0.0634, 0.0268, 0.00180),
              (0.0616, 0.0268, 0.00181), (0.0596, 0.0263, 0.00185), (0.0578, 0.0251, 0.00202),
              (0.0569, 0.0231, 0.00182), (0.0565, 0.0207, 0.00170), (0.0562, 0.0183, 0.00164),
              (0.0562, 0.0161, 0.00166), (0.0569, 0.0144, 0.00158), (0.0578, 0.0131, 0.00136),
              (0.0584, 0.0123, 0.00095)]
    # the skin weights per ring, graded over four rings each side of the knuckle (station 2) and the PIP joint
    # (station 8) — the joints tools/models/peds.py `_finger_bones` puts the bones on. A single 50/50 ring at the
    # joint pinches the finger into a diamond (the two rotations average to a ring cos(angle/2) wide); spreading the
    # blend over neighbours keeps the finger round while it bends. Each entry is (hand, <Name>1, <Name>2).
    FINGER_WEIGHTS = ((1.0, 0.0, 0.0), (0.85, 0.15, 0.0), (0.55, 0.45, 0.0), (0.15, 0.85, 0.0),
                      (0.0, 1.0, 0.0), (0.0, 1.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.80, 0.20),
                      (0.0, 0.50, 0.50), (0.0, 0.20, 0.80), (0.0, 0.0, 1.0), (0.0, 0.0, 1.0),
                      (0.0, 0.0, 1.0), (0.0, 0.0, 1.0), (0.0, 0.0, 1.0), (0.0, 0.0, 1.0))
    # Turn 784: the four fingers were one profile copied four times, so the little finger was as long and as thick as
    # the middle one and a hanging hand read as four equal noodles. The proximal part (stations 0..8, knuckle to the
    # PIP joint) has to keep its path — the two joints sit on the bones — so the length difference is taken out of
    # the distal part (stations 9..15), which is re-spaced along its own curl from the PIP: the little finger ends
    # at 0.80 of the wrap, the ring at 0.93, the index at 0.96, and every radius carries its own thickness.
    def finger_profile(length_scale, thick_scale):
        # Turn 953: back to the grip curl the bones are made for (the fingers wrap the grip the same way as before),
        # only shorter: the distal part (stations 9..15) is re-spaced along its own curl from the PIP, so every
        # finger is length_scale of its old length and the little finger stays the shortest.
        tail = FINGER[8:]
        cum = [0.0]
        for (a0, d0, _), (a1, d1, _) in zip(tail, tail[1:]):
            cum.append(cum[-1] + math.hypot(a1 - a0, d1 - d0))
        # Turn 954: the phalanges are shortened as well — the knuckle (station 2) stays on its bone, everything past
        # it is pulled in by PHALANX, and the distal part is re-spaced along its own curl by length_scale, so the PIP
        # ring stays on the shortened PIP bone.
        kx, ky = FINGER[2][0], FINGER[2][1]
        out = [(ax, dy, r * thick_scale) for ax, dy, r in FINGER[:2]]
        out.append((kx, ky, FINGER[2][2] * thick_scale))
        for ax, dy, r in FINGER[3:9]:
            out.append((kx + (ax - kx) * PHALANX, ky + (dy - ky) * PHALANX, r * thick_scale))
        px, py = out[-1][0], out[-1][1]
        for k in range(1, len(tail)):
            sp = cum[k] * length_scale
            j = 0
            while j + 2 < len(cum) and cum[j + 1] < sp:
                j += 1
            span = cum[j + 1] - cum[j]
            t = 0.0 if span <= 1e-9 else (sp - cum[j]) / span
            a0, d0, _ = tail[j]
            a1, d1, _ = tail[j + 1]
            ax = a0 + (a1 - a0) * t
            dy = d0 + (d1 - d0) * t
            out.append((px + (ax - FINGER[8][0]) * PHALANX, py + (dy - FINGER[8][1]) * PHALANX,
                        tail[k][2] * thick_scale))
        return out

    PHALANX = 0.78
    FINGERS = (("Index", 0.78, 0.98, 0.00185), ("Middle", 0.82, 1.00, 0.00190),
               ("Ring", 0.76, 0.95, 0.00182), ("Little", 0.64, 0.88, 0.00156))
    for k, (fname, len_s, thick_s, fw) in enumerate(FINGERS):
        fz = 0.0046 + (k - 1.5) * 0.0042
        hand_name, near, far = "Hand" + side, fname + "1" + side, fname + "2" + side
        loft([(hp(ax, wr[1] - dy, fz), r, 1.0, fw / r,
               {hand_name: FINGER_WEIGHTS[i][0], near: FINGER_WEIGHTS[i][1], far: FINGER_WEIGHTS[i][2]})
              for i, (ax, dy, r) in enumerate(finger_profile(len_s, thick_s))], SKIN, arm_w, sides=10,
             cap=(False, True))
        # Turn 950: the back of the hand. The palm's rounded end had no knuckle on it, so a closed fist read as a
        # board with tubes leaving it. One swell over each finger's own joint, weighted to the finger's proximal bone
        # so it turns with the finger (the four beads Turn 948 dropped were on the Hand bone and floated when the
        # fingers opened), and a nail plate on the dorsal side of every distal phalanx.
        prof = finger_profile(len_s, thick_s)
        ax0, dy0, r0 = prof[10]
        ax1, dy1, r1 = prof[13]
        mx, mdy = 0.5 * (ax0 + ax1), 0.5 * (dy0 + dy1)
        ddx, ddy = mx - 0.0615, mdy - 0.0188          # out through the back of the curled tip, away from the grip
        dl = math.hypot(ddx, ddy) or 1.0
        ddx, ddy = ddx / dl, ddy / dl
        rn = 0.5 * (r0 + r1)
        sphere(hp(mx + ddx * rn * 0.60, wr[1] - (mdy + ddy * rn * 0.60), fz), rn * 0.98, SKIN, far, rings=4,
               sides=8, scale=(0.36, 1.18, 0.80))
    # the thumb: down the palm's front-inner corner, from under the thenar pad past the Thumb1 joint (dy 4.5 mm,
    # station 1-2) and the Thumb2 joint (dy 10.0 mm, station 4) to the grip's front-top corner. Turn 784: it used
    # to run from |x| 0.0680 — the *outboard* face of the palm — to 0.0568 across the palm's thickness: a thin rod
    # buried in the palm except for its tip, so in a half-open hand it stuck out of the palm's side as a peg. Now it
    # follows the palm's own inner surface (|x| 0.0588 at dy 3 mm to 0.0637 at dy 11 mm) on its inboard side, and
    # curves out past the palm's front face (z -0.006) to 4.5 mm proud of it at the tip, just ahead of the index
    # finger (its front face is z -0.0036). Its root starts inside the palm at the wrist (dy 0.8 mm) so the loft's
    # end cap is buried, a thumb is thicker than a finger (5.8 mm at the root, 3.6 mm at the tip), and its distal
    # half presses the grip's front face (z -0.002).
    # Turn 948: a shade slimmer down the shaft and a rounded tip (the old thumb was a fat tube with a flat end).
    THUMB = [(0.0600, -0.0008, -0.0030, 0.00270), (0.0608, -0.0028, -0.0042, 0.00262),
             (0.0614, -0.0046, -0.0049, 0.00250), (0.0622, -0.0064, -0.0053, 0.00236),
             (0.0626, -0.0080, -0.0055, 0.00220), (0.0624, -0.0094, -0.0054, 0.00204),
             (0.0618, -0.0104, -0.0051, 0.00186), (0.0612, -0.0111, -0.0047, 0.00166),
             (0.0608, -0.0116, -0.0043, 0.00142), (0.0606, -0.0119, -0.0040, 0.00095)]
    # the thumb's own weights: the root belongs to the hand (0..2, the Hand -> Thumb1 blend at the Thumb1 joint),
    # the middle to Thumb1 (2..4), the distal to Thumb2 (4..8)
    thumb_w = [{"Hand" + side: 0.85, "Thumb1" + side: 0.15}, {"Hand" + side: 0.45, "Thumb1" + side: 0.55},
               {"Thumb1" + side: 0.92, "Hand" + side: 0.08}, {"Thumb1" + side: 1.0},
               {"Thumb1" + side: 0.62, "Thumb2" + side: 0.38},
               {"Thumb1" + side: 0.22, "Thumb2" + side: 0.78},
               {"Thumb2" + side: 1.0}, {"Thumb2" + side: 1.0}, {"Thumb2" + side: 1.0}, {"Thumb2" + side: 1.0}]
    loft([(hp(ax, wr[1] + dy, z), r, 1.0, 0.90, thumb_w[i]) for i, (ax, dy, z, r) in enumerate(THUMB)], SKIN, arm_w,
         sides=10)
    # Turn 951: the thumbnail, a flat plate on the forward face of the distal phalanx — placed from the thumb's own
    # distal stations (station 7 -> 8, the middle of the last phalanx, 0.7 r in front of its axis) so it stays on
    # the shortened thumb (the first version sat at the old tip's height and floated 4 mm off the hand).
    _t7, _t8 = THUMB[7], THUMB[8]
    _tr = 0.5 * (_t7[3] + _t8[3])
    sphere(hp(0.5 * (_t7[0] + _t8[0]), wr[1] + 0.5 * (_t7[1] + _t8[1]),
              0.5 * (_t7[2] + _t8[2]) - 0.70 * _tr),
           _tr, SKIN, "Thumb2" + side, rings=4, sides=8, scale=(0.92, 1.18, 0.34))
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
    # Fingerless gloves: a shell of leather over the wrist and the palm, a shade proud of the palm, the fingers bare.
    loft([(hp(ax, wr[1] + dy, z), hx + 0.0009, 1.0, (hz + 0.0009) / (hx + 0.0009))
          for ax, dy, z, hx, hz in PALM[:6]], GLOVES, arm_w, sides=12)

HEM_FACES = set()
for side, sign in ((".L", 1.0), (".R", -1.0)):
    hip = p("Thigh" + side)
    knee = p("Calf" + side)
    ankle = p("Foot" + side)
    leg_w = leg_weights(side)
    # The top of the thigh follows the hip joint and the rest the thigh, so the leg's swing bends over two joints.
    # One loft from hip to ankle: leg_weights blends around knee and ankle, and the old thigh (0.0180) and calf
    # (0.0185) lofts met in an unwelded ring with a 0.5 mm gap at the knee.
    loft([
        (Vector((hip[0], hip[1] + 0.012, 0.0)), 0.0248 * girth),
        (Vector((hip[0], hip[1] - 0.020, 0.0)), 0.0236 * girth),
        (Vector((knee[0], knee[1] + 0.020, 0.0)), 0.0200 * girth),
        (Vector((knee[0], knee[1], 0.0)), 0.0185 * girth),
        (Vector((ankle[0], ankle[1] + 0.030, 0.0)), 0.0158 * girth),
        (Vector((ankle[0], ankle[1], 0.0)), 0.0125 * girth),
    ], PANTS, leg_w, sides=10, depth=0.94, cap=(True, False))
    # The hem: the trouser leg ends turned up and a shade wider, over the top of the shoe.
    HEM_FACES.update(loft([
        (Vector((ankle[0], ankle[1] + 0.0100, 0.0)), 0.0154 * girth),
        (Vector((ankle[0], ankle[1] + 0.0015, 0.0)), 0.0150 * girth),
    ], PANTS, leg_w, sides=10, depth=0.94))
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

    def shoe_shell(sections, material, sides=FOOT_SIDES, caps=(True, True)):
        """A shoe shell stacked in horizontal rings: sections as (height above the ground, F, B, W, taper, p)."""
        ring_pts, ring_vs, ring_c = [], [], []
        for y, F, B, W, taper, p in sections:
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


def garment_front(x, y, slack):
    """A garment shell's front z at (x, y): its own ellipse, so a zip, a pocket or a button lies on the surface."""
    hx, hz = garment_section(y, slack)
    t = max(-1.0, min(1.0, x / max(hx, 1e-9)))
    return -hz * math.sqrt(max(0.0, 1.0 - t * t))


def jacket_section(y, slack=JACKET_SLACK):
    return garment_section(y, slack)


def jacket_front(x, y, slack=JACKET_SLACK):
    return garment_front(x, y, slack)


def garment_shell(rows, material, sides=18, neck_rows=(), bone=None):
    """An outer garment's shell over the shirt (the leather jacket's jacket_shell, generalised in turn 977): rows of
    (y, half width, half depth, gap) swept round the body from the hem up, with the front open by `gap` (the half
    width of the opening, in metres) and the open edges' rims turned in onto the shirt so the opening has a
    thickness instead of a paper edge; a garment with gap 0 on every row is closed — one loop round the body, no
    rim. `neck_rows` are the plain (y, half width, half depth) rings that carry the shoulder top on in to the neck
    (turn 817). `bone` maps a point to its skin weights: the torso chain by default (the long coat passes its own
    blend, which follows the thighs below the hips)."""
    if bone is None:
        bone = lambda pt: torso_weights(pt.y)
    open_front = any(row[3] > 0.0 for row in rows)
    all_rows = list(rows) + [(y, hx, hz, rows[-1][3]) for y, hx, hz in neck_rows]
    cols = sides + 1 if open_front else sides
    grid_pts, grid_vs, rim_vs = [], [], []
    for index, (y, hx, hz, gap) in enumerate(all_rows):
        if open_front:
            a0 = math.asin(max(-1.0, min(1.0, gap / max(hx, 1e-9))))
            angles = [a0 + (2.0 * math.pi - 2.0 * a0) * k / sides for k in range(sides + 1)]
        else:
            angles = [2.0 * math.pi * k / sides for k in range(sides)]
        pts = [Vector((-math.sin(a) * hx, y, -math.cos(a) * hz)) for a in angles]
        grid_pts.append(pts)
        grid_vs.append([vert(pt, bone(pt)) for pt in pts])
        if index < len(rows) and open_front:
            shx, shz = garment_section(y, 0.0)
            rim_vs.append([vert(Vector((-math.sin(a) * shx, y, -math.cos(a) * shz)), torso_weights(y))
                           for a in (angles[0], angles[-1])])
        else:
            rim_vs.append(None)  # the neckline has no front rim: its ends are the sides of the throat
    for i in range(len(grid_pts) - 1):
        for k in range(sides):
            j = (k + 1) % cols
            quad = [grid_vs[i][k], grid_vs[i][j], grid_vs[i + 1][j], grid_vs[i + 1][k]]
            pts = [grid_pts[i][k], grid_pts[i][j], grid_pts[i + 1][j], grid_pts[i + 1][k]]
            centre = (pts[0] + pts[1] + pts[2] + pts[3]) * 0.25
            radial = Vector((centre.x, 0.0, centre.z))
            radial = radial / max(radial.length, 1e-9)
            d = (pts[2] + pts[3]) * 0.5 - (pts[0] + pts[1]) * 0.5
            # the surface's own outward: a strip that climbs while it turns in (the shoulder, the neckline) faces up
            face(quad, material, radial * d.y - Vector((0.0, 1.0, 0.0)) * d.dot(radial))
        if rim_vs[i] is None or rim_vs[i + 1] is None:
            continue
        face([grid_vs[i][0], grid_vs[i + 1][0], rim_vs[i + 1][0], rim_vs[i][0]], material,
             Vector((-1.0, 0.0, -0.55)))
        face([grid_vs[i][sides], rim_vs[i][1], rim_vs[i + 1][1], grid_vs[i + 1][sides]], material,
             Vector((1.0, 0.0, -0.55)))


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


def loose_front(x, y, slack):
    """loose_section's front z at (x, y), the way garment_front is garment_section's."""
    hx, hz = loose_section(y, slack)
    t = max(-1.0, min(1.0, x / max(hx, 1e-9)))
    return -hz * math.sqrt(max(0.0, 1.0 - t * t))


def garment_rows(spec, section=garment_section):
    """[(y, slack, gap)] → the (y, half width, half depth, gap) rows garment_shell takes."""
    out = []
    for y, slack, gap in spec:
        hx, hz = section(y, slack)
        out.append((y, hx, hz, gap))
    return out


def front_patch(material, rows, slack, lift, bone=None, cols=8, front=None):
    """A raised panel lying on a garment shell's front — a kangaroo pocket, a chest pocket, a placket: rows of
    (y, x centre, half width) from the bottom to the top; every point sits on the shell's own ellipse at that x,
    lifted `lift` metres forward. The edges (the first and last row, the outermost columns) fade back into the
    shell, sinking a fraction of a millimetre inside it, so the panel reads as part of the garment instead of a box
    pasted on it (and two coplanar surfaces cannot z-fight)."""
    if bone is None:
        bone = lambda pt: torso_weights(pt.y)
    front = front or garment_front
    n = len(rows)
    grid_pts, grid_vs = [], []
    for i, (y, xc, halfw) in enumerate(rows):
        fy = min(1.0, 1.6 * math.sin(math.pi * i / max(n - 1.0, 1.0)))
        pts = []
        for k in range(cols + 1):
            t = (k / cols) * 2.0 - 1.0
            fx = math.cos(0.5 * math.pi * t) ** 0.45
            x = xc + t * halfw
            f = fx * fy
            pts.append(Vector((x, y, front(x, y, slack) - lift * f + 0.0006 * (1.0 - f))))
        grid_pts.append(pts)
        grid_vs.append([vert(pt, bone(pt)) for pt in pts])
    for i in range(n - 1):
        for k in range(cols):
            quad = [grid_vs[i][k], grid_vs[i][k + 1], grid_vs[i + 1][k + 1], grid_vs[i + 1][k]]
            c = (grid_pts[i][k] + grid_pts[i][k + 1] + grid_pts[i + 1][k + 1] + grid_pts[i + 1][k]) * 0.25
            face(quad, material, Vector((c.x * 0.6, 0.0, -1.0)))


def back_patch(material, rows, slack, lift, bone=None, cols=10, section=None):
    """A raised panel on a garment shell's back — the hoodie's hood lying down the back, a back sail: rows of
    (y, half arc) from the bottom to the top, in radians about the spine (0 is the middle of the back); the edges
    fade back into the shell the way front_patch's do."""
    if bone is None:
        bone = lambda pt: torso_weights(pt.y)
    section = section or garment_section
    n = len(rows)
    grid_pts, grid_vs = [], []
    for i, (y, half_arc) in enumerate(rows):
        hx, hz = section(y, slack)
        fy = min(1.0, 1.6 * math.sin(math.pi * i / max(n - 1.0, 1.0)))
        pts = []
        for k in range(cols + 1):
            t = (k / cols) * 2.0 - 1.0
            a = math.pi - t * half_arc
            fx = math.cos(0.5 * math.pi * t) ** 0.45
            f = fx * fy
            l = lift * f - 0.0006 * (1.0 - f)
            pts.append(Vector((-math.sin(a) * (hx + l), y, -math.cos(a) * (hz + l))))
        grid_pts.append(pts)
        grid_vs.append([vert(pt, bone(pt)) for pt in pts])
    for i in range(n - 1):
        for k in range(cols):
            quad = [grid_vs[i][k], grid_vs[i][k + 1], grid_vs[i + 1][k + 1], grid_vs[i + 1][k]]
            c = (grid_pts[i][k] + grid_pts[i][k + 1] + grid_pts[i + 1][k + 1] + grid_pts[i + 1][k]) * 0.25
            face(quad, material, Vector((c.x, 0.0, c.z)))


_jacket_rows = []
for _jy, _jslack, _jgap in (
        (waist - 0.017, 0.0008, 0.0010),          # the hem, rolled in onto the shirt
        (waist - 0.013, 0.0042, 0.0012),
        (waist + 0.001, 0.0044, 0.0013),
        (waist + 0.014, 0.0044, 0.0014),
        (torso[1] + 0.004, 0.0044, 0.0016),       # the zip is closed to here
        (torso[1] + 0.014, 0.0044, 0.0052),       # and opens into the V
        (torso[1] + 0.024, 0.0044, 0.0088),
        (torso[1] + 0.034, 0.0044, 0.0122),
        (torso[1] + 0.044, 0.0044, 0.0152),
        (torso[1] + 0.054, 0.0044, 0.0178),
        (torso[1] + 0.062, 0.0043, 0.0196),
        (torso[1] + 0.069, 0.0041, 0.0208),
        (torso[1] + 0.0725, 0.0038, 0.0214)):
    _jhx, _jhz = jacket_section(_jy, _jslack)
    _jacket_rows.append((_jy, _jhx, _jhz, _jgap))
# the shoulder top narrows into the collar base, all the way round the neck
_jacket_rows.append((torso[1] + 0.0745, 0.0314 * girth, 0.0272 * girth, 0.0216))
# and the neckline closes the rest of the way in onto the neck (turn 817): the ring above sat 12 mm off it
garment_shell(_jacket_rows, JACKET, neck_rows=[
    (torso[1] + 0.0764, 0.0282 * girth, 0.0256 * girth),
    (torso[1] + 0.0782, 0.0250 * girth, 0.0250 * girth),   # over the shirt's crew neck (0.0244 girth): the blue
])                                                         # ring left showing round the throat is its own 2 mm band

# the collar: a turned leather stand collar, wider than the shirt's, open at the throat and flaring at its top edge
hood([
    (torso[1] + 0.0715, 0.0318 * girth, 0.0284 * girth),
    (torso[1] + 0.0790, 0.0326 * girth, 0.0294 * girth),
    (torso[1] + 0.0865, 0.0344 * girth, 0.0316 * girth),
    (torso[1] + 0.0918, 0.0360 * girth, 0.0334 * girth),
], JACKET, "Chest", t0=[0.76, 0.73, 0.68, 0.63], sides=14, crown=False)
# the two collar points folded down on the chest either side of the V
for _sx in (1.0, -1.0):
    _ly = torso[1] + 0.0665
    _lx = _sx * 0.0268 * girth
    box((_lx, _ly, jacket_front(_lx, _ly) - 0.0004), (0.0260, 0.0200, 0.0048), JACKET, torso_weights(_ly),
        tilt=_sx * 0.34)

# the zip on the closed part of the front and its pull at the top
# Turn 817: the stations are ascending — `torso[1] - 0.010` (0.2185) sat below `waist - 0.004` (0.2228), so the
# zip's path went up, back down and up again and the tube folded across itself (5 coplanar overlapping face pairs,
# 15 mm2 of z-fight on the jacket front). The middle station is waist + 0.001 now, between its neighbours.
loft([(Vector((0.0, _zy, jacket_front(0.0, _zy) - 0.0006)), 0.0032 * girth, 0.38, 1.0)
      for _zy in (waist - 0.0145, waist - 0.004, waist + 0.001, torso[1] + 0.004, torso[1] + 0.0135)],
     ZIP, torso_weights, sides=6)
_pull_y = torso[1] + 0.010
box((0.0, _pull_y, jacket_front(0.0, _pull_y) - 0.0022), (0.0045, 0.0120, 0.0026), ZIP, torso_weights(_pull_y))
# the slanted chest zip pocket on the left of the chest (the reference sheet's left breast)
_px0, _py0 = 0.0205 * girth, torso[1] + 0.0255
_px1, _py1 = 0.0275 * girth, torso[1] + 0.0505
loft([(Vector((_px0, _py0, jacket_front(_px0, _py0) - 0.0006)), 0.0022 * girth, 0.40, 1.0),
      (Vector((_px1, _py1, jacket_front(_px1, _py1) - 0.0006)), 0.0022 * girth, 0.40, 1.0)],
     ZIP, torso_weights, sides=6)
box((_px1 + 0.0010, _py1 + 0.0045, jacket_front(_px1, _py1) - 0.0022), (0.0040, 0.0090, 0.0024), ZIP,
    torso_weights(_py1), tilt=-0.20)
# the yoke seam across the back, just under the shoulder blades
_jhx, _jhz = jacket_section(torso[1] + 0.042)
hood([
    (torso[1] + 0.0400, _jhx + 0.0010, _jhz + 0.0010),
    (torso[1] + 0.0440, _jhx + 0.0010, _jhz + 0.0010),
], JACKET, torso_weights, t0=1.25, sides=14, crown=False)

# ---- the second outfit: hoodie, sweater, bomber, long coat and overshirt (turn 977) -----------------------------
# Five more garments on the leather jacket's pattern: a shell over the shirt (garment_shell), the sleeves the arm
# loop above builds in the same garment's colour (garment_sleeve), and the details that tell them apart. Every
# garment material is the outerwear slot 6 (models3d_draw.cpp PedSlot), so a look's palette paints the whole
# garment one colour the way the sprite art paints its jacket or hoodie, and the renderer draws only the one its
# outfit bit names (kPedHoodie, kPedSweater, kPedBomber, kPedCoat, kPedOvershirt).

# --- the hooded sweatshirt: a closed pullover, its hem over the hips with a ribbed band, a kangaroo pocket on the
# belly, the hood lying down the upper back (a raised saddle from the collar to the shoulder blades), drawstrings
# from the neckline and a ribbed crew neck.
HOODIE_SLACK = 0.0062
_hoodie_hem = pelvis[1] - 0.014
garment_shell(garment_rows([
    (_hoodie_hem - 0.002, 0.0010, 0.0),                    # the hem, rolled in onto the trousers
    (_hoodie_hem, HOODIE_SLACK + 0.0016, 0.0),
    (_hoodie_hem + 0.018, HOODIE_SLACK + 0.0014, 0.0),     # the ribbed hem band stands proud of the body
    (_hoodie_hem + 0.021, HOODIE_SLACK, 0.0),
    (waist + 0.002, HOODIE_SLACK, 0.0),
    (torso[1] + 0.004, HOODIE_SLACK, 0.0),
    (torso[1] + 0.024, HOODIE_SLACK, 0.0),
    (torso[1] + 0.042, HOODIE_SLACK, 0.0),
    (torso[1] + 0.058, HOODIE_SLACK, 0.0),
    (torso[1] + 0.069, HOODIE_SLACK - 0.0008, 0.0),
], loose_section), HOODIE, neck_rows=[
    (torso[1] + 0.0745, 0.0316 * girth, 0.0274 * girth),
    (torso[1] + 0.0766, 0.0284 * girth, 0.0258 * girth),
    (torso[1] + 0.0784, 0.0252 * girth, 0.0252 * girth),
])
back_patch(HOODIE, [                                        # the hood, lying down the back: from the collar to just
    (torso[1] + 0.004, 0.72),                               # under the shoulder blades, widest a third of the way
    (torso[1] + 0.012, 1.02),                               # down — a bag of cloth folded flat between the shoulders
    (torso[1] + 0.024, 1.20),
    (torso[1] + 0.040, 1.24),
    (torso[1] + 0.054, 1.12),
    (torso[1] + 0.066, 0.86),
    (torso[1] + 0.072, 0.58),
], HOODIE_SLACK, 0.0060, cols=14, section=loose_section)
front_patch(HOODIE, [                                       # the kangaroo pocket
    (_hoodie_hem + 0.012, 0.0, 0.026 * girth),
    (_hoodie_hem + 0.019, 0.0, 0.031 * girth),
    (_hoodie_hem + 0.028, 0.0, 0.033 * girth),
    (_hoodie_hem + 0.038, 0.0, 0.032 * girth),
    (_hoodie_hem + 0.048, 0.0, 0.028 * girth),
    (_hoodie_hem + 0.056, 0.0, 0.021 * girth),
], HOODIE_SLACK, 0.0030, cols=12, front=loose_front)
for _sx in (1.0, -1.0):                                     # the two drawstrings from the neckline
    _dx0 = _sx * 0.0108 * girth
    _dz0 = -0.0274 * girth * math.sqrt(max(0.0, 1.0 - (_dx0 / (0.0316 * girth)) ** 2)) - 0.0014
    loft([(Vector((_dx0, torso[1] + 0.0748, _dz0)), 0.0012),
          (Vector((_dx0 * 1.06, torso[1] + 0.0580,
                   loose_front(_dx0 * 1.06, torso[1] + 0.0580, HOODIE_SLACK) - 0.0022)), 0.0012),
          (Vector((_dx0 * 1.12, torso[1] + 0.0390,
                   loose_front(_dx0 * 1.12, torso[1] + 0.0390, HOODIE_SLACK) - 0.0020)), 0.0010)],
         HOODIE, torso_weights, sides=5, cap=(True, True))
loft([                                                      # the thick ribbed crew neck
    (Vector((0.0, torso[1] + 0.0744, 0.0)), 0.0318 * girth, 1.0, 1.04),
    (Vector((0.0, torso[1] + 0.0802, 0.0)), 0.0306 * girth, 1.0, 1.04),
    (Vector((0.0, torso[1] + 0.0860, 0.0)), 0.0288 * girth, 1.0, 1.04),
], HOODIE, "Chest", sides=16, cap=False)

# --- the knit sweater: the same pullover pattern, no hood and no pocket: a taller ribbed hem, a ribbed hem and
# cuffs, a thick ribbed crew neck and a raised cable band down the middle of the chest.
SWEATER_SLACK = 0.0058
_sweater_hem = pelvis[1] - 0.010
garment_shell(garment_rows([
    (_sweater_hem - 0.002, 0.0010, 0.0),
    (_sweater_hem, SWEATER_SLACK + 0.0014, 0.0),
    (_sweater_hem + 0.004, SWEATER_SLACK + 0.0024, 0.0),
    (_sweater_hem + 0.022, SWEATER_SLACK + 0.0024, 0.0),
    (_sweater_hem + 0.025, SWEATER_SLACK, 0.0),
    (waist + 0.002, SWEATER_SLACK, 0.0),
    (torso[1] + 0.004, SWEATER_SLACK, 0.0),
    (torso[1] + 0.024, SWEATER_SLACK, 0.0),
    (torso[1] + 0.042, SWEATER_SLACK, 0.0),
    (torso[1] + 0.058, SWEATER_SLACK, 0.0),
    (torso[1] + 0.069, SWEATER_SLACK - 0.0008, 0.0),
], loose_section), SWEATER, neck_rows=[
    (torso[1] + 0.0745, 0.0314 * girth, 0.0272 * girth),
    (torso[1] + 0.0766, 0.0282 * girth, 0.0256 * girth),
    (torso[1] + 0.0784, 0.0250 * girth, 0.0250 * girth),
])
loft([
    (Vector((0.0, torso[1] + 0.0740, 0.0)), 0.0312 * girth, 1.0, 1.04),
    (Vector((0.0, torso[1] + 0.0810, 0.0)), 0.0300 * girth, 1.0, 1.04),
    (Vector((0.0, torso[1] + 0.0874, 0.0)), 0.0280 * girth, 1.0, 1.04),
], SWEATER, "Chest", sides=16, cap=False)
front_patch(SWEATER, [                                      # the cable-knit chest panel: a narrow raised band down the
    (waist - 0.002, 0.0, 0.0115 * girth),                   # middle of the sweater, a braid-like welt
    (waist + 0.020, 0.0, 0.0125 * girth),
    (torso[1] + 0.026, 0.0, 0.0125 * girth),
    (torso[1] + 0.050, 0.0, 0.0110 * girth),
    (torso[1] + 0.066, 0.0, 0.0075 * girth),
], SWEATER_SLACK, 0.0016, cols=6, front=loose_front)

# --- the bomber jacket: hip length, a ribbed waistband and cuffs, a zip closed to the chest and open in a V at the
# throat, a ribbed stand collar, a left-chest zip pocket and two slanted welt pockets.
BOMBER_SLACK = 0.0066
_bomber_hem = pelvis[1] - 0.006
garment_shell(garment_rows([
    (_bomber_hem - 0.002, 0.0012, 0.0010),
    (_bomber_hem, BOMBER_SLACK + 0.0014, 0.0010),
    (_bomber_hem + 0.004, BOMBER_SLACK + 0.0030, 0.0010),
    (_bomber_hem + 0.022, BOMBER_SLACK + 0.0030, 0.0012),  # the ribbed waistband
    (_bomber_hem + 0.026, BOMBER_SLACK, 0.0014),
    (waist + 0.006, BOMBER_SLACK, 0.0016),
    (torso[1] + 0.006, BOMBER_SLACK, 0.0018),
    (torso[1] + 0.024, BOMBER_SLACK, 0.0022),
    (torso[1] + 0.040, BOMBER_SLACK, 0.0040),              # the zip is closed to here ...
    (torso[1] + 0.052, BOMBER_SLACK, 0.0078),
    (torso[1] + 0.062, BOMBER_SLACK, 0.0116),              # ... and opens into the V
    (torso[1] + 0.069, BOMBER_SLACK - 0.0008, 0.0146),
    (torso[1] + 0.0725, BOMBER_SLACK - 0.0016, 0.0158),
], loose_section), BOMBER, neck_rows=[
    (torso[1] + 0.0745, 0.0314 * girth, 0.0272 * girth),
    (torso[1] + 0.0764, 0.0282 * girth, 0.0256 * girth),
    (torso[1] + 0.0782, 0.0250 * girth, 0.0250 * girth),
])
hood([                                                      # the ribbed stand collar, open at the throat
    (torso[1] + 0.0718, 0.0320 * girth, 0.0288 * girth),
    (torso[1] + 0.0774, 0.0336 * girth, 0.0302 * girth),
    (torso[1] + 0.0834, 0.0332 * girth, 0.0298 * girth),
    (torso[1] + 0.0862, 0.0314 * girth, 0.0282 * girth),
], BOMBER, "Chest", t0=0.82, sides=14, crown=False)
loft([(Vector((0.0, _zy, loose_front(0.0, _zy, BOMBER_SLACK) - 0.0006)), 0.0030 * girth, 0.38, 1.0)
      for _zy in (_bomber_hem - 0.001, _bomber_hem + 0.010, _bomber_hem + 0.022, _bomber_hem + 0.026,
                  waist + 0.006, torso[1] + 0.006, torso[1] + 0.024, torso[1] + 0.040, torso[1] + 0.0505)],
     BOMBER_ZIP, torso_weights, sides=6)
box((0.0, torso[1] + 0.0455, loose_front(0.0, torso[1] + 0.0455, BOMBER_SLACK) - 0.0022),
    (0.0045, 0.0120, 0.0026), BOMBER_ZIP, torso_weights(torso[1] + 0.0455))
_bx0, _by0 = 0.0205 * girth, torso[1] + 0.028
_bx1, _by1 = 0.0280 * girth, torso[1] + 0.046
loft([(Vector((_bx0, _by0, loose_front(_bx0, _by0, BOMBER_SLACK) - 0.0006)), 0.0022 * girth, 0.40, 1.0),
      (Vector((_bx1, _by1, loose_front(_bx1, _by1, BOMBER_SLACK) - 0.0006)), 0.0022 * girth, 0.40, 1.0)],
     BOMBER_ZIP, torso_weights, sides=6)
box((_bx1 + 0.0010, _by1 + 0.0045, loose_front(_bx1, _by1, BOMBER_SLACK) - 0.0022),
    (0.0040, 0.0090, 0.0024), BOMBER_ZIP, torso_weights(_by1), tilt=-0.20)
for _sx in (1.0, -1.0):                                     # the two slanted welt pockets
    _p0x, _p0y = _sx * 0.0230 * girth, _bomber_hem + 0.030
    _p1x, _p1y = _sx * 0.0330 * girth, _bomber_hem + 0.052
    loft([(Vector((_p0x, _p0y, loose_front(_p0x, _p0y, BOMBER_SLACK) - 0.0006)), 0.0020 * girth, 0.40, 1.0),
          (Vector((_p1x, _p1y, loose_front(_p1x, _p1y, BOMBER_SLACK) - 0.0006)), 0.0020 * girth, 0.40, 1.0)],
         BOMBER_ZIP, torso_weights, sides=6)

# --- the long coat: closed from the neck to the hips, a skirt from the hips to just above the knee (its own
# weights blend from the torso chain to the thighs, so it swings with the legs instead of standing round them), a
# raised button placket, a belt with a brass buckle, a wide turned collar with lapels and two welt pockets.
COAT_SLACK = 0.0058
_coat_y0 = pelvis[1] + 0.002
_knee_y = p("Calf.L")[1]
_coat_y1 = _knee_y + 0.012
_coat_hx0, _coat_hz0 = loose_section(_coat_y0, COAT_SLACK)
_coat_hx1, _coat_hz1 = _coat_hx0 + 0.008, _coat_hz0 + 0.008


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


garment_shell(garment_rows([
    (_coat_y0, COAT_SLACK, 0.0),                           # the hem ring the skirt is welded onto
    (waist - 0.002, COAT_SLACK, 0.0),
    (torso[1] + 0.004, COAT_SLACK, 0.0),
    (torso[1] + 0.026, COAT_SLACK, 0.0),
    (torso[1] + 0.044, COAT_SLACK, 0.0),
    (torso[1] + 0.060, COAT_SLACK, 0.0),
    (torso[1] + 0.069, COAT_SLACK - 0.0008, 0.0),
], loose_section), COAT, neck_rows=[
    (torso[1] + 0.0745, 0.0316 * girth, 0.0274 * girth),
    (torso[1] + 0.0766, 0.0284 * girth, 0.0258 * girth),
    (torso[1] + 0.0784, 0.0252 * girth, 0.0252 * girth),
])
_coat_skirt = []
_coat_rings = 7
for _i in range(_coat_rings + 1):
    _u = _i / _coat_rings
    _w = _u ** 1.15
    _coat_skirt.append((_coat_y0 + (_coat_y1 - _coat_y0) * _u, _coat_hx0 + (_coat_hx1 - _coat_hx0) * _w,
                        _coat_hz0 + (_coat_hz1 - _coat_hz0) * _w))
_coat_skirt.append((_coat_y1 - 0.003, _coat_hx1 - 0.0025, _coat_hz1 - 0.0025))   # the hem's bevelled edge
_coat_skirt_pts, _coat_skirt_vs = [], []
for _y, _hx, _hz in _coat_skirt:
    _pts = [Vector((-math.sin(2.0 * math.pi * _k / 18) * _hx, _y, -math.cos(2.0 * math.pi * _k / 18) * _hz))
            for _k in range(18)]
    _coat_skirt_pts.append(_pts)
    _coat_skirt_vs.append([vert(_pt, coat_bone(_pt)) for _pt in _pts])
for _i in range(len(_coat_skirt_pts) - 1):
    for _k in range(18):
        _j = (_k + 1) % 18
        _q = [_coat_skirt_vs[_i][_k], _coat_skirt_vs[_i][_j], _coat_skirt_vs[_i + 1][_j], _coat_skirt_vs[_i + 1][_k]]
        _c = (_coat_skirt_pts[_i][_k] + _coat_skirt_pts[_i][_j] + _coat_skirt_pts[_i + 1][_j] +
              _coat_skirt_pts[_i + 1][_k]) * 0.25
        face(_q, COAT, Vector((_c.x, 0.0, _c.z)))


def coat_skirt_at(y):
    """The skirt's (half width, half depth) at height y, for a pocket or a button to sit on its surface."""
    for (y0, hx0, hz0), (y1, hx1, hz1) in zip(_coat_skirt, _coat_skirt[1:]):
        if y1 <= y <= y0:
            u = (y0 - y) / (y0 - y1) if y0 != y1 else 0.0
            return hx0 + (hx1 - hx0) * u, hz0 + (hz1 - hz0) * u
    return _coat_skirt[-1][1], _coat_skirt[-1][2]


front_patch(COAT, [                                         # the raised button placket
    (waist - 0.008, 0.0, 0.0115 * girth),
    (torso[1] + 0.004, 0.0, 0.0125 * girth),
    (torso[1] + 0.020, 0.0, 0.0130 * girth),
    (torso[1] + 0.036, 0.0, 0.0135 * girth),
    (torso[1] + 0.054, 0.0, 0.0140 * girth),
    (torso[1] + 0.064, 0.0, 0.0120 * girth),
    (torso[1] + 0.069, 0.0, 0.0070 * girth),
    (torso[1] + 0.0715, 0.0, 0.0030 * girth),
], COAT_SLACK, 0.0020, cols=8, front=loose_front)
for _by in (torso[1] + 0.008, torso[1] + 0.026, torso[1] + 0.044):   # three buttons above the belt
    box((0.0, _by, loose_front(0.0, _by, COAT_SLACK) - 0.0028), (0.0105 * girth, 0.0105 * girth, 0.0036),
        COAT_TRIM, torso_weights(_by))
_bhx, _bhz = loose_section(waist, COAT_SLACK + 0.0024)
hood([                                                      # the belt round the waist
    (waist - 0.009, _bhx, _bhz),
    (waist - 0.006, _bhx + 0.0008, _bhz + 0.0008),
    (waist + 0.006, _bhx + 0.0008, _bhz + 0.0008),
    (waist + 0.009, _bhx, _bhz),
], COAT, torso_weights, t0=0.0, sides=20, crown=False)
box((0.0, waist, loose_front(0.0, waist, COAT_SLACK + 0.0032) - 0.0020), (0.0210 * girth, 0.0170, 0.0042),
    COAT_TRIM, torso_weights(waist))
hood([                                                      # the wide turned collar
    (torso[1] + 0.0712, 0.0322 * girth, 0.0290 * girth),
    (torso[1] + 0.0790, 0.0334 * girth, 0.0304 * girth),
    (torso[1] + 0.0872, 0.0358 * girth, 0.0332 * girth),
    (torso[1] + 0.0938, 0.0378 * girth, 0.0354 * girth),
], COAT, "Chest", t0=[0.78, 0.75, 0.70, 0.64], sides=14, crown=False)
for _sx in (1.0, -1.0):                                     # the lapels: slanted strips from the collar down to the
    front_patch(COAT, [                                     # top button, lying on the coat's chest
        (torso[1] + 0.018, _sx * 0.0175 * girth, 0.0055 * girth),
        (torso[1] + 0.030, _sx * 0.0210 * girth, 0.0065 * girth),
        (torso[1] + 0.046, _sx * 0.0252 * girth, 0.0074 * girth),
        (torso[1] + 0.060, _sx * 0.0294 * girth, 0.0080 * girth),
        (torso[1] + 0.068, _sx * 0.0318 * girth, 0.0076 * girth),
    ], COAT_SLACK, 0.0024, cols=4, front=loose_front)
for _sx in (1.0, -1.0):                                     # the two welt pockets on the skirt
    _py = pelvis[1] - 0.030
    _px = _sx * 0.0330 * girth
    _shx, _shz = coat_skirt_at(_py)
    _pz = -_shz * math.sqrt(max(0.0, 1.0 - (_px / max(_shx, 1e-9)) ** 2)) - 0.0016
    box((_px, _py, _pz), (0.0340 * girth, 0.0090, 0.0042), COAT, coat_bone(Vector((_px, _py, _pz))),
        tilt=_sx * 0.22)

# --- the open overshirt: an unbuttoned shirt worn over the tee — hip length, the front open all the way down (a
# gap that widens a little from the hem to the neckline), a pointed shirt collar, two flap chest pockets on the
# chest and the yoke across the back; the tee shows in the opening.
OVERSHIRT_SLACK = 0.0048
_os_hem = pelvis[1] - 0.010
garment_shell(garment_rows([
    (_os_hem - 0.002, 0.0010, 0.0026),
    (_os_hem, OVERSHIRT_SLACK, 0.0036),
    (_os_hem + 0.014, OVERSHIRT_SLACK + 0.0004, 0.0046),
    (waist - 0.004, OVERSHIRT_SLACK + 0.0004, 0.0054),
    (waist + 0.004, OVERSHIRT_SLACK + 0.0004, 0.0064),
    (torso[1] + 0.008, OVERSHIRT_SLACK + 0.0004, 0.0082),
    (torso[1] + 0.024, OVERSHIRT_SLACK + 0.0004, 0.0106),
    (torso[1] + 0.042, OVERSHIRT_SLACK + 0.0004, 0.0140),
    (torso[1] + 0.058, OVERSHIRT_SLACK, 0.0176),
    (torso[1] + 0.068, OVERSHIRT_SLACK - 0.0006, 0.0200),
    (torso[1] + 0.0725, OVERSHIRT_SLACK - 0.0014, 0.0212),
], loose_section), OVERSHIRT, neck_rows=[
    (torso[1] + 0.0745, 0.0312 * girth, 0.0272 * girth),
    (torso[1] + 0.0764, 0.0282 * girth, 0.0256 * girth),
    (torso[1] + 0.0782, 0.0250 * girth, 0.0250 * girth),
])
hood([                                                      # the pointed shirt collar
    (torso[1] + 0.0710, 0.0300 * girth, 0.0276 * girth),
    (torso[1] + 0.0792, 0.0320 * girth, 0.0292 * girth),
    (torso[1] + 0.0862, 0.0352 * girth, 0.0318 * girth),
], OVERSHIRT, "Chest", t0=0.62, t1=2.0 * math.pi - 0.62, sides=14, crown=False)
for _sx in (1.0, -1.0):                                     # the collar points
    _ly = torso[1] + 0.0640
    _lx = _sx * 0.0268 * girth
    box((_lx, _ly, loose_front(_lx, _ly, OVERSHIRT_SLACK) - 0.0004), (0.0260 * girth, 0.0210, 0.0046),
        OVERSHIRT, torso_weights(_ly), tilt=_sx * 0.34)
for _sx in (1.0, -1.0):                                     # the two flap chest pockets
    _px = _sx * 0.0270 * girth
    front_patch(OVERSHIRT, [
        (torso[1] + 0.0300, _px, 0.0135 * girth),
        (torso[1] + 0.0360, _px, 0.0155 * girth),
        (torso[1] + 0.0480, _px, 0.0155 * girth),
        (torso[1] + 0.0540, _px, 0.0135 * girth),
    ], OVERSHIRT_SLACK + 0.0004, 0.0018, cols=6, front=loose_front)
    _fy = torso[1] + 0.0520
    box((_px, _fy, loose_front(_px, _fy, OVERSHIRT_SLACK + 0.0004) - 0.0024), (0.0300 * girth, 0.0110, 0.0034),
        OVERSHIRT, torso_weights(_fy))
_yhx, _yhz = loose_section(torso[1] + 0.042, OVERSHIRT_SLACK)
hood([                                                      # the yoke seam across the back
    (torso[1] + 0.0400, _yhx + 0.0009, _yhz + 0.0009),
    (torso[1] + 0.0440, _yhx + 0.0009, _yhz + 0.0009),
], OVERSHIRT, torso_weights, t0=1.25, sides=14, crown=False)

# ---- the tactical vest (hero render: a plate carrier over the shirt, pouches, straps, webbing) -------------------
# A shell over the shirt torso, from just above the waistband to the chest: its hem and its chest edge are rolled in
# onto the shirt, so the whole surface is visible against the shirt (the old hem ring and collar line were hidden
# inside the shirt, and the straight top ring crossed the shirt's shoulder shelf). The shoulder straps are separate
# pads laid on the shirt's own shoulder surface (shoulder_strap below): over the shelf, between the collar and the
# sleeve, and they come out from under the vest's chest edge. Every ring takes the shirt's own blended spine weights
# at its height (torso_weights — Spine at the waist, Spine2, Spine3, Chest above the shoulder line): the vest then
# twists and leans with the shirt under it. The vest stands VEST_SLACK off the shirt everywhere, which is more than
# the placket (1 mm) and the buttons (2 mm) the shirt carries under it.
VEST_SLACK = 0.0026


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
body(vest_rings, VEST, torso_weights, cap=False)


def shirt_surface(x, y, front):
    """A point on the shirt's side surface at (x, height y): the loft's own ellipse section there."""
    hx, hz = torso_section(y)
    hx, hz = hx * girth, hz * girth
    t = max(-1.0, min(1.0, x / max(hx, 1e-9)))
    z = hz * math.sqrt(max(0.0, 1.0 - t * t))
    return Vector((x, y, -z if front else z))


def shirt_normal(x, y, z):
    """The shirt's outward normal at (x, y, z) on its surface: the ellipse's gradient, the height's slope included."""
    hx, hz = (v * girth for v in torso_section(y))
    hx0, hz0 = torso_section(y - 0.0015)
    hx1, hz1 = torso_section(y + 0.0015)
    dxh = (hx1 - hx0) * girth / 0.003
    dzh = (hz1 - hz0) * girth / 0.003
    n = Vector((2.0 * x / (hx * hx),
                -2.0 * x * x * dxh / (hx ** 3) - 2.0 * z * z * dzh / (hz ** 3),
                2.0 * z / (hz * hz)))
    return n.normalized() if n.length > 1e-9 else Vector((0.0, 0.0, -1.0))


def shoulder_strap(xc, half_w, lift, edge_lift, sink):
    """A padded shoulder strap: a band laid column by column on the shirt's own surface, up the chest, over the
    shirt's shoulder shelf (the loft's top ring) and down the back. Every point of the band is lifted off that
    surface along its normal, so the strap wraps the shoulder instead of cutting through it; the old loft was a
    straight tube at one height and the shirt's shoulder shelf swallowed it whole. `lift` is the band's height on
    its centre column and `edge_lift` on its two edges (a padded strap is crowned). The two ends stop 2 mm under the
    vest's chest edge, inside its surface, so the strap comes out from under the vest and has no loose end."""
    xs = [xc - half_w, xc, xc + half_w]
    lifts = [edge_lift, lift, edge_lift]
    y_top = torso[1] + 0.072        # the shirt's shoulder shelf: the last ring of SHIRT_PROFILE
    y_edge = torso[1] + 0.050       # just under the vest's chest edge
    side = [y_edge, y_edge + 0.008, y_edge + 0.014, y_top - 0.006, y_top - 0.0008]
    stations = [('side', y, True) for y in side] + [('top', t) for t in (-1.0, -0.5, 0.0, 0.5, 1.0)] + \
               [('side', y, False) for y in reversed(side)]
    rows = []
    for i, station in enumerate(stations):
        end = 0.35 if i in (0, len(stations) - 1) else 1.0
        row = []
        for j, x in enumerate(xs):
            if station[0] == 'side':
                _, y, front = station
                p = shirt_surface(x, y, front)
                n = shirt_normal(x, y, p.z)
            else:
                hx, hz = (v * girth for v in torso_section(y_top))
                zt = hz * math.sqrt(max(0.0, 1.0 - (x / max(hx, 1e-9)) ** 2))
                p = Vector((x, y_top, station[1] * zt))
                n = Vector((0.0, 1.0, 0.0))
            row.append((p, n, end))
        rows.append(row)
    outer = [[vert(p + n * (lifts[j] * end), torso_weights(p.y)) for j, (p, n, end) in enumerate(row)]
             for row in rows]
    inner = [[vert(p - n * sink, torso_weights(p.y)) for p, n, _end in (row[0], row[-1])] for row in rows]
    for i in range(len(rows) - 1):
        for j in range(len(xs) - 1):
            n_out = (rows[i][j][1] + rows[i][j + 1][1] + rows[i + 1][j][1] + rows[i + 1][j + 1][1]).normalized()
            face([outer[i][j], outer[i][j + 1], outer[i + 1][j + 1], outer[i + 1][j]], VEST_STRAP, n_out)
        face([outer[i][0], outer[i + 1][0], inner[i + 1][0], inner[i][0]], VEST_STRAP, Vector((-1.0, 0.0, 0.0)))
        face([outer[i][-1], inner[i][-1], inner[i + 1][-1], outer[i + 1][-1]], VEST_STRAP,
             Vector((1.0, 0.0, 0.0)))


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

# ---- the mannequin layer: the base character body (the NEKKID cheat's store dummy) -------------------------------
# The naked-dummy look (port/3D/ped_looks.hpp, remap 26 -> kPedMannequin) is the base character body that the
# clothes can be laid back over: the ped's own geometry copied into neutral plastic — the torso (ped_shirt), the
# hips (the trouser shell only up to the shirt's hem ring), the legs (ped_pants, without the ankle hems), the arms
# (the long sleeve's own arm loft — the fuller deltoid and forearm; the bare arm is the 0.84 copy the sleeves are
# cut to leave room for), the neck, cranium, ears, hands and eyelids (ped_skin), the smooth face shape 0 with its
# nose (ped_skin_f0) and the face's own detail — eyeballs, irises, pupils, brows, lashes, lips, nostrils and the
# mouth seam in their own shades (ped_mannequin_eye/iris/brow/lip) — and bare feet built below (the low shoe and
# the boot-sized sole slab read as footwear). The copies keep the source points and skin weights, so the mannequin
# takes every pose the ped does, and PedWears draws it alone: kPedMannequin hides every other ped part.
MANNEQUIN = MATERIALS.index("ped_mannequin")
MANNEQUIN_EYE = MATERIALS.index("ped_mannequin_eye")
MANNEQUIN_IRIS = MATERIALS.index("ped_mannequin_iris")
MANNEQUIN_BROW = MATERIALS.index("ped_mannequin_brow")
MANNEQUIN_LIP = MATERIALS.index("ped_mannequin_lip")
MANNEQUIN_FACE0 = MATERIALS.index("ped_skin_f0")
MANNEQUIN_COLOURS = {EYE: MANNEQUIN_EYE, IRIS: MANNEQUIN_IRIS, PUPIL: MANNEQUIN_IRIS, HAIR: MANNEQUIN_BROW,
                     MATERIALS.index("ped_lip_f0"): MANNEQUIN_LIP, MATERIALS.index("ped_seam_f0"): MANNEQUIN_LIP}
MANNEQUIN_PARTS = {SHIRT, PANTS, SKIN, MANNEQUIN_FACE0, EYE, IRIS, PUPIL, HAIR,
                   MATERIALS.index("ped_lip_f0"), MATERIALS.index("ped_seam_f0")}
# The mannequin has no waistband: its hips are the trouser shell only up to the shirt's hem ring (pelvis + 0.012).
# Above that row the shell's waistband rim (the belt band, 2.4 mm proud of the shirt) is left out of the copy and
# the shirt's own hem ring is moved out onto the hip ring the shell ended at, so the body tapers from the hips to
# the waist in one smooth surface — no belt, no rim, no rolled edge.
MANNEQUIN_WAIST_Y = pelvis[1] + 0.012
# Slimmer hips and legs than the clothes' shells: the trouser shell wraps the thighs with a 1.7 mm margin on a 0.94
# depth, and the thigh tops carry it out to 0.051 half width against the 0.0475 chest. The mannequin scales its
# lower body horizontally about the centre line — 1.0 at the waist ring, down to MANNEQUIN_SLIM a few millimetres
# under it — so the hips sit inside the chest (0.042 half width against the 0.046 chest, 0.048 before).
MANNEQUIN_SLIM = 0.86
def _mannequin_slim(y):
    t = (MANNEQUIN_WAIST_Y - y) / 0.006
    t = 0.0 if t < 0.0 else (1.0 if t > 1.0 else t)
    t = t * t * (3.0 - 2.0 * t)
    return 1.0 - (1.0 - MANNEQUIN_SLIM) * t


def _mannequin_leg(y):
    """The leg's own extra pull-in at its top: the thigh loft's top ring is the widest point of the trouser shell and
    its tube pokes a fraction of a millimetre through the hip shell at the side (the shell samples 14 angles, the leg
    10); the bare leg is drawn 4.5 % slimmer over its top 25 mm so the hip stays a clean surface."""
    if y <= THIGH_TOP_Y - 0.025:
        return 1.0
    t = min(1.0, (y - (THIGH_TOP_Y - 0.025)) / 0.025)
    t = t * t * (3.0 - 2.0 * t)
    return 1.0 - 0.045 * t


_mannequin_copy = {}  # source BMVert -> the mannequin's own copy (seam_normals reads it for the head seam)
bm.normal_update()
for _f in bm.faces:
    if _f in SLEEVE_ARM_FACES:
        _kfun = None
    elif _f in HEM_FACES:
        continue
    elif _f in TROUSER_FACES:
        if max(_v.co.z for _v in _f.verts) > MANNEQUIN_WAIST_Y + 1e-5:
            continue  # the waistband rows
        _kfun = _mannequin_slim
    elif _f.material_index in MANNEQUIN_PARTS:
        _kfun = (lambda _y: _mannequin_slim(_y) * _mannequin_leg(_y)) if _f.material_index == PANTS else None
    else:
        continue
    _vs = []
    for _v in _f.verts:
        _nv = _mannequin_copy.get(_v)
        if _nv is None:
            _nv = bm.verts.new(_v.co)
            if _kfun is not None:
                _k = _kfun(_v.co.z)
                _nv.co.x *= _k
                _nv.co.y *= _k  # Blender y is the negated front-back axis (z), scaled with x
            vert_weights[_nv] = vert_weights[_v]
            _mannequin_copy[_v] = _nv
        _vs.append(_nv)
    _nf = bm.faces.new(_vs)
    _nf.material_index = MANNEQUIN_COLOURS.get(_f.material_index, MANNEQUIN)
    _nf.smooth = _f.smooth
    _nf.normal_update()
    if _nf.normal.dot(_f.normal) < 0.0:
        _nf.normal_flip()
# The shirt hem ring (the shirt loft's first row) onto the hips ring — the trouser shell's last kept row at the same
# height, point for point: a shirt hem vertex at parameter angle a lands on the shell's vertex at -a, because the
# shell samples its ellipse in parameter space (trouser_section) and the shirt loft samples its own in angle space.
# The hem takes the hips' weights too, so it bends with the legs exactly as the shell row it meets does.
_hem_hx, _hem_hz = SHIRT_PROFILE[0][1] * girth, SHIRT_PROFILE[0][2] * girth
for _v, _nv in _mannequin_copy.items():
    if abs(_v.co.z - MANNEQUIN_WAIST_Y) >= 1e-5:
        continue
    _mz = -_v.co.y  # game z of the source point (Blender y is the negated front-back axis)
    if math.hypot(_v.co.x / _hem_hx, _mz / _hem_hz) >= 1.05:
        continue  # the hips ring of the trouser shell copy, already on the hip ring
    _a = math.atan2(-_v.co.x / _hem_hx, -_mz / _hem_hz)
    _target = trouser_section(-_a, MANNEQUIN_WAIST_Y, 1.0)
    _nv.co = to_blender(_target)
    vert_weights[_nv] = trouser_bone(_target)

# The mannequin's bare feet: a loft along the foot from the rounded heel to the toes with its underside on the
# ground plane (the ground_lift below lifts the whole model onto y = 0), the instep high enough to swallow the
# leg's open bottom ring, and five rounded tips across the front, the big toe inboard and longest.
_MQ_GROUND = -float(spec.get("ground_lift", 0.0))
for side, sign in ((".L", 1.0), (".R", -1.0)):
    _fx = p("Foot" + side)[0] * MANNEQUIN_SLIM
    _foot, _toe = "Foot" + side, "Toe" + side
    _stations = (
        (0.0130, 0.0080, 0.0070, _foot),
        (0.0100, 0.0155, 0.0098, _foot),
        (0.0040, 0.0172, 0.0108, _foot),
        (-0.0030, 0.0172, 0.0112, _foot),
        (-0.0100, 0.0145, 0.0114, _foot),
        (-0.0200, 0.0100, 0.0112, {_foot: 0.75, _toe: 0.25}),
        (-0.0300, 0.0070, 0.0124, {_foot: 0.35, _toe: 0.65}),
        (-0.0405, 0.0040, 0.0118, {_foot: 0.10, _toe: 0.90}),
        (-0.0470, 0.0010, 0.0095, _toe),
    )
    # A horizontal loft's ring plane is (x, y): `radius` is the ring's half height, `width` scales x (the half
    # width / that height) — the same reading the shoe's own loft gave (there sy scaled only the tilt).
    loft([(Vector((_fx, 0.5 * (top + _MQ_GROUND), z)), 0.5 * (top - _MQ_GROUND), hw / (0.5 * (top - _MQ_GROUND)),
           1.0, bone) for z, top, hw, bone in _stations], MANNEQUIN, _foot, sides=14, cap=True)
    for _d, _r, _tz in ((-0.0070, 0.0046, -0.0488), (-0.0016, 0.0037, -0.0508), (0.0026, 0.0034, -0.0502),
                        (0.0064, 0.0031, -0.0482), (0.0096, 0.0027, -0.0446)):
        sphere((_fx + sign * _d, _MQ_GROUND + _r, _tz), _r, MANNEQUIN, _toe, rings=5, sides=10,
               scale=(1.0, 1.0, 1.45))


def _mannequin_arm_ring(y, side, sign):
    """(centre x, radius) of the mannequin arm's ring at height y: the long sleeve's arm loft — the deltoid arc
    from the shoulder shelf down, then the straight arm — read between its rings (the armpit webbing below quotes
    the arm it has to meet)."""
    sh = p("UpperArm" + side)
    el = p("ForeArm" + side)
    wr = p("Hand" + side)
    arc = (0.12, 0.23, 0.34, 0.45, 0.56, 0.67, 0.78, 0.89, 1.0)
    drop = max(0.0, sh[1] - (SHIRT_PROFILE[-1][0] - 0.0006) + 0.0145 * arc[0] * 1.07 * girth)
    rings = []
    n = len(arc)
    for i in range(n - 1):
        th = math.radians(90.0 * (1.0 - i / (n - 1.0)))
        rings.append((sh[1] - drop - 0.018 * (1.0 - math.sin(th)),
                      sh[0] - sign * 0.018 * (1.0 - math.cos(th)), 0.0145 * arc[i] * girth))
    rings.append((sh[1] - drop - 0.018, sh[0], 0.0145 * girth))
    rings.append((el[1] + 0.014, el[0], 0.0132 * girth))
    rings.append((el[1], el[0], 0.0118 * girth))
    rings.append((0.5 * (el[1] + wr[1]), 0.5 * (el[0] + wr[0]), 0.0108 * girth))
    rings.append((wr[1], wr[0], 0.0088 * girth))
    if y >= rings[0][0]:
        return rings[0][1], rings[0][2]
    for (y0, x0, r0), (y1, x1, r1) in zip(rings, rings[1:]):
        if y >= y1:
            t = (y - y0) / (y1 - y0)
            return x0 + (x1 - x0) * t, r0 + (r1 - r0) * t
    return rings[-1][1], rings[-1][2]


# The armpit webbing: the sleeve's arm takes off from the shoulder shelf over the shirt (the deltoid is the sleeve's
# own shell, built to clear it), so between the arm's inner side and the shirt's flank there is an open slit from
# just under the shoulder (2.3 mm at the deltoid's thin part) down the chest. A body has skin there: a vertical
# fillet filling the gap from the shoulder down to the armpit fold, a hair narrower than the gap so its sides sink
# into the shirts and the arm, weighted from the torso to the arm across its width. Its stations stop where the
# gap grows past 3 mm (the arm hangs free from there down).
for side, sign in ((".L", 1.0), (".R", -1.0)):
    _mq_sides = 10
    _mq_rings = []
    # the arm's top ring (the same drop the deltoid above uses), the rows 0.7 mm .. 33.7 mm under it
    _mq_top = p("UpperArm" + side)[1] - max(0.0, p("UpperArm" + side)[1] - (SHIRT_PROFILE[-1][0] - 0.0006) +
                                             0.0145 * 0.12 * 1.07 * girth)
    for _y in tuple(_mq_top - _d for _d in (0.0007, 0.0042, 0.0087, 0.0137, 0.0187, 0.0237, 0.0287, 0.0337)):
        _arm_x, _arm_r = _mannequin_arm_ring(_y, side, sign)
        _tx, _tz = torso_section(_y)[0] * girth, torso_section(_y)[1] * girth
        _ax, _az = abs(_arm_x), 0.92 * _arm_r
        _rz = 0.006
        _pts, _vs = [], []
        for _i in range(_mq_sides):
            _a = 2.0 * math.pi * _i / _mq_sides
            _pz = math.sin(_a) * _rz
            # the torso's and the arm's own surfaces at this height and depth: the fillet follows both, so its
            # front and back edges sink into the two surfaces instead of standing proud of the torso's curved side.
            _x_t = _tx * math.sqrt(max(0.0, 1.0 - (_pz / _tz) ** 2))
            _x_a = _ax - _arm_r * math.sqrt(max(0.0, 1.0 - (_pz / _az) ** 2))
            _gap = _x_a - _x_t
            _xl = 0.5 * (_x_t + _x_a) + math.cos(_a) * (0.5 * _gap + 0.0015)
            _pt = Vector((sign * _xl, _y, _pz))
            _pts.append(_pt)
            _u = 0.0 if _gap <= 1e-5 else (_xl - _x_t) / _gap
            _u = 0.0 if _u < 0.0 else (1.0 if _u > 1.0 else _u)
            _w = {}
            for _name, _wt in torso_weights(_y).items():
                _w[_name] = _w.get(_name, 0.0) + _wt * (1.0 - _u)
            for _name, _wt in arm_weights(side)(_y).items():
                _w[_name] = _w.get(_name, 0.0) + _wt * _u
            _vs.append(vert(_pt, _w))
        _mq_rings.append((_pts, _vs, Vector((sign * 0.5 * (_tx + _ax), _y, 0.0))))
    for _i in range(len(_mq_rings) - 1):
        for _k in range(_mq_sides):
            _j = (_k + 1) % _mq_sides
            _q = [_mq_rings[_i][1][_k], _mq_rings[_i][1][_j], _mq_rings[_i + 1][1][_j], _mq_rings[_i + 1][1][_k]]
            _c = (_mq_rings[_i][0][_k] + _mq_rings[_i][0][_j] + _mq_rings[_i + 1][0][_j] +
                  _mq_rings[_i + 1][0][_k]) * 0.25
            face(_q, MANNEQUIN, _c - Vector((_c.x, _c.y, 0.0)))
    for _end, _sign in ((0, 1.0), (len(_mq_rings) - 1, -1.0)):
        _pts, _vs, _mid = _mq_rings[_end]
        _cv = vert(_mid, vert_weights[_vs[0]])
        for _k in range(_mq_sides):
            _j = (_k + 1) % _mq_sides
            face([_cv, _vs[_k], _vs[_j]], MANNEQUIN, Vector((0.0, _sign, 0.0)))

# ---- the uv layer: the pedestrian detail textures ---------------------------------------------------------------
# The skin pores, cloth weave, hair strands and leather grain are the renderer's own tiling tiles
# (tools/atlas/detail_textures.py -> assets/atlases/ped_skin.rgba, ped_cloth.rgba, ped_hair.rgba, ped_leather.rgba),
# bound per material slot by models3d_draw.cpp (PedDetail). The model carries the uv that addresses them: every face
# is planar-projected from its own dominant normal axis at one texel density (UV_DENSITY tiles per metre), so the
# grain is the same size on the shirt, the face and the trousers and nothing is stretched. The sampler repeats
# (GL_REPEAT), so a face crossing a tile edge shows no seam.
UV_DENSITY = 16.0
HAIR_UV = set(i for i, name in enumerate(MATERIALS) if name.startswith("ped_hair"))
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
    _uv_of[_v] = (_u * UV_DENSITY, _v2 * UV_DENSITY)
for _face in bm.faces:
    for _loop in _face.loops:
        _loop[uv_layer].uv = _uv_of[_loop.vert]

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
    # The mannequin's head is the same cranium and face 0 copied into one material (the mannequin layer above): its
    # seam ring gets the same shared normal, or the copies crease along it.
    for k, b in enumerate(CRANIUM_SEAM):
        ring = {c for c in (_mannequin_copy.get(b), _mannequin_copy.get(SEAM_RINGS[0][k])) if c is not None}
        n = Vector((0.0, 0.0, 0.0))
        for v in ring:
            n += v.normal
        if n.length > 1e-9:
            n.normalize()
            for v in ring:
                out[v.index] = tuple(n)
    # The mannequin's waist ring: the hips copy's last row and the shirt hem copy that was moved onto it coincide
    # point for point (two rings, two vertex sets), so each point takes the mean normal of both, as above. The
    # vertices are already lifted to the ground plane here (ground_lift, below the build above), hence the offset.
    waist_groups = {}
    for f in bm.faces:
        if f.material_index != MANNEQUIN:
            continue
        for v in f.verts:
            if abs(v.co.z - (MANNEQUIN_WAIST_Y + ground_lift)) < 1e-5:
                waist_groups.setdefault((round(v.co.x, 5), round(v.co.y, 5)), []).append(v)
    for group in waist_groups.values():
        n = Vector((0.0, 0.0, 0.0))
        for v in group:
            n += v.normal
        if n.length > 1e-9:
            n.normalize()
            for v in group:
                out[v.index] = tuple(n)
    return out


seam_vertex_normals = seam_normals()
weights_of = [vert_weights[v] for v in bm.verts]
me = bpy.data.meshes.new("Ped")
bm.to_mesh(me)
bm.free()
if seam_vertex_normals:
    me.normals_split_custom_set([seam_vertex_normals.get(loop.vertex_index, (0.0, 0.0, 0.0))
                                 for loop in me.loops])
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
    eb.head = to_blender(p(name)) + Vector((0.0, 0.0, ground_lift))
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
                          export_apply=True, export_animations=False)
print("built %s -> %s (build %d, %d faces)" % (spec_path, glb_out, build, len(me.polygons)))
