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
const f32 kPauseTabsLeft = 10;
const f32 kPauseTabsWidth = 420;
const s32 kPauseTabColumns = 3;
const s32 kPauseTabRows = 2;
const f32 kPauseTabRowY = 422;
const f32 kPauseTabRowStep = 25;
const f32 kPauseTabHitHeight = 22;
static_assert(GTA2_COUNTOF_S(kPauseTabNames) == kPauseTabColumns * kPauseTabRows, "the pause tabs fill their grid");

struct TabCell
{
    f32 mX;
    f32 mY;
    f32 mWidth;
};

TabCell TabCellAt(s32 index)
{
    const f32 width = kPauseTabsWidth / kPauseTabColumns;
    return {kPauseTabsLeft + (index % kPauseTabColumns) * width,
            kPauseTabRowY + (index / kPauseTabColumns) * kPauseTabRowStep, width};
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
}

void DrawPageHeader(f32 scale, f32 left, f32 top, f32 panelTop, f32 titleX, const wchar_t* title)
{
    if (!PortPauseMenu::IsOpen() || !title)
    {
        return;
    }

    const f32 textScale = scale * 1.1f;
    f32 x = left + titleX * scale;
    if (PortMenu::PauseTabsActive())
    {
        const f32 width = PortMenu::ScreenText(title, 0, 0, textScale, false, false);
        x = left + 320 * scale - width / 2;
    }
    PortMenu::ScreenText(title, x, top + (panelTop + 10) * scale, textScale, false, true);
}

void DrawPauseTabs(f32 scale, f32 left, f32 top, s32 selected)
{
    if (!PortPauseMenu::IsOpen())
    {
        return;
    }

    for (s32 i = 0; i < GTA2_COUNTOF_S(kPauseTabNames); i++)
    {
        const wchar_t* label = PortSettings::Translate(kPauseTabNames[i]);
        const f32 textScale = scale;
        const f32 regularWidth = PortMenu::ScreenText(label, 0, 0, textScale, false, false);
        const f32 selectedWidth = PortMenu::ScreenText(label, 0, 0, textScale, false, false, true);
        const f32 textWidth = regularWidth > selectedWidth ? regularWidth : selectedWidth;
        const TabCell cell = TabCellAt(i);
        const f32 x = left + cell.mX * scale + (cell.mWidth * scale - textWidth) / 2;
        const f32 y = top + cell.mY * scale;
        PortMenu::ScreenText(label, x, y, textScale, false, true, i == selected);
    }
    PortMenu::DrawPauseHints(scale, left, top);
}

s32 PauseTabAt(f32 x, f32 y)
{
    const f32 relativeY = y - kPauseTabRowY;
    if (relativeY < 0 || x < kPauseTabsLeft || x >= kPauseTabsLeft + kPauseTabsWidth)
    {
        return -1;
    }

    const s32 row = static_cast<s32>(relativeY / kPauseTabRowStep);
    if (row >= kPauseTabRows || relativeY - row * kPauseTabRowStep >= kPauseTabHitHeight)
    {
        return -1;
    }

    const s32 column = static_cast<s32>((x - kPauseTabsLeft) / (kPauseTabsWidth / kPauseTabColumns));
    return row * kPauseTabColumns + column;
}

bool SelectPauseTabAt(f32 scale, f32 left, f32 top, f32 x, f32 y)
{
    const s32 tab = PauseTabAt((x - left) / scale, (y - top) / scale);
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
