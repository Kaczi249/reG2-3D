#!/usr/bin/env python3
"""The pedestrians' action clips, solved from the game's own sprite frames.

The original draws every action of a body as top-down frames (offsets 0..157 of a ped block, Char::UpdateAnimState).
Each key below is one of those frames: where the head, the hands, the feet and the hips are in the picture, in sprite
pixels from the sprite's centre (x to the picture's right, which is the body's left; y down, which is the way the body
faces), and how high they are over the road, which the picture does not show and is written here. `solve` turns a key
into joint angles of the ped rig, and `--write` stores the lot as port/3D/ped_clips.hpp, which the renderer plays by
the game's own frame counter.

    python3 tools/models/pedclips.py --write            solve and write the header
    python3 tools/models/pedclips.py --sheet out.png    every key from above and from the side
    python3 tools/models/pedclips.py --check            the distance of every solved point from the sprite's, in pixels

Docs: docs-3d/models-kb/06-peds.md.
"""
import argparse
import math
import os

import numpy as np

import pedpose as pp

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
MODEL = os.path.join(ROOT, "assets", "models", "peds", "ped_158.glb")
HEADER = os.path.join(ROOT, "port", "3D", "ped_clips.hpp")
PX = 1.0 / 64.0  # a sprite pixel in cells; the ped model is authored in cells

# The pose vector: models3d_draw.cpp ClipPose reads the same order.
FIELDS = ["tx", "ty", "tz", "yaw", "roll", "lean",             # the pelvis
          "syaw", "sroll", "slean", "nyaw", "nroll", "nlean",  # the back and the neck, shared out over their joints
          "aLtwist", "aLroll", "aLlean", "aLfold", "aRtwist", "aRroll", "aRlean", "aRfold",
          "lLtwist", "lLroll", "lLlean", "lLknee", "lLfoot", "lRtwist", "lRroll", "lRlean", "lRknee", "lRfoot"]
F = {n: i for i, n in enumerate(FIELDS)}
SPINE_SHARE = {"Spine": 0.20, "Spine2": 0.20, "Spine3": 0.25, "Chest": 0.35}
NECK_SHARE = {"Neck": 0.30, "Neck2": 0.20, "Head": 0.50}


def K(head, pelvis, hr, hl, fr, fl, ground=0, firm=0, eR=None, eL=None, **prior):
    """One key: (x, y, height) of the head's centre, the hips, the hands and the ankles, right then left. `firm`: the trunk
    keeps to its priors (0 where none is given) before it keeps to the points. `eR`, `eL`: where the elbows are."""
    return {"head": head, "pelvis": pelvis, "hr": hr, "hl": hl, "fr": fr, "fl": fl, "ground": ground, "prior": prior, "firm": firm,
            "elbowR": eR, "elbowL": eL}


TRUNK = ("yaw", "roll", "lean", "syaw", "sroll", "slean", "nyaw", "nroll", "nlean")


def P(low=None, **pose):
    """One key written as the pose itself (the FIELDS it names, the rest 0) where the sprite's frame is no guide; `low`
    stands the lower foot that high over the road by moving the pelvis."""
    return {"pose": pose, "low": low}


SEAT = 0.14   # how high the cushion of the seated clips is over the body's own zero (frame3d.cpp kSeatHeight)
RIDER = 0.95  # the scale a body is drawn at in a car (frame3d.cpp kRiderScale)


def seated(wheel=None):
    """A body in a car, from the middle of its cushion's upper side: the driver with his hands on a wheel `wheel` = (up,
    ahead) cells from there (radius .044, tilted as carsmith's), a passenger with his hands on his thighs."""
    at = lambda x, y, z: (x / RIDER / PX, y / RIDER / PX, SEAT + z / RIDER)
    if wheel:
        up, ahead = wheel
        hands = [at(s * .043, ahead + .002, up + .008) for s in (-1, 1)]
    else:
        hands = [at(s * .026, .040, .042) for s in (-1, 1)]
    # His back lies on the seat's, which leans back by some .3 (measured on the cars' own seats); to a wheel far ahead he
    # comes forward a little, no more than the arms want. Nothing is wrung: `firm` holds the body straight.
    far = wheel is not None and wheel[1] > .09
    body = dict(lean=.20, slean=-.16, nlean=-.05) if far else dict(lean=.36, slean=-.16, nlean=-.22)
    head = at(0, -.014, .162) if far else at(0, -.034, .160)
    return K(head, at(0, -.012, .010), *hands, at(-.018, .125, -.012), at(.018, .125, -.012), firm=1, **body)


