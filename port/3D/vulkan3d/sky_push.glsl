// The sky's push constants and their names, shared by sky.frag.glsl and sky_clouds.comp.glsl (vk3d.cpp, MakeSkyPush).
#define REG2_SKY_STEPS (int(pc.k[31]) & 31)
#define REG2_SKY_OCT ((int(pc.k[31]) >> 5) & 7)
layout(push_constant) uniform SkyConstants
{
    float k[32];
} pc;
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
