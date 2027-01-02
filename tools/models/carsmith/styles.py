"""The drawing board: what each car looks like from the side, which the top-down sprite cannot say.

Three layers, later ones win:  BASE  <-  FAMILIES[family]  <-  CARS[id].

Measured in the sprite's art rows (row 0 = the nose, the `art_px` space of the spec), read off the enlarged sprites:
    ws = (lower edge of the windscreen at the centre line, its upper edge, how far its corners are set back)
    rs = (upper edge of the rear screen, its lower edge, how far its corners stand ahead of the middle)
    cab, roof = half widths of the glass house at its foot and of the roof, in art columns
    hood = (half width of the bonnet at the nose, at the cowl)
gull = doors that lift with a piece of the roof: x = the hinge's distance from the centre line, angle, taper = the rear
pair runs out to a point, whole = side window and roof pane are one piece of glass. fold = the doors fold in two (their frames stand out as a V).
rail_line = height of the rail a sliding door runs on. door_swing = degrees, for a door the spec calls lifting though its frames swing out.
canvas = number of bays of a cloth top; side_open = rows where the cloth is cut away over the door.
emblem = (row, row, half width): the place for a gang's emblem where the free roof does not do (emblem.py).
ws_reach = art rows the windscreen's foot is moved towards the nose: the cars whose sprite leaves a pane too short to
see out of from the driver's seat (the first-person view) get a longer one, at the bonnet's cost.
lamp_x, tail_x = art columns of a headlight's and a brake light's centre from the centre line, for a car whose lamps
should not stand where the game lights them (lamps.json); 0 = where the family puts them.
cone = (row where the cabin starts to narrow towards the back, how full the curve is, half width of its tip), or None.
cone_rows = ((row, half width), ...) of the cone's foot where one curve does not follow the sprite.
dome = (row, row) between which the cabin's section turns into one arch over its foot, for a round tail that ends in a point; or None.
driver = (his seat, the wheel: cells from the middle, the wheel's size) where the doors leave his arm no room, or None.
lamp_row = the art row of the headlights' glass, for a car whose own patch (lamps.json) is no guide. A lamp whose place on the
sheet lies further back than that row moves down the nose to it, or stands out to it on a painted nacelle.
ws_taper = how much wider the windscreen is at its sill than at its head, seen from ahead; ws_level = the share of its half
width where the level sill meets the bonnet (car.py `screen`).
body_rows = ((row, half width), ...) of the body alone and tyre_x = the column of the tyres' outer faces, for wheels that stand
outside the wings; bar_width = the share of the nose's width a bumper spans.
grille ("shell", half width, half width, height, blades[, half a blade as a share of its pitch]) = a radiator of its own before the bonnet in a broad chrome shell with a round head
(Z-Type): its half widths at the foot and at the shoulders in cells, the height of its head (share of H), the blades.
rs_vee = two three-cornered panes side by side in the rear slope; on a cone the share of its width they take (True = all of it).
rear_split = the half width left open in the middle of the rear bumper (a jeep's spare wheel).
hood_nose = the bonnet's colour runs down the middle of the nose. big_board = a running board twice as deep.
panels = ((column, half width, row, row, height), ...): fields of the bonnet pressed up by a step, a pair each; slots = ((column,
half width, row, row), ...) and nostrils = (row, row, column, column): dark openings in a painted rim, one or a pair.
plain_hood = nothing is added to this bonnet (see raise_bonnet).
even = half width (art columns) of a side that runs straight from the front wing to the tail, whatever steps the sprite takes, or None.
lamps_in = (column, radius, height): a second lamp on either side, nearer the middle, besides those of `lamps`.
roof_even = the roof keeps one width from screen to screen (True = the traced roof's middle value, or a half width in columns).
hood_rows = ((row, half width), ...) of the bonnet between its nose and the cowl, where one even curve does not follow the sprite.
bumper_gap = how far the front bumper stands off the nose, cells.
nose_cleft = how far the face stands back between the bonnet's snout and the wings, cells; nose_cleft_x = where, a share of the
nose's half width.
nose_rake = how far the nose lies back: cells per cell of height above its foremost line. The front of the bonnet goes back with it.
long_ribs = ((column, half width, row, row, height), ...): pressings along the roof, a pair of each off the middle line.
roof_fields = ((half width in columns, row, row, height), ...): level fields pressed up one behind the other along the middle of the roof.
roof_panel = (half width in columns, row, row, height): the middle of the roof pressed up by a step. roof_lamps = (column, row): two small lamps on it.
gutter = the moulding over the side windows; a door much narrower than its cab leaves only a sliver of it.
fair = how strongly the roof is straightened, hood_fair = the same for the bonnet and its valleys, ease = the curves of bonnet, wings and boot (cells; hull._faired, _ease), 0 = as drawn.
ridge = height of the soft spine pressed into the bonnet (half of it in the boot), cells.
bars, mouth_size, bumper_size, tail_size = how much heavier than drawn: grille bars and frame, the opening of a grille
on the face, the bumpers, round tail lamps. ram = what stands on a bumper: "box", "post" (tall, with a rail) or "bullet".
rim = "cap", "moon" (a full disc), "turbine" (vanes round a pointed hub), "spoke", "wire", "steel", "truck". skirt = the rear wheels run behind spats.
true_cut = the points of a cut are put exactly on its line (smoother shut lines and frames; core.py `trim`).
ws_dome = the head of the windscreen follows the dome of the roof (a bubble's screen), instead of being cut off level.
head_bow = share of the windscreen's bow that is gone at its upper edge (1 = the edge runs straight across).
roof_from = row from which the roof has its own width, when it is `roof_wf` wide over the windscreen.
side_windows = ((row, row), ...): the panes of a side from the front, instead of those the doors give.
rs_end = row where the glass of a rear screen ends when the slope runs on behind it as sheet metal (a boat tail), or None.
rs_wrap = the rear screen and the last of side_windows are one pane on each side, bent over the edge of the roof (needs side_windows and rs_end).
Everything ending in _h, and belt/valley/fend/sill, is a share of the car's height H above the road; H, radii and
offsets are cells. Change a number here, rebuild that car, look at it: tools/models/carsmith/preview.py.
"""

# The table's H are true to scale, which looks squat from the game's camera: every passenger car stands this much taller
# than its H, on wheels this much larger. Length and width stay the sprite's.
GROW, GROW_WHEEL = 1.20, 1.08
# How much of a passenger car's drawn roof arch is kept: its crown from side to side, and how far its two ends lie under its
# highest point. The beetles are one arch from the windscreen to the bumper and keep theirs.
ROOF_ARCH, BEETLES = .70, (8, 38)
BONNET_FALL, SHELL_OVER = .045, .030       # level_bonnet, shares of H