def turned(key):
    """The same key for a body that faces up the picture (the frames of a body hit from behind)."""
    out = dict(key)
    for n in ("head", "pelvis", "hr", "hl", "fr", "fl"):
        x, y, z = key[n]
        out[n] = (-x, -y, z)
    return out


H = math.pi / 2.0
CLIPS = {
    # Jumping_5, frames 16..23, as the hero's sprites have it: off the right foot, the left leg swung ahead, both legs ahead at
    # the top, then the long stride, right leg ahead and left behind, and down on the right. Places are from the hips, not from
    # the picture's middle, and divided by how much larger the frames draw the body as it nears the camera (1.05 to 1.3).
    "Jump": [
        K((-1, 5, .372), (0, 0, .200), (-6, 5.5, .25), (7.5, .5, .25), (-2, -6, .050), (2, 3, .105), slean=-.25),
        K((0, 4, .376), (0, 0, .203), (-5, 4.5, .24), (8.5, -3, .26), (-2, -5, .100), (2, 6, .105), slean=-.2),
        K((.5, 3, .380), (0, 0, .205), (-3.5, 4.5, .25), (8, -4.5, .29), (-2, -1, .100), (1.5, 8, .095), slean=-.15),
        K((1, 1.6, .382), (0, 0, .205), (-5, 4, .25), (7, 0, .28), (-3, 7, .105), (1.5, 6.5, .080), slean=-.1),
        K((1, .8, .382), (0, 0, .205), (-5, 2, .24), (6.5, 2.3, .26), (-3, 8.5, .095), (2, 0, .055), slean=-.05),
        K((1, .6, .382), (0, 0, .205), (-5, 1, .23), (6, 3.5, .25), (-3, 9, .090), (2.5, -5.5, .075), slean=-.05),
        K((1, 1.4, .378), (0, 0, .200), (-5, 1, .22), (5.5, 6, .25), (-3, 8.5, .070), (2.5, -9, .100), slean=-.1),
        K((.5, 3, .350), (0, 0, .175), (-5, -.5, .21), (6, 4, .22), (-2.5, 6, .036), (2.5, -8.5, .075), slean=-.2),
    ],
    # Entering_Car_6, 24..27: turned to the car (yaw H: to the body's right), the left hand opens the door. 32..35: into the seat, legs forward.
    "EnterDoor": [
        K((3, 2, .375), (5, 0, .200), (1, -3, .20), (-4, 6, .22), (0, -3, .035), (2, 3, .035), yaw=H),
        K((4, -2, .375), (5, -2, .200), (0, -5, .20), (-1, 8, .22), (0, -5, .035), (2, 1, .035), yaw=H),
        K((3, -4, .375), (4, -4, .200), (-1, -7, .20), (6, 7, .22), (-1, -6, .035), (2, 0, .035), yaw=H),
        K((2, 0, .375), (4, -2, .200), (0, -4, .20), (4, 8, .22), (-1, -5, .035), (2, 1, .035), yaw=H),
    ],
    "EnterSeat": [
        K((0, -4, .345), (0, -3, .165), (-4, 2, .22), (3, 4, .20), (-3, 6, .05), (1, 6, .05)),
        K((0, -4, .325), (0, -3, .145), (-4, 3, .22), (8, 1, .22), (-3, 7, .05), (5, 6, .05)),
        K((0, -4, .310), (0, -4, .130), (-4, 3, .22), (11, -2, .22), (-3, 6, .05), (6, 5, .05)),
        K((0, -4, .300), (0, -4, .120), (-4, 3, .22), (10, -5, .22), (-3, 6, .05), (8, 3, .06)),
    ],
    # Carjacking_9, 28..31: the left hand goes in for the driver and swings him out behind.
    "Carjack": [
        K((0, 2, .365), (3, -1, .200), (-2, -4, .20), (-4, 8, .24), (-1, -5, .035), (2, 2, .035), yaw=H, slean=-.2),
        K((-1, 2, .360), (3, -1, .200), (-2, -4, .20), (-7, 8, .24), (-1, -5, .035), (2, 2, .035), yaw=H, slean=-.3),
        K((0, 0, .370), (2, -1, .200), (-2, -4, .20), (0, 7, .24), (-1, -5, .035), (3, 2, .035), yaw=H),
        K((0, -2, .375), (2, -2, .200), (-3, -5, .20), (9, 3, .24), (-1, -5, .035), (4, 2, .035), yaw=H),
    ],
    # Exiting_Car_7: 36, 35, 34, 33 out of the seat, left leg first, then 28..31 as the hand swings the door shut.
    "Exit": [
        K((1, -4, .300), (0, -4, .120), (-4, -1, .20), (11, -8, .24), (-2, 6, .05), (8, -1, .09)),
        K((0, -4, .305), (0, -4, .125), (-4, 1, .20), (10, -5, .22), (-3, 6, .05), (8, 3, .05)),
        K((0, -4, .325), (0, -3, .145), (-4, 1, .20), (10, -2, .20), (-3, 6, .04), (6, 5, .035)),
        K((0, -4, .350), (0, -3, .175), (-4, 1, .20), (8, 1, .20), (-3, 5, .035), (5, 4, .035)),
        K((0, 2, .372), (3, -1, .203), (-2, -4, .20), (-4, 8, .22), (-1, -5, .035), (2, 2, .035), yaw=H, slean=-.2),
        K((-1, 2, .370), (3, -1, .203), (-2, -4, .20), (-7, 8, .22), (-1, -5, .035), (2, 2, .035), yaw=H, slean=-.3),
        K((0, 0, .375), (2, -1, .205), (-2, -4, .20), (0, 7, .22), (-1, -5, .035), (3, 2, .035), yaw=H),
        K((0, -2, .380), (2, -2, .205), (-3, -5, .20), (8, 3, .22), (-1, -5, .035), (4, 2, .035), yaw=H),
    ],
    # Getting_pulled_out_of_car_8: the one frame 36, held for nine ticks while the game moves the body off the seat and away
    # from the car. Its first key is that frame, off the seat by the left arm; the next ones follow the way the game moves it,
    # up over the sill and over backwards onto the back it lies on next (72).
    "Pulled": [
        K((1, -4, .310), (0, -4, .130), (-4, -1, .22), (11, -8, .28), (-2, 6, .05), (8, -1, .09)),
        K((3, -6, .325), (1, -4, .160), (-6, 0, .25), (11, -9, .30), (-3, 6, .06), (6, 3, .05), slean=.2),
        K((3, -9, .290), (1, -4, .155), (-8, -3, .27), (10, -11, .28), (-3, 7, .07), (4, 7, .05), slean=.2),
        K((2, -13, .215), (0, -4, .120), (-9, -7, .21), (9, -11, .20), (-3, 8, .09), (3, 9, .06), slean=.1),
    ],
    # Punching_4, 115..122: the civilians' right hand. The gangs, the player and the police throw the left (mirrored).
    # A cross from a boxer's stance: wound up (7), on the way (0), the fist out at the sprite's reach with the hips and the
    # shoulders turned into it and the back heel up (1), back (2), and the guard the sprites hold (3..6). The other fist
    # stays at the chin. It is played as a loop through smooth curves (models3d_draw.cpp ClipKeys).
    "Punch": [
        K((.5, 1.6, .368), (0, .4, .192), (-2.2, 7.6, .338), (3.0, 5.2, .334), (-3.2, -4.6, .040), (3, 4.2, .030), firm=1,
          eR=(-4.6, 2.6, .292), eL=(4.6, 2.0, .268), yaw=.10, syaw=-.02, slean=-.13, nyaw=-.08, nlean=.02),
        K((.8, 3.0, .362), (.2, 1.2, .190), (.3, 12.4, .345), (3.4, 4.6, .334), (-3.0, -4.2, .050), (3, 4.2, .030), firm=1,
          eR=(-1.4, 8.4, .330), eL=(5.0, 1.0, .270), yaw=-.34, syaw=-.46, slean=-.20, nyaw=.70, nlean=.06),
        K((.6, 2.2, .366), (.1, .8, .191), (-1.7, 8.2, .338), (3.2, 5.0, .334), (-3.2, -4.6, .042), (3, 4.2, .030), firm=1,
          eR=(-4.0, 3.4, .296), eL=(4.8, 1.6, .268), yaw=-.02, syaw=-.14, slean=-.15, nyaw=.14, nlean=.03),
        K((.2, 1.1, .370), (0, .1, .193), (-2.9, 4.4, .332), (2.7, 6.2, .332), (-3.5, -4.8, .034), (3, 4.2, .030), firm=1,
          eR=(-5.0, .2, .262), eL=(4.6, 2.6, .268), yaw=.30, syaw=.12, slean=-.11, nyaw=-.40, nlean=.02),
        K((.1, .9, .372), (0, 0, .195), (-3.1, 4.0, .330), (2.5, 6.5, .334), (-3.5, -4.8, .034), (3, 4.2, .030), firm=1,
          eR=(-5.1, -.2, .260), eL=(4.5, 2.8, .268), yaw=.34, syaw=.14, slean=-.10, nyaw=-.46, nlean=.02),
        K((.0, .9, .371), (-.2, 0, .194), (-3.1, 4.0, .329), (2.5, 6.4, .332), (-3.5, -4.8, .034), (3, 4.2, .030), firm=1,
          eR=(-5.1, -.2, .258), eL=(4.5, 2.7, .266), yaw=.35, syaw=.14, slean=-.11, nyaw=-.47, nlean=.02),
        K((.0, .8, .370), (-.2, -.2, .193), (-3.3, 3.6, .329), (2.5, 6.4, .333), (-3.5, -4.8, .034), (3, 4.2, .030), firm=1,
          eR=(-5.3, -.7, .260), eL=(4.5, 2.7, .267), yaw=.39, syaw=.18, slean=-.11, nyaw=-.55, nlean=.02),
        K((.0, .5, .367), (-.3, -.3, .190), (-3.9, 2.8, .326), (2.5, 6.6, .335), (-3.5, -4.8, .034), (3, 4.2, .030), firm=1,
          eR=(-5.9, -1.9, .268), eL=(4.4, 2.9, .270), yaw=.48, syaw=.26, slean=-.12, nyaw=-.70, nlean=.02),
    ],
    # Knocked_Down_Hit_Front_15, 65..72: the hips drop back, the legs come up in front, onto the back.
    "FallFront": [
        K((0, 1, .340), (0, -3, .170), (-7, 3, .21), (7, 4, .21), (-3, 5, .045), (4, 6, .045), 1, slean=-.6),
        K((0, -1, .290), (0, -3, .130), (-7, 2, .19), (7, 3, .19), (-3, 5, .055), (4, 6, .045), 1, slean=-.6),
        K((0, -2, .250), (0, -3, .095), (-9, 0, .18), (9, 1, .18), (-5, 5, .075), (4, 6, .055), 1, slean=-.6),
        K((0, -3, .210), (0, -2, .065), (-9, -1, .13), (9, 0, .13), (-5, 4, .070), (3, 8, .040), 1, slean=-.5),
        K((0, -6, .160), (0, -1, .055), (-7, -1, .06), (7, 1, .06), (-4, 6, .050), (3, 9, .030), 1, slean=-.3),
        K((0, -11, .090), (0, -1, .050), (-7, -6, .03), (7, -4, .03), (-3, 9, .025), (1, 9, .030), 1, lean=1.4),
        K((0, -13, .055), (0, -2, .050), (-7, -11, .03), (8, -8, .03), (-3, 8, .022), (1, 8, .030), 1, lean=H, lLtwist=-.6),
        K((0, -13, .045), (0, -2, .050), (-7, -14, .02), (9, -10, .02), (-3, 8, .022), (1, 7, .030), 1, lean=H, lLtwist=-.8),
    ],
    # Knocked_Down_Hit_Behind_16, 73..80: thrown forward onto the face, arms ahead. The game turns the body round for
    # these frames, and the renderer turns it back, so the keys are the frames turned to face down the picture.
    "FallBehind": [turned(k) for k in [
        K((0, -1, .375), (0, 0, .190), (9, -4, .29), (-8, -6, .29), (4, 3, .045), (-3, 3, .045), 1),
        K((0, -3, .350), (0, 0, .170), (9, -5, .27), (-9, -6, .27), (4, 3, .045), (-3, 3, .045), 1),
        K((0, -5, .300), (0, 0, .140), (9, -8, .22), (-9, -8, .22), (4, 4, .045), (-3, 4, .045), 1),
        K((0, -7, .235), (0, 1, .105), (9, -8, .13), (-9, -9, .13), (4, 8, .040), (-3, 6, .045), 1),
        K((0, -9, .160), (0, 1, .080), (10, -5, .05), (-10, -8, .05), (4, 9, .035), (-3, 8, .040), 1),
        K((0, -11, .080), (0, 0, .058), (7, -4, .02), (-7, -7, .02), (2, 10, .030), (-3, 10, .030), 1, lean=-1.4),
        K((0, -12, .050), (0, -1, .052), (8, -8, .02), (-8, -10, .02), (1, 9, .030), (-3, 9, .030), 1, lean=-H),
        K((0, -12, .045), (0, -1, .052), (9, -10, .02), (-9, -12, .02), (1, 8, .030), (-3, 9, .030), 1, lean=-H),
    ]],
    # Normal_Fall_11 / Lethal_Fall_12, 81..97: tips over the edge and drops flat on the belly, arms out.
    "Drop": [
        K((1, 4, .380), (0, -1, .210), (-9, -2, .27), (9, -5, .28), (-2, 5, .06), (3, -7, .07), slean=-.3),
        K((1, 5, .375), (0, -1, .210), (-9, -2, .27), (9, -3, .28), (-1, 3, .06), (3, -7, .08), slean=-.35),
        K((0, 6, .360), (0, -2, .210), (-9, -1, .27), (9, 0, .27), (-1, -4, .06), (2, -9, .09), lean=-.5),
        K((0, 7, .330), (0, -2, .205), (-9, 0, .26), (9, 0, .26), (-1, -9, .09), (2, -10, .10), lean=-.8),
        K((0, 8, .300), (0, -2, .205), (-9, 1, .25), (10, 0, .25), (-1, -10, .12), (2, -11, .13), lean=-1.),
        K((0, 9, .275), (0, -2, .205), (-9, 1, .24), (10, -1, .25), (-1, -12, .16), (2, -11, .16), lean=-1.2),
        K((0, 9, .255), (0, -2, .205), (-9, 2, .23), (9, 1, .25), (-1, -12, .19), (2, -11, .18), lean=-1.3),
        K((0, 9, .245), (0, -2, .205), (-9, 2, .23), (9, 0, .25), (-1, -11, .21), (2, -10, .22), lean=-1.4),
        K((0, 9, .240), (0, -2, .205), (-10, 2, .22), (9, -3, .23), (-1, -11, .22), (2, -10, .23), lean=-1.5),
        K((0, 9, .235), (0, -2, .205), (-10, 3, .22), (10, 0, .22), (-1, -11, .22), (2, -10, .23), lean=-H),
        K((0, 9, .230), (0, -2, .205), (-11, 3, .22), (11, 2, .22), (-1, -11, .22), (2, -11, .22), lean=-H),
        K((0, 9, .230), (0, -2, .205), (-11, 3, .21), (11, 3, .21), (-2, -10, .23), (2, -11, .22), lean=-H),
        K((0, 10, .225), (0, -2, .205), (-12, 3, .21), (11, 3, .21), (-2, -11, .22), (2, -12, .21), lean=-H),
        K((0, 10, .225), (0, -2, .205), (-12, 3, .21), (11, 2, .21), (-2, -12, .21), (2, -12, .21), lean=-H),
        K((0, 10, .225), (0, -2, .205), (-13, 4, .21), (10, 2, .21), (-3, -12, .20), (3, -12, .20), lean=-H),
        K((0, 11, .220), (0, -2, .205), (-12, 7, .20), (9, 5, .20), (-4, -11, .21), (3, -12, .20), lean=-H),
        K((0, 11, .220), (0, -2, .205), (-7, 13, .20), (7, 13, .20), (-5, -11, .21), (3, -12, .20), lean=-H),
    ],
    # The body as it lies: 0 on its back (72), 1 on its face (80), 2 on its face after a drop (97), 3 sprawled on its
    # face (156), 4 flat on its face, the arms along the body (157).
    "Lie": [
        K((0, -13, .045), (0, -2, .050), (-7, -14, .02), (9, -10, .02), (-3, 8, .022), (1, 7, .030), 1, lean=H, lLtwist=-.8),
        turned(K((0, -12, .045), (0, -1, .052), (9, -10, .02), (-9, -12, .02), (1, 8, .030), (-3, 9, .030), 1, lean=-H)),
        K((0, 11, .045), (0, -1, .052), (-7, 13, .02), (7, 13, .02), (-5, -10, .030), (3, -11, .030), 1, lean=-H),
        K((-1, 11, .045), (0, 0, .052), (-11, 6, .02), (6, 0, .02), (-3, -10, .040), (3, -9, .045), 1, lean=-H, lRtwist=.5),
        K((1, 11, .045), (0, 0, .052), (-6, -1, .02), (7, -1, .02), (-1, -10, .030), (3, -11, .030), 1, lean=-H),
    ],
    # Sinking (147..150): the body goes under upright with the arms held up out of the water.
    "Drown": [
        K((0, -2, .400), (0, 0, .207), (-8, 1, .31), (7, 3, .31), (-2, 0, .045), (2, 0, .045)),
    ],
    # In a car, not of the sprites (the original draws nobody in there): at a wheel far ahead and close by, low and high.
    "DriveFar": [seated((.088, .130)), seated((.145, .130))],
    "DriveNear": [seated((.088, .055)), seated((.145, .055))],
    "Ride": [seated()],
}


