#include "pause_menu_gta2.hpp"
#include "Draw.hpp"
#include "gbh_graphics.hpp"
#include "menu.hpp"
#include "minimap.hpp"
#include "pause_menu.hpp"
#include "settings.hpp"
#include <dinput.h>
#include <math.h>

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

// reG2-3D (docs-3d/UPSTREAM-3D.md): the MAP page's layout in the 640x480 pause canvas: the map area above the controls
// row, the legend panel on the right when its button is pressed, and the LEGEND button beside the map's own buttons.
const f32 kMapPageLeft = 20;
const f32 kMapPageRight = 620;
const f32 kMapPageTop = 34;
const f32 kMapPageBottom = 360;
const f32 kMapLegendLeft = 432;
const f32 kMapLegendGap = 6;
const f32 kMapButtonsTop = 366;
const f32 kMapButtonsBottom = 392;
const f32 kMapButtonWidth = 30;
const f32 kMapLegendButtonLeft = 120;
const f32 kMapLegendButtonRight = 210;
const f32 kMapLegendPadding = 6;
bool sMapLegendOpen;

// Rows of the legend panel fitted inside it: how many, the row's height and the text and icon scales.
struct LegendRows
{
    s32 mCount;
    f32 mRow;
    f32 mText;
    f32 mIcon;
};

LegendRows MeasureLegend()
{
    s32 count = 0;
    while (PortMinimap::LegendName(count))
    {
        count++;
    }
    const f32 room = kMapPageBottom - kMapPageTop - 2 * kMapLegendPadding;
    const f32 row = count > 0 ? fminf(17.0f, room / count) : 17.0f;
    const f32 fit = fminf(1.0f, row / 17.0f);
    return {count, row, 0.8f * fit, 1.15f * fit};
}

f32 LegendRowY(const LegendRows& rows, s32 index)
{
    return kMapPageTop + kMapLegendPadding + index * rows.mRow + rows.mRow / 2;
}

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

// reG2-3D (docs-3d/UPSTREAM-3D.md): the MAP page's state: the legend opens under its own button and closes with it.
void ResetMapPage()
{
    sMapLegendOpen = false;
}

bool MapLegendOpen()
{
    return sMapLegendOpen;
}

void ToggleMapLegend()
{
    sMapLegendOpen = !sMapLegendOpen;
}

bool DrawMapBase(f32 scale, f32 left, f32 top)
{
    if (!PortPauseMenu::IsOpen())
    {
        return false;
    }
    // The held keys and sticks only move the map while the map page has the input.
    PortMinimap::SetCityMapKeys(!PortMenu::PauseTabBar());
    const f32 mapLeft = left + kMapPageLeft * scale;
    const f32 mapTop = top + kMapPageTop * scale;
    const f32 mapRight = left + (sMapLegendOpen ? kMapLegendLeft - kMapLegendGap : kMapPageRight) * scale;
    const f32 mapBottom = top + kMapPageBottom * scale;
    // The map's own three buttons (zoom in, zoom out, back to the player) in the row under the map.
    const f32 buttons[4] = {left + kMapPageLeft * scale, top + kMapButtonsTop * scale,
                            left + (kMapPageLeft + 3 * kMapButtonWidth) * scale, top + kMapButtonsBottom * scale};
    const bool back = PortMinimap::DrawCityBase(mapLeft, mapTop, mapRight, mapBottom, scale * 1.5f, buttons);
    if (sMapLegendOpen)
    {
        PortMinimap::DrawShade(left + kMapLegendLeft * scale, mapTop, left + kMapPageRight * scale, mapBottom);
    }
    PortMinimap::DrawCityMarkers();
    if (sMapLegendOpen)
    {
        const LegendRows rows = MeasureLegend();
        for (s32 i = 0; i < rows.mCount; i++)
        {
            const f32 x = left + (kMapLegendLeft + 15) * scale;
            const f32 y = top + LegendRowY(rows, i) * scale;
            PortMinimap::DrawLegendIcon(i, x, y, scale * rows.mIcon);
        }
    }
    return back;
}

void DrawMapText(f32 scale, f32 left, f32 top)
{
    if (!PortPauseMenu::IsOpen())
    {
        return;
    }
    if (sMapLegendOpen)
    {
        const LegendRows rows = MeasureLegend();
        const f32 textScale = scale * rows.mText;
        for (s32 i = 0; i < rows.mCount; i++)
        {
            const wchar_t* pName = PortMinimap::LegendName(i);
            if (!pName)
            {
                break;
            }
            const f32 y = top + LegendRowY(rows, i) * scale - 5.0f * textScale;
            PortMenu::ScreenText(pName, left + (kMapLegendLeft + 30) * scale, y, textScale, false);
        }
    }
    const wchar_t* pLabel = PortSettings::Translate(L"LEGEND");
    const f32 regular = PortMenu::ScreenText(pLabel, 0, 0, scale, false, false);
    const f32 selected = PortMenu::ScreenText(pLabel, 0, 0, scale, false, false, true);
    const f32 width = regular > selected ? regular : selected;
    const f32 x = left + (kMapLegendButtonLeft + kMapLegendButtonRight) * 0.5f * scale - width / 2;
    const f32 y = top + (kMapButtonsTop + 6) * scale;
    PortMenu::ScreenText(pLabel, x, y, scale, false, true, sMapLegendOpen);
}

bool MapOutsideClick(f32 scale, f32 left, f32 top, f32 x, f32 y)
{
    const f32 canvasX = (x - left) / scale;
    const f32 canvasY = (y - top) / scale;
    if (canvasX >= kMapLegendButtonLeft && canvasX < kMapLegendButtonRight && canvasY >= kMapButtonsTop &&
        canvasY < kMapButtonsBottom)
    {
        ToggleMapLegend();
        return true;
    }
    return SelectPauseTabAt(scale, left, top, x, y);
}

MapKeyResult HandleMapKey(s32 dik)
{
    switch (dik)
    {
        case DIK_ESCAPE:
        case DIK_BACK:
        case DIK_M:
            return kMapKeyBack;
        case DIK_RETURN:
            PortMinimap::ToggleCityWaypoint();
            return kMapKeyAction;
        case DIK_SPACE:
        case DIK_C:
        case DIK_DELETE:
            PortMinimap::CentreCityMap();
            return kMapKeyAction;
        case DIK_PRIOR:
        case DIK_Q:
        case DIK_MINUS:
        case DIK_SUBTRACT:
            PortMinimap::ZoomCityMap(-1);
            return kMapKeyAction;
        case DIK_NEXT:
        case DIK_E:
        case DIK_EQUALS:
        case DIK_ADD:
            PortMinimap::ZoomCityMap(1);
            return kMapKeyAction;
        case DIK_L:
            ToggleMapLegend();
            return kMapKeyAction;
        default:
            // The arrows and WASD move the map while held (PortMinimap); the rest does nothing.
            return kMapKeyNone;
    }
}

} // namespace PortPauseMenuGta2
