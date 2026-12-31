#version 450
#extension GL_GOOGLE_include_directive : require
// Temporal anti-aliasing and upscaling (shader/taa.glsl): vk3d_taa.inl records it ahead of the post pass. The picture's
// first row is the top one here, so the rows' up vectors and the jitter come turned over.
#define REG2_VK_UNIFORMS 1
#define REG2_TAA_BOXES 12
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform sampler2D uTaaColour;
layout(set = 0, binding = 1) uniform sampler2D uTaaDepth;
layout(set = 0, binding = 2) uniform sampler2D uTaaHistory;
layout(set = 0, binding = 3, rgba16f) uniform writeonly image2D oPicture;
layout(set = 0, binding = 4, std140) uniform TaaFrame { vec4 uTaa[12 + 4 * REG2_TAA_BOXES]; };
#include "shader/taa.glsl"
void main()
{
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);
    vec2 uv = (vec2(px) + 0.5) * uTaa[9].zw;
    if (uv.x >= 1.0 || uv.y >= 1.0) { return; }
    imageStore(oPicture, px, TaaResolve(uv));
}