def rig():
    ped = pp.read_ped(MODEL, draw_all=False)
    names = [ped["names"][n] for n in ped["skinjoints"]]
    parent, offset = {}, {}
    for n in ped["skinjoints"]:
        name, p = ped["names"][n], ped["parents"].get(n)
        parent[name] = ped["names"].get(p)
        offset[name] = ped["transl"][n]
    return ped, names, parent, offset


def clip_joint(name, v):
    """The local rotation (and the pelvis' move) of one joint, or None where the clip leaves the joint alone.
    models3d_draw.cpp ClipJoint, branch for branch."""
    side = "L" if ".L" in name else "R"
    base = name.split(".")[0]
    if base == "Pelvis":
        m = pp.twist_roll_lean(v[3], v[4], v[5])
        m[:3, 3] = v[:3]
        return m
    if base in SPINE_SHARE:
        s = SPINE_SHARE[base]
        return pp.twist_roll_lean(v[6] * s, v[7] * s, v[8] * s)
    if base in NECK_SHARE:
        s = NECK_SHARE[base]
        return pp.twist_roll_lean(v[9] * s, v[10] * s, v[11] * s)
    a = F["a%stwist" % side]
    l = F["l%stwist" % side]
    if base == "UpperArm":
        return pp.arm_pose(v[a], v[a + 1], v[a + 2])
    if base == "ForeArm":
        return pp.rot_x(v[a + 3])
    if base in ("Shoulder", "Hand", "Toe"):
        return np.eye(4)
    if base == "Hip":
        return pp.arm_pose(0.0, v[l + 1] * 0.7, v[l + 2] * 0.7)
    if base == "Thigh":
        return pp.arm_pose(v[l], v[l + 1] * 0.3, v[l + 2] * 0.3)
    if base == "Calf":
        return pp.rot_x(-v[l + 3])
    if base == "Foot":
        return pp.rot_x(v[l + 4])
    return None


