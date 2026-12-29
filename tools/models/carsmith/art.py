"""The car art as the game holds it: every pixel of a sprite as its palette index, straight from the style file.

The atlases under build/atlases are the same pictures enlarged twice with a Lanczos filter: 179 colours become 7000,
the outline gets a soft edge, and a one-pixel line turns into a grey smear. What is measured should be measured here.

    idx        (rows, columns) of palette indices, row 0 the nose, 0 = no car
    palette    the 47 cars that are sold in colours share one palette whose indices are materials: see RAMPS
    deltas     the patches the game lays over the sprite: dents (0..4), brake light (5), headlight (6), door frames
               (7..14), roof light or siren (15, 16). A delta is the left lamp; the game mirrors it for the right one.

Positions come back in the unit styles.py is written in: the art rows and columns of the spec (`art_px`), which are
half pixels of the sprite; rows from the nose, columns from the centre line.
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, os.path.join(ROOT, "tools"))

# What an index of the shared palette is, by where the 47 cars use it (lacquer is the only ramp a remap recolours).
RAMPS = dict(metal=(1, 18), glass=(20, 35), lacquer=(36, 155), warm=(156, 174), dull=(175, 189), red=(194, 213),
             cream=(214, 224), tan=(225, 233), grey=(234, 254))
BRAKE, HEAD, ROOF = 5, 6, (15, 16)       # (17 and 18 are an ambulance's rear lamps, 15..20 a racer's decals)


class Style(object):
    def __init__(self, sty=None):
        import _toolpaths  # noqa: F401
        import car_atlas
        self.art = car_atlas.StyleArt(car_atlas.resolve_sty(sty))
        self.info = {c["model"]: c for c in self.art.cars}
        self._shared = None

    def indices(self, spec):
        idx, _true, w, h = self.art.pixels(spec["sprite"])
        return idx[:, :w][::-1].copy()

    def box(self, spec):
        """(row0, row1, col0, col1) of the drawn car in the sprite, both ends included."""
        on = self.indices(spec) > 0
        r, c = np.where(on.any(1))[0], np.where(on.any(0))[0]
        return int(r[0]), int(r[-1]), int(c[0]), int(c[-1])

    def to_art(self, spec, rows, cols):
        """Sprite pixel centres -> (art rows from the nose, art columns from the centre line)."""
        r0, r1, c0, c1 = self.box(spec)
        return (np.asarray(rows, float) - r0 + .5) * 2, (np.asarray(cols, float) + .5 - (c0 + c1 + 1) / 2.0) * 2

    def palettes(self, spec, every=False):
        """The sprite's own palette, then every paint the game can give it: none for a car of one colour, unless
        `every` asks for them all the same (lacquer.py finds a wreck's metal by what a paint would change)."""
        a = self.art
        true = a.car_base + spec["sprite"]
        out = [a.lut(a.own_palette(true))]
        if every or self.info[spec["car"]]["num_remaps"]:
            out += [a.lut(a.remap_palette(r)) for r in range(a.remap_count)]
        return out

    def shared(self, spec):
        """Whether the car is drawn in the palette whose indices are RAMPS."""
        a = self.art
        if self._shared is None:
            self._shared = a.lut(a.own_palette(a.car_base + 37)).tobytes()      # the A-Type's
        return a.lut(a.own_palette(a.car_base + spec["sprite"])).tobytes() == self._shared

    def pictures(self, spec, every=False):
        """Every colour variant as (n, art rows, art columns, 4): the layout sprite.Atlas.pictures gives, but each
        sprite pixel exactly twice as wide and long instead of filtered."""
        idx = self.indices(spec)
        r0, r1, c0, c1 = self.box(spec)
        cut = np.repeat(np.repeat(idx[r0:r1 + 1, c0:c1 + 1], 2, 0), 2, 1)
        return np.stack([p[cut] for p in self.palettes(spec, every)]).astype(float)

    def delta(self, spec, slot):
        """(touched, new index) of one patch, in the layout of `indices`; None if the sprite has none."""
        a = self.art
        _idx, true, w, h = a.pixels(spec["sprite"])
        data = a.delta(true, slot)
        if data is None:
            return None
        lo, hi = np.zeros(h * 256, np.uint8), np.full(h * 256, 255, np.uint8)
        a.apply_delta(lo, data, w, False)
        a.apply_delta(hi, data, w, False)
        touched = ~((lo == 0) & (hi == 255))
        cut = lambda v: v.reshape(h, 256)[:, :w][::-1].copy()
        return cut(touched), cut(np.where(touched, lo, 0))
