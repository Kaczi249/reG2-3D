// reG2-3D (turn 806, turn 831): 3D SHOTS and BULLET MAGNET — the flight's z and heading, see shot3d.hpp.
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
// UpdatePhysicsAndMovement's next_definition_timer), so anything past this is a bullet gone from its slot — a
// magnetised shot's life is lengthened to reach its body (kMagnetMaxSteps).
const s32 kMaxAge = 100;
const s32 kMaxShots = 32;
// reG2-3D (turn 831): BULLET MAGNET — the most a magnetised shot may live (the original's 25 steps are 5 cells) and
// how far its heading may turn each step towards the body (3.5 degrees: the game's angle is 1440 in a full turn).
const s32 kMagnetMaxSteps = 90;
const s32 kMagnetTurn = 14;
// Only a body within a right angle of the shot's heading pulls it: a shot that has passed it goes on its way.
const s32 kMagnetAhead = 360;
// The steps of flight a magnetised shot keeps in hand beyond the ones the body needs.
const s32 kMagnetMargin = 8;

struct Shot
{
    Object* mpObject;
    Sprite* mpSprite; // identity: the slot may be reused, a new bullet has another sprite
    s32 mModel;
    f32 mZ0;   // the bullet's z when it left, in cells
    f32 mDz;   // its climb each step, in cells (0: a level shot)
    s32 mAge;  // steps since it left
    // reG2-3D (turn 831): the aim assist's locked body the shot follows (BULLET MAGNET), none for a plain shot
    Ped* mpTarget;
    Sprite* mpTargetSprite; // identity of that body's sprite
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

// An angle between two of the game's (1440 in a full turn), -720 to 719.
s32 Diff(s32 a, s32 b)
{
    const s32 d = ((a - b) % 1440 + 2160) % 1440 - 720;
    return d;
}

// reG2-3D (turn 831): where a body moving at (vx, vy) cells a step will be when a shot that travels `speed` cells a
// step gets from (bx, by) to it: the flight time solved over the distance to that point, twice over. In steps.
f32 InterceptFlight(f32 bx, f32 by, f32 tx, f32 ty, f32 vx, f32 vy, f32 speed, f32* pX, f32* pY)
{
    f32 flight = sqrtf((tx - bx) * (tx - bx) + (ty - by) * (ty - by)) / speed;
    for (s32 i = 0; i < 2; i++)
    {
        const f32 ix = tx + vx * flight - bx;
        const f32 iy = ty + vy * flight - by;
        flight = sqrtf(ix * ix + iy * iy) / speed;
    }
    if (pX)
    {
        *pX = tx + vx * flight;
    }
    if (pY)
    {
        *pY = ty + vy * flight;
    }
    return flight;
}

// reG2-3D (turn 831): BULLET MAGNET. The game's bullets fly 0.2 of a cell a step and live 25 steps (5 cells), while the
// aim assist locks a body up to 10 cells away: a shot at a moving body was simply behind it, or gone before it got
// there. A shot at the locked body turns its heading towards the point the body will be at — the body keeps the shot
// on it when it changes direction mid-flight — and the flight is kept alive for as long as that takes. The game's own
// collision still decides what is hit; with the setting off, or no body locked, nothing here runs.
void Steer(Shot& s)
{
    Object_3C* p3c = s.mpObject ? s.mpObject->mObj3c : nullptr;
    Ped* pTarget = s.mpTarget;
    Sprite* pSprite = s.mpSprite;
    const Sprite* pTargetSprite = s.mpTargetSprite;
    if (!p3c || !pTarget || !pSprite || !pTargetSprite || !pTarget->mGameObject || pTarget->GetSprite() != pTargetSprite ||
        pTarget->get_health() <= 0)
    {
        return; // gone or dead: the shot flies on as the original's would
    }
    const f32 speed = ToF(p3c->mSpeed);
    if (speed < 1e-4f)
    {
        return;
    }
    const f32 vx = ToF(pTarget->mGameObject->mVelocityVector.x);
    const f32 vy = ToF(pTarget->mGameObject->mVelocityVector.y);
    f32 targetX = 0.0f, targetY = 0.0f;
    const f32 flight = InterceptFlight(ToF(pSprite->mXy.x), ToF(pSprite->mXy.y), ToF(pTargetSprite->mXy.x),
                                       ToF(pTargetSprite->mXy.y), vx, vy, speed, &targetX, &targetY);
    if (flight > static_cast<f32>(kMagnetMaxSteps))
    {
        return; // out of the shot's reach: it goes on where it was aimed
    }
    const f32 dx = targetX - ToF(pSprite->mXy.x);
    const f32 dy = targetY - ToF(pSprite->mXy.y);
    if (dx * dx + dy * dy > 0.0001f)
    {
        const s32 want = Fix16::atan2_fixed(Fix16(dy), Fix16(dx)).rValue;
        const s32 have = p3c->mAngle.rValue;
        const s32 diff = Diff(want, have);
        if (diff <= kMagnetAhead && diff >= -kMagnetAhead)
        {
            const s32 turn = diff > kMagnetTurn ? kMagnetTurn : (diff < -kMagnetTurn ? -kMagnetTurn : diff);
            p3c->mAngle = Ang16(static_cast<s16>(have + turn), 0);
        }
    }
    // The shot is kept alive for the flight it still has ahead of it (a never topping up shot fades at 25 steps).
    const s32 need = static_cast<s32>(flight) + kMagnetMargin;
    if (p3c->mNextDefinitionTimer > 0 && p3c->mNextDefinitionTimer < need)
    {
        p3c->mNextDefinitionTimer = static_cast<s16>(need < kMagnetMaxSteps ? need : kMagnetMaxSteps);
    }
}
} // namespace