CHAIN = ["Root", "Pelvis", "Spine", "Spine2", "Spine3", "Chest", "Neck", "Neck2", "Head"] + \
        [b + s for s in (".L", ".R") for b in ("Shoulder", "UpperArm", "ForeArm", "Hand", "Hip", "Thigh", "Calf", "Foot",
                                               "Toe")]


def fk(v, parent, offset):
    g = {}
    for name in CHAIN:
        m = clip_joint(name, v)
        m = np.eye(4) if m is None else m
        local = np.eye(4)
        local[:3, 3] = offset[name]
        local = local @ m
        g[name] = g[parent[name]] @ local if parent[name] in g else local
    return g


def points(v, parent, offset):
    g = fk(v, parent, offset)
    at = lambda n, x=0.0, y=0.0, z=0.0: (g[n] @ np.array([x, y, z, 1.0]))[:3]
    return {"head": at("Head", y=0.026), "pelvis": at("Pelvis"), "hr": at("Hand.R", y=-0.022),
            "hl": at("Hand.L", y=-0.022), "fr": at("Foot.R", y=-0.006, z=-0.012), "fl": at("Foot.L", y=-0.006, z=-0.012),
            "kneeR": at("Calf.R"), "kneeL": at("Calf.L"), "elbowR": at("ForeArm.R"), "elbowL": at("ForeArm.L"),
            "chest": at("Chest", y=0.04), "toeR": at("Toe.R", z=-0.015), "toeL": at("Toe.L", z=-0.015),
            "soleR": at("Foot.R", y=-0.028, z=0.012), "soleL": at("Foot.L", y=-0.028, z=0.012)}