BASE = dict(
    H=.315, rows=(9, 5, 8, 8), step=.026, cap_rows=6, skin=.002,
    # side elevation
    nose_h=.56, cowl_h=.64, hood_arch=.62, head_h=.965, rear_h=.955, roof_peak=.42, boot_h=.62, tail_h=.52, boot_arch=.25,
    ws_bulge=.10, rs_bulge=.14, roof_round=.009, rear_round=.020, base_round=.0, hood_crown=.055, roof_crown=.10, boot_crown=.05,
    sill=.155, belt_h=.615, belt_r=.60, valley_f=.52, valley_c=.58, valley_r=.55,
    # fenders
    fend_nose=.50, fend_f=.575, fend_m=.585, fend_r=.585, fend_tail=.50, fend_round=.026, waist=.42, tuck=.016, shoulder_exp=.72,
    valley_round=.6, shoulder=.012, fender_sweep=.0, flank_smooth=.008, flank_flat=0.0,
    # plan
    roof_wf=None, roof_from=None, hood_rows=None, roof_even=False, ws_dome=False, ws_taper=1.12, ws_level=.60, true_cut=False, roof_wr=None, cab_wr=None, straight=(.97, .90, .97), boot_w=None, boot_wt=None, nose_curve=1.0, tail_curve=1.0, tail_from_sprite=True,
    tumble_exp=1.15, glass_lean=.95, wall_bulge=.002, hood_exp=2.6, roof_exp=3.2, bow_exp=2.0, foot_crease=.10, cowl_crease=True, roof_fill=0,
    fair=.022, hood_fair=.016, ease=.045, even=None, gutter=True, lamps_in=None,
    # ends
    nose_in=.024, nose_d=.034, nose_exp=.58, nose_c=.27, nose_tuck=.05, nose_lean=.05, nose_rake=0, nose_cleft=0, nose_cleft_x=.55, end_reach=.16,
    tail_in=.024, tail_d=.034, tail_exp=.58, tail_c=.28, tail_tuck=.05, tail_lean=.05,
    # parts
    body_rows=None, tyre_x=None, bar_width=1, hood_nose=False,
    wheel=.066, tyre=.040, rim="cap", arch=1.13, lip=.0045, lip_mat=None, skirt=False,
    glass_frame="car_chrome", split_front=0.0, split_rear=0.0, canopy=False, ws_margin=(.006, .007, .011), ws_band=(.025, .015), screen_r=.007, rs_margin=(.007, .008, .012), rs_side=.66, rs_foot=.12, rs_corner=.011, rs_wrap=False, rear_flat=.45, cone=None, dome=None, cone_rows=None, rs_end=None, head_bow=.25, driver=None,
    side_sill=.015, rail=.018, pillar=.021, quarter=True, door_top=True, win_ease=.012, calm=1.2, canvas=0, side_open=None, seat_rows=None, rear_bumper=True,
    grille=None, lamps=("round", .015, .50, .74), tails=("round", .010, .47, .80), bumper=("car_chrome", .235, .032, .013), guards=2,
    spear=None, strips=(), mirrors=True, plate=True, win_r=.012, gull=None, door_swing=None, fold=False, rail_line=None, panes=0, win_doors=9, quarter_min=.085, tail_glass=None, exhaust=1, wipers=True, interior=True, extras=(), kit=("hinges", "cap", "cowl"), lamp_size=1.55, grille_size=1.28,
    # the heavy hand of the official renders: see `ridge` ... `ram` above
    ridge=.006, bars=1.40, mouth_size=1.25, bumper_size=1.28, tail_size=1.35, ram="bullet",
)

FAMILIES = {
    # 1940s: a narrow bonnet between separate wings, running into full-bodied doors.
    "forties": dict(
        H=.325, nose_h=.63, cowl_h=.645, hood_arch=.55, hood_crown=.10, belt_h=.635, belt_r=.60, boot_h=.62, tail_h=.40, boot_arch=.62,
        valley_f=.40, valley_c=.575, valley_r=.47, fend_nose=.42, fend_f=.555, fend_m=.59, fend_r=.545, fend_tail=.34, fend_round=.050,
        waist=.35, shoulder_exp=.95, valley_round=.9, fender_sweep=.035, roof_crown=.13, roof_peak=.38, rear_h=.95, rear_round=.05,
        base_round=.02, rs_bulge=.20, nose_d=.045, nose_exp=.66, nose_c=.25, tail_d=.050, tail_exp=.74, tail_c=.25, wheel=.070, tyre=.042,
        roof_exp=2.9, lamps=("round", .021, .47, .72), tails=("pod", .010, .42, .82), bumper=("car_chrome", .22, .034, .013), hood_exp=2.6,
        wall_bulge=.003, kit=("hinges", "cap", "cowl", "board", "rib", "side_louvres"),
        ridge=.009, ram="post", nose_rake=.18, nose_cleft=.028),
    # 1950s: full-width body, wings level with the bonnet.
    "fifties": dict(
        H=.315, nose_h=.57, cowl_h=.635, hood_crown=.05, valley_f=.54, valley_c=.60, valley_r=.56, fend_nose=.52, fend_f=.60, fend_m=.60,
        fend_r=.60, fend_tail=.53, fend_round=.034, lamps=("round", .017, .47, .76), spear=.44, rim="turbine", ridge=.007, nose_rake=.18, nose_cleft=.024, nose_d=.046, nose_exp=.70,
        kit=("hinges", "cap", "cowl", "spear", "rib", "ports")),
    "sport": dict(
        H=.268, nose_h=.50, cowl_h=.635, hood_arch=.66, hood_crown=.05, belt_h=.63, belt_r=.62, valley_f=.52, valley_c=.61, valley_r=.60,
        boot_h=.66, tail_h=.58, fend_nose=.46, fend_f=.66, fend_m=.62, fend_r=.685, fend_tail=.56, fend_round=.040, sill=.150,
        nose_d=.040, nose_exp=.68, nose_c=.27, tail_d=.028, tail_c=.32, wheel=.066, tyre=.046, rim="spoke", head_h=.965, roof_crown=.11,
        lamps=("round", .015, .47, .74), glass_frame="car_trim", bumper=("car_chrome", .27, .024, .016), guards=2, kit=("cap", "cowl", "side_louvres"),
        ridge=.005, lamp_size=1.40, ram="box", nose_rake=.16, nose_cleft=.016),
    "bubble": dict(H=.335, nose_h=.52, cowl_h=.60, belt_h=.57, belt_r=.56, boot_h=.56, tail_h=.42, valley_f=.46, valley_c=.54, valley_r=.50,
                   fend_nose=.44, fend_f=.53, fend_m=.53, fend_r=.53, fend_tail=.40, fend_round=.045, nose_d=.050, nose_exp=.72, nose_c=.27, tail_c=.27, tail_d=.050,
                   tail_exp=.74, roof_crown=.13, hood_crown=.09, wheel=.060, tyre=.036, hood_arch=.7, boot_arch=.6, base_round=.015,
                   side_sill=.028, rail=.027, ws_band=(.08, .05), rs_foot=.20, rim="moon", ridge=.005, nose_rake=.20, nose_cleft=.024),
    # Boxes on wheels: the cabin wall stands on the flank.
    "van": dict(H=.45, rows=(9, 2, 6, 12), nose_h=.56, cowl_h=.625, hood_arch=.6, head_h=.980, rear_h=.985, roof_peak=.5, straight=(.985, .985, 1.0), boot_h=.9, tail_h=.9,
                belt_h=.610, belt_r=.610, valley_f=.52, valley_c=.575, valley_r=.610, fend_nose=.50, fend_f=.55, fend_m=.600, fend_r=.600,
                fend_tail=.600, fend_round=.014, sill=.095, waist=.5, tuck=.006, roof_crown=.085, roof_exp=5.5, tumble_exp=1.3, wall_bulge=.0015,
                nose_d=.035, nose_exp=.6, nose_c=.15, tail_d=.022, tail_exp=.42, tail_c=.15, tail_tuck=.02, tail_lean=.01, tail_curve=.6, wheel=.076, tyre=.044,
                rim="steel", flank_flat=.75, shoulder=.004, glass_frame="car_trim", bumper=("car_chrome", .135, .040, .020), guards=2,
                lamps=("round", .020, .335, .70), tails=("bar", .010, .30, .86, .022), side_sill=.034, rail=.056, step=.024, spear=None, foot_crease=9, win_ease=.007,
                ws_margin=(.010, .010, .015), ws_band=(.12, .07), screen_r=.006, win_r=.007, exhaust=1, kit=("hinges", "visor", "cowl", "bonnet_louvres", "rivets", "hooks", "grab", "cap"),
                ridge=.004, ram="box", mouth_size=1.35, lamp_size=1.45),
}


