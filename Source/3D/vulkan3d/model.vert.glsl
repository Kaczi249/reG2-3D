#version 450
#extension GL_GOOGLE_include_directive : require
// The model pass's vertex stage in Vulkan (V2 of docs-3d/VULKAN-3D.md). The body is the GL program's own
// (Source/3D/shader/models.vert.glsl) with the camera and light projections from Source/3D/shader; only the
// declarations differ: the frame values come from the WorldFrame block, the per-draw values from the ModelFrame
// block (model_frame.glsl), and the clip position is converted from GL's conventions after the shared body.
#define REG2_VK_UNIFORMS 1
#include "vulkan3d/world_frame.glsl"
#include "vulkan3d/model_frame.glsl"
#include "shader/models.vert.glsl"
