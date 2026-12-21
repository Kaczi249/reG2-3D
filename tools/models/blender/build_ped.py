# Builds a pedestrian in Blender from the spec `tools/peds.py --dump-spec` writes.
#
#   blender -b --factory-startup --python tools/blender/build_ped.py -- <ped_spec.json> <out.glb> [build 0|1|2]
#
# The body is lofted torso and limbs, a head with jaw, ears and a hair cap, hands with a thumb, feet with a toe —
# assembled here in bmesh from the spec's rest pose. The body lofts quote their own silhouette (half width and half
# depth per ring, see `body()`), so the torso is narrower than the arms that hang beside it: `tools/peds.py` builds
# its own, older body for measuring only. Blender also builds the rig: an armature with the 27 bones the renderer's
# walk and jump cycles address by name, vertex groups with weights blended across each joint (so the limbs bend
# instead of breaking at the seams), and the GLB export that carries the skin.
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
             "ped_lip", "ped_iris", "ped_buckle", "ped_sole"] + ["ped_hair_%d" % i for i in range(9)] + \
            ["ped_beard_%d" % i for i in range(4)] + \
            ["ped_skin_f%d" % i for i in range(3)] + ["ped_lip_f%d" % i for i in range(3)] + \
            ["ped_sleeve_long", "ped_sleeve_short", "ped_skin_arm", "ped_vest", "ped_vest_pouch",
             "ped_vest_strap", "ped_belt", "ped_pouch", "ped_holster", "ped_gloves", "ped_shoes_low",
             "ped_shoes_boot", "ped_pants_pocket"]
SHIRT, PANTS, SKIN, HAIR, SHOES, SLEEVE, EYE, LIP, IRIS, BUCKLE, SOLE = range(11)
(HAIR_SHORT, HAIR_LONG, HAIR_CAP, HAIR_BUZZ, HAIR_AFRO, HAIR_TAIL, HAIR_MOHAWK, HAIR_BEANIE,
 HAIR_MOP) = range(11, 20)
BEARD_NONE, BEARD_MOUSTACHE, BEARD_GOATEE, BEARD_FULL = range(20, 24)
# The clothing layers: each garment is its own material so the renderer draws only the ones a look's outfit names
# (models3d_draw.cpp, kPedShortSleeves / kPedVest / ... — read from port/src/ped_looks.hpp). The layer rule keys on
# the name, so `ped_sleeve_long` / `ped_sleeve_short` / `ped_skin_arm` all take the sleeve's or the skin's colour.
SLEEVE_LONG = MATERIALS.index("ped_sleeve_long")
SLEEVE_SHORT = MATERIALS.index("ped_sleeve_short")
SKIN_ARM = MATERIALS.index("ped_skin_arm")
VEST = MATERIALS.index("ped_vest")
VEST_POUCH = MATERIALS.index("ped_vest_pouch")
VEST_STRAP = MATERIALS.index("ped_vest_strap")
BELT = MATERIALS.index("ped_belt")
POUCH = MATERIALS.index("ped_pouch")
HOLSTER = MATERIALS.index("ped_holster")
GLOVES = MATERIALS.index("ped_gloves")
SHOES_LOW = MATERIALS.index("ped_shoes_low")
SHOES_BOOT = MATERIALS.index("ped_shoes_boot")
PANTS_POCKET = MATERIALS.index("ped_pants_pocket")
# ped_lip, ped_iris and ped_sole are shades of the skin, hair and shoe the pedestrian is wearing (the renderer
# derives them, models3d_draw.cpp); these are the stand-ins for the file and for tools/modelsheet.py. The buckle is
# brass on everybody. The garments' stand-ins are the hero render's palette (docs-3d/reference/hero-3d-target.png).
MATERIAL_BASE = {"ped_eye": (0.84, 0.84, 0.80),
                 "ped_lip": (0.42, 0.22, 0.20),
                 "ped_iris": (0.22, 0.15, 0.10),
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
                 **{"ped_hair_%d" % i: (0.16, 0.11, 0.08) for i in range(9)},
                 **{"ped_beard_%d" % i: (0.16, 0.11, 0.08) for i in range(4)}}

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


bm = bmesh.new()
vert_weights = []  # one {bone: weight} per vertex, in creation order: the skin the GLB carries
for name in MATERIALS:
    mat = bpy.data.materials.new(name)
    r, g, b = MATERIAL_BASE.get(name, (0.8, 0.8, 0.8))
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (r, g, b, 1.0)
        bsdf.inputs["Metallic"].default_value = 0.0
        bsdf.inputs["Roughness"].default_value = 0.75
    mat.diffuse_color = (r, g, b, 1.0)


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
    v = bm.verts.new(to_blender(point))
    vert_weights.append(weights)
    return v


def face(verts, material, outward, smooth=True):
    """One face, wound so its normal points along `outward` (game axes)."""
    f = bm.faces.new(verts)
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
        return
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
    for i in range(count - 1):
        mid = (Vector(profiles[i][0]) + Vector(profiles[i + 1][0])) * 0.5
        for s in range(sides):
            j = (s + 1) % sides
            quad = [rings[i][1][s], rings[i][1][j], rings[i + 1][1][j], rings[i + 1][1][s]]
            pts = [rings[i][0][s], rings[i][0][j], rings[i + 1][0][j], rings[i + 1][0][s]]
            centre = (pts[0] + pts[1] + pts[2] + pts[3]) * 0.25
            face(quad, material, centre - mid)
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
                face([centre, vs[s], vs[j]], material, outward)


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


