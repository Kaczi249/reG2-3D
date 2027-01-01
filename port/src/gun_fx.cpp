#include "gun_fx.hpp"
#include "Car.hpp"
#include "Game.hpp"
#include "ObjectDefinitions.hpp"
#include "Ped.hpp"
#include "Weapon.hpp"
#include "char.hpp"
#include "ped_graphic_type.hpp"
#include "enums.hpp"
#include "rng.hpp"
#include "sprite.hpp"
#include "frame_loop.hpp"
#include "settings.hpp"
#include "twin_stick.hpp"
// reG2-3D (turn 632): view.hpp is gone - the particles are PortParticles quads, placed by the renderer.
#include "view.hpp"
#include <math.h>
#include <string.h>

#if defined(GTA2_PORT_SDL)
// reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code - the gun's barrel end for the muzzle smoke
#include "../3D/models3d_draw.hpp"
#include "../vr/xr_session.hpp" // reG2-3D (PLAN-VR)
#include "../vr/vr_play.hpp"
#include "Player.hpp"
// reG2-3D (turn 632): the shared effect particle layer (PortParticles) - one quad list for both views.
#include "particles.hpp"
#include "../3D/particles3d.hpp" // reG2-3D (turn 1168)
#endif

namespace PortGunFx
{
namespace
{
// Heat in shots: each shot adds one, it cools by kCool a second. The machine guns (10 shots a second) smoke after
// about 30 in a row, as the design document has it; slower guns cool as fast as they heat. Sizes in blocks, times in seconds.
const f32 kCool = 3.0f;
const f32 kHot = 20.0f, kMaxHeat = 33.0f;
// The smoke moves as the game's cigarette smoke (Particle_4C state 10, UpdateAttachedEmitter_state_9_10), a puff a tick
// at its 30 ticks a second, but lighter and gone in a second, hardly rising.
const f32 kTick = 1.0f / 30.0f;
const s32 kPuffTicks = 30;
const f32 kTrail = 20.0f; // puffs more a block the muzzle moves, so that a gun on the run leaves no gaps
const f32 kCasingLife = 12.0f, kCasingFade = 1.0f; // on the ground a while, as the game's blood (800 ticks)
const f32 kGravity = 6.0f;

const s32 kMaxGuns = 16;
const s32 kMaxPuffs = 512;
const s32 kMaxCasings = 48;
const s32 kMaxSeen = 64;

struct Gun
{
    const Sprite* mpSprite;
    s16 mId;
    const Weapon* mpWeapon; // NULL: a car's guns
    f32 mHeat; // at mLast
    f64 mLast;
    f32 mPuffs; // ticks of smoke due
    u32 mSeed, mCount;
    f32 mLastX[2], mLastY[2]; // the muzzles at the last frame that smoked
    bool mSmoked;
};

struct Puff
{
    f32 mX, mY, mZ;
    // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
    f32 mHeight; // the muzzle's height above the ground: where the 3D view starts the smoke
    Ang16 mAngle; // the gun's when it came out
    s32 mLayer; // the shooter's (PortView::LayerOf)
    f64 mBorn;
    u32 mSeed;
};

struct Casing
{
    f32 mX, mY, mZ, mVx, mVy, mVz; // mZ: its height above the ground
    f32 mGround;
    s32 mLayer; // the shooter's (PortView::LayerOf)
    f64 mBorn;
    u32 mSeed;
    s32 mBounces;
    f32 mAngle, mSpin; // its length's on the screen, in radians, and how fast it turns
    f32 mTumble; // end over end in the air
    bool mShell; // a shotgun's: red, with a brass end
    f32 mSize; // reG2-3D (PLAN-VR): against the size the views from above need
};

struct Seen
{
    const Sprite* mpSprite;
    s16 mId;
    s32 mTick;
};

Gun sGuns[kMaxGuns];
s32 sNumGuns;
Puff sPuffs[kMaxPuffs];
s32 sNumPuffs;
Casing sCasings[kMaxCasings];
s32 sNumCasings;
Seen sSeen[kMaxSeen];
s32 sNextSeen;
f64 sLastSeconds = -1.0;
u32 sShots;

// Hashed value in [0, 1) for item i of a seed.
f32 Hash(u32 seed, u32 i)
{
    u32 h = seed * 0x9E3779B1u ^ i * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return (h & 0xFFFFFF) / 16777216.0f;
}

f32 Clamp01(f32 v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

bool Alive(const Sprite* pSprite, s16 id)
{
    return pSprite->mInstanceId == id &&
           (pSprite->mSpriteTypeEnum == sprite_types_enum::ped_3 || pSprite->mSpriteTypeEnum == sprite_types_enum::car_2);
}

// A point of the shooter's, (x, y) in its own frame (y ahead), in the world.
void Place(const Sprite* pSprite, f32 x, f32 y, f32* pX, f32* pY)
{
    Fix16_Point p;
    p.x = Fix16(x);
    p.y = Fix16(y);
    p.RotateByAngle(pSprite->mRotation);
    *pX = pSprite->mXy.x.ToFloat() + p.x.ToFloat();
    *pY = pSprite->mXy.y.ToFloat() + p.y.ToFloat();
}

// reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
// The shooter's guns: their muzzles and ejection ports, the side the casings fly to and how high above the ground
// the muzzle is. A ped's muzzle is the end of the barrel the 3D view drew (PortModels3DDraw::PedMuzzle; the old
// estimate was a point 0.2 blocks ahead of the sprite at a fixed height, which put the smoke at his belly), a
// car's at its two front corners.
struct Muzzle
{
    f32 mX, mY, mPortX, mPortY, mSideX, mSideY, mAheadX, mAheadY, mHeight; // reG2-3D: mHeight added
};

// reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
s32 Muzzles(const Sprite* pSprite, Muzzle* pOut)
{
    f32 ox, oy;
    Place(pSprite, 0.0f, 0.0f, &ox, &oy);
    if (pSprite->mSpriteTypeEnum == sprite_types_enum::car_2)
    {
        const Car* pCar = pSprite->mCarBcPtr;
        const f32 halfW = pCar->GetCarWidth().ToFloat() * 0.5f - 1.0f / 32.0f;
        const f32 halfH = pCar->GetCarHeight().ToFloat() * 0.5f + 0.2f + 1.0f / 64.0f;
        for (s32 i = 0; i < 2; i++)
        {
            const f32 side = i ? -1.0f : 1.0f;
            Muzzle& m = pOut[i];
            Place(pSprite, side * halfW, halfH, &m.mX, &m.mY);
            Place(pSprite, side * halfW, halfH - 0.25f, &m.mPortX, &m.mPortY);
            Place(pSprite, side, 0.0f, &m.mSideX, &m.mSideY);
            Place(pSprite, 0.0f, 1.0f, &m.mAheadX, &m.mAheadY);
            m.mSideX -= ox, m.mSideY -= oy, m.mAheadX -= ox, m.mAheadY -= oy;
            // reG2-3D: a car's guns sit in its front corners, 0.30 blocks up.
            m.mHeight = 0.30f;
        }
        return 2;
    }
    const Char* pChar = pSprite->AsCharB4();
    if (!pChar)
    {
        return 0;
    }
    const Fix16_Point lead = PortTwinStick::ShotLead(pChar);
    const f32 lx = lead.x.ToFloat(), ly = lead.y.ToFloat();
    Muzzle& m = pOut[0];
    // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
    // The muzzle the 3D view drew the gun's barrel ending at (port/3D/models3d_draw.cpp PedMuzzle), so the smoke
    // comes out of the barrel; the old estimate stays for a body drawn as a sprite.
    float muzzle[3];
    const float body[2] = {pSprite->mXy.x.ToFloat(), pSprite->mXy.y.ToFloat()};
    if (PortModels3DDraw::PedMuzzle(pSprite, muzzle, false, body))
    {
        m.mX = muzzle[0];
        m.mY = muzzle[1];
        const f32 height = muzzle[2] - pSprite->mZpos.ToFloat();
        m.mHeight = height > 0.05f ? height : 0.05f;
    }
    else
    {
        // No 3D body drawn for him (top-down, or a sprite standing in for the model): the old estimate.
        Place(pSprite, -0.05f, 0.2f, &m.mX, &m.mY);
        m.mHeight = 0.32f;
    }
    Place(pSprite, -0.09f, 0.06f, &m.mPortX, &m.mPortY);
    Place(pSprite, -1.0f, 0.0f, &m.mSideX, &m.mSideY);
    Place(pSprite, 0.0f, 1.0f, &m.mAheadX, &m.mAheadY);
    m.mX += lx, m.mY += ly, m.mPortX += lx, m.mPortY += ly;
    m.mSideX -= ox, m.mSideY -= oy, m.mAheadX -= ox, m.mAheadY -= oy;
    return 1;
}

// The weapon a ped holds, as Ped::GetWeaponFromPed picks it on foot; NULL for a car.
const Weapon* WeaponOf(const Sprite* pSprite)
{
    const Char* pChar = pSprite->mSpriteTypeEnum == sprite_types_enum::ped_3 ? pSprite->AsCharB4() : NULL;
    const Ped* pPed = pChar ? pChar->get_ped() : NULL;
    return pPed ? (pPed->mBf21C.bWeaponChosen ? pPed->mpWeapon : pPed->mSelectedWeapon) : NULL;
}

// Whether the gun is in the shooter's hands on screen: a car's always; a ped's while it holds that weapon and its frame
// shows a gun (Char::UpdateAnimState: walking or running armed, or standing while it fires).
bool InHand(const Gun& g)
{
    if (!Alive(g.mpSprite, g.mId))
    {
        return false;
    }
    if (!g.mpWeapon)
    {
        return true;
    }
    const Char* pChar = g.mpSprite->AsCharB4();
    const Ped* pPed = pChar ? pChar->get_ped() : NULL;
    if (!pPed || WeaponOf(g.mpSprite) != g.mpWeapon)
    {
        return false;
    }
    const s32 base = pPed->mGraphicType == ped_graphic_type::civilian_0 ? 0 : (pPed->mGraphicType == ped_graphic_type::cop_2 ? 316 : 158);
    const s32 frame = g.mpSprite->mTypeSpriteIdx - base;
    return (frame >= 37 && frame <= 52) || frame == 139;
}

f32 HeatAt(const Gun& g, f64 now)
{
    const f32 heat = g.mHeat - kCool * static_cast<f32>(now - g.mLast);
    return heat > 0.0f ? heat : 0.0f;
}

void Clear()
{
    sNumGuns = sNumPuffs = sNumCasings = 0;
}

void EmitPuffs(Gun& g, f64 now, f32 dt)
{
    if (HeatAt(g, now) < kHot || !InHand(g))
    {
        g.mPuffs = 0.0f;
        g.mSmoked = false;
        return;
    }
    Muzzle m[2];
    s32 n = Muzzles(g.mpSprite, m);
    // reG2-3D (PLAN-VR): both guns of the pair he has in his hands smoke
    float left[3];
    if (n == 1 && PortVRPlay::TwoGuns(g.mpSprite->AsCharB4()->get_ped()) && PortModels3DDraw::PedMuzzle(g.mpSprite, left, true))
    {
        m[1] = m[0];
        m[1].mX = left[0];
        m[1].mY = left[1];
        m[1].mHeight = fmaxf(left[2] - g.mpSprite->mZpos.ToFloat(), 0.05f);
        n = 2;
    }
    if (!g.mSmoked)
    {
        for (s32 i = 0; i < n; i++)
        {
            g.mLastX[i] = m[i].mX, g.mLastY[i] = m[i].mY;
        }
        g.mSmoked = true;
    }
    const f32 moved = n ? fminf(hypotf(m[0].mX - g.mLastX[0], m[0].mY - g.mLastY[0]), 1.0f) : 0.0f;
    const f32 due = dt / kTick + kTrail * moved;
    g.mPuffs += due;
    while (g.mPuffs >= 1.0f)
    {
        g.mPuffs -= 1.0f;
        const u32 k = g.mCount++;
        if (!n || sNumPuffs == kMaxPuffs)
        {
            continue;
        }
        // Anywhere on the way the muzzle came since the last frame, a little off it: a gun on the move leaves a ragged
        // trail, not a row of dots.
        const s32 i = k % n;
        const f32 along = Hash(g.mSeed, k * 4), a = Hash(g.mSeed, k * 4 + 1) * 6.2831853f, r = 0.02f * Hash(g.mSeed, k * 4 + 2);
        Puff& p = sPuffs[sNumPuffs++];
        p.mX = g.mLastX[i] + (m[i].mX - g.mLastX[i]) * along + r * cosf(a);
        p.mY = g.mLastY[i] + (m[i].mY - g.mLastY[i]) * along + r * sinf(a);
        p.mZ = g.mpSprite->mZpos.ToFloat();
        // reG2-3D (docs-3d/UPSTREAM-3D.md): 3D/TPP change to the upstream code
        // The smoke starts at the muzzle the 3D view drew (the barrel's own end, at the height the arm carries it):
        // a car's guns sit in its front corners at 0.30, a ped's gun in his hands wherever he holds it.
        p.mHeight = m[i].mHeight;
        p.mAngle = g.mpSprite->mRotation;
        p.mLayer = PortView::LayerOf(g.mpSprite);
        p.mBorn = now - g.mPuffs / due * dt;
        p.mSeed = g.mSeed ^ k * 0x27D4EB2Du;
    }
    for (s32 i = 0; i < n; i++)
    {
        g.mLastX[i] = m[i].mX, g.mLastY[i] = m[i].mY;
    }
}

void Update()
{
    const f64 now = PortFrameLoop::WorldSeconds();
    if (now < sLastSeconds - 0.001 || now - sLastSeconds > 2.0)
    {
        sNumPuffs = sNumCasings = 0;
    }
    const f32 dt = sLastSeconds < 0.0 ? 0.0f : fminf(fmaxf(static_cast<f32>(now - sLastSeconds), 0.0f), 0.25f);
    sLastSeconds = now;

    s32 kept = 0;
    for (s32 i = 0; i < sNumGuns; i++)
    {
        Gun g = sGuns[i];
        EmitPuffs(g, now, dt);
        if (HeatAt(g, now) > 0.0f)
        {
            sGuns[kept++] = g;
        }
    }
    sNumGuns = kept;

    kept = 0;
    for (s32 i = 0; i < sNumPuffs; i++)
    {
        if (now - sPuffs[i].mBorn < kPuffTicks * kTick)
        {
            sPuffs[kept++] = sPuffs[i];
        }
    }
    sNumPuffs = kept;

    kept = 0;
    for (s32 i = 0; i < sNumCasings; i++)
    {
        Casing c = sCasings[i];
        if (now - c.mBorn >= kCasingLife)
        {
            continue;
        }
        c.mX += c.mVx * dt;
        c.mY += c.mVy * dt;
        c.mAngle += c.mSpin * dt;
        if (c.mZ > 0.0f || c.mVz > 0.0f)
        {
            c.mTumble += 20.0f * dt;
            c.mVz -= kGravity * dt;
            c.mZ += c.mVz * dt;
            if (c.mZ <= 0.0f)
            {
                // A few bounces, each lower, then it stops where it lies.
                c.mZ = 0.0f;
                c.mVz = c.mBounces < 3 ? -c.mVz * (0.55f - 0.05f * c.mBounces) : 0.0f;
                c.mVz = c.mVz > 0.12f ? c.mVz : 0.0f;
                c.mVx *= 0.6f;
                c.mVy *= 0.6f;
                c.mSpin *= 0.5f;
                c.mTumble = 0.0f;
                c.mBounces++;
            }
        }
        else if (c.mVx != 0.0f || c.mVy != 0.0f)
        {
            const f32 slow = expf(-25.0f * dt);
            c.mVx *= slow;
            c.mVy *= slow;
            c.mSpin *= slow;
            if (c.mVx * c.mVx + c.mVy * c.mVy < 0.03f * 0.03f)
            {
                c.mVx = c.mVy = c.mSpin = 0.0f;
            }
        }
        sCasings[kept++] = c;
    }
    sNumCasings = kept;
}

// reG2-3D (turn 632): LayerOf is gone - a particle's layer is its quad's height, but none under the shooter's (Quad::mLayer).
// One tick of a puff's drift, as state 10 moves it in a shorter life: 3/1024 of a block along the gun, then turned by
// up to about 115 degrees (Fix16_To_Ang16 of -2 to 1), then 1/1024 a tick the way its own sprite faces (angle 0, the
// same for all: the wind), rising slightly.
void Step(const Puff& p, s32 tick, f32* pDx, f32* pDy, f32* pDz)
{
    Ang16 angle = p.mAngle;
    Fix16 radius = Fix16(3.0f / 1024.0f);
    if (tick > 6 && tick < 18)
    {
        static const s32 kJitter[8] = {-2, -1, -1, 0, 0, 0, 1, 1}; // (get_int(8) - 4) / 2
        angle = angle + Ang16::Fix16_To_Ang16(Fix16(kJitter[static_cast<s32>(Hash(p.mSeed, tick) * 8.0f)]));
    }
    else if (tick >= 18)
    {
        angle = Ang16(0);
        radius = Fix16(1.0f / 1024.0f);
    }
    Fix16 x, y;
    Ang16::PolarToCartesian_41FC20(angle, radius, x, y);
    *pDx = x.ToFloat();
    *pDy = y.ToFloat();
    *pDz = tick > 6 ? 0.005f : 0.0f;
}

// reG2-3D (turn 632): a puff of muzzle smoke - the shared effect texture 0 (PortParticles) in every view, an
// effect quad in the 3D views and the same quad projected at the same cell in the classic top-down view.
void EmitPuff(const Puff& p, f64 now)
{
    const f32 ticks = static_cast<f32>(now - p.mBorn) / kTick;
    const s32 whole = static_cast<s32>(ticks);
    f32 x = p.mX, y = p.mY, z = p.mZ, dx = 0.0f, dy = 0.0f, dz = 0.0f;
    for (s32 t = 1; t <= whole + 1 && t <= kPuffTicks; t++)
    {
        Step(p, t, &dx, &dy, &dz);
        const f32 part = t <= whole ? 1.0f : ticks - whole;
        x += dx * part, y += dy * part, z += dz * part;
    }
    // reG2-3D (turn 632): the puff widens and thins as it drifts - one quad of the shared smoke texture.
    const f32 age = Clamp01(ticks / static_cast<f32>(kPuffTicks));
#if defined(GTA2_PORT_SDL)
    if (PortParticles3D::On())  // reG2-3D (turn 1168)
    {
        const f32 colour[3] = {0.55f, 0.55f, 0.58f};
        PortParticles3D::Lump(x, y, z + p.mHeight, 0.07f + 0.17f * age, static_cast<f32>(p.mSeed % 628u) * 0.01f, 0.15f + 0.8f * age, 0.0f, colour,
                              0.30f * (1.0f - age));
        return;
    }
#endif
    PortParticles::Quad q;
    q.mX = x;
    q.mY = y;
    q.mZ = z + p.mHeight;
    q.mWidth = 0.055f + 0.105f * age;
    q.mHeight = q.mWidth;
    q.mAngle = 0.0f;
    q.mColour[0] = 0.80f;
    q.mColour[1] = 0.80f;
    q.mColour[2] = 0.84f;
    q.mColour[3] = 0.40f * (1.0f - 0.72f * age);
    q.mLayer = p.mLayer;
    q.mTexture = 0;
    q.mAdditive = false;
    q.mFlat = false;
    q.mNoDepth = false;
    if (q.mColour[3] > 0.004f)
    {
        PortParticles::Emit(q);
    }
}

#if defined(GTA2_PORT_SDL)
// reG2-3D (turn 632): one casing as a PortParticles quad (texture 5, the shared spent casing) in every view: in the air at its height
// above the road, tumbling end over end, and lying flat on the ground once it stops.
void EmitCasing(const Casing& c, u32 a)
{
    // reG2-3D (turn 632): brass or a red shell, its length scaled by the tumble while it is in the air.
    const f32 len = (c.mShell ? 0.055f : 0.040f) * c.mSize;
    const f32 thick = (c.mShell ? 0.018f : 0.013f) * c.mSize;
    const bool inAir = c.mZ > 0.0f;
    // End over end in the air: it keeps its length but turns its open end to the camera.
    const f32 spin = inAir ? fmaxf(fabsf(cosf(c.mTumble)), 0.35f) : 1.0f;
    PortParticles::Quad q;
    q.mX = c.mX;
    q.mY = c.mY;
    q.mZ = c.mGround + (inAir ? c.mZ : 0.006f);
    q.mWidth = len * spin;
    q.mHeight = thick;
    q.mAngle = c.mAngle;
    q.mColour[0] = c.mShell ? 0.72f : 0.86f;
    q.mColour[1] = c.mShell ? 0.20f : 0.70f;
    q.mColour[2] = c.mShell ? 0.14f : 0.36f;
    q.mColour[3] = a * (1.0f / 255.0f);
    q.mLayer = c.mLayer;
    q.mTexture = 5;
    q.mAdditive = false;
    q.mFlat = !inAir;
    q.mNoDepth = false;
    PortParticles::Emit(q);
}

void EmitCasings(f64 now)  // reG2-3D
{
    // reG2-3D (turn 632): every casing still alive, faded out over its last second (EmitCasing above).
    for (s32 i = 0; i < sNumCasings; i++)
    {
        const Casing& c = sCasings[i];
        const f32 age = static_cast<f32>(now - c.mBorn);  // reG2-3D
        const u32 a = static_cast<u32>(Clamp01((kCasingLife - age) / kCasingFade) * 255.0f);
        if (a)  // reG2-3D
        {
            EmitCasing(c, a);
        }
    }
    // reG2-3D
}
#endif
} // namespace

void Shot(const Sprite* pShooter)
{
    if (!PortSettings::GunEffects() || !pShooter || !gObjectDefinitions)
    {
        return;
    }
    // reG2-3D: upstream asks for the shooter's layer here; ours is read from the map where it is used, below.
    // A network client simulates some ticks again: a shot it already saw comes back with the same tick.
    // reG2-3D (PLAN-VR): the two guns of a pair may fire in the same tick, each its own shot
    const bool left = PortVRPlay::FiringHand() == 0;
    const s32 tick = (gpRng ? gpRng->get_cur_rng() : 0) ^ (left ? 0x40000000 : 0);
    for (s32 i = 0; i < kMaxSeen; i++)
    {
        if (sSeen[i].mpSprite == pShooter && sSeen[i].mId == pShooter->mInstanceId && sSeen[i].mTick == tick)
        {
            return;
        }
    }
    const Seen seen = {pShooter, pShooter->mInstanceId, tick};
    sSeen[sNextSeen] = seen;
    sNextSeen = (sNextSeen + 1) % kMaxSeen;
    if (!Alive(pShooter, pShooter->mInstanceId))
    {
        return;
    }

    const f64 now = PortFrameLoop::WorldSeconds();
    const Weapon* pWeapon = WeaponOf(pShooter);
    Gun* pGun = NULL;
    for (s32 i = 0; i < sNumGuns && !pGun; i++)
    {
        pGun = sGuns[i].mpSprite == pShooter && sGuns[i].mId == pShooter->mInstanceId && sGuns[i].mpWeapon == pWeapon ? &sGuns[i] : NULL;
    }
    if (!pGun)
    {
        if (sNumGuns == kMaxGuns)
        {
            return;
        }
        pGun = &sGuns[sNumGuns++];
        pGun->mpSprite = pShooter;
        pGun->mId = pShooter->mInstanceId;
        pGun->mpWeapon = pWeapon;
        pGun->mHeat = 0.0f;
        pGun->mLast = now;
        pGun->mPuffs = 0.0f;
        pGun->mSeed = static_cast<u32>(reinterpret_cast<uintptr_t>(pShooter) >> 3) * 2654435761u ^ static_cast<u16>(pShooter->mInstanceId);
        pGun->mCount = 0;
        pGun->mSmoked = false;
    }
    pGun->mHeat = fminf(HeatAt(*pGun, now) + 1.0f, kMaxHeat);
    pGun->mLast = now;

    // The guns that fire bullets throw out casings, not the rocket launcher.
    if (pWeapon && pWeapon->mWeaponType == weapon_type::rocket)
    {
        return;
    }
    Muzzle m[2];
    const s32 n = Muzzles(pShooter, m);
    const f32 ground = pShooter->mZpos.ToFloat();
    for (s32 i = 0; i < n; i++)
    {
        const u32 k = sShots++;
        if (sNumCasings == kMaxCasings)
        {
            memmove(&sCasings[0], &sCasings[1], (kMaxCasings - 1) * sizeof(Casing)); // the oldest goes
            sNumCasings--;
        }
        Casing& c = sCasings[sNumCasings++];
        const f32 speed = 0.45f + 0.25f * Hash(0xCA5Eu, k * 4);
        const f32 back = 0.1f + 0.3f * Hash(0xCA5Eu, k * 4 + 1);
        c.mX = m[i].mPortX;
        c.mY = m[i].mPortY;
        c.mZ = m[i].mHeight; // reG2-3D
        c.mGround = ground;
        // reG2-3D (docs-3d/UPSTREAM-3D.md): from the map alone. Upstream's PR 251 asks PortView::LayerOf here, in the middle
        // of a game step, where it writes the shooter's cached box and the game's block search: an option of the picture
        // must not touch what a replay plays again.
        c.mLayer = PortView::LayerAt(pShooter->mXy.x.ToFloat(), pShooter->mXy.y.ToFloat(), ground, 0.3f);
        c.mVx = m[i].mSideX * speed - m[i].mAheadX * back;
        c.mVy = m[i].mSideY * speed - m[i].mAheadY * back;
        c.mVz = 0.8f + 0.3f * Hash(0xCA5Eu, k * 4 + 2);
        c.mBorn = now;
        c.mSeed = 0xCA5Eu ^ k * 0x165667B1u;
        c.mBounces = 0;
        const f32 turn = Hash(0xCA5Eu, k * 4 + 3);
        c.mAngle = atan2f(m[i].mAheadY, m[i].mAheadX) + turn - 0.5f;
        c.mSpin = (turn < 0.5f ? -1.0f : 1.0f) * (8.0f + 8.0f * turn);
        c.mTumble = 0.0f;
        c.mShell = pWeapon && pWeapon->mWeaponType == weapon_type::shotgun;
        c.mSize = 1.0f;
        float end[3], way[3];
        if (PortVR::Running() && gGame_0x40 && gGame_0x40->mLocalPlayer && gGame_0x40->mLocalPlayer->mPlayerPed &&
            gGame_0x40->mLocalPlayer->mPlayerPed->GetSprite() == pShooter && PortModels3DDraw::PedMuzzleRay(pShooter, end, way, nullptr, left))
        {
            // reG2-3D (PLAN-VR): out of the gun he holds before his own eyes, to its right and as small as it is: they flew past
            // the face, each as long as a hand.
            const f32 flat = fmaxf(sqrtf(way[0] * way[0] + way[1] * way[1]), 0.1f), slow = 0.5f * speed;
            const f32 side = left ? -1.0f : 1.0f; // the left gun is the right one's mirror image
            const f32 rightX = -way[1] / flat * side, rightY = way[0] / flat * side;
            c.mX = end[0] - way[0] * 0.035f + rightX * 0.004f;
            c.mY = end[1] - way[1] * 0.035f + rightY * 0.004f;
            c.mZ = fmaxf(end[2] - way[2] * 0.035f - ground, 0.02f);
            c.mVx = rightX * slow - way[0] * back * 0.3f;
            c.mVy = rightY * slow - way[1] * back * 0.3f;
            c.mVz *= 0.35f;
            c.mSize = 0.24f;
        }
    }
}

bool On(s32 layer)
{
    if (!PortSettings::GunEffects() || !gGame_0x40 || !gGame_0x40->mDrawPlayer || !gObjectDefinitions || layer < 1 || layer > 7)
    {
        Clear();
        return false;
    }
    return true;
}

// reG2-3D (turn 632): the casing atlas (PreRender/Quad/BuildCasings) is gone - EmitCasing above draws them.
void Reset()
{
    Clear();
    memset(sSeen, 0, sizeof(sSeen));
    sNextSeen = 0;
}

void DrawGround(s32 layer)
{
    if (!On(layer))
    {
        return;
    }
    if (layer == 1)
    {
        Update();
#if defined(GTA2_PORT_SDL)
        // reG2-3D (turn 632): the frame's casings, once, as shared quads (EmitCasings) drawn with their layer by
        // PortParticles::Draw2DLayer in the classic top-down view; the 3D views draw them as effect quads straight away.
        EmitCasings(PortFrameLoop::WorldSeconds());
#endif
    }  // reG2-3D
}

void DrawLayer(s32 layer)
{
    if (!On(layer))
    {
        return;
    }
#if defined(GTA2_PORT_SDL)
    // reG2-3D (turn 632): the frame's muzzle-smoke puffs, once, as shared quads of the smoke texture.
    if (layer == 1)
    {
        const f64 now = PortFrameLoop::WorldSeconds();
        for (s32 i = 0; i < sNumPuffs; i++)  // reG2-3D
        {
            EmitPuff(sPuffs[i], now);
        }
    }
    // reG2-3D
#endif
}
} // namespace PortGunFx
