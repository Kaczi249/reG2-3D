#version 450
#extension GL_GOOGLE_include_directive : require
// Turn 1089: the half-size copy the light gather reads its neighbourhood from (shader/reduce.frag.glsl in OpenGL). It uses
// the gather's own set layout.
#define REG2_VK_UNIFORMS 1
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 1) uniform sampler2D uImage;
layout(set = 0, binding = 4) uniform sampler2D uDepth;
layout(set = 0, binding = 5, rgba16f) uniform writeonly image2D oHalfImage;
layout(set = 0, binding = 6, r32f) uniform writeonly image2D oHalfDepth;
#include "vulkan3d/world_frame.glsl"
#include "vulkan3d/gather_frame.glsl"
void main()
{
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);
    vec2 uv = (vec2(px) + 0.5) * uGatherSize.zw;
    if (uv.x >= 1.0 || uv.y >= 1.0) { return; }
    imageStore(oHalfImage, px, vec4(textureLod(uImage, uv, 0.0).rgb, 1.0));
    float z = textureLod(uDepth, uv + 0.5 * uGatherSize.xy, 0.0).r * 2.0 - 1.0;
    imageStore(oHalfDepth, px, vec4(2.0 * uNearFar.x * uNearFar.y / max(uNearFar.y + uNearFar.x - z * (uNearFar.y - uNearFar.x), 1e-4)));
}
