// reG2-3D (turn 806): 3D SHOTS — the flight's z, see shot3d.hpp.
#include "shot3d.hpp"
#include "ObjectDefinitions.hpp"
#include "ObjectPool.hpp"
#include "Ped.hpp"
#include "settings.hpp"
#include "sprite.hpp"
#include "twin_stick.hpp"
#include "../3D/frame3d.hpp"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#if defined(GTA2_PORT_SDL)
namespace PortShot3D
{
namespace
{
// The most a flight may climb or drop for each cell of horizontal travel (1.2, about 50 degrees): a shot never
// dives down at its own feet, and the sky is not a target.
const f32 kMaxSlope = 1.2f;
// The longest life of a record in logic steps: the bullet definitions change definition after 25 (Object::
// UpdatePhysicsAndMovement's next_definition_timer), so anything past this is a bullet gone from its slot.
const s32 kMaxAge = 40;
const s32 kMaxShots = 32;

struct Shot
{
    Object* mpObject;
    Sprite* mpSprite; // identity: the slot may be reused, a new bullet has another sprite
    s32 mModel;
    f32 mZ0;   // the bullet's z when it left, in cells
    f32 mDz;   // its climb each step, in cells (0: a level shot)
    s32 mAge;  // steps since it left
};

Shot sShots[kMaxShots];
s32 sNumShots;

f32 ToF(Fix16 v)
{
    return static_cast<f32>(v.mValue) / 16384.0f;
}

bool Alive(const Shot& s)
{
    const Object* pObject = s.mpObject;
    if (!pObject || !pObject->mSprite || pObject->mSprite != s.mpSprite || !pObject->mObj3c || pObject->mId == 0 ||
        pObject->mModel != s.mModel)
    {
        return false;
    }
    // The pool slot reused by another object of the same model would still have another sprite; a bullet respawned
    // into the very same slot and sprite (the same address, the same model) is taken for the old one, which is right
    // for the flight: it is a bullet on the same line.
    return true;
}

void Drop(s32 i)
{
    sShots[i] = sShots[--sNumShots];
}
} // namespace

bool Register(Ped* pShooter, Object* pBullet)
{
    if (!pBullet || !pShooter || !pBullet->mSprite || !pBullet->mObj3c || !PortFrame3D::TppActive() ||
        pShooter != PortTwinStick::OnFootPlayer() || !PortSettings::Shot3D())
    {
        return false;
    }
    // The flamethrower's flame is a stream of short segments the game lays on the road: it keeps its flat flight.
    if (pBullet->mModel == objects::flamethrower_bullet_195)
    {
        return false;
    }
    if (sNumShots == kMaxShots)
    {
        // A full table: the oldest flight goes (it keeps flying level, as the original's did)
        s32 oldest = 0;
        for (s32 i = 1; i < sNumShots; i++)
        {
            if (sShots[i].mAge > sShots[oldest].mAge)
            {
                oldest = i;
            }
        }
        Drop(oldest);
    }
    Sprite* pSprite = pBullet->mSprite;
    const f32 z0 = ToF(pSprite->mZpos);
    const f32 speed = ToF(pBullet->mObj3c->mSpeed);
    // What the shot climbs for each cell it travels: to the locked body's feet (its z slab is what the collision reads,
    // gDummyZ half a cell each way), else to the point under the crosshair (frame3d.cpp's TppAimSlope).
    f32 slope = 0.0f;
    Ped* pTarget = static_cast<Ped*>(PortFrame3D::TppAimTargetPed());
    const Sprite* pTargetSprite = pTarget && pTarget != pShooter ? pTarget->GetSprite() : nullptr;
    if (pTargetSprite)
    {
        const f32 dx = ToF(pTargetSprite->mXy.x) - ToF(pSprite->mXy.x);
        const f32 dy = ToF(pTargetSprite->mXy.y) - ToF(pSprite->mXy.y);
        const f32 reach = sqrtf(dx * dx + dy * dy);
        if (reach > 0.05f)
        {
            slope = (ToF(pTargetSprite->mZpos) - z0) / reach;
        }
    }
    if (slope == 0.0f)
    {
        slope = PortFrame3D::TppAimSlope();
    }
    if (slope > kMaxSlope)
    {
        slope = kMaxSlope;
    }
    else if (slope < -kMaxSlope)
    {
        slope = -kMaxSlope;
    }
    Shot& s = sShots[sNumShots++];
    s.mpObject = pBullet;
    s.mpSprite = pSprite;
    s.mModel = pBullet->mModel;
    s.mZ0 = z0;
    s.mDz = speed * slope;
    s.mAge = 0;
    if (getenv("REG2_3D_SHOTDBG"))
    {
        fprintf(stderr, "[shotdbg] shot model %d from %.2f %.2f z %.2f: climb %.3f a step (%.3f a cell)%s\n",
                pBullet->mModel, ToF(pSprite->mXy.x), ToF(pSprite->mXy.y), z0, s.mDz, slope,
                pTargetSprite ? " at the locked body" : " along the view");
    }
    return true;
}

void AfterStep()
{
    for (s32 i = 0; i < sNumShots;)
    {
        Shot& s = sShots[i];
        if (!Alive(s) || ++s.mAge > kMaxAge)
        {
            Drop(i);
            continue;
        }
        if (s.mDz != 0.0f)
        {
            const f32 z = s.mZ0 + s.mDz * static_cast<f32>(s.mAge);
            // Every step's z comes from the start and the age, not from the last step's z: no rounding drift, and a
            // slope the game's own probe wrote over the sprite's z cannot pull the flight off its line.
            s.mpSprite->set_z_lazy(Fix16(z));
            static const bool sDbg = getenv("REG2_3D_SHOTDBG2") != nullptr;
            if (sDbg && (s.mAge == 5 || s.mAge == 15))
            {
                fprintf(stderr, "[shotdbg] age %d: z %.3f (left at %.3f, %.3f a step)\n", s.mAge, ToF(s.mpSprite->mZpos),
                        s.mZ0, s.mDz);
            }
        }
        i++;
    }
}

bool Flight(const Sprite* pSprite, f32* pZ, f32* pDz)
{
    for (s32 i = 0; i < sNumShots; i++)
    {
        const Shot& s = sShots[i];
        if (s.mpSprite == pSprite && Alive(s))
        {
            if (pZ)
            {
                *pZ = s.mDz != 0.0f ? s.mZ0 + s.mDz * static_cast<f32>(s.mAge) : ToF(pSprite->mZpos);
            }
            if (pDz)
            {
                *pDz = s.mDz;
            }
            return true;
        }
    }
    return false;
}

void Reset()
{
    sNumShots = 0;
}
} // namespace PortShot3D
#else
namespace PortShot3D
{
bool Register(Ped* pShooter, Object* pBullet)
{
    (void)pShooter;
    (void)pBullet;
    return false;
}
void AfterStep()
{
}
bool Flight(const Sprite* pSprite, f32* pZ, f32* pDz)
{
    (void)pSprite;
    (void)pZ;
    (void)pDz;
    return false;
}
void Reset()
{
}
} // namespace PortShot3D
#endif
