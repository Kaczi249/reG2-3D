// The device's own speed, measured once at the first start (turn 1047): what PortDeviceTier (device_tier.hpp) picks
// a phone's quality from. Part of the GL library; the game's side hangs its start on gStartHook.
#pragma once

#include "gl_funcs.hpp"

namespace PortDeviceBench
{
struct Result
{
    bool mOk;        // false: the driver refused the test's program or target
    float mFill;     // megapixels a second of the reference lighting shader (16 lights, 3 texture reads a pixel)
    float mDraws;    // thousands of draw calls a second, each with a uniform of its own
    float mFillMs;   // how long each test ran
    float mDrawsMs;
    char mGpu[96];   // GL_RENDERER
};

// Draws into a target of its own (1024x1024) for about a third of a second and leaves the context's state as a new
// context has it (no program, no target, no blending; the viewport as it was).
Result Run(const GLFuncs& gl);

// Called by the renderer once its context's functions are loaded and before anything of the 3D layer is read
// (GLRenderer::Init). The game's side sets it (device_tier.cpp); null in a program without one.
extern void (*gStartHook)(const GLFuncs& gl);
} // namespace PortDeviceBench
