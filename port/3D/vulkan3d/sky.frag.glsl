#version 450
#extension GL_GOOGLE_include_directive : require
// The Vulkan sky fragment stage (turn 278; the body shared with GL since turn 281): port/3D/shader/sky.frag.glsl is
// the very text the GL sky program compiles, with the camera and sky values in a push constant block instead of
// plain uniforms (32 floats = 128 bytes, the guaranteed push constant size). k[31] packs the cloud march counts,
// the hole debug view and the target height the dither needs for the GL bottom-up gl_FragCoord (Vulkan numbers it
// from the top row): steps bits 0..4, octaves bits 5..7, hole view bit 8, height bits 9..22.
#define REG2_VK_UNIFORMS 1
#define REG2_SKY_FRAGCOORD vec2(gl_FragCoord.x, float((int(pc.k[31]) >> 9) & 16383) - gl_FragCoord.y)
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 oColour;

#include "vulkan3d/sky_push.glsl"
#if REG2_SKY_PART == 2
layout(set = 0, binding = 4) uniform sampler2D uCloudTex; // vk3d_clouds.inl
#endif
#include "shader/sky.frag.glsl"