LIMITS = {"aLfold": (0.05, 2.4), "aRfold": (0.05, 2.4), "lLknee": (0.03, 2.3), "lRknee": (0.03, 2.3),
          "lLfoot": (-1.0, 0.6), "lRfoot": (-1.0, 0.6), "slean": (-1.1, 0.5), "sroll": (-.45, .45), "syaw": (-.9, .9),
          "nlean": (-.8, .8), "nroll": (-.5, .5), "nyaw": (-1.0, 1.0), "roll": (-.35, .35),
          "aLtwist": (-1.4, 1.4), "aRtwist": (-1.4, 1.4), "aLlean": (-1.2, 3.0), "aRlean": (-1.2, 3.0),
          "aLroll": (-.4, 2.6), "aRroll": (-2.6, .4), "lLtwist": (-1.0, .6), "lRtwist": (-.6, 1.0),
          "lLroll": (-.35, 1.0), "lRroll": (-1.0, .35), "lLlean": (-.7, 2.0), "lRlean": (-.7, 2.0)}
WEIGHT = {"head": (1.0, 0.9, 1.0), "pelvis": (0.6, 1.2, 0.6), "hr": (1.0, 0.7, 1.0), "hl": (1.0, 0.7, 1.0),
          "fr": (1.0, 0.9, 1.0), "fl": (1.0, 0.9, 1.0)}
