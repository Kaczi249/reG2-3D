#version 450
#extension GL_GOOGLE_include_directive : require
// The particle effects' frag stage in Vulkan (port/3D/shader/particles.frag.glsl), in the sprite program's descriptor sets.
#define REG2_VK_UNIFORMS 1
#include "vulkan3d/world_frame.glsl"
#include "vulkan3d/sprite_frame.glsl"
layout(set = 0, binding = 1) uniform sampler2D uSheet;
layout(set = 0, binding = 14) uniform sampler2D uSceneDepth;
#include "shader/particles.frag.glsl"
