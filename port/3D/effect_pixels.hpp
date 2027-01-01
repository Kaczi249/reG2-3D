// The rain's textures (turn 1034): the water a drop throws up and a sheet of far streaks, generated instead of drawn. Used by
// models3d_draw.cpp (MakeEffectPixels) for the slots from PortParticles::kCrown up (port/src/particles.hpp).
#pragma once

#include "../src/particles.hpp"
#include <math.h>

namespace PortEffectPixels
{
inline float Clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

inline float Smooth(float e0, float e1, float v)
{
    const float t = Clamp01((v - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

inline float Hash(int x, int y)
{
    unsigned int h = static_cast<unsigned int>(x) * 374761393u + static_cast<unsigned int>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
}

inline float Noise(float x, float y)
{
    const float fx = floorf(x), fy = floorf(y);
    const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
    const float tx = x - fx, ty = y - fy;
    const float sx = tx * tx * (3.0f - 2.0f * tx), sy = ty * ty * (3.0f - 2.0f * ty);
    const float a = Hash(ix, iy), b = Hash(ix + 1, iy), c = Hash(ix, iy + 1), d = Hash(ix + 1, iy + 1);
    const float v0 = a + (b - a) * sx, v1 = c + (d - c) * sx;
    return v0 + (v1 - v0) * sy;
}

// Three octaves, 0..1. Each lies at its own angle: the noise's lattice shows as a grid of lines otherwise.
inline float Fbm(float x, float y)
{
    return 0.55f * Noise(0.80f * x - 0.60f * y, 0.60f * x + 0.80f * y) +
           0.29f * Noise(0.72f * x + 1.90f * y + 17.0f, -1.90f * x + 0.72f * y + 5.0f) +
           0.16f * Noise(3.95f * x - 1.10f * y + 3.0f, 1.10f * x + 3.95f * y + 29.0f);
}

// One texel (nx, ny in -1..1, ny down) of a slot from PortParticles::kCrown up: rgb and alpha, 0..1.
inline void Texel(int slot, float nx, float ny, float rgb[3], float* pAlpha)
{
    using namespace PortParticles;
    float a = 0.0f;
    rgb[0] = rgb[1] = rgb[2] = 1.0f;
    if (slot == kCrown)
    {
        // Water thrown up from where a jet or a body strikes: a fan of spikes over the quad's lower edge.
        const float up = (1.0f - ny) * 0.5f;
        const float x = nx, away = sqrtf(x * x + up * up * 1.15f);
        const float ang = atan2f(x, up + 0.05f);
        const float spike = Noise(ang * 5.5f + 40.0f, 2.0f), fine = Fbm(ang * 9.0f + 7.0f, away * 5.0f);
        const float reach = 0.42f + 0.62f * spike * (1.0f - 0.25f * fabsf(ang));
        const float v = 1.0f - away / reach;
        a = Smooth(0.0f, 0.38f, v + 0.45f * (fine - 0.5f)) * (0.55f + 0.5f * fine) * Smooth(0.0f, 0.07f, up);
        a *= Clamp01((1.0f - fabsf(nx)) * 7.0f) * Clamp01((1.0f - up) * 7.0f);
        const float shine = 0.78f + 0.30f * fine;
        rgb[0] = Clamp01(shine);
        rgb[1] = Clamp01(shine + 0.05f);
        rgb[2] = Clamp01(shine + 0.10f);
    }
    else if (slot == kRainSheet)
    {
        // A patch of rain some way off: thin streaks side by side, each faint at its tail and bright at its head (the
        // quad's lower end, ny +1). One quad carries what would be a dozen drops.
        const int count = 13;
        for (int i = 0; i < count; i++)
        {
            const float sx = (static_cast<float>(i) + 0.15f + 0.70f * Hash(i, 61)) / count * 1.88f - 0.94f;
            const float len = 0.24f + 0.26f * Hash(i, 67);
            const float head = -0.94f + len + (1.88f - len) * Hash(i, 71);
            const float t = (ny - (head - len)) / len;
            if (t <= 0.0f || t >= 1.0f)
            {
                continue;
            }
            const float across = (nx - sx) / 0.017f;
            a += expf(-across * across) * Smooth(0.0f, 0.75f, t) * Smooth(1.0f, 0.93f, t) * (0.45f + 0.55f * Hash(i, 73));
        }
    }
    *pAlpha = Clamp01(a);
}
} // namespace PortEffectPixels
