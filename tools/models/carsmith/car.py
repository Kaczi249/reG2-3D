"""A car from its spec and its style: the hull, what is cut out of it, and what is hung on it."""
import copy

import numpy as np

import parts as P
from core import Mesh, Outline, frame, rmin, rounded_box, rrect, circle, smin, smoothstep, sweep, unit
from interior import shell_half
from hull import BOOT, Curve, DECK, FLANK, HOOD, Hull, NOSE, Outline2D, REAR, ROOF, Region, SCREEN, TAIL, TOP, WALL, gauss
from uv import Sheet

GAP = .0032


def doors_of(spec):
    """The measured side doorways, left and right made symmetric: [{index, side, z0, z1, ...}] front to rear."""
    out = []
    for d in spec.get("door_art") or []:
        if "z0" not in d or d.get("kind") in ("none", "hatch", "rear-swing", "ramp"):
            continue
        out.append(dict(index=d["door"], side=1 if d["side"] == "right" else -1, z0=float(d["z0"]), z1=float(d["z1"]), kind=d["kind"],
                        hinge=d.get("hinge_end") or "front", slide=d.get("slide_cells"), angle=(d.get("leaf_deg") or [70])[-1]))
    R, L = [sorted([d for d in out if d["side"] == s], key=lambda d: d["z0"]) for s in (1, -1)]
    if len(R) == len(L):
        for a, b in zip(R, L):
            a["z0"] = b["z0"] = (a["z0"] + b["z0"]) / 2
            a["z1"] = b["z1"] = (a["z1"] + b["z1"]) / 2
    for side in (R, L):
        for a, b in zip(side, side[1:]):
            if b["z0"] < a["z1"] + .002:
                a["z1"] = b["z0"] = (a["z1"] + b["z0"]) / 2
    return R + L


def door_extras(d):
    e = {}
    if d.get("fold"):
        e["motion"], e["fold"], d = "fold", (d["z1"] - d["z0"]) / 2, dict(d, angle=84)
    if d.get("gull"):
        return {"swing": "up", "hinge_x": d["gull"]["x"], "angle": float(d["gull"]["angle"])}
    if d["hinge"] == "rear" and d["kind"] == "swing":
        e["hinge"] = "rear"
    if d["kind"] == "lift":
        e["swing"] = "up"
    if d["kind"] == "slide":
        e["motion"], e["slide"] = "slide", float(d["slide"] or (d["z1"] - d["z0"]) * .9)
    if d["kind"] == "swing" and d["angle"]:
        e["angle"] = float(np.clip(d["angle"], 40, 85))
    return e


