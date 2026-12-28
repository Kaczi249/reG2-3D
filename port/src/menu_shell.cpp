// reG2-3D (turn 1011): MENU STYLE NEW's shell (menu_shell.hpp).
#include "menu_shell.hpp"
#include "pause_menu_gta2.hpp"
#include "settings.hpp"
// timeGetTime (the selected row's breathing accent), as pause_menu_gta2.cpp has it
#include "Draw.hpp"
#include <math.h>

#if defined(GTA2_PORT_SDL)
void port_DrawPicture(s32 slot, s32 width, s32 height, const u32* pRgba, const f32* pXyuv, const u32* pColours, s32 count, bool nearest);
#endif

namespace PortMenuShell
{
namespace
{
f32 sScale = 1.0f;
f32 sLeft;
f32 sTop;
f32 sFrame[4] = {0.0f, 0.0f, 640.0f, 480.0f};
bool sWide;

#if defined(GTA2_PORT_SDL)
// port_DrawPicture's colour: the bytes r, g, b, a.
u32 Rgba(u32 rgb, f32 alpha)
{
    const f32 a = alpha < 0.0f ? 0.0f : (alpha > 1.0f ? 1.0f : alpha);
    return ((rgb >> 16) & 0xFF) | (rgb & 0xFF00) | ((rgb & 0xFF) << 16) | (static_cast<u32>(a * 255.0f + 0.5f) << 24);
}

void Quad(s32 slot, s32 width, s32 height, const u32* pPixels, f32 left, f32 top, f32 right, f32 bottom, u32 topLeft,
          u32 topRight, u32 bottomRight, u32 bottomLeft)
{
    const f32 x0 = sLeft + left * sScale, y0 = sTop + top * sScale, x1 = sLeft + right * sScale, y1 = sTop + bottom * sScale;
    const f32 xyuv[24] = {x0, y0, 0, 0, x1, y0, 1, 0, x1, y1, 1, 1, x0, y0, 0, 0, x1, y1, 1, 1, x0, y1, 0, 1};
    const u32 colours[6] = {topLeft, topRight, bottomRight, topLeft, bottomRight, bottomLeft};
    port_DrawPicture(slot, width, height, pPixels, xyuv, colours, 6, false);
}

// The accent's slow breath, as the pause menu's selected row (pause_menu_gta2.cpp's PulseColour).
u32 Pulse(u32 rgb)
{
    const f32 seconds = static_cast<f32>(timeGetTime() % 100000) / 1000.0f;
    const f32 k = 0.72f + 0.28f * (0.5f - 0.5f * cosf(seconds * 6.2831853f * 1.3f));
    const u32 r = static_cast<u32>(((rgb >> 16) & 0xFF) * k);
    const u32 g = static_cast<u32>(((rgb >> 8) & 0xFF) * k);
    const u32 b = static_cast<u32>((rgb & 0xFF) * k);
    return (r << 16) | (g << 8) | b;
}
#endif
} // namespace

bool Active()
{
    return PortSettings::MenuStyleNew();
}

void SetFrame(f32 scale, f32 left, f32 top, f32 frameLeft, f32 frameTop, f32 frameRight, f32 frameBottom, bool wide)
{
    sWide = wide;
    sScale = scale;
    sLeft = left;
    sTop = top;
    sFrame[0] = frameLeft;
    sFrame[1] = frameTop;
    sFrame[2] = frameRight;
    sFrame[3] = frameBottom;
}

f32 FrameLeft()
{
    return sFrame[0];
}

f32 FrameRight()
{
    return sFrame[2];
}

f32 Left()
{
    return sWide ? fminf(kMargin, fmaxf(sFrame[0] + kMargin, 320.0f - kWideHalf)) : kMargin;
}

f32 Right()
{
    return sWide ? fmaxf(kRight, fminf(sFrame[2] - kMargin, 320.0f + kWideHalf)) : kRight;
}

#if defined(GTA2_PORT_SDL)
void Fill(f32 left, f32 top, f32 right, f32 bottom, u32 rgb, f32 alpha)
{
    const u32 colour = Rgba(rgb, alpha);
    Quad(-1, 0, 0, NULL, left, top, right, bottom, colour, colour, colour, colour);
}

void Fade(f32 left, f32 top, f32 right, f32 bottom, u32 rgb, f32 alphaStart, f32 alphaEnd, bool vertical)
{
    const u32 start = Rgba(rgb, alphaStart);
    const u32 end = Rgba(rgb, alphaEnd);
    Quad(-1, 0, 0, NULL, left, top, right, bottom, start, vertical ? start : end, end, vertical ? end : start);
}

void Backdrop()
{
    Fill(sFrame[0], sFrame[1], sFrame[2], sFrame[3], 0x070707);
    const u32* pPixels;
    s32 width, height, slot;
    if (PortPauseMenuGta2::BackdropPicture(&pPixels, &width, &height, &slot))
    {
        // The art fills the frame at its own shape, the overflow cropped, darkened to a fifth (as the pause menu's).
        const f32 frameW = sFrame[2] - sFrame[0], frameH = sFrame[3] - sFrame[1];
        const f32 cover = fmaxf(frameW / static_cast<f32>(width), frameH / static_cast<f32>(height));
        const f32 drawW = width * cover, drawH = height * cover;
        const f32 x = sFrame[0] + (frameW - drawW) * 0.5f, y = sFrame[1] + (frameH - drawH) * 0.5f;
        const u32 shade = 0xFF303030u;
        Quad(slot, width, height, pPixels, x, y, x + drawW, y + drawH, shade, shade, shade, shade);
    }
}

void Arrow(f32 centreX, f32 centreY, f32 size, bool left, u32 rgb)
{
    const f32 half = size * 0.5f * sScale;
    const f32 x = sLeft + centreX * sScale, y = sTop + centreY * sScale;
    const f32 tip = left ? x - half : x + half, base = left ? x + half : x - half;
    const f32 xyuv[12] = {tip, y, 0, 0, base, y - half, 0, 0, base, y + half, 0, 0};
    const u32 colour = Rgba(rgb, 1.0f);
    const u32 colours[3] = {colour, colour, colour};
    port_DrawPicture(-1, 0, 0, NULL, xyuv, colours, 3, false);
}

void Logo(f32 centreX, f32 centreY, f32 width)
{
    const u32* pPixels;
    s32 w, h, slot;
    if (PortPauseMenuGta2::LogoPicture(&pPixels, &w, &h, &slot))
    {
        const f32 height = width * static_cast<f32>(h) / static_cast<f32>(w);
        const u32 white = 0xFFFFFFFFu;
        Quad(slot, w, h, pPixels, centreX - width * 0.5f, centreY - height * 0.5f, centreX + width * 0.5f,
             centreY + height * 0.5f, white, white, white, white);
    }
}

void Header(bool logo, bool band)
{
    if (band)
    {
        Fill(sFrame[0], sFrame[1], sFrame[2], kHeaderRuleY, 0x070707);
    }
    if (logo)
    {
        Logo(Right() - kLogoWidth * 0.5f, kLogoMiddleY, kLogoWidth);
    }
    // The rule: dark red across the content, bright over its first stretch (under the title).
    Fill(Left(), kHeaderRuleY, Right(), kHeaderRuleY + 1.5f, kDarkRed);
    Fill(Left(), kHeaderRuleY, Left() + 120.0f, kHeaderRuleY + 1.5f, kRed);
}

void TabsRule()
{
    Fill(Left(), kTabsRuleY, Right(), kTabsRuleY + 1.0f, kLine, 0.14f);
}

void FooterRule()
{
    Fill(Left(), kFooterRuleY, Right(), kFooterRuleY + 1.0f, kLine, 0.14f);
}

void Panel(f32 left, f32 top, f32 right, f32 bottom)
{
    Fill(left, top, right, bottom, kPanel, 0.46f);
    Fill(left, top, right, top + 1.0f, kLine, 0.10f);
    Fill(left, bottom - 1.0f, right, bottom, kLine, 0.10f);
    Fill(left, top + 1.0f, left + 1.0f, bottom - 1.0f, kLine, 0.10f);
    Fill(right - 1.0f, top + 1.0f, right, bottom - 1.0f, kLine, 0.10f);
}

void SelectedRow(f32 left, f32 top, f32 right, f32 bottom, bool focused)
{
    Fill(left, top, right, bottom, kLine, focused ? 0.10f : 0.05f);
    Fill(left, top, left + 3.0f, bottom, focused ? Pulse(kRed) : kDarkRed);
}

void ScrollBar(f32 x, f32 top, f32 bottom, f32 start, f32 share)
{
    Fill(x, top, x + 3.0f, bottom, kLine, 0.08f);
    const f32 height = bottom - top;
    const f32 thumbTop = top + height * start;
    Fill(x, thumbTop, x + 3.0f, fminf(bottom, thumbTop + fmaxf(8.0f, height * share)), kRed);
}
#else
void Fill(f32, f32, f32, f32, u32, f32)
{
}

void Fade(f32, f32, f32, f32, u32, f32, f32, bool)
{
}

void Backdrop()
{
}

void Arrow(f32, f32, f32, bool, u32)
{
}

void Logo(f32, f32, f32)
{
}

void Header(bool, bool)
{
}

void TabsRule()
{
}

void FooterRule()
{
}

void Panel(f32, f32, f32, f32)
{
}

void SelectedRow(f32, f32, f32, f32, bool)
{
}

void ScrollBar(f32, f32, f32, f32, f32)
{
}
#endif
} // namespace PortMenuShell
