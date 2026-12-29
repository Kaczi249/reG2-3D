// The Vulkan gather's bindings and main(), shared by gather.comp.glsl and gather_rt.comp.glsl.
#define REG2_VK_UNIFORMS 1
#ifndef REG2_DYN_LIGHT_COUNT
#define REG2_DYN_LIGHT_COUNT 256
#endif
#ifndef REG2_PCF_RADIUS
#define REG2_PCF_RADIUS 2
#endif
#ifndef REG2_CLOUD_SHADOW
#define REG2_CLOUD_SHADOW 1
#endif
// uGatherSun.w 1: the OpenGL pass's counts, for a slow GPU (REG2_3D_GATHERLITE, set by device_tier.cpp).
#define REG2_GATHER_TAPS (uGatherSun.w > 0.5 ? 10 : 16)
#define REG2_SHAFT_STEPS (uGatherSun.w > 0.5 ? 10 : 20)
#define REG2_BLOOM_TAPS (uGatherSun.w > 0.5 ? 10 : 16)
layout(local_size_x = 8, local_size_y = 8) in;
vec4 gPixel = vec4(0.0);
#define REG2_FRAGCOORD gPixel
#define REG2_LAMP_BLOCK_LAYOUT layout(set = 0, binding = 8, std140)
#define REG2_DYN_BLOCK_LAYOUT layout(set = 0, binding = 7, std140)
#include "vulkan3d/world_frame.glsl"
#define REG2_CLOUD_MAP 1
layout(set = 1, binding = 3) uniform sampler2D uCloudMap; // vk3d_clouds.inl
#define REG2_HALF_INPUT 1
layout(set = 0, binding = 10) uniform sampler2D uHalfImage; // reduce.comp.glsl
layout(set = 0, binding = 11) uniform sampler2D uHalfDepth;
layout(set = 0, binding = 1) uniform sampler2D uImage;
layout(set = 0, binding = 2) uniform sampler2D uShadowMap;
layout(set = 0, binding = 3) uniform sampler2D uShadowNearMap;
layout(set = 0, binding = 4) uniform sampler2D uDepth;
layout(set = 0, binding = 5, rgba16f) uniform writeonly image2D oSurfaceImage;
layout(set = 0, binding = 6, rgba16f) uniform writeonly image2D oAirImage;
// Named by functions of the core this pass never calls; nothing is bound to them.
layout(set = 1, binding = 0) uniform sampler2D uLampShadowMap;
layout(set = 1, binding = 1) uniform sampler2D uWaterSpecMap;
layout(set = 1, binding = 2) uniform sampler2D uReflectionTex;
#include "vulkan3d/gather_frame.glsl"
#include "shader/core.glsl"
#include "shader/lighting.glsl"
#include "shader/gather.glsl"
#ifdef REG2_RAY_QUERY
#include "vulkan3d/gather_rays.glsl"
#endif
void main()
{
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);
    vec2 uv = (vec2(px) + 0.5) * uGatherSize.zw;
    if (uv.x >= 1.0 || uv.y >= 1.0) { return; }
    gPixel = vec4(vec2(px) + 0.5, 0.0, 1.0);
    vec4 surface, air;
    Gather(uv, px, surface, air);
    imageStore(oSurfaceImage, px, surface);
    imageStore(oAirImage, px, air);
}
