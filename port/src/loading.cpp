#include "loading.hpp"
#include "Draw.hpp"
#include "Frontend.hpp"
#include "Function.hpp"
#include "Globals.hpp"
#include "dma_video.hpp"
#include "debug.hpp"
#include "gbh_graphics.hpp"
#include "gtx_0x106C.hpp"
#include "settings.hpp"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <vector>
#if defined(GTA2_PORT_SDL)
#include <SDL3/SDL.h>
void port_DrawPicture(s32 slot, s32 width, s32 height, const u32* pRgba, const f32* pXyuv, const u32* pColours, s32 count, bool nearest);
void port_FrameSize(int* pW, int* pH);
void port_SetFrontendRendering(bool on);
#endif

// No std::wstring: with -fshort-wchar its traits would call the C library's 4-byte wide functions.

namespace PortLoading
{
#if defined(GTA2_PORT_SDL)
namespace
{
// The loading pictures of the original game (the PlayStation release): data\frontend\Load00.tga .. Load03.tga, 640x480
// 16-bit TGA (as gta2-frontend-fix's release installs them into the game's data folder and picks one at random).
// Slots 9..12 of port_DrawPicture, after the logo (7) and the pause backdrop (8); drawn at their own 640x480,
// centred (4:3, black bars on a wider frame).
const s32 kNumArts = 4;
const s32 kFirstSlot = 9;

struct Art
{
    std::vector<u32> mPixels; // RGBA bytes per pixel, top row first
    s32 mW;
    s32 mH;
    s32 mSlot;
    bool mTried;
};

Art sArts[kNumArts] = {{}, {}, {}, {}};
s32 sArt = -1; // the picture of this boot (chosen once, new on the next boot)
bool sActive;
bool sPageLogged;
bool sMissingLogged;
f32 sShown;
unsigned sStartMs;
unsigned sMinMs;

// The default hold of a player-started level: long enough to read the picture, short enough not to feel like a wait.
const unsigned kDefaultHoldMs = 900;

u32 Rgba(u32 r, u32 g, u32 b, u32 a)
{
    return r | (g << 8) | (b << 16) | (a << 24);
}

f32 Width(const wchar_t* pText, s16 font)
{
    wchar_t text[PortSettings::kMaxText + 1];
    wcsncpy(text, pText, PortSettings::kMaxText);
    text[PortSettings::kMaxText] = 0;
    return static_cast<f32>(Frontend::GetMaxTextWidth(text, font));
}

Fix16 Fx(f32 v)
{
    return Fix16(static_cast<s32>(v * 16384.0f), 0);
}

// A flat quad from its corners (x, y), in turn, with a colour (RGBA bytes) each. The art goes through port_DrawPicture
// directly (textured); this is for the shades and the bar.
void Quad(const f32* pCorners, const u32* pColours)
{
    static const s32 kOrder[6] = {0, 1, 2, 0, 2, 3};
    f32 xyuv[24];
    u32 colours[6];
    for (s32 i = 0; i < 6; i++)
    {
        xyuv[i * 4] = pCorners[kOrder[i] * 2];
        xyuv[i * 4 + 1] = pCorners[kOrder[i] * 2 + 1];
        xyuv[i * 4 + 2] = 0;
        xyuv[i * 4 + 3] = 0;
        colours[i] = pColours[kOrder[i]];
    }
    port_DrawPicture(-1, 0, 0, NULL, xyuv, colours, 6, false);
}

void Rect(f32 left, f32 top, f32 right, f32 bottom, u32 colour)
{
    const f32 corners[8] = {left, top, right, top, right, bottom, left, bottom};
    const u32 colours[4] = {colour, colour, colour, colour};
    Quad(corners, colours);
}

// The game's 640x480 16-bit (X1R5G5B5) type-2 TGA, as pause_menu_gta2.cpp reads the logo and frontend's tgaArray the
// menus: the whole picture, opaque (no keying), bottom-up unless the header says otherwise.
bool LoadArt(s32 index)
{
    Art& art = sArts[index];
    if (art.mTried)
    {
        return art.mW > 0 && !art.mPixels.empty();
    }
    art.mTried = true;
    art.mSlot = kFirstSlot + index;
    char path[64];
    snprintf(path, sizeof(path), "data\\frontend\\Load0%d.tga", index);
    FILE* pFile = fopen(path, "rb");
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
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096)
    {
        fclose(pFile);
        return false;
    }
    std::vector<u16> row(static_cast<size_t>(w));
    art.mPixels.assign(static_cast<size_t>(w) * h, 0);
    for (s32 y = 0; y < h; y++)
    {
        const s32 srcRow = topDown ? y : h - 1 - y;
        if (fseek(pFile, pixels + static_cast<long>(static_cast<size_t>(srcRow) * w * 2), SEEK_SET) != 0 ||
            fread(row.data(), 2, static_cast<size_t>(w), pFile) != static_cast<size_t>(w))
        {
            art.mPixels.clear();
            break;
        }
        for (s32 x = 0; x < w; x++)
        {
            const u16 p = row[x];
            const u32 r = ((p >> 10) & 31) * 255 / 31;
            const u32 g = ((p >> 5) & 31) * 255 / 31;
            const u32 b = (p & 31) * 255 / 31;
            art.mPixels[static_cast<size_t>(y) * w + x] = r | (g << 8) | (b << 16) | 0xFF000000u;
        }
    }
    fclose(pFile);
    if (art.mPixels.empty())
    {
        return false;
    }
    art.mW = w;
    art.mH = h;
    return true;
}

// One of the four pictures, the same for the frontend page and the boot that follows; a new one next boot.
void SelectArt()
{
    if (sArt >= 0)
    {
        return;
    }
    const s32 first = static_cast<s32>((SDL_GetTicks() / 101) % kNumArts);
    for (s32 i = 0; i < kNumArts; i++)
    {
        const s32 candidate = (first + i) % kNumArts;
        if (LoadArt(candidate))
        {
            sArt = candidate;
            return;
        }
    }
    if (!sMissingLogged)
    {
        sMissingLogged = true;
        SDL_Log("Loading: no data\\frontend\\Load00..03.tga (the original loading pictures); the original page");
    }
}

// The picture at its own 640x480 (centred; black bars on a wider frame), shades for the title, then the bar,
// percentage and label over the picture's bottom.
void Compose(f32 fraction, f32 width, f32 height)
{
    const Art& art = sArts[sArt];
    const f32 black = Rgba(0, 0, 0, 255);
    Rect(0, 0, width, height, black);
    const f32 artScale = fminf(width / static_cast<f32>(art.mW), height / static_cast<f32>(art.mH));
    const f32 artW = static_cast<f32>(art.mW) * artScale;
    const f32 artH = static_cast<f32>(art.mH) * artScale;
    const f32 ax = (width - artW) * 0.5f;
    const f32 ay = (height - artH) * 0.5f;
    const f32 ax1 = ax + artW;
    const f32 ay1 = ay + artH;
    const f32 xyuv[24] = {ax, ay, 0, 0, ax1, ay, 1, 0, ax1, ay1, 1, 1, ax, ay, 0, 0, ax1, ay1, 1, 1, ax, ay1, 0, 1};
    const u32 artWhite = 0xFFFFFFFFu;
    const u32 artColours[6] = {artWhite, artWhite, artWhite, artWhite, artWhite, artWhite};
    port_DrawPicture(art.mSlot, art.mW, art.mH, art.mPixels.data(), xyuv, artColours, 6, false);

    const f32 u = artH / 480.0f;
    const u32 transparent = Rgba(0, 0, 0, 0);
    const u32 bottomShade = Rgba(0, 0, 0, 150);
    const f32 bottomCorners[8] = {ax, ay + artH * 0.66f, ax1, ay + artH * 0.66f, ax1, ay1, ax, ay1};
    const u32 bottomColours[4] = {transparent, transparent, bottomShade, bottomShade};
    Quad(bottomCorners, bottomColours);

    const f32 barW = artW * 0.72f;
    const f32 barH = 12.0f * u;
    const f32 barX = ax + (artW - barW) * 0.5f;
    const f32 barY = ay1 - 56.0f * u;

    const f32 clamped = fminf(fmaxf(fraction, 0.0f), 1.0f);
    // The title and percentage use the frontend fonts (font 7 and 13), which exist only in the frontend's 14-font
    // style: once the level's own 7-font style is loaded (after LoadGameFiles) the same ids point past its table and
    // draw garbled tiles. Then the level's HUD message font (gStyleMessageFont, font 0 there) draws them; without the
    // frontend (skip_frontend test runs) there are no font tables at all and the picture and the bar stay alone.
    if (gGtx_0x106C && gGtx_0x106C->mFontBase)
    {
        const bool frontendFonts = gGtx_0x106C->mFontBase->mFontCount >= 14;
        const s16 titleFont = frontendFonts ? gFrontendTitleFont : gStyleMessageFont;
        const s16 percentFont = frontendFonts ? gFrontendFont7 : gStyleMessageFont;
        const f32 titleMul = frontendFonts ? 0.9f : 0.62f;
        const f32 percentMul = frontendFonts ? 1.0f : 0.62f;
        const f32 lineLift = frontendFonts ? 36.0f : 54.0f;
        const wchar_t* pLabel = PortSettings::Translate(L"LOADING");
        f32 titleScale = titleMul * u;
        const f32 titleW = Width(pLabel, titleFont);
        if (titleW * titleScale > barW)
        {
            titleScale *= barW / (titleW * titleScale);
        }
        DrawStringDefaultPalette(pLabel, Fx(barX), Fx(barY - lineLift * u), titleFont, Fx(titleScale));

        wchar_t percent[16];
        swprintf(percent, L"%d%%", static_cast<int>(clamped * 100.0f + 0.5f));
        const f32 percentScale = percentMul * u;
        const f32 percentW = Width(percent, percentFont) * percentScale;
        DrawStringDefaultPalette(percent, Fx(barX + barW - percentW), Fx(barY - (lineLift - 11.0f) * u), percentFont, Fx(percentScale));
    }

    const f32 frame = 2.0f * u;
    Rect(barX - frame, barY - frame, barX + barW + frame, barY + barH + frame, Rgba(230, 230, 230, 235));
    Rect(barX, barY, barX + barW, barY + barH, Rgba(16, 16, 16, 215));
    const f32 filled = clamped * barW;
    if (filled > 0.5f)
    {
        const f32 fillCorners[8] = {barX, barY, barX + filled, barY, barX + filled, barY + barH, barX, barY + barH};
        const u32 amber = Rgba(255, 176, 32, 255);
        const u32 red = Rgba(255, 48, 32, 255);
        const u32 fillColours[4] = {amber, red, red, amber};
        Quad(fillCorners, fillColours);
    }
}

// A full frame of the loading screen, drawn and presented the way the frontend presents its own frames.
void ShowFrame(f32 fraction)
{
    if (sArt < 0 || !LoadArt(sArt))
    {
        return;
    }
    int width = 0;
    int height = 0;
    port_FrameSize(&width, &height);
    if (width <= 0 || height <= 0)
    {
        return;
    }
    port_SetFrontendRendering(true);
    pgbh_BeginScene();
    Compose(fraction, static_cast<f32>(width), static_cast<f32>(height));
    pgbh_EndScene();
    port_SetFrontendRendering(false);
    FreeSurface();
    pVid_FlipBuffers(gVidSys);
    pVid_ClearScreen(gVidSys, 0, 0, 0, 0, 0, gVidSys->field_48_rect_right, gVidSys->field_4C_rect_bottom);
}
} // namespace

