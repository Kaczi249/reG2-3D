#include "frontend_page.hpp"
#include "title_bar.hpp"
#include "Frontend.hpp"
#include "options_menu.hpp"
// reG2-3D (turn 1011): MENU STYLE NEW's shell
#include "menu_shell.hpp"
#include "types.hpp"
#include <math.h>
#include <stdio.h>
#include <vector>
#if defined(GTA2_PORT_SDL)
void port_DrawPicture(s32 slot, s32 width, s32 height, const u32* pRgba, const f32* pXyuv, const u32* pColours, s32 count, bool nearest);
void port_DrawPictureVersioned(s32 slot, s32 width, s32 height, const u32* pRgba, u32 version, const f32* pXyuv, const u32* pColours, s32 count, bool nearest);
void port_FrameSize(int* pW, int* pH);
void port_FrameScreenSize(int* pW, int* pH);
void port_FrontendStretch(bool stretched);
#endif

// The game's frontend picture table (Source/Frontend.cpp: TgaInfo / tgaArray): the files its pages draw, so the logo can
// be read from the art that is on the page (the GTA2 badge, the R.I.P. one, the photos behind its corners).
struct TgaInfo
{
    char mTgaName[128];
    s32 mLen;
    s32 mImg;
};
extern TgaInfo tgaArray[25];