import numpy as np


def car(family, ws, rs, cab, roof, hood, **kw):
    kw.update(family=family, ws=ws, rs=rs, cab=cab, roof=roof, hood=hood)
    return kw


TALL = lambda w0, w1, s0=.004, s1=.13, bars=7, spine=.0: ("tall", w0, w1, s0, s1, bars, spine)
MOUTH = lambda w, y0, y1, bars=5: ("mouth", w, y0, y1, bars)

# The van's sprite: the roof is 13 of the picture's 21 px wide to a side, its walls slope to 16 px, and a shoulder runs along
# the body outside them. Along the roof a broad ridge and two pairs of pressings, a raised field over the driver, and a dark
# pane in the sliding door.
VAN = dict(roof_even=True, roof_crown=.045, roof_exp=4.0, straight=(1.0, 1.0, 1.0), long_ribs=((0, 2.6, 36, 134, .007), (8.5, 1.9, 62, 130, .005), (17.0, 1.9, 62, 130, .005)),
           roof_panel=(22.5, 35, 55, .005), side_windows=((33.5, 52), (86, 108.5)))

CARS = {
    0: car("fifties", (38, 45, 14), (95, 116, 0), 23, 17, (19, 23), split_front=.010, split_rear=.013, fins=.10, rs_vee=.82, rs_end=113, quarter=False,
           rear_h=.955, rs_bulge=1.2, rear_round=.045, rear_flat=.05, roof_exp=2.5,
           grille=MOUTH(.105, .36, .47, 5), tail_size=1.1, tails=("fin", .009, .53, .90),
           # The sprite's tail: the cabin runs out to a point at the foot of two three-cornered panes, broad decks on
           # either side of it, and a lip turned up across the whole width ahead of the bumper.
           cone=(88, 1.0, 1.6), cone_rows=((76, 23), (86, 22.3), (95, 20), (101, 17), (107, 12.8), (112, 8.4), (116, 4.6), (119.5, 1.6)), dome=(76, 92), valley_r=.575, boot_h=.578, tail_h=.665, boot_crown=0, boot_arch=.45, tail_curve=.15, tail_in=.014),
    1: car("forties", (75, 81, 2), (110, 115.5, 6), 20.5, 19, (8, 18), split_front=.006, grille=("shell", .026, .046, .80, 5, .22), nose_rake=.50, nose_h=.70,
           hood_arch=.6, door_swing=65, rim="moon", skirt=True, look=dict(grille=.95)),
    2: car("fifties", (42, 49, 5), (91, 107, 0), 23, 18, (14, 20), grille=MOUTH(.10, .36, .46), hood_crown=.07, H=.29, fins=.07),
    5: car("fifties", (54.5, 61.5, 7), (95, 106, 4), 22.5, 18.5, (13, 21), grille=("shell", .030, .042, .74, 5, .20), H=.285),
    # The Bug is a beetle: one arch from the windscreen's head to the rear bumper, a domed roof, a round nose that falls
    # away between two separate wings. The sprite's roof is an oval; its glass band reaches out to column 22.
    8: car("bubble", (33.5, 42, 2), (84.5, 90, 5), 22.0, 18.5, (10, 17), H=.310, split_front=.006, fend_round=.060, valley_f=.40, valley_r=.58, grille=MOUTH(.070, .36, .44, 3), lamps=("round", .017, .40, .70),
           strips=((0, 8, 28.5, .006, .004),), valley_round=.9, nose_h=.40, cowl_h=.61, hood_arch=.80, hood_crown=.13, hood_exp=2.0, head_h=.95, roof_peak=.42, rear_h=.90, roof_crown=.10,
           roof_exp=3.0, tumble_exp=1.5, boot_h=.80, tail_h=.40, boot_arch=.55, boot_crown=.12, rs_bulge=.20, rear_round=.060, base_round=.075, roof_round=.034, rear_flat=.2,
           nose_d=.058, nose_exp=.80, fend_nose=.40, fend_tail=.36, straight=(.90, .80, .90), boot_w=15, boot_wt=11, rs_side=.5, quarter_min=.04, roof_fill=.030, ws_reach=3),
    10: car("forties", (26.5, 34, 10), (109.5, 115.5, 2), 25, 20, (14, 24), valley_f=.52, fend_f=.60, fend_nose=.50, nose_h=.60, grille=MOUTH(.09, .35, .50, 6),
            valley_r=.56, fend_r=.60, tail_curve=.12, tail_in=.012, boot_w=25, boot_wt=24, fend_tail=.46, tail_h=.48, quarter=False),
    12: car("forties", (40, 46, 5), (107.5, 112, -2), 23.5, 17, (12, 21), split_front=.008, split_rear=.006, rs_side=.45, nose_h=.66, grille=TALL(.041, .045, .004, .135, 9),
            fend_f=.60, valley_f=.47, fend_nose=.50, extras=("lightbar", "aerial"), quarter=False, panels=((7.0, 4.7, 15, 37, .019),), siren_pods=True, hood_nose=True, big_board=True, bumper=("car_chrome", .21, .040, .024), guards=0, kit=("hinges", "cap", "cowl", "board", "rib", "blocks")),
    13: car("sport", (36, 43.5, 2.5), (81, 87, 4), 22, 18, (14, 20), H=.285, grille=MOUTH(.085, .34, .46, 6), slots=((0, 8, 29.6, 32.4),),
            lamps=("round", .019, .54, .76), rim="wire", kit=("cap", "cowl", "pipes"), vents=((22, 30, 11),), glass_frame="car_chrome"),
    14: car("fifties", (34.5, 46, 8), (93, 100, 0), 23.5, 16.5, (16, 22), grille=MOUTH(.11, .36, .45, 4), bumper=("car_chrome", .23, .024, .014), fins=.06),
    16: car("bubble", (27, 32, 4), (95.5, 101, 0), 24.5, 19, (16, 24), split_front=.006, H=.345, rear_h=.93, grille=MOUTH(.06, .36, .42, 3),
            lamps=("round", .017, .45, .60), fend_round=.05),
    18: car("forties", (36, 43, 6), (105, 112, 9), 23, 20, (9, 19), quarter=False, rear_round=.030, grille=TALL(.022, .046, .0, .15, 7, .0055), nose_h=.69),
    19: car("sport", (34, 50, 15), (82, 92, 2), 21, 15.5, (15, 21), look=dict(cowl=.025), tail_h=.52, boot_h=.70, H=.262, grille=MOUTH(.08, .35, .46, 3),
            lamps=("oval", .018, .52, .68), mid_vents=(96, 118, 12), bumper=("car_chrome", .25, .020, .012), nose_d=.07),
    22: car("jeep", (42.5, 47.5, 0), (69.5, 72.5, 0), 22.5, 21, (15, 20), gun=True, canvas=2, tail_curve=.1, rear_h=.915, side_open=(49.6, 61.5), side_windows=((49.6, 61.5),), seat_rows=(59,),
            bed=(74, 86, 19), extras=("bed", "spare")),
    30: car("jeep", (42.5, 47.5, 0), (81.5, 84.5, 0), 22.5, 21, (15, 20), canvas=4, tail_curve=.1, side_open=(49.6, 61.5), side_windows=((49.6, 61.5), (65.5, 78.5)), seat_rows=(59,),
            extras=("spare",)),
    29: car("bubble", (17.5, 25, 3), (68, 74, 4), 20.5, 15.5, (12, 19), split_front=.007, quarter_min=.2, grille=MOUTH(.070, .36, .45, 4), bumper=("car_chrome", .26, .024, .014), wheel=.052,
            lamps=("round", .014, .46, .58)),
    31: car("forties", (61.5, 69, 8), (101, 108, 6), 17, 13, (9, 16), H=.285, fend_round=.040, nose_h=.645, grille=("shell", .028, .038, .74, 5, .20),
            rim="moon", skirt=True, louvres=(40, 60), strips=((0, 14, 58, .004, .004),), ws_reach=3),
    35: car("fifties", (49.5, 57.5, 4), (94, 105, 4), 22, 15.5, (16, 22), lamps=("square", .021, .47, .78), bumper=("car_chrome", .20, .040, .024), guards=0, kit=("cap", "cowl"), split_front=.012, split_rear=.012, H=.282, mouth_size=1.0, grille=("twin", .096, .30, .535, 7), nose_badge=.545,
            tail_h=.36, boot_arch=.6, tail_d=.06, tail_exp=.95, strips=((0, 6, 20, .010, .005),), gull=dict(x=.062, angle=60), fend_tail=.38, hood_crown=.08),
    36: car("bubble", (23, 33.5, 4), (80, 97, 0), 15, 12.2, (12, 15), canopy=True, spine=True, gull=dict(x=.022, angle=55, taper=True, whole=True), H=.265,
            cone=(72, 1.7, 1.6), boot_w=1.6, boot_wt=1.6, sill=.172, nose_h=.575, cowl_h=.655, belt_h=.625, belt_r=.62, boot_h=.625, tail_h=.45, boot_arch=.5,
            fend_nose=.49, fend_f=.585, fend_m=.585, fend_r=.585, fend_tail=.445, valley_f=.555, valley_c=.61, valley_r=.60, valley_round=.4, rs_bulge=.30,
            rows=(10, 7, 14, 12), step=.017, glass_lean=0, roof_crown=.14, roof_exp=3.0, tumble_exp=1.9, roof_wr=11.5, hood_crown=.075, win_r=.022, flank_flat=.70,
            grille=("shell", .026, .034, .74, 5, .20), wheel=.054, split_front=.0, rs_vee=False, lamps=("round", .012, .52, .62), nose_rake=.34, nose_cleft=.030, strips=((0, 10, 20, .004, .004),), ws_reach=3, head_bow=.6, ws_dome=True, true_cut=True, driver=(.039, .030, .91)),
    37: car("sport", (40, 61, 9), (92, 111, 0), 22.4, 17, (16, 22), rear_louvre=True, tail_h=.60, H=.255, lamps=("oval", .013, .47, .74), nostrils=(11, 16.5, 3, 13.5),
            boot_h=.67, bumper=("car_chrome", .25, .020, .012), grille=MOUTH(.100, .35, .44, 3)),
    # (the Bug's body on balloon tyres, which stand outside its wings: the picture's outline is the tyres', the body has
    # one of its own, read off the reddish sheet metal - a round nose, two swelling wings, a waist under the doors)
    38: car("bubble", (36.5, 42.5, 1), (88.5, 93, 5), 22.0, 18.0, (15, 19), look=dict(cowl=.010, nose=.045), H=.345, ws_band=(.04, .02), grille=MOUTH(.075, .40, .47, 3),
            body_rows=((0, 12), (2, 20), (5, 24), (9, 31), (13, 34), (36, 34), (43, 29), (68, 29), (74, 34), (99, 34), (105, 30), (109, 22), (114, 12)), tyre_x=38, bar_width=.64, wheel_rows=(23, 85.5), tail_curve=.45, tail_in=.016, tail_d=.030,
            strips=((0, 7, 30, .012, .008),), nose_in=.008, nose_d=.072, nose_exp=.98, valley_round=.9, fend_round=.050, wheel=.114, tyre=.085, arch=1.07, belt_h=.64, cowl_h=.665, nose_h=.465, boot_h=.80, sill=.30, fend_f=.71, fend_r=.735, fend_nose=.50,
            fend_m=.60, valley_f=.53, valley_r=.65, belt_r=.635, hood_arch=.82, hood_crown=.13, hood_exp=2.0, head_h=.95, roof_peak=.42, rear_h=.90, roof_crown=.10, roof_exp=3.0,
            tumble_exp=1.5, tail_h=.46, boot_arch=.55, boot_crown=.12, rs_bulge=.20, rear_round=.060, base_round=.075, roof_round=.034, rear_flat=.2, lamps=("round", .019, .455, .74),
            straight=(.93, .80, .90), boot_w=15, boot_wt=11, rs_side=.5, quarter_min=.04, roof_fill=.030, ws_reach=3),
    39: car("forties", (49.4, 54.5, 2), (90.5, 101.5, 3), 21, 18, (12, 20), H=.29, nose_h=.63, grille=("shell", .034, .050, .76, 7, .20), ws_reach=3),
    40: car("fifties", (36.5, 42, 3), (91, 97.6, 4), 21.7, 18, (13, 21), H=.285, grille=("shell", .026, .036, .74, 5, .20), split_front=.0),
    42: car("forties", (49.8, 57.7, 5), (107, 112, 5), 21.8, 16.5, (11, 20), grille=("shell", .034, .050, .78, 7, .20), strips=((0, 10, 46, .004, .003),), nose_h=.66, rim="moon", skirt=True),
    44: car("fifties", (47.5, 56, 7), (91.5, 98, 5), 22.5, 18, (12, 22), H=.28, grille=MOUTH(.05, .34, .47, 4), hood_crown=.075, valley_f=.50,
            fend_f=.60, fins=.08),
    45: car("sport", (36.7, 44, 8), (88, 93, 11), 21.7, 17, (13, 21), H=.275, tails=("twin", .009, .47, .74), grille=MOUTH(.07, .32, .42, 3),
            lamps=("twin", .012, .48, .72), glass_frame="car_chrome"),
    46: car("sport", (44, 56.5, 11), (83, 118, 0), 21, 15.5, (12, 21), split_rear=.050, rs_vee=True, rs_wrap=True, rs_end=97.5, cone=(82, 1.5, 1.6),
            cone_rows=((77, 21), (84, 20.2), (90, 19), (96, 17), (102, 14.2), (108, 10.4), (113, 6.4), (117, 2.6), (118.5, 1.6)),
            head_bow=.7, roof_wf=18, roof_from=62, roof_wr=14.8, side_windows=((60.5, 78), (84, 95.5)), grille=MOUTH(.085, .35, .44, 3), H=.265, lamps=("slim", .016, .47, .72),
            # (a boat tail: the roof runs on between the two panes and out to a point above the bumper)
            boot_h=.60, tail_h=.54, boot_crown=0, tail_curve=.5, rs_bulge=.90, rear_round=.030, dome=(79, 92)),
    47: car("sport", (29, 45, 22), (82, 89, -1), 22.5, 19.5, (16, 22), H=.250, nostrils=(9.5, 15, 4.5, 14), mid_louvre=(91, 101, 16), wing=(118, 126), bumper=("car_chrome", .25, .020, .012), grille=MOUTH(.110, .35, .44, 2),
            lamps=("oval", .014, .47, .76), tail_h=.64, cowl_h=.60, nose_curve=1.0, nose_d=.030),
    48: car("sport", (30, 45, 22), (82, 89, -1), 22.5, 19.5, (16, 22), H=.250, kit=("cap", "cowl", "pipes"), engine_front=(12, 30), look=dict(crown=0, swell=0), engine_rear=(92, 118), wing=(119, 126), bumper=("car_chrome", .25, .020, .012), grille=MOUTH(.110, .35, .44, 2),
            lamps=("oval", .014, .47, .76), tail_h=.60, cowl_h=.60, nose_curve=1.0, nose_d=.030),
    49: car("sport", (36.7, 57, 8), (94.5, 100, 5), 23.3, 18, (15, 22), H=.265, grille=MOUTH(.06, .32, .44, 4), hoodscoop=(.05, 8, 14), rim="spoke", kit=("cap", "cowl", "pipes")),
    50: car("forties", (41, 47.5, 7), (113, 117.5, 2), 22, 17.5, (11, 20), quarter=False, split_front=.006, grille=TALL(.050, .040, .0, .13, 5, .0060),
            strips=((0, 16, 40, .006, .004),), nose_h=.67),
    51: car("forties", (41.5, 47.5, 7), (113, 117.5, 2), 22, 17.5, (11, 20), quarter=False, split_front=.006, grille=TALL(.050, .040, .0, .13, 5, .0060),
            strips=((0, 14, 40, .0125, .0105),), nose_h=.67, taxi_sign=(.068, .034, .044), extras=("taxi",)),
    53: car("sport", (46.5, 60.5, 12), (98, 113.5, 0), 22.5, 16.5, (14, 22), H=.258, grille=MOUTH(.105, .30, .41, 2), vents=((32, 42, 15),), bumper_split=.050,
            lamps=("oval", .0165, .50, .72), tail_h=.50, boot_arch=.5),
    56: car("fifties", (29.5, 36, 8), (103, 108, 3), 25, 19, (15, 24), H=.325, grille=MOUTH(.10, .34, .47, 6), strips=((0, 10, 28, .005, .004),),
            kit=("hinges", "cap", "cowl"), extras=("taxi",), bumper=("car_bumper", .22, .032, .018), hood_crown=.08),
    57: car("sport", (45, 54, 4), (88.6, 93.5, 2), 24, 19, (15, 23), H=.268, nose_h=.54, grille=MOUTH(.09, .32, .43, 5), hoodscoop=(.045, 20, 27),
            lamps=("round", .015, .49, .78), tail_h=.62, boot_h=.65),
    62: car("sport", (45.8, 58.3, 10), (92, 107, 0), 20.8, 17, (14, 20), H=.272, nose_h=.55, split_rear=.005, rs_side=.40, kit=("cap", "cowl", "pipes"), engine_front=(8, 34), look=dict(crown=0, swell=0), grille=("twin", .07, .34, .47, 5),
            tail_h=.60, lamps=("round", .013, .50, .82)),
    70: car("forties", (50.2, 58.3, 10), (100.6, 106.5, 5), 20.4, 16.5, (7, 19), H=.292, nose_h=.70, grille=("shell", .058, .073, .79, 10), mascot_z=True, rim="moon",
            strips=((0, 6, 48, .009, .004),), boot_h=.66, rear_h=.92, tail_h=.34, lamps=("stand", .024, 14, 18), ws_reach=3),
    71: car("forties", (58.3, 70.8, 11), (109.5, 115.5, 7), 21.5, 15.5, (15, 19), look=dict(cowl=.020), H=.285, nose_h=.60, valley_f=.44, grille=MOUTH(.07, .30, .50, 7),
            stripe=True, ws_reach=3, rim="moon", skirt=True, driver=(.048, .048, 1.0)),
    82: car("forties", (54.7, 60, 6), (92, 98.5, 4), 20.7, 16.5, (8, 20), split_front=.006, H=.282, nose_h=.60, grille=("shell", .032, .046, .76, 7, .20), valley_f=.50,
            fend_f=.60, fend_nose=.48, boot_h=.64, fend_r=.58, rim="wire", valley_r=.54, ws_reach=3),
    83: car("sport", (42.2, 56.5, 13), (93, 106.5, 0), 19.6, 14, (14, 19), H=.262, grille=MOUTH(.07, .32, .43, 3), lamps=("oval", .019, .53, .62),
            tail_h=.54, door_swing=60, driver=(.078, .078, 1.0)),
    # saloons stretched
    28: car("forties", (21, 28.5, 1.5), (135, 139.5, 2), 21.5, 16.5, (17, 20), look=dict(cowl=.015, nose=.045), split_front=.007, valley_f=.52, fend_f=.58, fend_nose=.47, nose_h=.58,
            long_ribs=((0, 2.3, 34, 127, .0105),), roof_even=True, roof_peak=.5, head_h=.985, rear_h=.985, roof_crown=.045, roof_exp=4.5, rear_flat=0, rear_round=.014, 
            quarter_min=.2, grille=("shell", .040, .047, .66, 7, .22), nose_rake=.10, strips=((0, 14, 20.5, .010, .016),), valley_r=.52, step=.028),
    32: car("fifties", (65.5, 72, 8), (187, 193, 5), 22, 18.5, (12.5, 19.5), hood_rows=((32, 13.5), (52, 15.5)), H=.335, nose_rake=.48, grille=("shell", .070, .084, .715, 7, .20), strips=((0, 13, 61, .012, .007),), step=.028,
            roof_fields=((8.5, 94, 110.5, .0115), (8.5, 128, 146, .0115), (8.5, 160, 178, .0115)), roof_even=True, roof_peak=.5, head_h=.985, rear_h=.985, roof_crown=.045, roof_exp=4.5, rear_flat=0, rear_round=.014, 
            hood_crown=.075, nose_h=.62),
    33: car("forties", (57, 62.5, 3), (179, 184.5, 3), 21.5, 18, (5.5, 19), hood_rows=((13, 5.5), (18, 9), (24, 13), (34, 17.5)), H=.335, nose_rake=.30, lamps=("round", .021, .42, .72), lamp_row=9, grille=("shell", .034, .048, .72, 5, .19), strips=((0, 13.5, 52, .012, .009),), step=.028,
            roof_fields=((8.0, 67, 102.5, .0110), (12.3, 105.5, 165, .0105)), long_ribs=((11.0, 1.2, 66, 103, .0085),), roof_even=True, roof_peak=.5, head_h=.985, rear_h=.985, roof_crown=.045, roof_exp=4.5, rear_flat=0, rear_round=.014,
            boot_h=.64, tail_h=.560, boot_arch=.28, fend_r=.590, fend_tail=.525, valley_r=.565, tail_d=.036, tail_exp=.62),
    34: car("fifties", (56, 64.5, 7), (178, 186, 0), 22.5, 20, (12, 21), H=.355, grille=("shell", .062, .070, .66, 8, .20), nose_rake=.10, valley_f=.50, hood_crown=.09, nose_h=.60,
            step=.028, plain_hood=True, extras=("medic", "rear_doors"), kit=("hinges", "cap", "cowl"), back=(.135, .110, .215), boot_h=.66, tail_h=.62, rs_foot=.24),
    # wrecks of passenger cars
    74: car("fifties", (42, 50, 3), (90, 98, 2), 24, 19, (16, 22), wreck=True, wheel_rows=(25, 97)),
    75: car("fifties", (40, 49, 3), (98, 104, 2), 24, 20, (15, 22), nose_rake=0, nose_cleft=0, wreck=True, wheel_rows=(25, 100)),
    77: car("sport", (62, 70, 2), (104, 110, 3), 17, 13, (12, 16), wreck=True, H=.27, wheel_rows=(26, 98)),
    78: car("bubble", (26, 34, 1), (62, 70, 2), 20, 14, (14, 19), wreck=True, wheel=.052, wheel_rows=(17, 69), lamps=("round", .015, .42, .70)),
    # vans and buses: `rs` only says where the roof ends
    67: car("van", (25, 30.5, 2), None, 33, 26.5, (22, 30), **VAN, split_front=.006, grille=MOUTH(.115, .22, .44, 6), valley_f=.45, fend_nose=.42, fend_f=.50, fend_round=.030, bumper=("car_chrome", .14, .048, .024), bumper_gap=.010, tail_glass=(.17, .60, .84, .010), win_doors=1, quarter=False, rail_line=.60, extras=("dish",)),
    68: car("van", (25, 30.5, 2), None, 33, 26.5, (22, 30), **VAN, split_front=.006, grille=MOUTH(.115, .22, .44, 6), valley_f=.45, fend_nose=.42, fend_f=.50, fend_round=.030, bumper=("car_chrome", .14, .048, .024), bumper_gap=.010, tail_glass=(.17, .60, .84, .010), win_doors=1, quarter=False, rail_line=.60),
    80: car("van", (24, 32, 6), None, 38, 35, (22, 32), H=.42, wreck=True, wheel_rows=(26, 110), tail_glass=(.17, .60, .84, .010)),
    3: car("van", (36.7, 41, 0), None, 41, 33, (32, 42), H=.56, nose_h=.44, cowl_h=.56, hood_arch=.45, hood_crown=.02, roof_crown=.02, belt_h=.62, belt_r=.62, split_front=.030,
           win_doors=1, quarter=False, wheel=.098, tyre=.060, rim="truck", grille=MOUTH(.12, .20, .34, 6), lamps=("round", .018, .30, .80), bumper=("car_bumper", .13, .040, .020),
           nose_d=.042, nose_exp=.75, nose_rake=.14, nose_cleft=.020, ws_margin=(.030, .020, .030), side_sill=.046, rail=.062, extras=("apc", "rear_doors"), back=(.55, .115, .47), mirrors=False, fend_f=.52, fend_m=.55, plate=False),
    11: car("van", (13.5, 20, 7), None, 38, 34.5, (33, 37), H=.63, nose_h=.50, cowl_h=.52, belt_h=.465, belt_r=.465, valley_r=.465, valley_c=.49, fend_f=.46, fend_m=.455, fend_r=.455, fend_tail=.455, split_front=.006, pillar=.020, panes=.31, rows=(9, 2, 10, 9), head_h=.985, rear_h=.985, wheel=.095, tyre=.055, rim="truck",
            grille=MOUTH(.09, .20, .34, 5), lamps=("round", .021, .27, .60), tail_glass=(.20, .56, .86, -1), hatches=((105, 9.5), (147, 9.5), (195, 9.5)), rail=.036,
            nose_d=.045, tail_d=.045, roof_crown=.10, roof_exp=3.6, extras=("hatches",), step=.024, emblem=(116, 136, 24)),
    86: car("van", (34, 41, 3), None, 35, 31.5, (21, 31), H=.61, fold=True, nose_h=.50, cowl_h=.55, belt_h=.485, belt_r=.485, valley_r=.485, valley_c=.50, fend_f=.48, fend_m=.475, fend_r=.475, fend_tail=.475, split_front=.010, pillar=.020, panes=.23, rows=(9, 2, 10, 9), head_h=.985, rear_h=.985, wheel=.090, tyre=.054, rim="truck",
            grille=MOUTH(.08, .20, .42, 7), lamps=("round", .020, .34, .84), tail_glass=(.16, .56, .84, .010), hatches=((84, 9), (146, 9)), rail=.034,
            hood_crown=.08, roof_crown=.10, roof_exp=3.6, extras=("hatches",), bumper=("car_bumper", .13, .030, .016), step=.024, emblem=(95, 135, 22), slots=((0, 14, 46, 49.5),)),
    41: car("fifties", (30, 36, 6), (60.5, 63.5, 0), 26, 20, (17, 24), H=.37, boot_h=.61, tail_h=.61, boot_crown=0, valley_r=.61, fend_r=.60, fend_m=.60, fend_tail=.60, boot_w=26, boot_wt=26,
            # (a work truck: a flat roof, a side that runs straight, a tailgate level with the walls of the bed)
            even=33, head_h=.990, rear_h=.990, roof_peak=.5, roof_crown=.025, roof_exp=4.5, roof_round=.007, rear_round=.012, rear_flat=0, straight=(.98, .98, 1.0),
            split_front=.006, grille=MOUTH(.09, .34, .50, 5), bed=(70, 118.5, 26), hood_crown=.08, rim="steel", tails=("bar", .010, .45, .88, .020), quarter=False,
            glass_frame="car_trim", tail_exp=.42, tail_d=.018, tail_curve=.3, tail_c=.22, bumper=("car_chrome", .21, .026, .013), extras=("bed",)),
    69: car("bubble", (12.5, 17.5, 3), (49, 52, 0), 25.5, 21, (14, 24), H=.36, boot_h=.575, tail_h=.575, boot_crown=0, valley_r=.575, fend_f=.555, fend_m=.565, fend_r=.565, fend_tail=.565, boot_w=25, boot_wt=25, split_front=.006,
            even=31.5, head_h=.990, rear_h=.990, roof_peak=.5, roof_crown=.025, roof_exp=4.5, roof_round=.007, rear_round=.012, rear_flat=0, straight=(.98, .98, 1.0), belt_r=.58, valley_c=.555, fend_round=.030,
            grille=MOUTH(.095, .33, .44, 4), bed=(57, 99, 24), rim="steel", quarter=False, belt_h=.58, tails=("bar", .009, .42, .88, .018), glass_frame="car_trim", tail_exp=.42, tail_d=.018, tail_curve=.3,
            tail_c=.22, lamps=("round", .016, .47, .84), lamp_x=21.5, lamps_in=(10.5, .0115, .43), roof_panel=(17, 20, 47.5, .009), roof_lamps=(13, 23.5), emblem=(27, 46, 14), extras=("bed",), ws_band=(.10, .06), side_sill=.030, rail=.020, nose_in=.036, nose_curve=.32, nose_rake=0, nose_cleft=0, gutter=False, kit=("hinges", "cap", "cowl", "board"), nose_h=.50, cowl_h=.58, wheel=.062, base_round=0),
    76: car("fifties", (53, 61, 6), (176, 183, 2), 23, 18, (13, 22), H=.335, wreck=True, wheel_rows=(28, 186), step=.028, hood_crown=.07),
    72: car("van", (13.5, 20, 7), None, 35, 31, (31, 35), H=.50, wreck=True, wheel_rows=(36, 214), panes=.17, wheel=.092, tyre=.055, step=.034, rail=.04, tail_glass=(.20, .60, .86, -1)),
    34.5: None,
}
del CARS[34.5]

