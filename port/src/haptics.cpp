// reG2-3D (turn 844): HAPTICS — see haptics.hpp.
#include "haptics.hpp"

#if defined(GTA2_PORT_SDL)

#include "Car.hpp"
#include "CarPhysics.hpp"
#include "Game.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "enums.hpp"
#include "gtx_0x106C.hpp"
#include "map_0x370.hpp"
#include "rumble.hpp"
#include "settings.hpp"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// compat/src/pad.cpp: the rumble mixer's continuous channel (port_SurfaceRumble), the event shakes (port_Rumble, the
// kerb's bump), the DualSense trigger effects (port_SetAdaptiveTriggers) and the twin stick's on-foot state.
void port_Rumble(float low, float high, int ms);
void port_SurfaceRumble(float low, float high);
void port_SetAdaptiveTriggers(const unsigned char* pRight, const unsigned char* pLeft);
int port_TwinStick();

namespace PortHaptics
{
namespace
{
// One km/h in the game's cells per step (hud_sa.cpp's speedometer: 30 steps a second, a cell about 2.2 m), and the
// speed the surface's shake reaches its full strength at.
const f32 kCellsPerKmh = 1.0f / (30.0f * 2.2f * 3.6f);
const f32 kFullSpeedKmh = 85.0f;
// reG2-3D (turn 846): the game's logic steps a second — the surface's impulses are counted in whole steps so a cycle is
// a clean rhythm rather than a phase-beaten one.
const f32 kStepsPerSec = 30.0f;
// The surface's own shake eases in and out over a few steps (a time constant of about 0.1 s at 30 steps a second).
const f32 kSurfaceEase = 0.35f;
// A crossing onto or off a rough surface is a short bump above this speed (km/h).
const f32 kBumpSpeedKmh = 8.0f;
// The debug log (REG2_3D_HAPTICSDBG=1): the surface, the speed and the shake published each step they change.
const bool sDbg = getenv("REG2_3D_HAPTICSDBG") != NULL;

f32 Clamp01(f32 v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

enum Surface
{
    kRoad,
    kPavement,
    kGrass,
    kField,
    kMetal,
    kWood,
    kWater,
    kNone,
};

const char* const kSurfaceNames[] = {"road", "pavement", "grass", "field", "metal", "wood", "water", "none"};

// What the car is driving on: the tile's own spec first (grass and dirt, wood, metal, water), then the block's type
// (PAVEMENT is the sidewalk and the plazas, FIELD the open ground, ROAD the carriageway — smooth).
Surface Classify(const CarPhysics* pPhysics)
{
    const s32 spec = pPhysics->mBlockSpec;
    if (spec == tile_spec::grass_dirt_floor || spec == tile_spec::grass_dirt_wall)
    {
        return kGrass;
    }
    if (spec == tile_spec::water || pPhysics->mSurfaceType == car_surface_type::remapped_water_tile_7 ||
        pPhysics->mSurfaceType == car_surface_type::water_surface_8 ||
        pPhysics->mSurfaceType == car_surface_type::water_tile_9)
    {
        return kWater;
    }
    if (spec == tile_spec::wood_floor)
    {
        return kWood;
    }
    if (spec == tile_spec::metal_floor)
    {
        return kMetal;
    }
    const gmp_block_info* pBlock =
        gMap_0x370 ? gMap_0x370->GetBlock(pPhysics->mCp1.x.ToInt(), pPhysics->mCp1.y.ToInt(),
                                          (pPhysics->mCp3 - Fix16(1)).ToInt())
                   : NULL;
    const u8 type = pBlock ? GET_BLOCK_TYPE(pBlock->mSlopeType) : 0;
    return type == PAVEMENT ? kPavement : (type == FIELD ? kField : (type == ROAD ? kRoad : kNone));
}

// reG2-3D (turn 846): a surface's shake at full speed (the speed share multiplies it). mLow/mHigh are the continuous
// part; a surface with mPulseRate beats its mPulseLow/mPulseHigh part in impulses instead, one per slab or plate joint,
// whose rate rises with the speed and whose level decays over the joint (mSharp): the sidewalk is felt as repeated
// thumps rather than a constant buzz. mPulseRate is impulses a second for each km/h (a slab every 1.25..1.5 m),
// mMaxPulseHz the fastest the 30 steps a second carry cleanly.
struct SurfaceFeel
{
    f32 mLow;
    f32 mHigh;
    f32 mPulseLow;
    f32 mPulseHigh;
    f32 mPulseRate;
    f32 mMaxPulseHz;
    f32 mSharp;
};

SurfaceFeel Feel(Surface surface)
{
    switch (surface)
    {
        case kGrass:
            // Grass and dirt: one slow, heavy rumble.
            return {0.30f, 0.10f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
        case kField:
            return {0.20f, 0.15f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
        case kPavement:
            // The sidewalk's slabs: a thump at each joint (about 1.25 m apart) with a thin roll of the wheels between.
            return {0.04f, 0.06f, 0.30f, 0.20f, 1.0f / 4.5f, 10.0f, 3.0f};
        case kMetal:
            // The metal floor's plates clatter quicker and harsher.
            return {0.03f, 0.05f, 0.10f, 0.26f, 1.0f / 3.2f, 15.0f, 2.5f};
        case kWood:
            // Wooden planks: a lower, slower knock.
            return {0.0f, 0.02f, 0.24f, 0.10f, 1.0f / 5.5f, 8.0f, 2.5f};
        default:
            // The carriageway and water stay quiet (the boat's wake is the game's own).
            return {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    }
}

int Byte(int v)
{
    return v < 0 ? 0 : (v > 255 ? 255 : v);
}

// Forces in steps of 8: as the speed rises the throttle and brake forces change gradually, and the pad is written only
// when a value moves, not every logic step.
int Force(int v)
{
    const int q = ((Byte(v) + 4) / 8) * 8;
    return q > 255 ? 255 : q;
}

// DualSense trigger effect blocks (11 bytes: the mode, then its parameters; the rest zero). The modes are the output
// report 0x02's (reverse engineered; SDL's testcontroller.c uses the same blocks):
//   0x01 rigid:   [0x01, start, force]
//   0x02 section: [0x02, start, end, force]
//   0x06 section + vibration: [0x06, start, end, force, near release, near middle, pressed, Hz]
// 0x05 with zeroes clears an effect (as SDL's test and the trigger-control library's reset do).
void ClearEffect(unsigned char* pEffect)
{
    memset(pEffect, 0, 11);
    pEffect[0] = 0x05;
}

void RigidEffect(unsigned char* pEffect, int start, int force)
{
    ClearEffect(pEffect);
    pEffect[0] = 0x01;
    pEffect[1] = static_cast<unsigned char>(Byte(start));
    pEffect[2] = static_cast<unsigned char>(Force(force));
}

void SectionEffect(unsigned char* pEffect, int start, int end, int force)
{
    ClearEffect(pEffect);
    pEffect[0] = 0x02;
    pEffect[1] = static_cast<unsigned char>(Byte(start));
    pEffect[2] = static_cast<unsigned char>(Byte(end));
    pEffect[3] = static_cast<unsigned char>(Force(force));
}

void SectionVibrationEffect(unsigned char* pEffect, int start, int end, int force, int nearRelease, int nearMiddle,
                            int pressed, int hz)
{
    ClearEffect(pEffect);
    pEffect[0] = 0x06;
    pEffect[1] = static_cast<unsigned char>(Byte(start));
    pEffect[2] = static_cast<unsigned char>(Byte(end));
    pEffect[3] = static_cast<unsigned char>(Force(force));
    pEffect[4] = static_cast<unsigned char>(Force(nearRelease));
    pEffect[5] = static_cast<unsigned char>(Force(nearMiddle));
    pEffect[6] = static_cast<unsigned char>(Force(pressed));
    pEffect[7] = static_cast<unsigned char>(Byte(hz));
}

// reG2-3D (turn 846): the car's own weight as a share (0 a 7 t compact such as the Bug, 1 the 52 t Tank: the game's
// mass is the gci table's, x1.1, and x1.05 with the driver, Car::GetMass()) and its own top speed in km/h
// (Car::GetMaxSpeed() falls as the car is smashed up), so the pedals feel like this car at this speed, not a fixed curve.
f32 MassShare(const Car* pCar)
{
    return Clamp01((pCar->GetMass().ToFloat() - 8.0f) / 44.0f);
}

f32 MaxSpeedKmh(const Car* pCar)
{
    const f32 max = pCar->GetMaxSpeed().ToFloat() / kCellsPerKmh;
    return max > 15.0f ? max : 15.0f;
}

// The adaptive triggers' effects for this step. Driving: RT (the throttle) pulls back harder with the car's weight and
// as the speed nears its own top (the effort climbs slowly, then steeply near the limit) and softer on loose surfaces
// (grip), LT (the brake) with the speed, heavier cars firmer, and with the wheels locked or the handbrake on LT
// vibrates through its upper half (the tyres' own feedback, heavier cars slower and firmer). reG2-3D (turn 848): the
// ground's own shake (the surface rumble's level this step, impulses included) pushes back at both triggers too, so
// the sidewalk's joints kick the throttle and brake in time with the motors and grass or dirt hold them firmer. On
// foot: RT (twin stick's attack) has a gun's trigger break while a weapon is in hand, nothing for the fists; no
// resistance while aiming. Everywhere else both are cleared, and the whole trigger side is off with the DUALSENSE
// setting.
void UpdateTriggers(const Ped* pPed, const Car* pCar, const CarPhysics* pPhysics, Surface surface, f32 speedKmh,
                    f32 shake)
{
    unsigned char right[11];
    unsigned char left[11];
    ClearEffect(right);
    ClearEffect(left);
    if (!PortSettings::DualSense())
    {
        port_SetAdaptiveTriggers(right, left);
        return;
    }
    if (pCar && pPhysics && pCar->mDriver == pPed)
    {
        if (pPhysics->mSurfaceType != car_surface_type::air_surface_6)
        {
            f32 grip = 1.0f;
            switch (surface)
            {
                case kGrass:
                    grip = 0.55f;
                    break;
                case kField:
                    grip = 0.65f;
                    break;
                case kPavement:
                    grip = 0.80f;
                    break;
                case kMetal:
                    grip = 0.75f;
                    break;
                case kWood:
                    grip = 0.80f;
                    break;
                default:
                    break;
            }
            const f32 speed = Clamp01(speedKmh / MaxSpeedKmh(pCar));
            const f32 weight = MassShare(pCar);
            // reG2-3D (turn 848): the ground's kick at the trigger, 90 force at full shake: on the sidewalk each joint's
            // impulse bounces the trigger, on grass and dirt the steady rumble holds it firmer. The same values the
            // rumble motors get this step, so trigger and vibration move together.
            const f32 kick = 90.0f * Clamp01(shake);
            // The throttle's effort: gently up with the speed, then steeply near the car's own top (the limiter).
            const f32 load = 0.5f * speed + 0.5f * speed * speed * speed;
            RigidEffect(right, 0,
                        12 + static_cast<int>((18.0f + 78.0f * load) * grip + 52.0f * weight * (0.35f + 0.65f * speed) +
                                              kick));
            if (pPhysics->mDriveWheelsLockedQ > 0 || pPhysics->mIsHandBrakeOn)
            {
                SectionVibrationEffect(left, 50, 235, static_cast<int>(120.0f + 45.0f * weight + kick * 0.5f), 0,
                                       static_cast<int>(70.0f + 25.0f * weight), static_cast<int>(120.0f + 40.0f * weight),
                                       static_cast<int>(34.0f - 10.0f * weight));
            }
            else
            {
                RigidEffect(left, 0, 10 + static_cast<int>((85.0f + 65.0f * weight) * speed + kick * 0.8f));
            }
        }
    }
    else if (pPed && !pPed->mCar)
    {
        // reG2-3D (turn 848): the attack trigger's break only with a weapon in hand (the fists give nothing) and no
        // resistance on the aim trigger.
        if (port_TwinStick() == 1)
        {
            Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
            if (pPlayer && pPlayer->GetCurrPlayerWeapon() != NULL)
            {
                SectionEffect(right, 100, 140, 160);
            }
        }
    }
    port_SetAdaptiveTriggers(right, left);
}

f32 sLow, sHigh;           // the surface's continuous shake (eased)
f32 sPulseLow, sPulseHigh; // its impulse amplitudes (eased)
f32 sPhase;                // the impulse's phase, 0..1 (one joint per cycle)
Surface sLastSurface = kNone;
bool sWasInCar;
} // namespace

void AfterStep()
{
    const Ped* pPed = PortRumble::ActivePed();
    const Car* pCar = pPed ? pPed->mCar : NULL;
    const CarPhysics* pPhysics = pCar ? pCar->mPhysics : NULL;
    Surface surface = kNone;
    f32 speedKmh = 0.0f;
    if (pPhysics && pPhysics->mSurfaceType != car_surface_type::air_surface_6)
    {
        surface = Classify(pPhysics);
        speedKmh = pCar->GetVelocity().ToFloat() / kCellsPerKmh;
    }
    f32 low = 0.0f;
    f32 high = 0.0f;
    if (!pPhysics)
    {
        sLow = sHigh = sPulseLow = sPulseHigh = 0.0f;
        sPhase = 0.0f;
        sLastSurface = kNone;
        sWasInCar = false;
    }
    else
    {
        const f32 speed = Clamp01(speedKmh / kFullSpeedKmh);
        const SurfaceFeel feel = Feel(surface);
        const f32 targetLow = feel.mLow * speed;
        const f32 targetHigh = feel.mHigh * speed;
        const f32 targetPulseLow = feel.mPulseLow * speed;
        const f32 targetPulseHigh = feel.mPulseHigh * speed;
        if (!sWasInCar)
        {
            // Getting in: start at the surface's own level, no ease from the last car's surface.
            sLow = targetLow;
            sHigh = targetHigh;
            sPulseLow = targetPulseLow;
            sPulseHigh = targetPulseHigh;
            sWasInCar = true;
        }
        sLow += (targetLow - sLow) * kSurfaceEase;
        sHigh += (targetHigh - sHigh) * kSurfaceEase;
        sPulseLow += (targetPulseLow - sPulseLow) * kSurfaceEase;
        sPulseHigh += (targetPulseHigh - sPulseHigh) * kSurfaceEase;
        // reG2-3D (turn 846): the impulses advance one joint per cycle, in whole logic steps (30 / k Hz), so each joint's
        // thump lands the same way: a short decay from its start (1 - phase)^sharp. Still or on a smooth surface the
        // phase rests, so the first joint after the kerb lands at once.
        f32 hz = feel.mPulseRate * speedKmh;
        if (hz > feel.mMaxPulseHz)
        {
            hz = feel.mMaxPulseHz;
        }
        f32 env = 0.0f;
        if (hz > 0.2f)
        {
            int steps = static_cast<int>(kStepsPerSec / hz + 0.5f);
            const int fastest = static_cast<int>(kStepsPerSec / feel.mMaxPulseHz + 0.999f);
            if (steps < fastest)
            {
                steps = fastest;
            }
            if (steps < 2)
            {
                steps = 2;
            }
            if (steps > 24)
            {
                steps = 24;
            }
            sPhase += 1.0f / static_cast<f32>(steps);
            if (sPhase >= 1.0f)
            {
                sPhase -= floorf(sPhase);
            }
            env = powf(1.0f - sPhase, feel.mSharp);
        }
        else
        {
            sPhase = 0.0f;
        }
        low = sLow + sPulseLow * env;
        high = sHigh + sPulseHigh * env;
        // The kerb's thump as the car crosses onto or off a rough surface at speed: a short event shake on top (the
        // mixer keeps it over the surface's share).
        if (surface != sLastSurface)
        {
            if (sLastSurface != kNone && surface != kRoad && surface != kWater && surface != kNone &&
                speedKmh > kBumpSpeedKmh)
            {
                const f32 bump = (0.08f + 0.22f * speed) * (surface == kGrass || surface == kField ? 1.0f : 0.7f);
                port_Rumble(bump, bump * 0.5f, 70);
            }
            sLastSurface = surface;
            sPhase = 0.0f;
            if (sDbg)
            {
                fprintf(stderr, "[haptics] surface %s at %.1f km/h\n", kSurfaceNames[surface], speedKmh);
            }
        }
        if (sDbg)
        {
            static int sLines;
            if ((sLines++ % 15) == 0)
            {
                fprintf(stderr, "[haptics] surface %s speed %.1f km/h rumble %.3f %.3f (env %.2f)\n",
                        kSurfaceNames[surface], speedKmh, low, high, env);
            }
        }
    }
    port_SurfaceRumble(low, high);
    UpdateTriggers(pPed, pCar, pPhysics, surface, speedKmh, low + high);
}
} // namespace PortHaptics

#else
namespace PortHaptics
{
void AfterStep()
{
}
} // namespace PortHaptics
#endif
