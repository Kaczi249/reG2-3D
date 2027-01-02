"""The body shell: one surface from the front bumper line to the tail, from sill to sill.

A cross-section is four parts, sill to centre line, and every part exists at every station:

    FLANK  sill -> fender crest      width from the sprite's outline W(z), height F(z)
    DECK   crest -> cabin base       the valley beside a 1940s bonnet, the flat shoulder of a modern one
    WALL   cabin base -> roof rail   the side glass; on a bonnet it is the bonnet's own side
    TOP    roof rail -> centre line  bonnet, windscreen, roof, rear screen and boot, one after the other

So the bonnet, the screens and the roof are the same strip of cells walking up and down the side elevation, which is
how a car body is drawn - and why there is no seam anywhere to hide.
"""
import numpy as np

from core import Surface, pchip, smoothstep, unit

FLANK, DECK, WALL, TOP = 0, 1, 2, 3
# Along the car: what a TOP cell is.
HOOD, SCREEN, ROOF, REAR, BOOT, NOSE, TAIL = range(7)


def gauss(y, sigma, x=None):
    """Gaussian smoothing on an even lattice with reflected ends; `sigma` in samples, a number or one per sample."""
    y = np.asarray(y, float)
    if np.ndim(sigma) == 0:
        if sigma <= 0:
            return y.copy()
        n = int(4 * sigma) + 1
        k = np.exp(-0.5 * (np.arange(-n, n + 1) / sigma) ** 2)
        pad = np.concatenate([2 * y[0] - y[1:n + 1][::-1], y, 2 * y[-1] - y[-n - 1:-1][::-1]])
        return np.convolve(pad, k / k.sum(), 'valid')
    out = y.copy()
    for i, s in enumerate(sigma):
        if s > 0.3:
            n = int(3 * s) + 1
            j = np.clip(np.arange(i - n, i + n + 1), 0, len(y) - 1)
            w = np.exp(-0.5 * ((np.arange(-n, n + 1)) / s) ** 2)
            out[i] = (y[j] * w).sum() / w.sum()
    return out


class Curve(object):
    """A function of z sampled densely, evaluated by interpolation."""
    N = 1200

    def __init__(self, z, v):
        self.z, self.v = np.asarray(z, float), np.asarray(v, float)

    def __call__(self, z):
        return np.interp(z, self.z, self.v)


class Outline2D(object):
    """The sprite's silhouette: the half width along the car and the curve of its two ends across it."""

    def __init__(self, spec, smooth=2.2, slack=0.0):
        """`slack`: four times the share of a sprite pixel a side may stand off the drawn edge to run straight (see _calm)."""
        self.L, self.W = spec["size_px"][1] / 64.0, spec["size_px"][0] / 64.0
        rows = np.array(spec["row_half_widths_px"], float)
        n = len(rows)
        self.rows = np.minimum(rows, self.W / 2)
        pad = np.concatenate([rows[:1], rows, rows[-1:]])
        med = np.median(np.stack([pad[:-2], pad[1:-1], pad[2:]]), 0)
        self.rz = -self.L / 2 + (np.arange(n) + 0.5) / n * self.L
        self.raw = np.minimum(med, self.W / 2)
        self.half = np.minimum(self._calm(gauss(self.raw, smooth), slack / 64.0), self.W / 2)

    def _calm(self, y, slack):
        """The smoothest side inside a band around the drawn one. An edge that steps out a pixel, back in and out again
        is how a straight wall looks in 64 dots a cell; followed faithfully it makes corrugated iron of a van. The band
        is a quarter of the slack to either side of the drawn edge, inside the pixel: a wall stepping a pixel in and
        out runs straight, and a waist drawn a pixel in for a third of the car stays a waist (a band a whole slack
        wide and lying outwards - as it was - filled every waist in: the Wellard's cabin stood 1.2 px outside its
        picture; pixelcheck.py counted 684 pixels too many on twelve cars, 254 without). It closes towards the ends,
        where the steps are the real rounding of the corners."""
        if not slack:
            return y
        n = len(y)
        room = np.clip((np.minimum(np.arange(n), n - 1 - np.arange(n)) - .05 * n) / (.05 * n), 0, 1) * slack
        lo, hi = y - .25 * room, np.minimum(y + .25 * room, max(self.raw.max(), y.max()))
        hi = np.maximum(hi, lo)
        out = y
        for sigma in (12.0, 7.0, 4.0):
            for _ in range(60):
                out = np.clip(gauss(out, sigma), lo, hi)
        return gauss(out, 2.0)

    def straighten(self, half):
        """One straight side, `half` wide, between the two ends as drawn: for a body whose picture steps in and out
        by more than its pixels explain. footprint.fit and belly.ease press the model onto this line."""
        d = self.L / 2 - np.abs(self.rz)
        on = np.where(self.rz < 0, smoothstep(.02, .20, d), smoothstep(.02, .10, d))
        self.half = self.half + (half - self.half) * on
        self.raw = np.where(on > .5, np.maximum(self.raw, self.half), self.raw)

    def width(self, z):
        return np.interp(z, self.rz, self.half)

    def end_curve(self, front, reach, xs):
        """How far behind the car's end the silhouette starts at each lateral position (0 at the foremost point)."""
        r = self.raw if front else self.raw[::-1]
        d = (np.arange(len(r)) + 0.5) / len(r) * self.L
        env = np.maximum.accumulate(np.concatenate([[0.0], r]))
        dd = np.concatenate([[0.0], d])
        x = np.asarray(xs)
        k = np.clip(np.searchsorted(env, x - 1e-6), 1, len(env) - 1)
        lo, hi = env[k - 1], env[k]
        v = dd[k - 1] + (dd[k] - dd[k - 1]) * np.clip((x - lo) / np.maximum(hi - lo, 1e-6), 0, 1)
        return np.minimum(v, reach)


