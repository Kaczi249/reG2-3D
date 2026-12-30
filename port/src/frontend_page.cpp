#include "frontend_page.hpp"
#include "title_bar.hpp"
#include "Frontend.hpp"
#include "options_menu.hpp"
// reG2-3D (turn 1011): MENU STYLE NEW's shell
#include "menu_shell.hpp"
// reG2-3D (turn 1012): MENU STYLE NEW's main menu pages (menu_front.inl)
#include "menu.hpp"
#include "settings.hpp"
#include "../vr/xr_session.hpp" // reG2-3D (PLAN-VR)
#include "gbh_graphics.hpp"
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

// reG2-3D (turn 1011, 1012): MENU STYLE NEW on this screen: the settings menu's own page (kModernMenu) or one of the
// main menu's pages the port draws (kModernFront: the start page, PLAY, the high scores). Either way the frontend's art
// is not drawn: the page is black, with the screen's photo in its own pixels on the left (never stretched, never the
// pause menu's backdrop). The screens that are one picture (results, credits, loading) stay as they are.
enum ModernKind
{
    kNotModern,
    kModernMenu,
    kModernFront,
    kModernCredits // reG2-3D (turn 1014): the credits: the original scrolls the text, the page around it is the port's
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
    if (PortMenu::FrontPage(gFrontend))
    {
        return kModernFront;
    }
    return gFrontend->mCurrentPageIdx == MENUPAGE_CREDITS && gFrontend->mState == FrontendState::Menu_Navigation_1 ? kModernCredits
                                                                                                                    : kNotModern;
}

// reG2-3D (turn 1014): the credits' art (Credits.tga, tgaArray 22): a photo down each side (120 wide) and the logo
// between them. The photos stand at the frame's edges, their inner edges faded; the text scrolls up the middle.
const u8 kCreditsPicture = 22;
const f32 kCreditsPhoto = 120.0f;
const f32 kCreditsFade = 34.0f;
// The scrolling text is covered above this line (the logo's room) and fades out over the last lines of the page.
const f32 kCreditsTop = 150.0f;

// The photo is the left tile of the frontend's art, 278 of the page's 640 wide; behind the settings menu only its
// part left of the art's logo.
const f32 kPhotoWidth = 278.0f;
const f32 kPhotoWidthDim = static_cast<f32>(kPadLeft);
// Its right edge fades into the page's black over this much.
const f32 kPhotoFade = 56.0f;

// The art's Rockstar logo (the foot of the right tile, where the menu's column and footer are now), taken out of it
// to stand small in the frame's upper right corner. Its box in the tile's own pixels (362 wide). The
// DMA logo is part of the photos and stays where the art has it.
const s32 kRockstarLeft = 280;
const s32 kRockstarTop = 402;
const s32 kRockstarW = 66;
const s32 kRockstarH = 64;
const s32 kLogosSlot = 17;
// On the page: this high, its top here, its right end on the frame's margin.
const f32 kLogosHeight = 30.0f;
const f32 kLogosTop = 9.0f;

// The DMA logo is in the foot of the photos; the results pages have no photo and get it from their own picture
// (LevelComplete.tga, the same in PlayerDead.tga), small, in the footer's left end.
const s32 kDmaPicture = 17;
const s32 kDmaLeft = 17;
const s32 kDmaTop = 410;
const s32 kDmaW = 48;
const s32 kDmaH = 56;
const s32 kDmaSlot = 18;
const f32 kDmaTopOnPage = 443.0f;

std::vector<u32> sLogos;
std::vector<u32> sDma;
bool sLogosTried;

