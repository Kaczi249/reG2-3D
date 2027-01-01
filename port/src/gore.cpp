#include "step_input.hpp"
#include "gore.hpp"
#include "blood_effects.hpp"
#include "Function.hpp"
#include "Game.hpp"
#include "ObjectDefinitions.hpp"
#include "Char_Pool.hpp"
#include "Particle_4C.hpp"
#include "ParticleManager.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "enums.hpp"
#include "ped_lifetime.hpp"
#include "frame_loop.hpp"
#include "saves.hpp"
#include "settings.hpp"
#include "sprite.hpp"
#include "winmain.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

namespace PortGore
{
namespace
{
// As the rat port's KEEP BODIES: at most 40 dead peds stay, and only while a player is near them (24 blocks).
const s32 kMaxBodies = 40;
const f32 kNearBlocks = 24.0f;
// As its MORE BLOOD: the pool's particle lives 800 ticks; LONGER BLOOD gives every other tick back (1600 ticks, about
// 53 s) and then holds its last frame for 40 s as the stain. The top-down view's sprite fades over that time.
const f32 kPaleSeconds = 40.0f;
const s32 kMaxTrackedPools = 96;
// BIGGER POOLS: the scale of a chosen pool (the rat port's 1.6).
const f32 kBigPoolScale = 1.6f;

struct TrackedPool
{
    const Particle_4C* mpParticle;
    f64 mPaleBorn;
};

// The kept bodies, oldest first.
Ped* sBodies[kMaxBodies];
s32 sNumBodies;
TrackedPool sPools[kMaxTrackedPools];

bool Debug()
{
    static const bool sDebug = getenv("REG2_3D_GOREDBG") != NULL;
    return sDebug;
}

// A single player run: a network game's simulation is shared, and a replay keeps what it was recorded with.
bool Single()
{
    return !IsNetworkGame() && (!PortSaves::Replaying() || PortStepInput::Playing());
}

Ped* LocalPlayerPed()
{
    if (!gGame_0x40 || !gGame_0x40->mLocalPlayer)
    {
        return NULL;
    }
    return gGame_0x40->mLocalPlayer->mPlayerPed;
}

bool NearPlayer(const Ped* pPed)
{
    const Ped* pMe = LocalPlayerPed();
    if (!pMe)
    {
        return false;
    }
    const f32 dx = pPed->mCam.x.ToFloat() - pMe->mCam.x.ToFloat();
    const f32 dy = pPed->mCam.y.ToFloat() - pMe->mCam.y.ToFloat();
    return dx * dx + dy * dy <= kNearBlocks * kNearBlocks;
}

// A dead pedestrian the game would sooner or later free off screen (Ped::StateMachineTick's off-screen counter).
bool Keepable(const Ped* pPed)
{
    return pPed && pPed->mGameObject && pPed->mPedState1 == ped_state_1::dead_9 && pPed->mPedType != ped_type::player_2 &&
        pPed->mPedType != ped_type::none_0 && pPed->mPedType != ped_type::unknown_1 &&
        pPed->mLifetimeTimer == ped_lifetime::never_expires_99 && !pPed->mBf21C.bScheduledForRemoval;
}

// The counter Ped::PoolUpdate adds for this ped's category: 1 dummy, 2 emergency, 3 script-created, 0 the player's.
s32 CounterFor(const Ped* pPed)
{
    switch (pPed->mPedType)
    {
        case ped_type::dummy_3:
            return 1;
        case ped_type::special_ped_4:
        case ped_type::dummy_with_occupation_6:
            return pPed->mThreatReaction == threat_reaction_enum::react_as_emergency_1 ? 2 : 1;
        case ped_type::script_created_5:
            return 3;
        default:
            return 0;
    }
}

s32 BodyIndex(const Ped* pPed)
{
    for (s32 i = 0; i < sNumBodies; i++)
    {
        if (sBodies[i] == pPed)
        {
            return i;
        }
    }
    return -1;
}

void DropBody(s32 index)
{
    for (s32 i = index; i + 1 < sNumBodies; i++)
    {
        sBodies[i] = sBodies[i + 1];
    }
    sNumBodies--;
}

TrackedPool* FindPool(const Particle_4C* pParticle)
{
    for (s32 i = 0; i < kMaxTrackedPools; i++)
    {
        if (sPools[i].mpParticle == pParticle)
        {
            return &sPools[i];
        }
    }
    return NULL;
}

TrackedPool* NewPool(const Particle_4C* pParticle, f64 now)
{
    // A free slot, or one whose particle ended (the table is never full in practice: a pool lasts a minute).
    TrackedPool* pFree = NULL;
    for (s32 i = 0; i < kMaxTrackedPools && !pFree; i++)
    {
        if (!sPools[i].mpParticle || now - sPools[i].mPaleBorn > kPaleSeconds + 1.0)
        {
            pFree = &sPools[i];
        }
    }
    if (!pFree)
    {
        return NULL;
    }
    pFree->mpParticle = pParticle;
    pFree->mPaleBorn = now;
    return pFree;
}
} // namespace

s32 KeptPedCounter(Ped* pPed)
{
    const s32 index = BodyIndex(pPed);
    if (!pPed || !PortStepInput::Option(PortStepInput::kKeepBodies, PortSettings::KeepBodies()) || !Single() || !Keepable(pPed) || !NearPlayer(pPed))
    {
        if (index >= 0)
        {
            if (Debug())
            {
                fprintf(stderr, "[gore] body dropped: state %d type %d life %d sched %d char %p near %d\n",
                        pPed ? pPed->mPedState1 : -1, pPed ? pPed->mPedType : -1, pPed ? (int)pPed->mLifetimeTimer : -1,
                        pPed ? (int)pPed->mBf21C.bScheduledForRemoval : -1, pPed ? (void*)pPed->mGameObject : NULL,
                        NearPlayer(pPed) ? 1 : 0);
            }
            DropBody(index);
        }
        return 0;
    }
    if (index < 0)
    {
        if (sNumBodies == kMaxBodies)
        {
            if (Debug())
            {
                fprintf(stderr, "[gore] %d bodies kept: the oldest is let go\n", sNumBodies);
            }
            DropBody(0);
        }
        sBodies[sNumBodies++] = pPed;
        if (Debug())
        {
            fprintf(stderr, "[gore] body kept: %d of %d (type %d at %.2f,%.2f)\n", sNumBodies, kMaxBodies, pPed->mPedType,
                    pPed->mCam.x.ToFloat(), pPed->mCam.y.ToFloat());
        }
    }
    return CounterFor(pPed);
}

void BeforePedState(Ped* pPed)
{
    if (!pPed)
    {
        return;
    }
    if (Debug())
    {
        // REG2_3D_GOREDBG: the nearest living pedestrian, every four seconds, for a script to walk up to one.
        static u32 sStep;
        static u32 sLogWindow;
        static const Ped* sNearest;
        static f32 sNearestD;
        const u32 nowStep = PortFrameLoop::StepCount();
        if (nowStep != sStep)
        {
            if (sNearest && nowStep / 120 != sLogWindow)
            {
                sLogWindow = nowStep / 120;
                fprintf(stderr, "[gore] nearest ped %.2f,%.2f z %.2f (state %d, %.1f blocks), %d bodies kept\n",
                        sNearest->mCam.x.ToFloat(), sNearest->mCam.y.ToFloat(), sNearest->mCam.z.ToFloat(),
                        sNearest->mPedState1, sNearestD, sNumBodies);
            }
            sStep = nowStep;
            sNearest = NULL;
            sNearestD = 1e9f;
        }
        const Ped* pMe = LocalPlayerPed();
        if (pMe && pPed != pMe && pPed->mGameObject && pPed->mPedState1 != ped_state_1::dead_9 &&
            pPed->mPedType != ped_type::player_2)
        {
            const f32 dx = pPed->mCam.x.ToFloat() - pMe->mCam.x.ToFloat();
            const f32 dy = pPed->mCam.y.ToFloat() - pMe->mCam.y.ToFloat();
            const f32 d = sqrtf(dx * dx + dy * dy);
            if (d < sNearestD)
            {
                sNearestD = d;
                sNearest = pPed;
            }
        }
    }
    const s32 index = BodyIndex(pPed);
    if (index < 0)
    {
        return;
    }
    if (!PortStepInput::Option(PortStepInput::kKeepBodies, PortSettings::KeepBodies()) || !Single() || !Keepable(pPed) || !NearPlayer(pPed))
    {
        DropBody(index);
        if (Debug())
        {
            fprintf(stderr, "[gore] body let go: %d kept\n", sNumBodies);
        }
        return;
    }
    // The game's off-screen countdown starts again: a kept body is never off screen for its removal.
    pPed->mOffscreenCounter = 0;
}

void PoolParticleTick(Particle_4C* pParticle)
{
    if (!pParticle)
    {
        return;
    }
    TrackedPool* pTracked = FindPool(pParticle);
    if (!PortSettings::LongerBlood() || !Single())
    {
        if (pTracked)
        {
            pTracked->mpParticle = NULL;
        }
        return;
    }
    const f64 now = PortFrameLoop::WorldSeconds();
    // A pool at a recycled address starts over at the full counter: an entry left from an ended pool is stale.
    if (pTracked && pParticle->mCounter > 2)
    {
        pTracked->mpParticle = NULL;
        pTracked = NULL;
    }
    if (!pTracked)
    {
        if (pParticle->mCounter > 1)
        {
            // Drying twice as slowly: every other game step gives its tick back.
            if ((PortFrameLoop::StepCount() & 1u) == 0)
            {
                pParticle->mCounter = static_cast<u16>(pParticle->mCounter + 1);
            }
            return;
        }
        // The last frame: the pool stays as a stain for its own time (the call at counter 0 would end it).
        pTracked = NewPool(pParticle, now);
        if (!pTracked)
        {
            return;
        }
        if (Debug())
        {
            fprintf(stderr, "[gore] pool at %.2f,%.2f stays as a stain\n", pParticle->mpOwnSprite->mXy.x.ToFloat(),
                    pParticle->mpOwnSprite->mXy.y.ToFloat());
        }
    }
    const f64 age = now - pTracked->mPaleBorn;
    if (age >= kPaleSeconds)
    {
        pTracked->mpParticle = NULL;
        return;
    }
    pParticle->mCounter = 1;
    // The pool fades as it dries, in every view.
    if (Sprite* pSprite = pParticle->mpOwnSprite)
    {
        const f32 t = static_cast<f32>(age) / kPaleSeconds;
        const s32 alpha = 31 - static_cast<s32>(19.0f * t + 0.5f); // 31 opaque down to 12 (about 40 %)
        pSprite->SetBlendAndAlpha(1, static_cast<u8>(alpha < 0 ? 0 : alpha));
    }
}

bool IsBigPool(s32 x, s32 y)
{
    const s32 percent = PortSettings::BigPools();
    if (percent <= 0 || !Single())
    {
        return false;
    }
    // Fixed for one pool: from where it lies (the rat port's hash, its pool hash from the sprite's position).
    u32 h = static_cast<u32>(x) * 2654435761u ^ static_cast<u32>(y) * 40503u;
    h ^= h >> 15;
    return static_cast<s32>(h % 100u) < percent;
}

f32 PoolDecalScale(const Sprite* pSprite)
{
    if (!pSprite || pSprite->mSpriteTypeEnum != sprite_types_enum::code_obj2_8 || !gObjectDefinitions)
    {
        return 1.0f;
    }
    const s32 frame = pSprite->mTypeSpriteIdx - gObjectDefinitions->mDef112BaseSpriteIdx;
    if (frame < 191 || frame > 196)
    {
        return 1.0f; // not a pool of blood (a skid mark, a print)
    }
    return IsBigPool(pSprite->mXy.x.mValue, pSprite->mXy.y.mValue) ? kBigPoolScale : 1.0f;
}

void TestKillNearest()
{
    Ped* pMe = LocalPlayerPed();
    if (!pMe || !gPedPool)
    {
        return;
    }
    Ped* pBest = NULL;
    f32 best = 1e9f;
    for (Ped* p = gPedPool->mPool.mpPrev; p; p = p->mpNext)
    {
        if (p == pMe || !p->mGameObject || p->mPedState1 == ped_state_1::dead_9 || p->mPedType == ped_type::player_2)
        {
            continue;
        }
        const f32 dx = p->mCam.x.ToFloat() - pMe->mCam.x.ToFloat();
        const f32 dy = p->mCam.y.ToFloat() - pMe->mCam.y.ToFloat();
        const f32 d = dx * dx + dy * dy;
        if (d < best)
        {
            best = d;
            pBest = p;
        }
    }
    if (!pBest)
    {
        fprintf(stderr, "[gore] test kill: no pedestrian around\n");
        return;
    }
    fprintf(stderr, "[gore] test kill: ped type %d at %.2f,%.2f (%.1f blocks)\n", pBest->mPedType,
            pBest->mCam.x.ToFloat(), pBest->mCam.y.ToFloat(), sqrtf(best));
    pBest->Kill();
}

void TestKillPlayer()
{
    if (Ped* pMe = LocalPlayerPed())
    {
        fprintf(stderr, "[gore] test kill: the player at %.2f,%.2f\n", pMe->mCam.x.ToFloat(), pMe->mCam.y.ToFloat());
        pMe->Kill();
    }
}

void TestSpawnPool()
{
    Ped* pMe = LocalPlayerPed();
    if (!pMe || !pMe->mGameObject || !gParticle_8)
    {
        return;
    }
    // Two blocks along the way the player faces (Char::Update walks with sine / cosine of the rotation).
    const Ang16 rotation = pMe->mGameObject->mSpritePtr->mRotation;
    const Fix16 x = pMe->mCam.x + Ang16::sine(rotation) * Fix16(2);
    const Fix16 y = pMe->mCam.y + Ang16::cosine(rotation) * Fix16(2);
    fprintf(stderr, "[gore] test pool at %.2f,%.2f z %.2f (big %d)\n", x.ToFloat(), y.ToFloat(), pMe->mCam.z.ToFloat(),
            IsBigPool(x.mValue, y.mValue) ? 1 : 0);
    // As a dying ped does (Ped.cpp): feet and tyres through it leave their marks.
    PortBloodEffects::Pool(x, y, pMe->mCam.z);
    gParticle_8->SpawnBlood(x, y, pMe->mCam.z);
}

void Reset()
{
    sNumBodies = 0;
    for (s32 i = 0; i < kMaxTrackedPools; i++)
    {
        sPools[i].mpParticle = NULL;
        sPools[i].mPaleBorn = 0.0;
    }
}
} // namespace PortGore
