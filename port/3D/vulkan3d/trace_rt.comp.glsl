#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_ray_query : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
// Turn 1011: PATH TRACING. One path a pixel from the surface the raster passes drew there: a ray at the sun's disc, one at
// a lamp, and one that bounces on through the streets, asking for the sun and a lamp wherever it lands, until the sky or
// the last bounce. A second ray follows the mirror of glass, varnish and wet ground. The cars and the people are in the
// scene (vk3d_trace.inl), the fences and grates with their holes.
#define REG2_LAMP_BLOCK_LAYOUT layout(set = 0, binding = 8, std140)
#define REG2_DYN_BLOCK_LAYOUT layout(set = 0, binding = 7, std140)
#include "vulkan3d/trace_frame.glsl"
layout(set = 0, binding = 4) uniform sampler2DArray uTiles;
layout(set = 0, binding = 5) uniform sampler3D uAoSides;
layout(set = 0, binding = 6) uniform sampler3D uAoUp;
layout(set = 0, binding = 9) uniform accelerationStructureEXT uScene;
struct Stuff // one mesh of a car or a person
{
    vec4 mColour;
    uvec2 mVertices, mIndices;
    uint mStride, mPad0, mPad1, mPad2;
};
layout(set = 0, binding = 10, std430) readonly buffer Stuffs { Stuff uStuff[]; };
// 0..3 where each world part's list of first triangles begins, 4 where the triangles' tiles do; then the lists.
layout(set = 0, binding = 11, std430) readonly buffer Tiles { uint uWorld[]; };
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Floats { float f[]; };
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Uints { uint i[]; };
// Named by functions of the core this pass never calls; nothing is bound to them.
layout(set = 1, binding = 0) uniform sampler2D uLampShadowMap;
layout(set = 1, binding = 1) uniform sampler2D uWaterSpecMap;
layout(set = 1, binding = 2) uniform sampler2D uReflectionTex;
layout(set = 1, binding = 3) uniform sampler2D uShadowMap;
layout(set = 1, binding = 4) uniform sampler2D uShadowNearMap;
#define REG2_VK_ENV 1
#include "shader/core.glsl"
#define REG2_VK_AO 1
float SceneReliefShadow(vec3 toLight) { return 1.0; }
#include "shader/lighting.glsl"

const uint kQuarter = 32u, kRestLater = 64u; // which part of the light this dispatch is for
const uint kLevel = 1u, kAdded = 2u, kHoled = 4u, kHoledAdded = 8u, kMoving = 16u;
uint gSeed;
float Rnd(uint dim)
{
    uint h = (gSeed + dim * 0x9E3779B9u) * 747796405u + 2891336453u;
    h = ((h >> ((h >> 28) + 4u)) ^ h) * 277803737u;
    h = (h >> 22) ^ h;
    // Each pixel its own start, and from there evenly over the frames.
    float step = (dim & 1u) == 0u ? 0.7548777 : 0.5698403;
    return fract(float(h) * (1.0 / 4294967296.0) + float(tr.mWhat.z & 255u) * step);
}
vec2 Rnd2(uint dim) { return vec2(Rnd(dim * 2u), Rnd(dim * 2u + 1u)); }
void Frame(vec3 n, out vec3 t, out vec3 b)
{
    t = normalize(abs(n.z) < 0.9 ? cross(n, vec3(0.0, 0.0, 1.0)) : cross(n, vec3(1.0, 0.0, 0.0)));
    b = cross(n, t);
}

struct Spot
{
    float mT;
    vec3 mN, mArt;
};
vec3 Point(uvec2 at, uint i) { Floats v = Floats(at); return vec3(v.f[i], v.f[i + 1u], v.f[i + 2u]); }
vec4 WorldArt(uint part, uint geometry, uint primitive, vec2 bary, float lod, out vec3 n)
{
    uint tri = uWorld[uWorld[part] + geometry] + primitive;
    uint at = tri * 21u; // vk3d.cpp, WorldVertex: seven words, the normal in the fourth
    ivec3 bits = ivec3(floatBitsToUint(Floats(tr.mWhat.xy).f[at + 3u])) << ivec3(22, 12, 2);
    n = max(vec3(bits >> 22) / 511.0, vec3(-1.0));
    uint tile = uWorld[uWorld[4] + tri];
    if (tile == 0xFFFFFFFFu) { return vec4(uFlatColour, 1.0); }
    Floats v = Floats(tr.mWhat.xy);
    vec2 a = vec2(v.f[at + 4u], v.f[at + 5u]), b = vec2(v.f[at + 11u], v.f[at + 12u]), c = vec2(v.f[at + 18u], v.f[at + 19u]);
    return textureLod(uTiles, vec3(a + (b - a) * bary.x + (c - a) * bary.y, float(tile)), lod);
}
#define TILE_HOLE(q) (WorldArt(rayQueryGetIntersectionInstanceCustomIndexEXT(q, false) & 3u, \
    rayQueryGetIntersectionGeometryIndexEXT(q, false), rayQueryGetIntersectionPrimitiveIndexEXT(q, false), \
    rayQueryGetIntersectionBarycentricsEXT(q, false), 0.0, dummy).a < 0.5)
