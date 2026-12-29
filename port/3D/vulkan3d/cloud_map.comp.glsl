#version 450
#extension GL_GOOGLE_include_directive : require
// Turn 1089: the clouds' shadow on the ground as a picture (core.glsl, SceneCloudShadow; vk3d_clouds.inl), the Vulkan twin
// of shader/cloud_map.frag.glsl.
#define REG2_VK_UNIFORMS 1
#ifndef REG2_PCF_RADIUS
#define REG2_PCF_RADIUS 2
#endif
#ifndef REG2_CLOUD_SHADOW
#define REG2_CLOUD_SHADOW 1
#endif
layout(local_size_x = 8, local_size_y = 8) in;
#define REG2_FRAGCOORD vec4(0.0)
#define REG2_LAMP_BLOCK_LAYOUT layout(set = 1, binding = 8, std140)
#include "vulkan3d/world_frame.glsl"
layout(set = 0, binding = 1, rgba8) uniform writeonly image2D oMap;
// Named by functions of the core this pass never calls; nothing is bound to them.
layout(set = 1, binding = 0) uniform sampler2D uLampShadowMap;
layout(set = 1, binding = 1) uniform sampler2D uWaterSpecMap;
layout(set = 1, binding = 2) uniform sampler2D uReflectionTex;
layout(set = 1, binding = 5) uniform sampler2D uShadowMap;
layout(set = 1, binding = 6) uniform sampler2D uShadowNearMap;
#include "shader/core.glsl"
void main()
{
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);
    vec2 uv = (vec2(px) + 0.5) / vec2(imageSize(oMap));
    vec2 ground = uCloudMapAt.xy + (uv - 0.5) / uCloudMapAt.z;
    imageStore(oMap, px, vec4(SceneCloudShadowField(vec3(ground, 0.0), uSunDir, uCloudTime)));
}