FAMILIES["jeep"] = dict(FAMILIES["fifties"], H=.36, nose_h=.60, cowl_h=.64, hood_crown=.02, belt_h=.60, belt_r=.60, boot_h=.56, tail_h=.56, valley_f=.44,
                        valley_c=.58, valley_r=.56, fend_nose=.46, fend_f=.50, fend_m=.58, fend_r=.58, fend_tail=.56, fend_round=.016, nose_exp=.4, nose_d=.02,
                        tail_exp=.4, tail_d=.02, wheel=.072, tyre=.044, rim="steel", roof_crown=.055, roof_exp=3, hood_exp=3, glass_frame="car_paint", tail_lean=0,
                        nose_lean=0, grille=("tall", .06, .06, .012, .075, 7, 0), bumper=("car_bumper", .22, .030, .016), sill=.20, exhaust=1, flank_flat=.6,
                        lamps=("round", .015, .47, .55), tails=("bar", .008, .48, .84, .010), guards=0, roof_wf=None,
                        door_top=False, rail=.026, side_sill=.018, win_r=.007, win_ease=.030, split_front=.012, head_h=.965, rear_h=.955, rear_round=.016, roof_round=.010,
                        rear_flat=0, step=.012, rows=(9, 5, 7, 10), rear_split=.095, tail_in=.034, rs_margin=(.034, .030, .040), rs_foot=.06, rs_corner=.009, plate=False, spear=None, kit=("hinges", "cap", "cowl", "bonnet_louvres", "hooks"))


