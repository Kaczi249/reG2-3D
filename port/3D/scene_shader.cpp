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

// The wave map's pixels, one tileable page: R/G the slope, B the lace of foam, A the height. Turn 1010: a wind sea, the
// sum of waves running within a fan round +X (single sine trains lay stripes across the water; ninety with their own
// directions do not), drawn together towards the crests, which makes those sharp and the troughs long. Nothing here
// comes from the game's art.
void WaterSpecularPixels(int* pSize, std::vector<unsigned char>* pPixels)
{
    const int size = 256, mask = size - 1, texels = size * size;
    unsigned int seed = 20101u;
    const auto random = [&seed]() -> float
    {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 8) / 16777216.0f;
    };
    float wave[size];
    for (int i = 0; i < size; i++)
    {
        wave[i] = sinf(6.2831853f * i / size);
    }
    std::vector<float> height(texels), pullX(texels), pullY(texels);
    const int kOctaves = 5, kWaves = 18;
    for (int w = 0; w < kOctaves * kWaves; w++)
    {
        const int octave = w / kWaves;
        const float number = 2.5f * powf(2.0f, octave + (w % kWaves + random()) / kWaves);
        const float angle = (random() + random() + random() - 1.5f) * (0.95f + 0.22f * octave);
        const int kx = static_cast<int>(lroundf(number * cosf(angle))), ky = static_cast<int>(lroundf(number * sinf(angle)));
        const float k = sqrtf(static_cast<float>(kx * kx + ky * ky));
        const int phase = static_cast<int>(random() * size);
        if (k < 1.0f)
        {
            continue;
        }
        const float slope = powf(0.88f, static_cast<float>(octave));
        const float amp = slope / k;
        for (int y = 0; y < size; y++)
        {
            for (int x = 0; x < size; x++)
            {
                const int at = kx * x + ky * y + phase;
                const float s = wave[at & mask] * amp, c = wave[(at + size / 4) & mask] * amp;
                height[y * size + x] += c;
                pullX[y * size + x] -= s * kx / k;
                pullY[y * size + x] -= s * ky / k;
            }
        }
    }
    const auto read = [](const std::vector<float>& field, float x, float y) -> float
    {
        const float fx = floorf(x), fy = floorf(y);
        const int x0 = static_cast<int>(fx) & (size - 1), y0 = static_cast<int>(fy) & (size - 1);
        const int x1 = (x0 + 1) & (size - 1), y1 = (y0 + 1) & (size - 1);
        const float tx = x - fx, ty = y - fy;
        return (field[y0 * size + x0] * (1 - tx) + field[y0 * size + x1] * tx) * (1 - ty) +
               (field[y1 * size + x0] * (1 - tx) + field[y1 * size + x1] * tx) * ty;
    };
    // Every point of the water swings towards the crest: the point seen at (x, y) came from a little way off.
    std::vector<float> sea(texels);
    const float kPull = 0.085f * size / 6.2831853f;
    for (int y = 0; y < size; y++)
    {
        for (int x = 0; x < size; x++)
        {
            float fromX = static_cast<float>(x), fromY = static_cast<float>(y);
            for (int i = 0; i < 4; i++)
            {
                const float dx = read(pullX, fromX, fromY), dy = read(pullY, fromX, fromY);
                fromX = 0.4f * fromX + 0.6f * (x - kPull * dx);
                fromY = 0.4f * fromY + 0.6f * (y - kPull * dy);
            }
            sea[y * size + x] = read(height, fromX, fromY);
        }
    }
    std::vector<float> slopeX(texels), slopeY(texels);
    double sumHeight = 0.0, sumHeight2 = 0.0, sumSlope2 = 0.0;
    for (int y = 0; y < size; y++)
    {
        for (int x = 0; x < size; x++)
        {
            const int at = y * size + x;
            slopeX[at] = (sea[y * size + ((x + 1) & mask)] - sea[y * size + ((x - 1) & mask)]) * 0.5f;
            slopeY[at] = (sea[((y + 1) & mask) * size + x] - sea[((y - 1) & mask) * size + x]) * 0.5f;
            sumHeight += sea[at];
            sumHeight2 += sea[at] * sea[at];
            sumSlope2 += slopeX[at] * slopeX[at] + slopeY[at] * slopeY[at];
        }
    }
    // SceneWaterSurface counts on these: an RMS slope of 0.30 (both axes) and an RMS height of 0.36, of 1.
    const float mean = static_cast<float>(sumHeight / texels);
    const float heightScale = 0.36f / sqrtf(static_cast<float>(sumHeight2 / texels) - mean * mean);
    const float slopeScale = 0.30f / sqrtf(static_cast<float>(sumSlope2 / texels));
    const int kCells = 17;
    float pointX[kCells * kCells], pointY[kCells * kCells];
    for (int i = 0; i < kCells * kCells; i++)
    {
        pointX[i] = random();
        pointY[i] = random();
    }
    const auto byte = [](float v) -> unsigned char
    {
        v = v * 0.5f + 0.5f;
        return static_cast<unsigned char>((v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v)) * 255.0f + 0.5f);
    };
    std::vector<unsigned char> pixels(static_cast<size_t>(texels) * 4u);
    for (int y = 0; y < size; y++)
    {
        for (int x = 0; x < size; x++)
        {
            // Foam is a net round bubbles of clear water: bright where the two nearest points are equally far.
            const int at = y * size + x;
            const float u = static_cast<float>(x) * kCells / size + slopeX[at] * slopeScale * 0.5f;
            const float v = static_cast<float>(y) * kCells / size + slopeY[at] * slopeScale * 0.5f;
            const int cu = static_cast<int>(floorf(u)), cv = static_cast<int>(floorf(v));
            float near1 = 9.0f, near2 = 9.0f;
            for (int j = -1; j <= 1; j++)
            {
                for (int i = -1; i <= 1; i++)
                {
                    const int cell = (cv + j + kCells) % kCells * kCells + (cu + i + kCells) % kCells;
                    const float dx = cu + i + pointX[cell] - u, dy = cv + j + pointY[cell] - v;
                    const float away = sqrtf(dx * dx + dy * dy);
                    if (away < near1)
                    {
                        near2 = near1;
                        near1 = away;
                    }
                    else if (away < near2)
                    {
                        near2 = away;
                    }
                }
            }
            const float net = 1.0f - (near2 - near1) * 1.9f;
            unsigned char* p = &pixels[static_cast<size_t>(at) * 4u];
            p[0] = byte(slopeX[at] * slopeScale);
            p[1] = byte(slopeY[at] * slopeScale);
            p[2] = byte((net < 0.0f ? 0.0f : net) * 2.0f - 1.0f);
            p[3] = byte((sea[at] - mean) * heightScale);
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

// The shadow kernel's radius (2 -> 5x5 taps, 1 -> 3x3) and whether the clouds throw their shadow on the ground: the
// device's defaults live here so both views compile the same core (the same shadow must have the same edge in the
// top-down view and the 3D view). A phone's tier sets its own through REG2_3D_PCF and REG2_3D_CLOUDSHADOW.
int PcfRadius()
{
    static const int sRadius = [] {
        // Turn 359: the default is the constant the Vulkan SPIR-V is compiled with (REG2_SHADER_PCF_RADIUS), so the
        // same shadow has the same kernel in both backends; a tier may set a smaller one.
        int radius = REG2_SHADER_PCF_RADIUS;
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
        const char* pSwitch = getenv("REG2_3D_FOGSTEPS");
        if (pSwitch && *pSwitch)
        {
            steps = atoi(pSwitch);
        }
        return steps < 1 ? 1 : (steps > 8 ? 8 : steps);
    }();
    return sSteps;
}

namespace
{
void ReplaceAll(std::string& text, const char* pMarker, const std::string& value)
{
    const std::string marker(pMarker);
    for (size_t at = text.find(marker); at != std::string::npos; at = text.find(marker, at + value.size()))
    {
        text.replace(at, marker.size(), value);
    }
}
} // namespace

int CloudShadowOn()
{
    static const int sOn = [] {
        // Turn 359: the same constant the Vulkan SPIR-V is compiled with (REG2_SHADER_CLOUD_SHADOW).
        int on = REG2_SHADER_CLOUD_SHADOW;
        const char* pSwitch = getenv("REG2_3D_CLOUDSHADOW");
        if (pSwitch && *pSwitch)
        {
            on = atoi(pSwitch) ? 1 : 0;
        }
        return on;
    }();
    return sOn;
}

bool CloudMapOn()
{
    static const bool sOn = [] {
        const char* pSwitch = getenv("REG2_3D_CLOUDMAP");
        return CloudShadowOn() && !(pSwitch && *pSwitch == '0');
    }();
    return sOn;
}

std::string WithCore(const std::string& body, bool cloudMap)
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
    out.replace(at, strlen("SCENE_CORE"), cloudMap && CloudMapOn() ? "#define REG2_CLOUD_MAP 1\n" + sCore : sCore);
    return out;
}
} // namespace PortScene