// A box of one of the art's pictures (16-bit type-2 TGA, as ReadPadColumns) as opaque RGBA rows.
bool ReadBox(const char* pName, s32 left, s32 top, s32 width, s32 height, std::vector<u32>* pOut)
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
    bool ok = left >= 0 && top >= 0 && left + width <= w && top + height <= h;
    std::vector<u16> row(static_cast<size_t>(w > 0 ? w : 1));
    pOut->assign(static_cast<size_t>(width) * height, 0);
    for (s32 y = 0; y < height && ok; y++)
    {
        const s32 srcRow = topDown ? top + y : h - 1 - (top + y);
        ok = fseek(pFile, pixels + static_cast<long>(static_cast<size_t>(srcRow) * w * 2), SEEK_SET) == 0 &&
             fread(row.data(), 2, static_cast<size_t>(w), pFile) == static_cast<size_t>(w);
        for (s32 x = 0; x < width && ok; x++)
        {
            const u16 p = row[left + x];
            const u32 r = ((p >> 10) & 31) * 255 / 31;
            const u32 g = ((p >> 5) & 31) * 255 / 31;
            const u32 b = (p & 31) * 255 / 31;
            (*pOut)[static_cast<size_t>(y) * width + x] = r | (g << 8) | (b << 16) | 0xFF000000u;
        }
    }
    fclose(pFile);
    return ok;
}

// The Rockstar logo's pixels, from the start page's right tile (1.tga).
bool LoadLogos()
{
    if (!sLogosTried)
    {
        sLogosTried = true;
        if (!ReadBox(tgaArray[0].mTgaName, kRockstarLeft, kRockstarTop, kRockstarW, kRockstarH, &sLogos))
        {
            sLogos.clear();
        }
        if (!ReadBox(tgaArray[kDmaPicture].mTgaName, kDmaLeft, kDmaTop, kDmaW, kDmaH, &sDma))
        {
            sDma.clear();
        }
    }
    return !sLogos.empty();
}

// A picture of a slot between two corners of the page.
void Picture(s32 slot, s32 width, s32 height, const u32* pPixels, u32 version, f32 x0, f32 y0, f32 x1, f32 y1)
{
    const f32 xyuv[24] = {x0, y0, 0, 0, x1, y0, 1, 0, x1, y1, 1, 1, x0, y0, 0, 0, x1, y1, 1, 1, x0, y1, 0, 1};
    const u32 white = 0xFFFFFFFFu;
    const u32 colours[6] = {white, white, white, white, white, white};
    port_DrawPictureVersioned(slot, width, height, pPixels, version, xyuv, colours, 6, false);
}

// The Rockstar logo in the frame's upper right corner.
void RockstarLogo(f32 right)
{
    if (LoadLogos())
    {
        const f32 w = kLogosHeight * static_cast<f32>(kRockstarW) / static_cast<f32>(kRockstarH);
        const f32 x1 = right - PortMenuShell::kMargin;
        Picture(kLogosSlot, kRockstarW, kRockstarH, sLogos.data(), 1, x1 - w, kLogosTop, x1, kLogosTop + kLogosHeight);
    }
}

// One of the art's pictures, or a part of it, in its own pixels at a place of the page.
void Blit(u8 index, s32 srcLeft, s32 srcTop, s32 srcRight, s32 srcBottom, f32 x, f32 y)
{
    const s32 dstX = static_cast<s32>(floorf(x + 0.5f));
    const s32 dstY = static_cast<s32>(floorf(y + 0.5f));
    if (pgbh_BlitImage(tgaArray[index].mImg, srcLeft, srcTop, srcRight, srcBottom, dstX, dstY) == -10)
    {
        gFrontend->Load_tga(index);
        pgbh_BlitImage(tgaArray[index].mImg, srcLeft, srcTop, srcRight, srcBottom, dstX, dstY);
    }
}