# Turn 1153: the proportions of the official renders (Cop Car, Wellard, Z-Type, Benson, GT-A1). There the bonnet is a high,
# full swell between fat wings, the glass a slot over it, and the lamps and the grille grow with the nose. Added to what the
# drawing board above says, in shares of H; `swell` = how much sooner the bonnet reaches its height, `crown` = rounder across.
# A row may give its own `look=dict(...)`, laid over its family's; wrecks and rail stock stay as they are.
LOOK = {
    "forties": dict(nose=.055, cowl=.055, wing=.040, wing_nose=.030, valley=.025, belt=.020, swell=.12, crown=.025, lamp=1.12, grille=1.16),
    "fifties": dict(nose=.085, cowl=.060, wing=.050, wing_nose=.060, valley=.030, belt=.020, swell=.12, crown=.035, lamp=1.12, grille=1.10),
    "sport": dict(nose=.080, cowl=.055, wing=.020, wing_nose=.055, valley=.025, belt=.015, swell=.12, crown=.035, lamp=1.15, grille=1.10),
    "bubble": dict(nose=.065, cowl=.050, wing=.035, wing_nose=.045, valley=.025, belt=.010, swell=.05, crown=.020, lamp=1.10, grille=1.0),
    "jeep": dict(nose=.030, cowl=.030, wing=.020, wing_nose=.020, valley=.015, belt=.0, swell=.05, crown=.010, lamp=1.10, grille=1.0),
    "van": dict(nose=.035, cowl=.020, wing=.010, wing_nose=.020, valley=.010, belt=.0, swell=.05, crown=.010, lamp=1.08, grille=1.0),
}


