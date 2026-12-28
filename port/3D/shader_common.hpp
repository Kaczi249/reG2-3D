// Compiling, linking and uniform location lookups for the port's own shaders, plus the lighting GLSL the model and
// water passes share, so the two cannot drift into different tone mapping or different shadow filtering.
#pragma once

#include "gl_funcs.hpp"

#include <cstdio>

namespace PortShader
{
// One linked program, with its uniform locations resolved by name on demand.
struct Program
{
    GLuint mId;
    bool mOk;
};

// Builds a program from full shader bodies. `es` picks the GLSL ES 3.0 header over 3.3 core, matching the context
// the port created; a compile or link failure logs under `tag` and returns a program with mOk false.
Program Build(const GLFuncs& gl, bool es, const char* vs, const char* fs, const char* tag);

// Turn 884: whether the low-profile shaders are being compiled (REG2_LOW: Android, or REG2_3D_LOW=1 on a desktop) —
// the world builder skips the tile relief and specular maps the low-profile shaders never sample.
bool LowProfile();

// The program cache's crash guard: a frame drawn with the programs, and the app closing or going to the background in
// good order. Either way the cached binaries are known not to crash the driver.
void CountCacheFrame();
void CacheProven();

// Turn 1030: the 3D layer's start (its programs, its Vulkan device), which the first frame of the menu runs: a driver
// that crashes or hangs there never lets the player past the intro. Each step is noted in a file before it runs. After
// two starts in a row that ended in it, the step is left out until the next version: Vulkan alone, or all of the 3D.
void StartBegin(const GLFuncs& gl);
void StartStep(const char* what);
void StartDone(); // it is behind: a few frames were shown, or the app closes in good order
bool StartSkips3D();
bool StartSkipsVulkan();

// Attribute locations are bound before linking so the VAO layout never changes.
Program BuildWithAttributes(const GLFuncs& gl, bool es, const char* vs, const char* fs, const char* tag,
                            const char* const* pNames, int attributeCount);

GLint Uniform(const GLFuncs& gl, const Program& program, const char* name);

// The fragment-side lighting: hemispheric ambient, a sun with shadow-map PCF, a rough specular lobe, filmic tone
// mapping and a fade to the sky colour with distance. Shared by the model pass and the water pass.
extern const char* kLightingGlsl;

// The vertex-side camera projection, shared by the same two passes: world position in, clip position out.
extern const char* kCameraGlsl;

// The vertex-side projection into the sun's shadow map: the same basis and extent the depth pass rendered with, so a
// sample taken in the fragment stage lands on the surface that wrote the texel.
extern const char* kLightGlsl;
} // namespace PortShader