// MENU STYLE NEW's background, over the whole frame (a wide screen has no bars beside the page): black, the screen's
// photo in its own pixels at the frame's left edge with its right edge faded (the DMA logo is in its foot), the art's
// logo where the art has it (across the photo's edge: the photo's tile carries half of it) and the art's Rockstar
// logo, small, in the upper right corner. The main menu's pages other than the start page have the shell's header over
// the photo's top (the art's red bar is there). Behind the settings menu (dim true) there is only the start page's
// OPTIONS photo, darkened, up to where the logo would start.
void ModernBackground(bool dim, f32 sideX, f32 designW, f32 designH)
{
    const f32 left = -sideX;
    const f32 right = designW + sideX;
    PortMenuShell::SetFrame(1.0f, 0.0f, 0.0f, left, 0.0f, right, designH, true);
    // The frontend's draws (text, figures) outside the 640 of the design are dropped (gbh_SetWindow, set for every
    // frame by MakeScreenTableAndSetWindow): the page is the whole frame.
    pgbh_SetWindow(left, 0.0f, right - 1.0f, designH - 1.0f);
    PortMenuShell::Fill(left, 0.0f, right, designH, 0x000000);
    if (!dim && gFrontend->mCurrentPageIdx == MENUPAGE_CREDITS)
    {
        // reG2-3D (turn 1014): the credits: the art's two photos at the frame's edges (the DMA and Rockstar logos are
        // in their feet); the logo is drawn over the text (CreditsOverlay).
        Blit(kCreditsPicture, 0, 0, static_cast<s32>(kCreditsPhoto), static_cast<s32>(designH), left, 0.0f);
        Blit(kCreditsPicture, static_cast<s32>(designW - kCreditsPhoto), 0, static_cast<s32>(designW), static_cast<s32>(designH),
             right - kCreditsPhoto, 0.0f);
        PortMenuShell::Fade(left + kCreditsPhoto - kCreditsFade, 0.0f, left + kCreditsPhoto, designH, 0x000000, 0.0f, 1.0f, false);
        PortMenuShell::Fade(right - kCreditsPhoto, 0.0f, right - kCreditsPhoto + kCreditsFade, designH, 0x000000, 1.0f, 0.0f, false);
        return;
    }
    if (!dim && PortMenu::FrontEndPage(gFrontend))
    {
        // reG2-3D (turn 1014): GAME COMPLETE / NICE TRY: the art's band of photos with the logo (the top 220 rows of
        // GameComplete.tga, tgaArray 16) in the middle of the frame's top, its ends faded where the frame is wider.
        const f32 x = (left + right - designW) / 2;
        Blit(16, 0, 0, static_cast<s32>(designW), 220, x, 0.0f);
        if (sideX > 0.5f)
        {
            PortMenuShell::Fade(x, 0.0f, x + kPhotoFade, 220.0f, 0x000000, 1.0f, 0.0f, false);
            PortMenuShell::Fade(x + designW - kPhotoFade, 0.0f, x + designW, 220.0f, 0x000000, 0.0f, 1.0f, false);
        }
        return;
    }
    f32 badge[4];
    if (!dim && PortMenu::FrontResultsBadge(gFrontend, badge))
    {
        // A page of results: no photo. The art's badge (the logo, or R.I.P.) heads the left column, the DMA logo is in
        // the footer's left end.
        if (LoadPad(gFrontend))
        {
            Picture(kSlot, kPadW, kPadH, sPixels.data(), sVersion, badge[0], badge[1], badge[2], badge[3]);
        }
        RockstarLogo(right);
        if (!sDma.empty())
        {
            const f32 x0 = PortMenuShell::Left();
            Picture(kDmaSlot, kDmaW, kDmaH, sDma.data(), 1, x0, kDmaTopOnPage, x0 + kLogosHeight * static_cast<f32>(kDmaW) / static_cast<f32>(kDmaH),
                    kDmaTopOnPage + kLogosHeight);
        }
        return;
    }
    u8 index = 0;
    u8 index2 = 0;
    const s32 screen = static_cast<s32>(static_cast<u8>(gFrontend->mMenuScreen));
    if (dim)
    {
        index = 1; // 1_Options.tga
    }
    else if (screen == HiScoresDisplay_12)
    {
        index = 8;  // 2_League.tga: the photo of VIEW HIGH SCORES (the tables' own page is one picture)
        index2 = 4; // 2.tga
    }
    else
    {
        gFrontend->GetTgaIdxsForMenuScreen(static_cast<u8>(screen), &index, &index2);
    }
    const f32 width = dim ? kPhotoWidthDim : kPhotoWidth;
    Blit(index, 0, 0, static_cast<s32>(width), static_cast<s32>(designH), left, 0.0f);
    if (dim)
    {
        PortMenuShell::Fill(left, 0.0f, left + width, designH, 0x000000, 0.72f);
    }
    PortMenuShell::Fade(left + width - kPhotoFade, 0.0f, left + width, designH, 0x000000, 0.0f, 1.0f, false);
    if (dim)
    {
        return;
    }
    if (gFrontend->mCurrentPageIdx != MENUPAGE_START_MENU)
    {
        PortMenuShell::Fill(left, 0.0f, right, PortMenuShell::kHeaderRuleY, 0x000000);
    }
    if (LoadPad(gFrontend))
    {
        Picture(kSlot, kPadW, kPadH, sPixels.data(), sVersion, left + static_cast<f32>(kPadLeft), static_cast<f32>(kPadTop),
                left + static_cast<f32>(kPadRight), static_cast<f32>(kPadBottom));
    }
    RockstarLogo(right);
    (void)index2;
}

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
    // reG2-3D (turn 1011, 1012): MENU STYLE NEW: the page's own background in the design's pixels (never the pause
    // menu's backdrop): black and the screen's photo.
    const ModernKind modern = Modern();
    if (modern != kNotModern)
    {
        port_FrontendStretch(false);
        ModernBackground(modern == kModernMenu, static_cast<f32>(screenW - designW) * 0.5f, static_cast<f32>(designW),
                         static_cast<f32>(designH));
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
    return Modern() != kNotModern;
}

