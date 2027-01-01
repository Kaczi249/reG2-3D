// GAMEPAD LAYOUT: the CONTROLS page's pad picture — which pad (Xbox, PlayStation, Nintendo), and what each button,
// stick and trigger does in this port, read from the player's own pad bindings and the port's settings
// (docs-3d/PLAN-GTA2-RECOMPILED.md P2.3; the pictures are generated flat line-art diagrams, port/resources/pad_pics.py).
//
// The page has two views, ON FOOT and IN A CAR, like the pad itself: the analog driving (RT gas, LT brake, the left
// stick steering and its up / down the pedals) only in a car; the left stick moves, the right one aims or turns the
// camera; LB carries the WEAPON WHEEL, the d-pad the CAMERA VIEW and the weapons / the radio stations and the shared
// buttons (PUNCH on HORN OR TAUNT's while it is on).
#pragma once

#include "types.hpp"

namespace PortPadLayout
{
// The view the page shows: ON FOOT (false) or IN A CAR (true).
bool InCar();
void ToggleView();
// Its name as the page's VIEW row shows it, translated: "< ON FOOT >" or "< IN A CAR >".
const wchar_t* ViewText();
// The pad the picture shows: 0 Xbox, 1 PlayStation, 2 Nintendo — PAD PICTURE's choice, AUTO from the pad at hand.
s32 PictureKind();
// Draws the picture and the labels of every control bound to a pad button inside the page's area (the 640 x 480
// menu canvas, in canvas units: from areaTop down to areaBottom, the picture centred between them).
// Needs the frontend's style (the menu's fonts).
void Draw(f32 scale, f32 left, f32 top, f32 areaTop, f32 areaBottom);
#if defined(REG2_VR)
// reG2-3D (PLAN-VR, turn 1183): the same page for the headset's controllers: those in the player's hands, and what they do
// in the chosen VR VIEW.
void DrawVr(f32 scale, f32 left, f32 top, f32 areaTop, f32 areaBottom);
#endif
} // namespace PortPadLayout
