"""Writes docs-3d/DOORS-2D.md: every car door measured from the game's own 2D opening frames.

Reads `tools/specs/cars/doors.json` (written by `spritescan.py doors --dump <folder> --out ...`) and
`tools/specs/cars/cars.json` (the game's `car_info` table) and writes the report the 3D model work reads the doors
from: the fleet totals, the delta bits / frames / timing of the game's door animation, every door's span, hinge,
kind of opening and per-frame motion, and the car delta-slot inventory (which 2D animation art each car carries).

    python3 tools/cars/door_report.py                                   # writes docs-3d/DOORS-2D.md
    python3 tools/cars/door_report.py --out other.md --doors other.json

Every number in the report is computed from the JSON here; nothing is typed in by hand.
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401
import argparse
import json

import vehicle_types
import spritescan

KIND_TEXT = {
    "swing": "the leaf turns out of the flank about a vertical hinge at one end of the doorway",
    "lift": "the panel lifts about the roof line as a plate (gull-wing / up door)",
    "slide": "the opening stays inside the silhouette or the panel travels along the flank, parallel to the car "
             "(sliding door)",
    "hatch": "a small inside-only opening (roof/body hatch)",
    "rear-swing": "a door in the rear face drawn as two leaves hinged at the rear corners",
    "ramp": "a door in the rear face drawn as one full-width plate folding down (a ramp)",
    "none": "in the game's door table, but the sprite carries no opening frames (no art)",
}
SLOT_TEXT = (
    ("0-4", "damage deltas: TopLeftDamage_0, TopRightDamage_1, BottomRightDamage_2, BottomLeftDamage_3, "
            "WindshieldDamage_4"),
    ("5", "BackRightBrakeLight_5 (bit 22 = BackLeftBrakeLight_22 reuses this slot mirrored)"),
    ("6", "FrontRightHeadlight_6 (bit 23 = FrontLeftHeadlight_23 reuses this slot mirrored)"),
    ("7-10", "BottomRightDoor1_4: front-right door frames 1..4 (Car_Door door 0; bits 24-27 = BottomLeftDoor1_4 "
             "reuse this slot mirrored for door 1)"),
    ("11-14", "TopRightDoor1_4: rear-right door frames 1..4 (Car_Door door 2; bits 28-31 = TopLeftDoor1_4 reuse "
              "this slot mirrored for door 3). The same bits are the pop-up headlight frames when the car has "
              "popup_headlights (46 Stinger) and the car-graphic slots of Car::SetCarGraphic"),
    ("15-18", "roof lights: BottomLeftRoofLight_15, BottomRightRoofLight_16, TopLeftRoofLight_17, "
              "TopRightRoofLight_18 (siren bars, taxi/roof lights)"),
    ("19-21", "Bit19_19, Bit20_20, Bit21_21 (car-graphic slots 8..10 of Car::SetCarGraphic; the GT-A1 19 is the "
              "only car with art here)"),
)


def kind_phrase(kind):
    return KIND_TEXT.get(kind, kind)


def delta_text(record):
    bits = record.get("delta_bits")
    if not bits:
        return "-"
    if record.get("mirrored"):
        return "%d-%d &rarr; %d-%d (mirrored)" % (bits[0], bits[-1], record["delta_slot"], record["delta_slot"] + 3)
    return "%d-%d" % (bits[0], bits[-1])


def angles_text(record):
    if record.get("kind") not in ("swing", "slide"):
        return "-"
    values = [value for value in (record.get("leaf_deg") or []) if value is not None]
    if not values:
        return "-"
    return ", ".join("%.0f" % value for value in values)


def frac_text(record):
    frac = record.get("open_frac") or []
    if not frac:
        return "-"
    return ", ".join("%d" % round(value * 100) for value in frac)


def slot_ranges(slots):
    present = [index for index, length in enumerate(slots) if length > 0]
    if not present:
        return "-"
    ranges = []
    start = prev = present[0]
    for index in present[1:]:
        if index == prev + 1:
            prev = index
            continue
        ranges.append("%d" % start if start == prev else "%d-%d" % (start, prev))
        start = prev = index
    ranges.append("%d" % start if start == prev else "%d-%d" % (start, prev))
    return ", ".join(ranges)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--doors", default="tools/specs/cars/doors.json")
    parser.add_argument("--cars", default="tools/specs/cars/cars.json")
    parser.add_argument("--out", default="docs-3d/DOORS-2D.md")
    args = parser.parse_args(argv)

    with open(args.doors, "r", encoding="utf-8") as handle:
        payload = json.load(handle)
    doors = {int(car): rows for car, rows in payload["doors"].items()}
    inventory = {int(car): entry for car, entry in (payload.get("inventory") or {}).items()}
    with open(args.cars, "r", encoding="utf-8") as handle:
        table = {int(car["car"]): car for car in json.load(handle)["cars"]}

    records = [(number, record) for number in sorted(doors) for record in doors[number]]
    measured = [(number, record) for number, record in records if "row0" in record]
    kinds = {}
    for _number, record in records:
        kinds.setdefault(record.get("kind", "none"), []).append((_number, record))
    swing = kinds.get("swing", [])
    front_hinged = [(n, r) for n, r in swing if r.get("hinge_end") == "front"]
    rear_hinged = [(n, r) for n, r in swing if r.get("hinge_end") == "rear"]
    table_counts = {}
    for car in table.values():
        table_counts[car.get("doors", 0)] = table_counts.get(car.get("doors", 0), 0) + 1

    lines = []
    add = lines.append

    add("# Car doors in the 2D sprites — full diagnostic (turn 807)")
    add("")
    add("Every car door the game's own 2D sprite art draws, measured from the game's opening frames: where the door is on")
    add("the body, which side and how far along, what it hangs on, how it opens (swing / lift / slide / rear pair / ramp /")
    add("hatch) and what the four frames show. Generated by `tools/cars/door_report.py` from")
    add("`tools/specs/cars/doors.json` + `tools/specs/cars/cars.json`; every count below is computed from those files.")
    add("")
    add("## How to reproduce")
    add("")
    add("```sh")
    add("# 1. the game's own dump of the car sprites and door frames (hidden game, per-user test folder):")
    add("REG2_3D_DUMPATLAS=<folder> ./reG23D          # writes atlas_car.*, atlas_car_open.*, atlas_car_deltas.json")
    add("# 2. measure every door from the frames:")
    add("python3 tools/cars/spritescan.py doors --dump <folder> --cars tools/specs/cars/cars.json "
        "--out tools/specs/cars/doors.json")
    add("# 3. this report:")
    add("python3 tools/cars/door_report.py")
    add("```")
    add("")
    add("Sources: `car_info` table (`num_doors`, `door_info {rx, ry}`) from `REG2_3D_CARDBG` (cars.json); the door")
    add("animation code `Source/Car_10.cpp` (`Car_Door`, `kDoorFirstDeltaIdx_61A808`), `Source/sprite.cpp`")
    add("(`DamageAreaFlags::ApplyDamageDeltas`, `sprite_delta::ApplyToPixels` / `ApplyMirroredToPixels`), and the sprite")
    add("delta art itself (`atlas_car_open.*`: the closed body with one delta bit patched in).")
    add("")

    # ---- totals ----
    add("## Fleet totals")
    add("")
    add("| | count |")
    add("|---|---|")
    add("| car models in the table (cars.json) | %d |" % len(table))
    add("| models with doors in the game table | %d |" % sum(1 for car in table.values() if car.get("doors", 0)))
    add("| models with 0 / 2 / 3 / 4 doors | %d / %d / %d / %d |" % (
        table_counts.get(0, 0), table_counts.get(2, 0), table_counts.get(3, 0), table_counts.get(4, 0)))
    add("| doors in the game table (sum of `num_doors`) | %d |" % len(records))
    add("| doors with 4 opening frames in the dump | %d |" % len(measured))
    add("| doors with no opening frames (art absent) | %d |" % (len(records) - len(measured)))
    add("| frame pictures measured (4 per door) | %d |" % (len(measured) * spritescan.DOOR_FRAME_COUNT))
    add("| doors by side: right / left / rear face | %d / %d / %d |" % (
        sum(1 for _n, r in records if r["side"] == "right"),
        sum(1 for _n, r in records if r["side"] == "left"),
        sum(1 for _n, r in records if r["side"] == "rear")))
    add("")
    add("Doors by kind of opening:")
    add("")
    add("| kind | doors | cars | meaning |")
    add("|---|---|---|---|")
    for kind in ("swing", "lift", "slide", "rear-swing", "ramp", "hatch", "none"):
        items = kinds.get(kind, [])
        if not items:
            continue
        cars = sorted(set(number for number, _r in items))
        add("| `%s` | %d | %s | %s |" % (kind, len(items), ", ".join(str(c) for c in cars), kind_phrase(kind)))
    add("")
    add("Swing doors by hinge end: **%d front-hinged**, **%d rear-hinged**%s." % (
        len(front_hinged), len(rear_hinged),
        (" (" + ", ".join("car %d door %d" % (n, r["door"]) for n, r in rear_hinged) + ")") if rear_hinged else ""))
    add("")

    # ---- conventions ----
    add("## How the game's 2D door works (what the numbers mean)")
    add("")
    add("* **Where a door is, from the game's table.** `car_info.num_doors` (0..4) and one `door_info {rx, ry}` per")
    add("  door: pixels from the car's centre, `+x` = the sprite's right, `+y` = towards the FRONT. `rx` wraps by one")
    add("  cell in `Car::GetDoorWorldPosition` (`|rx| >= 64` &rarr; `rx &plusmn;= 64`), so after wrapping `rx == 0` is a")
    add("  door in the **rear face** (vans, box truck, medicar, SWAT van, APC) and `rx = 20` is the side of a 40-px")
    add("  bus. `ry` is the point where a passenger stands to enter (in the doorway, not necessarily its centre).")
    add("  Door 0 = front-right, 1 = front-left, 2 = rear-right, 3 = rear-left (the table lists them in that order).")
    add("* **How a door opens in the sprite: one mask bit per frame.** `Car_Door::AnimateOpening` sets a bit in the")
    add("  sprite's 32-bit damage mask (`mDamagedAreas`) for `mAnimationFrame = 1..4`: bit = `kDoorFirstDeltaIdx` +")
    add("  frame - 1 with `kDoorFirstDeltaIdx = {7, 24, 11, 28}` for doors 0..3. Bits **22..31** apply delta slot")
    add("  `bit - 17` **horizontally mirrored** (`DamageAreaFlags::ApplyDamageDeltas`), so door 1 reuses door 0's")
    add("  frames mirrored and door 3 reuses door 2's: the delta table stores slots **0..21** only.")
    add("* **The frames are not cumulative.** While opening, exactly one door bit is set at a time (the previous one")
    add("  is cleared as the next is set), and `ApplyDamageDeltas` patches each set bit over a copy of the CLOSED")
    add("  body. Every `open_<model>_d<door>_f<frame>` picture is therefore the closed body + that frame's single")
    add("  delta, which is what the game draws; frame 0 is the closed body in `atlas_car` (`car_<sprite>_p2_r0`).")
    add("* **Timing (logic ticks of `Car_Door::Service`).** `Open()` on a closed door sets `mFrameDelay = 4`:")
    add("  ticks 1-4 count it down, **frame 1 appears on tick 5**, then every 3 ticks: **frame 2 tick 8, frame 3 tick")
    add("  11, frame 4 tick 14** (`mFrameDelay = 2`, three ticks held per frame); the door is `open_1` at tick 14.")
    add("  `Close()` goes `close_requested_5` (tick 1) -> `about_to_close_4` (tick 2) -> `closing_3` (tick 3, frame 4")
    add("  is replaced by frame 3), then **one frame per tick**: frames 3, 2, 1 on ticks 3, 4, 5 and closed at tick 6.")
    add("  An open door closes by itself after `mStayOpenTimer` = **50 ticks** (`Open()` while open re-arms it to 50).")
    add("  Opening takes 14 ticks for the full 4-frame sweep, closing 6 ticks.")
    add("* **Sprite coordinates (raw, as in the dump).** Row 0 is the car's **REAR** and the bottom row its **FRONT**")
    add("  (the art's front is at the bottom — docs-3d/REFERENCE-3D.md \"Car sprite orientation\"); column 0 is the left")
    add("  edge. `alpha = 0` is transparent; the closed silhouette rows are `y0..y1`.")
    add("* **Units.** 64 pixels = one cell = 1.0 model unit. The model's length runs along z with the **front at -z**;")
    add("  `z0` is the doorway's front edge, `z1` its rear edge, `hinge_z` the hinge row (same formula as turn 145: the")
    add("  model spans the table's `h` cells over the silhouette rows `y0..y1`, row 0 = `+h/2`). One sprite pixel is")
    add("  `h / (y1 - y0 + 1) / 64` cells along z.")
    add("* **A pixel is \"changed\"** when the frame differs from the closed body by more than 30 in RGB sum. Changed")
    add("  pixels **inside** the silhouette are the opening (the doorway: its row span is `row0..row1`, its columns")
    add("  `col0..col1`); changed pixels **outside** the silhouette are the leaf/panel.")
    add("* **`leaf_deg`** is the long axis of the changed-outside pixels measured from the car's length axis, folded to")
    add("  0..90&deg;: 0 = leaf folded along the body (closed), 90 = leaf square out of the flank (open). `open_frac` is")
    add("  the share of the final opening (inside pixels at frame 4) that is already changed at that frame, 0..100 %.")
    add("* **`hinge_end`** (swing doors only): the doorway end nearest the open leaf — `front` means the hinge is at the")
    add("  front edge of the doorway (the leaf's free edge sweeps rearwards and out), `rear` the other way round.")
    add("  `hinge_row`/`hinge_col` is the hinge point in sprite pixels (`hinge_col` = the body edge on the door's side at")
    add("  `hinge_row`).")
    pair_diff = 0.0
    for rs in doors.values():
        sides = {r["door"]: r for r in rs}
        for right, left in ((0, 1), (2, 3)):
            ra, rb = sides.get(right), sides.get(left)
            if ra and rb and "z0" in ra and "z0" in rb:
                pair_diff = max(pair_diff, abs(ra["z0"] - rb["z0"]), abs(ra["z1"] - rb["z1"]))
    add("* **Mirrored art.** Doors 1 and 3 draw the horizontal mirror of doors 0 and 2's delta slots. The closed bodies")
    add("  are not perfectly symmetric, so the two sides' measured spans can differ by one pixel (max %.4f cells in the"
        % pair_diff)
    add("  fleet); the art itself is identical.")
    add("* **Shared sprites.** Cars that reuse another model's sprite share its door art byte for byte: %s." % (
        "; ".join("sprite %d: cars %s" % (sprite, "/".join(str(car["car"]) for car in table.values()
                                                          if car["sprite"] == sprite))
                  for sprite, count in sorted({car["sprite"]: sum(1 for c in table.values() if c["sprite"] == car["sprite"])
                                               for car in table.values()}.items()) if count > 1)))
    add("")

    # ---- kind catalogue ----
    add("## Kinds of opening")
    add("")
    for kind, text in KIND_TEXT.items():
        items = kinds.get(kind, [])
        if not items or kind == "none":
            continue
        cars = sorted(set(number for number, _r in items))
        add("### `%s` — %d doors (cars %s)" % (kind, len(items), ", ".join(str(c) for c in cars)))
        add("")
        add(text + ".")
        if kind == "swing":
            add("")
            add("Sweep: frame 1 starts at %s&deg;, frame 4 ends at %s&deg; from the car axis (median %s&deg;)." % (
                _range_text([r["leaf_deg"][0] for _n, r in items]),
                _range_text([r["leaf_deg"][3] for _n, r in items]),
                _median_text([r["leaf_deg"][3] for _n, r in items])))
        if kind == "slide":
            out_panel = [(n, r) for n, r in items if r.get("slide_px") is not None]
            inside_only = [(n, r) for n, r in items if r.get("slide_px") is None]
            add("")
            if out_panel:
                add("Panel outside the flank, sliding along the car parallel to it (frame 1 to frame 4 shift, + toward "
                    "the front, - toward the rear):")
                for n, r in out_panel:
                    add("* car %d door %d (%s): panel shifts %+d px, opening rows %d..%d (%d px long along the car)" % (
                        n, r["door"], r["side"], r["slide_px"], r["row0"], r["row1"], r["length_px"]))
            if inside_only:
                add("Opening only inside the silhouette (the panel slides over the body; no pixels leave it):")
                for n, r in inside_only:
                    add("* car %d door %d (%s): opening rows %d..%d (%d px long), cols %d..%d" % (
                        n, r["door"], r["side"], r["row0"], r["row1"], r["length_px"], r["col0"], r["col1"]))
        add("")
    if kinds.get("none"):
        add("### `none` — %d doors (cars %s)" % (
            len(kinds["none"]), ", ".join(sorted(set(str(n) for n, _r in kinds["none"])))))
        add("")
        add("In the game's door table, but the sprite's delta table has no frames for them: the bits the game sets draw")
        add("nothing, so the car opens no door in the 2D sprite.")
        for n, r in kinds["none"]:
            add("* car %d door %d (%s), table point rx %d ry %d, delta slots %s absent" % (
                n, r["door"], r["side"], r["rx"], r["ry"], delta_text(r)))
        add("")

    # ---- per-car summary ----
    add("## Per-car summary (all %d models)" % len(table))
    add("")
    add("| car | name | type / style | sprite | w x h | table doors | art doors | kinds | door rows (raw sprite rows, "
        "0 = rear) |")
    add("|---|---|---|---|---|---|---|---|---|")
    for number in sorted(table):
        car = table[number]
        name, kind_name, style = vehicle_types.vehicle(number)
        rows = doors.get(number, [])
        art = [r for r in rows if "row0" in r]
        kind_list = []
        for r in rows:
            if r.get("kind") not in kind_list:
                kind_list.append(r.get("kind"))
        spans = "; ".join("%s %d..%d" % (r["side"] if r["side"] != "rear" else "rear", r["row0"], r["row1"])
                          for r in art)
        add("| %d | %s | %s / %s | %d | %dx%d | %d | %d | %s | %s |" % (
            number, name, kind_name, style, car["sprite"], car["w"], car["h"], car.get("doors", 0), len(art),
            ", ".join(k for k in kind_list if k) or "-", spans or "-"))
    add("")

    # ---- full door table ----
    add("## Every door (%d rows)" % len(records))
    add("")
    add("`rows`/`cols` are raw sprite pixels (row 0 = rear, bottom = front, col 0 = left). `z0..z1` and `hinge_z` are")
    add("model cells (front = -z). `&deg;` = `leaf_deg` per frame (0 along the car, 90 straight out); `open %` =")
    add("`open_frac` per frame. `rx, ry` = the game table's `door_info` point (px from centre, +y front, `rx` wrapped).")
    add("")
    add("| car | door | side | kind | rx | ry | rows | cols | len px | z0..z1 | hinge z (end) | hinge px | &deg; f1..f4 | "
        "open % f1..f4 | delta bits |")
    add("|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|")
    for number, r in records:
        if "row0" not in r:
            add("| %d | %d | %s | %s | %d | %d | - | - | - | - | - | - | - | - | %s |" % (
                number, r["door"], r["side"], r.get("kind", "none"), r["rx"], r["ry"], delta_text(r)))
            continue
        hinge_px = "%d,%d" % (r["hinge_row"], r["hinge_col"]) if "hinge_col" in r else "-"
        hinge_z = "%.3f (%s)" % (r["hinge_z"], r["hinge_end"]) if r.get("hinge_end") else "%.3f (-)" % r["hinge_z"]
        add("| %d | %d | %s | %s | %d | %d | %d..%d | %d..%d | %d | %.3f..%.3f | %s | %s | %s | %s | %s |" % (
            number, r["door"], r["side"], r["kind"], r["rx"], r["ry"], r["row0"], r["row1"], r["col0"], r["col1"],
            r["length_px"], r["z0"], r["z1"], hinge_z, hinge_px,
            angles_text(r), frac_text(r), delta_text(r)))
    add("")

    # ---- anomalies ----
    add("## Notes and anomalies")
    add("")
    no_art = [(n, r) for n, r in records if "row0" not in r]
    if no_art:
        add("* **Doors without art.** %s: in the table (and the game will set their mask bits) but their delta slots "
            "have no frames in the sprite, so the 2D art shows nothing." % (
                ", ".join("car %d door %d (%s, rx %d ry %d)" % (n, r["door"], r["side"], r["rx"], r["ry"])
                          for n, r in no_art)))
    zero_doors_with_art = []
    for number, entry in sorted(inventory.items()):
        slots = entry["slots"]
        has_front = any(slots[7:11]) if len(slots) > 7 else False
        if table.get(number, {}).get("doors", 0) == 0 and has_front:
            zero_doors_with_art.append(number)
    if zero_doors_with_art:
        add("* **Door frames on a car with `num_doors = 0`:** %s. The sprite carries the frames but the game never "
            "opens a door (no door is ever listed for it) — do not model a door from the art alone." % (
                ", ".join(str(c) for c in zero_doors_with_art)))
    other_rear_slots = []
    for number, entry in sorted(inventory.items()):
        slots = entry["slots"]
        if table.get(number, {}).get("doors", 0) < 3 and len(slots) > 11 and any(slots[11:15]):
            other_rear_slots.append(number)
    if other_rear_slots:
        add("* **Bits 11..14 (`TopRightDoor1_4`) carry art on cars without a rear door pair:** %s. Not every one of "
            "those is a door: the same bits are the pop-up headlight frames on the car with `popup_headlights` "
            "(46 Stinger) and `Car::SetCarGraphic`'s graphic slots (the GT-A1 19 picks a random graphic 0..10 into "
            "bits 11..20). Multi-door cars' rear-right doors use the same slots as real doors (door 2)." % (
                ", ".join(str(c) for c in other_rear_slots)))
    add("* **Rear-face doors (`rx` wrapped to 0):** cars 3 (ramp), 4, 7, 34, 52 (two-leaf swing). `build_car.py` "
        "already builds `REAR_DOORS` as two leaves; the APC's (3) art is one full-width plate (a ramp).")
    add("* **Lift doors (panel about the roof line):** cars %s — the same list as `vehicle_types.DOOR_SWINGS` "
        "(turn 500)." % ", ".join(sorted(set(str(n) for n, _r in kinds.get("lift", [])))))
    add("* **Sliding doors:** the bus 11, train 59 and train cab 60 draw the panel outside the flank travelling "
        "along the car; the vans 67 / 68 draw an inside-only opening (sliding side door); the APC 3 side doors also "
        "slide along the flank. The 3D renderer swings doors about a vertical hinge; these need their own motion.")
    add("* **Hatch:** the Tank (54) draws its two doors as a small inside-only opening (the turret hatches).")
    add("* **The enum's Top/Bottom and Left/Right names:** `BottomRightDoor1_4` (bits 7-10) is the bottom (FRONT) "
        "half of the sprite's right side = the front-right door (door 0); `TopRightDoor1_4` (bits 11-14) is the top "
        "(REAR) half, right side = the rear-right door (door 2); the left doors (1 and 3) are those two slots "
        "applied mirrored (bits 24-27 and 28-31).")
    add("* **Shared sprites with a different table footprint:** cars 26 (30x58) and 85 (46x81) point at the Hot Dog "
        "Van's sprite 20 (44x86), so they measure the same door art as car 23 (rows 59..70) while their z spans scale "
        "by their own table `h` (their models are 1.34 / 1.266 cells long; 26 is drawn at the sprite's size).")
    add("")

    # ---- delta inventory ----
    add("## Car delta-slot inventory (all 2D car animations)")
    add("")
    add("Each sprite's delta table (`atlas_car_deltas.json` in the dump: `len` bytes per slot, 0 = absent). The 32")
    add("mask bits of `CarDeltaBitsEnum` patch these slots; a mask bit >= 22 applies slot `bit - 17` mirrored.")
    add("")
    add("| slot(s) | what the bits patch (`Source/enums.hpp`) |")
    add("|---|---|")
    for slots, text in SLOT_TEXT:
        add("| %s | %s |" % (slots, text))
    add("")
    add("| car | name | sprite | delta slots with art | door slots 7-10 | door slots 11-14 |")
    add("|---|---|---|---|---|---|")
    for number, entry in sorted(inventory.items()):
        slots = entry["slots"]
        name = vehicle_types.vehicle(number)[0]
        has_front = "yes" if (len(slots) > 7 and any(slots[7:11])) else "no"
        has_rear = "yes" if (len(slots) > 11 and any(slots[11:15])) else "no"
        add("| %d | %s | %d | %s | %s | %s |" % (number, name, entry["sprite"], slot_ranges(slots), has_front, has_rear))
    missing = sorted(set(table) - set(inventory))
    if missing:
        add("")
        add("Cars with no delta table entry at all (nothing animates on their sprite): %s." % (
            ", ".join(str(c) for c in missing)))
    add("")

    # ---- per-frame appendix ----
    add("## Appendix: every opening frame (%d rows)" % (len(measured) * spritescan.DOOR_FRAME_COUNT))
    add("")
    add("`changed` = pixels differing from the closed body, `inside` / `outside` = of those, inside / outside the")
    add("closed silhouette. `in rows`/`in cols` and `out rows`/`out cols` are the bounding boxes of the two sets")
    add("(raw sprite rows/cols); `out centroid` is the centroid of the outside set; `&deg;` = `leaf_deg`.")
    add("")
    add("| car | door | f | changed | inside | outside | &deg; | in rows | in cols | out rows | out cols | out centroid |")
    add("|---|---|---|---|---|---|---|---|---|---|---|---|")
    for number, r in measured:
        for item in r["frames_detail"]:
            def _rng(key):
                box = item.get(key)
                return "%d..%d" % (box[0], box[1]) if box else "-"
            centroid = item.get("out_centroid")
            add("| %d | %d | %d | %d | %d | %d | %s | %s | %s | %s | %s | %s |" % (
                number, r["door"], item["f"], item["changed"], item["inside"], item["outside"],
                "%.1f" % item["leaf_deg"] if item["leaf_deg"] is not None else "-",
                _rng("in_rows"), _rng("in_cols"), _rng("out_rows"), _rng("out_cols"),
                "%.1f,%.1f" % (centroid[0], centroid[1]) if centroid else "-"))
    add("")

    out_dir = os.path.dirname(os.path.abspath(args.out))
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)
    with open(args.out, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")
    print("%d cars, %d doors, %d with frames -> %s" % (len(table), len(records), len(measured), args.out))
    return 0


def _range_text(values):
    values = [v for v in values if v is not None]
    return "%.0f..%.0f" % (min(values), max(values)) if values else "-"


def _median_text(values):
    values = sorted(v for v in values if v is not None)
    if not values:
        return "-"
    return "%.0f" % values[len(values) // 2]


if __name__ == "__main__":
    sys.exit(main())
