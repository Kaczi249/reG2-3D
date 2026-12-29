#version 450
#extension GL_GOOGLE_include_directive : require
// The sprite program's fragment stage in Vulkan (V2 part 2 of docs-3d/VULKAN-3D.md). The lighting core and the
// sprite fragment body are the files the GL path compiles (port/3D/shader/core.glsl, lighting.glsl,
// models_sprite.frag.glsl); the quad's own texture is binding 1, the shadow maps sit at 2/3 like the world pass.
#define REG2_VK_UNIFORMS 1
// Turn 359: passed by port/cmake3d.cmake (-D), the same values the GL path's reg2_shader_defaults.hpp holds.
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
#include "vulkan3d/sprite_frame.glsl"

layout(set = 0, binding = 1) uniform sampler2D uSheet;
layout(set = 0, binding = 2) uniform sampler2D uShadowMap;
layout(set = 0, binding = 3) uniform sampler2D uShadowNearMap;
// The shared core declares its lamp, water and reflection samplers in every program; the sprite fragment uses only
// the sun maps, so these bind the dummy.
layout(set = 0, binding = 4) uniform sampler2D uLampShadowMap;
layout(set = 0, binding = 5) uniform sampler2D uWaterSpecMap;
layout(set = 0, binding = 6) uniform sampler2D uReflectionTex;
// Turn 593: soft particles — the previous shot's scene depth (vk3d.cpp copies the depth attachment after each
// colour pass), sampled by the effect quads only.
layout(set = 0, binding = 14) uniform sampler2D uSceneDepth;

#include "shader/models_sprite.frag.glsl"
