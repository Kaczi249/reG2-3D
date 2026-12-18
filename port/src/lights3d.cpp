// reG2-3D: the game's lights, read out for the 3D view.
//
// The top-down renderer walks the light grid for its own camera and boils each light down to a brightness for the
// tile it draws; the 3D view needs the same lights with their numbers (position, colour, radius) instead. This is
// that walk, kept outside Source/Light.cpp so the game's file keeps only the declaration of the one added method
// (Source/Light.hpp, guarded by GTA2_PORT) — see docs-3d/UPSTREAM-3D.md. Same Light objects as the top-down view
// uses, so the same flicker, radius and colour.

#include "../Source/Light.hpp"
#include "../renderer/gta2_api.hpp"

// Light.cpp defines the grid with DEFINE_GLOBAL and exports nothing else; in the static (port) build that is a
// plain `Light** gLightGrid`.
extern Light** gLightGrid;

namespace
{
// The cell range SubmitLightsInArea walks (its own copy stays inside the matched function), so the 3D view sees
// exactly the lights the top-down view would see around its own camera.
void LightGridCells(s32 min_x, s32 min_y, s32 max_x, s32 max_y, s32& x0, s32& y0, s32& x1, s32& y1)
{
    x0 = (min_x >> 2) - 2;
    if (x0 < 0)
    {
        x0 = 0;
    }
    y0 = (min_y >> 2) - 2;
    if (y0 < 0)
    {
        y0 = 0;
    }
    x1 = (max_x >> 2) + 2;
    if (x1 > 63)
    {
        x1 = 63;
    }
    y1 = (max_y >> 2) + 2;
    if (y1 > 63)
    {
        y1 = 63;
    }
}
} // namespace

s32 __stdcall LightGrid::CollectLightsInArea(s32 min_x, s32 min_y, s32 max_x, s32 max_y, SLight* pOut, s32 max)
{
    s32 x0, y0, x1, y1;
    LightGridCells(min_x, min_y, max_x, max_y, x0, y0, x1, y1);
    s32 n = 0;
    for (s32 ypos = y0; ypos <= y1 && n < max; ypos++)
    {
        for (s32 xpos = x0; xpos <= x1 && n < max; xpos++)
        {
            for (Light* pLight = gLightGrid[(ypos * 64) + xpos]; pLight && n < max; pLight = pLight->mpGridNext)
            {
                SLight& out = pOut[n++];
                out.field_0 = pLight->mIntensityRadius.flag;
                out.field_4_x = pLight->mX.ToFloat();
                out.field_8_y = pLight->mY.ToFloat();
                out.field_C_z = pLight->mZ.ToFloat();
                out.field_10_colour = pLight->mArgb;
            }
        }
    }
    return n;
}