CLEAR = {"kneeR": .026, "kneeL": .026, "elbowR": .018, "elbowL": .018, "head": .040, "hr": .012, "hl": .012,
         "chest": .050, "toeR": .008, "toeL": .008, "soleR": .005, "soleL": .005}


def residual(v, key, last, parent, offset):
    p = points(v, parent, offset)
    r = []
    for n, w in WEIGHT.items():
        x, y, z = key[n]
        d = p[n] - np.array([x * PX, z, -y * PX])
        r.extend(d * np.array(w) / 0.010)
    for n in ("elbowR", "elbowL"):
        if key.get(n):
            x, y, z = key[n]
            r.extend((p[n] - np.array([x * PX, z, -y * PX])) * 0.5 / 0.010)
    for n, c in CLEAR.items():
        r.append(max(0.0, c - p[n][1]) / 0.004)
    for i, n in enumerate(FIELDS):
        want = key["prior"].get(n, 0.0)
        soft = 0.10 if n in key["prior"] else (0.0 if i < 3 else 0.055 * (0.5 if n[1:] in ("Lfold", "Rfold") else 1.0))
        if n.endswith("foot"):
            soft = 0.12
        if n == "yaw" and n in key["prior"]:
            soft = 0.45  # the way the body faces is known; weaker, it came out turned nearly round with the back wrung
        if n in ("nyaw", "nroll"):
            soft = 0.40  # the faces look the way the body does
        if key.get("firm") and n in TRUNK:
            soft = 1.5 if n in ("yaw", "roll", "syaw", "sroll", "nyaw", "nroll") else 0.6
        r.append((v[i] - want) * soft * 4.0)
        r.append((v[i] - last[i]) * 0.40 if last is not None and i > 2 else 0.0)
        lo, hi = LIMITS.get(n, (-9, 9))
        r.append((min(0.0, v[i] - lo) + max(0.0, v[i] - hi)) * 12.0)
    if not key["ground"]:
        return np.array(r)
    # A body on the ground rests on it: the lowest of the clearances touches.
    low = min(p[n][1] - c for n, c in CLEAR.items())
    r.append(max(0.0, low) / 0.006)
    return np.array(r)


