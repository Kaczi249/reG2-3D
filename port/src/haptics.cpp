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
#include "../3D/frame3d.hpp"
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

// The surface's shake at full speed: grass and dirt are the heavy, slow rumble; the sidewalk's slabs and the metal
// floor the fine, fast one; wood and plain field a mix. The carriageway and water stay quiet (the boat's wake is the
// game's own).
void Feel(Surface surface, f32* pLow, f32* pHigh)
{
    switch (surface)
    {
        case kGrass:
            *pLow = 0.30f, *pHigh = 0.10f;
            break;
        case kField:
            *pLow = 0.20f, *pHigh = 0.15f;
            break;
        case kPavement:
            *pLow = 0.08f, *pHigh = 0.25f;
            break;
        case kMetal:
            *pLow = 0.06f, *pHigh = 0.21f;
            break;
        case kWood:
            *pLow = 0.16f, *pHigh = 0.12f;
            break;
        default:
            *pLow = 0.0f, *pHigh = 0.0f;
            break;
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

// The adaptive triggers' effects for this step. Driving: RT (the throttle) pulls back harder the faster the car goes
// and the more grip the surface has (softer on grass and dirt), LT (the brake) with the speed alone, and with the
// wheels locked or the handbrake on LT vibrates through its upper half (the tyres' own feedback). On foot: in the 3D
// view LT has a break point where the aim engages, and RT (twin stick's attack) has a gun's trigger break, firmer with
// a weapon in hand. Everywhere else both are cleared.
void UpdateTriggers(const Ped* pPed, const Car* pCar, const CarPhysics* pPhysics, Surface surface, f32 speedKmh)
{
    unsigned char right[11];
    unsigned char left[11];
    ClearEffect(right);
    ClearEffect(left);
    const f32 speed = Clamp01(speedKmh / kFullSpeedKmh);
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
            RigidEffect(right, 0, 20 + static_cast<int>((25.0f + 95.0f * speed) * grip));
            if (pPhysics->mDriveWheelsLockedQ > 0 || pPhysics->mIsHandBrakeOn)
            {
                SectionVibrationEffect(left, 60, 230, 140, 0, 80, 140, 30);
            }
            else
            {
                RigidEffect(left, 0, 20 + static_cast<int>(130.0f * speed));
            }
        }
    }
    else if (pPed && !pPed->mCar)
    {
        if (port_TwinStick() == 1)
        {
            Player* pPlayer = gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
            const bool armed = pPlayer && pPlayer->GetCurrPlayerWeapon() != NULL;
            SectionEffect(right, 100, 140, armed ? 160 : 64);
        }
        if (PortFrame3D::TppActive())
        {
            SectionEffect(left, 90, 130, 160);
        }
    }
    port_SetAdaptiveTriggers(right, left);
}

f32 sLow, sHigh; // last published surface shake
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
    if (!pPhysics)
    {
        sLow = sHigh = 0.0f;
        sLastSurface = kNone;
        sWasInCar = false;
    }
    else
    {
        const f32 speed = Clamp01(speedKmh / kFullSpeedKmh);
        f32 low, high;
        Feel(surface, &low, &high);
        low *= speed;
        high *= speed;
        if (!sWasInCar)
        {
            // Getting in: start at the surface's own level, no ease from the last car's surface.
            sLow = low;
            sHigh = high;
            sWasInCar = true;
        }
        sLow += (low - sLow) * kSurfaceEase;
        sHigh += (high - sHigh) * kSurfaceEase;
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
            if (sDbg)
            {
                fprintf(stderr, "[haptics] surface %s at %.1f km/h\n", kSurfaceNames[surface], speedKmh);
            }
        }
        if (sDbg)
        {
            static int sLines;
            if ((sLines++ % 30) == 0)
            {
                fprintf(stderr, "[haptics] surface %s speed %.1f km/h rumble %.3f %.3f\n", kSurfaceNames[surface],
                        speedKmh, sLow, sHigh);
            }
        }
    }
    port_SurfaceRumble(sLow, sHigh);
    UpdateTriggers(pPed, pCar, pPhysics, surface, speedKmh);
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
