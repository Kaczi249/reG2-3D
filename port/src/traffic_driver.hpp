// reG2-3D: one look for a traffic driver, at the wheel and thrown out of the car.
//
// The original has one Ped driving all of the ambient traffic (PedManager::CreateDummyDriver) and never draws it. The
// body that lands in the street is made when the door opens, in one of four outfits at random
// (PedManager::SpawnRunAwayGuy). With the drivers visible that swap shows, so the outfit is picked by the car, from the
// same four. SpawnRunAwayGuy is untouched and still draws its random number, so the game's stream is the original's.
// REG2_3D_DRIVERLOOK=0 leaves the original's random outfit on the body.
#pragma once

#include "../../Source/Car.hpp"
#include "../../Source/Ped.hpp"
#include "../../Source/enums.hpp"
#include "../../Source/ped_graphic_type.hpp"
#include "net_hooks.hpp"

#include <cstdlib>

namespace PortTrafficDriver
{
inline bool SameLook()
{
    static const bool same = []
    {
        const char* p = getenv("REG2_3D_DRIVERLOOK");
        return !p || atoi(p) != 0;
    }();
    return same;
}

// The driver's own number: what the outfit and the head are picked by. In a network game the server's number of the car,
// so everybody sees the same driver.
inline unsigned int Key(const Car* pCar)
{
    return static_cast<unsigned int>(gPortCarHornId ? gPortCarHornId(pCar) : pCar->mCarId) * 2654435761u;
}

inline int Remap(const Car* pCar)
{
    return ped_remap_enum::ped_remap_blue_dummy + static_cast<int>((Key(pCar) >> 8) % 4u);
}

// The last drivers thrown out and their numbers, for the head the 3D view gives them.
struct Thrown
{
    int mPed;
    unsigned int mKey;
};
inline Thrown gThrown[64];
inline unsigned int gThrownNext;

// Right after SpawnRunAwayGuy.
inline void Dress(Ped* pPed, const Car* pCar)
{
    if (!pPed || !SameLook())
    {
        return;
    }
    pPed->set_remap(static_cast<u8>(Remap(pCar)));
    gThrown[gThrownNext++ % 64u] = {static_cast<int>(pPed->get_id()), Key(pCar)};
}

// The number of a driver thrown out, 0 for anybody else.
inline unsigned int ThrownKey(const Ped* pPed)
{
    const int id = static_cast<int>(pPed->get_id());
    for (const Thrown& t : gThrown)
    {
        if (t.mKey && t.mPed == id && pPed->mGraphicType == ped_graphic_type::civilian_0 &&
            pPed->get_remap() >= ped_remap_enum::ped_remap_blue_dummy && pPed->get_remap() <= ped_remap_enum::ped_remap_short_sleeve)
        {
            return t.mKey;
        }
    }
    return 0;
}
} // namespace PortTrafficDriver