bool Blocked(vec3 from, vec3 dir, float reach, uint mask)
{
    vec3 dummy;
    rayQueryEXT q;
    rayQueryInitializeEXT(q, uScene, gl_RayFlagsTerminateOnFirstHitEXT, mask, from, 0.0, dir, reach);
    while (rayQueryProceedEXT(q))
    {
        if (!TILE_HOLE(q)) { rayQueryConfirmIntersectionEXT(q); }
    }
    return rayQueryGetIntersectionTypeEXT(q, true) != gl_RayQueryCommittedIntersectionNoneEXT;
}
bool Meets(vec3 from, vec3 dir, float reach, uint mask, float lodAt, float cone, out Spot s)
{
    vec3 dummy;
    rayQueryEXT q;
    rayQueryInitializeEXT(q, uScene, 0u, mask, from, 0.0, dir, reach);
    while (rayQueryProceedEXT(q))
    {
        if (!TILE_HOLE(q)) { rayQueryConfirmIntersectionEXT(q); }
    }
    if (rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionNoneEXT) { return false; }
    s.mT = rayQueryGetIntersectionTEXT(q, true);
    uint which = rayQueryGetIntersectionInstanceCustomIndexEXT(q, true);
    uint geometry = rayQueryGetIntersectionGeometryIndexEXT(q, true), primitive = rayQueryGetIntersectionPrimitiveIndexEXT(q, true);
    if (which >= 0x800000u)
    {
        float lod = clamp(log2(max((lodAt + s.mT) * cone * 64.0, 1.0)), 0.0, 6.0);
        s.mArt = WorldArt(which & 3u, geometry, primitive, rayQueryGetIntersectionBarycentricsEXT(q, true), lod, s.mN).rgb;
    }
    else
    {
        Stuff m = uStuff[which + geometry];
        Uints idx = Uints(m.mIndices);
        vec3 a = Point(m.mVertices, idx.i[primitive * 3u] * m.mStride);
        vec3 b = Point(m.mVertices, idx.i[primitive * 3u + 1u] * m.mStride);
        vec3 c = Point(m.mVertices, idx.i[primitive * 3u + 2u] * m.mStride);
        s.mN = mat3(rayQueryGetIntersectionObjectToWorldEXT(q, true)) * cross(b - a, c - a);
        s.mArt = m.mColour.rgb;
    }
    float len = length(s.mN);
    s.mN = len > 1e-12 ? s.mN / len : -dir;
    if (dot(s.mN, dir) > 0.0) { s.mN = -s.mN; }
    return true;
}

// Every lamp that reaches the point, as if nothing stood between, and one of them picked by its share of the sum.
vec3 Lamps(vec3 p, vec3 n, float pick, out int chosen)
{
    vec3 lamps = vec3(0.0), beams = vec3(0.0);
    float all = 0.0;
    chosen = -1;
    int lightCount = min(uDynCount, kMaxDynLights);
    // Turn 1130: by the slabs, as Shade finds them (lighting.glsl LightSlabs), in the same order as before.
    ivec2 slabs = LightSlabs(p);
    for (int word = 0; word * 32 < lightCount; word++)
    {
        uint bits = LightWord(slabs, word);
        while (bits != 0u)
        {
            int i = word * 32 + LowestBit(bits);
            bits &= bits - 1u;
            vec4 lamp = uDynPosRange[i];
            vec3 to = lamp.xyz - p;
            if (dot(to, to) > lamp.w * lamp.w) { continue; }
            float haze;
            // Less the trace SceneLampFacing leaves a face turned away: that is the street's light, and it is traced here.
            vec3 c = SceneLightContribution(p, lamp.xyz, lamp.w, uDynColourCeil[i].rgb, uDynColourCeil[i].w, uDynDir[i], 0.0, haze) *
                     max(SceneLampFacing(n, to) - 0.24, 0.0) * 1.3158;
            c *= c;
            float e = TraceLum(c);
            if (e < 1e-6) { continue; }
            if (uDynDir[i].w > 0.0) { beams += c; } else { lamps += c; }
            all += e;
            float share = e / all;
            if (pick < share) { chosen = i; pick /= share; }
            else { pick = (pick - share) / max(1.0 - share, 1e-6); }
        }
    }
    return (lamps + min(beams, vec3(0.55))) * 1.55;
}
bool LampSeen(vec3 from, int lamp, vec2 u)
{
    // The game keeps a street lamp half a block over the pavement; its lantern hangs above that.
    vec3 at = uDynPosRange[lamp].xyz + (uDynDir[lamp].w > 0.0 ? vec3(0.0) : vec3(0.0, 0.0, 0.5));
    float c = 2.0 * u.x - 1.0, r = sqrt(max(1.0 - c * c, 0.0)) * 0.07, a = 6.2831853 * u.y;
    vec3 to = at + vec3(r * cos(a), r * sin(a), 0.07 * c) - from;
    float d = length(to);
    // Not all the way: the lantern stands in its own post, on a wall or in a car's nose.
    return d < 0.36 || !Blocked(from, to / d, d - 0.35, tr.mWhat.w & (kLevel | kAdded | kMoving));
}
vec3 SunRay(vec2 u)
{
    vec3 t, b;
    Frame(uSunDir, t, b);
    float r = sqrt(u.x) * 0.016, a = 6.2831853 * u.y; // wider than the real disc: the city is small
    return normalize(uSunDir + t * (r * cos(a)) + b * (r * sin(a)));
}
float SunFacing(vec3 n) { return uModern > 0.5 ? clamp(dot(n, uSunDir) / max(uSunDir.z, 0.05), 0.0, 1.5) : 0.0; }

