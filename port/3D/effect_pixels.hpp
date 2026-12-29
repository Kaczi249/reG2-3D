// The moving effects' textures (turn 1021): fireball, flame, smoke and water, generated instead of drawn. Each is a
// shape in turbulent noise; the ones that change as they age are a run of frames, so that a ball of fire breaks up into
// rags and soot instead of fading as one soft disc. Used by models3d_draw.cpp (MakeEffectPixels) for the slots from
// kFxFireball up; the slot numbers are PortParticles' (port/src/particles.hpp).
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

// Round heads with sharp creases between them, as billowing smoke has: 0 in a crease, 1 on a head.
inline float Billow(float x, float y)
{
    const auto fold = [](float n) { return Clamp01(2.2f * fabsf(2.0f * n - 1.0f)); };
    const float wx = x + 0.9f * (Fbm(x * 0.9f + 4.0f, y * 0.9f + 60.0f) - 0.5f);
    const float wy = y + 0.9f * (Fbm(x * 0.9f + 70.0f, y * 0.9f + 8.0f) - 0.5f);
    return 0.55f * fold(Fbm(wx, wy)) + 0.29f * fold(Fbm(wx * 2.1f + 9.0f, wy * 2.1f + 4.0f)) +
           0.16f * fold(Fbm(wx * 4.3f + 2.0f, wy * 4.3f + 31.0f));
}

// A fire's colour by its heat: soot, dark red, orange, yellow, near white.
inline void HeatColour(float heat, float rgb[3])
{
    static const float kStops[6][4] = {{0.00f, 0.07f, 0.055f, 0.05f}, {0.22f, 0.24f, 0.075f, 0.03f},
                                       {0.42f, 0.88f, 0.21f, 0.03f},  {0.64f, 1.00f, 0.47f, 0.07f},
                                       {0.84f, 1.00f, 0.76f, 0.27f},  {1.00f, 1.00f, 0.95f, 0.74f}};
    heat = Clamp01(heat);
    int i = 0;
    while (i < 4 && heat > kStops[i + 1][0])
    {
        i++;
    }
    const float t = Clamp01((heat - kStops[i][0]) / (kStops[i + 1][0] - kStops[i][0]));
    for (int c = 0; c < 3; c++)
    {
        rgb[c] = kStops[i][c + 1] + (kStops[i + 1][c + 1] - kStops[i][c + 1]) * t;
    }
}

// How far inside a lumpy cloud a point is: over 0 inside, with the lumps as the relief.
inline float CloudHeight(float nx, float ny, float seed)
{
    const float wx = nx + 0.42f * (Fbm(nx * 1.6f + seed, ny * 1.6f + 3.0f) - 0.5f);
    const float wy = ny + 0.42f * (Fbm(nx * 1.6f + 11.0f, ny * 1.6f + seed) - 0.5f);
    const float lump = Billow(wx * 1.5f + seed * 1.7f, wy * 1.5f + seed * 0.6f + 40.0f);
    const float r = sqrtf(nx * nx + ny * ny);
    return 0.86f - r + 0.46f * (lump - 0.45f);
}

