// reG2-3D (turn 806, turn 831): 3D SHOTS and BULLET MAGNET — the flight's z and heading, see shot3d.hpp.
#include "shot3d.hpp"
#include "step_input.hpp"
#include "ObjectDefinitions.hpp"
#include "ObjectPool.hpp"
#include "explosion_type.hpp"
#include "enums.hpp"
#include "Object_5C.hpp"
#include "PedRefTable.hpp"
#include "Ped.hpp"
#include "settings.hpp"
#include "sprite.hpp"
#include "map_0x370.hpp"
#include "twin_stick.hpp"
#include "Weapon.hpp"
#include "../3D/frame3d.hpp"
#include "../3D/models3d_draw.hpp"
#include "../vr/vr_play.hpp"
#include "../3D/pass3d.hpp"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#if defined(GTA2_PORT_SDL)
namespace PortShot3D
{
namespace
{
// The most a flight may climb or drop for each cell of horizontal travel (it was 1.2, about 50 degrees): a shot never
// dives down at its own feet, and the sky is not a target.
// Turn 1068: 2.5, about 68 degrees, so that every pitch of the view is one a shot can take.
const f32 kMaxSlope = 2.5f;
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
    f32 mX0, mY0; // the bullet's horizontal position when it left, in cells
    f32 mZ0;      // the bullet's z when it left, in cells
    // Its climb for each cell it travels on the map (0: a level shot). The game's bullets slow down a little each
    // step (mSpeed + mFriction), so a climb per step would steepen the line as the shot goes: the z comes from the
    // horizontal distance travelled, keeping the flight on the straight line from the spawn to its aim point.
    f32 mSlope;
    f32 mLift; // how far the card and the tracer are drawn above the bullet, in cells (see Register)
    f32 mReach; // how far from the spawn the aimed point is, in cells (Line)
    bool mbDown; // aimed at the ground (or low at a wall), at nothing that stands there: it ends at that point
    s32 mAge; // steps since it left
    // reG2-3D (turn 831): the aim assist's locked body the shot follows (BULLET MAGNET), none for a plain shot
    Ped* mpTarget;
    Sprite* mpTargetSprite; // identity of that body's sprite
    s32 mHand; // PLAN-VR: see Hand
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
    // Turn 1187: a pair of pistols fires its two shots twelve degrees either side of the line, as the original's does, while nobody
    // aims; aimed, both go to the one point. The magnet would bring them together again.
    const Weapon* pGun = pShooter->mSelectedWeapon;
    const bool pair = playerBullet && pGun && pGun->GetWeaponType() == weapon_type::dual_pistol && PortVRPlay::FiringHand() < 0;
    const s32 line = PortTwinStick::ShotAngle(pShooter, pShooter->GetRotation()).rValue;
    const s32 side = pair ? Diff(pBullet->mSprite->mRotation.rValue, line) : 0;
    const bool loose = pair && PortFrame3D::PairLoose();
    const bool magnet = !loose && PortStepInput::Option(PortStepInput::kBulletMagnet, PortSettings::BulletMagnet()) && playerBullet && pTargetSprite != nullptr;
    const bool shot3d = PortStepInput::Option(PortStepInput::kShot3D, PortSettings::Shot3D());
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
    // Turn 1068: every shot goes to the one point the reticle is on: the locked body's chest, else what is under the
    // crosshair (frame3d.cpp's TppShotAim). The heading is taken from the bullet's own spawn point, a quarter of a cell
    // ahead of the ped and for a machine pistol a little beside him, and with none of the shooter's own movement in it;
    // the shotgun keeps its spread about that line. A pair of pistols fired twelve degrees either side of it: both now
    // go to the point. The climb is what brings the bullet to the level the collision reads there (a body's feet, a
    // car's wheels, else the point itself), and the lift is what is left up to the point, for the picture.
    f32 slope = 0.0f, lift = 0.30f, reach = 5.0f;
    bool down = false;
    f32 aim[3], hitZ = 0.0f;
    if (PortFrame3D::TppShotAim(aim, &hitZ))
    {
        const Sprite* pBody = pShooter->GetSprite();
        const f32 bx = aim[0] - ToF(pBody->mXy.x), by = aim[1] - ToF(pBody->mXy.y);
        f32 dx = aim[0] - ToF(pSprite->mXy.x), dy = aim[1] - ToF(pSprite->mXy.y);
        reach = sqrtf(dx * dx + dy * dy);
        if (reach < 0.15f || dx * bx + dy * by <= 0.0f)
        {
            dx = bx, dy = by; // at arm's length: the bullet starts at the point or past it
            reach = reach < 0.15f ? 0.15f : reach;
        }
        const s32 want = Fix16::atan2_fixed(Fix16(dy), Fix16(dx)).rValue;
        const s32 spread = pBullet->mModel == objects::shotgun_bullet_192
                               ? Diff(pSprite->mRotation.rValue, PortTwinStick::ShotAngle(pShooter, pSprite->mRotation).rValue)
                               : (loose ? side : 0);
        const Ang16 heading(static_cast<s16>(((want + spread) % 1440 + 1440) % 1440), 0);
        pBullet->mObj3c->mAngle = heading;
        pSprite->set_ang_lazy(heading);
        if (shot3d)
        {
            slope = (hitZ - z0) / reach;
            slope = slope > kMaxSlope ? kMaxSlope : (slope < -kMaxSlope ? -kMaxSlope : slope);
            lift = aim[2] - (z0 + slope * reach);
            down = hitZ == aim[2] && aim[2] < z0 + 0.30f;
        }
    }
    else if (pair && !loose)
    {
        // No point to go to (a wall at the muzzle, his own feet): along the line, and not twelve degrees off it.
        const Ang16 heading(static_cast<s16>(line), 0);
        pBullet->mObj3c->mAngle = heading;
        pSprite->set_ang_lazy(heading);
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
    s.mX0 = ToF(pSprite->mXy.x);
    s.mY0 = ToF(pSprite->mXy.y);
    s.mZ0 = z0;
    s.mSlope = shot3d ? slope : 0.0f;
    s.mLift = lift;
    s.mReach = reach;
    s.mbDown = down;
    s.mAge = 0;
    s.mHand = side != 0 ? (side > 0 ? 0 : 1) : PortVRPlay::FiringHand(); // drawn from the barrel on its own side
    s.mpTarget = magnet ? pTarget : nullptr;
    s.mpTargetSprite = magnet ? const_cast<Sprite*>(pTargetSprite) : nullptr;
    if (getenv("REG2_3D_SHOTDBG"))
    {
        fprintf(stderr, "[shotdbg] shot model %d from %.2f %.2f at %d of 1440 z %.2f: climb %.3f a cell (%.3f a step at %.2f)%s%s\n",
                pBullet->mModel, ToF(pSprite->mXy.x), ToF(pSprite->mXy.y), pSprite->mRotation.rValue, z0, s.mSlope, s.mSlope * speed, speed,
                pTargetSprite ? " at the locked body" : " along the view", magnet ? ", magnetised" : (loose ? ", a pair apart" : ""));
    }
    // reG2-3D (turn 831): the magnet's own numbers: the flight's timer (25 steps and 5 cells in the original)
    if (getenv("REG2_3D_AIMDBG") && magnet)
    {
        fprintf(stderr, "[aimdbg] magnet: model %d timer %d (the original's 25) on the locked body\n", pBullet->mModel,
                pBullet->mObj3c->mNextDefinitionTimer);
    }
    return shot3d || loose; // what is loosed off is not helped onto a body either
}

// The shot's z on its line: the spawn z plus the slope over the horizontal distance it has actually travelled. The
// bullets slow a little each step (mSpeed + mFriction), so this keeps the shot on the straight line to its aim point
// (a climb per step steepened as the horizontal speed dropped). A level shot (slope 0) keeps the game's own z.
f32 ShotZ(const Shot& s)
{
    if (s.mSlope == 0.0f || !s.mpSprite)
    {
        return s.mpSprite ? ToF(s.mpSprite->mZpos) : s.mZ0;
    }
    const f32 dx = ToF(s.mpSprite->mXy.x) - s.mX0;
    const f32 dy = ToF(s.mpSprite->mXy.y) - s.mY0;
    const f32 z = s.mZ0 + s.mSlope * sqrtf(dx * dx + dy * dy);
    return z < 0.0f ? 0.0f : (z > 7.9f ? 7.9f : z); // the level's own height
}

// Turn 1068: a shot aimed at the ground ends there. The game knows no ground for a bullet: it slid on along the road past
// the crosshair until its time was up. The end is the game's own, the definition's timer run out (a pellet's sparks); a
// rocket goes off, as it does at a wall. True when the shot was ended.
bool EndOnGround(const Shot& s)
{
    const f32 dx = ToF(s.mpSprite->mXy.x) - s.mX0;
    const f32 dy = ToF(s.mpSprite->mXy.y) - s.mY0;
    // A little past the point, so that a wall right behind it is still the game's to hit.
    if (!s.mbDown || dx * dx + dy * dy < (s.mReach + 0.12f) * (s.mReach + 0.12f) || s.mpObject->mObj3c->mNextDefinitionTimer <= 0)
    {
        return false;
    }
    if (s.mModel == objects::rocket_bullet_128)
    {
        const s32 owner = s.mpObject->GetPedRefIdx();
        const f32 back = s.mReach / sqrtf(dx * dx + dy * dy); // the step it flew past the point is taken back
        Object* pExplosion = gObject_5C->CreateExplosion(Fix16(s.mX0 + dx * back), Fix16(s.mY0 + dy * back), s.mpSprite->mZpos, Ang16(0),
                                                         explosion_type::small_18, gPedRefTable_7F8->GetPedId(owner));
        if (pExplosion)
        {
            pExplosion->SetDamageOwner(owner);
        }
    }
    s.mpObject->mObj3c->mNextDefinitionTimer = 1;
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
        // reG2-3D (turn 831): BULLET MAGNET's turn towards the body and its flight's length
        if (s.mpTarget)
        {
            Steer(s);
        }
        if (s.mSlope != 0.0f)
        {
            // Every step's z comes from the spawn and the horizontal distance flown, not from the last step's z: no
            // rounding drift, a slope the game's own probe wrote over the sprite's z cannot pull the flight off its
            // line, and the game's slowing bullets (mSpeed + mFriction) stay on the line to the aim point.
            const f32 z = ShotZ(s);
            s.mpSprite->set_z_lazy(Fix16(z));
            static const bool sDbg = getenv("REG2_3D_SHOTDBG2") != nullptr;
            if (sDbg && (s.mAge == 5 || s.mAge == 15))
            {
                fprintf(stderr, "[shotdbg] age %d: z %.3f (left at %.3f, %.3f a cell)\n", s.mAge, z, s.mZ0, s.mSlope);
            }
        }
        if (EndOnGround(s))
        {
            s.mbDown = false; // once; its picture is over by the next step
        }
        i++;
    }
}

bool Flight(const Sprite* pSprite, f32* pZ, f32* pDz, f32* pLift)
{
    for (s32 i = 0; i < sNumShots; i++)
    {
        const Shot& s = sShots[i];
        if (s.mpSprite == pSprite && Alive(s))
        {
            if (pZ)
            {
                *pZ = s.mSlope != 0.0f ? ShotZ(s) : ToF(pSprite->mZpos);
            }
            if (pDz)
            {
                *pDz = s.mSlope;
            }
            if (pLift)
            {
                *pLift = s.mLift;
            }
            return true;
        }
    }
    return false;
}

bool Line(const Sprite* pSprite, f32 from[3], f32* pReach, bool* pDown)
{
    for (s32 i = 0; i < sNumShots; i++)
    {
        const Shot& s = sShots[i];
        if (s.mpSprite == pSprite && Alive(s))
        {
            from[0] = s.mX0;
            from[1] = s.mY0;
            from[2] = s.mZ0;
            *pReach = s.mReach;
            *pDown = s.mbDown;
            return true;
        }
    }
    return false;
}

s32 Hand(const Sprite* pSprite)
{
    for (s32 i = 0; i < sNumShots; i++)
    {
        if (sShots[i].mpSprite == pSprite && Alive(sShots[i]))
        {
            return sShots[i].mHand;
        }
    }
    return -1;
}

bool FlameWay(Ped* pShooter, const Sprite* pFlame, Fix16* pRun, Fix16* pClimb, Fix16* pPicture)
{
    if (!PortStepInput::Option(PortStepInput::kShot3D, PortSettings::Shot3D()) || !PortFrame3D::TppActive() || !pShooter || pShooter != PortTwinStick::OnFootPlayer())
    {
        return false;
    }
    const Sprite* pBody = pShooter->GetSprite();
    const f32 body[2] = {ToF(pBody->mXy.x), ToF(pBody->mXy.y)};
    f32 aim[3], hitZ = 0.0f, slope = 0.0f, picture = 0.0f;
    if (PortFrame3D::TppShotAim(aim, &hitZ))
    {
        const f32 away = hypotf(aim[0] - body[0], aim[1] - body[1]);
        f32 muzzle[3] = {body[0], body[1], ToF(pBody->mZpos) + 0.22f};
        float from[3];
        if (PortFrame3D::StepMuzzle(pBody, from)) // in a replay the recorded gun's
        {
            memcpy(muzzle, from, sizeof(muzzle));
        }
        const f32 left = away - hypotf(muzzle[0] - body[0], muzzle[1] - body[1]);
        slope = (hitZ - ToF(pFlame->mZpos)) / fmaxf(away, 0.15f);
        picture = (aim[2] - muzzle[2]) / fmaxf(left, 0.15f);
    }
    else
    {
        // Nothing under the crosshair to aim at (right at his feet): along the view.
        picture = PortFrame3D::ViewSlope();
        slope = picture;
    }
    slope = fmaxf(-kMaxSlope, fminf(kMaxSlope, slope));
    picture = fmaxf(-kMaxSlope, fminf(kMaxSlope, picture));
    // As long a stream whichever way it goes.
    const f32 run = 1.0f / sqrtf(1.0f + picture * picture);
    *pRun = Fix16(run);
    *pClimb = Fix16(0.1f * run * slope);
    *pPicture = Fix16(picture);
    return true;
}

Fix16 FlameFloor(Fix16 x, Fix16 y, Fix16 from, Fix16 to)
{
    f32 z = fminf(ToF(to), 7.9f);
    // The top of the first block under where it was.
    for (s32 at = static_cast<s32>(floorf(ToF(from) + 0.02f)) - 1; gMap_0x370 && at >= 0 && at < 8; at--)
    {
        const gmp_block_info* pBlock = gMap_0x370->GetBlock(static_cast<s32>(floorf(ToF(x))), static_cast<s32>(floorf(ToF(y))), at);
        if (pBlock && !IS_AIR_TYPE(pBlock->mSlopeType))
        {
            z = fmaxf(z, static_cast<f32>(at + 1));
            break;
        }
    }
    return Fix16(fmaxf(z, 0.0f));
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
bool Flight(const Sprite* pSprite, f32* pZ, f32* pDz, f32* pLift)
{
    (void)pSprite;
    (void)pZ;
    (void)pDz;
    (void)pLift;
    return false;
}
bool Line(const Sprite* pSprite, f32 from[3], f32* pReach, bool* pDown)
{
    (void)pSprite;
    (void)from;
    (void)pReach;
    (void)pDown;
    return false;
}
s32 Hand(const Sprite* pSprite)
{
    (void)pSprite;
    return -1;
}
bool FlameWay(Ped* pShooter, const Sprite* pFlame, Fix16* pRun, Fix16* pClimb, Fix16* pPicture)
{
    (void)pShooter;
    (void)pFlame;
    (void)pRun;
    (void)pClimb;
    (void)pPicture;
    return false;
}
Fix16 FlameFloor(Fix16 x, Fix16 y, Fix16 from, Fix16 to)
{
    (void)x;
    (void)y;
    (void)from;
    return to;
}
void Reset()
{
}
} // namespace PortShot3D
#endif
