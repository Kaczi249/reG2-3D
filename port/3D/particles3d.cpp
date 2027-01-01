#include "particles3d.hpp"
#include "../src/frame_loop.hpp"
#include "../src/png.hpp"
#include "../src/settings.hpp"
#include "map_0x370.hpp"
#include "frame3d.hpp"
#include "models3d_draw.hpp"
#include <algorithm>
#include <math.h>
#include <mutex>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace PortParticles3D
{
namespace
{
#if defined(__ANDROID__)
const int kMaxParticles = 1200;
const float kRate = 0.55f; // of the PC's numbers
#else
const int kMaxParticles = 4000;
const float kRate = 1.0f;
#endif
const int kMaxStains = 160;
const float kTwoPi = 6.2831853f;
const float kLightEvery = 0.12f; // seconds between two looks at the light on a particle

// Where the kinds lie in the picture, in tiles of an eighth.
const int kTiles = 8;
const int kFlameTile = 0, kFlameFrames = 32;
const int kGasTile = 32, kGasFrames = 16;
const int kSprayTile = 48; // eight
const int kGlowTile = 56, kSparkTile = 57, kStarTile = 58, kRingTile = 59, kStainTile = 60, kDropTile = 63;

enum Kind : unsigned char
{
    kGas,     // a lump, its shape by its age
    kFlame,   // stands on its place, a loop
    kSpray,   // many small drops
    kGlow,
    kStreak,  // a spark or a drop drawn out along its way
    kFlat,    // lies on the ground
};

struct Particle
{
    float mAt[3], mV[3];
    float mAge, mLife;
    float mSize0, mSize1;
    float mDrag, mFall;    // 1/s; cells/s^2 downwards (under 0 it rises)
    float mSwirl;          // cells/s^2 of the moving air
    float mRot, mSpin;
    float mHeat, mCool;    // at the start, and the share of the life after which it is cold
    float mFire;           // how bright what is hot is
    float mAdd;            // the share of the glow that covers nothing
    float mColour[3], mAlpha;
    float mIn, mOut;       // shares of the life: full from, going from
    float mStretch;        // seconds of its way a streak is long
    float mGround;
    float mLight[3], mLightAge;
    float mTrail;          // over 0: seconds to the next lump of smoke behind it
    unsigned int mSeed;
    Kind mKind;
    unsigned char mTile;
    unsigned char mLands;  // what becomes of it on the ground: 0 nothing, 1 stops, 2 goes out, 3 blood, 4 water, 5 bounces
    bool mSolid;           // stopped by walls
    bool mAtGun;           // a flash: whole right before the eye and over the gun it comes from
};

std::vector<Particle> sPool;
std::vector<Particle> sNow; // this frame's alone
int sStains;
double sSeconds = -1.0;
float sDt;
float sTime;
unsigned int sRng = 0x9E3779B9u;

float Rnd()
{
    sRng ^= sRng << 13;
    sRng ^= sRng >> 17;
    sRng ^= sRng << 5;
    return static_cast<float>(sRng >> 8) / 16777216.0f;
}

float Rnd(float from, float to)
{
    return from + (to - from) * Rnd();
}

float Hash(unsigned int seed, unsigned int i)
{
    unsigned int h = seed * 0x9E3779B1u ^ i * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return static_cast<float>(h & 0xFFFFFF) / 16777216.0f;
}

float Clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

float Smooth(float e0, float e1, float v)
{
    const float t = Clamp01((v - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

// A whole block of the map; a slope is not one, what flies low over it would stop in the air.
bool Solid(float x, float y, float z)
{
    if (!gMap_0x370 || z < 0.0f || z >= 8.0f || x < 0.0f || y < 0.0f || x >= 256.0f || y >= 256.0f)
    {
        return false;
    }
    const gmp_block_info* pBlock = gMap_0x370->GetBlock(static_cast<int>(x), static_cast<int>(y), static_cast<int>(z));
    return pBlock && !IS_AIR_TYPE(pBlock->mSlopeType) && (pBlock->mSlopeType >> 2) == 0;
}

float GroundUnder(float x, float y, float z)
{
    return fminf(PortFrame3D::StreetUnder(x, y, z), z);
}

void LightOn(Particle& p)
{
    static PortPass3D::Sun sSun;
    static double sSunOf = -2.0;
    if (sSunOf != sSeconds)
    {
        sSunOf = sSeconds;
        sSun = PortPass3D::EffectiveSun();
    }
    const PortPass3D::Vec3 lamps = PortPass3D::LightInAir(p.mAt[0], p.mAt[1], p.mAt[2]);
    // The sun goes through smoke and drops: half of it reaches the eye whichever side it comes from.
    const float hemi = 0.5f * sSun.mAmbientHemi, sun = 0.35f * sSun.mStrength;
    p.mLight[0] = sSun.mAmbient.mX + hemi * (sSun.mAmbientSky.mX + sSun.mAmbientGround.mX) + sun * sSun.mColour.mX + lamps.mX * 0.8f;
    p.mLight[1] = sSun.mAmbient.mY + hemi * (sSun.mAmbientSky.mY + sSun.mAmbientGround.mY) + sun * sSun.mColour.mY + lamps.mY * 0.8f;
    p.mLight[2] = sSun.mAmbient.mZ + hemi * (sSun.mAmbientSky.mZ + sSun.mAmbientGround.mZ) + sun * sSun.mColour.mZ + lamps.mZ * 0.8f;
    p.mLightAge = kLightEvery * (0.7f + 0.6f * Rnd());
}

Particle Make(Kind kind, float x, float y, float z)
{
    Particle p;
    memset(&p, 0, sizeof(p));
    p.mKind = kind;
    p.mAt[0] = x;
    p.mAt[1] = y;
    p.mAt[2] = z;
    p.mLife = 1.0f;
    p.mSize0 = p.mSize1 = 0.1f;
    p.mCool = 1.0f;
    p.mFire = 1.6f;
    p.mColour[0] = p.mColour[1] = p.mColour[2] = 1.0f;
    p.mAlpha = 1.0f;
    p.mIn = 0.05f;
    p.mOut = 0.5f;
    p.mGround = -100.0f;
    p.mRot = Rnd() * kTwoPi;
    p.mSeed = static_cast<unsigned int>(Rnd() * 16777216.0f);
    return p;
}

void Colour(Particle& p, float r, float g, float b)
{
    p.mColour[0] = r;
    p.mColour[1] = g;
    p.mColour[2] = b;
}

void Speed(Particle& p, float x, float y, float z)
{
    p.mV[0] = x;
    p.mV[1] = y;
    p.mV[2] = z;
}

void StepOne(Particle& p, float dt);

// `late`: how long before the end of this frame it was born.
void Add(Particle p, float late = 0.0f)
{
    if (static_cast<int>(sPool.size()) >= kMaxParticles)
    {
        return;
    }
    LightOn(p);
    if (late > 0.0f)
    {
        StepOne(p, late);
    }
    sPool.push_back(p);
}

void Stain(float x, float y, float ground)
{
    if (sStains >= kMaxStains)
    {
        for (Particle& p : sPool)
        {
            if (p.mKind == kFlat && p.mTile >= kStainTile && p.mTile < kDropTile && p.mAge < p.mLife * 0.9f)
            {
                p.mAge = p.mLife * 0.9f; // the oldest dries now
                break;
            }
        }
    }
    Particle s = Make(kFlat, x, y, ground);
    s.mTile = static_cast<unsigned char>(kStainTile + static_cast<int>(Rnd() * 2.999f));
    s.mSize0 = s.mSize1 = Rnd(0.05f, 0.17f);
    s.mLife = Rnd(14.0f, 22.0f);
    s.mIn = 0.002f;
    s.mOut = 0.8f;
    Colour(s, 0.34f, 0.012f, 0.010f);
    s.mAlpha = 0.92f;
    Add(s);
}

// What a drop does where it lands. True: it is gone.
std::vector<Particle> sBorn; // while the pool is walked
bool Land(Particle& p)
{
    p.mAt[2] = p.mGround + 0.004f;
    switch (p.mLands)
    {
        case 1:
            p.mV[0] = p.mV[1] = p.mV[2] = 0.0f;
            p.mFall = 0.0f;
            p.mLands = 0;
            return false;
        case 2:
            return true;
        case 3:
        case 4:
            sBorn.push_back(p);
            return true;
        case 5:
            if (p.mV[2] < 0.0f)
            {
                p.mV[2] *= -0.35f;
                p.mV[0] *= 0.6f;
                p.mV[1] *= 0.6f;
            }
            return false;
        default:
            if (p.mV[2] < 0.0f)
            {
                p.mV[2] = 0.0f;
            }
            return false;
    }
}

void StepOne(Particle& p, float dt)
{
    p.mAge += dt;
    p.mLightAge -= dt;
    p.mRot += p.mSpin * dt;
    const float drag = 1.0f / (1.0f + p.mDrag * dt);
    p.mV[0] *= drag;
    p.mV[1] *= drag;
    p.mV[2] = p.mV[2] * drag - p.mFall * dt;
    if (p.mSwirl > 0.0f)
    {
        // Eddies a third of a cell wide that neighbours share, so that they move as one body of air.
        const float a = p.mAt[0] * 5.1f + sTime * 1.3f, b = p.mAt[1] * 4.7f - sTime * 1.1f, c = p.mAt[2] * 5.7f - sTime * 2.1f;
        p.mV[0] += (sinf(b + 1.7f * sinf(c)) + 0.35f) * p.mSwirl * dt; // and a light wind
        p.mV[1] += (sinf(c + 1.7f * sinf(a)) - 0.15f) * p.mSwirl * dt;
        p.mV[2] += 0.5f * sinf(a + 1.7f * sinf(b)) * p.mSwirl * dt;
    }
    float to[3];
    for (int i = 0; i < 3; i++)
    {
        to[i] = p.mAt[i] + p.mV[i] * dt;
    }
    if (floorf(to[0]) != floorf(p.mAt[0]) || floorf(to[1]) != floorf(p.mAt[1]) || floorf(to[2]) != floorf(p.mAt[2]))
    {
        if (p.mSolid && Solid(to[0], to[1], to[2]) && !Solid(p.mAt[0], p.mAt[1], p.mAt[2]))
        {
            if (p.mLands >= 2 && p.mLands <= 4 && floorf(to[2]) == floorf(p.mAt[2]))
            {
                p.mAge = p.mLife; // a drop breaks on the wall
                return;
            }
            // Fire and smoke spread along it.
            for (int i = 0; i < 3; i++)
            {
                float side[3] = {p.mAt[0], p.mAt[1], p.mAt[2]};
                side[i] = to[i];
                if (Solid(side[0], side[1], side[2]))
                {
                    const float lost = fabsf(p.mV[i]);
                    p.mV[i] *= -0.10f;
                    to[i] = p.mAt[i];
                    p.mV[(i + 1) % 3] += lost * Rnd(-0.35f, 0.35f);
                    p.mV[(i + 2) % 3] += lost * Rnd(-0.20f, 0.40f);
                }
            }
        }
        if (p.mGround > -50.0f && (floorf(to[0]) != floorf(p.mAt[0]) || floorf(to[1]) != floorf(p.mAt[1])))
        {
            p.mGround = GroundUnder(to[0], to[1], fmaxf(to[2], p.mGround));
        }
    }
    memcpy(p.mAt, to, sizeof(to));
    if (p.mGround > -50.0f && p.mAt[2] < p.mGround + (p.mLands ? 0.0f : 0.02f))
    {
        if (Land(p))
        {
            p.mAge = p.mLife;
        }
    }
}

// The lumps that start as fire and end as smoke.
Particle HotLump(float x, float y, float z, float size0, float size1, float life, float heat, float cool, float shade, float alpha)
{
    Particle p = Make(kGas, x, y, z);
    p.mSize0 = size0;
    p.mSize1 = size1;
    p.mLife = life;
    p.mHeat = heat;
    p.mCool = cool;
    p.mAlpha = alpha;
    p.mSpin = Rnd(-0.9f, 0.9f);
    p.mSwirl = 1.1f;
    Colour(p, shade * 1.03f, shade, shade * 0.96f);
    return p;
}

void Spark(float x, float y, float z, float vx, float vy, float vz, float life, float size, float ground)
{
    Particle p = Make(kStreak, x, y, z);
    p.mTile = kSparkTile;
    Speed(p, vx, vy, vz);
    p.mDrag = 1.6f;
    p.mFall = 4.6f;
    p.mLife = life;
    p.mSize0 = size;
    p.mSize1 = size * 0.6f;
    p.mHeat = 1.15f;
    p.mCool = 1.7f;
    p.mFire = 3.2f;
    p.mAdd = 1.0f;
    p.mStretch = 0.030f;
    p.mIn = 0.0f;
    p.mOut = 0.55f;
    p.mGround = ground;
    p.mLands = 5;
    Add(p);
}

// How many of `perSecond` are due this frame, the rest kept for the next one.
struct Due
{
    float mLeft = 0.0f;
    int Take(float count)
    {
        mLeft += count;
        const int n = static_cast<int>(mLeft);
        mLeft -= static_cast<float>(n);
        return n > 200 ? 200 : n;
    }
};

struct Source
{
    const void* mKey;
    int mKind; // -1 a fire, else its JetKind
    int mFrame;
    Due mA, mB, mC;
    // A jet's: where its mouth was the frame before.
    bool mWas;
    float mMouth[3], mDir[3];
};
std::vector<Source> sSources;
int sFrame;

Source& SourceOf(const void* pKey, int kind)
{
    for (Source& s : sSources)
    {
        if (s.mKey == pKey && s.mKind == kind)
        {
            s.mWas = s.mWas && sFrame - s.mFrame <= 2;
            s.mFrame = sFrame;
            return s;
        }
    }
    Source s = {};
    s.mKey = pKey;
    s.mKind = kind;
    s.mFrame = sFrame;
    sSources.push_back(s);
    return sSources.back();
}

struct JetNow
{
    JetKind mKind;
    const void* mKey;
    const void* mMuzzleOf;
    float mAt[3], mDir[3], mAim[3];
    bool mAimed;
};
std::vector<JetNow> sJets;

struct FlashNow
{
    const void* mMuzzleOf;
    bool mLeft, mFirst;
    float mAt[3], mDir[3], mAge, mPower;
};
std::vector<FlashNow> sFlashes;

void FlameJetFrom(const float at[3], const float dir[3], float late, float ground)
{
    const float speed = 3.1f * Rnd(0.93f, 1.07f);
    const float loose = 0.10f;
    Particle p = HotLump(at[0], at[1], at[2], Rnd(0.030f, 0.045f), Rnd(0.24f, 0.36f), Rnd(0.46f, 0.66f), 1.25f, 1.25f, 0.16f, 0.80f);
    Speed(p, dir[0] * speed + Rnd(-loose, loose), dir[1] * speed + Rnd(-loose, loose), dir[2] * speed + Rnd(-loose, loose));
    p.mDrag = 0.9f;
    p.mFall = -0.55f; // its own heat lifts the end of it
    p.mSwirl = 2.2f;
    p.mFire = 1.9f;
    p.mAdd = 0.55f;
    p.mIn = 0.0f;
    p.mOut = 0.62f;
    p.mSolid = true;
    p.mGround = ground;
    Add(p, late);
}

void JetsLeave()
{
    for (const JetNow& jet : sJets)
    {
        Source& s = SourceOf(jet.mKey, jet.mKind);
        float mouth[3] = {jet.mAt[0], jet.mAt[1], jet.mAt[2]};
        float dir[3] = {jet.mDir[0], jet.mDir[1], jet.mDir[2]};
        float barrel[3];
        // The bodies of this frame are posed by now, as for the shots' flashes.
        const bool gun = jet.mMuzzleOf && PortModels3DDraw::PedMuzzleRay(jet.mMuzzleOf, mouth, barrel);
        if (gun && jet.mAimed)
        {
            const float to[3] = {jet.mAim[0] - mouth[0], jet.mAim[1] - mouth[1], jet.mAim[2] - mouth[2]};
            const float reach = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
            if (reach > 0.25f && to[0] * dir[0] + to[1] * dir[1] + to[2] * dir[2] > 0.7f * reach)
            {
                for (int i = 0; i < 3; i++)
                {
                    dir[i] = to[i] / reach;
                }
            }
        }
        const bool was = s.mWas;
        const float ground = GroundUnder(mouth[0], mouth[1], mouth[2]);
        const auto from = [&](float late, float at[3], float way[3]) {
            const float t = was && sDt > 0.0f ? 1.0f - late / sDt : 1.0f;
            for (int i = 0; i < 3; i++)
            {
                at[i] = was ? s.mMouth[i] + (mouth[i] - s.mMouth[i]) * t : mouth[i];
                way[i] = was ? s.mDir[i] + (dir[i] - s.mDir[i]) * t : dir[i];
            }
        };
        float at[3], way[3];
        if (jet.mKind == kFlameJet)
        {
            for (int n = s.mA.Take(150.0f * kRate * sDt); n > 0; n--)
            {
                const float late = Rnd() * sDt;
                from(late, at, way);
                FlameJetFrom(at, way, late, ground);
            }
            for (int n = s.mB.Take(26.0f * kRate * sDt); n > 0; n--)
            {
                // Burning drops that fall out of it.
                from(0.0f, at, way);
                Spark(at[0], at[1], at[2], way[0] * 2.8f + Rnd(-0.3f, 0.3f), way[1] * 2.8f + Rnd(-0.3f, 0.3f), way[2] * 2.8f + Rnd(-0.2f, 0.4f),
                      Rnd(0.25f, 0.6f), 0.022f, ground);
            }
            // The mouth itself glows.
            Particle glow = Make(kGlow, mouth[0] + dir[0] * 0.03f, mouth[1] + dir[1] * 0.03f, mouth[2] + dir[2] * 0.03f);
            glow.mTile = kGlowTile;
            glow.mSize0 = glow.mSize1 = Rnd(0.10f, 0.14f);
            glow.mHeat = 1.1f;
            glow.mCool = 100.0f;
            glow.mAdd = 1.0f;
            glow.mAlpha = 0.6f;
            glow.mIn = 0.0f;
            sNow.push_back(glow);
        }
        else
        {
            for (int n = s.mA.Take(170.0f * kRate * sDt); n > 0; n--)
            {
                const float late = Rnd() * sDt;
                from(late, at, way);
                const bool drop = Rnd() < 0.45f;
                Particle p = Make(drop ? kStreak : kSpray, at[0], at[1], at[2]);
                p.mTile = static_cast<unsigned char>(drop ? kDropTile : kSprayTile + static_cast<int>(Rnd() * 7.999f));
                const float speed = Rnd(3.0f, 3.4f), loose = 0.13f;
                Speed(p, way[0] * speed + Rnd(-loose, loose), way[1] * speed + Rnd(-loose, loose), way[2] * speed + 1.0f + Rnd(-loose, loose));
                p.mFall = 3.6f;
                p.mDrag = 0.10f;
                p.mLife = 1.6f;
                p.mSize0 = drop ? 0.030f : 0.07f;
                p.mSize1 = drop ? 0.045f : Rnd(0.40f, 0.62f);
                p.mStretch = 0.055f;
                Colour(p, 0.50f, 0.62f, 0.72f);
                p.mAlpha = drop ? 0.55f : 0.60f;
                p.mIn = 0.0f;
                p.mGround = ground;
                p.mLands = 4;
                p.mSolid = true;
                Add(p, late);
            }
            for (int n = s.mB.Take(34.0f * kRate * sDt); n > 0; n--)
            {
                const float late = Rnd() * sDt;
                from(late, at, way);
                Particle p = HotLump(at[0], at[1], at[2], 0.06f, Rnd(0.45f, 0.75f), Rnd(0.8f, 1.2f), 0.0f, 1.0f, 0.9f, 0.16f);
                Speed(p, way[0] * 2.9f, way[1] * 2.9f, way[2] * 2.9f + 0.9f);
                Colour(p, 0.58f, 0.68f, 0.76f);
                p.mFall = 2.6f;
                p.mDrag = 0.5f;
                p.mGround = ground;
                p.mSolid = true;
                Add(p, late);
            }
        }
        memcpy(s.mMouth, mouth, sizeof(mouth));
        memcpy(s.mDir, dir, sizeof(dir));
        s.mWas = true;
    }
    sJets.clear();
}

// The shots' flashes, with the bodies of this frame posed.
void FlashesLeave(const PortPass3D::Camera& camera)
{
    for (const FlashNow& f : sFlashes)
    {
        float at[3], dir[3];
        memcpy(at, f.mAt, sizeof(at));
        memcpy(dir, f.mDir, sizeof(dir));
        if (f.mMuzzleOf)
        {
            PortModels3DDraw::PedMuzzleRay(f.mMuzzleOf, at, dir, nullptr, f.mLeft);
        }
        const auto some = [](float n) { return static_cast<int>(n * kRate + Rnd()); };
        const float big = 0.75f + 0.25f * f.mPower;
        if (f.mFirst)
        {
            const float ground = GroundUnder(at[0], at[1], at[2]);
            // Smoke blown out ahead, that stops at once and drifts.
            for (int i = some(f.mPower > 1.5f ? 4.0f : 0.8f); i > 0; i--)
            {
                const float v = Rnd(0.5f, 2.2f) * big, loose = 0.22f * big;
                Particle p = HotLump(at[0] + dir[0] * 0.03f, at[1] + dir[1] * 0.03f, at[2] + dir[2] * 0.03f, 0.035f * big, Rnd(0.13f, 0.24f) * big,
                                     Rnd(0.35f, 0.75f), 0.55f, 0.10f, Rnd(0.42f, 0.55f), 0.26f);
                Speed(p, dir[0] * v + Rnd(-loose, loose), dir[1] * v + Rnd(-loose, loose), dir[2] * v + Rnd(-loose, loose));
                p.mDrag = 6.0f;
                p.mFall = -0.18f;
                p.mSwirl = 0.6f;
                p.mOut = 0.1f;
                p.mSolid = true;
                Add(p);
            }
            for (int i = some(1.0f + 3.0f * f.mPower); i > 0; i--)
            {
                const float v = Rnd(2.0f, 5.5f), loose = 0.55f * big;
                Spark(at[0], at[1], at[2], dir[0] * v + Rnd(-loose, loose), dir[1] * v + Rnd(-loose, loose), dir[2] * v + Rnd(-loose, loose),
                      Rnd(0.06f, 0.20f), 0.012f, ground);
            }
        }
        // The game's flash lasts four of its steps; the fire itself is over after two.
        const float left = 1.0f - f.mAge / 0.5f;
        if (left <= 0.0f)
        {
            continue;
        }
        // Behind his own sights it would fill the view.
        const float ex = at[0] - camera.mEye.mX, ey = at[1] - camera.mEye.mY, ez = at[2] - camera.mEye.mZ;
        const float small = fminf(fmaxf(sqrtf(ex * ex + ey * ey + ez * ez) / 0.8f, 0.35f), 1.0f);
        const auto fire = [&](Kind kind, int tile, float along, float size, float bright) {
            Particle p = Make(kind, at[0] + dir[0] * along, at[1] + dir[1] * along, at[2] + dir[2] * along);
            p.mTile = static_cast<unsigned char>(tile);
            p.mSize0 = p.mSize1 = size * small;
            p.mHeat = 1.35f;
            p.mCool = 1e6f;
            p.mFire = bright;
            p.mAdd = 0.85f;
            p.mAlpha = left;
            p.mIn = 0.0f;
            p.mAtGun = true;
            return p;
        };
        sNow.push_back(fire(kGlow, kGlowTile, 0.02f, 0.26f * big, 0.9f));
        sNow.push_back(fire(kGlow, kStarTile, 0.02f, Rnd(0.17f, 0.24f) * big, 2.4f));
        // Tongues ahead: one from a pistol, a fan from a shotgun.
        const int tongues = f.mPower > 1.5f ? 5 : 2;
        for (int i = 0; i < tongues; i++)
        {
            const float length = Rnd(0.06f, 0.12f) * big * small, loose = i ? (f.mPower > 1.5f ? 0.30f : 0.16f) : 0.0f;
            Particle p = fire(kStreak, kSparkTile, 1.65f * length, Rnd(0.045f, 0.065f) * big, 2.6f);
            Speed(p, dir[0] + Rnd(-loose, loose), dir[1] + Rnd(-loose, loose), dir[2] + Rnd(-loose, loose));
            p.mStretch = length;
            sNow.push_back(p);
        }
    }
    sFlashes.clear();
}

// What the drops that landed leave behind.
void Landed()
{
    static std::vector<Particle> sLanded;
    sLanded.swap(sBorn);
    sBorn.clear();
    for (const Particle& p : sLanded)
    {
        if (p.mLands == 3)
        {
            if (Rnd() < 0.5f)
            {
                Stain(p.mAt[0], p.mAt[1], p.mGround);
            }
        }
        else if (Rnd() < 0.30f)
        {
            Particle up = Make(kSpray, p.mAt[0], p.mAt[1], p.mGround + 0.03f);
            up.mTile = static_cast<unsigned char>(kSprayTile + static_cast<int>(Rnd() * 7.999f));
            Speed(up, Rnd(-0.3f, 0.3f), Rnd(-0.3f, 0.3f), Rnd(0.5f, 1.0f));
            up.mFall = 4.5f;
            up.mLife = Rnd(0.20f, 0.36f);
            up.mSize0 = 0.07f;
            up.mSize1 = Rnd(0.16f, 0.30f);
            up.mAlpha = 0.65f;
            up.mIn = 0.0f;
            Colour(up, 0.50f, 0.62f, 0.72f);
            Add(up);
            if (Rnd() < 0.35f)
            {
                Particle ring = Make(kFlat, p.mAt[0], p.mAt[1], p.mGround);
                ring.mTile = kRingTile;
                ring.mSize0 = 0.05f;
                ring.mSize1 = Rnd(0.18f, 0.36f);
                ring.mLife = 0.45f;
                ring.mOut = 0.1f;
                ring.mAlpha = 0.35f;
                Colour(ring, 0.50f, 0.62f, 0.72f);
                Add(ring);
            }
        }
    }
    sLanded.clear();
}

unsigned int Pack(float x, float y, float z, float w)
{
    const auto c = [](float v) { return static_cast<unsigned int>(Clamp01(v) * 255.0f + 0.5f); };
    return c(x) | c(y) << 8 | c(z) << 16 | c(w) << 24;
}
} // namespace

bool On()
{
    return PortSettings::ParticleEffects() && PortFrame3D::TppActive();
}

void Reset()
{
    sPool.clear();
    sNow.clear();
    sJets.clear();
    sBorn.clear();
    sSources.clear();
    sStains = 0;
}

void BeginFrame()
{
    const double now = PortFrameLoop::WorldSeconds();
    const double dt = now - sSeconds;
    sSeconds = now;
    sNow.clear();
    sJets.clear();
    sFlashes.clear();
    sFrame++;
    if (dt < -0.001 || dt > 1.5 || !On())
    {
        // A new game, a load, or a view that shows the game's sprites.
        Reset();
        sDt = 0.0f;
        return;
    }
    sDt = static_cast<float>(dt < 0.0 ? 0.0 : (dt > 0.1 ? 0.1 : dt));
    sTime = static_cast<float>(fmod(now, 1024.0));
    size_t kept = 0;
    sStains = 0;
    const size_t count = sPool.size();
    for (size_t i = 0; i < count; i++)
    {
        Particle& p = sPool[i];
        StepOne(p, sDt);
        if (p.mAge >= p.mLife)
        {
            continue;
        }
        if (p.mLightAge <= 0.0f)
        {
            LightOn(p);
        }
        sStains += p.mKind == kFlat ? 1 : 0;
        sPool[kept++] = p;
    }
    sPool.resize(kept);
    // Behind the burning lumps of a blast.
    for (size_t i = 0; i < kept; i++)
    {
        if (sPool[i].mTrail <= 0.0f || (sPool[i].mTrail -= sDt) > 0.0f)
        {
            continue;
        }
        sPool[i].mTrail = 0.028f / kRate;
        const Particle head = sPool[i];
        Particle p = HotLump(head.mAt[0], head.mAt[1], head.mAt[2], 0.07f, Rnd(0.22f, 0.38f), Rnd(0.7f, 1.3f),
                             0.9f * (1.0f - head.mAge / head.mLife), 0.22f, 0.16f, 0.50f);
        Speed(p, head.mV[0] * 0.12f, head.mV[1] * 0.12f, head.mV[2] * 0.12f);
        p.mFall = -0.15f;
        p.mOut = 0.15f;
        Add(p);
    }
    Landed();
    sSources.erase(std::remove_if(sSources.begin(), sSources.end(), [](const Source& s) { return sFrame - s.mFrame > 30; }), sSources.end());
    if (getenv("REG2_3D_PARTDBG") && sFrame % 60 == 0)
    {
        fprintf(stderr, "[particles] %d alive, %d stains, %d sources\n", static_cast<int>(kept), sStains, static_cast<int>(sSources.size()));
    }
}

void Blast(float x, float y, float z, float power, bool dust)
{
    const float ground = GroundUnder(x, y, z + 0.1f);
    const float mid = z + 0.30f * power;
    const auto some = [](float n) { return static_cast<int>(n * kRate + 0.5f); };
    // The flash.
    for (int i = 0; i < 2; i++)
    {
        Particle p = Make(kGlow, x, y, mid);
        p.mTile = static_cast<unsigned char>(i ? kStarTile : kGlowTile);
        p.mSize0 = power * (i ? 1.0f : 1.6f);
        p.mSize1 = power * (i ? 2.0f : 2.6f);
        p.mLife = i ? 0.07f : 0.14f;
        p.mHeat = 1.3f;
        p.mCool = 2.5f;
        p.mFire = i ? 2.2f : 1.3f;
        p.mAdd = i ? 1.0f : 0.35f; // added alone, it is pink on a light wall
        p.mIn = 0.0f;
        p.mOut = 0.0f;
        Add(p);
    }
    // The ball: lumps thrown out and braked at once, that go on burning as they climb and end as soot.
    for (int i = some(26.0f); i > 0; i--)
    {
        const float a = Rnd() * kTwoPi, up = Rnd(-0.1f, 1.0f), flat = sqrtf(fmaxf(1.0f - up * up, 0.0f)), v = power * Rnd(1.2f, 5.2f);
        Particle p = HotLump(x, y, mid, power * Rnd(0.40f, 0.70f), power * Rnd(0.80f, 1.40f), Rnd(0.9f, 1.9f), Rnd(1.30f, 1.75f), Rnd(0.35f, 0.62f),
                             Rnd(0.08f, 0.15f), 0.92f);
        Speed(p, cosf(a) * flat * v, sinf(a) * flat * v, up * v * 0.8f);
        p.mDrag = 5.5f;
        p.mFall = -0.85f;
        p.mFire = 2.1f;
        p.mAdd = 0.15f;
        p.mIn = 0.0f;
        p.mOut = 0.42f;
        p.mGround = ground;
        p.mSolid = true;
        Add(p, 0.05f); // apart already in the first picture
    }
    // The smoke that stays over the place.
    for (int i = some(11.0f); i > 0; i--)
    {
        const float a = Rnd() * kTwoPi, r = power * Rnd(0.0f, 0.4f), shade = Rnd(0.10f, 0.22f);
        Particle p = HotLump(x + cosf(a) * r, y + sinf(a) * r, mid + Rnd(0.0f, 0.4f) * power, power * 0.45f, power * Rnd(1.3f, 2.1f), Rnd(2.6f, 4.8f), 0.5f,
                             0.10f, shade, 0.52f);
        Speed(p, cosf(a) * 0.5f, sinf(a) * 0.5f, Rnd(0.5f, 1.3f));
        p.mDrag = 0.9f;
        p.mFall = -0.18f;
        p.mSwirl = 0.6f;
        p.mIn = 0.22f;
        p.mOut = 0.30f;
        p.mSolid = true;
        Add(p);
    }
    for (int i = some(46.0f); i > 0; i--)
    {
        const float a = Rnd() * kTwoPi, lift = Rnd(0.1f, 1.4f), v = power * Rnd(2.5f, 7.5f);
        Spark(x, y, mid, cosf(a) * cosf(lift) * v, sinf(a) * cosf(lift) * v, sinf(lift) * v, Rnd(0.4f, 1.3f), Rnd(0.022f, 0.045f), ground);
    }
    // Burning lumps that draw smoke behind them.
    for (int i = some(6.0f * power); i > 0; i--)
    {
        const float a = Rnd() * kTwoPi, lift = Rnd(0.5f, 1.2f), v = power * Rnd(3.0f, 4.8f);
        Particle p = Make(kStreak, x, y, mid);
        p.mTile = kSparkTile;
        Speed(p, cosf(a) * cosf(lift) * v, sinf(a) * cosf(lift) * v, sinf(lift) * v);
        p.mDrag = 0.5f;
        p.mFall = 5.2f;
        p.mLife = Rnd(0.8f, 1.4f);
        p.mSize0 = 0.09f;
        p.mSize1 = 0.05f;
        p.mHeat = 1.2f;
        p.mCool = 1.6f;
        p.mFire = 3.0f;
        p.mAdd = 1.0f;
        p.mStretch = 0.02f;
        p.mGround = ground;
        p.mLands = 1;
        p.mTrail = 0.02f;
        Add(p);
    }
    if (dust)
    {
        const int count = some(18.0f);
        for (int i = 0; i < count; i++)
        {
            const float a = (static_cast<float>(i) + Rnd()) * kTwoPi / static_cast<float>(count), v = power * Rnd(4.0f, 7.5f);
            Particle p = HotLump(x + cosf(a) * 0.2f, y + sinf(a) * 0.2f, ground + 0.12f, power * 0.22f, power * Rnd(0.6f, 0.95f), Rnd(1.1f, 2.0f), 0.0f, 1.0f,
                                 0.4f, 0.34f);
            Colour(p, 0.46f, 0.42f, 0.36f);
            Speed(p, cosf(a) * v, sinf(a) * v, Rnd(0.1f, 0.5f));
            p.mDrag = 4.2f;
            p.mSwirl = 0.4f;
            p.mOut = 0.15f;
            p.mGround = ground;
            p.mSolid = true;
            Add(p);
        }
    }
}

void Burn(const Fire& f)
{
    Source& s = SourceOf(f.mKey, -1);
    const unsigned int seed = static_cast<unsigned int>(reinterpret_cast<uintptr_t>(f.mKey) >> 3) * 2654435761u;
    const float size = 0.32f + 1.85f * f.mSpread;
    const float ground = GroundUnder(f.mX, f.mY, f.mZ);
    if (f.mFlames)
    {
        const int count = 2 + static_cast<int>(f.mSpread * 11.0f);
        for (int i = 0; i < count; i++)
        {
            const unsigned int h = seed + static_cast<unsigned int>(i) * 104729u;
            // Each stands on its place in the patch and swells and sinks at its own pace; the middle one is the highest.
            const float a = (static_cast<float>(i) + 0.5f * Hash(h, 1)) * 2.4f, out = i ? 0.35f + 0.55f * Hash(h, 2) : 0.0f;
            const float pace = 1.1f + 1.3f * Hash(h, 3);
            const float swell = 0.86f + 0.16f * sinf(sTime * pace * 2.1f + kTwoPi * Hash(h, 4)) + 0.08f * sinf(sTime * pace * 5.3f);
            Particle p = Make(kFlame, f.mX + cosf(a) * out * f.mSpread, f.mY + sinf(a) * out * f.mSpread, f.mZ - 0.02f);
            p.mSize0 = p.mSize1 = size * (1.25f - 0.55f * out) * swell * (0.35f + 0.65f * f.mLevel);
            p.mAge = fmodf(sTime * (0.75f + 0.25f * Hash(h, 5)) + Hash(h, 6), 1.0f); // the place in the loop
            p.mSeed = h;
            p.mHeat = 1.32f;
            p.mFire = 1.8f;
            p.mAdd = 0.8f;
            p.mAlpha = 0.95f * Smooth(0.0f, 0.25f, f.mLevel);
            p.mRot = (Hash(h, 7) - 0.5f) * 0.25f + 0.07f * sinf(sTime * pace * 1.7f);
            sNow.push_back(p); // no light on it: what is not hot in a flame is not there
        }
    }
    const float wide = sqrtf(fmaxf(f.mSpread, 0.05f) / 0.25f);
    // Lumps that tear off the tips and end as smoke, or go out when it does not smoke. They start above the flames and come
    // in slowly: a cooled one among the tongues is a grey hole in the fire.
    const float rate = (f.mFlames ? 9.0f : 4.0f) * wide * f.mLevel * kRate;
    for (int n = s.mA.Take(rate * sDt + (f.mFlames ? 7.0f * f.mLevel * fminf(f.mMoved, 1.0f) : 0.0f)); n > 0; n--)
    {
        if (!f.mFlames && !f.mSmoke)
        {
            continue;
        }
        const float a = Rnd() * kTwoPi, r = f.mSpread * 0.7f * sqrtf(Rnd());
        const float hot = !f.mFlames ? 0.0f : f.mSmoke ? Rnd(0.30f, 0.60f) : Rnd(0.75f, 1.05f);
        Particle p = HotLump(f.mX + cosf(a) * r, f.mY + sinf(a) * r, f.mZ + size * (!f.mFlames ? 0.1f : f.mSmoke ? 0.80f : 0.45f), size * 0.40f, size * (f.mSmoke ? Rnd(1.3f, 2.1f) : 0.7f),
                             f.mSmoke ? Rnd(2.0f, 3.6f) : Rnd(0.45f, 0.7f), hot, f.mSmoke ? 0.22f : 0.9f, Rnd(0.10f, 0.22f), f.mSmoke ? 0.48f : 0.6f);
        Speed(p, Rnd(-0.1f, 0.1f), Rnd(-0.1f, 0.1f), Rnd(0.55f, 0.95f));
        p.mDrag = 0.35f;
        p.mFall = -0.12f;
        p.mSwirl = 0.75f;
        p.mFire = 1.7f;
        p.mAdd = 0.4f;
        p.mIn = f.mFlames && f.mSmoke ? 0.20f : 0.08f;
        p.mOut = 0.16f;
        p.mSolid = true;
        Add(p, Rnd() * sDt);
    }
    for (int n = f.mFlames && f.mEmbers ? s.mB.Take(5.5f * wide * f.mLevel * kRate * sDt) : 0; n > 0; n--)
    {
        const float a = Rnd() * kTwoPi, r = f.mSpread * sqrtf(Rnd());
        Particle p = Make(kStreak, f.mX + cosf(a) * r, f.mY + sinf(a) * r, f.mZ + size * 0.3f);
        p.mTile = kSparkTile;
        Speed(p, Rnd(-0.3f, 0.3f), Rnd(-0.3f, 0.3f), Rnd(0.7f, 1.6f));
        p.mDrag = 0.6f;
        p.mFall = -0.1f;
        p.mSwirl = 3.0f;
        p.mLife = Rnd(0.7f, 1.6f);
        p.mSize0 = 0.026f;
        p.mSize1 = 0.014f;
        p.mHeat = 1.05f;
        p.mCool = 1.5f;
        p.mFire = 2.8f;
        p.mAdd = 1.0f;
        p.mStretch = 0.03f;
        p.mGround = ground;
        Add(p, Rnd() * sDt);
    }
}

void Jet(JetKind kind, const void* pKey, const void* pMuzzleOf, const float at[3], const float dir[3], const float* pAim)
{
    for (const JetNow& jet : sJets)
    {
        if (jet.mKey == pKey && jet.mKind == kind)
        {
            return;
        }
    }
    JetNow jet = {};
    jet.mKind = kind;
    jet.mKey = pKey;
    jet.mMuzzleOf = pMuzzleOf;
    memcpy(jet.mAt, at, sizeof(jet.mAt));
    memcpy(jet.mDir, dir, sizeof(jet.mDir));
    jet.mAimed = pAim != nullptr;
    if (pAim)
    {
        memcpy(jet.mAim, pAim, sizeof(jet.mAim));
    }
    sJets.push_back(jet);
}

void Splash(float x, float y, float z)
{
    static Due sDrops, sMist;
    const float ground = GroundUnder(x, y, z + 0.05f);
    for (int n = sDrops.Take(26.0f * kRate * sDt); n > 0; n--)
    {
        Particle p = Make(kSpray, x, y, z + 0.05f);
        p.mTile = static_cast<unsigned char>(kSprayTile + static_cast<int>(Rnd() * 7.999f));
        Speed(p, Rnd(-0.8f, 0.8f), Rnd(-0.8f, 0.8f), Rnd(0.7f, 1.7f));
        p.mFall = 4.6f;
        p.mLife = Rnd(0.35f, 0.70f);
        p.mSize0 = 0.10f;
        p.mSize1 = Rnd(0.26f, 0.44f);
        p.mIn = 0.0f;
        p.mAlpha = 0.70f;
        p.mGround = ground;
        p.mLands = 4;
        Colour(p, 0.50f, 0.62f, 0.72f);
        Add(p);
    }
    for (int n = sMist.Take(7.0f * kRate * sDt); n > 0; n--)
    {
        Particle p = HotLump(x, y, z + 0.1f, 0.14f, Rnd(0.45f, 0.75f), Rnd(0.5f, 0.9f), 0.0f, 1.0f, 0.9f, 0.16f);
        Colour(p, 0.58f, 0.68f, 0.76f);
        Speed(p, Rnd(-0.3f, 0.3f), Rnd(-0.3f, 0.3f), Rnd(0.2f, 0.6f));
        p.mOut = 0.1f;
        Add(p);
    }
}

void Blood(float x, float y, float z, float vx, float vy, bool first)
{
    static Due sDrops;
    const float ground = GroundUnder(x, y, z + 0.05f);
    const auto drop = [&](bool spray, float speed) {
        Particle p = Make(spray ? kSpray : kStreak, x + Rnd(-0.03f, 0.03f), y + Rnd(-0.03f, 0.03f), z + Rnd(0.24f, 0.36f));
        p.mTile = static_cast<unsigned char>(spray ? kSprayTile + static_cast<int>(Rnd() * 7.999f) : kDropTile);
        Speed(p, vx * speed + Rnd(-0.35f, 0.35f), vy * speed + Rnd(-0.35f, 0.35f), Rnd(0.1f, 1.1f));
        p.mFall = 4.4f;
        p.mDrag = 0.5f;
        p.mLife = spray ? Rnd(0.35f, 0.6f) : 2.0f;
        p.mSize0 = spray ? 0.05f : Rnd(0.012f, 0.026f);
        p.mSize1 = spray ? Rnd(0.18f, 0.30f) : p.mSize0;
        p.mStretch = 0.035f;
        p.mIn = 0.0f;
        p.mOut = spray ? 0.3f : 0.95f;
        p.mAlpha = 0.95f;
        p.mGround = ground;
        p.mLands = 3;
        p.mSolid = true;
        Colour(p, 0.42f, 0.014f, 0.012f);
        Add(p);
    };
    if (first)
    {
        // Six of these at once (ParticleManager::EmitBloodBurst).
        drop(true, 1.0f);
        for (int i = static_cast<int>(3.0f * kRate + 0.5f); i > 0; i--)
        {
            drop(false, Rnd(0.6f, 1.8f));
        }
        if (Rnd() < 0.35f)
        {
            Particle p = HotLump(x, y, z + 0.3f, 0.06f, Rnd(0.24f, 0.34f), Rnd(0.3f, 0.5f), 0.0f, 1.0f, 0.5f, 0.42f);
            Colour(p, 0.36f, 0.016f, 0.014f);
            Speed(p, vx * 0.6f, vy * 0.6f, 0.1f);
            p.mFall = 0.4f;
            p.mDrag = 2.0f;
            p.mOut = 0.0f;
            Add(p);
        }
    }
    for (int n = sDrops.Take(9.0f * kRate * sDt); n > 0; n--)
    {
        drop(false, Rnd(0.3f, 1.0f));
    }
}

void Muzzle(const void* pMuzzleOf, bool left, const float at[3], const float dir[3], float age, bool first, float power)
{
    FlashNow f = {pMuzzleOf, left, first, {at[0], at[1], at[2]}, {dir[0], dir[1], dir[2]}, age, power};
    sFlashes.push_back(f);
}

void Tracer(const float at[3], const float dir[3], float length, float width)
{
    Particle p = Make(kStreak, at[0], at[1], at[2]);
    p.mTile = kSparkTile;
    Speed(p, dir[0], dir[1], dir[2]);
    p.mStretch = 0.5f * length;
    p.mSize0 = p.mSize1 = width;
    p.mHeat = 1.15f;
    p.mCool = 1e6f;
    p.mFire = 2.2f;
    p.mAdd = 1.0f;
    p.mAlpha = 0.85f;
    p.mIn = 0.0f;
    sNow.push_back(p);
}

bool Impact(const float at[3], const float dir[3], float reach, bool metal, float power)
{
    float hit[3] = {at[0], at[1], at[2]}, out[3] = {-dir[0], -dir[1], -dir[2]};
    bool street = false;
    if (!metal)
    {
        const float step = 0.03f;
        float t = -0.09f; // the bullet's own step may have ended a little inside
        for (; t < reach; t += step)
        {
            const float next[3] = {at[0] + dir[0] * t, at[1] + dir[1] * t, at[2] + dir[2] * t};
            if (Solid(next[0], next[1], next[2]))
            {
                // The side it came in by.
                float best = 1e9f;
                for (int i = 0; i < 3; i++)
                {
                    const float edge = dir[i] > 0.0f ? floorf(next[i]) : floorf(next[i]) + 1.0f;
                    const float back = fabsf(dir[i]) > 1e-3f ? (next[i] - edge) / dir[i] : 1e9f;
                    if (back >= 0.0f && back < best)
                    {
                        best = back;
                        out[0] = out[1] = out[2] = 0.0f;
                        out[i] = dir[i] > 0.0f ? -1.0f : 1.0f;
                    }
                }
                best = best > 0.5f ? 0.0f : best;
                for (int i = 0; i < 3; i++)
                {
                    hit[i] = next[i] - dir[i] * best + out[i] * 0.012f;
                }
                street = out[2] > 0.5f;
                break;
            }
            if (dir[2] < -0.02f && next[2] <= PortFrame3D::StreetUnder(next[0], next[1], next[2] + 0.25f) + 0.01f)
            {
                memcpy(hit, next, sizeof(hit));
                hit[2] = PortFrame3D::StreetUnder(next[0], next[1], next[2] + 0.25f) + 0.015f;
                out[0] = out[1] = 0.0f;
                out[2] = 1.0f;
                street = true;
                break;
            }
        }
        if (t >= reach)
        {
            return false;
        }
    }
    static const bool sDbg = getenv("REG2_3D_PARTDBG") != nullptr;
    if (sDbg)
    {
        fprintf(stderr, "[particles] a bullet ends at %.2f %.2f %.2f, %s\n", hit[0], hit[1], hit[2], metal ? "metal" : street ? "street" : "wall");
    }
    const float ground = GroundUnder(hit[0], hit[1], hit[2] + 0.05f);
    const auto some = [&](float n) { return static_cast<int>(n * power * kRate + Rnd()); };
    // Off the surface and a little on along it.
    const float into = dir[0] * out[0] + dir[1] * out[1] + dir[2] * out[2];
    const float on[3] = {0.45f * (dir[0] - into * out[0]), 0.45f * (dir[1] - into * out[1]), 0.45f * (dir[2] - into * out[2])};
    Particle glint = Make(kGlow, hit[0], hit[1], hit[2]);
    glint.mTile = kStarTile;
    glint.mSize0 = metal ? 0.13f : 0.07f;
    glint.mSize1 = 0.05f;
    glint.mLife = 0.07f;
    glint.mHeat = 1.3f;
    glint.mCool = 2.0f;
    glint.mFire = 2.4f;
    glint.mAdd = 1.0f;
    glint.mIn = 0.0f;
    Add(glint);
    for (int i = some(metal ? 9.0f : 4.0f); i > 0; i--)
    {
        const float v = Rnd(0.7f, 2.8f), loose = metal ? 1.1f : 0.7f;
        Spark(hit[0], hit[1], hit[2], (out[0] + on[0]) * v + Rnd(-loose, loose), (out[1] + on[1]) * v + Rnd(-loose, loose),
              (out[2] + on[2]) * v + Rnd(-0.4f, 1.0f), Rnd(0.12f, metal ? 0.55f : 0.32f), Rnd(0.010f, 0.018f), ground);
    }
    if (metal)
    {
        return true;
    }
    for (int i = some(3.0f); i > 0; i--)
    {
        const float v = Rnd(0.3f, 1.5f), shade = street ? 0.40f : 0.52f;
        Particle p = HotLump(hit[0], hit[1], hit[2], 0.03f, Rnd(0.14f, 0.27f), Rnd(0.35f, 0.80f), 0.0f, 1.0f, shade, 0.42f);
        Colour(p, shade, shade * 0.95f, shade * 0.86f);
        Speed(p, (out[0] + on[0]) * v + Rnd(-0.15f, 0.15f), (out[1] + on[1]) * v + Rnd(-0.15f, 0.15f), (out[2] + on[2]) * v + Rnd(-0.05f, 0.25f));
        p.mDrag = 4.5f;
        p.mFall = 0.15f;
        p.mSwirl = 0.4f;
        p.mIn = 0.0f;
        p.mOut = 0.05f;
        p.mGround = ground;
        Add(p);
    }
    // Crumbs of the wall.
    for (int i = some(4.0f); i > 0; i--)
    {
        const float v = Rnd(0.5f, 1.8f);
        Particle p = Make(kStreak, hit[0], hit[1], hit[2]);
        p.mTile = kDropTile;
        Speed(p, (out[0] + on[0]) * v + Rnd(-0.5f, 0.5f), (out[1] + on[1]) * v + Rnd(-0.5f, 0.5f), (out[2] + on[2]) * v + Rnd(0.0f, 0.8f));
        p.mFall = 5.0f;
        p.mLife = Rnd(0.5f, 1.1f);
        p.mSize0 = p.mSize1 = Rnd(0.008f, 0.016f);
        p.mStretch = 0.008f;
        p.mIn = 0.10f;
        p.mOut = 0.7f;
        p.mGround = ground;
        p.mLands = 5;
        Colour(p, 0.24f, 0.22f, 0.19f);
        Add(p);
    }
    return true;
}

void Scrape(float x, float y, float z, float vx, float vy)
{
    static const bool sDbg = getenv("REG2_3D_PARTDBG") != nullptr;
    if (sDbg)
    {
        fprintf(stderr, "[particles] a spark of the game's at %.2f %.2f %.2f\n", x, y, z);
    }
    const float ground = GroundUnder(x, y, z + 0.1f);
    for (int i = static_cast<int>(1.5f * kRate + Rnd()); i > 0; i--)
    {
        Spark(x, y, z + 0.12f, vx * Rnd(0.7f, 1.6f), vy * Rnd(0.7f, 1.6f), Rnd(0.2f, 1.3f), Rnd(0.2f, 0.6f), Rnd(0.011f, 0.018f), ground);
    }
}

void Lump(float x, float y, float z, float size, float angle, float age, float heat, const float colour[3], float alpha)
{
    Particle p = Make(kGas, x, y, z);
    p.mSize0 = p.mSize1 = size;
    p.mRot = angle;
    p.mAge = Clamp01(age) * 0.999f;
    p.mHeat = heat;
    p.mCool = 1e6f;
    p.mFire = 2.0f;
    p.mAdd = 0.3f;
    p.mIn = 0.0f;
    p.mOut = 1.0f;
    p.mAlpha = alpha;
    p.mSeed = static_cast<unsigned int>(angle * 1000.0f);
    Colour(p, colour[0], colour[1], colour[2]);
    LightOn(p);
    sNow.push_back(p);
}

void Build(const PortPass3D::Camera& camera, std::vector<Vertex>* pOut)
{
    if (!sJets.empty())
    {
        JetsLeave();
    }
    if (!sFlashes.empty())
    {
        FlashesLeave(camera);
    }
    if (sPool.empty() && sNow.empty())
    {
        return;
    }
    static std::vector<std::pair<float, const Particle*>> sOrder;
    sOrder.clear();
    const float eye[3] = {camera.mEye.mX, camera.mEye.mY, camera.mEye.mZ};
    const float fwd[3] = {camera.mFwd.mX, camera.mFwd.mY, camera.mFwd.mZ};
    const float right[3] = {camera.mRight.mX, camera.mRight.mY, camera.mRight.mZ};
    const float up[3] = {camera.mUp.mX, camera.mUp.mY, camera.mUp.mZ};
    const auto see = [&](const std::vector<Particle>& list) {
        for (const Particle& p : list)
        {
            const float to[3] = {p.mAt[0] - eye[0], p.mAt[1] - eye[1], p.mAt[2] - eye[2]};
            const float depth = to[0] * fwd[0] + to[1] * fwd[1] + to[2] * fwd[2];
            if (depth < -0.6f * p.mSize1 || depth > 90.0f)
            {
                continue;
            }
            // What lies on the ground is under all the rest.
            sOrder.push_back({p.mKind == kFlat ? -1000.0f - depth : -depth, &p});
        }
    };
    see(sPool);
    see(sNow);
    std::sort(sOrder.begin(), sOrder.end());
    pOut->reserve(pOut->size() + sOrder.size() * 6);
    for (const auto& item : sOrder)
    {
        const Particle& p = *item.second;
        const float t = Clamp01(p.mAge / p.mLife);
        const float grown = 1.0f - (1.0f - t) * (1.0f - t);
        const float size = p.mSize0 + (p.mSize1 - p.mSize0) * grown;
        const float to[3] = {p.mAt[0] - eye[0], p.mAt[1] - eye[1], p.mAt[2] - eye[2]};
        const float away = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
        float alpha = p.mAlpha;
        if (p.mKind != kFlame)
        {
            alpha *= (p.mIn > 0.0f ? Clamp01(t / p.mIn) : 1.0f) * (p.mOut < 1.0f ? 1.0f - Smooth(p.mOut, 1.0f, t) : 1.0f);
        }
        if (p.mKind != kFlat && !p.mAtGun)
        {
            // Nothing pops right before the eye, nor fills the view from within.
            alpha *= Smooth(0.06f + 0.25f * size, 0.14f + 0.85f * size, away);
        }
        if (alpha < 0.004f)
        {
            continue;
        }
        const float heat = p.mHeat * Clamp01(1.0f - t / p.mCool);
        int tile = p.mTile;
        if (p.mKind == kGas)
        {
            tile = kGasTile + std::min(static_cast<int>(t * kGasFrames), kGasFrames - 1);
        }
        else if (p.mKind == kFlame)
        {
            tile = kFlameTile + std::min(static_cast<int>(p.mAge * kFlameFrames), kFlameFrames - 1);
        }
        float ax[3], ay[3], at[3] = {p.mAt[0], p.mAt[1], p.mAt[2]};
        float soft = fminf(0.35f * size, 1.0f);
        if (p.mKind == kFlat)
        {
            const float c = cosf(p.mRot) * size * 0.5f, s = sinf(p.mRot) * size * 0.5f;
            ax[0] = c, ax[1] = s, ax[2] = 0.0f;
            ay[0] = -s, ay[1] = c, ay[2] = 0.0f;
            // A little nearer than the road it lies on.
            const float nearer = fminf(0.006f + 0.004f * away, 0.5f);
            for (int i = 0; i < 3; i++)
            {
                at[i] -= to[i] * nearer;
            }
            soft = 0.0f;
        }
        else if (p.mKind == kStreak)
        {
            const float d = fmaxf(away, 1e-3f);
            const float see3[3] = {to[0] / d, to[1] / d, to[2] / d};
            const float along = p.mV[0] * see3[0] + p.mV[1] * see3[1] + p.mV[2] * see3[2];
            float way[3] = {p.mV[0] - along * see3[0], p.mV[1] - along * see3[1], p.mV[2] - along * see3[2]};
            const float speed = sqrtf(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
            if (speed < 1e-3f)
            {
                memcpy(way, right, sizeof(way));
            }
            const float half = 0.5f * (size + speed * p.mStretch * (p.mTile == kSparkTile ? 2.0f : 1.0f));
            for (int i = 0; i < 3; i++)
            {
                ax[i] = speed < 1e-3f ? way[i] : way[i] / speed;
            }
            // The spark's picture is as high as it is wide with the streak a sixth of that; a drop fills its own.
            const float across = 0.5f * size * (p.mTile == kSparkTile ? 3.0f : 1.6f);
            ay[0] = (ax[1] * see3[2] - ax[2] * see3[1]) * across;
            ay[1] = (ax[2] * see3[0] - ax[0] * see3[2]) * across;
            ay[2] = (ax[0] * see3[1] - ax[1] * see3[0]) * across;
            for (int i = 0; i < 3; i++)
            {
                ax[i] *= half;
                if (p.mTile == kSparkTile)
                {
                    at[i] -= ax[i] * 0.6f; // its head is where it is
                }
            }
            soft = 0.0f;
        }
        else if (p.mKind == kFlame)
        {
            // Upright; seen from above it leans back into the picture.
            float stand[3] = {up[0] * fabsf(fwd[2]), up[1] * fabsf(fwd[2]), up[2] * fabsf(fwd[2]) + 1.0f - 0.6f * fabsf(fwd[2])};
            const float length = fmaxf(sqrtf(stand[0] * stand[0] + stand[1] * stand[1] + stand[2] * stand[2]), 1e-3f);
            const float side = (p.mSeed & 1u) ? -0.5f : 0.5f;
            for (int i = 0; i < 3; i++)
            {
                stand[i] = stand[i] / length + right[i] * p.mRot;
                ay[i] = stand[i] * size * 0.5f;
                ax[i] = right[i] * size * side;
                at[i] += ay[i] * 0.90f;
            }
            soft = 0.10f * size;
        }
        else
        {
            const float c = cosf(p.mRot) * size * 0.5f, s = sinf(p.mRot) * size * 0.5f;
            for (int i = 0; i < 3; i++)
            {
                ax[i] = right[i] * c + up[i] * s;
                ay[i] = up[i] * c - right[i] * s;
            }
        }
        if (p.mAtGun)
        {
            // Before the gun, which would cut it in half from behind the sights.
            soft = 0.0f;
            const float nearer = fminf(0.10f, 0.05f / fmaxf(away, 0.05f));
            for (int i = 0; i < 3; i++)
            {
                at[i] -= to[i] * nearer;
            }
        }
        const unsigned int tint = Pack(p.mLight[0] * p.mColour[0] * 0.5f, p.mLight[1] * p.mColour[1] * 0.5f, p.mLight[2] * p.mColour[2] * 0.5f, alpha);
        const unsigned int fire = Pack(fminf(heat, 2.0f) * 0.5f, p.mFire * (0.4f + 0.6f * Clamp01(heat)) / 8.0f, soft, p.mAdd);
        const float cell = 1.0f / static_cast<float>(kTiles);
        const float u0 = static_cast<float>(tile % kTiles) * cell, v0 = static_cast<float>(tile / kTiles) * cell;
        static const float kCorners[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
        for (const float* corner : kCorners)
        {
            Vertex v;
            for (int i = 0; i < 3; i++)
            {
                v.mAt[i] = at[i] + ax[i] * corner[0] + ay[i] * corner[1];
            }
            v.mUv[0] = u0 + cell * (0.5f + 0.496f * corner[0]);
            v.mUv[1] = v0 + cell * (0.5f - 0.496f * corner[1]);
            v.mTint = tint;
            v.mFire = fire;
            pOut->push_back(v);
        }
    }
}

const unsigned int* Atlas(int* pWidth, int* pHeight)
{
    static const unsigned char kPng[] = {
#embed "../resources/particles.png"
    };
    static std::vector<u32> sPixels;
    static s32 sWidth, sHeight;
    static std::once_flag sOnce;
    std::call_once(sOnce, [] {
        if (!PortPng::Decode(kPng, sizeof(kPng), &sPixels, &sWidth, &sHeight))
        {
            sPixels.clear();
            return;
        }
#if defined(__ANDROID__)
        // Half of it each way: on a phone the tiles are never that large.
        const s32 w = sWidth / 2, h = sHeight / 2;
        std::vector<u32> half(static_cast<size_t>(w) * static_cast<size_t>(h));
        for (s32 y = 0; y < h; y++)
        {
            for (s32 x = 0; x < w; x++)
            {
                u32 out = 0;
                for (int c = 0; c < 32; c += 8)
                {
                    u32 sum = 2;
                    for (int k = 0; k < 4; k++)
                    {
                        sum += (sPixels[static_cast<size_t>((y * 2 + (k >> 1)) * sWidth + x * 2 + (k & 1))] >> c) & 255u;
                    }
                    out |= (sum / 4) << c;
                }
                half[static_cast<size_t>(y * w + x)] = out;
            }
        }
        sPixels.swap(half);
        sWidth = w;
        sHeight = h;
#endif
    });
    *pWidth = sWidth;
    *pHeight = sHeight;
    return sPixels.empty() ? nullptr : sPixels.data();
}
} // namespace PortParticles3D
