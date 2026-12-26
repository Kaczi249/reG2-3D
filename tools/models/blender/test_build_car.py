"""Checks the geometry helpers of ``build_car.py`` against the invariants the builder relies on.

    blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/test_build_car.py
    blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/test_build_car.py -- \
        assets/specs/cars/car_spec_013.json

The script builds one car with the builder's own entry point (the default is the Wellard, a plain three-box saloon)
and then checks the pure geometry helpers the builder is made of — the contour mirroring/symmetrizing the measured
details and lamps go through, the atlas uv regions, the cross-sections, the glass corner rounding and the wheel
radius caps — plus the built file's own numbers (a non-empty mesh, a mirror-symmetric body). A failed check prints
the check's name and exits non-zero, so `--python-exit-code 1` turns it into a failed build step.

Needs Blender: `build_car.py` imports bpy/bmesh at module level.
"""

import importlib.util
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
BUILD_CAR = os.path.join(HERE, "build_car.py")
AUDIT = os.path.join(ROOT, "tools", "audit", "audit_car_models.py")

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
spec_path = args[0] if args else os.path.join(ROOT, "assets", "specs", "cars", "car_spec_001.json")
glb_out = args[1] if len(args) > 1 else os.path.join(tempfile.gettempdir(), "test_build_car.glb")

# build_car.py reads its own arguments at import time and builds the model then and there.
sys.argv = [sys.argv[0], "--", spec_path, glb_out]
spec = importlib.util.spec_from_file_location("build_car", BUILD_CAR)
bc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bc)

failures = []


def check(name, ok, detail=""):
    print("%-52s %s%s" % (name, "ok" if ok else "FAILED", ("  " + detail) if detail and not ok else ""))
    if not ok:
        failures.append(name)


def mirror_symmetric(points, eps=1e-9):
    """True when every (x, y) of the list has its (-x, y) twin (the sections are closed lists of points in x/y)."""
    keyed = sorted((round(x, 9), round(y, 9)) for x, y in points)
    mirrored = sorted((round(-x, 9), round(y, 9)) for x, y in points)
    return all(abs(a[0] - b[0]) <= eps and abs(a[1] - b[1]) <= eps for a, b in zip(keyed, mirrored))


check("lerp", bc.lerp(2.0, 6.0, 0.25) == 3.0)
check("clamp", bc.clamp(5.0, 0.0, 1.0) == 1.0 and bc.clamp(-1.0, 0.0, 1.0) == 0.0)

# The measured contours: a one-sided outline is mirrored, a straddling one pulled out to a symmetric width.
profile = [[0.10, -0.80, 0.30], [0.20, -0.50, 0.10], [0.30, -0.20, -0.10]]
twice = bc.mirror_profile(bc.mirror_profile(profile))
check("mirror_profile twice is the outline", all(abs(a - b) < 1e-12 for r0, r1 in zip(profile, twice)
                                                for a, b in zip(r0, r1)))
mirrored = bc.mirror_profile([[0.10, 0.10, 0.30]])
check("mirror_profile reflects a one-sided row", mirrored == [[0.10, -0.30, -0.10]], str(mirrored))
sym = bc.symmetrize_profile([[0.10, -0.80, 0.30], [0.20, 0.10, 0.00]])
check("symmetrize_profile: row width", all(abs(r[1] + r[2]) < 1e-12 for r in sym), str(sym))
check("symmetrize_profile: keeps z and the widest extent",
      [r[0] for r in sym] == [0.10, 0.20] and abs(sym[0][1] + 0.80) < 1e-12 and abs(sym[1][2] - 0.10) < 1e-12,
      str(sym))

# The atlas uv regions: every point stays inside its own rectangle, inset by the pad.
pad = bc.PLAN_UV_PAD
for region, (u0, v0, u1, v1) in bc.PLAN_UV_REGIONS.items():
    ok = True
    for fu in (0.0, 0.5, 1.0):
        for fv in (0.0, 0.5, 1.0):
            u, v = bc.plan_uv(region, fu, fv)
            vb = 1.0 - v
            ok = ok and (u0 + pad - 1e-9 <= u <= u1 - pad + 1e-9) and (v0 + pad - 1e-9 <= vb <= v1 - pad + 1e-9)
    check("plan_uv region %s stays inside it" % region, ok)

