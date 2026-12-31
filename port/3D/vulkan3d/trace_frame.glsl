// Turn 1011: PATH TRACING - what its compute passes share (trace_rt.comp.glsl traces, trace_blur.comp.glsl gathers over
// time, smooths and lays the light on the picture). The C++ side is vk3d_trace.inl.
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
layout(local_size_x = 8, local_size_y = 8) in;
vec4 gPixel = vec4(0.0);
#define REG2_FRAGCOORD gPixel
#include "vulkan3d/world_frame.glsl"
layout(set = 0, binding = 1) uniform sampler2D uDepth;
layout(set = 0, binding = 2) uniform sampler2D uPathArt; // the surface's colour, as much of it as takes light
layout(set = 0, binding = 3) uniform sampler2D uPathN;   // its normal, w how much of a mirror it is
// Light is summed squared, as Shade does it: the root is taken when it is laid on the picture.
layout(set = 0, binding = 12, rgba16f) uniform image2D iRaw;     // rgb light from the surfaces and the sky, a the sun seen
layout(set = 0, binding = 13, rgba16f) uniform image2D iRawB;    // x the lamps seen, y the light's square, z frames gathered
layout(set = 0, binding = 14, rgba16f) uniform image2D iLamps;   // rgb the lamps with nothing in their way, a the sun's share
layout(set = 0, binding = 15, rgba16f) uniform image2D iMirror;  // rgb what the surface mirrors
layout(set = 0, binding = 16, rgba16f) uniform image2D iPlace;   // xyz the face's normal, w depth (0: no lit surface)
layout(set = 0, binding = 17, rgba16f) uniform readonly image2D iPast;
layout(set = 0, binding = 18, rgba16f) uniform readonly image2D iPastB;
layout(set = 0, binding = 19, rgba16f) uniform readonly image2D iPastPlace;
layout(set = 0, binding = 20, rgba16f) uniform image2D iNow;
layout(set = 0, binding = 21, rgba16f) uniform image2D iNowB;
layout(set = 0, binding = 22, rgba16f) uniform image2D iColour;
layout(set = 0, binding = 23, rgba16f) uniform image2D iTmp;
layout(set = 0, binding = 24, rgba16f) uniform image2D iTmpB;
layout(push_constant) uniform TraceRows
{
    uvec4 mWhat;      // xy the world's vertices (their address), z the frame's number, w the ray mask / the blur's step
    vec4 mPastEye;    // xyz the last frame's eye, w how many bounces
    vec4 mPastRight;  // xyz over the half width, w the picture's width
    vec4 mPastUp;     // xyz over the half height, w its height
    vec4 mPastFwd;    // xyz, w a view of one of the parts (REG2_3D_PATHVIEW)
} tr;
float TraceLin(float d)
{
    float z = d * 2.0 - 1.0;
    return 2.0 * uNearFar.x * uNearFar.y / max(uNearFar.y + uNearFar.x - z * (uNearFar.y - uNearFar.x), 1e-4);
}
vec3 TraceRay(vec2 px)
{
    vec2 ndc = (px + 0.5) / vec2(tr.mPastRight.w, tr.mPastUp.w) * 2.0 - 1.0;
    return uFwd + uRight * (ndc.x * uTanHalf * uAspect) - uUp * (ndc.y * uTanHalf);
}
// Which pixel of each two by two has its bounced light traced in this frame: all four in four frames, across first.
ivec2 TraceOfFour(uint frame)
{
    uint i = frame & 3u;
    return ivec2(int(i == 1u || i == 2u), int(i == 1u || i == 3u));
}
float TraceLum(vec3 c) { return dot(c, vec3(0.30, 0.59, 0.11)); }
// The level's light taken apart, squared: Shade gives a flat face in the sun the level's ambient and one in its shadow a
// share of it. That share is the sky's, the rest the sun's own.
void TraceSky(out vec3 sky, out vec3 sun)
{
    vec3 level = uAmbientLight * uSunColour;
    level *= level;
    float shade = 1.0 + (uShadeLo - 1.0) * clamp(uSunStrength, 0.0, 1.0);
    shade *= shade;
    vec3 tint = mix(vec3(1.0), uAmbientSky, uAmbientHemi);
    sky = level * shade * tint * tint;
    sun = level * (1.0 - shade);
}
