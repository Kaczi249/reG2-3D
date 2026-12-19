#version 450
#extension GL_GOOGLE_include_directive : require
// The Vulkan sky vertex stage (turn 278, shared body since turn 281): the GL sky's full screen triangle
// (Source/3D/shader/sky.vert.glsl) with Vulkan's vertex index and the clip-Y flip (VULKAN-3D.md, Design).
#define REG2_VERTEX_INDEX gl_VertexIndex
#define REG2_CLIP_Y_FLIP gl_Position.y = -gl_Position.y;
#define REG2_VK_UNIFORMS 1
layout(location = 0) out vec2 vUv;
#include "shader/sky.vert.glsl"
