#include "blastextras.hpp"
#include "Car.hpp"
#include "Explosion.hpp"
#include "Game.hpp"
#include "Object_5C.hpp"
#include "ObjectDefinitions.hpp"
#include "Player.hpp"
#include "TextureCache.hpp"
#include "enums.hpp"
#include "explosion_type.hpp"
#include "frame_loop.hpp"
#include "gtx_0x106C.hpp"
#include "settings.hpp"
#include "sprite.hpp"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(GTA2_PORT_SDL)
// reG2-3D (turn 633): the shared effect particle layer (PortParticles) - one quad list for both views.
#include "../3D/particles3d.hpp" // turn 1167
#include "particles.hpp"
#endif

namespace PortBlastExtras
{
namespace
{
const f32 kTick = 1.0f / 30.0f; // the game's tick: the rat port's numbers are per tick, 30 a second
const f32 kTwoPi = 6.2831853f;
const f32 kShockLife = 0.70f; // seconds until a blast's shock wave is spent

// How far out its front is: fast at first, then braked by the air.
f32 ShockRadius(f32 power, f32 age)
{
    return power * (0.35f + 5.2f * (1.0f - expf(-age * 3.4f)));
}

u32 sRng = 0x2545F491u;

f32 Rnd()
{
    sRng ^= sRng << 13;
    sRng ^= sRng >> 17;
    sRng ^= sRng << 5;
    return static_cast<f32>(sRng >> 8) / 16777216.0f;
}

f32 Clamp01(f32 v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

bool Debug()
{
    static const bool sDebug = getenv("REG2_3D_BLASTDBG") != NULL;
    return sDebug;
}

// SCORCH MARKS and DEBRIS (0 off, 1 on / FEW, 2 MANY) come from the EXPLOSIONS page (PortSettings); BLAST CLOUD
// (0 OFF, 1 COLUMN, 2 MUSHROOM, 3 PLUME, 4 RANDOM) too.
s32 ScorchMarks()
{
    return PortSettings::ScorchMarks() ? 1 : 0;
}

s32 DebrisMode()
{
    return PortSettings::Debris();
}

s32 BlastCloudStyle()
{
    return PortSettings::BlastCloud();
}

// REG2_3D_BLASTPLUME=1|0: the rat port's GTA2_BLAST_PLUME — every blast raises a cloud / none does (a test).
s32 ForcePlume()
{
    static const s32 sForce = [] {
        const char* p = getenv("REG2_3D_BLASTPLUME");
        return p && *p ? (*p == '1' ? 1 : 0) : -1;
    }();
    return sForce;
}

// -------------------------------------------------------------------------------------------------------------------
// The blasts (for the fog), the scorch marks, the debris and the embers that fly off burning pieces. All on ticks of
// the game's clock (a paused game holds them still).
// -------------------------------------------------------------------------------------------------------------------
u32 sTicks;
f64 sAcc; // the part of the next tick that has passed, in seconds

struct Blast
{
    f32 mX, mY, mZ;
    u32 mBornTick, mId;
    u8 mPlume; // 0 none, 1 column, 2 mushroom, 3 plume (the rat port's BLAST CLOUD); the kind this blast raises
    f32 mPAcc; // the column's billows due
    f32 mPower; // how large the blast is, 1 the game's large one
};
const s32 kMaxBlasts = 16;
const u32 kBlastTicks = 120; // 4 s, as the rat port keeps them for the fog
Blast sBlasts[kMaxBlasts];
s32 sNumBlasts;
u32 sNextBlastId = 1;

// The blast's cloud (the rat port's gta2_blast.c): a column, a mushroom or a plume of billows that rise from the
// blast — a stem, a cap rolling outward and a ground ring for the mushroom. Each part moves along a curve from the
// blast's centre (kind 1 stem, 2 cap, 3 ground ring, 4 plume, 0 a column billow).
const f32 kLeanX = 0.22f, kLeanY = -0.10f; // the cloud's lean per block of height (the wind)
struct Puff
{
    f32 mX, mY, mZ, mVx, mVy, mVz, mSize0, mSize1, mRot, mSpin, mDark;
    u32 mBornTick, mLife;
    u8 mKind;
    f32 mCx, mCy, mZb, mAng, mR0, mR1, mH;
};
const s32 kMaxPuffs = 512;
Puff sPuffs[kMaxPuffs];
s32 sNumPuffs;

struct Scorch
{
    f32 mX, mY, mZ, mRadius;
    u32 mBornTick;
    u8 mFlip; // reG2-3D (turn 633): the quad's quarter turns; the shared soot texture has one variant
};
const s32 kMaxScorch = 24;
const u32 kScorchFull = 1800, kScorchFade = 600, kScorchIn = 20; // a minute, twenty seconds to fade, over a new one
Scorch sScorch[kMaxScorch];
s32 sNumScorch;

struct Piece
{
    f32 mX, mY, mZ, mVx, mVy, mVz, mRot, mSpin, mSize, mGround, mHot, mEAcc;
    u32 mRgb, mLandedTick; // landed tick 0: still in the air
    u8 mBounces; // reG2-3D (turn 633): the shared shard texture has one shape
};
const s32 kMaxPieces = 192;
const u32 kPieceLie = 900, kPieceFade = 150; // half a minute on the ground, then five seconds to fade
Piece sPieces[kMaxPieces];
s32 sNumPieces;

struct Ember
{
    f32 mX, mY, mZ, mVx, mVy, mVz;
    u32 mBornTick, mLife;
    u8 mSeed;
};
const s32 kMaxEmbers = 96;
Ember sEmbers[kMaxEmbers];
s32 sNumEmbers;

// -------------------------------------------------------------------------------------------------------------------
// -------------------------------------------------------------------------------------------------------------------
// The game's side: what blew up, which car became a wreck, what colour its paint is.
// -------------------------------------------------------------------------------------------------------------------
bool IsBlastType(s32 type)
{
    switch (type)
    {
        case explosion_type::small_18:
        case explosion_type::item_19:
        case explosion_type::large_20:
        case explosion_type::no_ring_32:
        case explosion_type::small_33:
            return true;
        default:
            return false;
    }
}

const s32 kPoolSlots = 40, kPool3D4Slots = 20;
s16 sSeenId[kPoolSlots], sSeenId3D4[kPool3D4Slots];
bool sSeen[kPoolSlots], sSeen3D4[kPool3D4Slots];
// A blast's sprite is not always where it blew up the first frame it exists: an explosion the game attaches to a
// car (Car::EmitExplosion) is created at (0, 0) and only carried to the car by the attachment, in the car's next
// step at the latest, so its place is read once it has one (0 = no blast waiting for its place).
u8 sPending[kPoolSlots], sPending3D4[kPool3D4Slots];

// The mean colour of a car's sprite, its brighter pixels weighing more (the paint, not the windows and tyres): the
// palette is the texture's own, so a remapped car (a taxi, a police car) gives the colour it is drawn in.
u32 CarPaint(const Sprite* pSprite)
{
    if (!gTextureCache_15D8 || !pSprite)
    {
        return 0;
    }
    const STexture* pTex = gTextureCache_15D8->GetSpriteTexture(pSprite->mSpriteTypeEnum, pSprite->mTypeSpriteIdx,
                                                                pSprite->mPaletteType, pSprite->mRemap);
    if (!pTex || !pTex->field_14_original_pixel_data_ptr || !pTex->field_18_pPaltData)
    {
        return 0;
    }
    // STexture::field_18_pPaltData points at the palette's 512 m565 words; the opaque RGBA palette follows them.
    const u32* pPal = reinterpret_cast<const u32*>(pTex->field_18_pPaltData) + 256;
    const s32 w = pTex->field_E_width, h = pTex->field_10_height;
    if (w <= 0 || h <= 0 || w > 256 || h > 256)
    {
        return 0;
    }
    f32 sr = 0.0f, sg = 0.0f, sb = 0.0f, sw = 0.0f;
    for (s32 y = 0; y < h; y++)
    {
        const u8* pRow = pTex->field_14_original_pixel_data_ptr + static_cast<size_t>(y) * 256;
        for (s32 x = 0; x < w; x++)
        {
            const u8 c = pRow[x];
            if (!c)
            {
                continue; // the sprite's own see-through texels
            }
            const u32 v = pPal[c];
            const f32 r = static_cast<f32>(v & 0xFF), g = static_cast<f32>((v >> 8) & 0xFF), b = static_cast<f32>((v >> 16) & 0xFF);
            const f32 wgt = 0.05f + (0.30f * r + 0.59f * g + 0.11f * b) / 255.0f;
            const f32 w2 = wgt * wgt;
            sr += r * w2;
            sg += g * w2;
            sb += b * w2;
            sw += w2;
        }
    }
    if (sw <= 0.0f)
    {
        return 0;
    }
    return (static_cast<u32>(sr / sw + 0.5f) & 0xFF) | (static_cast<u32>(sg / sw + 0.5f) & 0xFF) << 8 |
           (static_cast<u32>(sb / sw + 0.5f) & 0xFF) << 16;
}

// -------------------------------------------------------------------------------------------------------------------
// Spawning.
// -------------------------------------------------------------------------------------------------------------------
void AddScorch(f32 x, f32 y, f32 z)
{
    s32 k = 0;
    if (sNumScorch < kMaxScorch)
    {
        k = sNumScorch++;
    }
    else
    {
        for (s32 i = 1; i < kMaxScorch; i++)
        {
            if (sScorch[i].mBornTick < sScorch[k].mBornTick)
            {
                k = i;
            }
        }
    }
    Scorch& s = sScorch[k];
    s.mX = x;
    s.mY = y;
    s.mZ = z;
    s.mRadius = 0.75f + 0.4f * Rnd();
    s.mBornTick = sTicks;
    s.mFlip = static_cast<u8>(Rnd() * 4.0f);
    if (Debug())
    {
        fprintf(stderr, "[blast] scorch at %.2f,%.2f z %.2f radius %.2f\n", x, y, z, s.mRadius);
    }
}

void AddBlast(f32 x, f32 y, f32 z, f32 power = 1.0f)
{
    s32 k = 0;
    if (sNumBlasts < kMaxBlasts)
    {
        k = sNumBlasts++;
    }
    else
    {
        for (s32 i = 1; i < kMaxBlasts; i++)
        {
            if (sBlasts[i].mBornTick < sBlasts[k].mBornTick)
            {
                k = i;
            }
        }
    }
    sBlasts[k] = {x, y, z, sTicks, sNextBlastId++, 0, 0.0f, power};
    // The cloud: 40 % of the blasts raise one (or every one / none with REG2_3D_BLASTPLUME), as the rat port has it.
    const s32 style = BlastCloudStyle();
    const s32 force = ForcePlume();
    if (style > 0 && (force >= 0 ? force == 1 : Rnd() < 0.4f))
    {
        sBlasts[k].mPlume = static_cast<u8>(style == 4 ? 1 + static_cast<s32>(Rnd() * 2.999f) : style);
        if (Debug())
        {
            fprintf(stderr, "[blast] cloud style %d at %.2f,%.2f z %.2f\n", sBlasts[k].mPlume, x, y, z);
        }
    }
    if (ScorchMarks())
    {
        AddScorch(x, y, z);
    }
    if (PortParticles3D::On())
    {
        PortParticles3D::Blast(x, y, z, power, sBlasts[k].mPlume != 2); // the mushroom raises its own ring of dust
    }
}

void SpawnEmber(f32 x, f32 y, f32 z)
{
    Ember* p;
    if (sNumEmbers < kMaxEmbers)
    {
        p = &sEmbers[sNumEmbers++];
    }
    else
    {
        p = &sEmbers[static_cast<s32>(Rnd() * kMaxEmbers) % kMaxEmbers];
    }
    memset(p, 0, sizeof(*p));
    p->mX = x + (Rnd() - 0.5f) * 0.18f;
    p->mY = y + (Rnd() - 0.5f) * 0.18f;
    p->mZ = z + 0.1f + Rnd() * 0.2f;
    p->mVx = 0.006f + (Rnd() - 0.5f) * 0.02f;
    p->mVy = -0.004f + (Rnd() - 0.5f) * 0.02f;
    p->mVz = 0.012f + Rnd() * 0.012f;
    p->mBornTick = sTicks;
    p->mLife = 18 + static_cast<u32>(Rnd() * 25.0f);
    p->mSeed = static_cast<u8>(Rnd() * 255.0f);
}

// `n` pieces off a body of half extent `extent` blocks about (cx, cy, cz), half in `paint` (0: dark metal only).
void SpawnPieces(f32 cx, f32 cy, f32 cz, f32 extent, u32 paint, s32 n)
{
    const f32 ground = cz;
    for (s32 i = 0; i < n && sNumPieces < kMaxPieces; i++)
    {
        Piece& p = sPieces[sNumPieces++];
        memset(&p, 0, sizeof(p));
        const f32 a0 = Rnd() * kTwoPi, r0 = extent * sqrtf(Rnd());
        p.mX = cx + cosf(a0) * r0;
        p.mY = cy + sinf(a0) * r0;
        p.mZ = cz + 0.3f;
        p.mGround = ground;
        const f32 a = Rnd() * kTwoPi, sp = 0.035f + 0.08f * Rnd();
        p.mVx = cosf(a) * sp;
        p.mVy = sinf(a) * sp;
        p.mVz = 0.07f + 0.1f * Rnd();
        p.mRot = Rnd() * kTwoPi;
        p.mSpin = (Rnd() - 0.5f) * 0.6f;
        // Mostly small splinters, some middling, now and then a big panel (which flies lower and slower).
        const f32 sz = Rnd();
        p.mSize = sz < 0.55f ? 0.04f + 0.05f * Rnd() : (sz < 0.88f ? 0.09f + 0.07f * Rnd() : 0.18f + 0.12f * Rnd());
        if (p.mSize > 0.17f)
        {
            p.mVx *= 0.6f;
            p.mVy *= 0.6f;
            p.mVz *= 0.7f;
        }
        if (paint && Rnd() < 0.55f)
        {
            // The car's own paint, a little lighter or darker.
            const f32 k = 0.6f + 0.45f * Rnd();
            const u32 r = paint & 0xFF, g = (paint >> 8) & 0xFF, b = (paint >> 16) & 0xFF;
            const u32 ro = static_cast<u32>(r * k), go = static_cast<u32>(g * k), bo = static_cast<u32>(b * k);
            p.mRgb = (ro > 255 ? 255 : ro) | (go > 255 ? 255 : go) << 8 | (bo > 255 ? 255 : bo) << 16;
        }
        else
        {
            // Dark metal, a cool grey.
            const u32 v = 34u + static_cast<u32>(40.0f * Rnd());
            p.mRgb = v | (v + 2) << 8 | (v + 6) << 16;
        }
        p.mHot = Rnd() < 0.35f ? 1.0f : 0.0f;
    }
}

void SpawnCarDebris(const Car* pCar, s32 mode)
{
    const Sprite* pSprite = pCar ? pCar->mCarSprite : NULL;
    if (!pSprite || !pSprite->mpVisualShape)
    {
        return;
    }
    const f32 w = pSprite->mpVisualShape->mWidth.ToFloat(), h = pSprite->mpVisualShape->mHeight.ToFloat();
    const f32 extent = 0.4f * (w > h ? w : h);
    const f32 cx = pSprite->mXy.x.ToFloat(), cy = pSprite->mXy.y.ToFloat(), cz = pSprite->mZpos.ToFloat();
    const u32 paint = CarPaint(pSprite);
    // As the rat port: the car's own address and the tick in the generator, so two wrecks in a row differ.
    sRng ^= static_cast<u32>(reinterpret_cast<uintptr_t>(pCar)) * 2654435761u ^ sTicks;
    const s32 n = mode == 1 ? 6 + static_cast<s32>(Rnd() * 3.0f) : 12 + static_cast<s32>(Rnd() * 5.0f);
    if (Debug())
    {
        fprintf(stderr, "[blast] wreck debris: %d pieces at %.2f,%.2f z %.2f paint %06x extent %.2f\n", n, cx, cy, cz,
                paint, extent);
    }
    SpawnPieces(cx, cy, cz, extent, paint, n);
}

// The cars that had blown up at the last update (a car's pointer, to tell a new wreck from one already seen).
const Car* sWrecked[64];
s32 sNumWrecked;
bool sWreckPrimed;

void TrackWrecks()
{
    const s32 mode = DebrisMode();
    const Car* nowWrecked[64];
    s32 numWrecked = 0;
    for (Car* pCar = gCar_BC_Pool ? gCar_BC_Pool->GetFirstCar_420E50() : NULL; pCar && numWrecked < 64; pCar = pCar->mpNext)
    {
        if (!pCar->IsMaxDamage())
        {
            continue;
        }
        nowWrecked[numWrecked++] = pCar;
        bool known = false;
        for (s32 i = 0; i < sNumWrecked && !known; i++)
        {
            known = sWrecked[i] == pCar;
        }
        // A car already a wreck when the level starts (or loaded from a save) did not blow up now.
        if (!known && sWreckPrimed && mode > 0)
        {
            SpawnCarDebris(pCar, mode);
        }
    }
    memcpy(sWrecked, nowWrecked, static_cast<size_t>(numWrecked) * sizeof(nowWrecked[0]));
    sNumWrecked = numWrecked;
    sWreckPrimed = true;
}

// One pool slot of the scan: a new blast is noted, and its place read once the game has put its sprite there.
void TrackBlast(const Explosion& e, bool used, bool* pSeen, s16* pSeenId, u8* pPending, s32 type)
{
    if (!used)
    {
        *pSeen = false;
        *pPending = 0;
        return;
    }
    if (!*pSeen || *pSeenId != e.mId)
    {
        *pSeen = true;
        *pSeenId = e.mId;
        *pPending = IsBlastType(e.mType) && e.mpObj2C && e.mpObj2C->mSprite ? 1 : 0;
    }
    if (!*pPending)
    {
        return;
    }
    const Sprite* pSprite = e.mpObj2C ? e.mpObj2C->mSprite : NULL;
    if (!pSprite)
    {
        *pPending = 0;
        return;
    }
    const f32 x = pSprite->mXy.x.ToFloat(), y = pSprite->mXy.y.ToFloat(), z = pSprite->mZpos.ToFloat();
    if (x == 0.0f && y == 0.0f)
    {
        return;
    }
    *pPending = 0;
    if (Debug())
    {
        fprintf(stderr, "[blast] blast type %d at %.2f,%.2f z %.2f\n", type, x, y, z);
    }
    AddBlast(x, y, z, type == explosion_type::large_20 ? 1.0f
                                                       : (type == explosion_type::item_19 || type == explosion_type::no_ring_32 ? 0.8f : 0.6f));
}

void TrackBlasts()
{
    if (gExplosionPool_7A8)
    {
        for (s32 i = 0; i < kPoolSlots; i++)
        {
            const Explosion& e = gExplosionPool_7A8->mExplosions[i];
            TrackBlast(e, gExplosionPool_7A8->mbUsed[i], &sSeen[i], &sSeenId[i], &sPending[i], e.mType);
        }
    }
    if (gExplosionPool_3D4)
    {
        for (s32 i = 0; i < kPool3D4Slots; i++)
        {
            const Explosion& e = gExplosionPool_3D4->mExplosions[i];
            TrackBlast(e, gExplosionPool_3D4->mbUsed[i], &sSeen3D4[i], &sSeenId3D4[i], &sPending3D4[i], e.mType);
        }
    }
}

// -------------------------------------------------------------------------------------------------------------------
// One tick of the simulation (the rat port's numbers, per tick at 30 a second).
// -------------------------------------------------------------------------------------------------------------------
void StepPiece(Piece& p)
{
    if (p.mLandedTick)
    {
        return;
    }
    p.mVz -= 0.011f; // gravity, blocks a tick squared
    p.mVx *= 0.99f;
    p.mVy *= 0.99f;
    p.mX += p.mVx;
    p.mY += p.mVy;
    p.mZ += p.mVz;
    p.mRot += p.mSpin;
    if (p.mZ <= p.mGround)
    {
        p.mZ = p.mGround;
        if (p.mVz < -0.035f && p.mBounces < 2)
        {
            // A bounce or two, each lower.
            p.mVz = -p.mVz * 0.3f;
            p.mVx *= 0.5f;
            p.mVy *= 0.5f;
            p.mSpin *= 0.5f;
            p.mBounces++;
        }
        else
        {
            p.mVx = p.mVy = p.mVz = p.mSpin = 0.0f;
            p.mLandedTick = sTicks ? sTicks : 1;
        }
    }
}

void StepEmber(Ember& p)
{
    // An ember rises slower as it cools, swirls a little (the rat port's gta2_fx.c).
    const f32 age = static_cast<f32>(sTicks - p.mBornTick);
    p.mVz *= 0.97f;
    p.mVx += sinf((age + p.mSeed) * 0.35f) * 0.002f;
    p.mVy += cosf((age * 1.3f + p.mSeed) * 0.3f) * 0.002f;
    p.mX += p.mVx;
    p.mY += p.mVy;
    p.mZ += p.mVz;
}

void PuffAdd(f32 x, f32 y, f32 z, f32 s0, f32 s1, u32 life, f32 dark)
{
    if (sNumPuffs >= kMaxPuffs)
    {
        return;
    }
    Puff& p = sPuffs[sNumPuffs++];
    memset(&p, 0, sizeof(p));
    p.mX = x;
    p.mY = y;
    p.mZ = z;
    p.mVx = 0.007f + (Rnd() - 0.5f) * 0.012f; // the wind, as the car fires' smoke
    p.mVy = -0.005f + (Rnd() - 0.5f) * 0.012f;
    p.mVz = 0.012f; // rising
    p.mSize0 = s0;
    p.mSize1 = s1;
    p.mRot = Rnd() * kTwoPi;
    p.mSpin = (Rnd() - 0.5f) * 0.03f;
    p.mDark = dark;
    p.mBornTick = sTicks;
    p.mLife = life;
    p.mKind = 0;
}

// A part of the mushroom: kind 1..3, at angle `ang` between radius r0 and r1, h its height above the blast.
void MushAdd(const Blast& b, u8 kind, f32 ang, f32 r0, f32 r1, f32 h, f32 s0, f32 s1, u32 life)
{
    if (sNumPuffs >= kMaxPuffs)
    {
        return;
    }
    Puff& p = sPuffs[sNumPuffs++];
    memset(&p, 0, sizeof(p));
    p.mKind = kind;
    p.mCx = b.mX;
    p.mCy = b.mY;
    p.mZb = b.mZ;
    p.mAng = ang;
    p.mR0 = r0;
    p.mR1 = r1;
    p.mH = h;
    p.mSize0 = s0;
    p.mSize1 = s1;
    p.mRot = Rnd() * kTwoPi;
    p.mSpin = (Rnd() - 0.5f) * 0.02f;
    p.mDark = kind == 1 ? 0.9f : (kind == 2 ? 0.45f : 0.2f); // the stem darkest, the cap lighter, the dust light
    p.mBornTick = sTicks;
    p.mLife = life;
}

// Where a puff is now (age in ticks): x, y, z, and how much the fire still lights it (0..1).
void PuffPlace(const Puff& p, f32 age, f32* px, f32* py, f32* pz, f32* pWarm)
{
    *pWarm = 0.0f;
    switch (p.mKind)
    {
        case 1: // the stem: up fast, slowing (most of the height in the first second and a half)
            *pz = p.mZb + p.mH * (1.0f - expf(-age / 14.0f));
            *px = p.mCx + cosf(p.mAng) * p.mR0 + kLeanX * (*pz - p.mZb);
            *py = p.mCy + sinf(p.mAng) * p.mR0 + kLeanY * (*pz - p.mZb);
            *pWarm = age < 40.0f ? 1.0f - age / 40.0f : 0.0f;
            return;
        case 2: // the cap: rises a little more while its ring rolls outward
        {
            const f32 e = 1.0f - expf(-age / 26.0f);
            const f32 r = p.mR0 + (p.mR1 - p.mR0) * e;
            *pz = p.mZb + p.mH + 0.6f * (1.0f - expf(-age / 40.0f));
            *px = p.mCx + cosf(p.mAng) * r + kLeanX * (*pz - p.mZb);
            *py = p.mCy + sinf(p.mAng) * r + kLeanY * (*pz - p.mZb);
            *pWarm = age < 50.0f ? (1.0f - age / 50.0f) * (p.mR1 > 0.5f ? 0.8f : 1.0f) : 0.0f;
            return;
        }
        case 4: // the plume: from where it formed a little outward and up, slowing; the core lit by the fire
        {
            const f32 e = 1.0f - expf(-age / 30.0f);
            const f32 r = p.mR0 + (p.mR1 - p.mR0) * e;
            *pz = p.mZb + p.mH + 0.5f * e;
            *px = p.mCx + cosf(p.mAng) * r + kLeanX * 0.3f * (*pz - p.mZb);
            *py = p.mCy + sinf(p.mAng) * r + kLeanY * 0.3f * (*pz - p.mZb);
            const f32 core = 1.0f - p.mDark; // 1 at the centre
            *pWarm = age < 35.0f ? (1.0f - age / 35.0f) * core * core : 0.0f;
            return;
        }
        case 3: // the ground ring: rushes out, stops
        {
            const f32 r = p.mR0 + (p.mR1 - p.mR0) * (1.0f - expf(-age / 9.0f));
            *pz = p.mZb + 0.15f;
            *px = p.mCx + cosf(p.mAng) * r;
            *py = p.mCy + sinf(p.mAng) * r;
            return;
        }
        default: // a column billow (and the cloud after the blast)
            *px = p.mX + p.mVx * age;
            *py = p.mY + p.mVy * age;
            *pz = p.mZ + p.mVz * age;
            return;
    }
}

// This tick's cloud billows for every blast that raises one (the rat port's numbers per 1/30 s tick).
void StepClouds()
{
    for (s32 i = 0; i < sNumBlasts; i++)
    {
        Blast& b = sBlasts[i];
        if (!b.mPlume)
        {
            continue;
        }
        const u32 age = sTicks - b.mBornTick;
        if (b.mPlume == 1)
        {
            // COLUMN: big grey-black billows rising from the blast for over a second, slow to go.
            if (age < 40)
            {
                b.mPAcc += 0.45f;
                while (b.mPAcc >= 1.0f && sNumPuffs < kMaxPuffs)
                {
                    b.mPAcc -= 1.0f;
                    const f32 a = Rnd() * kTwoPi, r = 0.35f * sqrtf(Rnd());
                    PuffAdd(b.mX + cosf(a) * r, b.mY + sinf(a) * r, b.mZ + 0.5f, 0.8f, 2.6f + 0.9f * Rnd(),
                            160u + static_cast<u32>(80.0f * Rnd()), 0.6f + 0.4f * Rnd());
                    sPuffs[sNumPuffs - 1].mVz = 0.03f + 0.02f * Rnd();
                }
            }
        }
        else if (b.mPlume == 2)
        {
            // MUSHROOM: the ground ring, the stem, and the cap that starts in the middle and grows outward.
            const f32 H = 1.9f;
            if (age < 2)
            {
                for (s32 k = 0; k < 12; k++)
                {
                    const f32 a = static_cast<f32>(age * 12 + k) * (kTwoPi / 24.0f) + 0.1f * Rnd();
                    MushAdd(b, 3, a, 0.25f, 1.4f + 0.4f * Rnd(), 0.0f, 0.3f, 0.65f + 0.15f * Rnd(),
                            70u + static_cast<u32>(25.0f * Rnd()));
                }
            }
            if (age < 24) // the stem: a billow every tick, each to its own height
            {
                MushAdd(b, 1, Rnd() * kTwoPi, 0.08f * Rnd(), 0.0f,
                        H * (0.15f + 0.85f * static_cast<f32>(age) / 24.0f), 0.3f, 0.55f + 0.15f * Rnd(),
                        170u + static_cast<u32>(60.0f * Rnd()));
            }
            if (age >= 5 && age < 35) // the cap: from the middle out, filling the disc as it grows
            {
                const f32 R = 0.2f + 0.85f * (1.0f - expf(-static_cast<f32>(age - 5) / 9.0f));
                for (s32 k = 0; k < 5 && sNumPuffs < kMaxPuffs; k++)
                {
                    MushAdd(b, 2, Rnd() * kTwoPi, 0.0f, R * sqrtf(Rnd()), H + 0.15f * Rnd(), 0.45f,
                            0.85f + 0.25f * Rnd(), 200u + static_cast<u32>(70.0f * Rnd()));
                }
            }
        }
        else if (b.mPlume == 3 && age < 32)
        {
            // PLUME: one dark round cloud out from the middle, its edge fast then slow.
            const f32 R = 0.15f + 1.55f * (1.0f - expf(-static_cast<f32>(age) / 10.0f));
            const s32 n = age < 4 ? 10 : 7;
            for (s32 k = 0; k < n && sNumPuffs < kMaxPuffs; k++)
            {
                const f32 rr = R * sqrtf(Rnd());
                MushAdd(b, 4, Rnd() * kTwoPi, rr, rr * 1.12f + 0.08f, 0.8f, 0.45f, 0.8f + 0.25f * Rnd(),
                        190u + static_cast<u32>(80.0f * Rnd()));
                sPuffs[sNumPuffs - 1].mDark = rr / 1.7f; // how far out, 0 the core .. 1 the edge
            }
        }
    }
}

void Step()
{
    sTicks++;
    StepClouds();
    for (s32 i = 0; i < sNumPieces; i++)
    {
        Piece& p = sPieces[i];
        StepPiece(p);
        if (p.mHot > 0.0f)
        {
            p.mHot -= 0.022f; // about a second and a half
            if (!p.mLandedTick && p.mHot > 0.3f)
            {
                p.mEAcc += 0.35f;
                if (p.mEAcc >= 1.0f)
                {
                    p.mEAcc -= 1.0f;
                    SpawnEmber(p.mX, p.mY, p.mZ);
                }
            }
        }
    }
    for (s32 i = 0; i < sNumEmbers; i++)
    {
        StepEmber(sEmbers[i]);
    }
}

void Prune()
{
    s32 kept = 0;
    for (s32 i = 0; i < sNumPieces; i++)
    {
        const Piece& p = sPieces[i];
        if (p.mLandedTick && sTicks - p.mLandedTick >= kPieceLie + kPieceFade)
        {
            continue;
        }
        sPieces[kept++] = p;
    }
    sNumPieces = kept;
    kept = 0;
    for (s32 i = 0; i < sNumEmbers; i++)
    {
        if (sTicks - sEmbers[i].mBornTick < sEmbers[i].mLife)
        {
            sEmbers[kept++] = sEmbers[i];
        }
    }
    sNumEmbers = kept;
    kept = 0;
    for (s32 i = 0; i < sNumBlasts; i++)
    {
        if (sTicks - sBlasts[i].mBornTick <= kBlastTicks)
        {
            sBlasts[kept++] = sBlasts[i];
        }
    }
    sNumBlasts = kept;
    kept = 0;
    for (s32 i = 0; i < sNumPuffs; i++)
    {
        if (sTicks - sPuffs[i].mBornTick < sPuffs[i].mLife)
        {
            sPuffs[kept++] = sPuffs[i];
        }
    }
    sNumPuffs = kept;
    kept = 0;
    for (s32 i = 0; i < sNumScorch; i++)
    {
        if (sTicks - sScorch[i].mBornTick < kScorchFull + kScorchFade)
        {
            sScorch[kept++] = sScorch[i];
        }
    }
    sNumScorch = kept;
}

// The frame's particles: one PortParticles::Quad each (port/src/particles.cpp, turn 633), drawn as effect quads in
// the 3D views and as screen quads of the same shared textures in the classic top-down frame. Up to turn 633 the
// module kept its own soot / shard / puff atlases and a second, screen-space path for the top-down view.
f32 ScorchAlpha(u32 age)
{
    return age < kScorchIn ? static_cast<f32>(age) / static_cast<f32>(kScorchIn)
                           : (age < kScorchFull ? 1.0f : 1.0f - static_cast<f32>(age - kScorchFull) / static_cast<f32>(kScorchFade));
}

// A piece's opacity: solid while it lies, then faded over its last five seconds.
f32 PieceAlpha(const Piece& p)
{
    if (!p.mLandedTick)
    {
        return 1.0f;
    }
    const u32 age = sTicks - p.mLandedTick;
    return age < kPieceLie ? 1.0f : 1.0f - static_cast<f32>(age - kPieceLie) / static_cast<f32>(kPieceFade);
}

void Build()
{
    s32 scorchN = 0, pieceN = 0, hotN = 0, emberN = 0, cloudN = 0;
    static f32 sZ[kMaxPieces];
    static s32 sOrder[kMaxPieces];

    // --- the scorch marks: lowest first ----------------------------------------------------------------
    for (s32 i = 0; i < sNumScorch; i++)
    {
        sZ[i] = sScorch[i].mZ;
        s32 j = i;
        while (j > 0 && sZ[sOrder[j - 1]] > sZ[i])
        {
            sOrder[j] = sOrder[j - 1];
            j--;
        }
        sOrder[j] = i;
    }
    for (s32 o = 0; o < sNumScorch; o++)
    {
        const Scorch& s = sScorch[sOrder[o]];
        const f32 alpha = Clamp01(ScorchAlpha(sTicks - s.mBornTick)) * 0.85f;
        if (alpha < 0.004f)
        {
            continue;
        }
        // The shared soot-mark texture (6) laid flat on the ground, soot brown; depth tested like any effect quad.
        PortParticles::Quad q;
        q.mX = s.mX;
        q.mY = s.mY;
        q.mZ = s.mZ + 0.02f;
        q.mWidth = 2.0f * s.mRadius;
        q.mHeight = 2.0f * s.mRadius;
        q.mAngle = (s.mFlip & 3) * 0.25f * kTwoPi;
        q.mColour[0] = 0.10f;
        q.mColour[1] = 0.085f;
        q.mColour[2] = 0.07f;
        q.mColour[3] = alpha;
        q.mTexture = 6;
        q.mAdditive = false;
        q.mFlat = true;
        q.mNoDepth = false;
        PortParticles::Emit(q);
        scorchN++;
    }

    // --- the pieces: lowest first ----------------------------------------------------------------------
    for (s32 i = 0; i < sNumPieces; i++)
    {
        sZ[i] = sPieces[i].mZ;
        s32 j = i;
        while (j > 0 && sZ[sOrder[j - 1]] > sZ[i])
        {
            sOrder[j] = sOrder[j - 1];
            j--;
        }
        sOrder[j] = i;
    }
    for (s32 o = 0; o < sNumPieces; o++)
    {
        const Piece& p = sPieces[sOrder[o]];
        const f32 alpha = Clamp01(PieceAlpha(p));
        if (alpha < 0.004f)
        {
            continue;
        }
        // A shard of torn metal (the shared texture 7) in the piece's own colour — a billboard while it flies,
        // laid flat once it lies on the ground; a glowing piece gets an additive orange quad over it.
        const f32 size = p.mSize * 1.5f;
        PortParticles::Quad q;
        q.mX = p.mX;
        q.mY = p.mY;
        q.mZ = p.mZ + 0.02f;
        q.mWidth = size;
        q.mHeight = size;
        q.mAngle = p.mRot;
        q.mColour[0] = static_cast<f32>(p.mRgb & 0xFF) / 255.0f;
        q.mColour[1] = static_cast<f32>((p.mRgb >> 8) & 0xFF) / 255.0f;
        q.mColour[2] = static_cast<f32>((p.mRgb >> 16) & 0xFF) / 255.0f;
        q.mColour[3] = alpha;
        q.mTexture = 7;
        q.mAdditive = false;
        q.mFlat = p.mLandedTick != 0;
        q.mNoDepth = false;
        PortParticles::Emit(q);
        pieceN++;
        if (p.mHot > 0.0f)
        {
            PortParticles::Quad hot = q;
            hot.mColour[0] = 1.0f;
            hot.mColour[1] = 0.42f;
            hot.mColour[2] = 0.12f;
            hot.mColour[3] = Clamp01(p.mHot);
            hot.mAdditive = true;
            PortParticles::Emit(hot);
            hotN++;
        }
    }

    // --- the embers: the soft spark, additive ----------------------------------------------------------
    for (s32 i = 0; i < sNumEmbers; i++)
    {
        sZ[i] = sEmbers[i].mZ;
        s32 j = i;
        while (j > 0 && sZ[sOrder[j - 1]] > sZ[i])
        {
            sOrder[j] = sOrder[j - 1];
            j--;
        }
        sOrder[j] = i;
    }
    for (s32 o = 0; o < sNumEmbers; o++)
    {
        const Ember& e = sEmbers[sOrder[o]];
        const f32 a = static_cast<f32>(sTicks - e.mBornTick) / static_cast<f32>(e.mLife);
        if (a >= 1.0f)
        {
            continue;
        }
        // Yellow-orange to a dark red, flickering.
        const f32 fl = 0.7f + 0.3f * sinf((static_cast<f32>(sTicks - e.mBornTick) * 2.0f + e.mSeed) * 0.9f);
        const f32 k = (a < 0.1f ? a / 0.1f : 1.0f) * (1.0f - a) * fl;
        if (k < 0.01f)
        {
            continue;
        }
        const f32 size = 0.07f + 0.05f * (1.0f - a);
        PortParticles::Quad q;
        q.mX = e.mX;
        q.mY = e.mY;
        q.mZ = e.mZ;
        q.mWidth = size;
        q.mHeight = size;
        q.mAngle = 0.0f;
        q.mColour[0] = 1.0f;
        q.mColour[1] = 0.55f - 0.4f * a;
        q.mColour[2] = 0.12f * (1.0f - a);
        q.mColour[3] = k;
        q.mTexture = 2;
        q.mAdditive = true;
        q.mFlat = false;
        q.mNoDepth = false;
        PortParticles::Emit(q);
        emberN++;
    }

    // --- the blast cloud: the column, the mushroom (stem, cap, ground ring) or the plume, lowest first -----------
    if (sNumPuffs > 0)
    {
        static f32 sPZ[kMaxPuffs];
        static s32 sPOrder[kMaxPuffs];
        for (s32 i = 0; i < sNumPuffs; i++)
        {
            f32 x, y, z, warm;
            PuffPlace(sPuffs[i], static_cast<f32>(sTicks - sPuffs[i].mBornTick), &x, &y, &z, &warm);
            sPZ[i] = z;
            s32 j = i;
            while (j > 0 && sPZ[sPOrder[j - 1]] > sPZ[i])
            {
                sPOrder[j] = sPOrder[j - 1];
                j--;
            }
            sPOrder[j] = i;
        }
        for (s32 o = 0; o < sNumPuffs; o++)
        {
            const Puff& p = sPuffs[sPOrder[o]];
            const f32 age = static_cast<f32>(sTicks - p.mBornTick);
            const f32 a = age / static_cast<f32>(p.mLife);
            f32 x, y, z, warm;
            PuffPlace(p, age, &x, &y, &z, &warm);
            const f32 size = p.mSize0 + (p.mSize1 - p.mSize0) * sqrtf(a);
            f32 dens;
            if (p.mKind == 0)
            {
                dens = (a < 0.1f ? a / 0.1f : 1.0f) * (1.0f - a) * (1.0f - a) * 0.7f;
            }
            else
            {
                // In over half a second (the fireball shows through), thick, then thinning late; faint each, many
                // overlap so the mass comes from their number.
                const f32 in = age < 15.0f ? age / 15.0f : 1.0f;
                dens = in * (a < 0.55f ? 1.0f : (1.0f - a) / 0.45f) *
                       (p.mKind == 4 ? 0.30f : (p.mKind == 3 ? 0.22f : (p.mKind == 2 ? 0.38f : 0.42f)));
            }
            if (dens < 0.004f)
            {
                continue;
            }
            // Soot black at first, greyer as it thins; the stem darkest, the cap lighter, the dust brown-grey.
            f32 g = (30.0f + 60.0f * a) * (1.1f - 0.3f * p.mDark);
            if (p.mKind == 1)
            {
                g = 45.0f + 55.0f * a;
            }
            else if (p.mKind == 2)
            {
                g = 75.0f + 60.0f * a;
            }
            else if (p.mKind == 3)
            {
                g = 105.0f + 40.0f * a;
            }
            else if (p.mKind == 4)
            {
                g = 22.0f + 50.0f * a + 18.0f * p.mDark;
            }
            f32 r = g, gg = g, bb = g - 4.0f;
            if (p.mKind == 3)
            {
                r = g + 10.0f;
                bb = g - 14.0f;
            }
            if (warm > 0.0f)
            {
                // Lit by the fire from below: toward a glowing orange.
                r += (255.0f - r) * warm;
                gg += (125.0f - gg) * warm;
                bb += (40.0f - bb) * warm;
            }
            r = r < 4.0f ? 4.0f : (r > 255.0f ? 255.0f : r);
            gg = gg < 4.0f ? 4.0f : (gg > 255.0f ? 255.0f : gg);
            bb = bb < 4.0f ? 4.0f : (bb > 255.0f ? 255.0f : bb);
            if (PortParticles3D::On())
            {
                const f32 colour[3] = {r * (1.0f / 255.0f), gg * (1.0f / 255.0f), bb * (1.0f / 255.0f)};
                PortParticles3D::Lump(x, y, z, size * 1.25f, p.mRot + p.mSpin * age, 0.15f + 0.75f * a, 0.9f * warm * warm, colour, Clamp01(dens));
                cloudN++;
                continue;
            }
            PortParticles::Quad q;
            q.mX = x;
            q.mY = y;
            q.mZ = z;
            q.mWidth = size;
            q.mHeight = size;
            q.mAngle = p.mRot + p.mSpin * age;
            q.mColour[0] = r * (1.0f / 255.0f);
            q.mColour[1] = gg * (1.0f / 255.0f);
            q.mColour[2] = bb * (1.0f / 255.0f);
            q.mColour[3] = Clamp01(dens);
            q.mTexture = static_cast<u8>(PortParticles::kPuff + PortParticles::kSmallPuffs + (static_cast<s32>(p.mRot * 100.0f) & 3)); // the game's dark billows
            q.mAdditive = false;
            q.mFlat = false;
            q.mNoDepth = false;
            PortParticles::Emit(q);
            cloudN++;
        }
    }

    if (Debug())
    {
        static s32 sLogged;
        const s32 total = scorchN + pieceN + hotN + emberN + cloudN;
        if (total != sLogged)
        {
            sLogged = total;
            fprintf(stderr, "[blast] quads: scorch %d, pieces %d, hot %d, embers %d, cloud %d\n", scorchN, pieceN,
                    hotN, emberN, cloudN);
        }
    }
}

// -------------------------------------------------------------------------------------------------------------------
// The frame: once, when the first layer of the map's draw asks for its quads.
// -------------------------------------------------------------------------------------------------------------------
f64 sLastSeconds = -1.0;
u32 sFrame;

void TestHook()
{
#if defined(GTA2_PORT_SDL)
    static const char* pSpec = getenv("REG2_3D_TESTBLAST");
    if (!pSpec || !*pSpec)
    {
        return;
    }
    int on = -1;
    char what[16] = "";
    if (sscanf(pSpec, "%d:%15s", &on, what) < 1)
    {
        return;
    }
    // Fires on that frame of the world draw and every 600 after it (so a script has time to teleport first).
    if (static_cast<int>(sFrame) < on || (static_cast<int>(sFrame) - on) % 600 != 0)
    {
        return;
    }
    Ped* pMe = gGame_0x40 && gGame_0x40->mLocalPlayer ? gGame_0x40->mLocalPlayer->mPlayerPed : NULL;
    if (!pMe || !pMe->mGameObject)
    {
        return;
    }
    // Where the player stands (the floor under him is sure to be in view).
    const f32 x = pMe->mCam.x.ToFloat();
    const f32 y = pMe->mCam.y.ToFloat();
    const f32 z = pMe->mCam.z.ToFloat();
    fprintf(stderr, "[blast] test %s at %.2f,%.2f z %.2f\n", what, x, y, z);
    if (strcmp(what, "debris") == 0)
    {
        sRng ^= sTicks * 2654435761u;
        SpawnPieces(x, y, z, 0.6f, 0xC04030u, DebrisMode() > 0 ? (DebrisMode() == 1 ? 8 : 16) : 8);
    }
    else if (strcmp(what, "blast") == 0)
    {
        AddBlast(x, y, z);
    }
    else if (strcmp(what, "wreck") == 0)
    {
        // Blows up the nearest car the game's own way: a real blast, its scorch mark, and the wreck's debris.
        Car* pBest = NULL;
        f32 best = 30.0f * 30.0f;
        for (Car* pCar = gCar_BC_Pool ? gCar_BC_Pool->GetFirstCar_420E50() : NULL; pCar; pCar = pCar->mpNext)
        {
            if (!pCar->mCarSprite || pCar->IsMaxDamage())
            {
                continue;
            }
            const f32 dx = pCar->mCarSprite->mXy.x.ToFloat() - x, dy = pCar->mCarSprite->mXy.y.ToFloat() - y;
            const f32 d = dx * dx + dy * dy;
            if (d < best)
            {
                best = d;
                pBest = pCar;
            }
        }
        if (pBest)
        {
            fprintf(stderr, "[blast] test wreck: car at %.2f,%.2f\n", pBest->mCarSprite->mXy.x.ToFloat(),
                    pBest->mCarSprite->mXy.y.ToFloat());
            pBest->HandleCarExplosion(explosion_type::item_19);
        }
    }
    else if (ScorchMarks())
    {
        AddScorch(x, y, z);
    }
#endif
}

void Update()
{
    const f64 now = PortFrameLoop::WorldSeconds();
    if (sLastSeconds < 0.0)
    {
        sLastSeconds = now;
    }
    f64 dt = now - sLastSeconds;
    sLastSeconds = now;
    if (dt < 0.0 || dt > 2.0)
    {
        dt = 0.0; // going back (a new game) or a long load: nothing carries over
    }
    sAcc += dt;
    s32 steps = 0;
    while (sAcc >= kTick && steps < 30)
    {
        sAcc -= kTick;
        steps++;
        Step();
    }
    if (sAcc > kTick)
    {
        sAcc = kTick;
    }
    sFrame++;
    if (Debug())
    {
        static s32 sDbgFrames;
        if ((sDbgFrames++ % 600) == 0)
        {
            fprintf(stderr, "[blast] state: scorch %d piece %d ember %d blast %d puff %d tick %u frame %u\n", sNumScorch,
                    sNumPieces, sNumEmbers, sNumBlasts, sNumPuffs, sTicks, sFrame);
        }
    }
    TrackBlasts();
    TrackWrecks();
    Prune();
    TestHook();
    Build();
}
} // namespace

void Reset()
{
    sTicks = 0;
    sNumBlasts = sNumScorch = sNumPieces = sNumEmbers = sNumPuffs = 0;
    sNextBlastId = 1;
    sLastSeconds = -1.0;
    sAcc = 0.0;
    sNumWrecked = 0;
    sWreckPrimed = false;
    memset(sSeen, 0, sizeof(sSeen));
    memset(sSeen3D4, 0, sizeof(sSeen3D4));
    memset(sPending, 0, sizeof(sPending));
    memset(sPending3D4, 0, sizeof(sPending3D4));
}

void DrawLayer(s32 layer)
{
    if (layer < 1 || layer > 7)
    {
        return;
    }
    // reG2-3D (turn 633): the quads go to PortParticles (particles.cpp) - effect quads in the 3D views, projected
    // quads of the same textures per layer in the classic top-down view - so there is no 2D atlas here any more.
    if (layer == 1)
    {
        Update();
    }
}

s32 RecentBlasts(f32 (*pOut)[5], s32 max)
{
    s32 n = 0;
    for (s32 i = 0; i < sNumBlasts && n < max; i++)
    {
        const Blast& b = sBlasts[i];
        pOut[n][0] = b.mX;
        pOut[n][1] = b.mY;
        pOut[n][2] = b.mZ;
        pOut[n][3] = static_cast<f32>(sTicks - b.mBornTick) * kTick;
        pOut[n][4] = static_cast<f32>(b.mId);
        n++;
    }
    return n;
}

s32 ShockWaves(f32 (*pOut)[4], s32 max)
{
    static const char* sSwitch = getenv("REG2_3D_SHOCKWAVE");
    if (sSwitch && *sSwitch && atoi(sSwitch) == 0)
    {
        return 0;
    }
    s32 n = 0;
    for (s32 i = sNumBlasts - 1; i >= 0 && n < max; i--)
    {
        const Blast& b = sBlasts[i];
        const f32 age = static_cast<f32>(sTicks - b.mBornTick) * kTick + static_cast<f32>(sAcc);
        const f32 u = age / kShockLife;
        if (u < 0.0f || u >= 1.0f || b.mPower <= 0.0f)
        {
            continue;
        }
        const f32 radius = ShockRadius(b.mPower, age);
        f32* pRow = pOut[n * 2];
        f32* pFront = pOut[n * 2 + 1];
        pRow[0] = b.mX;
        pRow[1] = b.mY;
        pRow[2] = b.mZ + 0.15f;
        pRow[3] = radius;
        pFront[0] = fminf(b.mPower, 1.3f) * (1.0f - u) * (1.0f - u) * fminf(age / 0.03f, 1.0f);
        pFront[1] = 0.10f + 0.10f * radius;
        pFront[2] = pFront[3] = 0.0f;
        n++;
    }
    return n;
}
} // namespace PortBlastExtras
