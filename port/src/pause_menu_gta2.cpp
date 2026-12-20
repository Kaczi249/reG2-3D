#include "pause_menu_gta2.hpp"
#include "Camera.hpp"
#include "Draw.hpp"
#include "Frontend.hpp"
#include "gbh_graphics.hpp"
#include "gtx_0x106C.hpp"
#include "menu.hpp"
#include "pause_menu.hpp"
#include "settings.hpp"
#include <math.h>

namespace PortPauseMenuGta2
{
namespace
{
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

void Draw()
{
    if (!PortPauseMenu::IsOpen() || PortMenu::OnMap() || PortMenu::OnPlayers() || !gViewCamera)
    {
        return;
    }

    const f32 scale = PortScreenUiScale().ToFloat() * (1 - 2 * PortSettings::SafeArea());
    if (scale <= 0)
    {
        return;
    }

    const f32 left = (gViewCamera->mScreenPxWidth - 640.0f * scale) * 0.5f;
    const f32 top = (gViewCamera->mScreenPxHeight - 480.0f * scale) * 0.5f + 10.0f * scale;
    const f32 panelY = top + 72.0f * scale;
    const wchar_t* const title = PortMenu::Title();
    const f32 fontScale = scale * 0.85f;
    const f32 textWidth = Frontend::GetMaxTextWidth(const_cast<wchar_t*>(title), gStyleTextFont) * fontScale;
    const f32 panelWidth = fmaxf(220.0f * scale, textWidth + 36.0f * scale);
    const f32 panelLeft = gViewCamera->mScreenPxWidth * 0.5f - panelWidth * 0.5f;
    const f32 panelRight = panelLeft + panelWidth;

    Rect(panelLeft, panelY, panelRight, panelY + 28.0f * scale, 0x000000);
    Rect(panelLeft, panelY, panelRight, panelY + 2.0f * scale, 0x7A1A1A);
    Rect(panelLeft, panelY, panelLeft + 3.0f * scale, panelY + 28.0f * scale, 0xB72323);
    Rect(panelLeft, panelY + 26.0f * scale, panelRight, panelY + 28.0f * scale, 0x7A1A1A);

    DrawString(title, Fx(gViewCamera->mScreenPxWidth * 0.5f - textWidth * 0.5f),
               Fx(panelY + 8.0f * scale), gStyleTextFont, Fx(fontScale), palette_types_enum::sprites_2, 0, 0, 0);
}
} // namespace PortPauseMenuGta2
