#version 450
#extension GL_GOOGLE_include_directive : require
// The light gather laid over the 3D picture at the target's own size, ahead of the temporal anti-aliasing (taa.comp.glsl): its
// distances move with the frame's jitter, so behind the history every edge would flicker. The arithmetic is the post pass's
// (PostGather and PostJoin in shader/post.frag.glsl).
#define REG2_VK_UNIFORMS 1
#define REG2_JOIN 1
#define REG2_HALF_INPUT 1
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform sampler2D uImage;
layout(set = 0, binding = 1) uniform sampler2D uDepth;
layout(set = 0, binding = 3) uniform sampler2D uGatherSurface;
layout(set = 0, binding = 4) uniform sampler2D uGatherAirTex;
layout(set = 0, binding = 5) uniform sampler2D uHalfDepth;
layout(set = 0, binding = 6, rgba16f) uniform writeonly image2D oJoined;
vec2 vUv;
#include "vulkan3d/post_frame.glsl"
#include "shader/post.frag.glsl"
void main()
{
    ivec2 px = ivec2(gl_GlobalInvocationID.xy), size = textureSize(uImage, 0);
    if (px.x >= size.x || px.y >= size.y) { return; }
    vUv = (vec2(px) + 0.5) / vec2(size);
    imageStore(oJoined, px, vec4(PostJoined(texelFetch(uImage, px, 0).rgb, Lin(texelFetch(uDepth, px, 0).r)), 1.0));
}
