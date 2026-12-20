#include "pause_menu_gta2.hpp"
#include "Draw.hpp"
#include "Frontend.hpp"
#include "gbh_graphics.hpp"
#include "pause_menu.hpp"

namespace PortPauseMenuGta2
{
namespace
{
Fix16 Fx(f32 value)
{
    return Fix16(static_cast<s32>(value * 16384.0f), 0);
}

void Rect(f32 left, f32 top, f32 right, f32 bottom, s32 colour)
{
    Vert verts[4] = {};
    verts[0].x = verts[3].x = left;
    verts[1].x = verts[2].x = right;
    verts[0].y = verts[1].y = top;
    verts[2].y = verts[3].y = bottom;
    pgbh_DrawFlatRect(verts, colour);
}
} // namespace

void DrawPageHeader(f32 scale, f32 left, f32 top, f32 panelLeft, f32 panelTop, f32 panelRight, f32 titleX,
                    const wchar_t* title)
{
    if (!PortPauseMenu::IsOpen() || !title)
    {
        return;
    }

    const f32 headerTop = panelTop + 4.0f;
    const f32 headerBottom = panelTop + 28.0f;
    const f32 headerLeft = panelLeft + 8.0f;
    const f32 headerRight = panelRight - 8.0f;
    Rect(left + headerLeft * scale, top + headerTop * scale, left + headerRight * scale, top + headerBottom * scale,
         0x090909);
    Rect(left + headerLeft * scale, top + headerTop * scale, left + headerRight * scale, top + (headerTop + 2) * scale,
         0xB72323);
    Rect(left + headerLeft * scale, top + (headerBottom - 2) * scale, left + headerRight * scale,
         top + headerBottom * scale, 0xA58C3C);
    Rect(left + headerLeft * scale, top + headerTop * scale, left + (headerLeft + 3) * scale,
         top + headerBottom * scale, 0xB72323);

    DrawString(title, Fx(left + titleX * scale), Fx(top + (panelTop + 10) * scale), gFrontendFont6, Fx(scale * 1.1f),
               palette_types_enum::sprites_2, 0, 0, 0);

    const wchar_t* const brand = L"GTA 2";
    const f32 brandScale = scale * 0.9f;
    const f32 brandWidth = Frontend::GetMaxTextWidth(const_cast<wchar_t*>(brand), gFrontendFont7) * brandScale;
    DrawString(brand, Fx(left + (headerRight * scale - brandWidth - 12 * scale)),
               Fx(top + (panelTop + 11) * scale), gFrontendFont7, Fx(brandScale), palette_types_enum::sprites_2, 0, 0, 0);
}

void DrawSelectedRow(f32 scale, f32 left, f32 top, f32 x, f32 y, f32 width, f32 height)
{
    if (!PortPauseMenu::IsOpen() || width <= 0 || height <= 0)
    {
        return;
    }

    const f32 screenLeft = left + x * scale;
    const f32 screenTop = top + y * scale;
    const f32 screenRight = screenLeft + width * scale;
    const f32 screenBottom = screenTop + height * scale;
    Rect(screenLeft, screenTop, screenRight, screenBottom, 0x241011);
    Rect(screenLeft, screenTop, screenLeft + 3 * scale, screenBottom, 0xB72323);
    Rect(screenLeft + 3 * scale, screenTop, screenRight, screenTop + scale, 0x70552C);
}

void DrawMainDetails(f32 scale, f32 left, f32 top, f32 panelRight, f32 y, const wchar_t* selection,
                     const wchar_t* line1, const wchar_t* line2)
{
    if (!PortPauseMenu::IsOpen() || !selection)
    {
        return;
    }

    const f32 width = 174.0f;
    const f32 x = panelRight - width - 18.0f;
    const f32 bottom = y + 116.0f;
    Rect(left + x * scale, top + y * scale, left + (x + width) * scale, top + bottom * scale, 0x101010);
    Rect(left + x * scale, top + y * scale, left + (x + width) * scale, top + (y + 2) * scale, 0xB72323);
    Rect(left + x * scale, top + y * scale, left + (x + 3) * scale, top + bottom * scale, 0xB72323);
    Rect(left + (x + 3) * scale, top + (bottom - 2) * scale, left + (x + width) * scale,
         top + bottom * scale, 0xA58C3C);

    const f32 textX = left + (x + 12) * scale;
    DrawString(L"CURRENT SELECTION", Fx(textX), Fx(top + (y + 11) * scale), gFrontendFont7, Fx(scale * 0.8f),
               palette_types_enum::sprites_2, 0, 0, 0);
    Rect(left + (x + 12) * scale, top + (y + 27) * scale, left + (x + width - 12) * scale,
         top + (y + 28) * scale, 0x70552C);

    DrawString(selection, Fx(textX), Fx(top + (y + 39) * scale), gFrontendFont6, Fx(scale * 0.9f),
               palette_types_enum::sprites_2, 0, 0, 0);
    if (line1)
    {
        DrawString(line1, Fx(textX), Fx(top + (y + 67) * scale), gFrontendFont7, Fx(scale * 0.8f),
                   palette_types_enum::sprites_2, 0, 0, 0);
    }
    if (line2)
    {
        DrawString(line2, Fx(textX), Fx(top + (y + 82) * scale), gFrontendFont7, Fx(scale * 0.8f),
                   palette_types_enum::sprites_2, 0, 0, 0);
    }
}
} // namespace PortPauseMenuGta2