// What comes to the point round the corner: a path of a few bounces that asks for the sun and a lamp wherever it lands.
vec3 Bounced(vec3 at, vec3 facing, uint mask, vec3 skyLight, vec3 sunLight)
{
    vec3 light = vec3(0.0), through = vec3(1.0);
    int bounces = int(tr.mPastEye.w);
    for (int i = 0; i < bounces; i++)
    {
        uint dim = 4u + uint(i) * 4u;
        vec2 u = Rnd2(dim);
        vec3 t, b;
        Frame(facing, t, b);
        float r = sqrt(u.x), a = 6.2831853 * u.y;
        vec3 dir = t * (r * cos(a)) + b * (r * sin(a)) + facing * sqrt(max(1.0 - u.x, 0.0));
        Spot s;
        if (!Meets(at, dir, 60.0, mask, 0.0, 0.10, s))
        {
            // Past the map's end the ground goes on.
            light += through * (dir.z > -0.02 ? skyLight * (0.80 + 0.35 * (1.0 - max(dir.z, 0.0))) : (skyLight + sunLight) * 0.10);
            break;
        }
        at += dir * s.mT + s.mN * 0.006;
        facing = s.mN;
        through *= min(s.mArt * s.mArt, vec3(0.85));
        float sun = SunFacing(s.mN);
        if (sun > 0.0 && !Blocked(at, SunRay(Rnd2(dim + 1u)), 120.0, mask)) { light += through * sunLight * sun; }
        int l;
        vec3 there = Lamps(at, s.mN, Rnd(dim * 2u + 4u), l);
        if (l >= 0 && LampSeen(at, l, Rnd2(dim + 3u))) { light += through * there; }
        // What more bounces would have brought.
        if (i == bounces - 1) { light += through * skyLight * 0.35; }
    }
    // One lucky path must not leave a spark behind for a second.
    float bright = TraceLum(light), most = 4.0 * TraceLum(skyLight + sunLight) + 0.6;
    return light * min(1.0, most / max(bright, 1e-5));
}

