#version 450
#extension GL_GOOGLE_include_directive : require
// The model pass's fragment stage in Vulkan (V2 of docs-3d/VULKAN-3D.md). The lighting core, the lamp slots and
// the model fragment body are the files the GL path compiles (port/3D/shader/core.glsl, lighting.glsl,
// models.frag.glsl). Binding 1 is the model's sheet or plan sprite, bindings 2..4 the shadow maps like the world
// pass, 9..12 the sprite rim/end/class strips and the detail texture, 13 the ModelFrame block.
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
#include "vulkan3d/model_frame.glsl"

layout(set = 0, binding = 1) uniform sampler2D uSheet;
layout(set = 0, binding = 2) uniform sampler2D uShadowMap;
layout(set = 0, binding = 3) uniform sampler2D uShadowNearMap;
layout(set = 0, binding = 4) uniform sampler2D uLampShadowMap;
layout(set = 0, binding = 5) uniform sampler2D uWaterSpecMap;
layout(set = 0, binding = 6) uniform sampler2D uReflectionTex;
layout(set = 0, binding = 9) uniform sampler2D uRimTex;
layout(set = 0, binding = 10) uniform sampler2D uEndTex;
layout(set = 0, binding = 11) uniform sampler2D uClassTex;
layout(set = 0, binding = 12) uniform sampler2D uDetail;

#include "shader/models.frag.glsl"
