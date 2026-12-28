#!/usr/bin/env python3
"""Draws the hand weapons' tiling PBR textures for the VR models (docs-3d/PLAN-VR.md). The game does not load them yet.

    python3 tools/atlas/weapon_textures.py                         # tools/atlas/weapon-textures, 1024 px
    python3 tools/atlas/weapon_textures.py --only wpn_blued --size 2048 --out /tmp/x

One set per material name of tools/models/propsmith/weapons.py, plus wood and brass for the parts the VR models add:

    <name>_color.png    sRGB base colour, around the material's own colour in weapons.py
    <name>_normal.png   tangent space, OpenGL (+Y up)
    <name>_orm.png      R occlusion, G roughness, B metalness (the glTF order), linear

Every tile repeats without a seam and has a true size (`mm` in materials.json): uv = millimetres / mm. The numbers are
seeded, so a run always gives the same pictures. Worn edges are not here: they follow a model's shape and are baked per
model. The flames of the Molotov are an effect, not a surface, and have no texture.
"""
import argparse
import json
import multiprocessing
import os
import zlib

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "weapon-textures")
STEEL = (154, 156, 160)


def smooth(x, lo, hi):
    t = np.clip((x - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


class Tile:
    """One material: `h` is its height in mm; lengths are given in mm, whatever the resolution."""

    def __init__(self, name, mm, size):
        self.mm, self.n = mm, size
        self.rng = np.random.default_rng(zlib.crc32(name.encode()))
        a = (np.arange(size) + .5) / size
        self.u, self.v = np.meshgrid(a, a)
        self.h = np.zeros((size, size))
        self.colour = np.zeros((size, size, 3))
        self.rough = np.full((size, size), .5)
        self.metal = np.zeros((size, size))

    def noise(self, wave, spread=.6, stretch=1.0):
        """Periodic noise, mean 0 and deviation 1, of features about `wave` mm; `stretch` > 1 draws them out along u."""
        f = np.fft.fftfreq(self.n, self.mm / self.n)
        r = np.hypot(f[None, :] * stretch, f[:, None])
        with np.errstate(divide="ignore"):
            band = np.exp(-.5 * (np.log(np.maximum(r, 1e-9) * wave) / spread) ** 2)
        band[0, 0] = 0
        # (a band's amplitude per frequency falls with its area, so every wavelength keeps its share)
        g = np.fft.ifft2(np.fft.fft2(self.rng.standard_normal((self.n, self.n))) * band / np.maximum(r, 1e-9)).real
        return (g - g.mean()) / g.std()

    def cloud(self, wave, octaves=5):
        g = sum(self.noise(wave / 2 ** i) * .6 ** i for i in range(octaves) if wave / 2 ** i > 2.5 * self.mm / self.n)
        return g / g.std()

    def scratches(self, count, length, width, angle=None, bend=.05):
        """0..1, fine lines that wrap round the tile's border."""
        k = 2 if self.n <= 2048 else 1
        n = self.n * k
        im = Image.new("L", (n, n))
        d = ImageDraw.Draw(im)
        px = n / self.mm
        for _ in range(int(count * (self.mm / 100) ** 2)):
            x, y = self.rng.uniform(0, n, 2)
            a = self.rng.uniform(0, np.pi) if angle is None else self.rng.normal(angle, .12)
            ln = self.rng.lognormal(np.log(length), .6) * px
            t = np.linspace(-.5, .5, 9)
            c = self.rng.normal(0, bend) * ln
            pts = np.stack([x + t * ln * np.cos(a) - c * t * t * np.sin(a), y + t * ln * np.sin(a) + c * t * t * np.cos(a)], 1)
            w = max(1, int(round(self.rng.uniform(.5, 1.4) * width * px)))
            tone = int(self.rng.uniform(70, 255))
            lo, hi = pts.min(0), pts.max(0)
            for ox in (-n, 0, n):
                for oy in (-n, 0, n):
                    if lo[0] + ox < n and hi[0] + ox > 0 and lo[1] + oy < n and hi[1] + oy > 0:
                        d.line([(p[0] + ox, p[1] + oy) for p in pts], fill=tone, width=w)
        return np.asarray(im.resize((self.n, self.n), Image.BOX), float) / 255

    def paint(self, rgb, value=0.0, tint=0.0):
        """The base colour times 1 + value, its warmth moved by `tint` (both maps or numbers)."""
        k = 1 + np.broadcast_to(value, self.h.shape)
        t = np.broadcast_to(tint, self.h.shape)
        self.colour = np.array(rgb, float)[None, None] * np.stack([k * (1 + t), k, k * (1 - t)], -1)

    def cover(self, rgb, mask, rough=None, metal=None):
        self.colour += (np.array(rgb, float) - self.colour) * mask[..., None]
        if rough is not None:
            self.rough = self.rough + (rough - self.rough) * mask
        if metal is not None:
            self.metal = self.metal + (metal - self.metal) * mask

    def maps(self, relief=1.0):
        """The three pictures, drawn at twice their size and averaged down."""
        step = self.mm / self.n
        dx = (np.roll(self.h, -1, 1) - np.roll(self.h, 1, 1)) / (2 * step) * relief
        dy = (np.roll(self.h, -1, 0) - np.roll(self.h, 1, 0)) / (2 * step) * relief
        # rows run down the picture and OpenGL's green up it
        nrm = np.stack([-dx, dy, np.ones_like(dx)], -1)
        nrm /= np.linalg.norm(nrm, axis=-1, keepdims=True)
        # occlusion: how far a point lies under its surroundings, at three widths
        f = np.fft.fftfreq(self.n, step)
        r2 = f[None, :] ** 2 + f[:, None] ** 2
        H = np.fft.fft2(self.h)
        ao = np.ones_like(self.h)
        for w in (.3, .9, 2.7):
            low = np.fft.ifft2(H * np.exp(-2 * (np.pi * w) ** 2 * r2)).real
            ao *= 1 - np.clip((low - self.h) / w, 0, 1) * .55
        orm = np.stack([ao, np.clip(self.rough, .03, 1), np.clip(self.metal, 0, 1)], -1)
        colour, nrm, orm = (m.reshape(self.n // 2, 2, self.n // 2, 2, 3).mean((1, 3)) for m in (self.colour, nrm, orm))
        nrm /= np.linalg.norm(nrm, axis=-1, keepdims=True)
        return (np.clip(colour, 0, 255).round().astype(np.uint8),
                (nrm * 127.5 + 127.5).round().astype(np.uint8), (orm * 255).round().astype(np.uint8))


# ---- the materials ---------------------------------------------------------------------------------------------------

def blued(t):
    """The body: phosphated steel, matt and a little grainy, oiled by hands, scratched down to the metal here and there."""
    grain, cloud, oil = t.noise(.35), t.cloud(28), smooth(t.cloud(45), .1, 1.6)
    t.h = grain * .0035 + t.noise(1.4) * .002
    t.paint((52, 56, 62), cloud * .045 + grain * .035, t.cloud(60) * .007)
    t.rough = .56 + grain * .03 + cloud * .025 - oil * .07
    t.metal[:] = .45
    s = t.scratches(26, 7, .07)
    t.h -= s * .010
    t.cover(STEEL, np.clip(s * 1.1, 0, .8), .34, 1)
    hair = t.scratches(150, 9, .025)
    t.cover((96, 100, 106), hair * .45, .42)


def metal(t):
    """Bare parts: brushed steel."""
    brush, fine, cloud = t.noise(.22, .5, 45), t.noise(.09, .4, 60), t.cloud(40)
    t.h = brush * .0042 + fine * .0020
    t.paint((132, 134, 138), brush * .035 + fine * .025 + cloud * .03, cloud * .006)
    t.rough = .33 + brush * .035 + cloud * .03 + smooth(t.cloud(18), .8, 2.2) * .12
    t.metal[:] = 1
    s = t.scratches(70, 8, .04)
    t.h -= s * .006
    t.cover((176, 190, 182), s * .5, .26)
    pit = smooth(t.noise(.8, .35), 2.5, 3.3) * smooth(t.cloud(25), .2, 1.2)
    t.h -= pit * .02
    t.cover((66, 70, 60), pit * .7, .7, .4)


def dark(t):
    """Straps, plates and magazine feet: moulded polymer with a leather-like grain."""
    g = np.abs(t.noise(.75, .4))
    skin = smooth(g, .05, .55)
    t.h = skin * .018 + t.noise(.2) * .0012
    t.paint((24, 24, 26), (skin - .8) * .22 + t.cloud(35) * .06)
    t.rough = .66 - skin * .08 + t.cloud(30) * .03
    s = t.scratches(70, 5, .05)
    t.h -= s * .006
    t.cover((58, 64, 61), s * .55, .5)


def grip(t):
    """The grip's rubber: dots in staggered rows, sweat and dust between them."""
    p = 1.25                                                    # mm between dots: a whole number of them a tile
    k = round(t.mm / p)
    a, b = t.u * k, t.v * k
    d = np.minimum(np.hypot((a % 1) - .5, (b % 1) - .5), np.hypot(((a + .5) % 1) - .5, ((b + .5) % 1) - .5))
    dot = 1 - smooth(d, .16, .32)
    worn = smooth(t.cloud(35), .3, 1.8)
    t.h = dot * .16 * (1 - .35 * worn) + t.noise(.25) * .004
    t.paint((38, 36, 34), dot * .10 - .05 + t.cloud(25) * .05)
    t.rough = .80 - worn * dot * .22 + t.noise(.4) * .02
    dust = (1 - dot) * smooth(t.cloud(20), 0, 1.8)
    t.cover((92, 92, 80), dust * .22, .92)


def check(t):
    """The grip's ribs: cut diamond checkering."""
    k = round(t.mm / 1.5625)
    a, b = (t.u + t.v) * k / 2, (t.u - t.v) * k / 2
    tri = np.minimum(1 - np.abs((a % 1) * 2 - 1), 1 - np.abs((b % 1) * 2 - 1))
    worn = smooth(t.cloud(16), .2, 1.6)
    top = np.minimum(tri, .80 - .22 * worn)
    t.h = top * .42 + t.noise(.2) * .003
    t.paint((72, 58, 46), (top - .5) * .35 + t.cloud(14) * .04)
    t.rough = .70 - worn * smooth(tri, .5, .8) * .24
    t.cover((38, 38, 32), (1 - smooth(tri, .04, .26)) * .5, .92)


def tank(t):
    """Tubes and bottles of gas: thick enamel with orange peel, chipped to the primer and the steel."""
    peel, cloud = t.noise(1.5, .45), t.cloud(50)
    t.h = peel * .006
    t.paint((118, 108, 88), cloud * .035 + t.noise(.3) * .008, t.cloud(70) * .006)
    t.rough = .36 + cloud * .035 + smooth(t.cloud(22), .5, 2) * .15
    field = t.cloud(9, 6) + t.cloud(50) * .55
    edge, chip = smooth(field, 2.70, 2.78), smooth(field, 2.92, 3.0)
    t.h -= edge * .05 + chip * .03
    t.cover((112, 84, 66), edge, .8)
    t.cover(STEEL, chip, .42, 1)
    rust = smooth(t.cloud(5), -.4, 1.4)
    t.cover((104, 58, 34), chip * rust * .75, .85, .15)
    s = t.scratches(45, 10, .05)
    t.h -= s * .008
    t.cover((128, 146, 134), s * .5, .5)


def hose(t):
    """A fuel hose in a braided textile sleeve; the braid runs at 45 degrees."""
    k = round(t.mm / 2.0833)
    a, b = (t.u + t.v) * k, (t.u - t.v) * k
    odd = (np.floor(a) + np.floor(b)) % 2 == 0
    fa, fb = a % 1, b % 1
    h = np.where(odd, np.sin(np.pi * fb) ** .5 * (.4 + .6 * np.sin(np.pi * fa)), np.sin(np.pi * fa) ** .5 * (.4 + .6 * np.sin(np.pi * fb)))
    strand = np.where(odd, np.cos(2 * np.pi * fb * 5), np.cos(2 * np.pi * fa * 5))
    t.h = h * .32 + strand * .018 + t.noise(.2) * .003
    t.paint((70, 70, 74), (h - .65) * .40 + strand * .05 + t.cloud(20) * .05)
    t.rough = .82 + t.noise(.3) * .03
    t.cover((52, 50, 40), smooth(t.cloud(22), .5, 2.2) * (1.1 - h) * .7, .9)


def coil(t):
    """Windings of lacquered wire, side by side along u. The glow is the shader's."""
    k = round(t.mm / 1.25)
    f = (t.v * k + t.noise(20) * .03) % 1
    wire = np.sqrt(np.clip(1 - (2 * f - 1) ** 2, 0, 1))
    t.h = wire * .55
    t.paint((176, 196, 255), (wire - .75) * .45 + t.noise(6, .5, 4) * .03)
    t.rough = .24 + t.cloud(12) * .03 + (1 - wire) * .4
    t.metal = .6 * smooth(wire, .1, .5)


def bottle(t):
    """The Molotov's glass: nearly smooth, a slow wave of the mould, finger marks."""
    t.h = t.noise(22) * .05 + t.noise(6) * .004
    t.paint((122, 74, 30), t.cloud(60) * .03)
    smear = smooth(t.cloud(16), .5, 2.2)
    ridge = .5 + .5 * np.sin(2 * np.pi * (t.v * round(t.mm / .5) + t.noise(9) * 1.4))
    t.rough = .07 + smear * (.10 + .14 * ridge)
    s = t.scratches(20, 5, .03)
    t.cover((120, 160, 136), s * .35, .4)


def rag(t):
    """Cotton: a plain weave with uneven threads, petrol stains and a singed patch or two."""
    k = 2 * round(t.mm / .55 / 2)
    a, b = t.u * k + t.noise(9) * .16, t.v * k + t.noise(9) * .16
    odd = (np.floor(a) + np.floor(b)) % 2 == 0
    fa, fb = a % 1, b % 1
    h = np.where(odd, np.sin(np.pi * fb) ** .6 * (.45 + .55 * np.sin(np.pi * fa)), np.sin(np.pi * fa) ** .6 * (.45 + .55 * np.sin(np.pi * fb)))
    slub = np.where(odd, t.noise(.5, .5, 25), t.noise(.5, .5, 25).T)
    t.h = h * .14 + slub * .012 + t.cloud(24) * .10
    t.paint((206, 198, 172), (h - .65) * .30 + slub * .035 + t.cloud(30) * .03)
    t.rough = .92 + t.noise(.5) * .02
    f = t.cloud(26)
    ring = np.exp(-((f - .95) / .09) ** 2)
    t.cover((128, 104, 62), smooth(f, .85, 1.5) * .45 + ring * .22, .70)
    t.cover((46, 34, 24), smooth(t.cloud(30), 2.2, 3.0) * .6, .95)


def grenade(t):
    """Cast iron under olive paint: the sand mould's skin, paint gone from the high spots."""
    cast = t.noise(.9, .7) * .6 + t.noise(2.6) * .5
    t.h = cast * .022 - smooth(t.noise(1.1, .4), 2.0, 3.0) * .06
    t.paint((58, 58, 56), t.cloud(25) * .06 + cast * .03, t.cloud(35) * .009)
    t.rough = .68 + t.noise(.4) * .03
    bare = smooth(cast + t.cloud(18) * .8, 1.9, 2.5)
    t.cover((92, 92, 86), bare * .85, .46, .9)
    t.cover((84, 56, 36), smooth(-cast + t.cloud(14) * .7, 2.0, 2.9) * .6, .9, 0)


def wood(t):
    """Oiled walnut, the grain along u: for stocks and fore-ends."""
    k = round(t.mm / 9)
    ring = t.v * k + t.noise(70, .5, 5) * .75 + t.noise(18, .5, 8) * .10
    f = ring % 1
    late = smooth(f, .25, .92) * (1 - smooth(f, .94, 1.0))
    fibre, pore = t.noise(.35, .5, 40), smooth(t.noise(.28, .35, 26), 1.7, 2.6)
    t.h = -pore * .05 + fibre * .003 - late * .006
    t.paint((112, 72, 44), -late * .34 + fibre * .06 + t.cloud(60) * .06, t.cloud(45) * .03 + late * .04)
    t.cover((40, 24, 15), pore * .75)
    t.rough = .42 + pore * .35 + fibre * .02 + t.cloud(30) * .04
    s = t.scratches(12, 6, .08)
    t.h -= s * .02
    t.cover((150, 110, 76), s * .4, .6)


def brass(t):
    """Cartridge cases: drawn brass, a little tarnished."""
    draw, stain = t.noise(.12, .5, 50), smooth(t.cloud(12), .3, 2.2)
    t.h = draw * .0022
    t.paint((190, 150, 78), draw * .03 + t.cloud(20) * .03, t.cloud(20) * .02)
    t.rough = .24 + draw * .03 + stain * .18
    t.metal[:] = 1
    t.cover((122, 84, 46), stain * .45)
    s = t.scratches(90, 4, .03)
    t.h -= s * .004
    t.cover((224, 192, 124), s * .5, .2)


# name: (painter, the tile's edge in mm)
MATERIALS = {
    "wpn_blued": (blued, 200), "wpn_metal": (metal, 200), "wpn_dark": (dark, 100), "wpn_grip": (grip, 100),
    "wpn_grip_check": (check, 50), "wpn_tank": (tank, 200), "wpn_hose": (hose, 50), "wpn_coil": (coil, 50),
    "wpn_bottle": (bottle, 200), "wpn_rag": (rag, 100), "wpn_grenade": (grenade, 100), "wpn_wood": (wood, 200),
    "wpn_brass": (brass, 50),
}


def build(job):
    name, size, out, heights = job
    painter, mm = MATERIALS[name]
    t = Tile(name, mm, 2 * (size if mm >= 200 else size // 2))
    painter(t)
    for kind, px in zip(("color", "normal", "orm"), t.maps()):
        Image.fromarray(px).save(os.path.join(out, "%s_%s.png" % (name, kind)), optimize=True)
    if heights:
        lo, hi = t.h.min(), t.h.max()
        Image.fromarray(((t.h - lo) / (hi - lo) * 65535).astype(np.uint16)).save(os.path.join(heights, name + ".png"))
        with open(os.path.join(heights, name + ".txt"), "w") as fh:
            fh.write("%f" % (hi - lo))
    return "%-15s %d px, %d mm, relief %.3f mm" % (name, t.n // 2, mm, np.ptp(t.h))


def game_tiles(out, folder):
    """The colour maps as the game's detail tiles: assets/atlases/wpn_<material>.rgba.

    The game draws a weapon's material as its flat colour times a tiling tile (models.frag.glsl, uDetail): a texel is
    0.5 + (colour / the tile's mean colour - 1) / 2, so 0.5 leaves the colour alone and the swing of 2 the renderer
    sets gives back the map. One tile covers 1/32 of the model's unit, 130 mm: the 50 mm maps are laid 2 x 2 in it.
    """
    import struct
    os.makedirs(folder, exist_ok=True)
    for name, (_, mm) in MATERIALS.items():
        px = np.asarray(Image.open(os.path.join(out, name + "_color.png")).convert("RGB"), float)
        if mm <= 50:
            px = np.tile(px, (2, 2, 1))
        size = 512 if mm >= 200 else 256
        img = Image.fromarray(px.round().astype(np.uint8)).resize((size, size), Image.LANCZOS)
        px = np.asarray(img, float)
        mean = px.reshape(-1, 3).mean(0)
        tile = np.clip(0.5 + (px / mean - 1.0) / 2.0, 0, 1)
        rgba = np.concatenate([(tile * 255).round().astype(np.uint8), np.full((size, size, 1), 255, np.uint8)], -1)
        with open(os.path.join(folder, name + ".rgba"), "wb") as fh:
            fh.write(b"RGBA" + struct.pack("<II", size, size) + rgba.tobytes())
        print("%-15s %d px tile, mean colour %s" % (name, size, mean.round().astype(int)), flush=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", default=OUT)
    ap.add_argument("--size", type=int, default=1024, help="pixels of the 200 mm tiles; smaller tiles get half")
    ap.add_argument("--only", default="", help="names, comma separated")
    ap.add_argument("--heights", default="", help="a folder for 16-bit height maps too, for a preview render")
    ap.add_argument("--game", default=os.path.join(os.path.dirname(os.path.dirname(OUT)), "..", "assets", "atlases"),
                    help="where the game's own tiles (wpn_<material>.rgba) go; empty to skip")
    ap.add_argument("--jobs", type=int, default=min(8, os.cpu_count() or 1))
    a = ap.parse_args()
    for folder in filter(None, (a.out, a.heights)):
        os.makedirs(folder, exist_ok=True)
    names = [n for n in a.only.split(",") if n] or list(MATERIALS)
    with multiprocessing.Pool(a.jobs) as pool:
        for line in pool.imap(build, [(n, a.size, a.out, a.heights) for n in names]):
            print(line, flush=True)
    with open(os.path.join(a.out, "materials.json"), "w") as fh:
        json.dump({n: {"mm": mm, "maps": [n + "_color.png", n + "_normal.png", n + "_orm.png"]}
                   for n, (_, mm) in MATERIALS.items()}, fh, indent=1)
        fh.write("\n")
    if a.game and not a.only:
        game_tiles(a.out, os.path.normpath(a.game))


if __name__ == "__main__":
    main()
