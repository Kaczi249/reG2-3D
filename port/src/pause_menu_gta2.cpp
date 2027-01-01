#include "pause_menu_gta2.hpp"
#include "title_bar.hpp"
#include "Draw.hpp"
#include "gbh_graphics.hpp"
#include "menu.hpp"
#include "menu_shell.hpp"
#include "minimap.hpp"
#include "pause_menu.hpp"
#include "png.hpp"
#include "settings.hpp"
#include <dinput.h>
#include <math.h>
#include <stdio.h>
#if defined(GTA2_PORT_SDL)
#include <vector>

void port_DrawPicture(s32 slot, s32 width, s32 height, const u32* pRgba, const f32* pXyuv, const u32* pColours, s32 count, bool nearest);
#endif

namespace PortPauseMenuGta2
{
namespace
{
const wchar_t* const kPauseTabNames[] = {L"LOAD", L"BRIEF", L"MAP", L"STATS", L"OPTIONS", L"GAME"};
const f32 kPauseTabsMargin = 10;
const s32 kPauseTabColumns = 3;
const s32 kPauseTabRows = 2;
const f32 kPauseTabRowY = 392;
const f32 kPauseTabRowStep = 22;
// reG2-3D (docs-3d/UPSTREAM-3D.md): the grid packs the tabs close: each column as wide as its widest label plus a pad,
// a small gap between the columns, the block centred on the screen. A hit box starts a little above the letters.
const f32 kPauseTabPad = 4;
const f32 kPauseTabGap = 12;
const f32 kPauseTabHitSlack = 3;
static_assert(GTA2_COUNTOF_S(kPauseTabNames) == kPauseTabColumns * kPauseTabRows, "the pause tabs fill their grid");

#if defined(GTA2_PORT_SDL)
// reG2-3D (docs-3d/UPSTREAM-3D.md): the GTA2 logo in the pause screen's top right corner: the frontend's own art,
// cut out of its LevelComplete.tga background where menu.cpp keys the logo pad on (kGta2Logo* there). Slots 0..6 of
// port_DrawPicture belong to the welcome screen, the prompt pictures and the touch controls.
const s32 kLogoSlot = 7;
const s32 kLogoSourceLeft = 147;
const s32 kLogoSourceTop = 53;
const s32 kLogoSourceRight = 494;
const s32 kLogoSourceBottom = 144;
const f32 kLogoWidth = 84;    // canvas units; the right edge on the hints' right edge (630)
const f32 kLogoRight = 630;
const f32 kLogoMiddleY = 30.5f; // the header line's ink middle, canvas units from the top of the screen
std::vector<u32> sLogoPixels;
s32 sLogoW;
s32 sLogoH;
bool sLogoTried;

// The game's own 640x480 16-bit (X1R5G5B5) type-2 TGA; its black keys out so the logo sits on the pause backdrop.
// Missing or unreadable: no logo, the rest of the page as before.
bool LoadLogo()
{
    if (!sLogoTried)
    {
        sLogoTried = true;
        FILE* pFile = fopen("data\\frontend\\LevelComplete.tga", "rb");
        u8 header[18];
        if (pFile && fread(header, 1, sizeof(header), pFile) == sizeof(header) && header[2] == 2 && header[16] == 16)
        {
            const s32 w = header[12] | header[13] << 8;
            const s32 h = header[14] | header[15] << 8;
            const long pixels = 18 + header[0];
            const bool topDown = (header[17] & 0x20) != 0;
            const s32 cropW = kLogoSourceRight - kLogoSourceLeft;
            const s32 cropH = kLogoSourceBottom - kLogoSourceTop;
            if (w >= kLogoSourceRight && h >= kLogoSourceBottom)
            {
                std::vector<u16> row(static_cast<size_t>(w));
                sLogoPixels.assign(static_cast<size_t>(cropW) * cropH, 0);
                for (s32 y = kLogoSourceTop; y < kLogoSourceBottom; y++)
                {
                    const s32 srcRow = topDown ? y : h - 1 - y;
                    if (fseek(pFile, pixels + static_cast<long>(static_cast<size_t>(srcRow) * w * 2), SEEK_SET) != 0 ||
                        fread(row.data(), 2, static_cast<size_t>(w), pFile) != static_cast<size_t>(w))
                    {
                        sLogoPixels.clear();
                        break;
                    }
                    for (s32 x = kLogoSourceLeft; x < kLogoSourceRight; x++)
                    {
                        const u16 p = row[x];
                        if (!p)
                        {
                            continue;
                        }
                        const u32 r = ((p >> 10) & 31) * 255 / 31;
                        const u32 g = ((p >> 5) & 31) * 255 / 31;
                        const u32 b = (p & 31) * 255 / 31;
                        sLogoPixels[static_cast<size_t>(y - kLogoSourceTop) * cropW + (x - kLogoSourceLeft)] =
                            r | (g << 8) | (b << 16) | 0xFF000000u;
                    }
                }
                if (!sLogoPixels.empty())
                {
                    sLogoW = cropW;
                    sLogoH = cropH;
                }
            }
        }
        if (pFile)
        {
            fclose(pFile);
        }
    }
    return sLogoW > 0 && !sLogoPixels.empty();
}

// menuTop is the pause canvas' top (10 units down from the screen's); the logo sits in the header's line.
void DrawLogo(f32 scale, f32 left, f32 menuTop)
{
    if (!PortMenu::PauseTabsActive() || !LoadLogo())
    {
        return;
    }
    const f32 height = kLogoWidth * static_cast<f32>(sLogoH) / static_cast<f32>(sLogoW);
    const f32 x0 = left + (kLogoRight - kLogoWidth) * scale;
    const f32 y0 = menuTop - 10.0f * scale + (kLogoMiddleY - height * 0.5f) * scale;
    const f32 x1 = x0 + kLogoWidth * scale;
    const f32 y1 = y0 + height * scale;
    const f32 xyuv[24] = {x0, y0, 0, 0, x1, y0, 1, 0, x1, y1, 1, 1, x0, y0, 0, 0, x1, y1, 1, 1, x0, y1, 0, 1};
    const u32 white = 0xFFFFFFFFu;
    const u32 colours[6] = {white, white, white, white, white, white};
    port_DrawPicture(kLogoSlot, sLogoW, sLogoH, sLogoPixels.data(), xyuv, colours, 6, false);
}

// The pause screen's backdrop art, filling the screen (aspect preserved, the overflow cropped) and darkened to a
// fifth so it reads only as a faint backdrop under the menu.
const s32 kBackdropSlot = 8;
const u32 kBackdropShade = 0xFF303030u;
const unsigned char kBackdropPng[] = {
#embed "../resources/pause_backdrop.png"
};
std::vector<u32> sBackdropPixels;
s32 sBackdropW;
s32 sBackdropH;
bool sBackdropTried;

bool LoadBackdrop()
{
    if (!sBackdropTried)
    {
        sBackdropTried = true;
        if (!PortPng::Decode(kBackdropPng, sizeof(kBackdropPng), &sBackdropPixels, &sBackdropW, &sBackdropH))
        {
            sBackdropPixels.clear();
            sBackdropW = 0;
            sBackdropH = 0;
        }
    }
    return sBackdropW > 0 && sBackdropH > 0 && !sBackdropPixels.empty();
}

void DrawBackdrop(f32 width, f32 height)
{
    if (!LoadBackdrop())
    {
        return;
    }
    const f32 cover = fmaxf(width / static_cast<f32>(sBackdropW), height / static_cast<f32>(sBackdropH));
    const f32 drawW = sBackdropW * cover;
    const f32 drawH = sBackdropH * cover;
    const f32 x0 = (width - drawW) * 0.5f;
    const f32 y0 = (height - drawH) * 0.5f;
    const f32 x1 = x0 + drawW;
    const f32 y1 = y0 + drawH;
    const f32 xyuv[24] = {x0, y0, 0, 0, x1, y0, 1, 0, x1, y1, 1, 1, x0, y0, 0, 0, x1, y1, 1, 1, x0, y1, 0, 1};
    const u32 colours[6] = {kBackdropShade, kBackdropShade, kBackdropShade,
                            kBackdropShade, kBackdropShade, kBackdropShade};
    port_DrawPicture(kBackdropSlot, sBackdropW, sBackdropH, sBackdropPixels.data(), xyuv, colours, 6, false);
}
#endif

// reG2-3D (docs-3d/UPSTREAM-3D.md): the MAP page's layout in the 640x480 pause canvas: the map area above the controls
// row, the LEGEND button beside the map's own buttons, and the legend drawn while its button is on as a translucent
// panel over the map (two columns of icon and name, as GTA San Andreas' map legend).
// reG2-3D (turn 1011): variables since MENU STYLE NEW places the map under its tab row (SetMapLayout); these are the
// pause menu's own values, which CLASSIC keeps.
f32 kMapPageLeft = 20;
f32 kMapPageRight = 620;
f32 kMapPageTop = 34;
f32 kMapPageBottom = 360;
f32 kMapButtonsTop = 366;
f32 kMapButtonsBottom = 392;
const f32 kMapButtonWidth = 30;
f32 kMapLegendButtonLeft = 120;
f32 kMapLegendButtonRight = 210;
const f32 kMapFrameThickness = 2;
const s32 kMapFrameColour = 0xFFC0C0C0; // light grey frame round the whole map area (opaque ARGB)
// The legend panel: kept inside the map area, two columns fitted to the longest name and the row count.
const s32 kLegendColumns = 2;
const f32 kLegendMargin = 16;
const f32 kLegendPadX = 16;
const f32 kLegendPadY = 14;
const f32 kLegendIconBox = 21;
const f32 kLegendIconGap = 5;
const f32 kLegendColGap = 24;
const f32 kLegendRowStep = 21;
const f32 kLegendTitleScale = 1.15f;
const f32 kLegendTitleGap = 10;
const f32 kLegendMaxText = 0.88f;
const f32 kLegendMinText = 0.35f;
const f32 kLegendShade = 0.74f;
bool sMapLegendOpen;
f32 sLegendPanel[4]; // the last panel drawn, canvas units from the canvas' top left
bool sLegendPanelValid;

struct LegendLayout
{
    s32 mCount;
    s32 mColumns;
    s32 mPerColumn;
    f32 mPanel[4];
    f32 mColumn[2]; // each column's icon box left
    f32 mIconBox;
    f32 mIconGap;
    f32 mRowStep;
    f32 mTitleY;
    f32 mRowsTop;
    f32 mText;
    f32 mTitle;
};

// Measured in the frontend's menu font, so call it where that style is active (DrawMapText).
LegendLayout MeasureLegend()
{
    s32 count = 0;
    while (PortMinimap::LegendName(count))
    {
        count++;
    }
    const s32 columns = count > 1 ? kLegendColumns : 1;
    const s32 perColumn = count > 0 ? (count + columns - 1) / columns : 0;
    f32 widest[kLegendColumns] = {};
    for (s32 i = 0; i < count; i++)
    {
        const s32 column = i / perColumn;
        widest[column] = fmaxf(widest[column], PortMenu::ScreenText(PortMinimap::LegendName(i), 0, 0, 1.0f, false, false));
    }
    f32 columnUnits = 0.0f;
    for (s32 c = 0; c < columns; c++)
    {
        columnUnits += kLegendIconBox + kLegendIconGap + widest[c];
    }
    const f32 fitW = kMapPageRight - kMapPageLeft - 2 * kLegendMargin - 2 * kLegendPadX - (columns - 1) * kLegendColGap;
    const f32 fitH = kMapPageBottom - kMapPageTop - 2 * kLegendMargin - 2 * kLegendPadY - 16.0f * kLegendTitleScale - kLegendTitleGap;
    f32 text = kLegendMaxText;
    if (columnUnits > 0 && columnUnits * text > fitW)
    {
        text = fitW / columnUnits;
    }
    if (perColumn > 0 && perColumn * kLegendRowStep * text > fitH)
    {
        text = fitH / (perColumn * kLegendRowStep);
    }
    text = fmaxf(text, kLegendMinText);

    LegendLayout layout = {};
    layout.mCount = count;
    layout.mColumns = columns;
    layout.mPerColumn = perColumn;
    layout.mText = text;
    layout.mIconBox = kLegendIconBox * text;
    layout.mIconGap = kLegendIconGap * text;
    layout.mRowStep = kLegendRowStep * text;
    layout.mTitle = kLegendTitleScale;
    const f32 titleH = 16.0f * kLegendTitleScale;
    const f32 titleW = PortMenu::ScreenText(L"LEGEND", 0, 0, 1.0f, false, false) * kLegendTitleScale;
    const f32 width = fmaxf(columnUnits * text + (columns - 1) * kLegendColGap + 2 * kLegendPadX, titleW + 2 * kLegendPadX);
    const f32 height = titleH + kLegendTitleGap + perColumn * layout.mRowStep + 2 * kLegendPadY;
    const f32 x = (kMapPageLeft + kMapPageRight) * 0.5f - width * 0.5f;
    const f32 y = (kMapPageTop + kMapPageBottom) * 0.5f - height * 0.5f;
    layout.mPanel[0] = x;
    layout.mPanel[1] = y;
    layout.mPanel[2] = x + width;
    layout.mPanel[3] = y + height;
    layout.mTitleY = y + kLegendPadY;
    layout.mRowsTop = layout.mTitleY + titleH + kLegendTitleGap;
    f32 columnX = x + kLegendPadX;
    for (s32 c = 0; c < columns; c++)
    {
        layout.mColumn[c] = columnX;
        columnX += (kLegendIconBox + kLegendIconGap + widest[c]) * text + kLegendColGap;
    }
    return layout;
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
    grid.mLeft = (640.0f - width) * 0.5f;
    if (grid.mLeft < kPauseTabsMargin)
    {
        grid.mLeft = kPauseTabsMargin;
    }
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

// reG2-3D (turn 1011): the map page's place in the canvas: the pause menu's own (modern false) or under MENU STYLE
// NEW's header and tab row, down to its footer.
void SetMapLayout(bool modern)
{
    kMapPageLeft = modern ? PortMenuShell::Left() : 20.0f;
    kMapLegendButtonLeft = modern ? kMapPageLeft + 96.0f : 120.0f;
    kMapLegendButtonRight = kMapLegendButtonLeft + 90.0f;
    kMapPageRight = modern ? PortMenuShell::Right() : 620.0f;
    kMapPageTop = modern ? PortMenuShell::kContentTopTabs : 34.0f;
    kMapPageBottom = modern ? 398.0f : 360.0f;
    kMapButtonsTop = modern ? 404.0f : 366.0f;
    kMapButtonsBottom = modern ? 430.0f : 392.0f;
}

// reG2-3D (turn 1011): the logo's and the backdrop's pixels for the menu shell (menu_shell.cpp), which draws them in
// the frontend too; the picture slots are the ones used here, the pixels being the same.
bool LogoPicture(const u32** ppPixels, s32* pWidth, s32* pHeight, s32* pSlot)
{
#if defined(GTA2_PORT_SDL)
    if (LoadLogo())
    {
        *ppPixels = sLogoPixels.data();
        *pWidth = sLogoW;
        *pHeight = sLogoH;
        *pSlot = kLogoSlot;
        return true;
    }
#endif
    return false;
}

bool BackdropPicture(const u32** ppPixels, s32* pWidth, s32* pHeight, s32* pSlot)
{
#if defined(GTA2_PORT_SDL)
    if (LoadBackdrop())
    {
        *ppPixels = sBackdropPixels.data();
        *pWidth = sBackdropW;
        *pHeight = sBackdropH;
        *pSlot = kBackdropSlot;
        return true;
    }
#endif
    return false;
}

void DrawFullscreenBackdrop(f32 scale, f32 left, f32 top)
{
    const f32 width = left * 2 + 640 * scale;
    const f32 height = top * 2 + 480 * scale;
    if (width <= 0 || height <= 0)
    {
        return;
    }

    Rect(0, 0, width, height, 0x070707);
#if defined(GTA2_PORT_SDL)
    DrawBackdrop(width, height);
#endif
}

void DrawPageHeader(f32 scale, f32 left, f32 top, const wchar_t* title)
{
    if (!PortPauseMenu::IsOpen() || !title)
    {
        return;
    }

    // reG2-3D (turn 770): the pause pages carry no title bar — the red bar is the frontend's header only (the pause menu
    // keeps the backdrop, the page's title and the GTA2 logo). The title sits where the bar's text was, the pause canvas'
    // top being 10 design rows under the screen's 480-tall box (pause_menu.cpp's menuTop) — taken off here.
    const f32 boxTop = top - 10.0f * scale;
    PortMenu::DrawPageTitle(title, left + PortTitleBar::kTitleX * scale, boxTop + PortTitleBar::kTitleY * scale, scale);
#if defined(GTA2_PORT_SDL)
    DrawLogo(scale, left, top);
#endif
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

// reG2-3D (docs-3d/PLAN-GTA2-FRONTEND-FIX.md): the plugin's slow colour pulse on the selection — the row's accent
// and top rule breathe between 62 % and 100 % brightness instead of holding one shade.
s32 PulseColour(s32 colour, f32 seconds)
{
    const f32 k = 0.62f + 0.38f * (0.5f - 0.5f * cosf(seconds * 6.2831853f * 1.3f));
    const s32 r = static_cast<s32>(((colour >> 16) & 0xFF) * k);
    const s32 g = static_cast<s32>(((colour >> 8) & 0xFF) * k);
    const s32 b = static_cast<s32>((colour & 0xFF) * k);
    return (r << 16) | (g << 8) | b;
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
    const f32 seconds = static_cast<f32>(timeGetTime() % 100000) / 1000.0f;
    Rect(screenLeft, screenTop, screenRight, screenBottom, 0x241011);
    Rect(screenLeft, screenTop, screenLeft + 3 * scale, screenBottom, PulseColour(0xB72323, seconds));
    Rect(screenLeft + 3 * scale, screenTop, screenRight, screenTop + scale, PulseColour(0x70552C, seconds));
}

// reG2-3D (docs-3d/UPSTREAM-3D.md): the MAP page's state: the legend opens under its own button and closes with it.
void ResetMapPage()
{
    sMapLegendOpen = false;
    sLegendPanelValid = false;
}

bool MapLegendOpen()
{
    return sMapLegendOpen;
}

void ToggleMapLegend()
{
    sMapLegendOpen = !sMapLegendOpen;
    if (!sMapLegendOpen)
    {
        sLegendPanelValid = false;
    }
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
    const f32 mapRight = left + kMapPageRight * scale;
    const f32 mapBottom = top + kMapPageBottom * scale;
    // The legend panel covers part of the map: the mouse does not move the map or set the waypoint under it.
    if (sMapLegendOpen && sLegendPanelValid)
    {
        PortMinimap::SetCityMapPanel(left + sLegendPanel[0] * scale, top + sLegendPanel[1] * scale,
                                     left + sLegendPanel[2] * scale, top + sLegendPanel[3] * scale);
    }
    else
    {
        PortMinimap::SetCityMapPanel(0, 0, 0, 0);
    }
    // The map's own three buttons (zoom in, zoom out, back to the player) in the row under the map.
    const f32 buttons[4] = {left + kMapPageLeft * scale, top + kMapButtonsTop * scale,
                            left + (kMapPageLeft + 3 * kMapButtonWidth) * scale, top + kMapButtonsBottom * scale};
    const bool back = PortMinimap::DrawCityBase(mapLeft, mapTop, mapRight, mapBottom, scale * 1.5f, buttons);
    PortMinimap::DrawCityMarkers();
    const f32 frame = kMapFrameThickness * scale;
    Rect(mapLeft, mapTop, mapRight, mapTop + frame, kMapFrameColour);
    Rect(mapLeft, mapBottom - frame, mapRight, mapBottom, kMapFrameColour);
    Rect(mapLeft, mapTop + frame, mapLeft + frame, mapBottom - frame, kMapFrameColour);
    Rect(mapRight - frame, mapTop + frame, mapRight, mapBottom - frame, kMapFrameColour);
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
        const LegendLayout layout = MeasureLegend();
        if (layout.mCount > 0)
        {
            for (s32 k = 0; k < 4; k++)
            {
                sLegendPanel[k] = layout.mPanel[k];
            }
            sLegendPanelValid = true;
            PortMinimap::DrawShadeAlpha(left + layout.mPanel[0] * scale, top + layout.mPanel[1] * scale,
                                        left + layout.mPanel[2] * scale, top + layout.mPanel[3] * scale, kLegendShade);
            PortMenu::ScreenText(L"LEGEND", left + (layout.mPanel[0] + kLegendPadX) * scale, top + layout.mTitleY * scale,
                                 scale * layout.mTitle, false);
            const f32 textScale = scale * layout.mText;
            for (s32 i = 0; i < layout.mCount; i++)
            {
                const wchar_t* pName = PortMinimap::LegendName(i);
                if (!pName)
                {
                    break;
                }
                const s32 column = i / layout.mPerColumn, row = i % layout.mPerColumn;
                const f32 columnLeft = layout.mColumn[column];
                const f32 rowCentre = layout.mRowsTop + (row + 0.5f) * layout.mRowStep;
                PortMinimap::DrawLegendIcon(i, left + (columnLeft + layout.mIconBox * 0.5f) * scale,
                                            top + rowCentre * scale, scale * 1.4375f * layout.mText);
                PortMenu::ScreenText(pName, left + (columnLeft + layout.mIconBox + layout.mIconGap) * scale,
                                     top + rowCentre * scale - 5.0f * textScale, textScale, false);
            }
        }
        else
        {
            sLegendPanelValid = false;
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
