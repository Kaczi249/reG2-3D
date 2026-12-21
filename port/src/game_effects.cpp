#include "game_effects.hpp"
#include "blood_effects.hpp"
// reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GORE's kept bodies (port/src/gore.cpp)
#include "gore.hpp"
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
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): GORE's kept bodies and stains
    PortGore::Reset();
}
} // namespace PortEffects
