#version 450
#extension GL_GOOGLE_include_directive : require
// The sprite program's vertex stage in Vulkan (V2 part 2 of docs-3d/VULKAN-3D.md). The body is the GL program's
// own (Source/3D/shader/models_sprite.vert.glsl) with the camera and light projections from Source/3D/shader.
#define REG2_VK_UNIFORMS 1
#include "vulkan3d/world_frame.glsl"
#include "vulkan3d/sprite_frame.glsl"
#include "shader/models_sprite.vert.glsl"