def raise_bonnet(st):
    look = dict(LOOK[st["family"]], **(st.get("look") or {}))
    if st.get("wreck"):
        return
    up = look["nose"]
    st["nose_h"] += up
    st["cowl_h"] += look["cowl"]
    st["hood_arch"] = min(st["hood_arch"] + look["swell"], .90)
    st["hood_crown"] += look["crown"]
    for key, by in (("fend_f", "wing"), ("fend_nose", "wing_nose"), ("valley_f", "valley"), ("valley_c", "valley"), ("belt_h", "belt"), ("belt_r", "belt")):
        st[key] += look[by]
    st["fend_m"] += .5 * look["wing"]
    g = st["grille"]
    if g and g[0] not in ("tall", "shell"):            # (a tall one is measured along the nose and climbs with it)
        st["grille"] = (g[0], g[1], g[2] + .25 * up, g[3] + .85 * up) + tuple(g[4:])
    if st["lamps"][0] not in ("stand", "up"):
        st["lamps"] = st["lamps"][:2] + (st["lamps"][2] + .8 * look["wing_nose"],) + tuple(st["lamps"][3:])
    if st["lamps_in"]:
        c, r, y = st["lamps_in"]
        st["lamps_in"] = (c, r, y + .8 * look["wing_nose"])
    if st.get("nose_badge"):
        st["nose_badge"] += .85 * up
    st["lamp_size"] *= look["lamp"]
    st["grille_size"] *= look["grille"]
    if st["family"] in ("van", "jeep"):
        return
    # What the renders press into a bonnet and bolt under a door, for the cars whose picture shows nothing of its own there.
    ws, hood = st["ws"][0] - st.get("ws_reach", 0), st["hood"][1]
    own = any(st.get(k) for k in ("domes", "hoodscoop", "engine_front", "nostrils", "vents", "louvres", "stripe", "canopy", "panels", "slots", "plain_hood"))
    own = own or any(not q[0] and q[2] > ws * .5 for q in st["strips"])        # (a bright strip down the middle)
    if not own and ws > 24:
        if st["family"] == "fifties":           # the Benson's one broad intake
            st["hoodscoop"] = (.030, ws * .50, ws * .74)
        elif st["family"] == "sport":           # the GT-A1's and the Michelli's pair of slots
            st["vents"] = ((ws * .56, ws * .76, hood * .66),)
        elif st["family"] == "forties" and st["grille"] and st["grille"][0] == "mouth":     # the Cop Car's twin bulges
            st["domes"] = ((hood * .42, hood * .24, ws * .40, ws * .86, .011),)
    kit = tuple(st["kit"])
    if "board" not in kit:
        kit += ("rocker",)
    if st["ram"] == "post" and st["bumper"] and st["guards"]:
        kit += ("fogs",)
    st["kit"] = kit
    if st["family"] == "sport" and "rim" not in st["_own"]:
        st["rim"] = "turbine"


