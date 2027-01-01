#version 450
#extension GL_GOOGLE_include_directive : require
// The particle effects' vert stage in Vulkan (port/3D/shader/particles.vert.glsl), in the sprite program's descriptor sets.
#define REG2_VK_UNIFORMS 1
#include "vulkan3d/world_frame.glsl"
#include "vulkan3d/sprite_frame.glsl"
#include "shader/particles.vert.glsl"
