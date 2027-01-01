#version 450
#extension GL_GOOGLE_include_directive : require
// The world pass's fragment stage in Vulkan (V1 of docs-3d/VULKAN-3D.md). The lighting core, the lamp slots and the
// world program's own main are the same files the GL path compiles (port/3D/shader/core.glsl, lighting.glsl,
// world_frag_main.glsl). The GL declarations become descriptor bindings here: the frame block, the eight samplers
// (the tile at 1, the shadow maps at 2..4, the water specular map at 5, the reflection at 6) and the two std140
// light tables (DynLights at 7, LampSlots at 8). The per-batch flags are push constants, shared with the vertex stage.
#define REG2_VK_UNIFORMS 1
// Turn 359: the shared constants (PCF radius, cloud shadow, dynamic light count) are passed to glslc as -D from
// port/cmake3d.cmake — the same variables the GL path's reg2_shader_defaults.hpp is written from, so the two
// backends compile the same numbers. The #ifndef fallbacks keep a hand compile working.
#ifndef REG2_DYN_LIGHT_COUNT
#define REG2_DYN_LIGHT_COUNT 256
#endif
#ifndef REG2_PCF_RADIUS
#define REG2_PCF_RADIUS 2
#endif
#ifndef REG2_CLOUD_SHADOW
#define REG2_CLOUD_SHADOW 1
#endif
#define REG2_LAMP_BLOCK_LAYOUT layout(set = 0, binding = 8, std140)
#define REG2_DYN_BLOCK_LAYOUT layout(set = 0, binding = 7, std140)
#include "vulkan3d/world_frame.glsl"
#define REG2_CLOUD_MAP 1
layout(set = 1, binding = 3) uniform sampler2D uCloudMap; // vk3d_clouds.inl

layout(location = 0) in vec3 vNrm;
layout(location = 1) in vec3 vWorld;
layout(location = 2) in vec2 vUv;
layout(location = 3) in float vShade;
layout(location = 0) out vec4 oColour;
// Turn 339: the post pass reads the scene depth as a colour sample (R32_SFLOAT attachment 1, gl_FragCoord.z is
// the depth-buffer value the GL depth texture holds), written by every colour path of the shared main.
layout(location = 1) out vec4 oSceneDepth;
#define REG2_OUT_COLOUR(v) do { oColour = (v); oSceneDepth = vec4(gl_FragCoord.z, 0.0, 0.0, 0.0); } while (false)
#ifdef REG2_PATH
// Turn 1011: the colour and the normal the traced light needs (attachments 2 and 3, PATH TRACING only).
layout(location = 2) out vec4 oPathArt;
layout(location = 3) out vec4 oPathN;
#undef REG2_OUT_COLOUR
#define REG2_PATH_LIT 1
#define REG2_OUT_COLOUR(v) do { oColour = (v); oSceneDepth = vec4(gl_FragCoord.z, 0.0, 0.0, 0.0); oPathArt = vec4(gPathArt * (gPathKeep * gFogKeep), oColour.a); oPathN = vec4(gPathN, gPathMirror * gFogKeep); } while (false)
#endif

layout(set = 0, binding = 1) uniform sampler2D uTile;
layout(set = 0, binding = 2) uniform sampler2D uShadowMap;
layout(set = 0, binding = 3) uniform sampler2D uShadowNearMap;
layout(set = 0, binding = 4) uniform sampler2D uLampShadowMap;
layout(set = 0, binding = 5) uniform sampler2D uWaterSpecMap;
layout(set = 0, binding = 6) uniform sampler2D uReflectionTex;
// Turn 292: the top-down view's baked ambient occlusion volumes (the four wall facings and up), the same 3D
// textures the GL 3D world samples on units 10/11.
layout(set = 0, binding = 9) uniform sampler3D uAoSides;
layout(set = 0, binding = 10) uniform sampler3D uAoUp;
// Turn 543: the tile's relief map (RGB = tangent normal * 0.5 + 0.5, A = height).
layout(set = 0, binding = 11) uniform sampler2D uTileNrm;
layout(set = 0, binding = 12) uniform sampler2D uTileSpec;
#define REG2_VK_AO 1
// Turn 831: the tile specular map (port/3D/world3d.cpp, PortTileRelief's mSpec) at binding 12.
// Turn 1004: the environment reflection is the cube's formula evaluated per pixel (SceneEnv in core.glsl).
#define REG2_VK_ENV 1
#define REG2_VK_TILE_SPEC 1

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
#define uAlphaTest (pc.alphaTest)
#define uWater (pc.water)
#define uFlat (pc.flatShade)
#define uBumpStrength (pc.bumpStrength)
#define uBumpView (pc.bumpView)
#define uParallax (pc.parallax)

#include "shader/core.glsl"
#include "shader/lighting.glsl"
#include "shader/world_frag_main.glsl"
