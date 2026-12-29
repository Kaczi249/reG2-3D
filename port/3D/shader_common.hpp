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

// A machine whose driver refused a program of the full profile gets the low one (the phones' shaders, far simpler):
// true when the profile changed, so the caller builds the 3D layer again; false when it was the low one already.
bool ForceLowProfile();

// What of the 3D view failed last on this machine ("render3d/world", "the 3D frame's target"), for the notice the
// player sees instead of a V key that does nothing. "" while nothing failed.
void NoteFailure(const char* what);
const char* LastFailure();

// The program cache's crash guard: a frame drawn with the programs, and the app closing or going to the background in
// good order. Either way the cached binaries are known not to crash the driver.
void CountCacheFrame();
void CacheProven();

// Turns 1030 and 1032: the 3D layer's start (its programs, its Vulkan device: the first frame of the menu; the first frames
// of a level). A driver that crashes or hangs there never let the player past it. Each step is noted in a file before it runs.
// A start that finds a step noted leaves Vulkan out, or asks whether to play without the 3D, until the next version.
void StartCheck(); // once, before the game's window
void StartStep(const char* what);
void StartDone(); // the step is behind: frames were shown after it
void StartClose(); // the app closes, or goes to the background, in good order
void StartRetry(); // the player asked for the 3D view: the next start tries it again
bool StartSkips3D();
bool StartSkipsVulkan();

// Turn 1055: the tally of what the renderers built, so a start can say that every shader and effect is there instead
// of leaving it to the look of the picture. `backend` is "opengl" (a linked program, by its tag) or "vulkan" (a shader
// module or a pipeline). TallyLine writes "opengl 23 built 0 failed; vulkan 14 built 0 failed" and the failed names;
// TallyLog prints it under [shaders] when it changed since the last call (frame3d.cpp, once the level draws).
// REG2_3D_SHADERDUMP=<folder> writes every OpenGL program's sources there as they are compiled, with the desktop
// header and with the phones' (GLSL ES), for tools/audit/check_shaders.py and the reference compiler.
void TallyNote(const char* backend, const char* name, bool ok);
void TallyLine(char* pOut, int size);
void TallyLog();
int TallyFailed();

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
