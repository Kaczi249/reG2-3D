#version 450
#extension GL_GOOGLE_include_directive : require
// The world pass's vertex stage in Vulkan (V1 of docs-3d/VULKAN-3D.md). The body is the GL program's own main
// (port/3D/shader/world_vert_main.glsl) with the camera and light projections from port/3D/shader; only the
// declarations differ: the frame values come from the WorldFrame block, the per-batch flags from push constants, and
// the clip position is converted from GL's conventions at the end of the shared body (REG2_CLIP_FIX: the depth range
// [-w, w] to Vulkan's [0, w] and the clip Y negated, so the picture is the GL picture row for row).
#define REG2_VK_UNIFORMS 1
// The view pass flips Y like every Vulkan colour pass (the picture is the GL picture row for row). The depth passes
// keep GL's Y: the shadow maps are sampled with the projection's own uv (ShadowCoordAt, ProjectLamp), which in GL
// addresses the row ndc.y + 1 maps to, so the map has to be stored in GL's orientation.
#define REG2_CLIP_FIX \
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5; \
    if (uShadowPass < 0.5) { gl_Position.y = -gl_Position.y; }
#include "vulkan3d/world_frame.glsl"

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec2 aUv;
layout(location = 3) in float aShade;
layout(location = 0) out vec3 vNrm;
layout(location = 1) out vec3 vWorld;
layout(location = 2) out vec2 vUv;
layout(location = 3) out float vShade;

layout(push_constant) uniform WorldBatch
{
    float alphaTest;
    float water;
    float flatShade;
    float shadowPass;
    float bumpStrength;
    float bumpView;
    float parallax;
    float grass;
} pc;
#define uGrass (pc.grass)
#define REG2_GRASS 1
#define uShadowPass (pc.shadowPass)

#include "shader/camera.glsl"
#include "shader/light.glsl"
#include "shader/world_vert_main.glsl"