bool DrawPage()
{
    SelectArt();
    if (sArt < 0)
    {
        return false;
    }
    int width = 0;
    int height = 0;
    port_FrameSize(&width, &height);
    if (width <= 0 || height <= 0 || !LoadArt(sArt))
    {
        return false;
    }
    Compose(0.04f, static_cast<f32>(width), static_cast<f32>(height));
    if (!sPageLogged)
    {
        sPageLogged = true;
        SDL_Log("Loading: frontend page, art Load0%d", sArt);
    }
    return true;
}

void Begin()
{
    if (sActive)
    {
        return;
    }
    SelectArt();
    if (sArt < 0)
    {
        return;
    }
    sActive = true;
    sShown = 0.04f;
    sStartMs = static_cast<unsigned>(SDL_GetTicks());
    sMinMs = 0;
    if (const char* pHold = getenv("REG2_3D_LOADINGHOLD"))
    {
        const int hold = atoi(pHold);
        sMinMs = hold > 0 ? static_cast<unsigned>(hold) : 0;
    }
    else if (!bSkip_frontend)
    {
        sMinMs = kDefaultHoldMs;
    }
    SDL_Log("Loading: begin, art Load0%d, hold %u ms", sArt, sMinMs);
    ShowFrame(sShown);
}

void Progress(f32 fraction)
{
    if (!sActive)
    {
        return;
    }
    const f32 clamped = fminf(fmaxf(fraction, sShown), 1.0f);
    if (clamped <= sShown + 0.001f)
    {
        return;
    }
    sShown = clamped;
    SDL_Log("Loading: stage %d", static_cast<int>(sShown * 100.0f + 0.5f));
    ShowFrame(sShown);
}

void Finish()
{
    if (!sActive)
    {
        return;
    }
    const f32 start = sShown;
    if (sMinMs > 0)
    {
        while (true)
        {
            const unsigned elapsed = static_cast<unsigned>(SDL_GetTicks()) - sStartMs;
            const f32 t = fminf(static_cast<f32>(elapsed) / static_cast<f32>(sMinMs), 1.0f);
            if (t >= 1.0f)
            {
                ShowFrame(1.0f);
                break;
            }
            const f32 eased = start + (1.0f - start) * (t * t * (3.0f - 2.0f * t));
            ShowFrame(eased);
            SDL_Delay(16);
        }
        SDL_Delay(120);
    }
    else
    {
        ShowFrame(1.0f);
    }
    SDL_Log("Loading: done, hold %u ms", sMinMs);
    sActive = false;
    sShown = 1.0f;
    sArt = -1; // the next boot picks again
    sPageLogged = false;
}

bool Active()
{
    return sActive;
}
#else
bool DrawPage()
{
    return false;
}

void Begin()
{
}

void Progress(f32)
{
}

void Finish()
{
}

bool Active()
{
    return false;
}
#endif
} // namespace PortLoading
