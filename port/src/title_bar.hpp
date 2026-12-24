// reG2-3D (turn 742): the menu pages' one red title bar, in the 640x480 design's units — the frontend's pages and the
// pause menu's alike: a pill across the page with a rounded left cap. Every page draws it via PortFrontend (the frontend)
// or PortPauseMenuGta2::DrawPageHeader (the pause), so no tab's bar differs from another's.
#pragma once

#include "types.hpp"
#include <math.h>

namespace PortTitleBar
{
// The bar's box and its cap (from the frontend art's own bar: rows 9..44, x 15 to the page's right edge, the cap a
// half circle of radius 17.5 about (32.5, 26.5)).
const f32 kLeft = 15.0f;
const f32 kRight = 640.0f;
const f32 kTop = 9.0f;
const f32 kBottom = 44.0f;
const f32 kCapX = 32.5f;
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

// The bar's left edge on the design row whose top is y: the rounded cap.
inline f32 LeftAt(f32 y)
{
    const f32 dy = y + 0.5f - kCapY;
    const f32 inside = kCapRadius * kCapRadius - dy * dy;
    return inside > 0.0f ? kCapX - sqrtf(inside) : kCapX;
}
} // namespace PortTitleBar
