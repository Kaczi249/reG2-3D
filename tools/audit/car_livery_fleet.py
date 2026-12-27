#!/usr/bin/env python3
"""Fleet report for the runtime car livery scan (`port/3D/car_livery.cpp`).

The game writes one analysis dump per car sprite it scans when started with `REG2_3D_CARLIVDUMP=<folder>`
(models3d_draw.cpp: BuildLiveryAnalysis) — every sprite the city loads, plus whichever sprite `REG2_3D_TESTSKIN`
asks the test stand for, so a sweep over the sprite indices covers the whole fleet. This tool reads those dumps,
prints what the scanner found (segments, their shares, the region picks, how much of the sprite is lacquer and how
much is detail) and can draw a contact sheet of the sprite beside the lacquered plan the car sheet builds from it.

Dump layout (little endian): "LIV1", width, height, segment count, then per segment 7 floats (colour r g b, raw
r g b, share), 5 ints (dominant/top/side/front/rear segment ids), 15 floats (those five region colours), the class
map (width*height uint32), the label/paint/detail/fill maps (width*height uint8 each), the sprite pixels (uint32,
0xAABBGGRR).

Usage:
    python3 tools/audit/car_livery_fleet.py <dump-folder>            # table only
    python3 tools/audit/car_livery_fleet.py <dump-folder> --sheet fleet.png   # table + contact sheet
"""

import glob
import os
import struct
import sys

import numpy as np

try:
    from PIL import Image, ImageDraw
except ImportError:  # the table still works without PIL
    Image = None


def read_dump(path):
    data = open(path, 'rb').read()
    magic, w, h, count = struct.unpack_from('<4I', data, 0)
    if magic != 0x3156494C:
        raise ValueError('%s: not a livery dump' % path)
    off = 16
    segments = [struct.unpack_from('<7f', data, off + 28 * i) for i in range(count)]
    off += 28 * count
    ids = struct.unpack_from('<5i', data, off)
    off += 20
    regions = struct.unpack_from('<15f', data, off)
    off += 60
    n = w * h
    cls = np.frombuffer(data, dtype='<u4', count=n, offset=off).reshape(h, w)
    off += n * 4
    label = np.frombuffer(data, dtype=np.uint8, count=n, offset=off).reshape(h, w)
    off += n
    paint = np.frombuffer(data, dtype=np.uint8, count=n, offset=off).reshape(h, w)
    off += n
    detail = np.frombuffer(data, dtype=np.uint8, count=n, offset=off).reshape(h, w)
    off += n
    fill = np.frombuffer(data, dtype=np.uint8, count=n, offset=off).reshape(h, w)
    off += n
    src = np.frombuffer(data, dtype='<u4', count=n, offset=off).reshape(h, w)
    off += n * 4
    flat = None
    if off + 4 + n * 4 <= len(data):
        tag = struct.unpack_from('<I', data, off)[0]
        if tag == 0x54414C46:  # "FLAT" — the posterised plan (turn 970)
            flat = np.frombuffer(data, dtype='<u4', count=n, offset=off + 4).reshape(h, w)
    return dict(path=path, w=w, h=h, segments=segments, ids=ids, regions=regions, cls=cls, label=label,
                paint=paint, detail=detail, fill=fill, src=src, flat=flat)