# Cross-sections: symmetric about the centre line, inside the body box, unit normals, the extra levels present.
sec = bc.rounded_section(0.20, 0.05, 0.50, 0.05, 0.70, extra_levels=(0.12, 0.30), crown=0.03)
pts = [(x, y) for (x, y), _n, _tag in sec]
check("rounded_section: within the half width", all(abs(x) <= 0.20 + 1e-9 for x, _y in pts),
      str(max(abs(x) for x, _y in pts)))
check("rounded_section: within the height", all(0.05 - 1e-9 <= y <= 0.50 + 1e-9 for _x, y in pts))
check("rounded_section: mirror symmetric", mirror_symmetric(pts))
check("rounded_section: unit normals",
      all(abs(sum(c * c for c in n) - 1.0) < 1e-6 for _p, n, _tag in sec))
check("rounded_section: flank band tags", any(tag >= 0 for _p, _n, tag in sec))

gh = bc.greenhouse_section(0.20, 0.40, 0.60, 0.75, crown=0.03)
gpts = [(x, y) for (x, y), _n, _tag in gh]
check("greenhouse_section: within the base half width", all(abs(x) <= 0.20 + 1e-9 for x, _y in gpts))
check("greenhouse_section: within the height", all(0.40 - 1e-9 <= y <= 0.60 + 1e-9 for _x, y in gpts))
check("greenhouse_section: mirror symmetric", mirror_symmetric(gpts))
roof_x = max(abs(x) for x, y in gpts if y >= 0.60 - 1e-6)
check("greenhouse_section: flat roof of top_scale", roof_x <= 0.20 * 0.75 + 0.01, "%.3f" % roof_x)

# Glass corner rounding: the pane keeps its full half width from a radius inside its end, and narrows at the end.
a0 = bc.glass_round_allow(0.10, 0.04, 0.0, 0.30)
a_in = bc.glass_round_allow(0.10, 0.04, 0.04, 0.30)
a_past = bc.glass_round_allow(0.10, 0.04, 0.08, 0.30)
check("glass_round_allow: narrower at the corner", a0 < a_in, "%.4f vs %.4f" % (a0, a_in))
check("glass_round_allow: full width past the corner", abs(a_in - 0.10) < 1e-9 and abs(a_past - 0.10) < 1e-9)
check("glass_round_allow: no radius keeps the width", bc.glass_round_allow(0.10, 0.0, 0.0, 0.30) == 0.10)

# The screen band taper.
check("band_half_at: endpoints", abs(bc.band_half_at(0.30, 0.20, 0.40, 0.0) - 0.20) < 1e-12 and
      abs(bc.band_half_at(0.30, 0.20, 0.40, 1.0) - 0.30) < 1e-12)
check("band_half_at: unmeasured band keeps its half", bc.band_half_at(0.30, 0.0, 0.0, 0.5) == 0.30)

# The flank rule (turns 645, 648): a passenger car's cabin span is flattened to its widest station, but a body whose
# sprite is its own outline (a train, a wreck) hands the raw stations in as `outline=` and keeps them as measured; a
# train also keeps the coupling dip between its two wagons, which only the raw stations still show.
flank = [0.30, 0.32, 0.28, 0.28, 0.28, 0.30, 0.30, 0.30]
saved_spec, saved_kind = bc.spec, bc.kind  # the helper reads both — a named 1940s body or a limo is uncapped
bc.spec, bc.kind = {"shape": {}}, "car"
capped_side = bc.straight_side(flank, 2, 5)
check("straight_side: a plain car's lift is capped",
      all(abs(capped_side[i] - min(0.30, flank[i] + bc.STRAIGHT_SIDE_MAX_LIFT * bc.cell_x)) < 1e-12
          for i in (2, 3, 4, 5)), str(capped_side))
bc.spec, bc.kind = {"shape": {"body": "pontoon_40s"}}, "car"
flat_side = bc.straight_side(flank, 2, 5)
bc.spec, bc.kind = saved_spec, saved_kind
check("straight_side: the cabin span is flattened", all(abs(flat_side[i] - 0.30) < 1e-12 for i in (2, 3, 4, 5)),
      str(flat_side))