void main()
{
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);
    if ((tr.mWhat.w & kQuarter) != 0u)
    {
        // Turn 1130: the light from round the corner, for one pixel of every four, after the pass over all of them left
        // each its face in iPlace. trace_blur.comp.glsl's step 0 takes it from iTmp.
        ivec2 at = px * 2 + TraceOfFour(tr.mWhat.z);
        if (at.x >= int(tr.mPastRight.w) || at.y >= int(tr.mPastUp.w)) { return; }
        vec4 place = imageLoad(iPlace, at);
        vec4 found = vec4(0.0);
        if (place.w > 0.0)
        {
            gPixel = vec4(vec2(at) + 0.5, 0.0, 1.0);
            gSeed = uint(at.x) * 1973u + uint(at.y) * 92777u;
            float z = TraceLin(texelFetch(uDepth, at, 0).r);
            vec3 sky, sun;
            TraceSky(sky, sun);
            found = vec4(Bounced(uEye + TraceRay(vec2(at)) * z + place.xyz * (0.004 + 0.0018 * z), place.xyz, tr.mWhat.w & 31u, sky, sun), 1.0);
        }
        imageStore(iTmp, px, found);
        return;
    }
    if (px.x >= int(tr.mPastRight.w) || px.y >= int(tr.mPastUp.w)) { return; }
    gPixel = vec4(vec2(px) + 0.5, 0.0, 1.0);
    vec3 art = texelFetch(uPathArt, px, 0).rgb;
    vec4 face = texelFetch(uPathN, px, 0);
    float z = TraceLin(texelFetch(uDepth, px, 0).r);
    if (max(max(art.r, art.g), max(art.b, face.w)) < 0.002 || dot(face.xyz, face.xyz) < 0.25 || z > 250.0)
    {
        imageStore(iRaw, px, vec4(0.0));
        imageStore(iRawB, px, vec4(0.0));
        imageStore(iLamps, px, vec4(0.0));
        imageStore(iMirror, px, vec4(0.0));
        imageStore(iPlace, px, vec4(0.0));
        return;
    }
    gSeed = uint(px.x) * 1973u + uint(px.y) * 92777u;
    vec3 ray = TraceRay(vec2(px)), world = uEye + ray * z, view = normalize(ray);
    // The face's own plane out of the depth, from the nearer neighbour on each axis (GatherNormal).
    ivec2 end = ivec2(tr.mPastRight.w, tr.mPastUp.w) - 1;
    vec3 side[2];
    for (int i = 0; i < 2; i++)
    {
        ivec2 o = i == 0 ? ivec2(1, 0) : ivec2(0, 1), a = clamp(px - o, ivec2(0), end), b = clamp(px + o, ivec2(0), end);
        float za = TraceLin(texelFetch(uDepth, a, 0).r), zb = TraceLin(texelFetch(uDepth, b, 0).r);
        bool first = b == px || (a != px && abs(za - z) < abs(zb - z));
        side[i] = first ? world - (uEye + TraceRay(vec2(a)) * za) : uEye + TraceRay(vec2(b)) * zb - world;
    }
    vec3 n = normalize(face.xyz);
    if (dot(n, view) > 0.0) { n = -n; }
    vec3 flat_ = cross(side[0], side[1]);
    float flatLen = length(flat_);
    flat_ = flatLen > 1e-12 ? flat_ / flatLen : n;
    if (dot(flat_, view) > 0.0) { flat_ = -flat_; }
    float lift = 0.004 + 0.0018 * z;
    vec3 from = world + flat_ * lift;
    uint mask = tr.mWhat.w & 31u;
    vec3 skyLight, sunLight;
    TraceSky(skyLight, sunLight);

    float sunShare = SunFacing(n) * smoothstep(0.0, 0.06, dot(flat_, uSunDir)), sunSeen = 1.0;
    if (sunShare > 0.0)
    {
        sunShare *= SceneCloudShadow(world, uSunDir, uCloudTime);
        sunSeen = Blocked(from, SunRay(Rnd2(0u)), 120.0, mask) ? 0.0 : 1.0;
    }
    int lamp;
    vec3 lamps = Lamps(world, n, Rnd(2u), lamp);
    float lampSeen = lamp < 0 ? 1.0 : LampSeen(from, lamp, Rnd2(2u)) ? 1.0 : 0.0;

    vec3 light = (tr.mWhat.w & kRestLater) != 0u ? vec3(0.0) : Bounced(from, flat_, mask, skyLight, sunLight);

    vec3 mirror = vec3(0.0);
    if (face.w > 0.004)
    {
        vec3 dir = reflect(view, n);
        float under = dot(dir, flat_);
        if (under < 0.03) { dir = normalize(dir + flat_ * (0.03 - under)); }
        Spot s;
        if (Meets(from, dir, 90.0, mask, z, 2.0 * uTanHalf / tr.mPastUp.w, s))
        {
            // No noise here: the sun by one hard ray, the lamps without theirs, the sky by the baked volume.
            vec3 p = from + dir * s.mT + s.mN * 0.01;
            float open = SceneSkyVisibility(p + s.mN * 0.6);
            vec3 e = skyLight * (0.25 + 0.75 * open);
            float sun = SunFacing(s.mN);
            if (sun > 0.0 && !Blocked(p, uSunDir, 90.0, mask)) { e += sunLight * sun; }
            int l;
            e += Lamps(p, s.mN, 0.5, l);
            mirror = s.mArt * sqrt(e);
        }
        else { mirror = SceneEnv(dir, 0.6); }
        mirror *= face.w;
    }
    imageStore(iRaw, px, vec4(light, sunSeen));
    imageStore(iRawB, px, vec4(lampSeen, TraceLum(light), 1.0, 0.0));
    imageStore(iLamps, px, vec4(lamps, sunShare));
    imageStore(iMirror, px, vec4(mirror, 1.0));
    imageStore(iPlace, px, vec4(flat_, z));
}
