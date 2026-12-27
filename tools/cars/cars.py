"""Writes the car specs the Blender builder models from: everything a sprite measures, with no geometry.

For every car the game knows (`car_info`, dumped with `REG2_3D_CARDBG`), the plan silhouette comes from the car's
sprite (`car_body` atlas, scale 2), so the model's outline matches what the top-down view draws, and the wheels, the
windows and the lamps sit where the game says they do (`front_wheel`, `rear_wheel`, `front_window`, `rear_window`).

    python3 tools/cars/cars.py --atlases "$GTA2_DIR/addons/atlases" --cars assets/specs/cars/cars.json \
        --dump-spec assets/specs/cars            # one car_spec_NNN.json per car

`--only 0,15` does a few. The models themselves are built from the specs by `tools/models/blender/build_car.py`
(through `tools/models/build_models.py`); this tool no longer writes any .glb (turn 419).

What a spec holds: the sprite index, the measured palette classes and panels (paint, glass, chrome, trim, lamps,
bumpers, grille, doors, details — `carparts.analyse`), the per-station half widths (`sample_rows` below), the
measured wheels and window bands (`spritescan.SpriteParts`) and the per-kind profile from
`tools/cars/vehicle_types.py` (the heights a top-down sprite cannot show).
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import glob
import json
import os

import atlas
import carparts
import spritescan
import vehicle_types

# The game's sprites are 64 pixels to a cell; the car table's sizes, offsets and the atlas rects are in those.
PIXELS_PER_CELL = atlas.PIXELS_PER_CELL
# What one door record in the spec's `door_art` keeps from the measurement (assets/specs/cars/doors.json, written by
# `spritescan.py doors`): the doorway's span and hinge, the kind of opening and how it moves — the rest of the
# measurement (per-frame boxes, counts, centroids) stays in doors.json / docs-3d/DOORS-2D.md.
DOOR_ART_FIELDS = ("door", "side", "rx", "ry", "kind", "hinge_end", "lift", "row0", "row1", "col0", "col1",
                   "hinge_row", "hinge_col", "art_h", "art_w", "length_px", "z0", "z1", "hinge_z", "slide_px",
                   "slide_cells", "open_frac", "leaf_deg")


def door_art_records(entries):
    """The measured door records trimmed to the fields the spec carries (DOOR_ART_FIELDS)."""
    return [{key: entry[key] for key in DOOR_ART_FIELDS if key in entry} for entry in entries]
# How many stations the sprite's own outline is measured at: 25 puts one every four to six art rows, fine enough for
# the ends of the body (the sprite tapers over its last two rows) without copying the dither.
STATION_COUNT = 25
# The atlas helpers live in atlas so that spritescan can read the art without importing this generator.
art_box = atlas.art_box
load_atlas = atlas.load_atlas


def row_half(mask_row, alpha_row, width_px, cell_x):
    """One art row's half width in cells (turn 860, R4). With the row's own alpha coverage (`alpha_row`) the outer
    edge of the silhouette is where the paint stops covering the pixel: the columns just outside the solid part add
    their share of a pixel to the span, so the width steps by a fraction of an art pixel instead of a whole one —
    the antialiased edge is the only sub-pixel the 64-pixel sprite carries. 0 when the row is empty.
    """
    xs = [x for x in range(width_px) if mask_row[x]]
    if not xs:
        return 0.0
    x0, x1 = xs[0], xs[-1]
    if alpha_row is None:
        return (x1 - x0 + 1) * 0.5 * cell_x
    # Turn 981: the sprite's drop shadow is a soft alpha ramp outside the silhouette (alpha < 0.25 is shadow, not
    # paint). The old sum over three columns either side counted that ramp as if it were antialiasing and made a
    # row's width jump whenever the silhouette stepped a pixel or two (the shadow halo 1-3 px wide). Only the one
    # column directly beside the solid edge is read, and the shadow floor is taken off its coverage.
    def edge_cov(a):
        return max(0.0, (float(a) - 0.25) / 0.25) if a > 0.25 else 0.0

    cov_l = edge_cov(alpha_row[x0 - 1]) if x0 > 0 else 0.0
    cov_r = edge_cov(alpha_row[x1 + 1]) if x1 + 1 < width_px else 0.0
    return (x1 + 1 + cov_r - (x0 - cov_l)) * 0.5 * cell_x


def sample_rows(mask, width_px, height_px, count, cell_x, alpha=None):
    """The silhouette's half width at `count` stations along the car, in cells. The mask is the art's alpha, top row
    first, so row 0 is the car's front. A station is the median of the rows between its two neighbours rather than a
    single row: one row can land on a notch (a wheel arch, a door handle) and the body would dent there, while a
    median keeps a real waist of the sprite and drops a one-row dither. Each row's width is read with its alpha
    coverage (`row_half`) when the alpha plane is given."""
    centres = [i * (height_px - 1) / float(count - 1) for i in range(count)]
    rows = []
    for i in range(count):
        lo = 0 if i == 0 else int(round((centres[i - 1] + centres[i]) * 0.5))
        hi = height_px - 1 if i == count - 1 else int(round((centres[i] + centres[i + 1]) * 0.5))
        widths = []
        for y in range(lo, hi + 1):
            hw = row_half(mask[y], None if alpha is None else alpha[y], width_px, cell_x)
            if hw > 0.0:
                widths.append(hw)
        if not widths:
            rows.append((i, None))
            continue
        widths.sort()
        rows.append((i, widths[len(widths) // 2]))
    known = [hw for _r, hw in rows if hw]
    fallback = max(known) if known else width_px * 0.5 * cell_x
    return [(r, hw if hw else fallback) for r, hw in rows]



def row_half_widths(mask, width_px, height_px, cell_x, alpha=None):
    """The silhouette's half width at every art row, in cells: the same measurement `sample_rows` takes, but one
    row at a time instead of a median over a band of six, and off the alpha mask rather than the smoothed body
    mask. The 25 stations are a smooth curve and cannot describe a profile that steps between rows (a tractor's
    nose is a wavy outline — the bumper, the waist, the fender — and its end rows step from 10 to 24 px in two
    rows), so the builder gets the rows themselves and lofts the outline from them where it can follow one. With
    the alpha plane each row's width is read with its edge coverage (`row_half`, turn 860): sub-pixel, so the flank
    does not stair-step a whole art pixel a row."""
    rows = []
    for y in range(height_px):
        hw = row_half(mask[y], None if alpha is None else alpha[y], width_px, cell_x)
        rows.append(hw if hw > 0.0 else None)
    known = [hw for hw in rows if hw]
    fallback = max(known) if known else width_px * 0.5 * cell_x
    # A flat list, one entry per art row from row 0 (the front): a [row, half] pair per row is four lines of JSON
    # each and the row number is the index anyway.
    return [round(hw if hw else fallback, 6) for hw in rows]


def shared_cabin_bands(table, sprites):
    """The cabin band of every car that draws a sprite another car draws too, taken from the full-size car on that
    sprite.

    A sprite is one drawing: the rows of the windscreen, the roof and the rear window are in the picture and cannot
    differ between the cars that show it. The game's table window offsets do differ — the hot dog dummies (26 at
    30x58, 85 at 46x81) draw sprite 20 scaled down and their own offsets put the band 59..125 / 52..141 right across
    the hot dog, where the full-size Hot Dog Van (44x86) reads the cab at 28..170 — so the rows the largest car on
    the sprite reads are the ones every car on it uses. Returns {car number: band dict} for the scaled cars only (the
    full-size car is measured as usual)."""
    groups = {}
    for number, info in table.items():
        groups.setdefault(info.get("sprite"), []).append(number)
    out = {}
    for sprite_index, cars in groups.items():
        if len(cars) < 2:
            continue
        reference = max(cars, key=lambda n: (table[n].get("h", 0), -n))
        sprite = sprites.get(sprite_index)
        if sprite is None:
            continue
        info = table[reference]
        art, _w, _h = art_box(sprite)
        try:
            parts = spritescan.SpriteParts(art, info, 1.0, trust_art=vehicle_types.shape_trusts_art(reference),
                                           kind=vehicle_types.vehicle(reference)[1],
                                           shape=vehicle_types.body_shape(reference),
                                           style=vehicle_types.vehicle(reference)[2])
        except Exception:
            continue
        cabin = parts.cabin
        if not cabin or not cabin.get("roof") or not cabin.get("windscreen"):
            continue
        band = {"roof": tuple(cabin["roof"]), "windscreen": tuple(cabin["windscreen"]),
                # A van has no sedan rear screen (spritescan._reconcile_cabin, review 2, S3): its shared band
                # carries no rear window either, and the scaled dummies on the same sprite take the same None.
                "rear_window": tuple(cabin["rear_window"]) if cabin.get("rear_window") else None,
                "canopy": bool(cabin.get("canopy")),
                "synthetic": list(cabin.get("synthetic") or [])}
        for number in cars:
            if number != reference:
                out[number] = band
    return out


def refresh_doors(folder):
    """Replaces `door_art` in every car_spec_NNN.json of `folder` with the records measured into `folder`/doors.json
    (trimmed to DOOR_ART_FIELDS), leaving the rest of each spec untouched."""
    with open(os.path.join(folder, "doors.json"), "r", encoding="utf-8") as handle:
        measured = {int(k): v for k, v in json.load(handle)["doors"].items()}
    changed = 0
    for path in sorted(glob.glob(os.path.join(folder, "car_spec_*.json"))):
        number = int(os.path.basename(path)[9:12])
        if number not in measured:
            continue
        with open(path, "r", encoding="utf-8") as handle:
            spec = json.load(handle)
        art = door_art_records(measured[number])
        if spec.get("door_art") == art:
            continue
        spec["door_art"] = art
        with open(path, "w", encoding="utf-8") as handle:
            json.dump(spec, handle, indent=1)
        changed += 1
    print("%d car specs refreshed from %s" % (changed, os.path.join(folder, "doors.json")))
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--atlases", default="", help="addons/atlases with car_body.json and its pages")
    parser.add_argument("--cars", default="", help="the JSON REG2_3D_CARDBG wrote")
    parser.add_argument("--only", default="", help="comma separated car numbers, all by default")
    parser.add_argument("--dump-spec", default="", help="write one car_spec_NNN.json per car into this folder, for the "
                                                       "Blender builder (tools/models/blender/build_car.py) to model from")
    parser.add_argument("--refresh-doors", default="", help="only replace the `door_art` of every existing "
                                                           "car_spec_NNN.json in this folder with the measurement in "
                                                           "its doors.json (no sprite re-measurement)")
    args = parser.parse_args()
    if args.refresh_doors:
        return refresh_doors(args.refresh_doors)
    if not args.atlases or not args.cars:
        parser.error("--atlases and --cars are required")
    if not args.dump_spec:
        parser.error("--dump-spec is required: the models are built by the Blender builder from the specs")

    with open(args.cars, "r", encoding="utf-8") as handle:
        table = {int(car["car"]): car for car in json.load(handle)["cars"]}
    doors_measured = {}
    doors_path = os.path.join(args.dump_spec, "doors.json")
    if os.path.exists(doors_path):
        with open(doors_path, "r", encoding="utf-8") as handle:
            doors_measured = {int(k): v for k, v in json.load(handle)["doors"].items()}
    sprites = load_atlas(args.atlases)
    wanted = {int(v) for v in args.only.split(",") if v.strip()} if args.only else None
    shared_bands = shared_cabin_bands(table, sprites)

    skipped = []
    for number in sorted(table):
        if wanted is not None and number not in wanted:
            continue
        info = table[number]
        sprite = sprites.get(info["sprite"])
        if sprite is None:
            skipped.append((number, "no sprite %d in the atlas" % info["sprite"]))
            continue
        # The spec the Blender builder reads: everything measured from the sprite, with no geometry at all. The
        # art itself is not copied — the builder samples the atlas with the same `sprite` index.
        art, width_px, height_px = art_box(sprite)
        # The measured side doorways in art rows (doors.json, `spritescan.py doors`): the front-most and rear-most
        # doorway edge. The scanner re-reads the cabin band off the art's own profile where the game's table put
        # it off the doorways (`spritescan.SpriteParts._band_from_profile`). The doorway's model-space z is what
        # the door recorder wrote (`z0` front edge .. `z1` rear edge, `door_model_span`: z = L/2 - t L with t the
        # row's share of the silhouette) and the art row is `z_of_row` inverted — z = -L/2 + row/art_h L — so the
        # two agree without a pixel round trip (the door records live in the opening frames' own canvas, which is
        # not the car sprite's).
        side_doors = [d for d in doors_measured.get(number, [])
                      if d.get("side") in ("left", "right") and "z0" in d]
        door_rows = None
        if side_doors:
            length_cells = info["h"] / float(PIXELS_PER_CELL)
            door_rows = (min((d["z0"] / length_cells + 0.5) * height_px for d in side_doors),
                         max((d["z1"] / length_cells + 0.5) * height_px for d in side_doors))
        # A declared body shape (tools/cars/vehicle_types.py: BODY_SHAPES) is measured with the art trusted over
        # the table's window offsets, which do not always agree with what the sprite draws.
        parts = spritescan.SpriteParts(art, info, 1.0, trust_art=vehicle_types.shape_trusts_art(number),
                                       kind=vehicle_types.vehicle(number)[1], shape=vehicle_types.body_shape(number),
                                       style=vehicle_types.vehicle(number)[2], door_rows=door_rows,
                                       cabin_rows=shared_bands.get(number))
        # The sprite's own canvas and the rectangle its art sits in: the plan uv maps the model's top surfaces
        # to those pixels, and the renderer binds the sprite itself as the texture there.
        # The same ALPHA_SOLID threshold the atlas box is cropped with (atlas.art_box): the raw alpha bbox included
        # the sprite's drop shadow on the widest rows, so art_rect and the art the builder reads were not the
        # same rectangle (review 2, S7).
        _art_alpha = sprite.split()[3].point(lambda v: 255 if v >= atlas.ALPHA_SOLID else 0)
        art_rect = _art_alpha.getbbox() or (0, 0, sprite.width, sprite.height)
        name, kind, style = vehicle_types.vehicle(number)
        cabin = parts.cabin
        # A split windscreen: the measured pillar between the panes, unless `vehicle_types.split_screen` knows
        # the measurement misread this car's art (see SPLIT_SCREENS there).
        split_override = vehicle_types.split_screen(number)
        windscreen_split = (split_override if split_override is not None
                            else (bool(cabin.get("windscreen_split")) if cabin else False))
        # The body as sections (tools/cars/spritescan.py sections): the average shape of the bonnet, the windscreen, the
        # roof, the rear window and the tail, instead of the silhouette pixel by pixel. The builder lofts through
        # these numbers, so the dither of the art does not end up in the model.
        cut = spritescan.sections(parts)
        # The rim: the band of pixels just inside the silhouette, which is the visible side of the body (doors,
        # bumpers). The renderer rebuilds it from the sprite at load and puts it on the flanks; the study reads
        # the same measurement here, so the two can be compared.
        rim = spritescan.rim(parts)
        spec = {
            "car": number,
            "name": name,
            "type": kind,
            "style": style,
            "shape": {"body": vehicle_types.body_shape(number),
                      "doors": vehicle_types.door_swing(number)},
            # The per-model build switches (tools/cars/vehicle_types.py: BUILD_OVERRIDES): what the builder cannot
            # read off the sprite and was measured model by model — the tub ring's chords a side (`tub_arc`), the
            # 1940s bonnet sculpt (`bonnet_wings`), the pre-D1-1.1 arch section (`arch_pinch`). Written into the
            # JSON so a model's own configuration travels with the car instead of sitting in a list in the builder.
            "build": vehicle_types.build_overrides(number),
            # The measured narrow-bonnet groove of the 1940s front (spritescan.SpriteParts.hood_catwalk): whether the
            # art draws a dark shut line between a narrow bonnet and the fenders, and the half-width fraction it
            # sits at near the front of the bonnet and at the cowl. The builder uses it for the pontoon hull.
            "hood_shape": parts.hood_catwalk(),
            "sprite": info["sprite"],
            "size_px": [info["w"], info["h"]],
            "art_px": [parts.width, parts.height],
            "cells_per_px": [info["w"] / PIXELS_PER_CELL / parts.width,
                             info["h"] / PIXELS_PER_CELL / parts.height],
            "canvas_px": [sprite.width, sprite.height],
            "art_rect": list(art_rect),
            "table": {k: info[k] for k in ("front_window", "rear_window", "front_wheel", "rear_wheel")
                      if k in info},
            "station_half_widths_px": sample_rows(parts.body_mask, parts.width, parts.height, STATION_COUNT,
                                                  info["w"] / PIXELS_PER_CELL / parts.width, alpha=parts.alpha),
            # The same outline at every art row (see `row_half_widths`): the sprite's own alpha, not the smoothed
            # body mask the stations come from, because that is the silhouette the plan is compared against.
            "row_half_widths_px": row_half_widths(parts.mask, parts.width, parts.height,
                                                  info["w"] / PIXELS_PER_CELL / parts.width, alpha=parts.alpha),
            "wheels": [dict(w) for w in parts.wheels],
            "lamp_front": [dict(v) for v in parts.lamp_front],
            "lamp_rear": [dict(v) for v in parts.lamp_rear],
            # The lamps straight from the game's own sprite deltas (REG2_3D_CARDBG writes them beside the table):
            # [found, px, py] per side, in pixels from the sprite's centre, front towards +y. The same pixels the
            # top-down view puts its headlight cones on, so the model's lamps sit where the game's do.
            "lamp_px": info.get("lamp_px", [[0, 0, 0], [0, 0, 0]]),
            # The cabin the art draws: the row bands of the windscreen, the roof and the rear window along the
            # sprite's centre line (None when the art did not yield them / the game's table was the only
            # source). `canopy` marks a car whose whole cabin is glass, a convertible seen from above.
            "glass": {
                "roof": list(cabin["roof"]) if cabin and cabin.get("roof") else None,
                "windscreen": list(cabin["windscreen"]) if cabin and cabin.get("windscreen") else None,
                "rear_window": list(cabin["rear_window"]) if cabin and cabin.get("rear_window") else None,
                "canopy": bool(cabin.get("canopy")) if cabin else False,
                # Two panes with a pillar between them: the sprite paints a strip down the middle of the glass
                # (spritescan.SpriteParts._split_post). The builder hangs a slim post there; `windscreen_post`
                # carries where the post stands (offset in half-widths) and how wide it is (share of the body).
                # `vehicle_types.split_screen` overrides the measurement on the cars whose art cannot be read
                # that way (a grille, a hot dog or a container top sitting in the band).
                "windscreen_split": windscreen_split,
                "windscreen_post": (cabin.get("windscreen_post") if cabin and windscreen_split else None) or
                                   {"present": False, "x": 0.0, "w": 0.0},
                # A split rear window (spritescan.SpriteParts._rear_split): the two panes of the art's V with a
                # pillar between them — a hole in the glass mask down the middle of the band, with glass either
                # side of it. The builder hangs the same slim post as the windscreen's.
                "rear_window_split": bool(cabin.get("rear_window_split")) if cabin else False,
                "rear_post": (cabin.get("rear_post") if cabin else None) or
                             {"present": False, "x": 0.0, "w": 0.0},
                # The measured plan of each screen band (spritescan.SpriteParts._glass_band): the half width the
                # glass reaches as a fraction of the body's own, the width it starts and ends at (the taper in
                # plan — a split rear window's V narrows to the tail, a windscreen widens to the roof), the share
                # of the band's length its corners round over past that taper at the front and the rear, and the
                # row the taper's panes close at (`apex`, a V rear window running on past the band). The builder
                # lays the glass pane out with these and ends a tapering cabin at the apex.
                "windscreen_band": ((cabin.get("glass_band") or {}).get("windscreen") if cabin else None) or
                                   {"half": 0.0, "corner_front": 0.0, "corner_rear": 0.0, "half_front": 0.0,
                                    "half_rear": 0.0, "apex": 0.0, "glass_rows": [0, 0]},
                "rear_band": ((cabin.get("glass_band") or {}).get("rear_window") if cabin else None) or
                             {"half": 0.0, "corner_front": 0.0, "corner_rear": 0.0, "half_front": 0.0,
                              "half_rear": 0.0, "apex": 0.0, "glass_rows": [0, 0]},
                # The bow of the windscreen's front edge (spritescan.SpriteParts.windscreen_bow): how much the
                # corners of the screen sit back from its middle, and the half width that was measured at. A
                # screen that curves round into the pillars measures several pixels; a flat one measures zero.
                "windscreen_bow": parts.windscreen_bow(),
                # Which of the two screens the art itself drew. The rest were placed from the game's own window
                # offsets (spritescan._reconcile_cabin) and are a position, not proof that glass is drawn there —
                # a van's back is a door, and a synthesized rear window must not put glass on it.
                "windscreen_measured": bool(cabin) and "windscreen" not in (cabin.get("synthetic") or []),
                "rear_window_measured": bool(cabin) and "rear_window" not in (cabin.get("synthetic") or []),
                # The roof carries a painted emblem / livery (spritescan.SpriteParts.roof_livery): the builder
                # maps such a roof with the plan uv (the art) instead of one flat colour sampled from its middle.
                "roof_livery": parts.roof_livery(),
            },
            # Where the sprite paints an emergency light bar on the roof (spritescan.SpriteParts.roof_beacon): the
            # Cop Car's and the SWAT Van's red/blue band, as a share of the roof's length from its front. None
            # when the roof has no such colour; the builder then keeps its own default position.
            "beacon": parts.roof_beacon(),
            # A taxi's roof sign as the sprite paints it (spritescan.SpriteParts.roof_sign): the dark box inside
            # the roof band — its row share along the roof, its length and its half width. Taxis only: the
            # builder puts the lit sign on that box instead of at the roof's middle.
            "roof_sign": parts.roof_sign() if style == "taxi" else None,
            "doors": info.get("doors", 4),
            # How many people the car carries (the game's `passengers` plus the driver): a car has no more doors
            # than seats, which is what tells a real four-door from the table splitting a coupe's door in two.
            "seats": int(info.get("passengers", 0)) + 1,
            # Where the game puts a pedestrian at this car's doors (car_info::doors, rx/ry in sprite pixels):
            # the Blender builder hangs the door panels there (build_car.py: add_doors).
            "door_px": info.get("door_px") or [],
            # The doors as the sprite's own opening frames show them (tools/cars/spritescan.py doors --out doors.json beside the
            # specs): the doorway's span along the body and the end the open door stays attached to. Absent for a
            # door the game has no delta art for — the builder then falls back to the table's door positions.
            "door_art": door_art_records(doors_measured.get(number, [])),
            "sections": cut,
            # Per-pixel part segmentation (tools/cars/carparts.py): bonnet, roof, boot, glass, doors, bumpers,
            # grille, mirrors, lamps, vents and ornaments, with row-span contour profiles as fractions of the
            # body. The builder places its details from these measurements instead of guessing rectangles.
            "parts": carparts.analyse(parts),
            # The art's own high-pass shading as a relief grid (spritescan.SpriteParts.relief_rows, plan P1): 25 rows
            # along the body by 5 shares of the half width, ±1.0 = a full highlight or groove. The builder lifts the
            # lid by it (build_car.py LID_RELIEF); the cells interpolation happens there, on the model's z.
            "relief": {"shares": [0.0, 0.25, 0.5, 0.75, 1.0], "values": parts.relief_rows()},
            "rim": {"depth_px": rim["depth_px"], "half_px": rim["half_px"], "ratio": rim["ratio"],
                    "band_px": rim["band_px"], "end_rear_px": rim["end_rear_px"],
                    "end_front_px": rim["end_front_px"]} if rim else None,
            # The side elevation (tools/cars/vehicle_types.py): the heights a top-down sprite cannot show, guessed
            # per kind in one documented table, so the vertical layout is tunable instead of scattered literals.
            "profile": vehicle_types.profile(kind, style),
        }
        with open(os.path.join(args.dump_spec, "car_spec_%03d.json" % number), "w", encoding="utf-8") as handle:
            json.dump(spec, handle, indent=1)
        continue
    for number, why in skipped:
        print("car %03d skipped: %s" % (number, why))


if __name__ == "__main__":
    sys.exit(main())
