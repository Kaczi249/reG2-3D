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
const f32 kPauseTabRowY = 424;
const f32 kPauseTabRowStep = 22;
// reG2-3D (docs-3d/UPSTREAM-3D.md): the grid packs the tabs close: each column as wide as its widest label plus a pad,
// a small gap between the columns, the block centred in the strip left of the hints. A hit box starts a little above
// the letters.
const f32 kPauseTabPad = 4;
const f32 kPauseTabGap = 12;
const f32 kPauseTabHitSlack = 3;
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
    f32 mLeft;
    f32 mRight;
    f32 mY;
};

// The packed tab grid: each column's box relative to the block's left, and where the block starts in the canvas.
struct TabGrid
{
    f32 mColumnLeft[kPauseTabColumns];
    f32 mColumnRight[kPauseTabColumns];
    f32 mLeft;
    f32 mWidth;
};

TabGrid sTabGrid;
bool sTabGridMeasured; // only with the frontend's style, whose fonts the labels are measured in

// The labels' widths in canvas units, each column the widest of its two rows as the menu draws them (the selected
// font is wider). Needs the frontend's style, so it is kept from the last frame the tabs were drawn.
TabGrid MeasureTabs()
{
    f32 widest[kPauseTabColumns] = {};
    for (s32 i = 0; i < GTA2_COUNTOF_S(kPauseTabNames); i++)
    {
        const wchar_t* label = PortSettings::Translate(kPauseTabNames[i]);
        const f32 regular = PortMenu::ScreenText(label, 0, 0, 1.0f, false, false);
        const f32 selected = PortMenu::ScreenText(label, 0, 0, 1.0f, false, false, true);
        const s32 column = i % kPauseTabColumns;
        widest[column] = fmaxf(widest[column], fmaxf(regular, selected));
    }
    TabGrid grid = {};
    f32 width = 0.0f;
    for (s32 c = 0; c < kPauseTabColumns; c++)
    {
        grid.mColumnLeft[c] = width;
        grid.mColumnRight[c] = width + widest[c] + 2 * kPauseTabPad;
        width = grid.mColumnRight[c] + (c + 1 < kPauseTabColumns ? kPauseTabGap : 0.0f);
    }
    grid.mWidth = width;
    grid.mLeft = kPauseTabsLeft + fmaxf(0.0f, (kPauseTabsWidth - width) / 2);
    return grid;
}

TabCell TabCellAt(const TabGrid& grid, s32 index)
{
    const s32 column = index % kPauseTabColumns;
    return {grid.mLeft + grid.mColumnLeft[column], grid.mLeft + grid.mColumnRight[column],
            kPauseTabRowY + (index / kPauseTabColumns) * kPauseTabRowStep};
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

    sTabGrid = MeasureTabs();
    sTabGridMeasured = true;
    for (s32 i = 0; i < GTA2_COUNTOF_S(kPauseTabNames); i++)
    {
        const wchar_t* label = PortSettings::Translate(kPauseTabNames[i]);
        const f32 textScale = scale;
        const f32 regularWidth = PortMenu::ScreenText(label, 0, 0, textScale, false, false);
        const f32 selectedWidth = PortMenu::ScreenText(label, 0, 0, textScale, false, false, true);
        const f32 textWidth = regularWidth > selectedWidth ? regularWidth : selectedWidth;
        const TabCell cell = TabCellAt(sTabGrid, i);
        const f32 x = left + (cell.mLeft + cell.mRight) * 0.5f * scale - textWidth / 2;
        const f32 y = top + cell.mY * scale;
        PortMenu::ScreenText(label, x, y, textScale, false, true, i == selected);
    }
    PortMenu::DrawPauseHints(scale, left, top);
}

s32 PauseTabAt(f32 x, f32 y)
{
    // Measured while drawing the frontend's fonts; before the first frame, as the menu's own would be.
    const TabGrid grid = sTabGridMeasured ? sTabGrid : MeasureTabs();
    for (s32 row = 0; row < kPauseTabRows; row++)
    {
        const f32 top = kPauseTabRowY + row * kPauseTabRowStep - kPauseTabHitSlack;
        if (y < top || y >= top + kPauseTabRowStep)
        {
            continue;
        }
        for (s32 column = 0; column < kPauseTabColumns; column++)
        {
            // The hit box reaches half the gap to its neighbour: no dead strip between two labels.
            const f32 left = grid.mLeft + grid.mColumnLeft[column] - (column ? kPauseTabGap / 2 : 0.0f);
            const f32 right = grid.mLeft + grid.mColumnRight[column] + (column + 1 < kPauseTabColumns ? kPauseTabGap / 2 : 0.0f);
            if (x >= left && x < right)
            {
                return row * kPauseTabColumns + column;
            }
        }
    }
    return -1;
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

bool LegendButtonAt(f32 canvasX, f32 canvasY)
{
    return canvasX >= kMapLegendButtonLeft && canvasX < kMapLegendButtonRight && canvasY >= kMapButtonsTop &&
           canvasY < kMapButtonsBottom;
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
