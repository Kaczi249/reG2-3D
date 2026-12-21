#version 450
#extension GL_GOOGLE_include_directive : require
// The Vulkan sky fragment stage (turn 278; the body shared with GL since turn 281): Source/3D/shader/sky.frag.glsl is
// the very text the GL sky program compiles, with the camera and sky values in a push constant block instead of
// plain uniforms (32 floats = 128 bytes, the guaranteed push constant size). k[31] packs the cloud march counts,
// the hole debug view and the target height the dither needs for the GL bottom-up gl_FragCoord (Vulkan numbers it
// from the top row): steps bits 0..4, octaves bits 5..7, hole view bit 8, height bits 9..22.
#define REG2_VK_UNIFORMS 1
#define REG2_SKY_STEPS (int(pc.k[31]) & 31)
#define REG2_SKY_OCT ((int(pc.k[31]) >> 5) & 7)
#define REG2_SKY_FRAGCOORD vec2(gl_FragCoord.x, float((int(pc.k[31]) >> 9) & 16383) - gl_FragCoord.y)
layout(location = 0) in vec2 vUv;
layout(push_constant) uniform SkyConstants
{
    float k[32];
} pc;
layout(location = 0) out vec4 oColour;

#define uTop vec3(pc.k[0], pc.k[1], pc.k[2])
#define uHorizon vec3(pc.k[3], pc.k[4], pc.k[5])
#define uSunDir vec3(pc.k[6], pc.k[7], pc.k[8])
#define uSunColour vec3(pc.k[9], pc.k[10], pc.k[11])
#define uRight vec3(pc.k[12], pc.k[13], pc.k[14])
#define uUp vec3(pc.k[15], pc.k[16], pc.k[17])
#define uFwd vec3(pc.k[18], pc.k[19], pc.k[20])
#define uEye vec3(pc.k[21], pc.k[22], pc.k[23])
#define uTanHalf pc.k[24]
#define uAspect pc.k[25]
#define uClouds pc.k[26]
#define uTime pc.k[27]
#define uDay pc.k[28]
#define uFlash pc.k[29]
#define uBoltSeed pc.k[30]
#define uHoleView (((int(pc.k[31]) >> 8) & 1) != 0 ? 1.0 : 0.0)

#include "shader/sky.frag.glsl"
