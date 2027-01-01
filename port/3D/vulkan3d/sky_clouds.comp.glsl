#version 450
#extension GL_GOOGLE_include_directive : require
// Turn 1089: the clouds of the sky alone, into a small picture (shader/sky.frag.glsl, REG2_SKY_PART 1; vk3d_clouds.inl).
#define REG2_VK_UNIFORMS 1
#define REG2_SKY_PART 1
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 2, rgba16f) uniform writeonly image2D oClouds;
layout(set = 0, binding = 3) uniform sampler2D uSceneDepth; // the opaque world's, R32_SFLOAT (turn 1154)
vec2 vUv;
vec4 oColour;
#define REG2_SKY_FRAGCOORD (vec2(gl_GlobalInvocationID.xy) + 0.5)
#include "vulkan3d/sky_push.glsl"
#define main SkyMain
#include "shader/sky.frag.glsl"
#undef main
void main()
{
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size = imageSize(oClouds);
    if (px.x >= size.x || px.y >= size.y) { return; }
    vUv = (vec2(px) + 0.5) / vec2(size);
    SkyMain();
    imageStore(oClouds, px, oColour);
}
