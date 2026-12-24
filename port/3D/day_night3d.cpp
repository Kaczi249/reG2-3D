// reG2-3D: the level's lighting as the 3D view needs it.
//
// The 3D view does not keep a clock or a sun of its own: it asks for the numbers the top-down view has this frame
// (the ambient its tiles are multiplied by, how much of that is daylight, how much of the level's own lights shows)
// and builds its light from them, so the two views cannot show different times of day. The cycle's curve and the
// level's ambient stay in day_night.cpp; this is only the arithmetic that combines them for the 3D side.

#include "day_night.hpp"
#include "rng.hpp"
#include "settings.hpp"
#include "winmain.hpp"

namespace PortDayNight
{
LevelLighting LightingAtHour(f32 hour)
{
    LevelLighting out;
    // NOON (LIGHTING off in the options): the original draws the level with no lighting at all, so the tiles come
    // out as they are — the ambient is the whole light and there is no night to dim it or lamps to add to it.
    if (!gLighting)
    {
        out.mAmbientR = out.mAmbientG = out.mAmbientB = 1.0f;
        out.mDay = 1.0f;
        out.mLights = 0.0f;
        return out;
    }
    // DUSK (or a network game): the level's own ambient and its lights at full strength, as the original has them.
    if (!PortSettings::DayNightCycle() || !gpRng || bStartNetworkGame)
    {
        out.mAmbientR = out.mAmbientG = out.mAmbientB = AmbientLevel();
        out.mDay = 0.0f;
        out.mLights = 1.0f;
        return out;
    }
    // The cycle, with the same tint SetAmbient puts on the top-down ambient — one formula, so the 3D view and the
    // game cannot drift apart as the clock runs.
    const f32 day = DaylightAt(hour);
    const f32 night = 1.0f - day;
    const f32 warm = 4.0f * day * night;
    const f32 level = AmbientLevel() * night + day;
    out.mAmbientR = level * (1.0f + 0.10f * warm - 0.05f * night);
    out.mAmbientG = level * (1.0f - 0.01f * warm - 0.02f * night);
    out.mAmbientB = level * (1.0f - 0.12f * warm + 0.06f * night);
    out.mDay = day;
    out.mLights = night;
    return out;
}

LevelLighting Lighting()
{
    return LightingAtHour(gpRng ? Hour() : 0.0f);
}
} // namespace PortDayNight
