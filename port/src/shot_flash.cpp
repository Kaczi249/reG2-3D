#include "shot_flash.hpp"
#include "ObjectDefinitions.hpp"
#include "char.hpp"
#include "sprite.hpp"
#include "twin_stick.hpp"
#include <math.h>
// reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
#if defined(GTA2_PORT_SDL)
#include "../../Source/3D/frame3d.hpp"
#include "particles.hpp"
#endif

namespace PortShotFlash
{
namespace
{
const s32 kMaxFlashes = 32;
const u32 kTicks = 3; // the particle's sub states 1 to 3, a tick each (Particle_4C::UpdateSkidOrScrapeSpark_state_40_41)

struct Flash
{
    const Sprite* mpShooter;
    s16 mShooterId;
    Ang16 mRotation;
    u32 mTick;
};
Flash sFlashes[kMaxFlashes];
s32 sNumFlashes;
u32 sTick;

s32 LayerOf(Fix16 z)
{
    const s32 layer = static_cast<s32>(floorf(z.ToFloat()));
    return layer < 1 ? 1 : (layer > 7 ? 7 : layer);
}

// The particle's sprite at sub state <sub>, placed as its update places it on a ped
void Draw(const Flash& f, s32 sub)
{
    static Sprite sSprite;
    static SpriteShape sShape;
    Sprite* pShooter = const_cast<Sprite*>(f.mpShooter);
    Char* pChar = pShooter->AsCharB4();
    if (!pChar)
    {
        return;
    }
    Fix16_Point offset(Fix16(-0x333, 0), pChar->mFlagsBf.bReverseVelocity ? Fix16(0x1999, 0) : Fix16(0x1333, 0));
    offset.RotateByAngle(pShooter->mRotation);
    offset = offset.Add(PortTwinStick::ShotLead(pChar));

    sSprite.mpVisualShape = &sShape;
    sSprite.mSpriteTypeEnum = sprite_types_enum::code_obj2_8;
    sSprite.mPaletteType = palette_types_enum::sprites_2;
    sSprite.mTypeSpriteIdx = gObjectDefinitions->mDef112BaseSpriteIdx + sub + 197;
    sSprite.mFlags = 0xA2;
    sSprite.SetNoLighting();
    sSprite.mRotation = f.mRotation;
    sSprite.mXy.x = pShooter->mXy.x + offset.x;
    sSprite.mXy.y = pShooter->mXy.y + offset.y;
    sSprite.mZpos = pShooter->mZpos;
    // Its first frame has the size Sprite::EnsureVisualShape gives a particle, the next ones the sprite's own
    sSprite.UpdateDimensionsFromSpriteIndex();
    if (sub == 1)
    {
        Fix16 w, h, d;
        sShape.GetDimensions(&w, &h, &d);
        sShape.SetWidthHeight(w / 2, h / 2);
    }
    sShape.mBboxUpToDate = false;
    sSprite.Draw();
}
} // namespace

void Add(const Sprite* pShooter, u32 tick)
{
    if (sNumFlashes == kMaxFlashes)
    {
        sFlashes[0] = sFlashes[--sNumFlashes];
    }
    Flash f = {pShooter, pShooter->mInstanceId, pShooter->mRotation, tick};
    sFlashes[sNumFlashes++] = f;
}

void Clear()
{
    sNumFlashes = 0;
}

void SetTick(u32 tick)
{
    sTick = tick;
    for (s32 i = 0; i < sNumFlashes;)
    {
        const Flash& f = sFlashes[i];
        if (sTick - f.mTick >= kTicks || f.mpShooter->mInstanceId != f.mShooterId)
        {
            sFlashes[i] = sFlashes[--sNumFlashes];
            continue;
        }
        i++;
    }
}

void DrawLayer(s32 layer)
{
    for (s32 i = 0; i < sNumFlashes; i++)
    {
        const Flash& f = sFlashes[i];
        // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
        if (LayerOf(f.mpShooter->mZpos) != layer)
        {
            // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
            continue;
        }
        // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
        const s32 sub = 1 + static_cast<s32>(sTick - f.mTick);
#if defined(GTA2_PORT_SDL)
        // Turn 619: the flash is a warm star at the muzzle along the shot, growing and fading over its three ticks,
        // and one description (PortParticles) draws it in both views: the 3D view as an effect quad, the classic
        // top-down view as the same star texture projected at the same cell, instead of the game's sprite
        // projected from above onto the wrong place. REG2_3D_PARTICLES=0 puts the top-down view's sprite back.
        if (PortFrame3D::TppActive() || PortParticles::Enabled())
        {
            Sprite* pShooter = const_cast<Sprite*>(f.mpShooter);
            Char* pChar = pShooter->AsCharB4();
            if (!pChar)
            {
                continue;
            }
            Fix16_Point offset(Fix16(-0x333, 0), pChar->mFlagsBf.bReverseVelocity ? Fix16(0x1999, 0) : Fix16(0x1333, 0));
            offset.RotateByAngle(PortTwinStick::ShotAngle(pChar->mpPed, pShooter->mRotation));
            offset = offset.Add(PortTwinStick::ShotLead(pChar));
            const f32 t = static_cast<f32>(sub - 1) * 0.5f;
            const f32 s = 0.20f + 0.14f * t;
            PortParticles::Quad q;
            q.mX = (pShooter->mXy.x + offset.x).ToFloat();
            q.mY = (pShooter->mXy.y + offset.y).ToFloat();
            q.mZ = pShooter->mZpos.ToFloat() + 0.32f;
            q.mWidth = s;
            q.mHeight = s;
            q.mAngle = 0.0f;
            q.mColour[0] = 1.0f;
            q.mColour[1] = 0.94f;
            q.mColour[2] = 0.62f;
            q.mColour[3] = 0.95f - 0.62f * t;
            q.mTexture = 4; // the flash star
            q.mAdditive = true;
            q.mFlat = false;
            q.mNoDepth = false;
            PortParticles::Emit(q);
            continue;
        }
#endif
        Draw(f, sub);
    }
}
} // namespace PortShotFlash
