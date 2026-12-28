#include "scene_shader.hpp"

#include "reg2_shaders_text.hpp"
// Turn 359: the shared shader constants (port/cmake3d.cmake) — the GL defaults and the Vulkan -D values are one
// source.
#include "reg2_shader_defaults.hpp"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace PortScene
{
// The surface lighting of one pixel, in the units the game's own renderer works in. Both views call these: the 3D
// world, the models and the top-down scene shader, so a lamp, the ambient of the level and the sun cannot drift into
// two different looks between the modes.
//
// What the functions may read (uniforms the including shader declares):
//   SceneLightContribution  nothing — every number is an argument
//   SceneSpecular          uEye (the eye position) and the sun's own uniforms uSunDir / uSunColour
//   SceneWater             uEye, uSkyColour, uSunDir
//   SceneFog               uEye, uSkyColour, uFogDensity, uSunDir, uSunColour, uSunStrength, uModern, uCloudTime
const char* kCoreGlsl = PortShaderText::kCore;

const char* CoreGlsl()
{
    return kCoreGlsl;
}

// The tileable water specular map's pixels: R/G a ripple normal, B the specular intensity, A a crest mask.
void WaterSpecularPixels(int* pSize, std::vector<unsigned char>* pPixels)
{
    // Turn 831: 256 texels and a fifth octave (73 waves a page) — the 128 map's finest wavelets went soft at the
    // water's own sampling scales, which is what left the surface looking like smooth plastic under the glint.
    const int size = 256;
    // A tileable height field built from isotropic value noise (periodic over the page), not from directional sine
    // trains: sine harmonics lay parallel crest lines across the whole surface and read as diagonal stripes, while
    // layered noise gives closed, disordered wavelets that look like a choppy sheet instead. The derivative is the
    // ripple normal, a high-octave noise mask is the sparkle, and the low-octave field is the crest. Nothing here
    // comes from the game's art: the tile's bright pixels enter the specular value in SceneWater instead.
    const auto rand01 = [](int ix, int iy, unsigned int seed) -> double
    {
        unsigned int h = static_cast<unsigned int>(ix) * 374761393u + static_cast<unsigned int>(iy) * 668265263u +
                         seed * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        h ^= h >> 16;
        return static_cast<double>(h & 0xFFFFFFu) / static_cast<double>(0xFFFFFFu);
    };
    const auto noiseAt = [&rand01](double u, double v, int freq, unsigned int seed) -> double
    {
        const double x = u * freq, y = v * freq;
        int xi = static_cast<int>(floor(x)), yi = static_cast<int>(floor(y));
        double fx = x - xi, fy = y - yi;
        const int x0 = ((xi % freq) + freq) % freq;
        const int y0 = ((yi % freq) + freq) % freq;
        const int x1 = (x0 + 1) % freq;
        const int y1 = (y0 + 1) % freq;
        fx = fx * fx * (3.0 - 2.0 * fx);
        fy = fy * fy * (3.0 - 2.0 * fy);
        const double a = rand01(x0, y0, seed) * (1.0 - fx) + rand01(x1, y0, seed) * fx;
        const double b = rand01(x0, y1, seed) * (1.0 - fx) + rand01(x1, y1, seed) * fx;
        return (a * (1.0 - fy) + b * fy) - 0.5;
    };
    const double freqs[5] = {5.0, 11.0, 23.0, 41.0, 73.0};
    const double amps[5] = {1.00, 0.56, 0.32, 0.18, 0.10};
    const double ampSum = 2.16;
    std::vector<float> height(static_cast<size_t>(size) * size);
    for (int y = 0; y < size; y++)
    {
        for (int x = 0; x < size; x++)
        {
            const double u = (x + 0.5) / size;
            const double v = (y + 0.5) / size;
            double h = 0.0;
            for (int o = 0; o < 5; o++)
            {
                h += amps[o] * noiseAt(u, v, static_cast<int>(freqs[o]), 101u + static_cast<unsigned int>(o) * 37u);
            }
            height[static_cast<size_t>(y) * size + x] = static_cast<float>(h / ampSum);
        }
    }
    std::vector<unsigned char> pixels(static_cast<size_t>(size) * size * 4u);
    for (int y = 0; y < size; y++)
    {
        for (int x = 0; x < size; x++)
        {
            const int xm = (x + size - 1) % size;
            const int xp = (x + 1) % size;
            const int ym = (y + size - 1) % size;
            const int yp = (y + 1) % size;
            const float dx = (height[static_cast<size_t>(y) * size + xp] - height[static_cast<size_t>(y) * size + xm]) * 0.5f;
            const float dy = (height[static_cast<size_t>(yp) * size + x] - height[static_cast<size_t>(ym) * size + x]) * 0.5f;
            float nx = -dx * 11.0f;
            float ny = -dy * 11.0f;
            const float len = std::sqrt(nx * nx + ny * ny + 1.0f);
            nx /= len;
            ny /= len;
            const double u = (x + 0.5) / size;
            const double v = (y + 0.5) / size;
            const double body = 0.5 + 1.4 * noiseAt(u, v, 3, 9001u);
            double ridge = 0.5 + 1.8 * noiseAt(u, v, 29, 7007u);
            ridge = ridge < 0.0 ? 0.0 : (ridge > 1.0 ? 1.0 : ridge);
            ridge = ridge * ridge * (3.0 - 2.0 * ridge);
            const double spec = 0.32 + 0.45 * body + 0.55 * ridge;
            const float specClamped = static_cast<float>(spec < 0.0 ? 0.0 : (spec > 1.0 ? 1.0 : spec));
            const float h = height[static_cast<size_t>(y) * size + x];
            const float crest = 0.5f + h * 1.1f;
            unsigned char* p = &pixels[(static_cast<size_t>(y) * size + x) * 4u];
            p[0] = static_cast<unsigned char>((nx * 0.5f + 0.5f) * 255.0f + 0.5f);
            p[1] = static_cast<unsigned char>((ny * 0.5f + 0.5f) * 255.0f + 0.5f);
            p[2] = static_cast<unsigned char>(specClamped * 255.0f + 0.5f);
            p[3] = static_cast<unsigned char>((crest < 0.0f ? 0.0f : (crest > 1.0f ? 1.0f : crest)) * 255.0f + 0.5f);
        }
    }
    if (pSize)
    {
        *pSize = size;
    }
    if (pPixels)
    {
        *pPixels = pixels;
    }
}

namespace
{
GLuint sWaterSpecular;
GLuint sEnvCube;
} // namespace

void ContextLost()
{
    sWaterSpecular = 0;
    sEnvCube = 0;
}

GLuint WaterSpecularMap(const GLFuncs& gl)
{
    GLuint& sTexture = sWaterSpecular;
    if (sTexture)
    {
        return sTexture;
    }
    int size = 0;
    std::vector<unsigned char> pixels;
    WaterSpecularPixels(&size, &pixels);
    gl.glGenTextures(1, &sTexture);
    gl.glBindTexture(GL_TEXTURE_2D, sTexture);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, &pixels[0]);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glGenerateMipmap(GL_TEXTURE_2D);
    return sTexture;
}