bool Register(Ped* pShooter, Object* pBullet)
{
    if (!pBullet || !pShooter || !pBullet->mSprite || !pBullet->mObj3c || !PortFrame3D::TppActive() ||
        pShooter != PortTwinStick::OnFootPlayer())
    {
        return false;
    }
    // The flamethrower's flame is a stream of short segments the game lays on the road: it keeps its flat flight.
    if (pBullet->mModel == objects::flamethrower_bullet_195)
    {
        return false;
    }
    // reG2-3D (turn 831): the locked body, for BULLET MAGNET (the player's own bullets on foot: the pistol's and the
    // machine gun's); the shot's climb is 3D SHOTS' own
    Ped* pTarget = static_cast<Ped*>(PortFrame3D::TppAimTargetPed());
    const Sprite* pTargetSprite = pTarget && pTarget != pShooter ? pTarget->GetSprite() : nullptr;
    const bool playerBullet = pBullet->mModel == objects::pistol_bullet_265 || pBullet->mModel == objects::machine_gun_bullet_254;
    const bool magnet = PortSettings::BulletMagnet() && playerBullet && pTargetSprite != nullptr;
    const bool shot3d = PortSettings::Shot3D();
    if (!shot3d && !magnet)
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
    if (shot3d && pTargetSprite)
    {
        const f32 dx = ToF(pTargetSprite->mXy.x) - ToF(pSprite->mXy.x);
        const f32 dy = ToF(pTargetSprite->mXy.y) - ToF(pSprite->mXy.y);
        const f32 reach = sqrtf(dx * dx + dy * dy);
        if (reach > 0.05f)
        {
            slope = (ToF(pTargetSprite->mZpos) - z0) / reach;
        }
    }
    if (shot3d && slope == 0.0f)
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
    // reG2-3D (turn 831): a shot at a locked body lives long enough to reach it (the original's 25 steps are 5 cells)
    if (magnet)
    {
        f32 targetX = 0.0f, targetY = 0.0f;
        const f32 flight = InterceptFlight(ToF(pSprite->mXy.x), ToF(pSprite->mXy.y), ToF(pTargetSprite->mXy.x),
                                           ToF(pTargetSprite->mXy.y), 0.0f, 0.0f, speed > 1e-4f ? speed : 0.2f, &targetX,
                                           &targetY);
        const s32 need = static_cast<s32>(flight) + kMagnetMargin;
        if (pBullet->mObj3c->mNextDefinitionTimer > 0 && need > pBullet->mObj3c->mNextDefinitionTimer)
        {
            pBullet->mObj3c->mNextDefinitionTimer = static_cast<s16>(need < kMagnetMaxSteps ? need : kMagnetMaxSteps);
        }
    }
    Shot& s = sShots[sNumShots++];
    s.mpObject = pBullet;
    s.mpSprite = pSprite;
    s.mModel = pBullet->mModel;
    s.mZ0 = z0;
    s.mDz = shot3d ? speed * slope : 0.0f;
    s.mAge = 0;
    s.mpTarget = magnet ? pTarget : nullptr;
    s.mpTargetSprite = magnet ? const_cast<Sprite*>(pTargetSprite) : nullptr;
    if (getenv("REG2_3D_SHOTDBG"))
    {
        fprintf(stderr, "[shotdbg] shot model %d from %.2f %.2f z %.2f: climb %.3f a step (%.3f a cell)%s%s\n",
                pBullet->mModel, ToF(pSprite->mXy.x), ToF(pSprite->mXy.y), z0, s.mDz, slope,
                pTargetSprite ? " at the locked body" : " along the view", magnet ? ", magnetised" : "");
    }
    // reG2-3D (turn 831): the magnet's own numbers: the flight's timer (25 steps and 5 cells in the original)
    if (getenv("REG2_3D_AIMDBG") && magnet)
    {
        fprintf(stderr, "[aimdbg] magnet: model %d timer %d (the original's 25) on the locked body\n", pBullet->mModel,
                pBullet->mObj3c->mNextDefinitionTimer);
    }
    return shot3d;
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
        // reG2-3D (turn 831): BULLET MAGNET's turn towards the body and its flight's length
        if (s.mpTarget)
        {
            Steer(s);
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