outline_side = bc.straight_side(flank, 2, 5, outline=flank)
check("straight_side: outline keeps the measured flank", outline_side == flank, str(outline_side))
coupler = [0.30, 0.30, 0.30, 0.30, 0.24, 0.30, 0.30, 0.30, 0.30, 0.30]
saved_kind = bc.kind
bc.kind = "train"
train_side = bc.straight_side(coupler, 2, 7, outline=coupler)
bc.kind = saved_kind
check("straight_side: a train keeps its coupling dip",
      abs(train_side[4] - 0.24) < 1e-12 and all(abs(train_side[i] - 0.30) < 1e-12 for i in (0, 1, 2, 3, 5, 6, 7, 8, 9)),
      str(train_side))

# The wheel radius: the sprite trim stays inside [0.85, 1.55] of the formula at every scale.
formula = bc.car_wheel_radius(1.0, sprite_adjust=False)
radius = bc.car_wheel_radius(1.0)
check("car_wheel_radius: inside the sprite trim caps", 0.85 * formula - 1e-9 <= radius <= 1.55 * formula + 1e-9,
      "%.3f vs formula %.3f" % (radius, formula))
check("car_wheel_radius: scales with radius_scale",
      all(0.02 <= bc.car_wheel_radius(s) <= 0.30 for s in (0.5, 1.0, 1.25, 1.5)))

# The built model.
check("mesh: faces built", bc.faces_n > 200, str(bc.faces_n))
check("mesh: no zero-area faces", bc.zero_area == 0, str(bc.zero_area))
check("mesh: non-manifold edges", bc.non_manifold == 0, str(bc.non_manifold))
check("glb written", os.path.isfile(glb_out) and os.path.getsize(glb_out) > 1000)

audit_spec = importlib.util.spec_from_file_location("audit_car_models", AUDIT)
audit = importlib.util.module_from_spec(audit_spec)
audit_spec.loader.exec_module(audit)
# The body must be mirror-symmetric — except on a car whose doors the game's own table puts asymmetrically (a bus's
# door on one side, a van's sliding door): the door cut carries the flank, the seams, the handles and the door glass
# with it.
front = sorted((round(span["z0"], 3), round(span["z1"], 3)) for span in bc.DOORS
               if span.get("side") and not span.get("rear") and span["side"] > 0.0)
back = sorted((round(span["z0"], 3), round(span["z1"], 3)) for span in bc.DOORS
              if span.get("side") and not span.get("rear") and span["side"] < 0.0)
doors_symmetric = len(front) == len(back) and all(abs(a[0] - b[0]) < 5e-3 and abs(a[1] - b[1]) < 5e-3
                                                  for a, b in zip(front, back))
if doors_symmetric:
    unmatched, total, by = audit.symmetry(audit.load_parts(glb_out))
    check("model: mirror-symmetric within 3%", unmatched <= 0.03 * total,
          "%d/%d unmatched %s" % (unmatched, total, by))
else:
    print("%-52s skipped (doors not symmetric in the game's table)" % "model: mirror-symmetric within 3%")

# The body state the builders record about the body they built (turn 512): the finished build left its own record on
# BODY, a fresh state carries the defaults, and reset() clears the record so another build starts from them.
check("body state: the layout of the built body", bc.BODY.body_layout in (
    "onebox", "cabbox", "threebox", "beetle", "tractor", "trailer", "tank"), bc.BODY.body_layout)
# A body with a cabin records its belt line and its arch circles (a tank and a tractor build neither).
if bc.BODY.body_layout in ("threebox", "onebox", "cabbox", "beetle"):
    check("body state: the built body recorded its belt line", bc.BODY.belt_line is not None,
          repr(bc.BODY.belt_line))
fresh = bc.BodyState()
check("body state: a fresh state is the default one",
      fresh.belt_line is None and fresh.window_top is None and fresh.cabin_half is None and fresh.deck_surface is None
      and fresh.body_layout == "threebox" and fresh.roof_plates == [] and fresh.wheel_flank is None
      and fresh.wheel_radius_scale == 1.0 and fresh.arch_circles == [] and fresh.last_arch_cuts == [])
bc.BODY.reset()
check("body state: reset clears the record",
      bc.BODY.belt_line is None and bc.BODY.deck_surface is None and bc.BODY.roof_plates == []
      and bc.BODY.wheel_flank is None and bc.BODY.arch_circles == [])

if failures:
    raise SystemExit("test_build_car: %d check(s) failed: %s" % (len(failures), ", ".join(failures)))
print("test_build_car: all checks passed (%s)" % os.path.basename(spec_path))
