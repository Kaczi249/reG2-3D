#!/usr/bin/env python3
"""Bakes the one picture all particle effects are drawn with (port/3D/particles3d.cpp): port/resources/particles.png.

    python3 tools/effects/make_particles.py [out.png] [--size N]

1024 x 1024, 8 x 8 tiles of 128. The smoke, the balls of fire and the flames come out of a small three-dimensional gas
simulation (hot gas rises, cools and rolls), seen from the side and marched through once; the drops are drawn.

Rows 0 to 3   a standing flame, 32 pictures that repeat, its foot on the lower edge
Rows 4 and 5  one lump of gas from a tight ball to rags, 16 pictures: with heat a ball of fire, without it smoke
Row 6         a spray of drops, 8 of them
Row 7         glow, spark, star, ring, splat 1, splat 2, splat 3, one drop

Red: heat (0 cold, 1 the hottest). Green: how much light from above reaches it. Blue: free. Alpha: how thick it is.
"""
import os
import sys

import numpy as np
from scipy import fft, ndimage

TILE = 128


class Gas:
    """Smoke and heat in a box, z up. Periodic: the pressure is one division in the spectrum."""

    def __init__(self, n, height, seed):
        self.shape = (height, n, n)
        self.rng = np.random.default_rng(seed)
        self.v = np.zeros((3,) + self.shape, np.float32)
        self.smoke = np.zeros(self.shape, np.float32)
        self.heat = np.zeros(self.shape, np.float32)
        self.grid = np.stack(np.meshgrid(*[np.arange(s, dtype=np.float32) for s in self.shape], indexing="ij"))
        k = np.meshgrid(*[np.fft.fftfreq(s) for s in self.shape[:2]], np.fft.rfftfreq(n), indexing="ij")
        self.k = np.stack(k).astype(np.float32) * 2 * np.pi
        self.k2 = (self.k**2).sum(0)
        self.k2[0, 0, 0] = 1

    def noise(self, scale, power=1.6):
        """Smooth noise of about that size, -1 to 1."""
        spectrum = fft.rfftn(self.rng.standard_normal(self.shape).astype(np.float32), workers=-1)
        radius = np.sqrt(self.k2) * scale / (2 * np.pi)
        spectrum *= (1 + radius**2) ** (-power)
        field = fft.irfftn(spectrum, self.shape, workers=-1)
        return (field / (np.abs(field).max() + 1e-9)).astype(np.float32)

    def step(self, lift, roll, cool, thin, spread=None):
        self.v[0] += lift * self.heat
        # What the grid smooths out of the rolls is put back.
        g = [np.gradient(self.v[i]) for i in range(3)]
        w = np.stack([g[2][1] - g[1][2], g[0][2] - g[2][0], g[1][0] - g[0][1]])
        size = np.sqrt((w**2).sum(0))
        n = np.stack(np.gradient(size))
        n /= np.sqrt((n**2).sum(0)) + 1e-4
        self.v += roll * np.cross(n, w, axis=0)
        spectrum = np.stack([fft.rfftn(c, workers=-1) for c in self.v])
        along = (self.k * spectrum).sum(0) / self.k2
        spectrum -= self.k * along
        self.v = np.stack([fft.irfftn(c, self.shape, workers=-1) for c in spectrum]).astype(np.float32)
        if spread is not None:
            self.v += spread
        back = self.grid - self.v
        move = lambda f: ndimage.map_coordinates(f, back, order=1, mode="constant")
        self.v = np.stack([move(c) for c in self.v]) * 0.995
        self.smoke = move(self.smoke) * thin
        self.heat = move(self.heat) * cool

    def picture(self, thick, shade):
        """Marched from the front to the back: heat, light and thickness on a square."""
        d = self.smoke
        above = np.cumsum(d[::-1], 0)[::-1] - d
        light = np.exp(-shade * above)
        a = 1 - np.exp(-thick * d)
        left = np.cumprod(1 - a, 1)
        left = np.concatenate([np.ones_like(left[:, :1]), left[:, :-1]], 1)
        weight = a * left
        alpha = weight.sum(1)
        light = (weight * light).sum(1) / (alpha + 1e-4)
        # Of the heat the brightest that still shows through, so that dark crust over a hot core reads as such.
        heat = (weight * self.heat).sum(1) / (alpha + 1e-4)
        return heat[::-1], light[::-1], alpha[::-1]


def fit(field, size=TILE, room=None):
    zoom = size / field.shape[0]
    return ndimage.zoom(field, zoom, order=1, grid_mode=True, mode="nearest")[:size, :size] if zoom != 1 else field


def edge(size=TILE, wide=0.10):
    """0 at the tile's border: the smaller copies of the picture never mix two tiles."""
    t = (np.arange(size) + 0.5) / size
    ramp = np.clip(np.minimum(t, 1 - t) / wide - 0.15, 0, 1)
    ramp = ramp * ramp * (3 - 2 * ramp)
    return ramp