def solve(key, last, parent, offset):
    """The best of a start from the key before and a start from the standing body."""
    if "pose" in key:
        v = np.zeros(len(FIELDS))
        for n, x in key["pose"].items():
            v[F[n]] = x
        if key["low"] is not None:
            p = points(v, parent, offset)
            v[F["ty"]] += key["low"] - min(p[n][1] - CLEAR[n] for n in ("toeR", "toeL", "soleR", "soleL"))
        return v
    fresh = np.zeros(len(FIELDS))
    fresh[[F["aLfold"], F["aRfold"], F["lLknee"], F["lRknee"]]] = 0.4
    spread = fresh.copy()
    spread[[F["aLroll"], F["aRroll"]]] = 1.2, -1.2
    starts = [fresh, spread] if last is None else [last.copy(), fresh, 0.5 * (last + fresh)]
    found = []
    for v in starts:
        for n, x in key["prior"].items():
            v[F[n]] = x
        found.append(descend(v, key, last, parent, offset))
    return min(found, key=lambda f: f[0])[1]


def descend(v, key, last, parent, offset):
    lam = 1e-2
    r = residual(v, key, last, parent, offset)
    cost = float(r @ r)
    for _ in range(70):
        J = np.empty((len(r), len(v)))
        for i in range(len(v)):
            w = v.copy()
            w[i] += 1e-5
            J[:, i] = (residual(w, key, last, parent, offset) - r) / 1e-5
        for _try in range(8):
            step = np.linalg.solve(J.T @ J + lam * np.eye(len(v)), -J.T @ r)
            step = np.clip(step, -0.5, 0.5)
            r2 = residual(v + step, key, last, parent, offset)
            if float(r2 @ r2) < cost:
                break
            lam *= 4.0
        else:
            break
        gain, cost, v, r = cost - float(r2 @ r2), float(r2 @ r2), v + step, r2
        lam = max(lam * 0.3, 1e-6)
        if gain < 1e-5 * cost:
            break
    return cost, v


def solve_clip(name):
    _ped, _names, parent, offset = rig()
    out = []
    for key in CLIPS[name]:
        # The lying bodies are separate poses, not the frames of one motion.
        out.append(solve(key, out[-1] if out and name not in ("Lie", "DriveFar", "DriveNear") else None, parent, offset))
    return out


