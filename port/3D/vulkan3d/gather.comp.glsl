#version 450
#extension GL_GOOGLE_include_directive : require
// Turn 1004: the light gather in Vulkan. The body is shader/gather.glsl, the one the OpenGL pass compiles; here it is a
// compute shader (no render pass, no triangle, both pictures written by one dispatch) and, because that is cheaper,
// it takes more samples.
#include "vulkan3d/gather_main.glsl"
