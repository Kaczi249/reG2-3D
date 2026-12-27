#include "game_effects.hpp"
#include "blood_effects.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GORE's kept bodies (port/src/gore.cpp)
#include "gore.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): WEATHER's wisps (port/src/weather.cpp)
#include "weather.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): EXPLOSION EXTRAS' marks and debris (port/src/blastextras.cpp)
#include "blastextras.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the WEAPON WHEEL (port/src/weapon_wheel.cpp)
#include "weapon_wheel.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): MIXTAPE's decoder and library (port/src/mixtape.cpp)
#include "mixtape.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL (port/src/radio_dial.cpp)
#include "radio_dial.hpp"
// reG2-3D (turn 986): the MOD MENU's toggles (port/src/modmenu.cpp)
#include "modmenu.hpp"
#include "fire_smoke.hpp"
#include "gun_fx.hpp"
#include "heat_haze.hpp"
#include "lights.hpp"
#include "shot_flash.hpp"

namespace PortEffects
{
void EndGame()
{
    PortGunFx::Reset();
    PortShotFlash::Clear();
    PortFireSmoke::Reset();
    PortHeatHaze::Reset();
    PortLights::Reset();
    PortBloodEffects::Reset();
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GORE's kept bodies and stains, WEATHER's wisps, EXPLOSION EXTRAS
    PortGore::Reset();
    PortWeather::Reset();
    PortBlastExtras::Reset();
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the WEAPON WHEEL closes
    PortWeaponWheel::Reset();
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): MIXTAPE stops and lets the library go
    PortMixtape::Reset();
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): the RADIO DIAL closes
    PortRadioDial::Reset();
    // reG2-3D (turn 986): the MOD MENU closes and its toggles go back to off
    PortModMenu::Reset();
}
} // namespace PortEffects