class Region(object):
    def __init__(self, phi, mask=None):
        self.phi, self.mask = phi, mask


DOME_RAIL = .78         # where the edge of the roof lies on the arch of a `dome`, as a share of its half width


class Hull(object):
    """Style fields (heights as shares of H above the ground, lengths in cells) -> the grid surface. See styles.py."""

    def __init__(self, st, out, z0=None, z1=None):
        self.st, self.o = st, out
        L = out.L
        self.z0 = -L / 2 if z0 is None else z0
        self.z1 = L / 2 if z1 is None else z1
        self.H = st["H"]
        self._curves()
        self._grid()

    # -- the drawing ------------------------------------------------------
    def _curves(self):
        st, H, o = self.st, self.H, self.o
        z = np.linspace(self.z0, self.z1, Curve.N)
        dz = z[1] - z[0]
        zc, zh, zr, zt = st["zc"], st["zh"], st["zr"], st["zt"]
        self.zc, self.zh, self.zr, self.zt = zc, zh, zr, zt
        a, b = self.z0, self.z1

        def knots(pairs, scale=1.0):
            p = sorted(pairs)
            keep = [p[0]]
            for q in p[1:]:
                if q[0] > keep[-1][0] + 1e-4:
                    keep.append(q)
            return pchip([q[0] for q in keep], [q[1] * scale for q in keep], z)

        # The centre line, seen from the side.
        hood = knots([(a, st["nose_h"]), (a + (zc - a) * 0.45, st["nose_h"] + (st["cowl_h"] - st["nose_h"]) * st["hood_arch"]),
                      (zc, st["cowl_h"]), (b, st["cowl_h"])], H)
        zp = zh + (zr - zh) * st["roof_peak"]
        roof = knots([(a, st["head_h"]), (zh, st["head_h"]), (zp, 1.0), (zr, st["rear_h"]), (b, st["rear_h"])], H)
        boot = knots([(a, st["boot_h"]), (zt, st["boot_h"]), (zt + (b - zt) * 0.55, st["boot_h"] + (st["tail_h"] - st["boot_h"]) * (1 - st["boot_arch"])),
                      (b, st["tail_h"])], H)
        t = np.clip((z - zc) / max(zh - zc, 1e-4), 0, 1)
        s = np.clip((z - zr) / max(zt - zr, 1e-4), 0, 1)
        ws = hood * 0 + st["cowl_h"] * H + (st["head_h"] - st["cowl_h"]) * H * (t + st["ws_bulge"] * t * (1 - t))
        rs = st["boot_h"] * H + (st["rear_h"] - st["boot_h"]) * H * ((1 - s) + st["rs_bulge"] * s * (1 - s))
        ease = self._ease(z, st["ease"] / dz)
        hood, boot = ease(hood, a, zc), ease(boot, zt, b)
        C = np.where(z < zc, hood, np.where(z < zh, ws, np.where(z < zr, roof, np.where(z < zt, rs, boot))))
        # The three corners of the side elevation are rounded one by one, each with its own radius: the curve is
        # exchanged for its smoothed self round the corner and nowhere else. (One pass with a radius that varied
        # along the car left a kink where the radius ran out.)
        for z0, r in ((zh, st["roof_round"]), (zr, st["rear_round"]), (zt, st["base_round"])):
            if r > 0:
                w = 1 - smoothstep(2.2 * r, 3.6 * r, np.abs(z - z0))
                C = C + w * (gauss(C, r / dz) - C)
        if st["canvas"]:        # cloth hangs a little between its hoops
            u = np.clip((z - zh) / (zr - zh), 0, 1) * st["canvas"]
            self.sag = np.sin(np.pi * (u % 1.0)) ** 2 * (u > 0) * (u < st["canvas"])
            C = C - .0050 * self.sag
        self.C = Curve(z, C)
        up = np.clip((z - zc) / max(zh - zc, 1e-4), 0, 1) * np.clip((zt - z) / max(zt - zr, 1e-4), 0, 1)
        up = gauss(up, .018 / dz)        # (its two corners were two kinks in the roof rail)
        self.up = Curve(z, up)
        crown = np.where(z < 0.5 * (zc + zr), st["hood_crown"] + (st["roof_crown"] - st["hood_crown"]) * up,
                         st["boot_crown"] + (st["roof_crown"] - st["boot_crown"]) * up) * H
        if not st["box"]:      # the roof flattens towards the rear pane, which needs height at its sides
            crown = crown * (1 - st["rear_flat"] * smoothstep(zp, zr, z) * (z < zt + .1))
        E = C - crown
        # The deck line the cabin stands on.
        zwf, zwr = st["zwf"], st["zwr"]
        belt = st["belt_h"] * H
        base = knots([(a, st["valley_f"]), (zwf, st["valley_f"]), (zc - 0.02, st["valley_c"]), (zc + st["bow"] + 0.02, st["belt_h"]),
                      (0.5 * (zc + zt), st["belt_h"]), (zt - 0.03, st["belt_r"]), (max(zwr + 0.03, zt + 0.03), st["valley_r"]), (b, st["valley_r"] + st["tail_h"] - st["boot_h"])], H)
        B = np.minimum(ease(base, a, b, .5), E - 0.0015)
        B = ease(B, a, zc - .02)
        self.B, self.E = Curve(z, B), Curve(z, np.maximum(E, B + 0.0015))
        self.belt = belt
        # Fender crest.
        F = knots([(a, st["fend_nose"]), (zwf - 0.01, st["fend_f"]), (min(zc + 0.03, st["zwf"] + 0.34 * o.L), st["fend_m"]),
                   (0.5 * (zwf + zwr) + 0.05, st["fend_m"]), (zwr - 0.015, st["fend_r"]), (b, st["fend_tail"])], H)
        self.F = Curve(z, ease(F, a, b))
        W = o.width(z)
        ends = 0.075 * min(1.0, o.L)
        self.We0, self.We1 = float(o.width(self.z0 + ends)), float(o.width(self.z1 - ends))
        W = np.where(z < self.z0 + ends, np.maximum(W, self.We0 * (1 - 0.0 * (z - self.z0))), W)
        if st["tail_from_sprite"]:
            W = np.where(z > self.z1 - ends, np.maximum(W, self.We1), W)
        W = gauss(W, st["flank_smooth"] / dz)
        if st["flank_flat"]:
            m = (z > self.z0 + 0.1) & (z < self.z1 - 0.1)
            top = np.percentile(W[m], 70)
            W = np.where(m, W + (top - W) * st["flank_flat"], W)
            W = gauss(W, 0.02 / dz)
        W = np.minimum(W, o.W / 2 - st["skin"])
        self.W = Curve(z, W)
        # A fender's trailing edge sweeps back towards the sill: the lower flank reads a widened copy of the outline.
        n = int(st["fender_sweep"] / dz)
        if n > 0:
            pad = np.pad(W, n, mode='edge')
            wide = np.max(np.lib.stride_tricks.sliding_window_view(pad, 2 * n + 1), 1)
            self.Wlow = Curve(z, gauss(wide, 0.35 * n))
        else:
            self.Wlow = self.W
        cw, rw = st["cab_w"], st["roof_w"]
        plan = st.get("plan")
        if plan is not None:    # the cabin's foot as the sprite draws it, row by row (trace.py)
            pz, proof, pcab = plan
            g0, g1 = zc + st["bow"] + 0.015, zt - st["rbow"] - 0.02
            mid = [(float(q), float(v)) for q, v in zip(pz[::3], pcab[::3]) if g0 + .012 < q < g1 - .012]
            G = knots([(a, st["hood_wn"]), (a + 0.04, st["hood_wn"])] + st["hood_rows"] + [(zc - 0.02, st["hood_wc"]), (g0, float(pcab[0]))] + mid
                      + [(g1, float(pcab[-1])), (zt + 0.05, min(st["boot_w"], float(pcab[-1]) * .95)), (b, min(st["boot_wt"], float(pcab[-1]) * .80))])
        else:
            G = knots([(a, st["hood_wn"]), (a + 0.04, st["hood_wn"])] + st["hood_rows"] + [(zc - 0.02, st["hood_wc"]), (zc + st["bow"] + 0.015, cw),
                       (0.5 * (zc + zt), cw), (zt - st["rbow"] - 0.02, st["cab_wr"]), (zt + 0.05, st["boot_w"]), (b, st["boot_wt"])])
        if st["cone"]:          # the cabin runs out to a point at the foot of the rear screen, seen from above
            t = np.clip((z - st["cone"][0]) / (zt - st["cone"][0]), 0, 1)
            G = np.where(z > st["cone"][0], np.maximum(cw * (1 - t ** st["cone"][1]), st["cone"][2]), G)
            if st["cone_rows"]:         # ... along the points read off the sprite
                q = np.array(st["cone_rows"])
                G = np.where(z > q[0, 0], pchip(q[:, 0], q[:, 1], np.clip(z, q[0, 0], q[-1, 0])), G)
            G = gauss(G, .010 / dz)
        elif plan is None:
            G = ease(G, a, b, .5)
        else:                   # (the traced foot of the cabin stays; the bonnet and the boot run into it)
            G = ease(ease(G, a, g0, .5), g1, b, .5)
        cap = W - st["shoulder"]
        G = np.minimum(G, cap)
        if not st["cone"]:
            G = self._glass_house(z, G, cap, dz)
        self.G = Curve(z, G)
        Rk = knots([(a, 0.0), (zc, 0.0), (zh, 1.0), (zr, 1.0), (zt, 0.0), (b, 0.0)])
        if st["box"] and st["roof_even"]:       # (a box ends before its rear screen would: the knots behind it drew the roof wider and wider)
            Rk = knots([(a, 0.0), (zc, 0.0), (zh, 1.0), (b, 1.0)])
        roofw = knots([(a, st["roof_wf"]), (zh, st["roof_wf"]), (st["z"](st["roof_from"]) if st["roof_from"] else zp, rw), (zr, st["roof_wr"]), (b, st["roof_wr"])])
        if plan is not None:    # ... and the roof rail: one shallow arc through the traced rows
            # The two ends of the lit patch are the rounded corners of the roof, which the bow of the screens draws:
            # followed row by row they pinched the roof in front of both screens.
            core = (pz > zh + .18 * (zr - zh)) & (pz < zr - .18 * (zr - zh))
            if core.sum() >= 5:
                k = np.polyfit(pz[core], proof[core], 2)
                if k[0] > 0:
                    k = np.concatenate([[0], np.polyfit(pz[core], proof[core], 1)])
                arc = np.polyval(k, np.clip(z, zh, zr))
                # (the fitted arc falls away too fast at its two ends; the head of the windscreen is nearly as wide as the roof)
                head = 1 - smoothstep(zh, zh + .45 * (zr - zh), z)
                roofw = np.maximum(arc, (.88 + (st["straight"][0] - .88) * head) * arc.max())
            if st["roof_even"]:         # (a stretched roof: both edges run parallel, whatever the lit patch does)
                roofw = np.full_like(z, np.median(proof[core] if core.any() else proof) if st["roof_even"] is True else st["roof_even"] * st["cx"])
        if st["roof_fill"]:      # a round cabin: the roof is nowhere narrower than its foot less this (upright pillars)
            roofw = np.maximum(roofw, G - st["roof_fill"])
        inset = np.clip((np.maximum(E, B) - B) / (0.12 * H), 0, 1) * 0.006
        R = (G - inset) * (1 - Rk) + np.minimum(roofw, G - 0.004) * Rk
        if plan is not None and not st["box"]:
            # Behind a traced roof the rail runs from the roof's width to the cabin's foot: narrow at the head of the
            # rear screen and wide again at its foot, a waist that showed as a notch under the rear window. It is
            # exchanged for its smoothed self there, as the centre line's corners are.
            r = max(.5 * (zt - zr), .02)
            w = smoothstep(zr - 2.2 * r, zr - .8 * r, z) * (1 - smoothstep(zt + .8 * r, zt + 2.2 * r, z))
            R = R + w * (np.minimum(gauss(R, 1.1 * r / dz), R + .02) - R)
        if st["canvas"]:
            R = R - .0022 * self.sag
        self.dome = None
        if st["dome"]:          # the tail of the cabin as one arch from foot to foot (see _section); its "roof rail" is a point on it
            self.dome = Curve(z, smoothstep(st["dome"][0], st["dome"][1], z))
            w, rise = self.dome(z), np.maximum(C - B, .0015)
            R = R + w * (DOME_RAIL * G - R)
            self.E = Curve(z, np.maximum(self.E(z) + w * (B + rise * (1 - DOME_RAIL ** 2) ** .5 - self.E(z)), B + .0010))
        self.R = Curve(z, R)
        lateral = np.linspace(0, o.W / 2, 60)
        f = o.end_curve(True, ends, lateral)
        r = o.end_curve(False, ends, lateral)
        w = 1.6
        self.zf = Curve(lateral, gauss(np.concatenate([f[::-1], f]), w)[60:] * st["nose_curve"])
        self.zr_ = Curve(lateral, gauss(np.concatenate([r[::-1], r]), w)[60:] * st["tail_curve"] if st["tail_from_sprite"] else lateral * 0)
        # The corner of the nose stays ahead of the front arch (and the tail's behind the rear one).
        if not st["body_rows"]:       # (wheels that stand outside the body leave its corners alone)
            ra = st["wheel"] * st["arch"] + .020
            for c, room in ((self.zf, st["zwf"] - ra - (self.z0 + st["nose_in"] + st["nose_d"])), (self.zr_, (self.z1 - st["tail_in"] - st["tail_d"]) - st["zwr"] - ra)):
                room, top = max(room, .004), c.v.max()
                if c is self.zr_ and not st["tail_from_sprite"]:
                    continue
                if top > room:
                    c.v = np.where(c.v > room * .5, room * .5 + (c.v - room * .5) * (room * .5) / max(top - room * .5, 1e-6), c.v)
        self._ends()

    def _glass_house(self, z, G, cap, dz):
        """The cabin's side in plan as one shallow arc. Glass is flat or bent one way: where the wall followed the
        waist of the sprite's outline, every side window came out as a wave."""
        st = self.st
        a, b = self.zc + st["bow"] + .015, min(self.zt - max(st["rbow"], 0) - .02, self.z1 - .05)
        m = (z >= a) & (z <= b)
        if m.sum() < 30:
            return G
        k = np.polyfit(z[m], G[m], 2)
        if k[0] > 0:                    # hollow: a straight side instead
            k = np.concatenate([[0], np.polyfit(z[m], G[m], 1)])
        if st["box"] or st["roof_even"]:        # a van is a box, and so is a stretched cabin: both sides run parallel
            k = np.array([0, 0, np.percentile(G[m], 40)])
        arc = np.polyval(k, z)
        core = (z >= a + .1 * (b - a)) & (z <= b - .1 * (b - a))
        arc = arc - np.clip((arc - cap)[core].max(), 0, .015)
        t = smoothstep(a - .02, a + .03, z) * (1 - smoothstep(b - .03, b + .02, z))
        return np.minimum(gauss(G * (1 - t) + arc * t, .008 / dz), cap)

    def _ends(self):
        """The lattice bends round the two ends (zf, zr_), which moves a point of the flank along the car. Its width has to
        be the outline's where it lands: read at the station, the taper of a tail counted twice and left a hollow there."""
        st = self.st
        z, reach = self.W.z, st["end_reach"]
        tf = smoothstep(self.z0 + st["nose_in"] + st["nose_d"] + reach, self.z0 + st["nose_in"] + st["nose_d"], z)
        b = self.z1 - st["tail_in"] - st["tail_d"]
        tr = smoothstep(b - reach, b, z)
        for c in ((self.W,) if self.Wlow is self.W else (self.W, self.Wlow)):
            w = c.v
            for _ in range(8):
                w = .5 * w + .5 * np.interp(z + self.zf(w) * tf - self.zr_(w) * tr, z, c.v)
            c.v = gauss(w, .010 / (z[1] - z[0]))

    @staticmethod
    def _ease(z, sigma):
        """-> ease(v, a, b, k): the curve v smoothed between a and b by k * `sigma` samples; both end points stay. The knots
        of the drawing board are joined by cubics whose curvature jumps at every knot, and a bonnet shows each jump as a
        crumple in its reflections."""
        def ease(v, a, b, k=1.0):
            i, j = np.searchsorted(z, a), np.searchsorted(z, b)
            s = min(sigma * k, (j - i) / 9.0)
            if s < 1:
                return v
            v = v.copy()
            v[i:j] = gauss(v[i:j], s)
            return v
        return ease

    # -- the lattice ------------------------------------------------------
    def _section(self, z):
        """Half section at stations z -> (len(z), rows, 3) without the ends' shaping; rows run sill -> centre."""
        st = self.st
        nf, nd, nw, nt = st["rows"]
        W, G, R = self.W(z)[:, None], self.G(z)[:, None], self.R(z)[:, None]
        F, B, E, C = self.F(z)[:, None], self.B(z)[:, None], self.E(z)[:, None], self.C(z)[:, None]
        Wl = self.Wlow(z)[:, None]
        sill = st["sill"] * self.H
        F = np.maximum(F, sill + 0.05)
        rf = np.minimum(st["fend_round"], (W - G) * 0.92)
        xf = W - rf
        ym = sill + (F - sill) * st["waist"]
        # FLANK: a straight-ish lower panel, then a superellipse over the shoulder.
        k = max(2, int(round(nf * 0.45)))
        s = np.linspace(0, 1, k + 1)[None, :-1]
        x1 = Wl - st["tuck"] * (1 - s) ** 2
        y1 = sill + (ym - sill) * s
        q = np.linspace(0, np.pi / 2, nf - k + 1)[None, :]
        e = st["shoulder_exp"]
        frac = np.sin(q) ** e
        Wq = Wl + (W - Wl) * np.clip(frac * 1.6, 0, 1)
        x2 = xf + (Wq - xf) * np.cos(q) ** e
        y2 = ym + (F - ym) * frac
        # DECK
        s = np.linspace(0, 1, nd + 1)[None, 1:]
        blend = 0.5 - 0.5 * np.cos(np.pi * s)
        blend = blend * st["valley_round"] + s * (1 - st["valley_round"])
        x3 = xf + (G - xf) * s
        y3 = F + (B - F) * blend
        # WALL
        s = np.linspace(0, 1, nw + 1)[None, 1:]
        tall = np.clip((E - B) / (0.2 * self.H), 0, 1)
        glass = getattr(self, "glass", None)
        if glass is not None and st["glass_lean"] and nw >= 6:
            # Seen from above the sprite's side glass fills the whole band between the cabin's foot and the roof: the
            # wall leans in where the glass is, and stands nearly upright under the sill and at the roof rail. Leaning
            # evenly, the panes were two thirds of the band (pixelcheck.py: 3221 of 4462 glass pixels without a pane).
            # Two rows of the lattice lie on the glass's own two edges, where the wall turns.
            gl = st["glass_lean"]
            hgt = np.maximum(E - B, 1e-4)
            s0 = np.clip((glass[0](z)[:, None] - B) / hgt, .05, .45)
            s1 = np.clip((glass[1](z)[:, None] - B) / hgt, .55, .95)
            k = np.arange(nw - 2)[None] / float(nw - 3)
            own = np.concatenate([s0 / 2, s0 + (s1 - s0) * k, s1 * 0 + 1], 1)
            on = tall * smoothstep(.6, 1, self.up(z))[:, None]
            s = s + on * (own - s)
            u = np.clip((s - s0) / (s1 - s0), 0, 1)
            lean = s ** st["tumble_exp"]
            lean = lean + on * (gl * u + (1 - gl) * s - lean)
        else:
            lean = s ** st["tumble_exp"]
        x4 = G + (R - G) * lean + st["wall_bulge"] * 4 * s * (1 - s) * tall
        y4 = B + (E - B) * s
        # TOP
        s = np.linspace(0, 1, nt + 1)[None, 1:]
        up = self.up(z)[:, None]
        p = st["hood_exp"] + (st["roof_exp"] - st["hood_exp"]) * smoothstep(0, 1, up)
        w = 1 - s ** (1.0 + 0.35 * up)
        w = np.cos(s * np.pi / 2) * (0.35 * up) + (1 - s) * (1 - 0.35 * up)
        x5 = R * w
        y5 = E + (C - E) * (1 - w ** p)
        if self.dome is not None:
            # Wall and roof are two curves that meet at the rail. Where the cabin narrows to a point the one turned against the
            # other and the sheet metal between them came out in waves; here both lie on one half ellipse over the foot.
            on, edge, rise = self.dome(z)[:, None], np.arccos(DOME_RAIL), np.maximum(C - B, .0015)
            for xy, a in (((x4, y4), edge * np.linspace(0, 1, nw + 1)[None, 1:]), ((x5, y5), edge + (np.pi / 2 - edge) * s)):
                xy[0][:] = xy[0] + on * (G * np.cos(a) - xy[0])
                xy[1][:] = xy[1] + on * (B + rise * np.sin(a) - xy[1])
        # The pressed spine: the middle of the bonnet, and half as much of the boot, stands up in a soft ridge.
        on = smoothstep(self.zc - .01, self.zc - .10, z) + (0 if st["box"] or st["even"] else .5 * smoothstep(self.zt + .01, self.zt + .08, z))
        y5 = y5 + st["ridge"] * on[:, None] * np.exp(-(w / .24) ** 2)
        x = np.concatenate([np.broadcast_to(a, (len(z), a.shape[1])) for a in (x1, x2, x3, x4, x5)], 1)
        y = np.concatenate([np.broadcast_to(a, (len(z), a.shape[1])) for a in (y1, y2, y3, y4, y5)], 1)
        self.k_crest, self.k_base, self.k_edge = nf, nf + nd, nf + nd + nw
        return x, y

    def _stations(self):
        st = self.st
        z0, z1 = self.z0 + st["nose_in"] + st["nose_d"], self.z1 - st["tail_in"] - st["tail_d"]
        self.zn, self.ztl = z0, z1
        marks = [z0, self.zc, self.zh, self.zr, self.zt, z1]
        marks = [m for i, m in enumerate(marks) if i in (0, 5) or z0 + 0.012 < m < z1 - 0.012]
        step = st["step"]
        zs = []
        for a, b in zip(marks[:-1], marks[1:]):
            n = max(2, int(np.ceil((b - a) / step)))
            zs.extend(np.linspace(a, b, n + 1)[:-1])
        zs.append(marks[-1])
        zs = np.array(zs)
        # The edges of the doors lie on stations: a shut line is narrower than a cell and would fall between two.
        for d in st.get("door_marks") or ():
            i = int(np.argmin(np.abs(zs - d)))
            if 0 < i < len(zs) - 1 and np.abs(zs[i] - np.array(marks)).min() > 1e-6 and zs[i - 1] + .004 < d < zs[i + 1] - .004:
                zs[i] = d
        return zs

    def _grid(self):
        st = self.st
        z = self._stations()
        nc = st["cap_rows"]
        self.nc = nc
        x, y = self._section(z)
        n, m = x.shape
        zz = np.repeat(z[:, None], m, 1)
        # The screens bow: their corners are set back (front) or forward (rear) of the middle.
        base_x = np.maximum(self.G(z)[:, None], 1e-3)
        s = np.clip(np.abs(x) / base_x, 0, 1)
        fade = np.ones(m)
        fade[:self.k_crest + 1] = 0
        d = self.k_base - self.k_crest
        fade[self.k_crest:self.k_base + 1] = smoothstep(0, 1, np.arange(d + 1) / float(d))
        s = np.where(np.arange(m)[None] <= self.k_base, fade[None], s ** st["bow_exp"]) * fade[None]
        reach_f = max(0.05, 2.0 * st["bow"])
        # (ahead of the screen no further than the nose: the Meteor's bow reached past it, and the edges of its bonnet stood
        # back from its wings in the face of the nose as two deep clefts)
        ahead = min(reach_f, max(self.zc - self.zn, .05))
        wf = np.where(z < self.zc, smoothstep(self.zc - ahead, self.zc, z), 1 - smoothstep(self.zh, self.zh + reach_f * 1.2, z))
        reach_r = max(0.05, 2.0 * abs(st["rbow"]))
        wr = np.where(z < self.zr, smoothstep(self.zr - reach_r, self.zr, z), 1 - smoothstep(self.zt, self.zt + reach_r, z))
        top_f = st["bow"] * (1 - st["head_bow"] * np.clip((z - self.zc) / max(self.zh - self.zc, 1e-3), 0, 1))
        zz = zz + s * (wf * top_f)[:, None] - s * (wr * st["rbow"])[:, None]
        # The height of a bowed point is still its station's; only the bonnet and boot under it move along.
        # The ends: the front follows the sprite's own front edge, then rolls down into a face.
        reach = st["end_reach"]
        tf = smoothstep(self.zn + reach, self.zn, z)[:, None]
        tr = smoothstep(self.ztl - reach, self.ztl, z)[:, None]
        zz = zz + self.zf(np.abs(x)) * tf - self.zr_(np.abs(x)) * tr

        # Between the bonnet's snout and the wings with the lamps the face stands back (`nose_cleft`): three rounded bodies
        # side by side, as the sprites shade them, and not one wall with a lamp at either end.
        foot, xv = st["nose_c"] * self.H, st["nose_cleft_x"] * self.We0
        cleft = lambda xx, yy: st["nose_cleft"] * np.exp(-((np.abs(xx) - xv) / (.19 * self.We0)) ** 2) * smoothstep(foot, foot + .18 * self.H, yy)
        rake = lambda yy: st["nose_rake"] * np.maximum(yy - foot, 0)
        flat = zz[0].copy()
        zz = zz + (rake(y) + cleft(x, y)) * (1 - smoothstep(0, .28, zz - flat))

        def cap(i, sign, D, e, yc, ends, tuck, lean):
            xs, ys, zs = x[i], y[i], zz[i] if sign > 0 else flat
            out = []
            yc = yc * self.H
            for a in np.linspace(0, np.pi / 2, nc + 1)[1:]:
                c, sn = np.cos(a) ** e, np.sin(a) ** e
                yy = yc + (ys - yc) * c
                xx = xs * (1 - tuck * (1 - c))
                out.append((xx, yy, zs + sign * (D * sn - lean * (yy - yc))))
            return out if sign > 0 else [(a, b, c + rake(b) + cleft(a, b)) for a, b, c in out]
        front = cap(0, -1, st["nose_d"], st["nose_exp"], st["nose_c"], self.zf, st["nose_tuck"], st["nose_lean"])[::-1]
        rear = cap(-1, 1, st["tail_d"], st["tail_exp"], st["tail_c"], self.zr_, st["tail_tuck"], st["tail_lean"])
        X = np.concatenate([[f[0] for f in front], x, [f[0] for f in rear]])
        Y = np.concatenate([[f[1] for f in front], y, [f[1] for f in rear]])
        Z = np.concatenate([[f[2] for f in front], zz, [f[2] for f in rear]])
        half = np.stack([X, Y, Z], -1)
        if st["fair"] or st["hood_fair"]:
            half[..., 1] = self._faired(half, z)
        left = half[:, :-1].copy()
        left[..., 0] *= -1
        full = np.concatenate([half, left[:, ::-1]], 1)
        self.m = m
        nu, nv = full.shape[:2]
        self.zs = np.concatenate([np.full(nc, z[0]), z, np.full(nc, z[-1])])
        # What each cell is.
        part = np.zeros(nv - 1, int)
        h = np.array([FLANK] * self.k_crest + [DECK] * (self.k_base - self.k_crest) + [WALL] * (self.k_edge - self.k_base)
                     + [TOP] * (m - 1 - self.k_edge))
        part[:m - 1], part[m - 1:] = h, h[::-1]
        mid = 0.5 * (self.zs[:-1] + self.zs[1:])
        zone = np.select([mid < self.zc, mid < self.zh, mid < self.zr, mid < self.zt], [HOOD, SCREEN, ROOF, REAR], BOOT)
        zone[:nc] = NOSE
        zone[nu - 1 - nc:] = TAIL
        self.part, self.zone = part, zone
        tags = part[None, :] + 10 * zone[:, None]
        # Creases: the cabin's foot, the cowl and the foot of the rear screen.
        cu, cv = np.zeros((nu, nv), bool), np.zeros((nu, nv), bool)
        # (sharp only where the wall really stands on the deck; a bonnet blends into its valley)
        wall = (self.E(self.zs) - self.B(self.zs)) > st["foot_crease"] * self.H
        inside = np.ones(nu, bool)
        inside[:nc + 1] = inside[nu - nc - 1:] = False
        for j in (self.k_base, nv - 1 - self.k_base):
            cv[:, j] = wall & inside
        for zz_, on in ((self.zc, st["cowl_crease"]), (self.zt, st["base_round"] <= 0)):
            if on:
                i = int(np.argmin(np.abs(self.zs - zz_)))
                cu[i, self.k_base:nv - self.k_base] = True
        self.surface = Surface(full, crease=(cu, cv), tags=tags)
        if self.surface.n[nu // 2, m - 1, 0, 0, 1] < 0:      # the lattice is left-handed: face the normals outwards
            self.surface.n = -self.surface.n

    def _faired(self, half, z):
        """The heights of the lattice with the roof straightened, as a panel beater does it.

        The section curves are smooth one by one, but their knots, the crown that changes from bonnet to roof and the
        bow of the screens fall on different stations: together they left shallow waves of three to six pixels, which
        only show when the light runs over them. The roof is exchanged for the sheet that bends least while it stays
        near the drawn one: waves shorter than about six times `st["fair"]` (cells) go, the arch of the panel stays.
        The roof rail and the heads of both screens do not move. (The boot is eased along the car, see _ease.)"""
        st, nc = self.st, self.nc
        Y = half[..., 1].copy()
        at = lambda q: nc + int(np.argmin(np.abs(z - q)))
        h, r = at(self.zh), at(self.zr)
        if st["fair"] and not st["canvas"] and r - h >= 5:
            Y[h:r + 1, self.k_edge:] = self._sheet(half[h:r + 1, self.k_edge:], Y[h:r + 1, self.k_edge:], st["fair"])
        # The bonnet with the valleys beside it, from the crest of one wing to the other (turn 1224): one pressed sheet, without the
        # dents and the hard folds where the curves of bonnet, valley and wing meet.
        c = at(self.zc)
        if st["hood_fair"] and c - nc >= 4:
            Y[nc:c + 1, self.k_crest:] = self._sheet(half[nc:c + 1, self.k_crest:], Y[nc:c + 1, self.k_crest:], st["hood_fair"])
        return Y

    @staticmethod
    def _sheet(p, y, reach):
        """Least bending of the lattice piece `p` (stations, rows up to the centre line, 3) near its heights `y`, its end
        stations and its first row held. Across the centre line the sheet goes on as its own mirror image."""
        a, b = y.shape
        idx = np.arange(a * b).reshape(a, b)
        dz = np.maximum(np.linalg.norm(np.diff(p, axis=0), axis=2), 1e-5)
        ds = np.maximum(np.linalg.norm(np.diff(p, axis=1), axis=2), 1e-5)
        A = np.zeros((a * b, a * b))

        def bend(u, v, w, h1, h2, area):
            """Adds area * (second difference)^2 of the points u, v, w."""
            k = np.stack([2 / (h1 * (h1 + h2)), -2 / (h1 * h2), 2 / (h2 * (h1 + h2))])
            q = np.stack([u, v, w])
            for i in range(3):
                for j in range(3):
                    np.add.at(A, (q[i].ravel(), q[j].ravel()), (k[i] * k[j] * area).ravel())
        wz = np.zeros((a, b)); wz[:-1] += dz / 2; wz[1:] += dz / 2
        ws = np.zeros((a, b)); ws[:, :-1] += ds / 2; ws[:, 1:] += ds / 2
        cell = wz * ws
        bend(idx[:-2], idx[1:-1], idx[2:], dz[:-1], dz[1:], cell[1:-1])
        bend(idx[:, :-2], idx[:, 1:-1], idx[:, 2:], ds[:, :-1], ds[:, 1:], cell[:, 1:-1])
        bend(idx[:, -2], idx[:, -1], idx[:, -2], ds[:, -1], ds[:, -1], cell[:, -1])
        A *= reach ** 4
        A[np.arange(a * b), np.arange(a * b)] += cell.ravel()
        held = np.zeros((a, b), bool)
        held[0] = held[-1] = held[:, 0] = True
        k, f = held.ravel(), ~held.ravel()
        out = y.ravel().copy()
        out[f] = np.linalg.solve(A[np.ix_(f, f)], (cell * y).ravel()[f] - A[np.ix_(f, k)] @ out[k])
        return out.reshape(a, b)

    # -- queries ----------------------------------------------------------
    def top_y(self, x, z):
        hit = self.surface.cast((x, 5.0, z), (0, -1, 0))
        return hit if hit else (np.array([x, float(self.C(z)), z]), np.array([0, 1.0, 0]))

    def side(self, sign, y, z):
        hit = self.surface.cast((sign * 5.0, y, z), (-sign, 0, 0))
        return hit if hit else (np.array([sign * float(self.W(z)), y, z]), np.array([sign, 0, 0.0]))

    def front(self, x, y):
        hit = self.surface.cast((x, y, -5.0), (0, 0, 1))
        return hit

    def back(self, x, y):
        return self.surface.cast((x, y, 5.0), (0, 0, -1))

    def mask(self, parts=None, zones=None):
        pm = np.ones_like(self.part, bool) if parts is None else np.isin(self.part, parts)
        zm = np.ones_like(self.zone, bool) if zones is None else np.isin(self.zone, zones)
        return zm[:, None] & pm[None, :]
