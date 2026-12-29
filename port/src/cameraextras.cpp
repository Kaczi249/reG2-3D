#include "cameraextras.hpp"
#include "settings.hpp"
#include <math.h>

namespace PortCameraExtras
{
namespace
{
// +25 % boom (the rat port's default) and half a block of lead at the car's top speed. The rat port leads by 1.2 blocks:
// the camera then turns about a point in front of the bonnet, and the car swings out of the picture.
const f32 kSpeedDistanceMax = 0.25f;
const f32 kLeadBlocks = 0.5f;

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

f32 LookAheadLead(f32 speed01)
{
    if (!PortSettings::LookAhead() || speed01 <= 0.0f)
    {
        return 0.0f;
    }
    return kLeadBlocks * Clamp01(speed01);
}
} // namespace PortCameraExtras
