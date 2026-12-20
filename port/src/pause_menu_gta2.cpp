#include "pause_menu_gta2.hpp"
#include "Draw.hpp"
#include "Frontend.hpp"
#include "gbh_graphics.hpp"
#include "menu.hpp"
#include "pause_menu.hpp"
#include "settings.hpp"

namespace PortPauseMenuGta2
{
namespace
{
const wchar_t* const kPauseTabNames[] = {L"LOAD", L"BRIEF", L"MAP", L"STATS", L"OPTIONS", L"GAME"};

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

void DrawFullscreenBackdrop(f32 scale, f32 left, f32 top)
{
    const f32 width = left * 2 + 640 * scale;
    const f32 height = top * 2 + 480 * scale;
    if (width <= 0 || height <= 0)
    {
        return;
    }

    Rect(0, 0, width, height, 0x070707);
    Rect(0, 0, width, 3 * scale, 0xB72323);
    Rect(0, height - 3 * scale, width, height, 0xA58C3C);
}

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

    PortMenu::ScreenText(title, left + titleX * scale, top + (panelTop + 10) * scale, scale * 1.1f, false, true);

    const wchar_t* const brand = L"GTA 2";
    const f32 brandScale = scale * 0.9f;
    const f32 brandWidth = PortMenu::ScreenText(brand, 0, 0, brandScale, false, false);
    PortMenu::ScreenText(brand, left + headerRight * scale - brandWidth - 12 * scale,
                         top + (panelTop + 11) * scale, brandScale, false, true);
}

void DrawPauseTabs(f32 scale, f32 left, f32 top, s32 selected)
{
    if (!PortPauseMenu::IsOpen())
    {
        return;
    }

    const f32 screenRight = left * 2 + 640 * scale;
    const f32 barTop = top + 430 * scale;
    const f32 barBottom = top + 470 * scale;
    const f32 tabWidth = screenRight / GTA2_COUNTOF_S(kPauseTabNames);

    Rect(0, barTop, screenRight, barBottom, 0x0B0B0B);
    Rect(0, barTop, screenRight, barTop + 2 * scale, 0xA58C3C);
    if (!PortMenu::PauseTabContent() || !PortMenu::OnMap())
    {
        const wchar_t* const controls =
            PortMenu::PauseTabRoot() ? L"UP/DOWN: ITEM   LEFT/RIGHT: TAB   ENTER: OPEN   ESC: RESUME"
                                     : PortMenu::PauseTabContent() ? L"LEFT/RIGHT: TAB   ESC: RESUME"
                                                                  : L"UP/DOWN: SELECT   LEFT/RIGHT: CHANGE   ESC: BACK";
        PortMenu::ScreenText(controls, 18 * scale, top + 38 * scale, scale * 0.68f, false, true);
    }
    for (s32 i = 0; i < GTA2_COUNTOF_S(kPauseTabNames); i++)
    {
        const f32 tabLeft = i * tabWidth;
        const f32 tabRight = (i + 1) * tabWidth;
        if (i == selected)
        {
            Rect(tabLeft, barTop + 2 * scale, tabRight, barBottom, 0x241011);
            Rect(tabLeft, barTop + 2 * scale, tabRight, barTop + 5 * scale, 0xB72323);
        }
        else
        {
            Rect(tabRight - scale, barTop + 8 * scale, tabRight, barBottom - 8 * scale, 0x292929);
        }

        const wchar_t* label = PortSettings::Translate(kPauseTabNames[i]);
        const f32 textScale = scale * 0.72f;
        const f32 textWidth = PortMenu::ScreenText(label, 0, 0, textScale, false, false);
        PortMenu::ScreenText(label, (tabLeft + tabRight - textWidth) * 0.5f, barTop + 13 * scale, textScale, false, true);
    }
}

s32 PauseTabAt(f32 scale, f32 left, f32 x, f32 y)
{
    const f32 screenLeft = -left / scale;
    const f32 screenRight = 640 + left / scale;
    if (y < 430 || y >= 470 || x < screenLeft || x >= screenRight)
    {
        return -1;
    }
    return static_cast<s32>((x - screenLeft) / ((screenRight - screenLeft) / GTA2_COUNTOF_S(kPauseTabNames)));
}

bool SelectPauseTabAt(f32 scale, f32 left, f32 top, f32 x, f32 y)
{
    const s32 tab = PauseTabAt(scale, left, (x - left) / scale, (y - top) / scale);
    if (tab < 0)
    {
        return false;
    }
    PortMenu::SelectPauseTab(static_cast<PortMenu::PauseTab>(tab));
    return true;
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
