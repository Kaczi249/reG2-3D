"""Builds the weapons, the pickups, the street props and the tree: plain Python + numpy, a few seconds.

    python3 tools/models/propsmith/build.py                  # everything -> build/propsmith (the game does not read it)
    python3 tools/models/propsmith/build.py --only obj_0,wpn # names that start with one of these
    python3 tools/models/propsmith/build.py --install        # -> assets/models, what the game's build copies
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit  # noqa: E402
import weapons  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))


def jobs():
    """name -> (folder, function that returns the finished mesh)"""
    out = {}
    for k in range(11):
        out["wpn_%d" % k] = ("weapons", lambda k=k: weapons.in_hand(k, weapons.draw(k)))
        out["obj_%d" % (200 + k)] = ("objects", lambda k=k: weapons.pickup(k, weapons.draw(k)))
    for k in (*weapons.SPARE, *(30 + gun for gun in weapons.OPEN)):
        out["wpn_%d" % k] = ("weapons", lambda k=k: weapons.in_hand(k, weapons.draw(k)))
    # the receiver of a phone in a VR player's fist: the top of what a fist holds is -z, its inside +x
    out["wpn_25"] = ("weapons", lambda: kit.moved(__import__("street").receiver(), [[1, 0, 0], [0, 0, 1], [0, -1, 0]], shift=weapons.FIST))
    # the cigarette between the first two fingers of a VR player's hand, and the one he has thrown away
    out["wpn_26"] = ("weapons", weapons.cigarette)
    out["wpn_27"] = ("weapons", lambda: weapons.cigarette(thrown=True))
    out["wpn_28"] = ("weapons", weapons.tank_shell)      # the tank's round in a VR player's hand, and its empty case
    out["wpn_29"] = ("weapons", lambda: weapons.tank_shell(spent=True))
    out["obj_218"] = ("objects", lambda: weapons.pickup(1, weapons.draw(1), weapons.RUST))
    for module, folder in (("pickups", "objects"), ("street", "objects"), ("plants", "vegetation")):
        if os.path.exists(os.path.join(HERE, module + ".py")):
            for name, fn in __import__(module).MODELS.items():
                out[name] = (folder, fn)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--only", default="")
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "propsmith"))
    ap.add_argument("--install", action="store_true")
    ap.add_argument("--quiet", action="store_true")
    args = ap.parse_args()
    out = os.path.join(ROOT, "assets", "models") if args.install else args.out
    want = [w for w in args.only.split(",") if w]
    total = count = 0
    for name, (folder, fn) in jobs().items():
        if want and not any(name == w or (not w[-1].isdigit() and name.startswith(w)) for w in want):
            continue
        mesh = fn()
        os.makedirs(os.path.join(out, folder), exist_ok=True)
        tris = kit.write(mesh, os.path.join(out, folder, name + ".glb"))
        lo, hi = mesh.bounds()
        note = ""
        if name.startswith("wpn_") and int(name[4:]) in weapons.TWO_HANDED:
            gap = weapons.palm_gap(mesh)
            note = "  palm %.1f mm%s" % (gap * 1000, "  !! the left palm holds air" if gap > .008 else "")
        total, count = total + tris, count + 1
        if not args.quiet:
            print("%-8s %5d tris  %s .. %s%s" % (name, tris, lo.round(3), hi.round(3), note))
    print("propsmith: %d models, %d triangles -> %s" % (count, total, out))


if __name__ == "__main__":
    main()
