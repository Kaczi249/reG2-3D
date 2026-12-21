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
    const int size = 128;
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
    const double freqs[4] = {5.0, 11.0, 23.0, 41.0};
    const double amps[4] = {1.00, 0.55, 0.30, 0.16};
    const double ampSum = 2.01;
    std::vector<float> height(static_cast<size_t>(size) * size);
    for (int y = 0; y < size; y++)
    {
        for (int x = 0; x < size; x++)
        {
            const double u = (x + 0.5) / size;
            const double v = (y + 0.5) / size;
            double h = 0.0;
            for (int o = 0; o < 4; o++)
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

GLuint WaterSpecularMap(const GLFuncs& gl)
{
    static GLuint sTexture;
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
        return core;
    }();
    std::string out(body);
    out.replace(at, strlen("SCENE_CORE"), sCore);
    return out;
}
} // namespace PortScene