namespace
{
float EnvClamp(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}
float EnvSmooth(float a, float b, float x)
{
    const float t = EnvClamp((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
} // namespace

void EnvCubePixels(const EnvCubeParams& params, int size, std::vector<unsigned char>* pPixels)
{
    if (size < 4)
    {
        size = 4;
    }
    pPixels->resize(static_cast<size_t>(size) * static_cast<size_t>(size) * 6u * 4u);
    const float cloudDim = 1.0f - 0.22f * EnvClamp(params.mCloudCover);
    for (int face = 0; face < 6; face++)
    {
        for (int y = 0; y < size; y++)
        {
            for (int x = 0; x < size; x++)
            {
                // GL cube map conventions: +X (1,-t,-s), -X (-1,-t,s), +Y (s,1,t), -Y (s,-1,-t), +Z (s,-t,1),
                // -Z (-s,-t,-1), s/t the face texel in [-1,1] (row 0 is v = 0, the bottom of the face).
                const float s = 2.0f * (x + 0.5f) / static_cast<float>(size) - 1.0f;
                const float t = 2.0f * (y + 0.5f) / static_cast<float>(size) - 1.0f;
                float dx = 0.0f, dy = 0.0f, dz = 0.0f;
                switch (face)
                {
                case 0: dx = 1.0f, dy = -t, dz = -s; break;
                case 1: dx = -1.0f, dy = -t, dz = s; break;
                case 2: dx = s, dy = 1.0f, dz = t; break;
                case 3: dx = s, dy = -1.0f, dz = -t; break;
                case 4: dx = s, dy = -t, dz = 1.0f; break;
                default: dx = -s, dy = -t, dz = -1.0f; break;
                }
                const float len = sqrtf(dx * dx + dy * dy + dz * dz);
                dx /= len;
                dy /= len;
                dz /= len;
                // The sky dome's gradient: horizon at the horizon, zenith at the top, on the sky view's own curve.
                const float up = dz > 0.0f ? dz : 0.0f;
                const float k = powf(up, 0.60f);
                float r = params.mHorizon[0] + (params.mTop[0] - params.mHorizon[0]) * k;
                float g = params.mHorizon[1] + (params.mTop[1] - params.mHorizon[1]) * k;
                float b = params.mHorizon[2] + (params.mTop[2] - params.mHorizon[2]) * k;
                // The sun or moon: a tight disc, its halo and the broad forward glow around it (the sky program's
                // own lobes), so the reflection carries a bright patch towards the light and a soft sheen elsewhere.
                const float sd = dx * params.mSunDir[0] + dy * params.mSunDir[1] + dz * params.mSunDir[2];
                if (sd > 0.0f)
                {
                    const float disc = powf(sd, 220.0f) * 0.85f + powf(sd, 18.0f) * 0.14f + powf(sd, 4.0f) * 0.030f;
                    r += params.mSunColour[0] * disc;
                    g += params.mSunColour[1] * disc;
                    b += params.mSunColour[2] * disc;
                }
                r *= cloudDim;
                g *= cloudDim;
                b *= cloudDim;
                // Below the horizon the street's own bounce stands in for the city: a darkening toward the ground
                // colour just under the horizon, so a grazing reflection at the water's edge reads as the quay.
                if (dz < 0.0f)
                {
                    const float w = EnvSmooth(0.0f, -0.22f, dz);
                    r += (params.mGround[0] - r) * w;
                    g += (params.mGround[1] - g) * w;
                    b += (params.mGround[2] - b) * w;
                }
                unsigned char* p = &(*pPixels)[((static_cast<size_t>(face) * size + y) * size + x) * 4u];
                p[0] = static_cast<unsigned char>(EnvClamp(r) * 255.0f + 0.5f);
                p[1] = static_cast<unsigned char>(EnvClamp(g) * 255.0f + 0.5f);
                p[2] = static_cast<unsigned char>(EnvClamp(b) * 255.0f + 0.5f);
                p[3] = 255;
            }
        }
    }
}

GLuint EnvCubeMap(const GLFuncs& gl, const EnvCubeParams& params, bool* pChanged)
{
    GLuint& sTexture = sEnvCube;
    // Regenerated only when the frame's light values moved by a visible amount: the sun and the clock are eased
    // every frame, so an exact compare would rebuild the cube every frame. Quantised to 1/64 the sky changes a
    // handful of times through a whole day.
    static int sQuantised[16];
    static bool sHasLast;
    const int size = 64;
    if (pChanged)
    {
        *pChanged = false;
    }
    const float values[16] = {params.mHorizon[0], params.mHorizon[1], params.mHorizon[2],
                              params.mTop[0],     params.mTop[1],     params.mTop[2],
                              params.mGround[0],  params.mGround[1],  params.mGround[2],
                              params.mSunDir[0],  params.mSunDir[1],  params.mSunDir[2],
                              params.mSunColour[0], params.mSunColour[1], params.mSunColour[2], params.mCloudCover};
    int quantised[16];
    for (int i = 0; i < 16; i++)
    {
        quantised[i] = static_cast<int>(floorf(values[i] * 64.0f + 0.5f));
    }
    if (sTexture && sHasLast && memcmp(sQuantised, quantised, sizeof(quantised)) == 0)
    {
        return sTexture;
    }
    std::vector<unsigned char> pixels;
    EnvCubePixels(params, size, &pixels);
    if (!sTexture)
    {
        gl.glGenTextures(1, &sTexture);
    }
    gl.glBindTexture(GL_TEXTURE_CUBE_MAP, sTexture);
    const size_t faceBytes = static_cast<size_t>(size) * static_cast<size_t>(size) * 4u;
    for (int face = 0; face < 6; face++)
    {
        gl.glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                        &pixels[faceBytes * static_cast<size_t>(face)]);
    }
    gl.glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    memcpy(sQuantised, quantised, sizeof(quantised));
    sHasLast = true;
    if (pChanged)
    {
        *pChanged = true;
    }
    return sTexture;
}

namespace
{
// The shadow kernel's radius (2 -> 5x5 taps, 1 -> 3x3) and whether the clouds throw their shadow on the ground: the
// device's defaults live here so both views compile the same core (the same shadow must have the same edge in the
// top-down view and the 3D view). Phones take the 3x3 kernel and no cloud shadow (turn 277); REG2_3D_PCF and
// REG2_3D_CLOUDSHADOW override either.
int PcfRadius()
{
    static const int sRadius = [] {
        // Turn 359: the default is the constant the Vulkan SPIR-V is compiled with (REG2_SHADER_PCF_RADIUS), so the
        // same shadow has the same kernel in both backends; a phone keeps its 3x3 kernel.
        int radius = REG2_SHADER_PCF_RADIUS;
#if defined(__ANDROID__)
        radius = 1;
#endif
        const char* pSwitch = getenv("REG2_3D_PCF");
        if (pSwitch && *pSwitch)
        {
            radius = atoi(pSwitch);
        }
        return radius < 1 ? 1 : (radius > 3 ? 3 : radius);
    }();
    return sRadius;
}

// Turn 896: how many layers SceneFog walks the ray in (REG2_FOG_STEPS in core.glsl): 4 on a desktop, 1 on the low
// profile, REG2_3D_FOGSTEPS overrides it for an A/B of the fog's bank detail against the frame time.
int FogSteps()
{
    static const int sSteps = [] {
        int steps = 4;
#if defined(__ANDROID__)
        steps = 1;
#endif
        const char* pSwitch = getenv("REG2_3D_FOGSTEPS");
        if (pSwitch && *pSwitch)
        {
            steps = atoi(pSwitch);
        }
        return steps < 1 ? 1 : (steps > 8 ? 8 : steps);
    }();
    return sSteps;
}

int CloudShadowOn()
{
    static const int sOn = [] {
        // Turn 359: the same constant the Vulkan SPIR-V is compiled with (REG2_SHADER_CLOUD_SHADOW).
        int on = REG2_SHADER_CLOUD_SHADOW;
#if defined(__ANDROID__)
        on = 0;
#endif
        const char* pSwitch = getenv("REG2_3D_CLOUDSHADOW");
        if (pSwitch && *pSwitch)
        {
            on = atoi(pSwitch) ? 1 : 0;
        }
        return on;
    }();
    return sOn;
}

void ReplaceAll(std::string& text, const char* pMarker, const std::string& value)
{
    const std::string marker(pMarker);
    for (size_t at = text.find(marker); at != std::string::npos; at = text.find(marker, at + value.size()))
    {
        text.replace(at, marker.size(), value);
    }
}
} // namespace

std::string WithCore(const std::string& body)
{
    const size_t at = body.find("SCENE_CORE");
    if (at == std::string::npos)
    {
        return body;
    }
    // The core with this device's kernel radius and cloud switch: built once, the values are fixed for the run.
    static const std::string sCore = [] {
        std::string core(kCoreGlsl);
        ReplaceAll(core, "REG2_PCF_RADIUS", std::to_string(PcfRadius()));
        ReplaceAll(core, "REG2_CLOUD_SHADOW", std::to_string(CloudShadowOn()));
        // The fog's layer count is a #define the core already carries a fallback for (4, the Vulkan value), so the
        // device's own count is put in front of it instead of being replaced into the #ifndef.
        return "#define REG2_FOG_STEPS " + std::to_string(FogSteps()) + "\n" + core;
    }();
    std::string out(body);
    out.replace(at, strlen("SCENE_CORE"), sCore);
    return out;
}
} // namespace PortScene