#if defined(GTA2_PORT_SDL)
namespace PortFrontend
{
namespace
{
// The logo pad of the frontend's page art, in its 640x480 design (menu.cpp's kGta2Logo*: the pad the settings pages black
// out).
const s32 kPadLeft = 147;
const s32 kPadTop = 53;
const s32 kPadRight = 494;
const s32 kPadBottom = 144;
const s32 kPadW = kPadRight - kPadLeft;
const s32 kPadH = kPadBottom - kPadTop;
// The badge is a stadium filling the pad: its rounded ends of radius 45.5, their centres on y 45.5 into the pad. The mask
// reaches past the outline (47 full, gone by 48) so the stretched copy of the badge leaves nothing showing around the
// badge drawn at its own size.
const f32 kSpineLeft = 45.5f;
const f32 kSpineRight = 301.5f;
const f32 kSpineY = 45.5f;
const f32 kMaskFull = 47.0f;
const f32 kMaskOut = 48.0f;
const s32 kSlot = 16; // port_DrawPicture (gbh_api.cpp)

// The screens whose picture is the whole 640x480 page (Frontend::DrawBackground's single blits): their art and the text
// drawn over it must share the same coordinates, so the page is drawn in its own pixels instead of stretched.
bool SinglePage(s32 screen)
{
    return screen == GameOver_13 || screen == RedBar_16 || screen == BlueBar_14 || screen == Loading_15 ||
           screen == HiScoresDisplay_12 || screen == Credits_17;
}

// reG2-3D (turn 742): the menu pages that draw a title bar: the port's own pages (RedBar_16, the frontend's
// LevelComplete art: its bar is the one every page copies) and the original pages whose art carries a red bar of its
// own — the 2_*.tga pages (a full-width bar at rows 14..33) and the high-score tables (3_Tables.tga's short one at the
// right). Their art's bar is wiped and the one title bar drawn over it, so every page's header is the same.
bool TitleBarPage(s32 screen)
{
    return screen == RedBar_16 || screen == BonusAC_3 || screen == BonusDF_4 || screen == BonusGI_5 || screen == ViewHiScore_6 ||
           screen == PlayArea1_7 || screen == PlayArea2_8 || screen == PlayArea3_9 || screen == EnterPlayerName_10 ||
           screen == ResumeLoadSave_11 || screen == HiScoresDisplay_12;
}

std::vector<u32> sPixels;
s32 sLoadedScreen = -1;
bool sLoadFailed;
u32 sVersion; // moves on with every page's pad, so the picture is uploaded again

u32 Rgba(const u32 rgb, const f32 alpha)
{
    const f32 a = alpha < 0.0f ? 0.0f : (alpha > 1.0f ? 1.0f : alpha);
    return (rgb & 0xFFFFFFu) | (static_cast<u32>(a * 255.0f + 0.5f) << 24);
}

// The badge's own pixels of one picture of the game's frontend art (640x480 or a 278/362x480 tile, 16-bit X1R5G5B5 type-2
// TGA as loading.cpp reads Load00..03): columns [srcLeft, srcRight) of the pad's rows copied into the pad at dstLeft.
bool ReadPadColumns(const char* pName, s32 srcLeft, s32 srcRight, s32 dstLeft)
{
    FILE* pFile = fopen(pName, "rb");
    u8 header[18];
    if (!pFile || fread(header, 1, sizeof(header), pFile) != sizeof(header) || header[2] != 2 || header[16] != 16)
    {
        if (pFile)
        {
            fclose(pFile);
        }
        return false;
    }
    const s32 w = header[12] | header[13] << 8;
    const s32 h = header[14] | header[15] << 8;
    const long pixels = 18 + header[0];
    const bool topDown = (header[17] & 0x20) != 0;
    if (w < srcRight || h < kPadBottom || srcRight <= srcLeft)
    {
        fclose(pFile);
        return false;
    }
    std::vector<u16> row(static_cast<size_t>(w));
    bool ok = true;
    for (s32 y = kPadTop; y < kPadBottom && ok; y++)
    {
        const s32 srcRow = topDown ? y : h - 1 - y;
        if (fseek(pFile, pixels + static_cast<long>(static_cast<size_t>(srcRow) * w * 2), SEEK_SET) != 0 ||
            fread(row.data(), 2, static_cast<size_t>(w), pFile) != static_cast<size_t>(w))
        {
            ok = false;
            break;
        }
        for (s32 x = srcLeft; x < srcRight; x++)
        {
            const u16 p = row[x];
            const u32 r = ((p >> 10) & 31) * 255 / 31;
            const u32 g = ((p >> 5) & 31) * 255 / 31;
            const u32 b = (p & 31) * 255 / 31;
            sPixels[static_cast<size_t>(y - kPadTop) * kPadW + (dstLeft + x - srcLeft)] = r | (g << 8) | (b << 16) | 0xFF000000u;
        }
    }
    fclose(pFile);
    return ok;
}

// The pad of the page on the screen now: the left tile's columns 147..278 and the right tile's 0..216 of rows 53..144
// (Frontend::DrawBackground's two blits), or the one 640x480 picture's own 147..494 (its single blit).
bool LoadPad(Frontend* pFrontend)
{
    const s32 screen = static_cast<s32>(static_cast<u8>(pFrontend->mMenuScreen));
    if (screen == sLoadedScreen)
    {
        return !sLoadFailed;
    }
    sLoadedScreen = screen;
    sLoadFailed = true;
    sPixels.assign(static_cast<size_t>(kPadW) * kPadH, 0);
    u8 index = 0;
    u8 index2 = 0;
    pFrontend->GetTgaIdxsForMenuScreen(static_cast<u8>(screen), &index, &index2);
    const bool single = SinglePage(screen);
    bool ok;
    if (single)
    {
        ok = ReadPadColumns(tgaArray[index].mTgaName, kPadLeft, kPadRight, 0);
    }
    else
    {
        ok = ReadPadColumns(tgaArray[index].mTgaName, kPadLeft, 278, 0) &&
             ReadPadColumns(tgaArray[index2].mTgaName, 0, kPadRight - 278, 278 - kPadLeft);
    }
    if (!ok)
    {
        sPixels.clear();
        return false;
    }
    for (s32 y = 0; y < kPadH; y++)
    {
        for (s32 x = 0; x < kPadW; x++)
        {
            const f32 cx = static_cast<f32>(x) + 0.5f;
            const f32 cy = static_cast<f32>(y) + 0.5f;
            const f32 sx = cx < kSpineLeft ? kSpineLeft : (cx > kSpineRight ? kSpineRight : cx);
            const f32 dx = cx - sx;
            const f32 dy = cy - kSpineY;
            const f32 dist = sqrtf(dx * dx + dy * dy);
            const f32 alpha = dist <= kMaskFull ? 1.0f : (kMaskOut - dist) / (kMaskOut - kMaskFull);
            u32& pixel = sPixels[static_cast<size_t>(y) * kPadW + x];
            pixel = Rgba(pixel, alpha);
        }
    }
    sVersion++;
    sLoadFailed = false;
    return true;
}

// reG2-3D (turn 1011): MENU STYLE NEW on this screen: the settings menu's own page (kModernMenu: the shell is the whole
// page, the art is not drawn), or a page of a photo beside its menu (kModernSplit: the art in its own pixels in the
// middle of the frame, the shell's backdrop beside it). The pages that are one picture stay as they are.
enum ModernKind
{
    kNotModern,
    kModernMenu,
    kModernSplit
};

ModernKind Modern()
{
    if (gFrontend == nullptr || !PortMenuShell::Active())
    {
        return kNotModern;
    }
    if (PortOptionsMenu::ModernPage())
    {
        return kModernMenu;
    }
    return SinglePage(static_cast<s32>(static_cast<u8>(gFrontend->mMenuScreen))) ? kNotModern : kModernSplit;
}

// The art's edges fade into the backdrop over this much of a wide frame's sides.
const f32 kModernEdge = 110.0f;

// A solid rectangle of the design's coordinates.
void Rect(f32 left, f32 top, f32 right, f32 bottom, u32 colour)
{
    const f32 xyuv[24] = {left, top, 0, 0, right, top, 0, 0, right, bottom, 0, 0,
                          left, top, 0, 0, right, bottom, 0, 0, left, bottom, 0, 0};
    const u32 colours[6] = {colour, colour, colour, colour, colour, colour};
    port_DrawPicture(-1, 0, 0, NULL, xyuv, colours, 6, false);
}
} // namespace

void BeforeBackground()
{
    int designW = 0;
    int designH = 0;
    int screenW = 0;
    int screenH = 0;
    port_FrameSize(&designW, &designH);
    port_FrameScreenSize(&screenW, &screenH);
    if (designW <= 0 || designH <= 0 || gFrontend == nullptr)
    {
        return;
    }
    // reG2-3D (turn 1011): MENU STYLE NEW: the shell's backdrop over the whole frame; the art of a page with a photo
    // goes over its middle in its own pixels (never stretched), black fading out beside it (Page).
    if (Modern() != kNotModern)
    {
        port_FrontendStretch(false);
        const f32 sideX = static_cast<f32>(screenW - designW) * 0.5f;
        PortMenuShell::SetFrame(1.0f, 0.0f, 0.0f, -sideX, 0.0f, static_cast<f32>(designW) + sideX, static_cast<f32>(designH));
        PortMenuShell::Backdrop();
        return;
    }
    if (!SinglePage(static_cast<s32>(static_cast<u8>(gFrontend->mMenuScreen))))
    {
        return;
    }
    // The page's own pixels: the art is drawn in the design's coordinates centred in the frame (port_FrontendStretch),
    // the bars a wide frame leaves beside it black.
    port_FrontendStretch(false);
    const f32 pageX = static_cast<f32>(screenW - designW) * 0.5f;
    if (pageX > 0.5f)
    {
        Rect(-pageX, 0.0f, static_cast<f32>(designW) + pageX, static_cast<f32>(designH), 0xFF000000u);
    }
}

bool SkipsBackground()
{
    return Modern() == kModernMenu;
}

void Highlight(f32 left, f32 top, f32 right, f32 bottom)
{
    if (Modern() == kModernSplit)
    {
        PortMenuShell::SelectedRow(left, top, right, bottom, true);
    }
}

void Page()
{
    int designW = 0;
    int designH = 0;
    int screenW = 0;
    int screenH = 0;
    port_FrameSize(&designW, &designH);
    port_FrameScreenSize(&screenW, &screenH);
    // reG2-3D (turn 1011): MENU STYLE NEW: the settings menu's page is the shell's alone; a page with a photo has its
    // art in its own pixels, the black of its edges fading into the backdrop on a wide frame, and the one title bar.
    const ModernKind modern = designW > 0 && designH > 0 ? Modern() : kNotModern;
    if (modern == kModernMenu)
    {
        port_FrontendStretch(false);
        return;
    }
    if (modern == kModernSplit)
    {
        const f32 sideX = static_cast<f32>(screenW - designW) * 0.5f;
        if (sideX > 0.5f)
        {
            const f32 edge = sideX < kModernEdge ? sideX : kModernEdge;
            PortMenuShell::Fade(static_cast<f32>(designW), 0.0f, static_cast<f32>(designW) + edge, static_cast<f32>(designH), 0x000000, 1.0f,
                                0.0f, false);
            PortMenuShell::Fade(-edge, 0.0f, 0.0f, static_cast<f32>(designH), 0x000000, 0.0f, 1.0f, false);
        }
    }
    else if (designW > 0 && designH > 0 && gFrontend != nullptr &&
        SinglePage(static_cast<s32>(static_cast<u8>(gFrontend->mMenuScreen))))
    {
        // The whole page is the art, drawn in its own pixels: only the settings pages' logo pad is blacked (the art's
        // logo is not their title bar), at the page's own coordinates.
        if (PortOptionsMenu::HidesLogo())
        {
            Rect(kPadLeft, kPadTop, kPadRight, kPadBottom, 0xFF000000u);
        }
    }
    else if (designW > 0 && designH > 0 && screenW > designW)
    {
        // The art is drawn across the frame (s times its design width): its logo pad is s times as wide on the screen.
        const f32 s = static_cast<f32>(screenW) / static_cast<f32>(designW);
        if (PortOptionsMenu::HidesLogo())
        {
            // The settings pages have no room for the logo: black over the whole stretched pad (the art is black there) —
            // a pixel past it on the left, where the stretched badge's tip is sampled across the pad's first column.
            Rect(kPadLeft - 1.0f, kPadTop, kPadRight, kPadBottom, 0xFF000000u);
        }
        else if (LoadPad(gFrontend))
        {
            // Right of the badge's own pixels lies the black panel (the stretched art's black around its logo): blacked,
            // nothing of the stretched badge is left.
            Rect(kPadLeft + kSpineRight / s, kPadTop, kPadRight, kPadBottom, 0xFF000000u);
            // The badge in its own pixels, its left edge on the stretched pad's; the mask outside it lets the stretched
            // art's photo through at its rounded corners.
            const f32 x0 = static_cast<f32>(kPadLeft);
            const f32 x1 = x0 + static_cast<f32>(kPadW) / s;
            const f32 y0 = static_cast<f32>(kPadTop);
            const f32 y1 = static_cast<f32>(kPadBottom);
            const f32 xyuv[24] = {x0, y0, 0, 0, x1, y0, 1, 0, x1, y1, 1, 1,
                                  x0, y0, 0, 0, x1, y1, 1, 1, x0, y1, 0, 1};
            const u32 white = 0xFFFFFFFFu;
            const u32 colours[6] = {white, white, white, white, white, white};
            port_DrawPictureVersioned(kSlot, kPadW, kPadH, sPixels.data(), sVersion, xyuv, colours, 6, false);
        }
    }
    if (designW > 0 && designH > 0 && gFrontend != nullptr &&
        TitleBarPage(static_cast<s32>(static_cast<u8>(gFrontend->mMenuScreen))))
    {
        // reG2-3D (turn 763): the header: the black band across the frame's top (the split pages' stretched art carries its
        // own bar there) and the one red bar, from its rounded left cap (a margin that grows with the frame) to the right
        // edge of the screen. In the page mapping, where the logical frame spans -pageX..designW+pageX.
        port_FrontendStretch(false);
        const f32 pageX = static_cast<f32>(screenW - designW) * 0.5f;
        const f32 frameLeft = -pageX;
        const f32 frameRight = static_cast<f32>(designW) + pageX;
        const f32 frameWidth = static_cast<f32>(screenW);
        Rect(frameLeft, 0.0f, frameRight, PortTitleBar::kBandBottom, 0xFF000000u);
        for (s32 y = static_cast<s32>(PortTitleBar::kTop); y < static_cast<s32>(PortTitleBar::kBottom); y++)
        {
            Rect(PortTitleBar::LeftAt(static_cast<f32>(y), frameLeft, frameWidth), static_cast<f32>(y), frameRight,
                 static_cast<f32>(y + 1), PortTitleBar::kRgba);
        }
    }
    if (designW > 0 && designH > 0)
    {
        // The page's own drawings (text, figures, the menus' panels) in the design's pixels, centred in the frame.
        port_FrontendStretch(false);
    }
}
} // namespace PortFrontend

#else
namespace PortFrontend
{
bool SkipsBackground()
{
    return false;
}

void Page()
{
}

void Highlight(f32, f32, f32, f32)
{
}
} // namespace PortFrontend
#endif