def flames(n=96):
    gas = Gas(n, n, 5)
    z, y, x = gas.grid
    c = n / 2
    pictures = []
    frames, over, every = 32, 8, 2
    warm_up = 70
    for step in range(warm_up + (frames + over) * every):
        t = step * 0.21
        wander = gas_noise(x / n * 6 + 3.1 * np.sin(t * 0.31), y / n * 6 + 2.7 * np.cos(t * 0.23), t)
        r = np.sqrt((x - c) ** 2 + (y - c) ** 2) / n
        bed = np.exp(-((r / 0.17) ** 3)) * np.exp(-(((z - 9 - 26 * r) / 5.0) ** 2)) * np.clip(0.55 + 0.9 * wander, 0, 1.4)
        gas.heat = np.maximum(gas.heat, bed)
        gas.smoke = np.maximum(gas.smoke, bed)
        # Air drawn in from the sides keeps the tongue narrow.
        gas.step(lift=0.42, roll=0.30, cool=0.962, thin=0.962)
        gas.heat = np.maximum(gas.heat - 0.006, 0)
        gas.smoke = np.maximum(gas.smoke - 0.008, 0)
        if step >= warm_up and (step - warm_up) % every == 0:
            pictures.append(gas.picture(0.55, 0.0))
    out = []
    ramp = edge()
    for i in range(frames):
        now = [fit(p) for p in pictures[i]]
        if i < over:
            # The last ones run into the first.
            t = (i + 0.5) / over
            late = [fit(p) for p in pictures[frames + i]]
            now = [a * t + b * (1 - t) for a, b in zip(now, late)]
        heat, light, alpha = now
        down = (np.arange(TILE)[:, None] + 0.5) / TILE
        ends = np.clip(down / 0.16, 0, 1) * np.clip((1 - down) / 0.13 - 0.1, 0, 1) ** 0.8
        alpha = alpha * ramp[None, :] * ends
        # What has gone cold does not show: a flame has no smoke of its own.
        out.append((np.clip(heat * 1.35, 0, 1), np.ones_like(heat), np.clip(alpha * 1.15, 0, 1) * np.clip(heat * 3.4 - 0.15, 0, 1)))
    return out


def gas_noise(x, y, t):
    return (np.sin(x * 1.7 + t) * np.cos(y * 2.1 - 0.7 * t) + 0.6 * np.sin(2.9 * y + 1.3 * t + x) * np.sin(3.3 * x - 1.7 * t)) * 0.6


def lumps(n=112):
    gas = Gas(n, n, 11)
    z, y, x = gas.grid
    c = (n - 1) / 2
    d = np.stack([z - c * 0.94, y - c, x - c])
    r = np.sqrt((d**2).sum(0)) / n
    rough = 0.055 * gas.noise(30) + 0.030 * gas.noise(14)
    ball = np.clip((0.175 + rough - r) / 0.03, 0, 1)
    gas.smoke = ball.copy()
    gas.heat = ball * np.clip(0.75 + 0.55 * gas.noise(16), 0, 1)
    out_way = d / (n * np.maximum(r, 0.02))
    gas.v = np.stack([gas.noise(26), gas.noise(26), gas.noise(26)]) * 1.6
    push = 1.0
    frames = []
    ramp = edge()
    ramp = ramp[None, :] * ramp[:, None]
    for i in range(16):
        heat, light, alpha = [fit(p) for p in gas.picture(0.16 + 0.10 * (1 - i / 15), 0.075)]
        top = max(np.percentile(heat[alpha > 0.3], 97) if (alpha > 0.3).any() else 1, 0.05)
        light = np.clip((light - 0.10) / 0.80, 0, 1)
        light = ndimage.gaussian_filter(light, 0.6)
        frames.append((np.clip(heat / top, 0, 1) ** 1.5, 0.22 + 0.78 * light, np.clip(alpha, 0, 1) * ramp))
        for _ in range(3):
            spread = out_way * push * 1.15 * np.exp(-((r / 0.30) ** 2))
            gas.step(lift=0.030, roll=0.34, cool=0.985, thin=0.990, spread=spread.astype(np.float32))
            push *= 0.93
    return frames


def drops(rng, count, big, streak):
    """Round drops of many sizes thrown from the middle, a few still joined by threads."""
    s = TILE * 2
    y, x = np.mgrid[0:s, 0:s].astype(np.float32) / s - 0.5
    thick = np.zeros((s, s), np.float32)
    for _ in range(count):
        a = rng.uniform(0, 2 * np.pi)
        r = 0.36 * np.sqrt(rng.uniform(0.0, 1.0))
        size = big * rng.uniform(0.2, 1.0) ** 2.6 + 0.004
        px, py = np.cos(a) * r, np.sin(a) * r
        dx, dy = x - px, y - py
        along, across = dx * np.cos(a) + dy * np.sin(a), -dx * np.sin(a) + dy * np.cos(a)
        long = 1 + streak * rng.uniform(0.3, 1.0)
        thick = np.maximum(thick, 1 - (along / (size * long)) ** 2 - (across / size) ** 2)
    # A haze of the finest spray between them.
    haze = np.exp(-((x**2 + y**2) / 0.035)) * 0.16
    solid = np.clip(thick * 4, 0, 1)
    height = np.sqrt(np.clip(thick, 0, 1))
    gy = np.gradient(ndimage.gaussian_filter(height, 1.0))[0]
    light = np.clip(0.45 + 9 * gy, 0.15, 1)
    shrink = lambda f: f.reshape(TILE, 2, TILE, 2).mean((1, 3))
    alpha = shrink(np.maximum(solid, haze))
    ramp = edge()
    return shrink(np.where(solid > 0.05, light, 0.8)) * 0, shrink(np.where(solid > 0.05, light, 0.8)), alpha * ramp[None, :] * ramp[:, None]