def srgb(src):
    return np.stack([(src & 255).astype(np.float32), ((src >> 8) & 255).astype(np.float32),
                     ((src >> 16) & 255).astype(np.float32), ((src >> 24) & 255).astype(np.float32)], axis=-1)


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def lacquer_preview(d):
    """The plan the sheet builds: livery paint wears the flat segment colour scaled by the art's own clamped
    brightness, every other opaque pixel keeps the sprite's artwork (which the runtime sharpens)."""
    img = srgb(d['src'])
    n = len(d['segments'])
    if n == 0:
        return img
    seg_colour = np.array([[s[0] * 255.0, s[1] * 255.0, s[2] * 255.0] for s in d['segments']], dtype=np.float32)
    label = d['label'].astype(np.int32)
    fill = d['fill'].astype(np.int32)
    index = np.where(label < n, label, fill)
    valid = (index >= 0) & (index < n)
    top = np.array(d['regions'][3:6], dtype=np.float32) * 255.0
    seg = np.where(valid[..., None], seg_colour[np.clip(index, 0, n - 1)], top)
    lum = 0.299 * img[..., 0] + 0.587 * img[..., 1] + 0.114 * img[..., 2]
    seg_lum = np.maximum(1.0, 0.299 * seg[..., 0] + 0.587 * seg[..., 1] + 0.114 * seg[..., 2])
    scale = np.clip(lum / seg_lum, 0.84, 1.16)[..., None]
    k = smoothstep(0.45, 0.55, d['paint'].astype(np.float32) / 255.0)[..., None]
    out = img.copy()
    out[..., :3] = img[..., :3] * (1.0 - k) + np.clip(seg * scale, 0.0, 255.0) * k
    return out


def upscale(img, factor):
    im = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8), 'RGBA')
    return im.resize((im.width * factor, im.height * factor), Image.NEAREST)


def report(paths, sheet=None, scale=5, cols=6):
    dumps = [read_dump(p) for p in paths]
    print('%-22s %-9s %5s %6s %6s  %-22s %s' % ('file', 'size', 'segs', 'paint', 'detail', 'region ids', 'segments (lacquer colour, share)'))
    cells = []
    for d in dumps:
        opaque = (d['src'] >> 24) >= 102
        total = max(1, int(opaque.sum()))
        paint = float((d['paint'] >= 128).sum()) / total
        detail = float((d['detail'] >= 128).sum()) / total
        segs = ' '.join('[%.2f %.2f %.2f %.0f%%]' % (s[0], s[1], s[2], s[6] * 100.0) for s in d['segments'])
        print('%-22s %-9s %5d %5.1f%% %5.1f%%  %-22s %s' % (
            os.path.basename(d['path']), '%dx%d' % (d['w'], d['h']), len(d['segments']), paint * 100.0,
            detail * 100.0, 'dom%d top%d side%d f%d r%d' % d['ids'], segs))
        if sheet:
            a = upscale(srgb(d['src']), scale).convert('RGB')
            b = upscale(lacquer_preview(d), scale).convert('RGB')
            cell = Image.new('RGB', (a.width * 2 + 8, a.height + 18), (28, 28, 28))
            ImageDraw.Draw(cell).text((2, 2), '%s n%d' % (os.path.basename(d['path']), len(d['segments'])),
                                      fill=(255, 255, 140))
            cell.paste(a, (0, 16))
            cell.paste(b, (a.width + 8, 16))
            cells.append(cell)
    if sheet and cells:
        cw = max(c.width for c in cells) + 4
        ch = max(c.height for c in cells) + 4
        rows = (len(cells) + cols - 1) // cols
        page = Image.new('RGB', (cw * min(cols, len(cells)), ch * rows), (18, 18, 18))
        for i, c in enumerate(cells):
            page.paste(c, ((i % cols) * cw, (i // cols) * ch))
        page.save(sheet)
        print('sheet -> %s (%dx%d)' % (sheet, page.width, page.height))


def main(argv):
    args = [a for a in argv[1:] if not a.startswith('--')]
    sheet = None
    if '--sheet' in argv:
        sheet = argv[argv.index('--sheet') + 1]
        args = [a for a in args if a != sheet]
    if not args:
        print(__doc__)
        return 2
    paths = []
    for root in args:
        paths += sorted(glob.glob(os.path.join(root, '**', 'liv_*.bin'), recursive=True))
    if not paths:
        print('no liv_*.bin dumps under %s' % ' '.join(args))
        return 1
    report(paths, sheet)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
