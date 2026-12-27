#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_ray_query : require
// Turn 1004: gather.comp.glsl with hardware rays for the surfaces' light (gather_rays.glsl), for the devices that have
// VK_KHR_ray_query. Compiled as SPIR-V 1.4, which those devices all read.
#define REG2_RAY_QUERY 1
#include "vulkan3d/gather_main.glsl"