// reG2-3D (turn 1014): over the credits' scrolling text: black above the logo's room and a fade at the page's foot
// (between the photos), then the logo in the middle.
bool CreditsOverlay()
{
    const wchar_t* pHint = nullptr;
    if (PortVR::Running()) // reG2-3D (PLAN-VR, turn 1113): what ends them, for who has no keyboard
    {
        pHint = PortSettings::Translate(L"TRIGGER - QUIT THE GAME");
    }
    if (Modern() != kModernCredits)
    {
        return false;
    }
    const f32 left = PortMenuShell::FrameLeft() + kCreditsPhoto;
    const f32 right = PortMenuShell::FrameRight() - kCreditsPhoto;
    PortMenuShell::Fill(left, 0.0f, right, kCreditsTop, 0x000000);
    PortMenuShell::Fade(left, kCreditsTop, right, kCreditsTop + 26.0f, 0x000000, 1.0f, 0.0f, true);
    PortMenuShell::Fade(left, 480.0f - 46.0f, right, 480.0f, 0x000000, 0.0f, 1.0f, true);
    if (LoadPad(gFrontend))
    {
        const f32 x = (PortMenuShell::FrameLeft() + PortMenuShell::FrameRight() - static_cast<f32>(kPadW)) / 2;
        Picture(kSlot, kPadW, kPadH, sPixels.data(), sVersion, x, static_cast<f32>(kPadTop), x + static_cast<f32>(kPadW),
                static_cast<f32>(kPadBottom));
    }
    if (pHint)
    {
        const f32 size = 1.3f;
        PortMenu::ScreenRawText(pHint, 320.0f - PortMenu::ScreenRawText(pHint, 0, 0, size, true, false) * 0.5f, 454.0f, size, true);
    }
    return true;
}

bool DrawPage(Frontend* pFrontend)
{
    if (!PortMenu::DrawFrontPage(pFrontend))
    {
        return false;
    }
    // What Frontend::DrawMenu ends with: the port's own drawing over the page.
    PortOptionsMenu::Draw(pFrontend);
    return true;
}

void Page()
{
    int designW = 0;
    int designH = 0;
    int screenW = 0;
    int screenH = 0;
    port_FrameSize(&designW, &designH);
    port_FrameScreenSize(&screenW, &screenH);
    // reG2-3D (turn 1011, 1012): MENU STYLE NEW's pages are the shell's alone, in the design's pixels.
    if (designW > 0 && designH > 0 && Modern() != kNotModern)
    {
        port_FrontendStretch(false);
        return;
    }
    if (designW > 0 && designH > 0 && gFrontend != nullptr &&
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

bool CreditsOverlay()
{
    return false;
}

void Page()
{
}

bool DrawPage(Frontend*)
{
    return false;
}
} // namespace PortFrontend
#endif
