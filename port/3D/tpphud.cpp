// The 3D view's own part of the HUD: the sprite of the model the crosshair rests on, above the radar (tpphud.hpp).
#include "tpphud.hpp"

#if defined(GTA2_PORT_SDL)

#include "frame3d.hpp"
#include "minimap.hpp"
#include "../vr/vr_play.hpp"

#include "Camera.hpp"
#include "Draw.hpp"
#include "gtx_0x106C.hpp"
#include "types.hpp"

// Room left between the sprite and the top of the radar, and the height the sprite is drawn at, in HUD pixels.
static const f32 kTppSpriteGap = 6.0f;
static const f32 kTppSpriteHeight = 56.0f;

namespace PortTppHud
{
void DrawAimedSprite()
{
    if (!gViewCamera || !gGtx_0x106C)
    {
        return;
    }
    // PLAN-VR: in the first-person headset view the radar is on the wrist and the picture beside it (vr_wrist.inl): its
    // place there is no place on the HUD's layer.
    if (PortVRPlay::WristHud())
    {
        return;
    }
    int type = 0, palette = 0;
    short sprite = 0, remap = 0;
    if (!PortFrame3D::TppAimedSprite(&type, &sprite, &palette, &remap))
    {
        return;
    }
    // Only with the radar (or the HUD screen it sits in): the picture belongs to the map's corner.
    f32 rect[4];
    if (!PortMinimap::MinimapRect(rect) || rect[2] <= rect[0])
    {
        return;
    }
    const sprite_index* pIndex = gGtx_0x106C->get_sprite_index(gGtx_0x106C->GetSpriteTrueIndex(type, sprite));
    if (!pIndex || pIndex->mWidth <= 0 || pIndex->mHeight <= 0)
    {
        return;
    }
    const f32 ui = gViewCamera->mUiScale.ToFloat();
    // As tall as the strip above the radar can take, and never wider than the radar itself.
    const f32 widest = (rect[2] - rect[0]) * ((rect[1] > 0.0f) ? 1.15f : 1.0f);
    const f32 scale = fminf(kTppSpriteHeight * ui / pIndex->mHeight, widest / pIndex->mWidth);
    const f32 height = pIndex->mHeight * scale;
    const f32 centreX = (rect[0] + rect[2]) * 0.5f;
    const f32 centreY = rect[1] - kTppSpriteGap * ui - height * 0.5f;
    if (centreY - height * 0.5f < 0.0f)
    {
        return; // no room above the radar on this screen: nothing rather than a cropped picture
    }
    // DrawHudSprite takes the sprite's larger side in HUD pixels.
    const f32 side = fmaxf(pIndex->mWidth, pIndex->mHeight) * scale;
    PortMinimap::DrawHudSprite(type, sprite, palette, remap, centreX, centreY, side, 1.0f);
}
} // namespace PortTppHud

#endif
