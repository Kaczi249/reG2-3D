#!/usr/bin/env python3
"""save_ped_src.py - saves the scanned pedestrian the ped builder uses (tools/models/blender/src/human_src.blend).

Run it in the Blender session that has the scan open (the character with Human.Body, Human.Eyes and the
default outfit as separate objects, metres, Z up, feet on z = 0, facing -Y):

    blender --python tools/models/blender/save_ped_src.py

It writes only those six objects (with their meshes, materials and UVs) to tools/models/blender/src/human_src.blend
and touches nothing in the open scene.  build_ped_scan.py loads that file and nothing else.
"""
import os
import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
DST = os.path.join(REPO, "tools", "models", "blender", "src", "human_src.blend")

PARTS = ["Human.Body", "Human.Eyes", "Clothes.TShirt.A", "Clothes.Pants.Jeans", "Clothes.Sneaker.A", "Hair.03"]

objs = []
for name in PARTS:
    o = bpy.data.objects.get(name)
    if o is None:
        raise SystemExit("save_ped_src: %s is not in this scene" % name)
    objs.append(o)
meshes = [o.data for o in objs]
mats = []
for me in meshes:
    for m in me.materials:
        if m is not None and m not in mats:
            mats.append(m)
os.makedirs(os.path.dirname(DST), exist_ok=True)
bpy.data.libraries.write(DST, set(objs) | set(meshes) | set(mats), fake_user=False, compress=False)
print("save_ped_src: wrote %s (%s)" % (DST, ", ".join(PARTS)))