def solve_all(only=None):
    from concurrent.futures import ProcessPoolExecutor
    names = [n for n in CLIPS if not only or n in only]
    with ProcessPoolExecutor(max_workers=min(6, os.cpu_count() or 2)) as pool:
        return dict(zip(names, pool.map(solve_clip, names)))


def joint_anim(v, fist=False):
    """The pose for pedpose's own renderer: the clip where it says something, the relaxed hands where it does not."""
    def anim(name):
        m = clip_joint(name, v)
        if m is None and fist:
            return pp.joint_pose(name, 0.0, 0.0, punch=0.0)
        return pp.joint_pose(name, 0.0, 0.0) if m is None else m
    return anim


def check(solved):
    _ped, _names, parent, offset = rig()
    worst = 0.0
    for clip, poses in solved.items():
        for i, v in enumerate(poses):
            if "pose" in CLIPS[clip][i]:
                continue  # written as a pose: there is no frame to be off
            p = points(v, parent, offset)
            err = {n: math.hypot(p[n][0] / PX - CLIPS[clip][i][n][0], -p[n][2] / PX - CLIPS[clip][i][n][1])
                   for n in WEIGHT}
            low = min(p[n][1] - c for n, c in CLEAR.items())
            worst = max(worst, max(err.values()))
            turn = 0.0 if i == 0 else float(np.max(np.abs(v[3:] - poses[i - 1][3:])))
            print("%-10s %2d  " % (clip, i) + "  ".join("%s %.1f" % e for e in err.items()) + "   low %+.3f  turn %.2f" % (low, turn))
    print("worst %.1f px" % worst)


def write_header(solved):
    total = sum(len(p) for p in solved.values())
    lines = ["// Generated by tools/models/pedclips.py --write from the frames of the game's own ped sprites: do not edit by hand.",
             "// One row a key: " + ", ".join(FIELDS) + ".", "#pragma once", "", "namespace PedClips", "{",
             "const int kFields = %d;" % len(FIELDS), "enum Clip", "{"]
    lines += ["    k%s," % n for n in solved] + ["    kClipCount", "};", "// First key and number of keys of each clip.",
                                               "const int kRange[kClipCount][2] = {"]
    at = 0
    for n, poses in solved.items():
        lines.append("    {%d, %d}," % (at, len(poses)))
        at += len(poses)
    lines += ["};", "const float kKeys[%d][kFields] = {" % total]
    for n, poses in solved.items():
        lines.append("    // " + n)
        for v in poses:
            lines.append("    {" + ", ".join("%.3ff" % (x + 0.0) for x in v) + "},")
    lines += ["};", "} // namespace PedClips", ""]
    with open(HEADER, "w") as f:
        f.write("\n".join(lines))
    print(os.path.relpath(HEADER, ROOT), total, "keys")


VIEWS = ((180.0, -89.0), (90.0, -12.0), (25.0, -8.0))  # from above, from the side, from ahead


def sheet(solved, out, size=220):
    from PIL import Image, ImageDraw
    import modelsheet as ms
    ped = pp.read_ped(MODEL, hair=9, beard=4, face=1, outfit=0x760)
    n = max(len(p) for p in solved.values())
    img = Image.new("RGB", (n * size, len(solved) * size * len(VIEWS)), (60, 60, 65))
    d = ImageDraw.Draw(img)
    for row, (clip, poses) in enumerate(solved.items()):
        for i, v in enumerate(poses):
            tris, colours, normals = pp.pose_triangles(ped, joint_anim(v, clip == "Punch"))
            gt, gc, gn = pp.ground_quad(0.27)
            for k, (yaw, pitch) in enumerate(VIEWS):
                im, _s, _e = ms.render_view(np.concatenate([tris, gt]), list(colours) + gc, yaw, pitch, size,
                                            vertex_normals=np.concatenate([normals, gn]))
                img.paste(Image.fromarray(np.clip(im * 255, 0, 255).astype(np.uint8)), (i * size, (row * len(VIEWS) + k) * size))
            d.text((i * size + 3, row * len(VIEWS) * size + 2), "%s %d" % (clip, i), fill="white")
    img.save(out)
    print(out)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--write", action="store_true")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--sheet")
    ap.add_argument("--only", nargs="*")
    args = ap.parse_args()
    result = solve_all(args.only)
    if args.check:
        check(result)
    if args.sheet:
        sheet(result, args.sheet)
    if args.write and not args.only:
        write_header(result)