class Car(object):
    def __init__(self, spec, st):
        self.spec, self.st = spec, st
        self.o = Outline2D(spec, slack=1.2 if st["family"] == "van" else st["calm"])
        if "spare" in st["extras"]:         # the sprite's last rows are the wheel on the tailgate, not the body
            n = len(self.o.half) - 3
            self.o.half[n:], self.o.raw[n:] = self.o.half[n - 1], self.o.raw[n - 1]
        self.m = Mesh()
        if st["even"]:
            self.o.straighten(st["even"] * st["cx"])
            self.m.side = self.o.width      # (belly.ease leaves the straight side straight)
        self.doors = doors_of(spec) if not st.get("wreck") else []
        for d in self.doors:
            if st["door_swing"]:
                d.update(kind="swing", hinge="front", angle=st["door_swing"])
            d["fold"] = st["fold"]
            if st["gull"]:
                d["gull"] = st["gull"]
                d["taper"] = bool(st["gull"].get("taper")) and d["z0"] > min(q["z0"] for q in self.doors) + .05
                if d["taper"]:
                    d["z1"] = min(d["z1"], st["zt"] - (.012 if st["gull"].get("whole") else .010))

    # -- cuts --------------------------------------------------------------
    def shell(self):
        st, o = self.st, self.o
        if st["body_rows"]:     # wheels that stand outside the wings: the picture's outline is theirs, the body has its own
            o = copy.copy(o)
            q = np.array(st["body_rows"], float)
            body = np.interp((o.rz + o.L / 2) / st["cz"], q[:, 0], q[:, 1]) * st["cx"]
            o.raw, o.half = np.minimum(o.raw, body), np.minimum(o.half, body)
            self.m.body = o.width
        # (the end of a leaf that runs out to a point is a curve, which only touches that station: drawn along it, it frayed)
        st["door_marks"] = sorted({d[k] for d in self.doors for k in ("z0", "z1") if k == "z0" or not d.get("taper")} | {(d["z0"] + d["z1"]) / 2 for d in self.doors if d["fold"]})
        for d in self.doors:        # doors that share a post meet in one straight line
            for k, q in (("z0", "z1"), ("z1", "z0")):
                d["post_" + k] = any(e is not d and e["side"] == d["side"] and abs(e[q] - d[k]) < .003 for e in self.doors)
        h = self.hull = Hull(st, o, None, st["z"](st["cab_end"]) if st.get("cab_end") else None)
        self.sheet = Sheet(self.spec["car"])
        zs = h.zs
        idx = np.arange(len(zs))
        zst = lambda i: np.interp(i, idx, zs)
        slope = np.abs(np.gradient(h.E.v, h.E.z))
        cosE = lambda z: 1 / np.sqrt(1 + np.interp(z, h.E.z, slope) ** 2)

        self._glass_band()
        if st["glass_lean"]:        # the wall leans where the glass is: the lattice is drawn again, now knowing the band
            h.glass = (self.win_sill, self.win_top)
            h._grid()
        slopeT = np.abs(np.gradient(self.win_top.v, h.E.z))
        cosT = lambda z: 1 / np.sqrt(1 + np.interp(z, h.E.z, slopeT) ** 2)

        # Wheel arches.
        r = st["wheel"]
        self.axles = [(st["zwf"], r), (st["zwr"], r)] if not st.get("axles") else st["axles"]
        ra = r * st["arch"]
        self.arch_r = ra
        cy = r

        def arch(p, i, j):
            f = np.full(len(p), -1.0)
            for k, (za, rr) in enumerate(self.axles):
                if st["skirt"] and k == len(self.axles) - 1:
                    continue
                f = np.maximum(f, rr * st["arch"] - np.hypot(p[:, 2] - za, np.where(p[:, 1] < cy, .35, 1.0) * (p[:, 1] - cy)))
            return f
        regions = [Region(arch, h.mask((FLANK,)))]

        # Doors: a front view rectangle with rounded corners, from the sill up to the roof rail.
        sill_y = st["sill"] * st["H"] + .012
        pad = st["H"] * .02

        if (st["gull"] or {}).get("whole"):
            on = (h.zs >= st["zc"]) & (h.zs <= st["zh"] + 1e-6)
            e = np.concatenate([h.surface.p[on, h.k_edge], h.surface.p[np.where(on)[0][-1], h.k_edge:h.m]])
            low, e = e[0], e[(e[:, 1] > e[0, 1] + .02) & (e[:, 0] > st["gull"]["x"])]
            pillar = low[2] + .012, float(np.max((e[:, 2] - low[2]) / (e[:, 1] - low[1]))), low[1], float(e[:, 2].max()) + .014

        def leaf(d, p, i, j):
            """A gull-wing leaf: side, window and half the roof in one piece, from the sill up to the hinge."""
            z = zst(i)
            lim = [p[:, 2] - d["z0"], d["z1"] - p[:, 2], p[:, 1] - sill_y, np.abs(p[:, 0]) - d["gull"]["x"]]
            if d["gull"].get("whole"):      # its front edge is one straight line up the pillar, clear of the windscreen
                # ... and over the roof it runs straight across, beside the head of the screen, as the sprite's bar does
                up = (p[:, 2] - pillar[0] - pillar[1] * np.maximum(p[:, 1] - pillar[2], 0)) / np.hypot(1, pillar[1])
                lim.append(-rmin(.045, -up, pillar[3] - p[:, 2]))
            else:
                lim.append((h.E(z) - st["rail"] * .30 - p[:, 1]) * cosE(z) + 6 * np.maximum(p[:, 2] - st["zh"] - .004, 0))
            if d["taper"]:
                lim.append(self._taper(d, p[:, 2], self._girth(i, j)))
            return rmin(.016, *lim)

        def door(p, i, j):
            f = np.full(len(p), -1.0)
            top = self.win_top(zst(i)) + st["rail"] * .50
            if not st["box"]:       # past the glass house a door ends under the shoulder
                t = np.clip((zst(i) - st["zt"] + .03) / .03, 0, 1)
                top = top * (1 - t) + (h.F(zst(i)) - .010) * t
            for d in self.doors:
                on = p[:, 0] * d["side"] > 0
                if d.get("gull"):
                    f = np.where(on, np.maximum(f, leaf(d, p, i, j)), f)
                    continue
                lim, post = [p[:, 1] - sill_y], []
                (post if d["post_z0"] else lim).append(p[:, 2] - d["z0"] + (.45 * GAP if d["post_z0"] else 0))
                (post if d["post_z1"] else lim).append(d["z1"] - p[:, 2] + (.45 * GAP if d["post_z1"] else 0))
                if st["door_top"]:
                    lim.append((top - p[:, 1]) * cosT(zst(i)))
                else:
                    lim.append(h.B(zst(i)) - .004 - p[:, 1])
                f = np.where(on, np.maximum(f, np.minimum.reduce([rmin(.016, *lim)] + post)), f)
            return f
        dm = h.mask((FLANK, DECK, WALL), (HOOD, SCREEN, ROOF, REAR, BOOT))
        if st["gull"]:
            dm |= h.mask((TOP,), (ROOF, REAR) + ((SCREEN,) if st["gull"].get("whole") else ()))   # (its front edge passes the corner of the screen's head)
        if not self.doors:
            dm[:] = False
        regions += [Region(door, dm), Region(lambda p, i, j: door(p, i, j) - GAP, dm)]

        # Side windows: one per door, one behind the last (and one ahead of the first when it leaves room).
        self.windows = {s: self._window_spans(s) for s in (1, -1)}

        def side(p, i, j):
            z = zst(i)
            f = np.full(len(p), -1.0)
            v0, v1 = p[:, 1] - self.win_sill(z), (self.win_top(z) - p[:, 1]) * cosT(z)
            for s in (1, -1):
                for a, b in self.windows[s]:
                    if st["rs_wrap"] and a > st["zr"]:      # this one is part of the rear pane: see `wrap`
                        continue
                    f = np.where(p[:, 0] * s > 0, np.maximum(f, rmin(st["win_r"], v0, v1, p[:, 2] - a, b - p[:, 2])), f)
            return np.minimum(f, door(p, i, j) - .013) if st["gull"] and st["canopy"] else f
        wm = h.mask((WALL,), (SCREEN, ROOF, REAR) + ((BOOT,) if st["box"] else ()))
        whole = bool((st["gull"] or {}).get("whole"))
        if whole:               # one pane from the belt over the edge of the roof: see `panes`
            wm[:] = False
        regions.append(Region(side, wm))

        def screen(za, zb, ya, yb, margins, split, rear, band=(0, 0)):
            Ls = float(np.hypot(zb - za, (yb - ya) * st["H"]))
            if rear and not st.get("rs_vee"):
                half, tall = self._rear_light(za, zb, margins[2])
            flat = 0
            if not rear and not st["ws_dome"]:
                q = zb - (band[1] + margins[1] / Ls) * (zb - za)
                x, y = h._section(np.array([q]))
                flat = float(np.interp(.80 * h.R(q), x[0, h.k_edge:][::-1], y[0, h.k_edge:][::-1]))
                # Seen from ahead the pane is a rectangle with a slight taper, not the trapezoid the cabin's foot would
                # make of it: its sides stand nearly upright below the corners of its head and its sill runs level. What
                # lies outside is the windscreen post.
                top_w = h.R(q) - margins[2]
                q = za + (band[0] + margins[0] / Ls) * (zb - za)
                x, y = h._section(np.array([q]))
                low = float(np.interp(st["ws_level"] * top_w * st["ws_taper"], x[0, h.k_edge:][::-1], y[0, h.k_edge:][::-1]))

            def f(p, i, j):
                z = zst(i)
                t = (z - za) / (zb - za)
                R = h.R(z)
                lat = R - np.abs(p[:, 0]) - margins[2]
                if rear and st.get("rs_vee"):
                    # (a cone narrows by itself, and the pane with it)
                    lat = R * (st["rs_vee"] if st["cone"] else 1 - .93 * t) - np.abs(p[:, 0]) - .004
                lim = [(t - band[0]) * Ls - margins[0], (1 - band[1] - t) * Ls - margins[1], lat]
                if rear and st["rs_end"] is not None:       # the panes stop here, the slope runs on as sheet metal
                    lim.append((st["z"](st["rs_end"]) - z) / (zb - za) * Ls)
                if rear and not st.get("rs_vee"):
                    # The rear light is a rounded pane in the panel, not the whole panel: see _rear_light.
                    x = np.abs(p[:, 0])
                    k = Ls * np.interp(x, *tall)
                    lim = [t * k - margins[0] - .03 * Ls, (1 - t) * k - margins[1] - st["rs_foot"] * Ls, half - x]
                    if split:
                        lim.append(x - split)
                    return rmin(min((.22 if split else .36) * Ls, st["rs_corner"]), *lim)
                if flat:        # the roof is domed, the head of the pane is not
                    k = Ls / max((yb - ya) * st["H"], 1e-3)
                    u = np.clip((flat - p[:, 1]) / max(flat - low, 1e-3), 0, 1)
                    lim += [(flat - p[:, 1]) * k, (p[:, 1] - low) * k,
                            top_w * (1 + (st["ws_taper"] - 1) * u) - np.abs(p[:, 0])]
                if split:
                    lim.append(np.abs(p[:, 0]) - split)
                return rmin(st["screen_r"], *lim)
            return f
        regions.append(Region(screen(st["zc"], st["zh"], st["cowl_h"], st["head_h"], st["ws_margin"], st["split_front"], False, st["ws_band"]), h.mask((TOP,), (SCREEN,))))
        if st["box"] and st["tail_glass"]:
            w, y0, y1, gap = st["tail_glass"]
            regions.append(Region(lambda p, i, j: rmin(st["screen_r"], p[:, 1] - y0 * st["H"], y1 * st["H"] - p[:, 1], w - np.abs(p[:, 0]), np.abs(p[:, 0]) - gap),
                                  h.mask(None, (TAIL,))))
        if not st["box"]:
            m = st["rs_margin"]
            rm = h.mask((TOP,), (REAR,))
            if st.get("rear_louvre") or st.get("no_rear") or (st["gull"] or {}).get("taper"):
                rm[:] = False
            if st["rs_wrap"]:
                # The rear screen and the quarter window are one pane, bent over the edge of the roof: it starts where the
                # last side window does, and its foot is the sill of the side windows.
                za, zb = self.windows[1][-1][0], st["z"](st["rs_end"])

                def wrap(p, i, j):
                    return rmin(st["win_r"], p[:, 2] - za, zb - p[:, 2], np.abs(p[:, 0]) - st["split_rear"], p[:, 1] - self.win_sill(zst(i)))
                regions.append(Region(wrap, h.mask((TOP, WALL), (REAR,))))
            else:
                regions.append(Region(screen(st["zr"], st["zt"], st["rear_h"], st["boot_h"], (m[0], m[1], m[2]), st["split_rear"], True), rm))
        if st["canopy"]:
            # The roof itself is glass: the sprite draws its tint over the whole cabin.
            def roof(p, i, j):
                z = zst(i)
                ext = .014
                return smin(.03, z - (st["zh"] + ext), (st["zr"] - ext) - z, h.R(z) * .93 - np.abs(p[:, 0]))
            belt = float(h.B(np.linspace(st["zc"] + st["bow"], st["zr"], 40)).max()) + st["side_sill"]

            def panes(p, i, j):
                # Gull wings: every leaf has its own piece of the glass roof.
                if whole:
                    return rmin(st["win_r"], door(p, i, j) - .013, p[:, 1] - belt, np.abs(p[:, 0]) - st["gull"]["x"] - .010)
                f = np.minimum(door(p, i, j) - .013, h.R(zst(i)) * .95 - np.abs(p[:, 0]))
                return smin(.012, f, np.abs(p[:, 0]) - st["gull"]["x"] - .010)
            regions.append(Region(panes, h.mask((TOP, WALL), (ROOF, REAR)) | h.mask((WALL,), (SCREEN,)) if whole else h.mask((TOP,), (ROOF, REAR))) if st["gull"] else Region(roof, h.mask((TOP,), (ROOF,))))
        if st.get("bed"):
            r0, r1, half = st["bed"]
            z0, z1, half = st["z"](r0), min(st["z"](r1), h.ztl - .006), half * st["cx"]
            self.bed = z0, z1, half
            regions.append(Region(lambda p, i, j: rmin(.016, p[:, 2] - z0, z1 - p[:, 2], half - np.abs(p[:, 0]), p[:, 1] - st["sill"] * st["H"] - .10), h.mask((DECK, WALL, TOP), (BOOT, TAIL, REAR))))
        gi = 3

        def label(s, tag):
            if s[0] or (st.get("bed") and s[-1]):
                return None
            if any(s[gi:]):
                if s[1] and not s[2]:
                    return None
                return "doorglass" if s[2] else ("canopy" if st["canopy"] and s[-1] else "glass")
            if s[1]:
                return "door" if s[2] else None
            return "paint"
        polys, lines = h.surface.trim(regions, label, true=st["true_cut"])
        self.polys, self.lines = polys, lines
        self._skin(polys)
        self._edges(lines, gi)

    def _glass_band(self):
        """The upper and lower edge of the side windows: a straight sill, and the roof rail with its corners eased. All
        panes of a side and the tops of the doors share the two lines, so that they read as one strip of glass."""
        h, st = self.hull, self.st
        z = h.E.z
        E = h.E.v - st["rail"]
        # Over the roof the upper edge is one shallow arc, as a door frame is pressed: the roof rail above it may rise
        # and fall with the crown of the roof, the glass under it does not.
        top = E
        m = (z >= h.zh + .12 * (h.zr - h.zh)) & (z <= h.zr - .12 * (h.zr - h.zh))
        if m.sum() > 20:
            k = np.polyfit(z[m], E[m], 2)
            if k[0] > 0:
                k = np.concatenate([[0], np.polyfit(z[m], E[m], 1)])
            arc = np.polyval(k, z)
            top = np.where((z > h.zh) & (z < h.zr), np.minimum(arc - max(0.0, float((arc - E)[m].max())), E), E)
        self.win_top = Curve(z, np.minimum(gauss(top, st["win_ease"] / (z[1] - z[0])), top + .1 * st["rail"]))
        self.win_sill = Curve(z, h.B.v + st["side_sill"])
        spans = self._window_spans(1) + self._window_spans(-1)
        if not spans:
            return
        a, b = min(s[0] for s in spans), max(s[1] for s in spans)
        m = (z >= a) & (z <= b)
        core = (z >= a + .22 * (b - a)) & (z <= b - .22 * (b - a))      # (its two ends are where the deck climbs to the cabin)
        if m.sum() > 20 and core.sum() > 8:
            k = np.polyfit(z[core], h.B.v[core], 1)
            k[0] = np.clip(k[0], -.10, .03)
            k[1] = float(np.mean(h.B.v[core] - k[0] * z[core]))     # (the clipped slope kept the steep fit's intercept: the tow
            # truck's sill stood above its roof, where a front wheel under the cab dips the deck line, and its doors had no glass)
            line = np.polyval(k, z)
            line += max(0.0, float((h.B.v - line)[m].max()) - .5 * st["side_sill"]) + st["side_sill"]
            self.win_sill = Curve(z, line)

    def wall_line(self, side, z0, z1, y):
        """Points and normals along the cabin's side at height y(z), read off the lattice itself: a ray cast at the
        height of the roof rail lands on the roof or under it from one station to the next."""
        h = self.hull
        s = h.surface
        P_, N_ = [], []
        for i in range(h.nc + 1, len(h.zs) - h.nc - 1):
            col = s.p[i, h.k_base:h.k_edge + 1]
            zi = float(col[:, 2].mean())
            if not z0 <= zi <= z1 or float(y(zi)) > col[-1, 1] + .003:       # (ahead of the roof it ran down the windscreen's post)
                continue
            nn = np.array([s.n[i, j, 1, 1] + s.n[i, j, 0, 1] + s.n[i, j, 1, 0] + s.n[i, j, 0, 0] for j in range(h.k_base, h.k_edge + 1)])
            t = np.clip(np.interp(float(y(zi)), col[:, 1], np.arange(len(col))), 0, len(col) - 1.001)
            j = int(t)
            P_.append(col[j] * (1 - (t - j)) + col[j + 1] * (t - j))
            N_.append(unit(nn[j] * (1 - (t - j)) + nn[j + 1] * (t - j)))
        P_, N_ = np.array(P_), np.array(N_)
        if side < 0 and len(P_):
            P_, N_ = P_ * [-1, 1, 1], N_ * [-1, 1, 1]
        return P_, N_

    def _girth(self, i, j):
        """How far a point of the shell lies from the centre line, measured over the roof and down the side."""
        if not hasattr(self, "_arc"):
            p = self.hull.surface.p[:, :self.hull.m]
            d = np.linalg.norm(np.diff(p, axis=1), axis=2)
            self._arc = np.concatenate([np.cumsum(d[:, ::-1], 1)[:, ::-1], np.zeros((len(p), 1))], 1)
        a, n = self._arc, self.hull.m - 1
        j = np.minimum(j, 2 * n - j)
        i0, j0 = np.clip(i.astype(int), 0, len(a) - 2), np.clip(j.astype(int), 0, n - 1)
        u, v = i - i0, j - j0
        return (a[i0, j0] * (1 - u) + a[i0 + 1, j0] * u) * (1 - v) + (a[i0, j0 + 1] * (1 - u) + a[i0 + 1, j0 + 1] * u) * v

    def _taper(self, d, z, girth):
        """The rear leaf's outline, unrolled: full depth at its front edge, a point at the hinge where it ends."""
        i = np.interp(d["z0"], self.hull.zs, np.arange(len(self.hull.zs)))
        full = float(self._girth(np.array([i]), np.array([0.0]))[0]) * 1.06
        run, k = d["z1"] - d["z0"], 2.0 if d["gull"].get("whole") else 2.4
        t, v = np.clip((z - d["z0"]) / run, 0, 2), girth / full
        q = np.maximum((t ** k + v ** k) ** (1 / k), 1e-6)
        slope = np.hypot((t / q) ** (k - 1) / run, (v / q) ** (k - 1) / full)
        return (1 - q) / np.maximum(slope, .3 / run)

    def _rear_light(self, za, zb, margin):
        """Half width of the rear pane, and its height across the car as a share of that in the middle.

        The roof arches over the panel and comes down to the boot at the pillars. A pane as wide as the panel is a half
        moon with two sharp horns, so it ends where `rs_side` of its height is left and its corners are rounded there."""
        h, st = self.hull, self.st
        x, y = h._section(np.array([za, zb]))
        q = np.linspace(0, h.R(za), 80)
        up, low = [np.interp(q, x[i, h.k_edge:][::-1], y[i, h.k_edge:][::-1]) for i in (0, 1)]
        k = np.clip((up - low) / (up[0] - low[0]), .05, 1)
        wide = q[np.where(k >= st["rs_side"])[0][-1]]
        return min(float(wide), float(h.R(za)) - margin - .006), (q, k)

    def _window_spans(self, flank):
        st = self.st
        if st.get("side_windows") is not None:
            return [(st["z"](a), st["z"](b)) for a, b in st["side_windows"]]
        run = st["zt"] - st["zr"]
        a, b = st["zc"] + st["bow"] + .006, st["zr"] + run * float(np.clip((run - .06) / .06, .25, .92)) - max(st["rbow"], 0) - .008
        if st["box"]:
            b = min(b, self.hull.ztl - .030)
        else:                   # ... and before the roof comes down on the sill, which leaves a splinter of glass
            q = np.linspace(a, b, 120)
            tall = self.win_top(q) - self.win_sill(q)
            fit = np.where(tall >= .30 * tall.max())[0]
            a, b = float(q[fit[0]]), float(q[fit[-1]])
        ds = sorted([d for d in self.doors if d["side"] == flank], key=lambda d: d["z0"])
        p = st["pillar"] * .62
        out = []
        if not ds:
            mid = (st["zh"] + st["zr"]) / 2
            return [(a + .02, mid - p), (mid + p, b)]
        if ds[0]["z0"] - a > st["quarter_min"]:
            out.append((a, ds[0]["z0"] - p * .8))
        for d in ds[:st["win_doors"]]:
            if d["fold"]:           # a pane in each half
                mid = (d["z0"] + d["z1"]) / 2
                out += [(d["z0"] + p, mid - p * .6), (mid + p * .6, d["z1"] - p)]
                continue
            out.append((d["z0"] + p, d["z1"] - p))
        if st["panes"]:
            for d, e in zip(ds, ds[1:]):
                if e["z0"] - d["z1"] > .08:
                    out.append((d["z1"] + p, e["z0"] - p))
        if st["quarter"] and b - ds[-1]["z1"] > st["quarter_min"]:
            out.append((ds[-1]["z1"] + p, b))
        if st["panes"]:
            cut = []
            for u, v in out:
                n = max(1, int(round((v - u) / st["panes"])))
                e = np.linspace(u - p, v + p, n + 1)
                cut += [(e[k] + p, e[k + 1] - p) for k in range(n)]
            out = cut
        return out

    def door_at(self, c):
        near = [(max(d["z0"] - c[2], c[2] - d["z1"]), d["index"], d) for d in self.doors if c[0] * d["side"] > 0]
        best = min(near)[2] if near else None
        return best if best and max(best["z0"] - c[2], c[2] - best["z1"]) < .01 else None

    def role(self, tag, n):
        """The name of the colour a face of the shell wears; the car's paint job says which of them it has."""
        zone, part = tag // 10, tag % 10
        if zone in (NOSE, TAIL):
            return "hood" if zone == NOSE and part == TOP and self.st["hood_nose"] else "nose"
        if part == WALL and zone in (SCREEN, ROOF, REAR) and "cabin" in self.sheet.names:
            return "cabin"
        if part in (DECK, TOP):
            top = {SCREEN: "roof", ROOF: "roof", REAR: "roof", HOOD: "hood", BOOT: "boot"}[zone]
            return top if part == TOP else "wall"
        return "flank" if part == FLANK else "wall"

    def _open_side(self, c, tag=WALL):
        """A jeep has no glass over its half doors: the cloth is cut away there."""
        a = self.st["side_open"]
        return bool(a) and tag % 10 == WALL and self.st["z"](a[0]) - .01 < c[2] < self.st["z"](a[1]) + .01

    def _skin(self, polys):
        m, sheet, st = self.m, self.sheet, self.st
        for name, items in polys.items():
            for p, n, tag in items:
                c = p.mean(0)
                if name == "glass" and self._open_side(c, tag):
                    continue
                if name in ("glass", "canopy", "doorglass"):
                    mat = "car_glass"
                    if name == "doorglass":
                        d = self.door_at(c)
                        mat = "car_glass_door_%d" % d["index"] if d else mat
                    soft = name == "canopy" and "canopy" in sheet.names      # a cloth top, in the cloth's own colour
                    m.poly("car_paint" if soft else mat, p - n * .0030, n, sheet("canopy", p) if soft else None)
                    continue
                mat = "car_paint"
                if name == "door":
                    d = self.door_at(c)
                    if d:
                        mat = "car_paint_door_%d" % d["index"]
                if st["canvas"] and name == "paint" and tag // 10 in (ROOF, REAR) and tag % 10 in (WALL, TOP):
                    m.poly("car_canvas", p, n)
                    continue
                role = self.role(tag, unit(n.mean(0)))
                m.poly(mat, p, n, sheet(role, p, side=c[0]))
        for d in self.doors:
            self._door_card(d)
            e = door_extras(d)
            for k in ("paint", "glass", "trim", "chrome"):
                m.extras["car_%s_door_%d" % (k, d["index"])] = e

    def _door_card(self, d):
        """The inside of a leaf, seen when it stands open: a plain card from the sill to the window."""
        h, st = self.hull, self.st
        zs = np.linspace(d["z0"] + .006, d["z1"] - .006, 7)
        P_, N_ = [], []
        for z in zs:
            y0, y1 = st["sill"] * st["H"] + .016, min(float(h.F(z)) - .006, float(h.B(z)) - .004)
            for za, r in self.axles:
                a = r * st["arch"] + .004
                if abs(z - za) < a:
                    y0 = max(y0, r + np.sqrt(a * a - (z - za) ** 2))
            if d.get("taper"):
                n = self.hull.m
                i = np.full(n, np.interp(z, h.zs, np.arange(len(h.zs))))
                out = self._taper(d, np.full(n, z), self._girth(i, np.arange(n, dtype=float))) > .004
                k = int(np.clip(np.round(i[0]), 0, len(h.zs) - 1))
                y0 = max(y0, float(h.surface.p[k, :n][out][:, 1].min())) if out.any() else y1
            y0 = min(y0, y1 - .004)
            row = [h.side(d["side"], y, z) for y in np.linspace(y0, y1, 5)]
            P_.append([p - unit(n) * .011 for p, n in row])
            N_.append([-n for p, n in row])
        self.m.grid("car_trim_door_%d" % d["index"], np.array(P_), np.array(N_))

    def _edges(self, lines, gi):
        """What stands along the cuts: arch lips, door gaps, window rubbers."""
        st, m = self.st, self.m
        for (name, inside), outs in lines[0].items():
            for ln in outs:
                if ln.length() < .05:
                    continue
                # ln.o points out of the paint, i.e. into the opening.
                w = st["lip"]
                side = np.sign(ln.p[:, 0].mean())
                mat = st["lip_mat"] or "car_paint"
                prof = [(-.011, .0002), (-.006, w), (.0015, w * .9), (.003, -.002), (.003, -.016)]
                rows = np.stack([ln.p + ln.o * a + ln.n * b for a, b in prof], 1)
                uv = self.sheet("flank", rows.reshape(-1, 3), side=side).reshape(rows.shape[:2] + (2,))
                d = np.cross(rows[1, 1] - rows[0, 0], rows[0, 1] - rows[1, 0])
                m.grid(mat, rows, None, uv if "paint" in mat else None, flip=(d @ ln.n[0]) < 0)
        # Door gaps: a jamb on both sides, so the seam is a dark groove and not a hole.
        for (name, inside), outs in lines[1].items():
            for ln in outs:
                if ln.length() > .02 and name == "paint":
                    frame(m, "car_trim", ln, [(0, 0), (.0006, -.0135), (.0085, -.0125)])     # and a rabbet behind it
        self._join(lines[1])
        for d in self.doors:
            if d["post_z1"]:
                self._post(d["side"], d["z1"])
        for (name, inside), outs in lines[2].items():
            for ln in self._by_door(outs):
                d = self.door_at(ln.p.mean(0))
                if d and ln.length() > .02 and name == "door":
                    frame(m, "car_paint_door_%d" % d["index"], ln, [(0, 0), (.0002, -.011)], uv=self.sheet("panel", ln.p[:1], side=d["side"])[0])
        # Glass: a dark step down to the pane and a slim surround on the panel.
        for r in range(gi, len(lines)):
            for (name, inside), outs in lines[r].items():
                if name not in ("glass", "doorglass", "canopy") or not inside:
                    continue
                for ln in outs:
                    if ln.length() < .03:
                        continue
                    suffix = ""
                    if name == "doorglass":
                        d = self.door_at(ln.p.mean(0))
                        suffix = "_door_%d" % d["index"] if d else ""
                    frame(m, "car_trim" + suffix, ln, [(-.0006, -.0034), (0, .0006), (.0016, .0014)])
                    fm = st["glass_frame"]
                    if st["canvas"] and r != gi + 1:        # a hem round the openings of the cloth
                        frame(m, "car_canvas", ln, [(-.0010, -.0040), (-.0004, .0016), (.0022, .0026), (.0058, .0018), (.0064, -.0004)])
                        continue
                    t = .0030 if fm == "car_chrome" else .0036
                    frame(m, fm + suffix, ln, [(.0014, .0008), (.0020, .0022), (.0014 + t, .0020), (.0020 + t, -.0004)])

    def _post(self, side, z):
        """The pillar behind the line where two doors meet."""
        h, st = self.hull, self.st
        y = np.linspace(st["sill"] * st["H"] + .006, float(self.win_top(z)) + st["rail"] * .6, 14)
        w = min(st["pillar"] * .55, .009)
        rows = [[h.side(side, v, z + s) for v in y] for s in (-w, 0, w)]
        self.m.grid("car_trim", np.array([[p - unit(n) * .0125 for p, n in r] for r in rows]), np.array([[n for p, n in r] for r in rows]))

    def _join(self, cuts):
        """A door's gap is cut into the side alone. Where its upper front corner runs over the deck to the foot of the windscreen's
        post, the edge of the leaf is the border of the lattice's part and nothing was drawn: the two loose ends are joined."""
        for s in (1, -1):
            ends = []
            for (name, inside), outs in cuts.items():
                for ln in outs if name == "paint" else ():
                    if not ln.closed and ln.length() > .02 and ln.p[:, 0].mean() * s > 0:
                        ends += [(ln.p[0], ln.n[0], id(ln)), (ln.p[-1], ln.n[-1], id(ln))]
            pairs = sorted((float(np.linalg.norm(a[0] - b[0])), i, j) for i, a in enumerate(ends) for j, b in enumerate(ends[:i]))
            used = set()
            for d, i, j in pairs:
                a, b = ends[i], ends[j]
                low = min(a[0][1], b[0][1])
                if i in used or j in used or not .012 < d < .10 or low < float(self.hull.B(.5 * (a[0][2] + b[0][2]))) - .05:
                    continue
                used |= {i, j}
                pts, nn = [], []
                for t in np.linspace(0, 1, max(3, int(d / .005) + 2)):
                    p, n = a[0] * (1 - t) + b[0] * t, unit(a[1] * (1 - t) + b[1] * t)
                    hit = self.hull.surface.cast(p + n * .05, -n)
                    pts.append(hit[0] if hit and np.linalg.norm(hit[0] - p) < .03 else p)
                    nn.append(hit[1] if hit else n)
                sweep(self.m, "car_trim", np.array(pts), unit(np.array(nn)), [(-.0016, -.0012), (-.0011, .0010), (.0011, .0010), (.0016, -.0012)], caps=False)

    def _by_door(self, outs):
        """Two doors that share a pillar can come out as one outline: cut it where the door changes."""
        for ln in outs:
            who = [(self.door_at(p) or {"index": -1})["index"] for p in ln.p]
            if len(set(who)) == 1:
                yield ln
                continue
            i = 0
            for j in range(1, len(who) + 1):
                if j == len(who) or who[j] != who[i]:
                    if j - i > 1:
                        yield Outline(ln.p[i:j], ln.n[i:j], ln.o[i:j], False)
                    i = j

    # -- running gear --------------------------------------------------------
    def wheels(self):
        st, h, m = self.st, self.hull, self.m
        w = st["tyre"]
        shell = shell_half(self)
        for k, (z, r) in enumerate(self.axles):
            half = self.flank_at(z, r)
            x = half - .010 - (.006 if st["skirt"] and k else 0)
            if st["tyre_x"]:
                x = st["tyre_x"] * st["cx"] - .002
            covered = st["skirt"] and k == len(self.axles) - 1
            # Out to the body wherever that is: beside a fender that swells behind the wheel one looked past the drum into the cabin.
            out = half - .030 if covered else lambda y, q: np.maximum(half - .012, shell(y, q))
            if st["body_rows"]:     # (the corner of the nose turns in ahead of the wheel: the drum ends at the sheet metal)
                out = lambda y, q: np.maximum(np.minimum(half - .006, shell(y, q) - .022), x - w - .006)
            for s in (1, -1):
                P.wheel(m, s * x, r, z, s, r, w, st["rim"])
                P.arch_liner(m, s, out, max((x - w - .006 if st["tyre_x"] else half - w - .035), .03), r, z, r * st["arch"] + .003, st["sill"] * st["H"])
            sweep(m, "car_trim", [(-x, r, z), (x, r, z)], (0, 1, 0), circle(.009, 6), caps=False)

    def flank_at(self, z, r):
        return min(float(self.hull.W(q)) for q in (z, z - r * .5, z + r * .5))

    def floor(self):
        """The pan between the sills, notched round the wheels. At the two ends the body's wall stops well over it: an apron
        carries the wall on down to the pan, and the pan ends along the apron's foot. Without it the bare slab and the
        carpet looked out under the bumpers, and the slab's square corners past the rounded ones of the body."""
        h, m, st = self.hull, self.m, self.st
        y = st["sill"] * st["H"] + .004
        z = np.unique(np.concatenate([np.linspace(h.zn, h.ztl, 26)]
                                     + [[a - self.arch_r, a - self.arch_r + .001, a + self.arch_r - .001, a + self.arch_r] for a, _ in self.axles]))
        w = np.maximum(h.Wlow(z) - st["tuck"] - .001, .02)
        for a, _ in self.axles:
            on = np.abs(z - a) < self.arch_r - .0005
            w = np.where(on, np.minimum(w, w - st["tyre"] - .030), w)
        k = np.linspace(-1, 1, 21)
        front, rear = self._apron(True, k, y), self._apron(False, k, y)
        x = w[:, None] * k
        g = np.stack([x, np.full_like(x, y), np.broadcast_to(z[:, None], x.shape)], 2)
        order = lambda foot: (np.sort(foot[:, 0]), foot[np.argsort(foot[:, 0]), 2])
        g[..., 2] = np.clip(g[..., 2], np.interp(x, *order(front)), np.interp(x, *order(rear)))
        g[0], g[-1] = front, rear
        m.grid("car_trim", g, np.broadcast_to((0, -1.0, 0), g.shape))
        sweep(m, "car_trim", [(0, y - .008, h.zn + .02), (0, y - .008, h.ztl - .02)], (0, 1, 0), rrect(.035, .010, .004, 1))

    def _apron(self, front, k, y):
        """The wall under an end of the body, from its lower edge down to the pan; -> its foot, for x from -1 to 1 (`k`)."""
        p, nc = self.hull.surface.p, self.hull.nc
        rows = p[nc::-1] if front else p[-nc - 1:]          # from the last station round to the lower edge
        edge = rows[:, 0]                                   # the corner of the sill, as it goes round the end
        lip = rows[-1]
        s = np.argsort(lip[:, 0], kind="stable")
        back = np.interp(np.abs(edge[-1, 0]) * k, lip[s, 0], lip[s, 2]) - edge[-1, 2]
        g = np.stack([np.abs(edge[:, 0])[:, None] * k, np.broadcast_to(np.maximum(edge[:, 1], y)[:, None], (len(edge), len(k))),
                      edge[:, 2][:, None] + back], 2)
        n = np.cross(g[1, len(k) // 2] - g[0, len(k) // 2], g[0, len(k) // 2 + 1] - g[0, len(k) // 2])
        self.m.grid("car_paint", g, flip=(n[2] > 0) == front)
        return g[0]

    def cabin(self):
        """Lining, seats, dashboard and controls: interior.py."""
        import interior
        interior.furnish(self)

    # -- the face, the tail and the trim ---------------------------------------
    def dress(self):
        st, h, m, o = self.st, self.hull, self.m, self.o
        self.ride = P.Rider(h)
        H = st["H"]
        g = st["grille"]
        if g:
            if g[0] == "tall":
                _, w0, w1, s0, s1, bars, spine = g
                w0, w1 = w0 * st["grille_size"], w1 * st["grille_size"]
                if st["bumper"]:        # its foot stands on the bumper: behind it, it came through the bar
                    top = (st["bumper"][1] * H) + st["bumper"][2] * st["bumper_size"] * .5 + .006
                    at = np.linspace(0, .12, 61)
                    low = at[np.argmax(self.ride.along(0, at)[0][:, 1] > top)]
                    s0, s1 = max(s0, low), s1 + .4 * max(low - s0, 0)
                P.grille(m, self.ride, lambda t: w0 + (w1 - w0) * min(1, t * 1.5) if t < .85 else (w0 + (w1 - w0)) * (1 - (t - .85) * 1.6), s0, s1, bars, spine=spine,
                         frame_r=.0066 * st["bars"], bar_r=.0027 * st["bars"])
            elif g[0] == "shell":
                foot = st["bumper"][1] * H + st["bumper"][2] * st["bumper_size"] * .5 + .010
                self.shell_top = P.shell_grille(m, h, foot, g[1], g[2], g[3] * H, g[4], fill=g[5] if len(g) > 5 else .34)
            elif g[0] in ("mouth", "twin"):
                self.mouth(g)
        self.lamps_front()
        self.lamps_rear()
        b = st["bumper"]
        if b:
            mat, y, bh, bd = b
            bh, bd = bh * st["bumper_size"], bd * st["bumper_size"]
            room = lambda gap: float(np.clip(gap - st["wheel"] * st["arch"] - .055, .003, .030))
            self.front_bar = P.bumper(m, h, True, y * H, bh, bd, width=st["bar_width"], wrap=room(st["zwf"] + o.L / 2) if st["bar_width"] == 1 else 0, mat=mat, guards=1 if st["guards"] else 0, guard_x=h.We0 * .42, ram=st["ram"], split=st.get("bumper_split", 0.0), gap=st.get("bumper_gap", .006),
                                      limit=-o.L / 2 + .012 if "blocks" in st["kit"] else None)     # (the rams are the foremost)
            if st["rear_bumper"]:
                P.bumper(m, h, False, y * H, bh, bd, width=st["bar_width"], wrap=room(o.L / 2 - st["zwr"]) if st["bar_width"] == 1 else 0, mat=mat, guards=1 if st["guards"] else 0, guard_x=h.We1 * .42, ram=st["ram"], split=st.get("rear_split", 0.0))
        for x, r0, r1, w0, w1 in st["strips"]:
            for s in ((1, -1) if x else (1,)):
                P.strip(m, self.ride, s * x * st["cx"], st["z"](r0), st["z"](r1), w0, w1)
        for d in self.doors:
            hz = d["z1"] - .024 if d["hinge"] != "rear" else d["z0"] + .024
            if d.get("taper"):
                hz = d["z0"] + .30 * (d["z1"] - d["z0"])
            y = min(float(h.F(hz)) - .030, float(h.B(hz)) - .016)
            for za, r in self.axles:        # not on the lip of the arch the door ends over
                a = self.arch_r + .020
                if abs(hz - za) < a and y - r < np.sqrt(a * a - (hz - za) ** 2):
                    dy = max(0.0, y - r)
                    hz = za + (np.sqrt(max(a * a - dy * dy, 0)) + .008) * (1 if (d["z0"] + d["z1"]) / 2 > za else -1)
            if not d["z0"] + .010 < hz < d["z1"] - .010:
                continue
            if st["rail_line"] and d["kind"] == "slide":    # the rail beside the doorway, on the side the leaf runs to
                far = [q["z1"] + .012 for q in self.doors if q["side"] == d["side"] and q["z1"] < d["z0"]]
                q = np.linspace(d["z0"] - .008, max([d["z0"] + d["slide"]] + far), 8)
                on = [h.side(d["side"], st["rail_line"] * H, v) for v in q]
                sweep(m, "car_trim", np.array([p + n * .001 for p, n in on]), (0, 1, 0), circle(.0034, 6))
            mat = "car_chrome_door_%d" % d["index"]
            P.handle(m, h, d["side"], y, hz, mat=mat)
        if st["mirrors"] and "west" not in st["kit"] and not st.get("wreck"):
            z = st["zc"] + st["bow"] + .012
            for s in (1, -1):
                p, _ = h.side(s, float(h.B(z)) + .012, z)
                P.mirror(m, p, s, .0095, stalk=min(.014, max(.004, float(o.width(z)) - abs(p[0]) - .010)))
        if st["plate"]:
            hit = h.back(0, H * .36)
            if hit:
                P.bar_lamp(m, hit[0], unit(hit[1] * [0, 1, 1]), .021, .0065, "car_lamp", bezel="car_trim", r=.15, depth=.003)
        for k in range(st["exhaust"]):
            x = h.We1 * .55 * (1 if k == 0 else -1)
            P.exhaust(m, x, st["sill"] * H + .006, h.ztl + st["tail_d"] * .9, .0065)
        if st["wipers"] and not st.get("wreck"):
            self.wipers()
        if not st.get("wreck"):
            self.seams()
            self.cloth() if st["canvas"] else self.mouldings()

    def _line(self, x, z, mat="car_trim", w=.0015, t=.0012):
        """A fine line drawn on the body from above, through the points x, z."""
        # (close enough together that the body does not rise through it between two of them: the lines came out broken)
        x, z = np.asarray(x, float), np.asarray(z, float)
        s = np.concatenate([[0], np.cumsum(np.hypot(np.diff(x), np.diff(z)))])
        q = np.linspace(0, s[-1], max(len(x), int(s[-1] / .007) + 2))
        x, z = np.interp(q, s, x), np.interp(q, s, z)
        pts, nn = zip(*[self.hull.top_y(float(a), float(b)) for a, b in zip(x, z)])
        sweep(self.m, mat, np.array(pts), unit(np.array(nn)), [(-w, -.0012), (-w * .7, t), (w * .7, t), (w, -.0012)], caps=False)

    def seams(self):
        """The shut lines of the bonnet and of the boot lid."""
        st, h = self.st, self.hull
        q = np.linspace(-1, 1, 25)

        def lid(za, zb, share, across_a, across_b):
            z = np.linspace(za, zb, 22)
            for s in (1, -1):
                self._line(s * h.R(z) * share, z + self._set_back(h.R(z) * share, z))
            for on, c in ((across_a, za), (across_b, zb)):
                if on:
                    x = q * float(h.R(c)) * share
                    self._line(x, c + self._set_back(np.abs(x), np.full(len(x), c)))
        if not st.get("engine_front") and st["zc"] - h.zn > .12:
            shell = st["grille"] and st["grille"][0] == "shell"
            za = h.zn + .075 if shell else h.zn + .016
            # (where the nose rolls down early the front line stands further back, or it ran down over the face)
            for _ in range(10):
                x = np.linspace(0, .94 * float(h.R(za)), 9)
                y = np.array([h.top_y(float(a), float(za + b))[0][1] for a, b in zip(x, self._set_back(x, np.full(9, za)))])
                back = [h.top_y(float(a), float(za + b + .03))[0][1] for a, b in zip(x, self._set_back(x, np.full(9, za)))]
                if (np.array(back) - y).max() < .012 or za > h.zn + .35 * (st["zc"] - h.zn):
                    break
                za += .010
            lid(za, st["zc"] - .014, .94, True, True)
        busy = any(st.get(k) for k in ("engine_rear", "mid_louvre", "mid_vents", "bed", "spine", "cab_only", "no_boot_lid", "canvas"))
        if not st["box"] and not busy and h.ztl - st["zt"] > .09:
            lid(st["zt"] + .016, h.ztl - .012, .92, True, True)

    def _set_back(self, x, z):
        """How far the lattice shifts a point along the car: with the bow of the screens and round the two ends."""
        st, h = self.st, self.hull
        s = np.clip(x / np.maximum(h.G(z), 1e-3), 0, 1) ** st["bow_exp"]
        f = smoothstep(st["zc"] - min(max(.05, 2 * st["bow"]), max(st["zc"] - h.zn, .05)), st["zc"], z) * (z < st["zc"]) * st["bow"]
        r = (1 - smoothstep(st["zt"], st["zt"] + max(.05, 2 * abs(st["rbow"])), z)) * (z > st["zt"]) * st["rbow"]
        e = st["end_reach"]
        return s * (f - r) + h.zf(x) * smoothstep(h.zn + e, h.zn, z) - h.zr_(x) * smoothstep(h.ztl - e, h.ztl, z)

    def cloth(self):
        """What makes the roof a tarpaulin: the hoops showing through, a hem over the windscreen and along the body
        with its fasteners."""
        st, h, m = self.st, self.hull, self.m
        n = st["canvas"]
        for k, z in enumerate(np.linspace(st["zh"], st["zr"], n + 1)[:-1]):
            x = np.linspace(-1, 1, 21) * float(h.R(z)) * .97
            z = z + (.005 if k == 0 else 0)
            self._line(x, np.full(21, z), "car_canvas", *((.0052, .0034) if k == 0 else (.0036, .0022)))
        for s in (1, -1):
            z = np.linspace(st["z"](st["side_open"][1]) + .004, st["zr"] - .002, 18)
            y = h.B(z) + .0065
            P.side_line(m, h, s, z, y, mat="car_canvas", w=.0060, t=.0030, taper=False)
            for a, b in zip(z[1::4], y[1::4]):
                p, k = h.side(s, float(b), float(a))
                rounded_box(m, "car_chrome", p + k * .0036, (.0030, .0046, .0046), .0012)

    def mouldings(self):
        """The gutter over the side windows and a bright strip along the sill."""
        st, h = self.st, self.hull
        for s in (1, -1):
            w = self.windows[s]
            if w and st["gutter"] and not st["gull"]:
                pts, nn = self.wall_line(s, max(min(a for a, b in w) + .004, st["zh"] + .004), min(max(b for a, b in w) - .004, st["zr"] - .004), lambda z: self.win_top(z) + st["rail"] * .70 + .0040)
                if len(pts) > 2:
                    k = np.clip(np.minimum(np.linspace(0, 6, len(pts)), np.linspace(6, 0, len(pts))) + .25, 0, 1)
                    sweep(self.m, "car_paint" if st["family"] == "van" else st["glass_frame"], pts, nn, [(-.0016, -.0008), (-.00096, .0022), (.00096, .0022), (.0016, -.0008)], scale=k)
            if st["glass_frame"] == "car_chrome" and len(self.axles) == 2:
                a, b = self.axles[0][0] + self.arch_r + .016, self.axles[1][0] - self.arch_r - .016
                if b - a > .1:
                    P.side_line(self.m, h, s, np.linspace(a, b, 14), st["sill"] * st["H"] + .0065, w=.0024, t=.0018)

    def mouth(self, g):
        """A grille opening drawn on the face: a rounded slot cast onto the nose."""
        st, h, m = self.st, self.hull, self.m
        _, w, y0, y1, bars = g
        H, k = st["H"], st["mouth_size"]
        cy, hh = (y0 + y1) / 2 * H, (y1 - y0) / 2 * H * k
        x0, r = self.lamp_place()
        if r and st["lamps"][0] not in ("stand", "up"):     # the lamps come first, the opening ends beside their rims
            w = max(w * .8, min(w * (1 + (k - 1) * .5), x0 - r * (3.9 if st["lamps"][0] == "twin" else 1.4) - .004))
        t = st["bars"]
        for _ in range(12):         # its upper edge stays on the face: over the lip of the nose it came out in teeth
            up = [h.front(q * w, cy + hh + .0045 * t) for q in (0, .5, .85)]
            if all(q is not None and unit(q[1])[1] < .50 for q in up):
                break
            cy, hh = cy - .0015, hh - .0015
        slots = [(0, w)] if g[0] == "mouth" else [(w * .56, w * .44), (-w * .56, w * .44)]
        for cx, hw in slots:
            rc = hh * .38
            ol = np.asarray(rrect(hw, hh, rc, 3))
            # (a long edge follows the round of the nose: as one straight piece the frame sank into its middle)
            ol = np.concatenate([p + (q - p) * np.arange(n)[:, None] / n for p, q in zip(ol, np.roll(ol, -1, 0)) for n in [max(1, int(np.ceil(np.hypot(*(q - p)) / .014)))]])
            rim, nn = [], []
            for x, y in ol:
                hit = h.front(cx + x, cy + y)
                if hit is None:
                    return
                rim.append(hit[0]); nn.append(unit(hit[1] + P.FWD))
            rim, nn = np.array(rim), np.array(nn)
            nx = 12
            grid_p, grid_n = [], []
            for u in np.linspace(-1, 1, nx + 1):
                x = u * hw * .995
                top = hh if abs(x) < hw - rc else hh - rc + np.sqrt(max(rc ** 2 - (abs(x) - (hw - rc)) ** 2, 0))
                col, cn = [], []
                for v in np.linspace(-1, 1, 5):
                    hit = h.front(cx + x, cy + v * top)
                    n = unit(hit[1] + P.FWD)
                    col.append(hit[0] + n * .0022); cn.append(n)
                grid_p.append(col); grid_n.append(cn)
            grid_p, grid_n = np.array(grid_p), np.array(grid_n)
            m.grid("car_trim", grid_p, grid_n)
            sweep(m, "car_chrome", rim, nn, rrect(.0050 * t, .0058 * t, .0018 * t, 1), closed=True)
            if g[0] == "mouth":
                for k in range(bars):
                    f = (k + 1) / (bars + 1) * 4
                    a = min(int(f), 3)
                    q = grid_p[:, a] * (1 - (f - a)) + grid_p[:, a + 1] * (f - a)
                    sweep(m, "car_chrome", q[1:-1] + grid_n[1:-1, a] * .0012, grid_n[1:-1, a], circle(.0017 * t, 4), caps=False)
            else:
                for k in range(1, nx, 2):
                    sweep(m, "car_chrome", grid_p[k] + grid_n[k] * .0012, grid_n[k], circle(.0016 * t, 4), caps=False)

    def lamp_place(self):
        """(distance of a headlight's centre from the centre line, its radius)."""
        st, h = self.st, self.hull
        kind, r, y, xf = st["lamps"][:4]
        r *= st["lamp_size"] if kind != "stand" else 1.1
        x0 = h.We0 * xf
        if st["lamp_x"] and kind != "stand":      # where the game lights it; a pair stands about that point
            x0 = float(np.clip(st["lamp_x"] + (r * 1.25 if kind == "twin" else 0), r * 1.2, h.We0 - r * 1.05))
        return x0, r

    def lamps_front(self):
        st, h, m = self.st, self.hull, self.m
        kind, r, y, xf = st["lamps"][:4]
        x0, r = self.lamp_place()
        pair = [(x0 - k * r * 2.5, r, y) for k in range(2 if kind == "twin" else 1)]
        if st["lamps_in"]:       # a second, smaller lamp on either side, on the face itself
            c, r1, y1 = st["lamps_in"]
            pair.append((c * st["cx"], r1 * st["lamp_size"], y1))
        for s in (1, -1):
            if kind == "stand":      # free-standing lamps between bonnet and wing: `y` = rows behind the nose, `xf` = columns
                z = st["z"](y)
                p, n = h.top_y(s * xf * st["cx"], z)
                c = p + np.array([0, r * .80, 0])
                had = m.counts()
                P.lamp(m, c, P.FWD, r, shell="car_chrome", deep=True)
                m.whole(had)
                continue
            if kind == "up":         # lids set into the wing tops, looking up and ahead
                p, n = self.ride.along(s * x0, .055)
                had = m.counts()
                P.lamp(m, p[0] - n[0] * r * .1, unit(n[0] + P.FWD * .8), r, sx=1.0, sy=1.35, depth=.18, bezel="car_trim")
                m.whole(had)
                continue
            for x, r, y in pair:
                x = s * x
                hit = h.front(x, y * st["H"])
                if hit is None:
                    continue
                p, n = hit
                tail = None
                if st["lamp_z"] is not None and not st["lamps_in"] and p[2] - st["lamp_z"] > min(r * 1.5, .030):
                    # The ray went in over the nose and met the sheet metal far up the bonnet, between it and the wing: the
                    # game lights the lamp at the front. It moves down the nose to where that stands, and a paint-coloured
                    # nacelle joins it to the body over what is left.
                    for q in np.linspace(y * st["H"], y * st["H"] * .80, 12):
                        low = h.front(x, q)
                        if low is not None:
                            p, n = low
                            if p[2] - st["lamp_z"] <= r * .9:
                                break
                    gap = p[2] - st["lamp_z"]
                    if gap > r * .5:
                        tail, p, n = gap / r + 2.2, np.array([p[0], p[1], st["lamp_z"]]), P.FWD
                elif kind == "round":     # not half buried in the wing before it: it stands on the wing's nose
                    low = h.front(x, y * st["H"] - r * .8)
                    if low is not None and p[2] - low[0][2] > r * .5:
                        p = p + [0, r * .25, -min(p[2] - low[0][2] - r * .2, r * 2.5)]
                if st["lamps_in"] and x * s == x0:       # between the face and the wing: clear of both all round
                    ring = [h.front(x + r * 1.15 * np.cos(q), y * st["H"] + r * 1.15 * np.sin(q)) for q in np.arange(8) * np.pi / 4]
                    p = np.array([p[0], y * st["H"], min(p[2], np.mean(sorted(q[0][2] for q in ring if q is not None)[:3]) + r * .35)])
                    n = P.FWD
                ax = unit(P.FWD * 1.6 + n * [.5, .35, .6])
                if kind == "square":
                    had = m.counts()
                    P.bar_lamp(m, p, ax, r * 1.10, r * .92, "car_lamp", r=.30, depth=.007, bezel="car_chrome")
                    m.whole(had)
                    continue
                sx, sy = {"oval": (1.25, .85), "slim": (1.6, .55)}.get(kind, (1, 1))
                uv = self.sheet("panel", p, side=s)[0] if kind == "round" else None
                had = m.counts()
                P.lamp(m, p - ax * r * (.05 if kind == "round" else .18), ax, r, sx=sx, sy=sy, pod=uv if (tail is None and kind != "oval") or uv is not None else self.sheet("panel", p, side=s)[0], back=1.2, deep=True, sides=18, tail=tail)
                m.whole(had)

    def lamps_rear(self):
        st, h, m = self.st, self.hull, self.m
        kind, r, y, xf = st["tails"][:4]
        r *= st["tail_size"] if kind != "bar" else 1
        x0 = h.We1 * xf
        if st["tail_x"] and kind != "fin":        # (a fin carries its lamp, wherever the fin stands)
            reach = st["tails"][4] if kind == "bar" else r * 1.05
            x0 = float(np.clip(st["tail_x"] + (r * 1.3 if kind == "twin" else 0), reach + .004, h.We1 - reach))
        for s in (1, -1):
            for k in range(2 if kind == "twin" else 1):
                x = s * (x0 - k * r * 2.6)
                hit = h.back(x, y * st["H"])
                if hit is None:
                    continue
                p, n = hit
                ax = unit(P.BACK + n * [.35, .15, .6])
                if kind == "bar":
                    had = m.counts()
                    P.bar_lamp(m, p, ax, r, st["tails"][4], "car_lamp_rear", bezel="car_chrome")
                    m.whole(had)
                else:
                    had = m.counts()
                    P.lamp(m, p - ax * r * .15, ax, r, "car_lamp_rear", pod=self.sheet("panel", p, side=s)[0], depth={"pod": .7, "round": 1.15, "twin": .9}.get(kind, .4), sides=14, deep=kind != "fin", sy=1.25 if kind in ("pod", "fin") else 1)
                    m.whole(had)

    def wipers(self):
        """Two wipers at rest: each lies along the foot of its half of the windscreen, clear of the view."""
        st, m = self.st, self.m
        p, n = [np.concatenate([c[k] for name, chunks in m.parts.items() if "glass" in name and "door" not in name for c in chunks]).reshape(-1, 3, 3) for k in (0, 1)]
        on = (n[..., 2].mean(1) < -.15) & (p[..., 2].mean(1) < st["zh"] + st["bow"])
        p, n = p[on], n[on]

        def foot(x, up):
            """The glass at x, `up` above its lower edge: (point, normal)."""
            rows = []
            for a, b in ((0, 1), (1, 2), (2, 0)):
                d = p[:, b, 0] - p[:, a, 0]
                t = (x - p[:, a, 0]) / np.where(np.abs(d) > 1e-9, d, np.inf)
                k = (np.abs(d) > 1e-9) & (t >= 0) & (t <= 1)
                q = np.concatenate([p[k, a] + (p[k, b] - p[k, a]) * t[k, None], n[k, a] + (n[k, b] - n[k, a]) * t[k, None]], 1)
                rows.append(q)
            rows = np.concatenate(rows)
            if not len(rows):
                return None
            rows = rows[np.argsort(rows[:, 1])]
            y = rows[0, 1] + up
            q = np.array([np.interp(y, rows[:, 1], rows[:, k]) for k in range(6)])
            return np.array([x, y, q[2]]), unit(q[3:])
        if not len(p):
            return
        x0, x1 = st["split_front"] + .004, float(np.abs(p[..., 0]).max())
        for s in (1, -1):
            # The arm's foot by the middle, then the blade, a finger above the frame.
            on = [foot(s * (x0 + (x1 - x0) * a), up) for a, up in zip((.10, .16, .24, .34, .44, .54, .64, .74), (.0020, .0055) + (.0085,) * 6)]
            if any(q is None for q in on):
                continue
            sweep(m, "car_trim", [q + v * .0022 for q, v in on], np.array([v for _, v in on]), rrect(.0014, .0012, .0005, 1))

    def build(self):
        self.shell()
        self.wheels()
        self.floor()
        self.cabin()
        self.dress()
        self.more()
        import extras
        extras.add(self)
        import details
        details.add(self)
        import decals
        decals.add(self)
        if self.st.get("wreck"):
            extras.burn(self)
        self.fit()
        import emblem
        emblem.add(self)
        return self.m

    def more(self):
        """What a truck carries behind its cab: see trucks.py."""

    def fit(self):
        """Onto the sprite's outline: the last word belongs to the footprint."""
        import footprint
        import interior
        wheel = interior.wheel_of(self.m)
        footprint.fit(self)
        interior.round_wheel(self.m, wheel)