def level_bonnet(st):
    """A bonnet falls towards the nose, or runs level at most (turn 1222): with the noses raised for the renders' sake it
    climbed on many a car, and a radiator's shell stood over it."""
    if st.get("wreck"):
        return
    was = st["nose_h"]
    st["nose_h"] = min(was, st["cowl_h"] - BONNET_FALL)
    st["hood_arch"] = min(st["hood_arch"], .72)
    down, g = was - st["nose_h"], st["grille"]
    if g and g[0] == "shell" and st["family"] != "van":
        st["grille"] = g[:3] + (min(g[3], st["nose_h"] + SHELL_OVER),) + tuple(g[4:])
    elif g and g[0] in ("mouth", "twin"):
        st["grille"] = g[:3] + (g[3] - .5 * down,) + tuple(g[4:])
    if st.get("panels"):
        st["panels"] = tuple(p[:4] + (min(p[4], .010),) for p in st["panels"])


def trucks_rows():
    from trucks import ROWS
    return ROWS


def resolve(spec):
    """The finished style of a car: families merged and the art's rows and columns turned into cells."""
    row = CARS.get({84: 14}.get(spec["car"], spec["car"])) or trucks_rows().get(spec["car"])
    if row is None:
        return None
    st = dict(BASE)
    st.update(FAMILIES[row["family"]])
    st.update(row)
    st["_own"] = row
    raise_bonnet(st)
    level_bonnet(st)
    if st["family"] != "van":     # (the boxes grow in vehicles.taller: their loads are drawn in cells)
        if spec["car"] not in BEETLES:
            st["roof_crown"] *= ROOF_ARCH
            st["head_h"], st["rear_h"] = (1 - (1 - st[k]) * ROOF_ARCH for k in ("head_h", "rear_h"))
        st["H"], st["wheel"], st["tyre"] = st["H"] * GROW, st["wheel"] * GROW_WHEEL, st["tyre"] * GROW_WHEEL
    L, W = spec["size_px"][1] / 64.0, spec["size_px"][0] / 64.0
    aw, ah = spec["art_px"]
    cx, cz = W / aw, L / ah
    z = lambda r: -L / 2 + r * cz
    st["z"], st["cx"], st["cz"] = z, cx, cz
    if st.get("ws_reach"):        # the windscreen's foot stands this many art rows ahead of where the sprite draws it
        st["ws"] = (st["ws"][0] - st["ws_reach"], st["ws"][1], st["ws"][2])
    st["zc"], st["zh"], st["bow"] = z(st["ws"][0]), z(st["ws"][1]), st["ws"][2] * cz
    if st["rs"] is None:
        end = z(st["cab_end"]) if st.get("cab_end") else L / 2
        st["zr"], st["zt"], st["rbow"], st["box"] = end + .02, end + .05, 0.0, True
    else:
        st["zr"], st["zt"], st["rbow"], st["box"] = z(st["rs"][0]), z(st["rs"][1]), st["rs"][2] * cz, False
    # The glass house as the sprite draws it, row by row (trace.py -> roof.json); `cab` and `roof` then only say where to look.
    import trace
    t = trace.traced({84: 14}.get(spec["car"], spec["car"]))
    st["plan"] = None
    if t and not st.get("wreck"):
        rows = np.arange(t["rows"][0], t["rows"][1] + 1) + .5
        st["plan"] = (np.array([z(r) for r in rows]), np.array(t["roof"]) * cx, np.array(t["cab"]) * cx)
        st["cab"], st["roof"] = float(np.median(t["cab"])), float(np.max(t["roof"]))
    st["cab_w"], st["roof_w"] = st["cab"] * cx, st["roof"] * cx
    st["hood_wn"], st["hood_wc"] = st["hood"][0] * cx, st["hood"][1] * cx
    st["hood_rows"] = [(z(r), v * cx) for r, v in st["hood_rows"] or ()]
    st["cab_wr"] = st["cab_w"] * st["straight"][2] if st["cab_wr"] is None else st["cab_wr"] * cx
    st["roof_wf"] = st["roof_w"] * st["straight"][0] if st["roof_wf"] is None else st["roof_wf"] * cx
    st["roof_wr"] = st["roof_w"] * st["straight"][1] if st["roof_wr"] is None else st["roof_wr"] * cx
    if st["cone"]:
        st["cone"] = z(st["cone"][0]), st["cone"][1], st["cone"][2] * cx
        st["cone_rows"] = [(z(r), v * cx) for r, v in st["cone_rows"] or ()]
    if st["dome"]:
        st["dome"] = z(st["dome"][0]), z(st["dome"][1])
    st["boot_w"] = st["cab_w"] * .92 if st["boot_w"] is None else st["boot_w"] * cx
    st["boot_wt"] = st["cab_w"] * .72 if st["boot_wt"] is None else st["boot_wt"] * cx
    t = spec["table"]
    st["zwf"], st["zwr"] = -t["front_wheel"] / 64.0, -t["rear_wheel"] / 64.0
    if st.get("wheel_rows"):      # a wreck's table says nothing about its axles
        st["zwf"], st["zwr"] = z(st["wheel_rows"][0]), z(st["wheel_rows"][1])
    if not st.get("axles"):       # an axle painted right at the end still needs a wing in front of it
        # (the axles are the game's own: first the nose gets shorter, then the wheel smaller, and only then they move)
        least = st["wheel"] * .86
        for end, d, room in (("nose", st["bumper"], st["zwf"] + L / 2), ("tail", st["bumper"], L / 2 - st["zwr"])):
            if not d:
                st[end + "_in"] = .004
            short = st[end + "_in"] + st[end + "_d"] + st["wheel"] * st["arch"] + .024 - room
            if short > 0:
                st[end + "_d"] = max(st[end + "_d"] - short, .016)
                short = st[end + "_in"] + st[end + "_d"] + st["wheel"] * st["arch"] + .012 - room
                if short > 0:
                    st["wheel"] = max(st["wheel"] - short, least)      # (once: both ends short must not shrink it twice)
        ra = st["wheel"] * st["arch"] + .010
        st["zwf"] = max(st["zwf"], -L / 2 + st["nose_in"] + st["nose_d"] + ra)
        st["zwr"] = min(st["zwr"], L / 2 - st["tail_in"] - st["tail_d"] - ra)
    import sprite
    read = sprite.read({84: 14}.get(spec["car"], spec["car"])) or {}
    if read.get("ok") and (read.get("split") or {}).get("rise", 0) >= .75 and "split_front" not in row:
        st["split_front"] = .009      # the sprite draws a post down the middle of the windscreen
    if (spec.get("glass") or {}).get("windscreen_split") and not st.get("wreck"):
        st["split_front"] = st["split_front"] or .009
    if st["split_front"]:         # a post thinner than this vanishes at the game's distance
        st["split_front"] = max(st["split_front"], .0105)
    if not st["bumper"]:          # nothing hides the foot of the tail: it runs down to the sill
        st["tail_c"] = min(st["tail_c"], st["sill"] + .02)
    st.setdefault("H_all", st["H"])
    # Where the game lights the car (lamps.py -> lamps.json): its own patches over the sprite, so the lamps stand there.
    import lamps
    lit = lamps.read(spec["car"]) or {}
    for key, name in (("lamp_x", "head"), ("tail_x", "brake")):
        col = row[key] if key in row else (lit.get(name) or {}).get("x")
        st[key] = col * cx if col else None
    head = row.get("lamp_row", (lit.get("head") or {}).get("row"))
    st["lamp_z"] = z(head) if head is not None else None
    roof = lit.get("roof")
    st["roof_light"] = (z((roof["row0"] + roof["row1"]) / 2), max(abs(roof["x0"]), abs(roof["x1"])) * cx) if roof else None
    return st