def splat(rng):
    """A stain seen from above: a blot with arms and drops round it."""
    s = TILE * 2
    y, x = np.mgrid[0:s, 0:s].astype(np.float32) / s - 0.5
    a, r = np.arctan2(y, x), np.hypot(x, y)
    rim = 0.15 + sum(rng.uniform(0.008, 0.030) * np.sin(k * a + rng.uniform(0, 6.28)) for k in (2, 3, 5, 7, 11))
    body = np.clip((rim - r) / 0.012, 0, 1)
    for _ in range(26):
        t, far = rng.uniform(0, 6.283), rng.uniform(0.17, 0.42)
        size = rng.uniform(0.004, 0.026) * (1.25 - 2 * far) * 1.3
        dx, dy = x - np.cos(t) * far, y - np.sin(t) * far
        along, across = dx * np.cos(t) + dy * np.sin(t), -dx * np.sin(t) + dy * np.cos(t)
        body = np.maximum(body, np.clip((1 - (along / (size * 1.9)) ** 2 - (across / size) ** 2) * 4, 0, 1))
    shrink = lambda f: f.reshape(TILE, 2, TILE, 2).mean((1, 3))
    deep = ndimage.gaussian_filter(body, 5)
    ramp = edge(wide=0.05)
    return np.zeros((TILE, TILE)), shrink(0.55 + 0.45 * (1 - deep)), shrink(body) * ramp[None, :] * ramp[:, None]


def marks():
    y, x = np.mgrid[0:TILE, 0:TILE].astype(np.float32) / (TILE / 2) - 1 + 1 / TILE
    r = np.hypot(x, y)
    full = np.ones_like(r)
    border = np.clip((1 - r) / 0.15, 0, 1)
    glow = np.exp(-((r / 0.42) ** 2)) * border
    # Along the picture's x: a hot head at the right, a tail to the left.
    head = np.exp(-(((x - 0.62) / 0.10) ** 2) - (y / 0.09) ** 2)
    tail = np.exp(-((y / (0.02 + 0.075 * np.clip((x + 0.95) / 1.55, 0, 1))) ** 2)) * np.clip((x + 0.95) / 1.55, 0, 1) ** 1.4 * (x < 0.66)
    spark = np.clip(np.maximum(head, tail), 0, 1)
    a = np.arctan2(y, x)
    star = np.clip(np.exp(-r * 5.0) * 1.3 + np.exp(-r * 3.0) * np.abs(np.cos(2.5 * a + 0.4)) ** 14 * 1.2 + np.exp(-r * 4) * np.abs(np.cos(3.5 * a)) ** 22, 0, 1) * border
    ring = np.exp(-(((r - 0.78) / 0.075) ** 2)) * np.clip((0.98 - r) / 0.06, 0, 1)
    rng = np.random.default_rng(3)
    drop_t = 1 - (x / 0.55) ** 2 - (y / 0.55) ** 2
    drop = np.clip(drop_t * 4, 0, 1)
    drop_light = np.clip(0.5 - 0.6 * y + 0.8 * np.exp(-(((x + 0.18) / 0.14) ** 2) - ((y + 0.22) / 0.12) ** 2), 0.1, 1)
    return [(glow, full, glow), (spark, full, spark), (star, full, star), (ring * 0, full, ring), splat(rng), splat(rng), splat(rng),
            (drop * 0, drop_light, drop)]


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    out = args[0] if args else os.path.join(os.path.dirname(__file__), "..", "..", "port", "resources", "particles.png")
    rng = np.random.default_rng(8)
    tiles = flames() + lumps() + [drops(rng, n, b, s) for n, b, s in
                                 ((90, .026, .5), (70, .032, 1.0), (120, .020, .3), (60, .036, 1.3), (45, .024, 2.0), (140, .016, .5), (34, .040, .6), (60, .028, 1.6))] + marks()
    sheet = np.zeros((TILE * 8, TILE * 8, 4), np.float32)
    for i, (heat, light, alpha) in enumerate(tiles):
        at = np.s_[i // 8 * TILE : (i // 8 + 1) * TILE, i % 8 * TILE : (i % 8 + 1) * TILE]
        sheet[at] = np.stack([heat, light, np.zeros_like(heat), alpha], -1)
    # What cannot be seen has its neighbours' values, so that no dark line shows where the picture is made smaller.
    from PIL import Image

    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    Image.fromarray((np.clip(sheet, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(out, optimize=True)
    print(out, os.path.getsize(out))


if __name__ == "__main__":
    main()
