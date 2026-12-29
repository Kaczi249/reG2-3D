#version 450
#extension GL_GOOGLE_include_directive : require
// The post pass's fragment stage in Vulkan (V4 of docs-3d/VULKAN-3D.md): shader/post.frag.glsl is the GL body; the
// frame values come from the PostFrame block (binding 2), the colour image and the depth image are bindings 0 and 1.
#define REG2_VK_UNIFORMS 1
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 oColour;
layout(set = 0, binding = 0) uniform sampler2D uImage;
layout(set = 0, binding = 1) uniform sampler2D uDepth;
// Turn 1004: the light gather's two half-size pictures (vulkan3d/gather.comp.glsl, blur.comp.glsl).
layout(set = 0, binding = 3) uniform sampler2D uGatherSurface;
layout(set = 0, binding = 4) uniform sampler2D uGatherAirTex;
#define REG2_HALF_INPUT 1
layout(set = 0, binding = 5) uniform sampler2D uHalfDepth; // reduce.comp.glsl
#include "vulkan3d/post_frame.glsl"
#include "shader/post.frag.glsl"