def box(centre, size, material, bone, tilt=0.0):
    """An axis-aligned slab, or one turned `tilt` radians about the vertical through its centre (a shirt collar
    point lying against the chest is not square to it)."""
    cx, cy, cz = centre
    hx, hy, hz = size[0] / 2.0, size[1] / 2.0, size[2] / 2.0
    corners = [
        Vector((cx - hx, cy - hy, cz - hz)), Vector((cx + hx, cy - hy, cz - hz)),
        Vector((cx + hx, cy + hy, cz - hz)), Vector((cx - hx, cy + hy, cz - hz)),
        Vector((cx - hx, cy - hy, cz + hz)), Vector((cx + hx, cy - hy, cz + hz)),
        Vector((cx + hx, cy + hy, cz + hz)), Vector((cx - hx, cy + hy, cz + hz)),
    ]
    sides = [
        ((0, 1, 2, 3), (0, 0, -1)), ((5, 4, 7, 6), (0, 0, 1)),
        ((4, 0, 3, 7), (-1, 0, 0)), ((1, 5, 6, 2), (1, 0, 0)),
        ((3, 2, 6, 7), (0, 1, 0)), ((4, 5, 1, 0), (0, -1, 0)),
    ]
    if tilt:
        cos_t, sin_t = math.cos(tilt), math.sin(tilt)
        turned = []
        for corner in corners:
            dx, dz = corner.x - cx, corner.z - cz
            turned.append(Vector((cx + dx * cos_t - dz * sin_t, corner.y, cz + dx * sin_t + dz * cos_t)))
        corners = turned
        sides = [(quad, (normal[0] * cos_t - normal[2] * sin_t, normal[1],
                         normal[0] * sin_t + normal[2] * cos_t)) for quad, normal in sides]
    for quad, normal in sides:
        vs = [vert(corners[i], bone) for i in quad]
        face(vs, material, Vector(normal), smooth=False)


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
# The torso is a man's, not a sack: the chest is the widest ring of the body (a shoulder's breadth, 0.109 of a
# height of 0.422 against a head 0.061 wide), the waist pinches in under it and the hips carry the legs. A chest no
# wider than the hips made every pedestrian (the player included) read as a block with a head on it — the "slob" the player
# was called; the arms hang at x = 0.062, so the chest can come out to 0.0545 and still leave them clear.
body([
    (0.0440, pelvis[1] - 0.005, 0.0365),
    (0.0422, pelvis[1] + 0.018, 0.0348),
    (0.0412, waist, 0.0338),
], SHIRT, torso_weights, cap=False)
body([
    (0.0412, waist - 0.008, 0.0338),
    (0.0482, waist + 0.014, 0.0378),
], SHIRT, torso_weights, cap=False)
body([
    (0.0482, waist + 0.014, 0.0378),
    (0.0512, torso[1] + 0.026, 0.0391),
], SHIRT, torso_weights, cap=False)
body([
    (0.0512, torso[1] + 0.026, 0.0391),
    (0.0545, torso[1] + 0.042, 0.0405),
    (0.0500, torso[1] + 0.062, 0.0368),
    (0.0352, torso[1] + 0.072, 0.0270),
], SHIRT, torso_weights, cap=(False, True))
body([
    (0.0402, pelvis[1] - 0.045, 0.0340),
    (0.0484, pelvis[1] - 0.010, 0.0400),
    (0.0452, pelvis[1] + 0.022, 0.0372),
], PANTS, torso_weights)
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
# The same from the cheekbones up in every shape: the nine hair styles and the four beards quote the skull with
# skull_at(), and the hairline runs at the temples (-0.012), so anything above that must be common to all of them.
CRANIUM = [
    (-0.0120, 0.70, 0.80, -0.13),   # below the cheekbones, at the hairline
    (-0.0070, 0.76, 0.88, -0.06),   # cheekbones
    (-0.0020, 0.78, 0.915, -0.03),  # under the eyes
    (+0.0030, 0.80, 0.95, 0.00),    # eye line, the temples
    (+0.0080, 0.79, 0.945, 0.01),   # brow
    (+0.0125, 0.78, 0.94, 0.02),    # forehead
    (+0.0215, 0.72, 0.87, 0.04),    # upper forehead
    (+0.0280, 0.56, 0.68, 0.05),    # crown
    (+0.0325, 0.30, 0.37, 0.05),    # top
]
# Three faces: the jaw, the chin, the nose and the mouth differ, the cranium above does not.
# (rings, nose profiles, nose width, nostril, mouth half width); nose rings are (height, z centre, radius) in
# skull radii, from the root under the brow to the base between the nostrils.
FACE_SHAPES = [
    # 0 — an oval face: a soft jaw, a medium chin, a straight nose
    ([(-0.0305, 0.24, 0.27, -0.40),   # under the chin
      (-0.0260, 0.42, 0.49, -0.35),   # chin
      (-0.0215, 0.54, 0.61, -0.28),   # lower jaw
      (-0.0170, 0.64, 0.70, -0.20),   # jaw, at the mouth
      (-0.0145, 0.68, 0.77, -0.16)],  # cheek, under the hairline
     [(+0.0080, -0.900, 0.040),
      (+0.0025, -0.920, 0.055),
      (-0.0025, -0.940, 0.070),
      (-0.0060, -0.958, 0.088),
      (-0.0085, -0.962, 0.100),
      (-0.0105, -0.935, 0.108)], 1.58, (0.060, -0.0108, -0.985), 0.34),
    # 1 — a square face: a wide flat jaw and chin, a wider and shorter nose, a wider mouth
    ([(-0.0295, 0.38, 0.32, -0.37),
      (-0.0250, 0.56, 0.52, -0.31),
      (-0.0212, 0.68, 0.63, -0.25),
      (-0.0170, 0.73, 0.72, -0.18),
      (-0.0145, 0.75, 0.78, -0.15)],
     [(+0.0078, -0.898, 0.043),
      (+0.0022, -0.916, 0.058),
      (-0.0022, -0.934, 0.074),
      (-0.0052, -0.948, 0.092),
      (-0.0075, -0.951, 0.104),
      (-0.0098, -0.925, 0.112)], 1.75, (0.066, -0.0100, -0.975), 0.40),
    # 2 — a long narrow face: a longer chin, a narrower jaw, a long narrow nose, a small mouth
    ([(-0.0325, 0.20, 0.26, -0.46),
      (-0.0272, 0.36, 0.46, -0.39),
      (-0.0225, 0.48, 0.58, -0.30),
      (-0.0170, 0.58, 0.68, -0.22),
      (-0.0145, 0.63, 0.76, -0.18)],
     [(+0.0082, -0.902, 0.038),
      (+0.0028, -0.924, 0.052),
      (-0.0028, -0.948, 0.066),
      (-0.0068, -0.970, 0.082),
      (-0.0098, -0.975, 0.092),
      (-0.0118, -0.945, 0.100)], 1.38, (0.054, -0.0120, -0.995), 0.29),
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
    """The widest of the three faces at height y: the hair and the beards are shared by all of them, so they have to
    clear the widest jaw and not only the one this ped happens to wear."""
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
    brow = g(Y, 0.38, 0.16) * g(X, 0.0, 0.30) * front
    dz -= 0.040 * brow
    for side in (1.0, -1.0):
        socket = g(X, side * 0.33, 0.16) * g(Y, 0.13, 0.22) * front
        dz += 0.070 * socket
        cheek = g(X, side * 0.52, 0.20) * g(Y, -0.18, 0.14) * front
        dz -= 0.020 * cheek
        dx += side * 0.018 * cheek
        hollow = g(X, side * 0.42, 0.18) * g(Y, -0.43, 0.16) * front
        dz += 0.016 * hollow
    muzzle = g(Y, -0.61, 0.18) * g(X, 0.0, 0.26) * front
    dz -= 0.028 * muzzle
    chin = g(Y, -0.85, 0.15) * g(X, 0.0, 0.22) * front
    dz -= 0.032 * chin
    return dx * s, dz * s


def skull_front(x, y_rel, rings=None):
    """The sculpted skin's front z at (x, height above the head joint): the ring section plus sculpt_offset()."""
    hx, hz, zc = skull_at(y_rel, rings)
    t = max(-1.0, min(1.0, x / max(hx, 1e-9)))
    a = math.asin(t)
    z = zc - hz * math.sqrt(max(0.0, 1.0 - t * t))
    _dx, dz = sculpt_offset(x, y_rel, a)
    return z + dz


def skull_front_widest(x, y_rel):
    """The forward-most sculpted face surface among the three shapes at (x, y): shared beards and brows sit
    outside it."""
    values = []
    for shape in FACE_SHAPES:
        table = shape[0] + CRANIUM
        hx, _hz, _zc = skull_at(y_rel, table)
        if abs(x) <= hx:
            values.append(skull_front(x, y_rel, table))
    if values:
        return min(values)
    hx, hz, zc = skull_at_widest(y_rel)
    t = 1.0 if x >= 0.0 else -1.0
    return zc - hz * math.sqrt(max(0.0, 1.0 - t * t))


def head_shell(rings, material, bone, sides=24):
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
    for end, sign in ((0, -1.0), (len(rings) - 1, 1.0)):
        y, _hx, _hz, zc = rings[end]
        centre = vert(Vector((0.0, y, zc)), bone)
        vs = ring_vs[end]
        for k in range(sides):
            j = (k + 1) % sides
            face([centre, vs[k], vs[j]], material, Vector((0.0, sign, 0.0)))


def nose_shell(profiles, material, bone, nose_w, sides=12, depth=0.82):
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
    rings, nose, nose_w, nostril, mouth_w = shape
    table = rings + CRANIUM
    head_shell([(h0 + y, hx * s, hz * s, zc * s) for y, hx, hz, zc in table], skin, "Head")

    def at_face(xs, y_rel, inset=0.0):
        """A point on this face's skin at x = xs * s, `inset` * s in front of the surface."""
        x = xs * s
        return Vector((x, h0 + y_rel, skull_front(x, y_rel, table) - inset * s))

    # The nose: a tapered ridge from the root under the brow through the bridge to a rounded tip and a base between
    # the nostrils; the wing spheres give it alae, so it is a nose and not a stick on a flat cheek.
    nose_shell(nose, skin, "Head", nose_w)
    for side in (1.0, -1.0):
        sphere((side * (nostril[0] + 0.045) * s, h0 + nostril[1] + 0.0015, nostril[2] * s + 0.028 * s),
               0.047 * s, skin, "Head", rings=4, sides=8, scale=(0.88, 0.80, 0.96))
        sphere((side * nostril[0] * s, h0 + nostril[1], nostril[2] * s), 0.030 * s, lip, "Head", rings=3,
               sides=8, scale=(1.0, 0.55, 0.85))

    # The mouth: two curved lips over a dark seam, all five columns following the sculpted muzzle so the corners
    # wrap round the jaw instead of floating off a flat plane. Lip half-height is the ring radius in s (the loft's
    # depth flattens the cross-section in z), so a lip is ~17-20 % of the mouth width tall, not a thin stick; the
    # upper lip dips at the cupid's bow and the lower is fuller in the middle.
    def lip_loft(y_rel, peak, factors, inset, depth):
        xs = [-mouth_w, -0.55 * mouth_w, 0.0, 0.55 * mouth_w, mouth_w]
        loft([(at_face(x, y_rel, inset), peak * k * s) for x, k in zip(xs, factors)], lip, "Head",
             sides=10, depth=depth, cap=False)

    lip_loft(-0.0160, 0.16 * mouth_w, (0.35, 0.95, 0.82, 0.95, 0.35), 0.002, 0.24)
    lip_loft(-0.0210, 0.19 * mouth_w, (0.32, 0.92, 1.05, 0.92, 0.32), 0.003, 0.24)
    seam_xs = [-0.92 * mouth_w, -0.45 * mouth_w, 0.0, 0.45 * mouth_w, 0.92 * mouth_w]
    loft([(at_face(x, -0.0185, 0.002), 0.030 * mouth_w * s) for x in seam_xs], HAIR, "Head", sides=6,
         depth=0.60, cap=False)


for shape_index, shape in enumerate(FACE_SHAPES):
    build_face(shape, shape_index)

# The eyes: a white ball in the sculpted socket, an iris and a pupil on its front, lids above and below and a brow
# on the brow ridge. The ball's front is read back from the same sculpted surface so it stands ~1 mm proud of the
# socket floor instead of floating in front of a flat face; the lids leave an almond opening (~2/5 of the eyeball
# height) instead of a bead. Eyes, brows and ears are shared by the three shapes: they sit at the eye line, above
# everything the shapes disagree about.
eye_x = 0.33 * s
eye_y = h0 + 0.0040
eye_r = 0.185 * s
eye_z = skull_front(eye_x, 0.0040) + eye_r * 0.86 - 0.012 * s
for sx in (1.0, -1.0):
    ex = sx * eye_x
    sphere((ex, eye_y, eye_z), eye_r, EYE, "Head", rings=4, sides=12, scale=(1.02, 0.95, 0.86))
    sphere((ex, eye_y, eye_z - 0.132 * s), 0.088 * s, IRIS, "Head", rings=3, sides=8, scale=(1.0, 1.0, 0.45))
    sphere((ex, eye_y, eye_z - 0.160 * s), 0.042 * s, HAIR, "Head", rings=3, sides=6, scale=(1.0, 1.0, 0.45))
    sphere((ex, eye_y + 0.135 * s, eye_z + 0.016 * s), 0.205 * s, SKIN, "Head", rings=5, sides=12,
           scale=(1.08, 0.40, 0.86))
    sphere((ex, eye_y - 0.145 * s, eye_z + 0.008 * s), 0.185 * s, SKIN, "Head", rings=5, sides=12,
           scale=(1.04, 0.28, 0.82))
    loft([
        (Vector((sx * 0.14 * s, h0 + 0.0092, skull_front(sx * 0.14 * s, 0.0092) - 0.007 * s)), 0.040 * s),
        (Vector((sx * 0.34 * s, h0 + 0.0118, skull_front(sx * 0.34 * s, 0.0118) - 0.007 * s)), 0.050 * s),
        (Vector((sx * 0.55 * s, h0 + 0.0096, skull_front(sx * 0.55 * s, 0.0096) - 0.004 * s)), 0.032 * s),
    ], HAIR, "Head", sides=6, depth=0.55)

# The ears: flattened against the sides of the head and a couple of millimetres proud of it, tall enough to read
# as an ear under the hair instead of a shard.
for sx in (1.0, -1.0):
    sphere((sx * 0.795 * s, h0 - 0.0010, 0.008 * s), 0.188 * s, SKIN, "Head", rings=5, sides=10,
           scale=(0.32, 1.12, 0.58))

# ---- the hair ---------------------------------------------------------------------------------------------------
# The hair is a hood over the head, not a cap on top of it: the skin shell is the whole skull, so a second shell that
# covered only its crown left the back of the head bare — from behind a pedestrian had a smooth patch of skin where
# the hair should be. Each hood ring is the skull's own section at that height (skull_at) scaled by a factor, so the
# hair hugs the head whatever the head is shaped like, and `t0` per ring is the hairline: the rings at the nape and
# the temples leave the face open, the ones above the brow come round over the forehead.
# Nine cuts, one material each (ped_hair_0..8): the renderer draws only the one an instance wears, so a street is
# not nine identical heads. The colour comes from the pedestrian's own sprite palette (PedSlot reads "ped_hair" in
# the name), so the style is geometry and the shade stays the art's.
def hair_ring(y, k, out=0.0005):
    """A hood ring at height y above the head joint: the skull's section there, k times over and `out` metres more.
    The widest of the three faces, so a hood clears the square jaw as well as the narrow one."""
    hx, hz, zc = skull_at_widest(y)
    return (h0 + y, hx * k + out, hz * k + out, zc)


# 0 — a short crop: a tight hood whose hairline runs behind the ears and across the forehead above the brows. This
# is the cut the player wears.
hood([
    hair_ring(-0.0120, 1.03),
    hair_ring(-0.0050, 1.05),
    hair_ring(+0.0020, 1.07),
    hair_ring(+0.0110, 1.07),
    hair_ring(+0.0210, 1.09),
    hair_ring(+0.0290, 1.14),
    hair_ring(+0.0350, 1.22),
], HAIR_SHORT, "Head", t0=[1.95, 1.60, 1.20, 0.95, 0.55, 0.0, 0.0])

# 1 — long: a full hood down past the ears and a mass of hair over the nape.
hood([
    hair_ring(-0.0340, 1.06),
    hair_ring(-0.0200, 1.16),
    hair_ring(-0.0080, 1.20),
    hair_ring(+0.0030, 1.18),
    hair_ring(+0.0140, 1.13),
    hair_ring(+0.0260, 1.12),
    hair_ring(+0.0350, 1.20),
], HAIR_LONG, "Head", t0=[0.60, 0.62, 0.70, 0.88, 0.90, 0.45, 0.0])
loft([
    (Vector((0.0, h0 - 0.0040, 0.88 * s)), 0.58 * s),
    (Vector((0.0, h0 - 0.0200, 0.94 * s)), 0.60 * s),
    (Vector((0.0, h0 - 0.0380, 0.86 * s)), 0.46 * s),
], HAIR_LONG, "Head", sides=12, width=1.20, depth=0.55)

# 2 — a flat cap with a peak.
hood([
    hair_ring(-0.0080, 1.05),
    hair_ring(-0.0020, 1.10),
    hair_ring(+0.0040, 1.14),
    hair_ring(+0.0140, 1.14),
    hair_ring(+0.0230, 1.14),
    hair_ring(+0.0310, 1.20),
    hair_ring(+0.0350, 1.26),
], HAIR_CAP, "Head", t0=[1.70, 1.40, 1.10, 0.56, 0.35, 0.0, 0.0])
box((0.0, h0 + 0.0190, -0.980 * s), (1.02 * s, 0.004, 0.024), HAIR_CAP, "Head")

# 3 — a buzz cut: the hood only a breath off the skull.
hood([
    hair_ring(-0.0110, 1.08),
    hair_ring(-0.0040, 1.09),
    hair_ring(+0.0030, 1.10),
    hair_ring(+0.0120, 1.10),
    hair_ring(+0.0210, 1.11),
    hair_ring(+0.0300, 1.15),
    hair_ring(+0.0345, 1.20),
], HAIR_BUZZ, "Head", t0=[1.95, 1.62, 1.24, 1.00, 0.55, 0.0, 0.0])

# 4 — an afro: the hood under a ball of hair.
hood([
    hair_ring(-0.0160, 1.06),
    hair_ring(-0.0090, 1.10),
    hair_ring(-0.0020, 1.12),
    hair_ring(+0.0090, 1.12),
    hair_ring(+0.0200, 1.12),
    hair_ring(+0.0290, 1.16),
    hair_ring(+0.0340, 1.22),
], HAIR_AFRO, "Head", t0=[1.70, 1.44, 1.20, 0.96, 0.55, 0.0, 0.0])
sphere((0.0, h0 + 0.0320, 0.010), 1.10 * s, HAIR_AFRO, "Head", rings=6, sides=12, scale=(1.00, 0.86, 1.10))

# 5 — a ponytail: the hood plus a tail tied at the back of the crown and falling to the nape.
hood([
    hair_ring(-0.0120, 1.03),
    hair_ring(-0.0050, 1.05),
    hair_ring(+0.0020, 1.07),
    hair_ring(+0.0110, 1.07),
    hair_ring(+0.0210, 1.09),
    hair_ring(+0.0290, 1.14),
    hair_ring(+0.0350, 1.22),
], HAIR_TAIL, "Head", t0=[1.95, 1.60, 1.20, 0.95, 0.55, 0.0, 0.0])
loft([
    (Vector((0.0, h0 + 0.0080, 0.92 * s)), 0.24 * s),
    (Vector((0.0, h0 - 0.0060, 1.10 * s)), 0.32 * s),
    (Vector((0.0, h0 - 0.0240, 1.12 * s)), 0.28 * s),
    (Vector((0.0, h0 - 0.0400, 1.04 * s)), 0.16 * s),
], HAIR_TAIL, "Head", sides=10)

# 6 — a mohawk: the sides stay skin (the skull shell), a crest runs from the hairline to the crown. Each slab stands
# on an ellipsoid that fits the skull's top, so the crest follows the head instead of cutting through it.
for crest_z, crest_h in ((-0.024, 0.010), (-0.015, 0.015), (-0.006, 0.019), (0.004, 0.020), (0.013, 0.018),
                         (0.022, 0.014)):
    crest_y = h0 + 0.002 + 0.031 * math.sqrt(max(0.0, 1.0 - (crest_z / 0.029) ** 2))
    box((0.0, crest_y + crest_h * 0.35, crest_z), (0.30 * s, crest_h, 0.010), HAIR_MOHAWK, "Head")

# 7 — a knitted watch cap: a closed dome from the brim up, and the sides and the back hanging below it. Two hoods,
# because a single arc cannot be closed across the forehead above the brim and open below it.
hood([
    hair_ring(+0.0160, 1.20),
    hair_ring(+0.0210, 1.22),
    hair_ring(+0.0270, 1.24),
    hair_ring(+0.0330, 1.28),
    hair_ring(+0.0375, 1.34),
], HAIR_BEANIE, "Head", t0=[0.0, 0.0, 0.0, 0.0, 0.0])
hood([
    hair_ring(-0.0215, 1.08),
    hair_ring(-0.0100, 1.15),
    hair_ring(+0.0010, 1.20),
    hair_ring(+0.0100, 1.22),
    hair_ring(+0.0175, 1.21),
], HAIR_BEANIE, "Head", t0=[1.02, 0.96, 0.86, 0.70, 0.50], crown=False)

# 8 — a mop: a heavy hood that reaches the ears at the sides and hangs over the forehead as a fringe.
hood([
    hair_ring(-0.0270, 1.06),
    hair_ring(-0.0130, 1.14),
    hair_ring(-0.0020, 1.18),
    hair_ring(+0.0090, 1.16),
    hair_ring(+0.0200, 1.13),
    hair_ring(+0.0290, 1.16),
    hair_ring(+0.0350, 1.24),
], HAIR_MOP, "Head", t0=[0.86, 0.80, 0.70, 0.62, 0.35, 0.0, 0.0])

# ---- the beards ------------------------------------------------------------------------------------------------
# Four faces' worth of facial hair, one material each (ped_beard_0..3: clean-shaven, a moustache, a goatee, a full
# beard), drawn the way the hair styles are — only the one an instance was given. The colour is its own hair's
# (models3d_draw.cpp shades ped_beard from the ped's hair slot), so a redhead gets a red beard.


def moustache(material):
    """A moustache lying on the sculpted muzzle above the upper lip: five columns across the widest mouth, with the
    ends drooping a little and the forward-most of the three face surfaces carrying it."""
    xs = [-0.34, -0.18, 0.0, 0.18, 0.34]
    heights = [0.026, 0.040, 0.046, 0.040, 0.026]
    profiles = []
    for x, r in zip(xs, heights):
        xw = x * s
        z = skull_front_widest(xw, -0.0128) - 0.006 * s
        profiles.append((Vector((xw, h0 - 0.0128 - 0.004 * abs(x), z)), r * s))
    loft(profiles, material, "Head", sides=8, depth=0.55, cap=False)


moustache(BEARD_MOUSTACHE)
moustache(BEARD_GOATEE)
sphere((0.0, h0 - 0.0210, skull_front_widest(0.0, -0.0210) + 0.060 * s), 0.135 * s, BEARD_GOATEE, "Head",
       rings=4, sides=10, scale=(1.00, 1.10, 0.85))
moustache(BEARD_FULL)
# The beard proper stops under the lower lip, so the mouth stays a mouth; the cheeks get their own patches, which
# carry it up to the sideburns either side of the face. The k factors leave room for the sculpted chin, muzzle and
# cheekbones and for the widest of the three faces.
hood([
    hair_ring(-0.0310, 1.10),
    hair_ring(-0.0265, 1.14),
    hair_ring(-0.0235, 1.15),
], BEARD_FULL, "Head", t0=-1.45, t1=1.45, sides=12, crown=False)
for side in (1.0, -1.0):
    hood([
        hair_ring(-0.0260, 1.10),
        hair_ring(-0.0180, 1.12),
        hair_ring(-0.0100, 1.10),
        hair_ring(-0.0040, 1.07),
    ], BEARD_FULL, "Head", t0=side * 0.80, t1=side * 1.50, sides=6, crown=False)

# The belt: a band at the waistband, and only just proud of the shirt above it and the trousers below it. Its buckle
# is the one piece of brass on the figure. The belt itself is the gear colour, not the hair's (the belt used to be
# built in the hair material, so a dark-haired ped had a brown belt and a redhead a rust one).
body([
    (0.0466, pelvis[1] + 0.012, 0.0384),
    (0.0458, pelvis[1] + 0.022, 0.0378),
], BELT, torso_weights, cap=False)
box((0.0, pelvis[1] + 0.017, -(0.0381 * girth + 0.0018)), (0.0150, 0.0120, 0.0036), BUCKLE,
    torso_weights(pelvis[1] + 0.017))
# POUCH_ANCHOR

# ---- the clothes ------------------------------------------------------------------------------------------------
# What makes a pedestrian read as dressed rather than as a lofted mannequin: a collar standing round the neck and
# open at the throat, a shirt front with a placket and its buttons, a cuff where each sleeve ends, a turned hem on
# the trousers and a sole under each shoe. All of it is a millimetre or two of geometry on top of the body lofts.
# The collar is the hair hood's own arc, reused: rings about the neck from the back round to the throat, open across
# the front, so the neck shows in the opening the way an open collar leaves it.
hood([
    (0.2980, 0.0318 * girth),
    (0.3050, 0.0308 * girth),
    (0.3125, 0.0272 * girth),
], SHIRT, "Chest", t0=0.66, t1=5.62, sides=14, crown=False)
# The two collar points lying on the chest either side of the opening.
for sx in (1.0, -1.0):
    box((sx * 0.0148 * girth, 0.3010, -(0.0292 * girth)), (0.0200, 0.0165, 0.0040), SHIRT, "Chest",
        tilt=sx * 0.35)
# The placket: a strip down the shirt front, following its curve, with buttons down it. It lies only about a
# millimetre and a half off the shirt, and takes the shirt's own blended spine weights at each height, so it travels
# with the shirt under the vest instead of turning out through it on a walk (it was 5-8 mm proud and rigid on the
# chest).
placket = [
    (0.2940, 0.0361, 0.0068),
    (0.2770, 0.0390, 0.0070),
    (0.2470, 0.0363, 0.0070),
    (0.2332, 0.0324, 0.0068),
    (0.2165, 0.0334, 0.0064),
]
loft([(Vector((0.0, y, -z * girth)), r * girth, 1.55, 0.42) for y, z, r in placket],
     SHIRT, torso_weights, sides=8)
for button in ((0.2865, 0.0392), (0.2700, 0.0404), (0.2535, 0.0387), (0.2380, 0.0356)):
    sphere((0.0, button[0], -button[1] * girth), 0.0052, BUCKLE, torso_weights(button[0]), rings=3, sides=8,
           scale=(1.0, 1.0, 0.40))

for side, sign in ((".L", 1.0), (".R", -1.0)):
    sh = p("UpperArm" + side)
    shb = p("Shoulder" + side)
    el = p("ForeArm" + side)
    wr = p("Hand" + side)
    arm_w = arm_weights(side)
    # The arm itself: skin from the shoulder to the wrist, a shade thinner than the sleeves that may cover it. The
    # model carries every sleeve variant at once and the renderer draws the one the body's outfit names, so an arm
    # with a short sleeve or none at all is a whole arm underneath and not a hole where the sleeve was cut off.
    sphere((sh[0] - sign * 0.015, sh[1] - 0.009, 0.0), 0.0130 * girth, SKIN_ARM, "Shoulder" + side,
           rings=5, sides=10, scale=(0.92, 0.80, 0.96))
    # A ball centred on the arm's own joint, weighted to the arm bone: a rotation about the joint leaves it where it
    # is, so it fills the gap that opens between the shoulder cap (which stays on the chest) and the arm whenever
    # the arm swings far out — the 60-degree sprawl of a lying body read as a detached arm.
    sphere((sh[0], sh[1], 0.0), 0.0125 * girth, SKIN_ARM, "UpperArm" + side, rings=5, sides=10,
           scale=(1.00, 0.92, 0.96))
    loft([
        (Vector((sh[0] - sign * 0.004, sh[1] - 0.007, 0.0)), 0.0101 * girth),
        (Vector((sh[0], sh[1] - 0.018, 0.0)), 0.0130 * girth),
        (Vector((el[0], el[1] + 0.014, 0.0)), 0.0119 * girth),
        (Vector((el[0], el[1], 0.0)), 0.0106 * girth),
    ], SKIN_ARM, arm_w, sides=10, depth=0.92, cap=(True, False))
    loft([
        (Vector((el[0], el[1], 0.0)), 0.0106 * girth),
        (Vector((el[0] + (wr[0] - el[0]) * 0.5, el[1] + (wr[1] - el[1]) * 0.5, 0.0)), 0.0097 * girth),
        (Vector((wr[0], wr[1], 0.0)), 0.0079 * girth),
    ], SKIN_ARM, arm_w, sides=10, depth=0.92, cap=False)

    # The long sleeve: the shoulder cap over the joint where the arm leaves the chest, the arm to the wrist and the
    # cuff turned back there.
    sphere((sh[0] - sign * 0.015, sh[1] - 0.009, 0.0), 0.0138 * girth, SLEEVE_LONG, "Shoulder" + side,
           rings=5, sides=10, scale=(0.92, 0.80, 0.96))
    sphere((sh[0], sh[1], 0.0), 0.0134 * girth, SLEEVE_LONG, "UpperArm" + side, rings=5, sides=10,
           scale=(1.00, 0.92, 0.96))
    loft([
        (Vector((sh[0] - sign * 0.004, sh[1] - 0.007, 0.0)), 0.0112 * girth),
        (Vector((sh[0], sh[1] - 0.018, 0.0)), 0.0145 * girth),
        (Vector((el[0], el[1] + 0.014, 0.0)), 0.0132 * girth),
        (Vector((el[0], el[1], 0.0)), 0.0118 * girth),
    ], SLEEVE_LONG, arm_w, sides=10, depth=0.92, cap=(True, False))
    loft([
        (Vector((el[0], el[1], 0.0)), 0.0118 * girth),
        (Vector((el[0] + (wr[0] - el[0]) * 0.5, el[1] + (wr[1] - el[1]) * 0.5, 0.0)), 0.0108 * girth),
        (Vector((wr[0], wr[1], 0.0)), 0.0088 * girth),
    ], SLEEVE_LONG, arm_w, sides=10, depth=0.92, cap=False)
    loft([
        (Vector((wr[0], wr[1] + 0.0090, 0.0)), 0.0126 * girth),
        (Vector((wr[0], wr[1] + 0.0015, 0.0)), 0.0121 * girth),
    ], SLEEVE_LONG, arm_w, sides=10, depth=0.92)

    # The short sleeve: the shoulder cap and half the upper arm, with a hem turned at its end; the forearm is the arm
    # itself. (The hero render: a T-shirt sleeve ends just above the elbow.)
    cuff_y = sh[1] - (sh[1] - el[1]) * 0.56
    sphere((sh[0] - sign * 0.015, sh[1] - 0.009, 0.0), 0.0138 * girth, SLEEVE_SHORT, "Shoulder" + side,
           rings=5, sides=10, scale=(0.92, 0.80, 0.96))
    sphere((sh[0], sh[1], 0.0), 0.0134 * girth, SLEEVE_SHORT, "UpperArm" + side, rings=5, sides=10,
           scale=(1.00, 0.92, 0.96))
    loft([
        (Vector((sh[0] - sign * 0.004, sh[1] - 0.007, 0.0)), 0.0112 * girth),
        (Vector((sh[0], sh[1] - 0.018, 0.0)), 0.0145 * girth),
        (Vector((sh[0], cuff_y + 0.008, 0.0)), 0.0142 * girth),
    ], SLEEVE_SHORT, arm_w, sides=10, depth=0.92)
    loft([
        (Vector((sh[0], cuff_y + 0.006, 0.0)), 0.0146 * girth),
        (Vector((sh[0], cuff_y, 0.0)), 0.0152 * girth),
        (Vector((sh[0], cuff_y - 0.005, 0.0)), 0.0136 * girth),
    ], SLEEVE_SHORT, arm_w, sides=10, depth=0.92)

    loft([
        (Vector((wr[0], wr[1] - 0.002, 0.0)), 0.0098 * girth),
        (Vector((wr[0], wr[1] - 0.019, 0.0)), 0.0092 * girth),
        (Vector((wr[0], wr[1] - 0.030, 0.0)), 0.0062 * girth),
    ], SKIN, arm_w, sides=10, depth=0.80, cap=(False, True))
    box((wr[0] - sign * 0.009, wr[1] - 0.017, -0.002), (0.006, 0.015, 0.008), SKIN, "Hand" + side)
    # Fingerless gloves: a band of leather over the wrist and the palm, the fingers left bare.
    loft([
        (Vector((wr[0], wr[1] + 0.006, 0.0)), 0.0108 * girth),
        (Vector((wr[0], wr[1] - 0.002, 0.0)), 0.0106 * girth),
        (Vector((wr[0], wr[1] - 0.016, 0.0)), 0.0100 * girth),
    ], GLOVES, arm_w, sides=10, depth=0.82)

for side, sign in ((".L", 1.0), (".R", -1.0)):
    hip = p("Thigh" + side)
    knee = p("Calf" + side)
    ankle = p("Foot" + side)
    leg_w = leg_weights(side)
    # The top of the thigh follows the hip joint and the rest the thigh, so the leg's swing bends over two joints.
    loft([
        (Vector((hip[0], hip[1] + 0.012, 0.0)), 0.0248 * girth),
        (Vector((hip[0], hip[1] - 0.020, 0.0)), 0.0236 * girth),
    ], PANTS, leg_w, sides=10, depth=0.94, cap=(True, False))
    loft([
        (Vector((hip[0], hip[1] - 0.020, 0.0)), 0.0236 * girth),
        (Vector((knee[0], knee[1] + 0.020, 0.0)), 0.0200 * girth),
        (Vector((knee[0], knee[1], 0.0)), 0.0180 * girth),
    ], PANTS, leg_w, sides=10, depth=0.94, cap=False)
    loft([
        (Vector((knee[0], knee[1], 0.0)), 0.0185 * girth),
        (Vector((ankle[0], ankle[1] + 0.030, 0.0)), 0.0158 * girth),
        (Vector((ankle[0], ankle[1], 0.0)), 0.0125 * girth),
    ], PANTS, leg_w, sides=10, depth=0.94, cap=False)
    # The hem: the trouser leg ends turned up and a shade wider, over the top of the shoe.
    loft([
        (Vector((ankle[0], ankle[1] + 0.0100, 0.0)), 0.0154 * girth),
        (Vector((ankle[0], ankle[1] + 0.0015, 0.0)), 0.0150 * girth),
    ], PANTS, leg_w, sides=10, depth=0.94)
    # The cargo pocket: a bellows pocket on the outside of each thigh, a little forward of the leg's centre line so
    # it clears the holster on the right thigh (the hero render's cargo trousers).
    box((hip[0] + sign * (0.0248 * girth + 0.0012), hip[1] - 0.046, -0.010), (0.010, 0.050, 0.034),
        PANTS_POCKET, "Thigh" + side)
    # The low shoe: the upper and the toe box, shared with the boot; the renderer draws the low shoe or the boot's
    # shaft and foot of the same look.
    box((ankle[0], ankle[1] - 0.008, -0.013), (0.023, 0.021, 0.040), SHOES_LOW, "Foot" + side)
    box((ankle[0], ankle[1] - 0.014, -0.038), (0.021, 0.013, 0.020), SHOES_LOW, "Toe" + side)
    # The boot: the same foot with a heavier upper and a shaft up the calf, the trousers tucked into it.
    box((ankle[0], ankle[1] - 0.008, -0.013), (0.0242, 0.022, 0.041), SHOES_BOOT, "Foot" + side)
    box((ankle[0], ankle[1] - 0.014, -0.038), (0.0222, 0.014, 0.021), SHOES_BOOT, "Toe" + side)
    loft([
        (Vector((ankle[0], ankle[1] + 0.006, 0.0)), 0.0156 * girth),
        (Vector((ankle[0], ankle[1] + 0.030, 0.0)), 0.0164 * girth),
        (Vector((ankle[0], ankle[1] + 0.056, 0.0)), 0.0172 * girth),
    ], SHOES_BOOT, leg_w, sides=10, depth=0.94)
    # The sole: a slab of rubber under the whole of the shoe, a shade wider than the upper so it shows at the edge.
    box((ankle[0], ankle[1] - 0.019, -0.019), (0.0252, 0.0033, 0.058), SOLE, "Foot" + side)

# ---- the tactical vest (hero render: a plate carrier over the shirt, pouches, straps, webbing) -------------------
# A shell over the shirt torso, from just above the waistband to the shoulder line: both ends tuck into the shirt, so
# the hem and the throat stay the shirt's and the vest reads as a layer on the body and not as a second torso.
# Every ring takes the shirt's own blended spine weights at its height (torso_weights — Spine at the waist, Spine2,
# Spine3, Chest above the shoulder line): the vest then twists and leans with the shirt under it instead of staying
# rigid on the chest while the shirt turns out through it on a walk. The extra rings at the shirt's own bone seams
# (waist, waist + 0.014) keep the vest's surface bending where the shirt's does.
vest_rings = [
    (0.0430, waist - 0.016, 0.0372),
    (0.0468, waist - 0.013, 0.0390),
    (0.0490, waist, 0.0405),
    (0.0500, waist + 0.006, 0.0412),
    (0.0520, waist + 0.014, 0.0422),
    (0.0560, waist + 0.030, 0.0442),
    (0.0588, waist + 0.046, 0.0452),
    (0.0552, torso[1] + 0.056, 0.0412),
    (0.0470, torso[1] + 0.060, 0.0338),
]
body(vest_rings, VEST, torso_weights, cap=False)
# The shoulder straps: a flattened tube from the chest, over the shoulder, down the back.
for sx in (1.0, -1.0):
    loft([
        (Vector((sx * 0.030 * girth, torso[1] + 0.050, -0.034 * girth)), 0.0075 * girth),
        (Vector((sx * 0.031 * girth, torso[1] + 0.064, -0.006 * girth)), 0.0078 * girth),
        (Vector((sx * 0.031 * girth, torso[1] + 0.065, 0.016 * girth)), 0.0078 * girth),
        (Vector((sx * 0.030 * girth, torso[1] + 0.052, 0.038 * girth)), 0.0075 * girth),
    ], VEST_STRAP, "Chest", sides=8, width=1.9, depth=0.50)
# The magazine pouches across the belly and the two chest pouches, standing proud of the vest's front.
for px_ in (-0.023, 0.0, 0.023):
    box((px_ * girth, waist + 0.014, -(0.0427 * girth + 0.0045)), (0.019, 0.034, 0.010), VEST_POUCH,
        torso_weights(waist + 0.014))
for px_ in (-0.030, 0.030):
    box((px_ * girth, waist + 0.040, -(0.0448 * girth + 0.0045)), (0.024, 0.022, 0.010), VEST_POUCH,
        torso_weights(waist + 0.040))
# The webbing on the back: three horizontal bands the straps cross, each on the vest bone at its own height.
for wy in (0.245, 0.262, 0.279):
    box((0.0, wy, 0.0446 * girth + 0.0006), (0.052 * girth, 0.009, 0.004), VEST_STRAP, torso_weights(wy))

# ---- the duty belt, its pouches and the holster ------------------------------------------------------------------
for px_ in (-0.022, 0.022):
    box((px_ * girth, pelvis[1] + 0.017, -(0.0384 * girth + 0.0050)), (0.019, 0.027, 0.011), POUCH,
        torso_weights(pelvis[1] + 0.017))
for sx in (1.0, -1.0):
    box((sx * (0.0466 * girth + 0.0042), pelvis[1] + 0.017, 0.010), (0.010, 0.027, 0.026), POUCH,
        torso_weights(pelvis[1] + 0.017))
# The holster hangs off the right thigh (the hero render's drop-leg holster), on the outside of the leg.
_hip = p("Thigh.R")
box((_hip[0] - (0.0248 * girth + 0.0042), _hip[1] - 0.058, 0.012), (0.014, 0.062, 0.022), HOLSTER, "Thigh.R")
box((_hip[0] - (0.0248 * girth + 0.0030), _hip[1] - 0.018, 0.010), (0.008, 0.016, 0.018), HOLSTER, "Thigh.R")

bm.verts.index_update()
weights_of = [vert_weights[v.index] for v in bm.verts]
me = bpy.data.meshes.new("Ped")
bm.to_mesh(me)
bm.free()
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
    eb.head = to_blender(Vector(rest[name]))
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
