// reG2-3D (turn 742): the frontend pages' one red title bar, in the 640x480 design's units: a pill with a rounded left
// cap, running to the right edge of the screen. Every frontend page draws it via PortFrontend (frontend_page.cpp), so
// no tab's bar differs from another's. turn 770: the pause menu draws no bar — its header keeps the page title (placed
// with kTitleX/kTitleY) and the GTA2 logo over the backdrop (pause_menu_gta2.cpp: DrawPageHeader).
#pragma once

#include "types.hpp"
#include <math.h>

namespace PortTitleBar
{
// The bar's box and its cap (from the frontend art's own bar: rows 9..44, the left margin 15 design rows at the 4:3
// design's 640 width, the cap a half circle of radius 17.5 about (margin + radius, 26.5)).
const f32 kMargin = 15.0f;
const f32 kTop = 9.0f;
const f32 kBottom = 44.0f;
const f32 kCapY = 26.5f;
const f32 kCapRadius = 17.5f;
// The black band the bar sits in, across the header (the pages' own art bars are wiped with it).
const f32 kBandBottom = 48.0f;
// The page title's top left inside the bar (the frontend's title element's own place: ink rows 18..34, centred in the
// bar).
const f32 kTitleX = 35.0f;
const f32 kTitleY = 11.0f;
// The bar's colour: 0xRRGGBB for the flat rectangles, the r,g,b,a bytes of port_DrawPicture's colours.
const s32 kColour = 0xBD0818;
const u32 kRgba = 0xFF1808BDu;

// The bar's left edge on design row y (its top edge y), for a frame whose design space spans frameLeft..frameLeft +
// frameWidth: the bar runs to the frame's right edge (the caller's frameRight), and its left margin grows with the
// frame as the stretched art's did — 15 design rows at the 640-wide design, the cap a half circle of the same radius.
// At 4:3 (frameWidth 640, frameLeft 0) this is the frontend art's own bar exactly.
inline f32 LeftAt(f32 y, f32 frameLeft, f32 frameWidth)
{
    const f32 k = frameWidth / 640.0f;
    const f32 capX = frameLeft + kMargin * k + kCapRadius;
    const f32 dy = y + 0.5f - kCapY;
    const f32 inside = kCapRadius * kCapRadius - dy * dy;
    return inside > 0.0f ? capX - sqrtf(inside) : capX;
}
} // namespace PortTitleBar
