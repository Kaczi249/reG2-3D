#version 450
#extension GL_GOOGLE_include_directive : require
// Turn 1004: the gather's blur in Vulkan (shader/blur.glsl is the body, shared with OpenGL). It uses the gather's own
// set layout: the two pictures of the gather stand where its shadow maps stood, the outputs are the blurred ones.
#define REG2_VK_UNIFORMS 1
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 2) uniform sampler2D uGatherSurface;
layout(set = 0, binding = 3) uniform sampler2D uGatherAirTex;
layout(set = 0, binding = 4) uniform sampler2D uDepth;
layout(set = 0, binding = 5, rgba16f) uniform writeonly image2D oSurfaceImage;
layout(set = 0, binding = 6, rgba16f) uniform writeonly image2D oAirImage;
#include "vulkan3d/world_frame.glsl"
#define REG2_HALF_INPUT 1
layout(set = 0, binding = 10) uniform sampler2D uHalfImage; // reduce.comp.glsl
layout(set = 0, binding = 11) uniform sampler2D uHalfDepth;
#define uBlurNearFar uNearFar
#include "vulkan3d/gather_frame.glsl"
#include "shader/blur.glsl"
void main()
{
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);
    vec2 uv = (vec2(px) + 0.5) * uGatherSize.zw;
    if (uv.x >= 1.0 || uv.y >= 1.0) { return; }
    vec4 surface, air;
    Blur(uv, surface, air);
    imageStore(oSurfaceImage, px, surface);
    imageStore(oAirImage, px, air);
}
