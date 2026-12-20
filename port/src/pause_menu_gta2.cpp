#include "pause_menu_gta2.hpp"
#include "Draw.hpp"
#include "gbh_graphics.hpp"
#include "menu.hpp"
#include "pause_menu.hpp"
#include "settings.hpp"

namespace PortPauseMenuGta2
{
namespace
{
const wchar_t* const kPauseTabNames[] = {L"LOAD", L"BRIEF", L"MAP", L"STATS", L"OPTIONS", L"GAME"};
const f32 kPauseTabGap = 28;

void Rect(f32 left, f32 top, f32 right, f32 bottom, s32 colour)
{
    Vert verts[4] = {};
    verts[0].x = verts[3].x = left;
    verts[1].x = verts[2].x = right;
    verts[0].y = verts[1].y = top;
    verts[2].y = verts[3].y = bottom;
    pgbh_DrawFlatRect(verts, colour);
}

void PauseTabsLayout(f32 scale, f32 screenRight, f32* pLefts, f32* pWidths)
{
    const f32 textScale = scale * 0.72f;
    const f32 gap = kPauseTabGap * scale;
    f32 groupWidth = gap * (GTA2_COUNTOF_S(kPauseTabNames) - 1);
    for (s32 i = 0; i < GTA2_COUNTOF_S(kPauseTabNames); i++)
    {
        const wchar_t* const label = PortSettings::Translate(kPauseTabNames[i]);
        const f32 regularWidth = PortMenu::ScreenText(label, 0, 0, textScale, false, false);
        const f32 selectedWidth = PortMenu::ScreenText(label, 0, 0, textScale, false, false, true);
        pWidths[i] = regularWidth > selectedWidth ? regularWidth : selectedWidth;
        groupWidth += pWidths[i];
    }

    f32 x = (screenRight - groupWidth) / 2;
    for (s32 i = 0; i < GTA2_COUNTOF_S(kPauseTabNames); i++)
    {
        pLefts[i] = x;
        x += pWidths[i] + gap;
    }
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
}

void DrawPageHeader(f32 scale, f32 left, f32 top, f32 panelTop, f32 titleX, const wchar_t* title)
{
    if (!PortPauseMenu::IsOpen() || !title)
    {
        return;
    }

    PortMenu::ScreenText(title, left + titleX * scale, top + (panelTop + 10) * scale, scale * 1.1f, false, true);
}

void DrawPauseTabs(f32 scale, f32 left, f32 top, s32 selected)
{
    if (!PortPauseMenu::IsOpen())
    {
        return;
    }

    const f32 screenRight = left * 2 + 640 * scale;
    const f32 barTop = top + 430 * scale;
    f32 tabLefts[GTA2_COUNTOF_S(kPauseTabNames)];
    f32 tabWidths[GTA2_COUNTOF_S(kPauseTabNames)];
    PauseTabsLayout(scale, screenRight, tabLefts, tabWidths);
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
        const wchar_t* label = PortSettings::Translate(kPauseTabNames[i]);
        PortMenu::ScreenText(label, tabLefts[i], barTop + 13 * scale, scale * 0.72f, false, true, i == selected);
    }
}

s32 PauseTabAt(f32 scale, f32 left, f32 x, f32 y)
{
    if (y < 430 || y >= 470)
    {
        return -1;
    }

    const f32 screenRight = left * 2 + 640 * scale;
    const f32 screenX = left + x * scale;
    const f32 gap = kPauseTabGap * scale;
    f32 tabLefts[GTA2_COUNTOF_S(kPauseTabNames)];
    f32 tabWidths[GTA2_COUNTOF_S(kPauseTabNames)];
    PauseTabsLayout(scale, screenRight, tabLefts, tabWidths);
    for (s32 i = 0; i < GTA2_COUNTOF_S(kPauseTabNames); i++)
    {
        if (screenX >= tabLefts[i] - gap / 2 && screenX < tabLefts[i] + tabWidths[i] + gap / 2)
        {
            return i;
        }
    }
    return -1;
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

} // namespace PortPauseMenuGta2
