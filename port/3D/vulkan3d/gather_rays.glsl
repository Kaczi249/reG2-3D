// Turn 1004: what only the Vulkan path can do — the gather's surface light by hardware ray queries (gather_rt.comp).
// The screen-space gather in shader/gather.glsl knows only what is in the picture; these rays meet the walls behind
// the camera and round the corner too. A hit that is in the picture gives the picture's own lit colour, one that is
// not gives a grey wall under the frame's ambient light and, where the sun's shadow map sees it, the sun. The cars and
// the people are not in the ray scene, so the screen-space answer stays for them and the two are laid together.
#ifndef REG2_GATHER_RAYS
#define REG2_GATHER_RAYS 4
#endif
layout(set = 0, binding = 9) uniform accelerationStructureEXT uScene;
vec3 GatherHitLight(vec3 p)
{
    vec3 rel = p - uEye;
    float z = dot(rel, uFwd);
    if (z > 0.1)
    {
        vec2 ndc = vec2(dot(rel, uRight) / (z * uTanHalf * uAspect), -dot(rel, uUp) / (z * uTanHalf));
        if (max(abs(ndc.x), abs(ndc.y)) < 0.99)
        {
            vec2 uv = ndc * 0.5 + 0.5;
            if (abs(GatherLin(textureLod(uDepth, uv, 0.0).r) - z) < 0.05 + 0.02 * z)
            {
                return min(textureLod(uImage, uv, 0.0).rgb, vec3(0.90));
            }
        }
    }
    float sun = uShadowTexel > 0.0 && uModern > 0.5 ? GatherSunSeen(p + uSunDir * 0.05) * uSunStrength : 0.0;
    return min(0.30 * (uAmbientLight * 0.55 + uSunColour * (0.5 * sun)), vec3(0.90));
}
vec4 GatherTraced(vec3 world, vec3 n, float z, float tile, vec4 screen)
{
    vec3 t = normalize(abs(n.z) < 0.9 ? cross(n, vec3(0.0, 0.0, 1.0)) : cross(n, vec3(1.0, 0.0, 0.0)));
    vec3 b = cross(n, t);
    vec3 from = world + n * (0.015 + 0.003 * z);
    vec3 light = vec3(0.0);
    float hits = 0.0, closed = 0.0;
    for (int i = 0; i < REG2_GATHER_RAYS; i++)
    {
        // One low-discrepancy sequence over the blur's 4x4 tile: its sixteen pixels share 16 x N rays, spread evenly.
        vec2 u = fract(0.5 + (tile * float(REG2_GATHER_RAYS) + float(i)) * vec2(0.7548777, 0.5698403));
        float r = sqrt(u.x), a = 6.2831853 * u.y;
        vec3 d = t * (r * cos(a)) + b * (r * sin(a)) + n * sqrt(1.0 - u.x);
        rayQueryEXT q;
        // Mask 1 the level as the game draws it, 2 the faces only the 3D view adds (not there from above).
        rayQueryInitializeEXT(q, uScene, gl_RayFlagsOpaqueEXT, uGatherAir.z > 0.5 ? 1u : 3u, from, 0.0, d, 9.0);
        while (rayQueryProceedEXT(q)) { }
        if (rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionNoneEXT) { continue; }
        float len = rayQueryGetIntersectionTEXT(q, true);
        closed += 1.0 - smoothstep(0.15, 1.6, len);
        float w = 1.0 - smoothstep(5.0, 9.0, len);
        light += GatherHitLight(from + d * len) * w;
        hits += w;
    }
    vec3 fill = light * (uGatherMix.y / float(REG2_GATHER_RAYS));
    float open = 1.0 - min(closed / float(REG2_GATHER_RAYS), 0.85) * uGatherMix.x * 0.60;
    return vec4(max(screen.rgb, fill), min(screen.a, open));
}
