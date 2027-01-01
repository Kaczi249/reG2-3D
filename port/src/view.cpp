#include "view.hpp"
#include "Camera.hpp"
#include "Game.hpp"
#include "Player.hpp"
// reG2-3D (turn 619): the shared effect particle layer's test row.
#include "particles.hpp"
#include <stdlib.h>
#include "sprite.hpp"
#include "map_0x370.hpp" // reG2-3D: for LayerAt
#include <string.h>

namespace PortView
{
namespace
{
// The drawn camera, as Camera::ProjectWorldToScreen_4B90E0 uses it.
struct Projection
{
    f32 mX, mY, mZ, mScale, mCx, mCy;
} sProj = {0, 0, 0, 1, 320, 240};

f32 ToF(Fix16 v)
{
    return v.mValue / 16384.0f;
}
// reG2-3D: the drawn one while a replay's step has the recorded one in its place
Projection sDrawn;
bool sStep;
} // namespace

void GetProjection(f32 out[6])
{
    memcpy(out, &sProj, sizeof(sProj));
}

void EnterStep(const f32 projection[6])
{
    if (!sStep)
    {
        sDrawn = sProj;
        sStep = true;
    }
    memcpy(&sProj, projection, sizeof(sProj));
}

void LeaveStep()
{
    if (sStep)
    {
        sProj = sDrawn;
        sStep = false;
    }
}

void BeginDraw()
{
    // The drawn player's camera, in a network game too: only drawing reads it there (the twin stick that also does is off)
    Player* pPlayer = gGame_0x40 ? gGame_0x40->mDrawPlayer : NULL;
    if (pPlayer)
    {
        const Camera& c = pPlayer->mViewCamera;
        sProj = {ToF(c.mCurPos.mX), ToF(c.mCurPos.mY), ToF(c.mCurPos.mZ), ToF(c.mScreenScale.x),
                 static_cast<f32>(c.mScreenPxCenterX), static_cast<f32>(c.mScreenPxCenterY)};
    }
    // reG2-3D (turn 619): REG2_3D_TESTPART=1 draws a row of one quad of every shared effect texture in front of the
    // camera, for a view pair check of the port's particle layer (PortParticles).
    if (getenv("REG2_3D_TESTPART") && pPlayer)
    {
        PortParticles::EmitTestRow(sProj.mX, sProj.mY + 1.5f, 2.05f);
    }
}

void GroundToScreen(f32 x, f32 y, f32 z, f32* pX, f32* pY)
{
    const f32 d = sProj.mZ - z + 8.0f;
    *pX = sProj.mCx + (x - sProj.mX) * sProj.mScale / d;
    *pY = sProj.mCy + (y - sProj.mY) * sProj.mScale / d;
}

void ScreenToGround(f32 x, f32 y, f32 z, f32* pX, f32* pY)
{
    const f32 d = sProj.mZ - z + 8.0f;
    *pX = sProj.mX + (x - sProj.mCx) * d / sProj.mScale;
    *pY = sProj.mY + (y - sProj.mCy) * d / sProj.mScale;
}

s32 LayerOf(const Sprite* pSprite)
{
    const s32 layer = const_cast<Sprite*>(pSprite)->ComputeZLayer() + 1;
    return layer < 1 ? 1 : (layer > 7 ? 7 : layer);
}

// reG2-3D (docs-3d/UPSTREAM-3D.md): as LayerOf without a sprite, and without writing anything of the game's
s32 LayerAt(f32 x, f32 y, f32 z, f32 reach)
{
    const s32 height = static_cast<s32>(z);
    bool slope = false;
    for (s32 by = static_cast<s32>(y - reach); by <= static_cast<s32>(y + reach) && !slope; by++)
    {
        for (s32 bx = static_cast<s32>(x - reach); bx <= static_cast<s32>(x + reach) && !slope; bx++)
        {
            if (gMap_0x370 && bx >= 0 && bx <= 255 && by >= 0 && by <= 255 && height >= 0 && height <= 7)
            {
                const gmp_block_info* pBlock = gMap_0x370->GetBlockOrNull(static_cast<u8>(bx), static_cast<u8>(by), static_cast<u8>(height));
                slope = pBlock && !IS_AIR_TYPE(pBlock->mSlopeType) && IS_GRADIENT_SLOPE(pBlock->mSlopeType);
            }
        }
    }
    const s32 layer = height + (slope ? 1 : 0);
    return layer < 1 ? 1 : (layer > 7 ? 7 : layer);
}
} // namespace PortView
