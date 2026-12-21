#include "cameraextras.hpp"
#include "settings.hpp"
#include <math.h>

namespace PortCameraExtras
{
namespace
{
// As the rat port's defaults: +25 % boom and 1.2 blocks of lead at the car's top speed.
const f32 kSpeedDistanceMax = 0.25f;
const f32 kLeadBlocks = 1.2f;

f32 Clamp01(f32 v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}
} // namespace

f32 BoomScale(f32 speed01)
{
    f32 scale = static_cast<f32>(PortSettings::CameraDistance()) / 100.0f;
    if (PortSettings::SpeedDistance() && speed01 > 0.0f)
    {
        scale *= 1.0f + kSpeedDistanceMax * Clamp01(speed01);
    }
    return scale;
}

void LookAhead(f32* pFocusX, f32* pFocusY, f32 heading, f32 speed01)
{
    if (!pFocusX || !pFocusY || !PortSettings::LookAhead() || speed01 <= 0.0f)
    {
        return;
    }
    const f32 lead = kLeadBlocks * Clamp01(speed01);
    *pFocusX += sinf(heading) * lead;
    *pFocusY += cosf(heading) * lead;
}
} // namespace PortCameraExtras