// One texel (nx, ny in -1..1, ny down) of a slot from PortParticles::kFireball up: rgb and alpha, 0..1.
inline void Texel(int slot, float nx, float ny, float rgb[3], float* pAlpha)
{
    using namespace PortParticles;
    const float r = sqrtf(nx * nx + ny * ny);
    const float rim = Clamp01((1.0f - r) * 7.0f); // nothing reaches the quad's edge
    float a = 0.0f;
    rgb[0] = rgb[1] = rgb[2] = 1.0f;
    if (slot >= kFireball && slot < kFireball + kFireballFrames)
    {
        // White-hot and whole at first; then holes eat into it from the rim, the creases go to soot, and the last
        // frame is a few glowing rags in smoke.
        const float t = static_cast<float>(slot - kFireball) / static_cast<float>(kFireballFrames - 1);
        const float h = CloudHeight(nx, ny, 5.0f + 0.22f * t);
        const float lump = Billow(nx * 1.9f + 7.0f + 0.5f * t, ny * 1.9f + 1.0f + 0.7f * t);
        const float eaten = 0.72f * t * t;
        a = Smooth(0.02f, 0.20f + 0.10f * t, h - eaten * (1.05f - lump));
        const float heat = 0.60f + 0.50f * h + 0.80f * (lump - 0.5f) - 0.60f * t;
        HeatColour(heat, rgb);
        a *= rim * (1.0f - 0.25f * t);
    }
    else if (slot >= kFlame && slot < kFlame + kFlameFrames)
    {
        // A tongue of flame standing on the quad's lower edge: it leans about, thins to a tip and tears off there.
        const float t = static_cast<float>(slot - kFlame) / static_cast<float>(kFlameFrames - 1);
        const float up = (1.0f - ny) * 0.5f;
        const float sway = (Fbm(up * 2.1f - 2.2f * t, 13.0f) - 0.5f) * 1.25f * up;
        const float width = 0.62f * powf(Clamp01(up * 5.0f), 0.5f) * powf(Clamp01(1.02f - up), 0.62f) + 0.02f;
        const float body = 1.0f - fabsf(nx - sway) / width;
        const float n = Fbm(nx * 2.7f + 21.0f, up * 2.6f - 2.4f * t + 50.0f);
        const float grow = Smooth(0.0f, 0.25f, t + 0.12f);
        const float v = body * grow + (n - 0.52f) * (0.9f + 1.1f * up) - 0.95f * Clamp01(t - 0.35f) - 0.12f * up;
        a = Smooth(0.03f, 0.30f, v) * Smooth(0.0f, 0.13f, up) * Clamp01((1.0f - fabsf(nx)) * 7.0f) *
            Clamp01((1.0f - up) * 9.0f);
        HeatColour(0.46f + 0.62f * v - 0.20f * up - 0.10f * t, rgb);
    }
    else if (slot >= kBillow && slot < kBillow + kBillowShapes)
    {
        // Smoke: four lumps, each lit from its upper left; the quad's tint is the smoke's colour.
        const float seed = 20.0f + 9.3f * static_cast<float>(slot - kBillow);
        const float h = CloudHeight(nx, ny, seed);
        const float slope = h - CloudHeight(nx - 0.07f, ny - 0.10f, seed);
        a = Smooth(-0.04f, 0.62f, h) * rim * 0.95f;
        const float shade = Clamp01(0.78f - 1.35f * slope + 0.10f * h);
        rgb[0] = rgb[1] = rgb[2] = 0.42f + 0.58f * shade;
    }
    else if (slot == kMist)
    {
        const float n = Fbm(nx * 3.1f + 5.0f, ny * 3.1f + 9.0f);
        a = Smooth(0.05f, 0.95f, 1.0f - r + 0.7f * (n - 0.5f)) * rim * (0.55f + 0.6f * n);
    }
    else if (slot == kDrops)
    {
        // Loose drops, thicker and larger towards the middle, each with a bright spot.
        for (int i = 0; i < 54; i++)
        {
            const float ang = 6.2831853f * Hash(i, 3), away = 0.88f * powf(Hash(i, 7), 0.75f);
            const float size = (0.022f + 0.050f * Hash(i, 11)) * (1.25f - 0.75f * away);
            const float dx = nx - cosf(ang) * away, dy = ny - sinf(ang) * away;
            // Drawn out along the way it flies, away from the middle.
            const float along = dx * cosf(ang) + dy * sinf(ang), across = dy * cosf(ang) - dx * sinf(ang);
            const float d = sqrtf(along * along * 0.30f + across * across) / size;
            const float drop = 1.0f - Smooth(0.55f, 1.15f, d);
            if (drop > a)
            {
                a = drop;
                const float shine = 0.72f + 0.28f * Smooth(0.8f, 0.1f, d);
                rgb[0] = shine * 0.95f;
                rgb[1] = shine * 0.98f;
                rgb[2] = 1.0f;
            }
        }
        a *= 0.92f;
    }
    else if (slot == kStream)
    {
        // A length of a jet along x: threads that run with it, frayed at the sides, faded at both ends so that one
        // piece runs into the next.
        const float threads = Fbm(nx * 1.4f + 3.0f, ny * 6.5f + 8.0f);
        const float edge = 1.0f - fabsf(ny) * (1.05f + 0.55f * Noise(nx * 5.0f + 2.0f, ny * 2.0f + 6.0f));
        a = Smooth(0.0f, 0.55f, edge) * (0.45f + 0.75f * threads) * Smooth(1.0f, 0.45f, fabsf(nx));
        const float shine = 0.80f + 0.35f * (threads - 0.4f);
        rgb[0] = Clamp01(shine);
        rgb[1] = Clamp01(shine + 0.05f);
        rgb[2] = Clamp01(shine + 0.12f);
    }
    else if (slot == kCrown)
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
