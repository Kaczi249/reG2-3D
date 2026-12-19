#include "scene_shader.hpp"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace PortScene
{
// The surface lighting of one pixel, in the units the game's own renderer works in. Both views call these: the 3D
// world, the models and the top-down scene shader, so a lamp, the ambient of the level and the sun cannot drift into
// two different looks between the modes.
//
// What the functions may read (uniforms the including shader declares):
//   SceneLightContribution  nothing — every number is an argument
//   SceneAmbient           uAmbientLight (the level's ambient, the very value port_SetAmbient hands the tile shader)
//   SceneSpecular          uEye (the eye position) and the sun's own uniforms uSunDir / uSunColour
//   SceneWater             uEye, uSkyColour, uSunDir
//   SceneFog               uEye, uSkyColour, uFogDensity
const char* kCoreGlsl =
    // The uniforms every pass that includes the core must have (the 3D pass's LIGHTING block and the top-down scene
    // shader both feed them): where the eye is, the sun's direction and its colour-scaled strength, the level's
    // ambient, the sky the fog fades to, and how thick that fog is.
    "uniform vec3 uEye;\n"
    "uniform vec3 uSunDir;\n"
    "uniform vec3 uSunColour;\n"
    "uniform vec3 uAmbientLight;\n"
    "uniform vec3 uSkyColour;\n"
    "uniform float uFogDensity;\n"
    "uniform float uShadeLo;\n"
    "uniform float uModern;\n"
    // How diffuse the directional (sun/moon) shadow is: 1 by day, wider under the moon, where a weak light throws a
    // soft penumbra instead of a hard box. `uNight` is the clock's own night weight (0 day, 1 full night).
    "uniform float uShadowSoft;\n"
    "uniform float uNight;\n"
    // How strong the directional light (the sun by day, the moon at night) is right now, 0..1: from the sun's own
    // elevation and the hour. A shadow can only take away what the light brought, so the same uShadeLo is a softer
    // shadow under a low sun or a weak moon than under a noon sun.
    "uniform float uSunStrength;\n"
    // The cloud layer's clock (seconds, the same clock the sky draws its clouds with) and how much of the sky it
    // covers right now (the weather state's cloud cover, 0..1).
    "uniform float uCloudTime;\n"
    "uniform float uCloudCover;\n"
    "uniform vec3 uLightRight;\n"
    "uniform vec3 uLightUp;\n"
    "uniform vec3 uLightFwd;\n"
    "uniform vec2 uLightDepth;\n"
    "uniform float uLightExtent;\n"
    "uniform vec3 uLightCentre;\n"
    "uniform sampler2D uShadowMap;\n"
    "uniform float uShadowTexel;\n"
    // The water specular map (PortScene::WaterSpecularMap): RG ripple normal, B specular intensity, A crest mask.
    "uniform sampler2D uWaterSpecMap;\n"
    // The planar reflection of the world in the water plane (the 3D pass renders it from the mirrored camera; alpha
    // is the coverage so a pixel with no world behind it falls back to the analytic sky reflection). uReflectionOn is
    // 0 whenever no mirror target was drawn (the top-down view, classic lighting, a frame without water).
    "uniform sampler2D uReflectionTex;\n"
    "uniform float uReflectionOn;\n"
    "uniform vec2 uScreenSize;\n"
    "uniform sampler2D uShadowNearMap;\n"
    "uniform float uShadowNearTexel;\n"
    "uniform float uLightNearExtent;\n"
    "uniform vec2 uLightNearDepth;\n"
    // One lamp: the falloff, the height it stops at (a headlight does not light a bridge over it), and — for a lamp
    // that throws a beam — the cone plus the glow at its source, nothing behind it. This is the arithmetic the
    // top-down renderer's LightSum has always used, moved here so the 3D view cannot differ from it.
    // `haze` is the beam's own brightness: the top-down pass adds a little of it on top of the light (as a haze in
    // the air), the 3D pass lets the fog do that.
    "vec3 SceneLightContribution(vec3 world, vec3 pos, float radius, vec3 colour, float ceiling, vec4 dir, float smoke,\n"
    "                            out float haze)\n"
    "{\n"
    "  haze = 0.0;\n"
    "  vec3 d = world - pos;\n"
    "  float d2 = dot(d, d);\n"
    "  float r = max(radius, 1e-6);\n"
    "  if (d2 > r * r) { return vec3(0.0); }\n"
    "  float dist = sqrt(d2);\n"
    "  float att = (r - dist) / r;\n"
    "  // Above the light's ceiling it fades out over 0.4 of a cell.\n"
    "  float below = max(1.0 - smoothstep(ceiling, ceiling + 0.4, world.z), smoke);\n"
    "  if (dir.w > 0.0)\n"
    "  {\n"
    "    float along = dot(d.xy, dir.xy);\n"
    "    float ahead = max(along, 0.0);\n"
    "    float sigma = max(dir.z + 0.58 * ahead, 0.05);\n"
    "    float across = max(dot(d.xy, d.xy) - along * along, 0.0);\n"
    "    float cone = exp(-ahead / (0.33 * r)) * exp(-across / (2.0 * sigma * sigma));\n"
    "    float glow = exp(-dot(d.xy, d.xy) / 0.0288);\n"
    "    float beam = smoothstep(-0.02, 0.08, along) * (1.0 - smoothstep(0.7 * r, r, along)) * (cone + glow) * below;\n"
    "    haze = beam;\n"
    "    return colour * beam;\n"
    "  }\n"
    "  if (att > 0.0 && below > 0.0) { return colour * att * below; }\n"
    "  return vec3(0.0);\n"
    "}\n"
    "\n"
    // The level's ambient as a surface sees it: the ambient value itself on an upward face, a little less on one
    // that faces sideways, the ground bounce on one that faces down. The top-down view is flat and takes the ambient
    // as it is (normal = up); the 3D view lets a wall and a roof read differently — but a roof takes it exactly, so a
    // road or a rooftop comes out the brightness the top-down view draws it at (tools/audit_colour.py measures it).
    "vec3 SceneAmbient(vec3 normal)\n"
    "{\n"
    "  vec3 n = normalize(normal);\n"
    // Three-way hemisphere: the sky's own colour on an upward face, a slightly dimmer horizon on a wall, and the
    // street's warm bounce on an underside — by day the bounce is the tarmac's brown, at night the cool wash of the
    // lamps. A roof still takes the level's ambient exactly (up = 1 -> sky), which is what keeps the 3D view's
    // brightness equal to the top-down draw at any hour (tools/audit_colour.py).
    "  vec3 sky = uAmbientLight;\n"
    "  vec3 side = uAmbientLight * mix(vec3(0.95, 0.95, 0.97), vec3(0.90, 0.93, 1.02), uNight);\n"
    "  vec3 ground = uAmbientLight * mix(vec3(1.03, 0.95, 0.87), vec3(0.84, 0.89, 1.00), uNight);\n"
    "  float t = clamp(n.z * 0.5 + 0.5, 0.0, 1.0);\n"
    "  vec3 lower = mix(ground, side, clamp(t * 2.0, 0.0, 1.0));\n"
    "  return mix(lower, sky, clamp(t * 2.0 - 1.0, 0.0, 1.0));\n"
    "}\n"
    "\n"
    // A Blinn-Phong lobe standing in for the sun's specular on one surface: enough for paint, glass and water.
    // `tint` is the surface's specular colour, `shininess` its roughness, `strength` how much of the sun it throws
    // back. `ndl` is the sun's own incidence and `shadow` the shadow term, so a face turned from the sun or in
    // shadow does not glint.
    "vec3 SceneSpecular(vec3 normal, vec3 world, vec3 viewDir, vec3 tint, float shininess, float ndl, float shadow)\n"
    "{\n"
    "  vec3 n = normalize(normal);\n"
    "  vec3 halfDir = normalize(uSunDir + normalize(viewDir));\n"
    "  float spec = pow(max(dot(n, halfDir), 0.0), shininess) * (shininess + 8.0) / 25.0;\n"
    // The glint belongs to the sun, so the classic mode (no sun) has none.
    "  return tint * uSunColour * spec * ndl * shadow * uModern;\n"
    "}\n"
    "\n"
    // A specular map made from the art itself: the brightness of the pixel says how shiny that bit of surface is.
    // The game's sprites and tiles are drawn already shaded — a chrome strip and a lamp lens are pale, rubber and
    // matte paint are dark — so the luminance is the specular map, with no second texture to author. `base` is the
    // material's own strength (a car's paint, a lamp lens, a tile).
    "float SceneSpecularMap(vec3 art, float base)\n"
    "{\n"
    "  float luma = dot(art, vec3(0.299, 0.587, 0.114));\n"
    "  return base * (0.30 + 1.35 * smoothstep(0.30, 0.85, luma));\n"
    "}\n"
    "\n"
    // Water: the tile's own art stays, a slow two-way swell and three warped layers of the isotropic ripple map turn
    // the normal (closed wavelets instead of directional sine trains, which read as diagonal stripes across the
    // whole surface), the specular map modulates the sun's glint per texel, and a Schlick Fresnel pulls the sky and
    // the planar mirror pass into it at grazing angles. Returns the lit colour of the surface (the caller still runs
    // it through the fog). `time` is the pass's clock in seconds; the waves and the map are in world cells, the same
    // scale in both views. `specTint` and `shininess` come out of the specular map so the caller's SceneSpecular lobe
    // is strong and tight on the glinting cells, soft and dim elsewhere.
    "vec3 SceneWater(vec3 art, vec3 normal, vec3 world, float time, out vec3 outNormal, out float specTint,\n"
    "                out float shininess)\n"
    "{\n"
    "  vec2 p = world.xy;\n"
    "  vec3 n = normalize(normal);\n"
    "  // Two slow, nearly opposite swells: the large undulation only, too long and too broad to band the surface.\n"
    "  float ph1 = dot(p, vec2(0.71, 0.70)) * 0.78 + time * 0.48;\n"
    "  float ph2 = dot(p, vec2(-0.62, 0.78)) * 0.96 - time * 0.61;\n"
    "  float hs = 0.045 * sin(ph1) + 0.032 * sin(ph2);\n"
    "  vec2 gs = 0.045 * 0.78 * cos(ph1) * vec2(0.71, 0.70) + 0.032 * 0.96 * cos(ph2) * vec2(-0.62, 0.78);\n"
    "  // Three drifting layers of the tileable ripple map at different scales; each layer is slid in its own\n"
    "  // direction and bent by the previous layer's normal, so crests meet and break into a choppy sheet rather than\n"
    "  // running in parallel lines.\n"
    "  vec4 w1 = texture(uWaterSpecMap, p * 0.105 + time * vec2(0.012, 0.007));\n"
    "  vec2 uv2 = p * 0.245 + vec2(0.37, 0.61) - time * vec2(0.021, 0.012);\n"
    "  uv2 += (w1.rg - 0.5) * 0.075;\n"
    "  vec4 w2 = texture(uWaterSpecMap, uv2);\n"
    "  vec2 uv3 = p * 0.56 + vec2(0.13, 0.29) + time * vec2(0.034, -0.022);\n"
    "  uv3 += (w2.rg - 0.5) * 0.060;\n"
    "  vec4 w3 = texture(uWaterSpecMap, uv3);\n"
    "  vec2 micro = (w1.rg * 2.0 - 1.0) * 0.85 + (w2.rg * 2.0 - 1.0) * 0.65 + (w3.rg * 2.0 - 1.0) * 0.45;\n"
    "  outNormal = normalize(n + vec3(-gs.x * 0.40, -gs.y * 0.40, 0.0) + vec3(micro.x * 0.46, micro.y * 0.46, 0.0));\n"
    "  // Crest height from the same noise layers plus the slow swell: organic patches rather than stripe fronts.\n"
    "  float hn = clamp((w1.a + w2.a * 0.8 + w3.a * 0.6) / 2.4 * 2.0 - 1.0 + hs / 0.16, -1.0, 1.0);\n"
    "  // The specular map value: the map's own bright cells plus the tile's bright pixels (the game drew whitecaps\n"
    "  // there, and a painted crest should glint more than open dark water).\n"
    "  float artLuma = dot(art, vec3(0.299, 0.587, 0.114));\n"
    "  float specMap = clamp(0.30 + 0.50 * w2.b + 0.25 * (w3.b - 0.5) + 0.30 * smoothstep(0.35, 0.85, artLuma),\n"
    "                        0.0, 1.15);\n"
    "  // The tile's art stays (a touch bluer), with deeper troughs and lighter crests; only the strongest crests get\n"
    "  // a thin whitecap, since the art already carries the foam. The swing between crest and trough is wide enough\n"
    "  // to read from a steep or top-down view, where the sun glint itself lands elsewhere.\n"
    "  vec3 deep = vec3(0.050, 0.125, 0.165);\n"
    "  vec3 shallow = vec3(0.140, 0.280, 0.320);\n"
    "  vec3 colour = art * vec3(0.86, 0.94, 1.00) * (0.94 + 0.10 * hn);\n"
    "  colour = mix(colour, deep, clamp(0.20 + 0.14 * (0.5 - 0.5 * hn), 0.0, 1.0));\n"
    "  colour += shallow * (0.03 + 0.05 * max(hn, 0.0));\n"
    "  float whitecap = smoothstep(0.74, 0.99, hn * 0.5 + 0.5 + (w2.a - 0.55) * 0.30);\n"
    "  colour = mix(colour, vec3(0.68, 0.76, 0.78), whitecap * 0.06);\n"
    "  // Schlick Fresnel and a sky reflection that brightens towards the horizon and turns bluer towards the zenith,\n"
    "  // using the reflected direction: even looking down, the wave normals bend the reflection between those two\n"
    "  // colours, so the ripples show as moving sky patches on water that the sun glint does not reach.\n"
    "  vec3 viewW = normalize(uEye - world);\n"
    "  float ndv = max(dot(outNormal, viewW), 0.0);\n"
    "  float fres = 0.06 + 0.94 * pow(1.0 - ndv, 4.0);\n"
    // Without a planar mirror (the top-down view: uReflectionOn 0) the analytic sky is the only reflection the surface
    // has, and the top-down camera looks at the water from well above, where Schlick's Fresnel is a few percent: the
    // swell showed no sky on it at all there. Lifted to where the reflection reads, the ripples are visible from above.
    "  if (uReflectionOn < 0.5) { fres = max(fres, 0.30); }\n"
    "  vec3 refl = reflect(-viewW, outNormal);\n"
    "  vec3 horizon = mix(uSkyColour, vec3(1.0, 0.99, 0.96), 0.60);\n"
    "  vec3 zenith = mix(uSkyColour, vec3(0.50, 0.66, 0.92), 0.55);\n"
    "  vec3 skyRefl = mix(horizon, zenith, clamp(refl.z * 0.90, 0.0, 1.0));\n"
    "  // The world reflected by the mirror pass: the target is the scene seen from the camera mirrored through the\n"
    "  // water plane, so a water pixel samples it at its own screen position with the wave normal bending the lookup.\n"
    "  // Alpha is coverage (geometry wrote 1, the cleared background 0), so open water still reflects the sky.\n"
    "  vec3 reflection = skyRefl;\n"
    "  if (uReflectionOn > 0.5)\n"
    "  {\n"
    "    vec2 suv = gl_FragCoord.xy / max(uScreenSize, vec2(1.0));\n"
    "    vec2 warp = vec2(outNormal.x, outNormal.y) * (0.022 + 0.016 * fres);\n"
    "    vec2 uvR = clamp(suv + warp, vec2(0.002), vec2(0.998));\n"
    "    // A small blur along the screen axes: a rippled surface softens the mirror instead of giving a sharp\n"
    "    // pixel-perfect copy, and the refraction of the waves reads as moving blur instead of noise.\n"
    "    vec2 blur = vec2(0.0014 / max(uScreenSize.x, 1.0) * 1024.0, 0.0020 / max(uScreenSize.y, 1.0) * 1024.0);\n"
    "    vec4 s0 = texture(uReflectionTex, uvR);\n"
    "    vec4 s1 = texture(uReflectionTex, clamp(uvR + vec2(blur.x, 0.0), vec2(0.002), vec2(0.998)));\n"
    "    vec4 s2 = texture(uReflectionTex, clamp(uvR - vec2(0.0, blur.y), vec2(0.002), vec2(0.998)));\n"
    "    // Averaged premultiplied: the target's background is transparent black, so blurring straight rgb would draw\n"
    "    // a dark fringe along every reflected edge.\n"
    "    vec3 premul = s0.rgb * s0.a * 0.50 + s1.rgb * s1.a * 0.25 + s2.rgb * s2.a * 0.25;\n"
    "    float cover = clamp(s0.a * 0.50 + s1.a * 0.25 + s2.a * 0.25, 0.0, 1.0);\n"
    "    vec3 worldRefl = (cover > 1e-4 ? premul / cover : skyRefl) * vec3(0.92, 0.97, 1.03);\n"
    "    reflection = mix(skyRefl, worldRefl, cover);\n"
    "  }\n"
    "  colour = mix(colour, reflection, clamp(0.16 + fres * 0.70, 0.0, 0.82));\n"
    "  specTint = 0.12 + 0.20 * specMap;\n"
    "  shininess = mix(36.0, 110.0, clamp(specMap, 0.0, 1.0));\n"
    "  return colour;\n"
    "}\n"
    "\n"
    // Distance fade to the sky: the same fog in every pass so a model and the tiles behind it disappear into the
    // same colour at the same distance. The top-down view has no fog at all, so the haze keeps most of the surface's
    // own colour (the sky only tints it) and starts a few cells out: the 3D view then shows the same colour the map
    // paints the tiles with, and the haze only carries the far distance instead of washing every wall it can see.
    "vec3 SceneFog(vec3 colour, vec3 world)\n"
    "{\n"
    "  float dist = length(world - uEye);\n"
    "  float fog = 1.0 - exp(-max(dist - 6.0, 0.0) * uFogDensity);\n"
    "  vec3 tint = mix(uSkyColour, colour, 0.55);\n"
    "  return mix(colour, tint, clamp(fog, 0.0, 1.0));\n"
    "}\n"
    "\n"
    // --- the sun: one shadow map, one shape, one direction — the same in both views -------------------------
    // What the sun does to a surface: it multiplies the level's own light (ambient + lamps) by a shape, and shadows
    // the part of it the shadow map says is behind something. The top-down view and the 3D view both run this, so
    // the same street has the same sun at the same hour in both.
    // uModern 0 is the classic mode: no sun, no shadows, no glint — the original's flat light.
    "// Light-space position to a shadow map's 0..1 range, same basis the depth pass used.\n"
    "float ShadowCoordAt(vec3 world, vec3 centre, float extent, vec2 depthRange, out vec2 uv)\n"
    "{\n"
    "  vec3 rel = world - centre;\n"
    "  vec3 view = vec3(dot(rel, uLightRight), dot(rel, uLightUp), dot(rel, uLightFwd));\n"
    "  uv = vec2(view.x, view.y) / (2.0 * extent) + 0.5;\n"
    "  return (view.z - depthRange.x) / (depthRange.y - depthRange.x);\n"
    "}\n"
    "// 5x5 PCF. The depth a tap is compared against is the receiver's own plane, moved along the light the way the tap\n"
    "// moves across it, not the fragment's depth with a bias wide enough for the worst case: on a plane with the normal n,\n"
    "// moving across the light by du (across) and dv (up) changes the light-space depth by -(du*n.R + dv*n.U)/(n.F). A\n"
    "// flat road seen at a low sun therefore still compares against the road, and the bias can stay a couple of centimetres\n"
    "// - the old slope-scaled one grew to half a block at the sun's 0.35 elevation and swallowed every shadow shorter\n"
    "// than that (a kerb, a fence, a low wall, a person's legs). One function for both maps: the near cascade of the\n"
    "// 3D view runs it with its own extent, depth range and texel size.\n"
    "vec3 gShadowDbg = vec3(0.0);\n"
    // The rasterised facet normal, taken once per fragment in uniform control flow by each shader's main(). The
    // lamp bias needs the triangle's own plane (smoothed body normals lie about it), but computing dFdx/dFdy inside
    // the conditional/looped shadow lookup is undefined and wedged the AMD driver. Every main sets this before any
    // branch, discard or Shade call.
    "vec3 gFacetNormal = vec3(0.0, 0.0, 1.0);\n"
    "float ShadowTaps(sampler2D map, vec3 world, vec2 uv, float z, vec3 nn, float ndl, float extent, vec2 depthRange,\n"
    "                 float texel, float widen, out float edge)\n"
    "{\n"
    "  edge = max(abs(uv.x - 0.5), abs(uv.y - 0.5)) * 2.0;\n"
    "  if (uv.x < 0.002 || uv.x > 0.998 || uv.y < 0.002 || uv.y > 0.998 || z > 0.999) { return 1.0; }\n"
    "  float range = max(depthRange.y - depthRange.x, 1e-4);\n"
    "  float facing = dot(nn, uLightFwd);\n"
    "  // A face almost parallel to the light has no usable plane slope; there the slope-scaled bias is the safer one.\n"
    "  bool plane = abs(facing) > 0.06;\n"
    "  // The depth it is compared in is the map's own 0..1 range, so the slope goes through the same range.\n"
    "  float kx = plane ? -dot(nn, uLightRight) * 2.0 * extent / (facing * range) : 0.0;\n"
    "  float ky = plane ? -dot(nn, uLightUp) * 2.0 * extent / (facing * range) : 0.0;\n"
    // The bias is the shadow's second displacement: a caster has to stand bias / sin(elevation) above the receiver
    // before it shades anything, so 0.045 left a body's feet lit and pulled every shadow another 5 cm off its
    // caster. The plane-slope term already follows the receiving surface, so 0.020 (a 3 cm gap) is enough; the
    // grazing case keeps the slope-scaled fallback.
    "  float biasWorld = plane ? 0.020 : 0.020 + 0.30 * sqrt(max(1.0 - ndl * ndl, 0.0)) / max(ndl, 0.20);\n"
    "  float bias = biasWorld / range + 0.00003;\n"
    "  // A 5x5 kernel, turned by a per-pixel hash and spaced a texel and a quarter: the taps then land on different\n"
    "  // texels of the map for every pixel, which turns the regular stripes an aligned grid leaves on a flat road into\n"
    "  // slight grain the eye reads as softness.\n"
    "  float ang = fract(sin(dot(world.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.2831853;\n"
    "  float ca = cos(ang), sa = sin(ang);\n"
    "  // The kernel widens under the moon (uShadowSoft): the moon is a weak, broad light, so its shadow reads as a\n"
    "  // diffuse penumbra rather than the sun's crisp edge.\n"
    "  // The kernel widens only for the far box (widen, from the distance to the eye): far down the street the same\n"
    "  // shadow is spread over the far box's 6.8 cm texels and a one-texel kernel breaks into stripes, while a real\n"
    "  // penumbra grows with the distance between the blocker and what it shades. The close box — the 3D view's near\n"
    "  // cascade and the top-down view's own map, which are one box at one map size — is always sampled with the same\n"
    "  // fixed kernel, so the same shadow has the same edge in both views.\n"
    "  float spacing = max(uShadowSoft, 1.0) * (1.0 + 1.4 * widen);\n"
    "  float lit = 0.0;\n"
    // The kernel's radius is the device's (WithCore substitutes REG2_PCF_RADIUS): 2 is the 5x5 desktop kernel, 1 the
    // 3x3 a phone takes (9 taps instead of 25, twice per pixel for the two cascades).
    "  for (int y = -REG2_PCF_RADIUS; y <= REG2_PCF_RADIUS; y++)\n"
    "  {\n"
    "    for (int x = -REG2_PCF_RADIUS; x <= REG2_PCF_RADIUS; x++)\n"
    "    {\n"
    "      vec2 g = vec2(float(x), float(y)) * spacing;\n"
    "      vec2 offset = vec2(g.x * ca - g.y * sa, g.x * sa + g.y * ca) * texel;\n"
    "      float depth = textureLod(map, uv + offset, 0.0).r;\n"
    // REG2_3D_TDSHADOWVIEW=2 reads the map's own depth at the centre tap against the depth the receiver compares
    // with: "is the map holding the wrong surface here" (a shifted map, or a neighbour read as an occluder).
    "      if (x == 0 && y == 0) { gShadowDbg.r = depth; gShadowDbg.g = z; }\n"
    "      lit += step(z + offset.x * kx + offset.y * ky - bias, depth);\n"
    "    }\n"
    "  }\n"
    "  return lit / float((2 * REG2_PCF_RADIUS + 1) * (2 * REG2_PCF_RADIUS + 1));\n"
    "}\n"
    "float SceneShadow(vec3 world, vec3 n, float ndl)\n"
    "{\n"
    "  vec3 nn = normalize(n);\n"
    // The receiver is lifted along its own normal before the lookup, to clear the acne the level's own kerbs make
    // (0.1 cells high, so a road pixel compared its plane against the kerb beside it and read it as an occluder: at
    // 13:00 six percent of the street the sun reaches was reported in shade, found by casting the bake's own
    // triangles at the sun, tools/suncheck.py). The lift is across the surface, not along the light, so it does not
    // shorten a shadow — but it does slide every shadow away from its caster by lift / tan(elevation): 0.07 cells
    // left a 10 cm gap between a post and its own shadow, which is what the user saw on the crane mast and on the
    // sprite cards beside it (turn 265). 0.02 leaves 3 cm and still clears the kerbs.
    "  vec3 lifted = world + nn * 0.02;\n"
    "  vec2 uv;\n"
    "  float z = ShadowCoordAt(lifted, uLightCentre, uLightExtent, uLightDepth, uv);\n"
    "  gShadowDbg = vec3(z, uv.x, uv.y);\n"
    "  float edge;\n"
    "  float widen = uShadowNearTexel > 0.0 ? clamp((length(world - uEye) - 6.0) / 50.0, 0.0, 1.0) : 0.0;\n"
    "  float lit = ShadowTaps(uShadowMap, world, uv, z, nn, ndl, uLightExtent, uLightDepth, uShadowTexel, widen, edge);\n"
    "  // Shadows fade out towards the edge of the sun's box instead of stopping on a line: a hard edge reads as\n"
    "  // \"the light ends here\", which is what a short box looked like from a car at speed.\n"
    "  float shadow = mix(lit, 1.0, smoothstep(0.78, 1.0, edge));\n"
    // The 3D view's near cascade: a tight 48-cell map with the same 4096 texels as the far box (which covers 280
    // cells a side). Inside it the shadow is close to the top-down view's sharpness; at its edge it crossfades to the far
    // map instead of stopping on a line. Off in the top-down view (uShadowNearTexel is zero there).
    "  if (uShadowNearTexel > 0.0)\n"
    "  {\n"
    "    vec2 uvNear;\n"
    "    float zNear = ShadowCoordAt(lifted, uLightCentre, uLightNearExtent, uLightNearDepth, uvNear);\n"
    "    float edgeNear;\n"
    "    float litNear = ShadowTaps(uShadowNearMap, world, uvNear, zNear, nn, ndl, uLightNearExtent, uLightNearDepth,\n"
    "                               uShadowNearTexel, 0.0, edgeNear);\n"
    "    float weight = 1.0 - smoothstep(0.80, 0.96, edgeNear);\n"
    "    shadow = mix(shadow, litNear, weight);\n"
    "  }\n"
    "  return shadow;\n"
    "}\n"
    "// ---- the cloud layer -----------------------------------------------------------------------------------------\n"
    // One noise field for the sky and for the shadows it throws on the ground: the sky raymarches the same density
    // through a slab of air, the ground projects the point along the sun onto the same plane, so the shadow a roof
    // stands in sits exactly under the cloud the sky draws. The layer drifts on the wind and slowly thickens and
    // thins, so the sky keeps changing through the day.
    "float SceneCloudHash(vec2 p)\n"
    "{\n"
    "  return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);\n"
    "}\n"
    "float SceneCloudNoise(vec2 p)\n"
    "{\n"
    "  vec2 i = floor(p), f = fract(p);\n"
    "  f = f * f * (3.0 - 2.0 * f);\n"
    "  return mix(mix(SceneCloudHash(i), SceneCloudHash(i + vec2(1.0, 0.0)), f.x),\n"
    "             mix(SceneCloudHash(i + vec2(0.0, 1.0)), SceneCloudHash(i + vec2(1.0, 1.0)), f.x), f.y);\n"
    "}\n"
    "float SceneCloudDensity(vec2 p, float time, int octaves)\n"
    "{\n"
    "  vec2 wind = vec2(time * 0.55, time * 0.18);\n"
    "  vec2 q = (p + wind) * (1.0 / 150.0);\n"
    // A slow warp makes the masses change shape as they drift instead of sliding as a frozen picture.
    "  q += vec2(sin(time * 0.043), cos(time * 0.037)) * 0.35;\n"
    "  float v = 0.0, a = 0.5;\n"
    "  for (int i = 0; i < 5; i++)\n"
    "  {\n"
    "    if (i >= octaves) { break; }\n"
    "    v += a * SceneCloudNoise(q);\n"
    "    q = q * 2.07 + vec2(17.3, 9.1);\n"
    "    a *= 0.5;\n"
    "  }\n"
    "  float cover = clamp(uCloudCover, 0.0, 1.0);\n"
    "  float lo = mix(0.70, 0.26, cover);\n"
    "  float hi = lo + mix(0.30, 0.16, cover);\n"
    "  return smoothstep(lo, hi, v);\n"
    "}\n"
    // How much of the sun a cloud takes away at a world point: 1 = full sun. The point is carried along the sun's
    // own direction up to the cloud plane (120 cells up), and the density there is the shadow.
    // The cloud's own shadow on the ground costs three octaves of noise (twelve sin/fract pairs) for every pixel the
    // sun reaches; a phone skips it (WithCore substitutes REG2_CLOUD_SHADOW 0) and the cloud stays in the sky.
    "#if REG2_CLOUD_SHADOW\n"
    "float SceneCloudShadow(vec3 world, vec3 sunDir, float time)\n"
    "{\n"
    "  if (sunDir.z < 0.06 || uCloudCover < 0.03) { return 1.0; }\n"
    "  float t = (120.0 - world.z) / sunDir.z;\n"
    "  if (t < 0.0) { return 1.0; }\n"
    "  float d = SceneCloudDensity(world.xy + sunDir.xy * t, time, 3);\n"
    "  return 1.0 - 0.70 * d;\n"
    "}\n"
    "#else\n"
    "float SceneCloudShadow(vec3 world, vec3 sunDir, float time) { return 1.0; }\n"
    "#endif\n"
    "// The sun's shape on a surface, measured against a flat, sunlit face: 1.0 there (so a road or a roof comes out\n"
    "// the brightness the top-down view draws the same tile at, at any hour of the day), uShadeLo in shadow or turned\n"
    "// away from the sun, a little above 1 on a wall facing a low sun. `ndl` and `shadow` come back for the glint.\n"
    "float SceneSunTerm(vec3 n, vec3 world, out float ndl, out float shadow)\n"
    "{\n"
    "  ndl = max(dot(n, uSunDir), 0.0);\n"
    "  shadow = 1.0;\n"
    "  if (uModern < 0.5) { return 1.0; }\n"
    "  if (ndl > 0.0 && uShadowTexel > 0.0) { shadow = SceneShadow(world, n, ndl); }\n"
    // A cloud between the sun and this point dims the direct light (the ambient key stays: the sky, not the sun,
    // is what a cloud leaves).
    "  if (ndl > 0.0) { shadow *= SceneCloudShadow(world, uSunDir, uCloudTime); }\n"
    // The sun's own elevation divides out: without it the same road was half as bright at 18:00 as at noon.
    "  float sunShape = ndl * shadow / max(uSunDir.z, 0.02);\n"
    "  float shape = uShadeLo + (1.0 - uShadeLo) * clamp(sunShape, 0.0, 1.2);\n"
    // The top-down view additionally darkens with the game's own soft shadow mask (GLRenderer's oShadow pass), so its
    // shadowed patches come out about a tenth deeper than the sun's shape alone; the 3D view has no such mask and
    // looked lighter next to it. uShadowNearTexel is the 3D view's near cascade (zero in the top-down view), so the
    // last step is taken here for the 3D only.
    "  if (uShadowNearTexel > 0.0 && shadow < 1.0) { shape *= 1.0 - 0.10 * (1.0 - shadow); }\n"
    // The directional light's strength (uSunStrength, from the sun's elevation and the hour) scales the shape's
    // contrast: a flat sunlit face stays at 1 (so the 3D and the top-down view keep the same brightness at any
    // hour), while the shadow floor rises under a low sun or the moon — the same shadow takes away less of a
    // weaker light — and a wall facing a low sun is boosted less.
    "  return 1.0 + (shape - 1.0) * uSunStrength;\n"
    "}\n"
    // The lamps' atlas: up to kLampShadowSlots perspective maps in a 4x4 grid, each looked along its own light.
    // The scalar lamp uniforms are the vertex stage's projection of the pass being drawn; the arrays below are the
    // slots the fragment stage shadows with.
    "uniform sampler2D uLampShadowMap;\n"
    "uniform float uLampShadowTexel;\n"
    "uniform vec3 uLampPos;\n"
    "uniform vec3 uLampRight;\n"
    "uniform vec3 uLampUp;\n"
    "uniform vec3 uLampFwd;\n"
    "uniform float uLampTan;\n"
    "uniform vec2 uLampNearFar;\n"
    "#define kLampShadowSlots 16\n"
    // The slot tables in a std140 block, not plain uniforms: sixteen slots of eight plain arrays were 128 fragment
    // uniform vectors, a third of what a GLES 3.0 fragment stage is allowed to have (224 at its lowest). The block is
    // 2 KB and costs the fragment uniform budget nothing. Declared here, in the shared core, because the top-down
    // view shadows its own lights with the same tables (SceneLampShadow). Layout, 16 bytes an element, written by
    // UploadLampSlots in pass3d.cpp: index, pos, shadowPos, right, up, fwd, tan, nearFar (each its own vec4 row).
    "layout(std140) uniform LampSlots {\n"
    "  int uLampIndexA[kLampShadowSlots];\n"
    // Where the light is (that is what picks this slot for a light), and where its depth camera stands: the same
    // point for a beam, far above a plain lamp looking straight down.
    "  vec4 uLampPosA[kLampShadowSlots];\n"
    "  vec4 uLampShadowPosA[kLampShadowSlots];\n"
    "  vec4 uLampRightA[kLampShadowSlots];\n"
    "  vec4 uLampUpA[kLampShadowSlots];\n"
    "  vec4 uLampFwdA[kLampShadowSlots];\n"
    "  vec4 uLampTanA[kLampShadowSlots];\n"
    "  vec4 uLampNearFarA[kLampShadowSlots];\n"
    "};\n"
    // How much of that lamp reaches this point: 0 in its shadow, 1 in its light. The map is small and the light is
    // close, so a 3x3 kernel and a small slope-free bias are enough to keep the lit side clean.
    "float ShadowLampSlot(vec3 world, vec3 normal, int slot)\n"
    "{\n"
    "  vec3 p = uLampShadowPosA[slot].xyz;\n"
    "  vec3 r = uLampRightA[slot].xyz;\n"
    "  vec3 u = uLampUpA[slot].xyz;\n"
    "  vec3 f = uLampFwdA[slot].xyz;\n"
    "  float tanHalf = uLampTanA[slot].x;\n"
    "  vec2 nearFar = uLampNearFarA[slot].xy;\n"
    "  vec3 rel = world - p;\n"
    "  vec3 v = vec3(dot(rel, r), dot(rel, u), dot(rel, f));\n"
    "  if (v.z <= nearFar.x || v.z >= nearFar.y) { return 1.0; }\n"
    "  vec2 uv = v.xy / (tanHalf * v.z) * 0.5 + 0.5;\n"
    "  float edge = min(min(uv.x, 1.0 - uv.x), min(uv.y, 1.0 - uv.y));\n"
    "  if (edge < 0.004) { return 1.0; }\n"
    "  float range = max(nearFar.y - nearFar.x, 1e-4);\n"
    "  float z = (v.z - nearFar.x) / range;\n"
    // Plane-aware bias, the same idea as the sun's ShadowTaps: a tap moved across the light changes the depth the
    // receiver's own plane sits at, so a flat road compares against the road instead of a fixed offset that has to
    // cover the worst slope. The old constant bias was ~0.13 cells in world units at 512 tiles — larger than a
    // pedestrian's limb, which is what pulled every shadow away from its caster.
    // The receiver plane has to be the triangle actually rasterised, not the shaded normal: car and body meshes
    // carry smoothed normals that can turn far from the facet, and a plane-aware bias driven by them lands on the
    // wrong depth and covers the body in its own shadow. gFacetNormal was derived from the world position once, in
    // uniform control flow (see above); falling back to the passed normal keeps callers without derivatives valid.
    "  vec3 nn = dot(gFacetNormal, gFacetNormal) > 0.5 ? gFacetNormal : normalize(normal);\n"
    "  float nR = dot(nn, r), nU = dot(nn, u), nF = dot(nn, f);\n"
    "  bool plane = abs(nF) > 0.06;\n"
    "  float kx = plane ? -nR * 2.0 * tanHalf * v.z / (nF * range) : 0.0;\n"
    "  float ky = plane ? -nU * 2.0 * tanHalf * v.z / (nF * range) : 0.0;\n"
    "  float ndl = abs(dot(nn, f));\n"
    "  float biasWorld = plane ? 0.024 : 0.024 + 0.20 * sqrt(max(1.0 - ndl * ndl, 0.0)) / max(ndl, 0.20);\n"
    "  float bias = biasWorld / range + 0.00004;\n"
    // The atlas is 4x4 tiles (sixteen lights): the tile is a quarter of the texture across and a quarter down, so the
    // sampling offset and the atlas texel are scaled by the same counts; the bias stays in the tile's own texels.
    "  vec2 tileCount = vec2(4.0, 4.0);\n"
    "  vec2 tile = vec2(float(slot % 4), float(slot / 4));\n"
    "  vec2 atlasUv = (tile + uv) / tileCount;\n"
    "  vec2 atlasTexel = uLampShadowTexel / tileCount;\n"
    "  float lit = 0.0;\n"
    "  for (int y = -1; y <= 1; y++)\n"
    "  {\n"
    "    for (int x = -1; x <= 1; x++)\n"
    "    {\n"
    "      vec2 off = vec2(float(x), float(y)) * uLampShadowTexel;\n"
    "      lit += step(z + off.x * kx + off.y * ky - bias,\n"
    "                 textureLod(uLampShadowMap, atlasUv + off / tileCount, 0.0).r);\n"
    "    }\n"
    "  }\n"
    // Fade the shadow out over the last rings of the tile instead of dropping it on a hard line: a lamp that sits
    // close to the road lights far past its shadow cone, and the cutoff inside the pool read as the shadow being
    // cut off halfway across the street.
    "  float fade = smoothstep(0.004, 0.05, edge);\n"
    "  return mix(1.0, lit / 9.0, fade);\n"
    "}\n"
    // The depth one tile holds at this point (1 where nothing was drawn). Only for the debug view.
    "float LampShadowDepth(vec3 world, int slot)\n"
    "{\n"
    "  vec3 rel = world - uLampShadowPosA[slot].xyz;\n"
    "  vec3 v = vec3(dot(rel, uLampRightA[slot].xyz), dot(rel, uLampUpA[slot].xyz), dot(rel, uLampFwdA[slot].xyz));\n"
    "  vec2 nearFar = uLampNearFarA[slot].xy;\n"
    "  if (v.z <= nearFar.x || v.z >= nearFar.y) { return -1.0; }\n"
    "  vec2 uv = v.xy / (uLampTanA[slot].x * v.z) * 0.5 + 0.5;\n"
    "  if (uv.x < 0.004 || uv.x > 0.996 || uv.y < 0.004 || uv.y > 0.996) { return -1.0; }\n"
    "  vec2 tile = vec2(float(slot % 4), float(slot / 4));\n"
    "  return textureLod(uLampShadowMap, (tile + uv) / vec2(4.0, 4.0), 0.0).r;\n"
    "}\n"
    "// The top-down view's lamps were authored by the game's own LightSum: each light is separate, so to put a\n"
    "// lamp's shadow on its own light the shader finds the one that matches a shadow slot by its position (the\n"
    "// slot was chosen from the same frame light list), and multiplies only that light by the slot's map.\n"
    "float SceneLampShadow(vec3 world, vec3 normal, vec3 lightPos, float beam)\n"
    "{\n"
    "  if (uLampShadowTexel <= 0.0) { return 1.0; }\n"
    // The slot was chosen from the same frame light list, but the 3D light set is eased between frames while the
    // top-down LightSum keeps the game's own un-eased positions: a moving headlight can be a couple of cells behind
    // its smoothed slot, so a beam matches within two cells and a static street lamp within 0.7.
    "  float bestDist = beam > 0.5 ? 4.0 : 0.49;\n"
    "  int best = -1;\n"
    "  for (int s = 0; s < kLampShadowSlots; s++)\n"
    "  {\n"
    "    if (uLampIndexA[s] < 0) { continue; }\n"
    "    vec3 e = lightPos - uLampPosA[s].xyz;\n"
    "    float d = dot(e, e);\n"
    "    if (d < bestDist) { bestDist = d; best = s; }\n"
    "  }\n"
    "  return best >= 0 ? ShadowLampSlot(world, normal, best) : 1.0;\n"
    "}\n";

const char* CoreGlsl()
{
    return kCoreGlsl;
}

GLuint WaterSpecularMap(const GLFuncs& gl)
{
    static GLuint sTexture;
    if (sTexture)
    {
        return sTexture;
    }
    const int size = 128;
    // A tileable height field built from isotropic value noise (periodic over the page), not from directional sine
    // trains: sine harmonics lay parallel crest lines across the whole surface and read as diagonal stripes, while
    // layered noise gives closed, disordered wavelets that look like a choppy sheet instead. The derivative is the
    // ripple normal, a high-octave noise mask is the sparkle, and the low-octave field is the crest. Nothing here
    // comes from the game's art: the tile's bright pixels enter the specular value in SceneWater instead.
    const auto rand01 = [](int ix, int iy, unsigned int seed) -> double
    {
        unsigned int h = static_cast<unsigned int>(ix) * 374761393u + static_cast<unsigned int>(iy) * 668265263u +
                         seed * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        h ^= h >> 16;
        return static_cast<double>(h & 0xFFFFFFu) / static_cast<double>(0xFFFFFFu);
    };
    const auto noiseAt = [&rand01](double u, double v, int freq, unsigned int seed) -> double
    {
        const double x = u * freq, y = v * freq;
        int xi = static_cast<int>(floor(x)), yi = static_cast<int>(floor(y));
        double fx = x - xi, fy = y - yi;
        const int x0 = ((xi % freq) + freq) % freq;
        const int y0 = ((yi % freq) + freq) % freq;
        const int x1 = (x0 + 1) % freq;
        const int y1 = (y0 + 1) % freq;
        fx = fx * fx * (3.0 - 2.0 * fx);
        fy = fy * fy * (3.0 - 2.0 * fy);
        const double a = rand01(x0, y0, seed) * (1.0 - fx) + rand01(x1, y0, seed) * fx;
        const double b = rand01(x0, y1, seed) * (1.0 - fx) + rand01(x1, y1, seed) * fx;
        return (a * (1.0 - fy) + b * fy) - 0.5;
    };
    const double freqs[4] = {5.0, 11.0, 23.0, 41.0};
    const double amps[4] = {1.00, 0.55, 0.30, 0.16};
    const double ampSum = 2.01;
    std::vector<float> height(static_cast<size_t>(size) * size);
    for (int y = 0; y < size; y++)
    {
        for (int x = 0; x < size; x++)
        {
            const double u = (x + 0.5) / size;
            const double v = (y + 0.5) / size;
            double h = 0.0;
            for (int o = 0; o < 4; o++)
            {
                h += amps[o] * noiseAt(u, v, static_cast<int>(freqs[o]), 101u + static_cast<unsigned int>(o) * 37u);
            }
            height[static_cast<size_t>(y) * size + x] = static_cast<float>(h / ampSum);
        }
    }
    std::vector<unsigned char> pixels(static_cast<size_t>(size) * size * 4u);
    for (int y = 0; y < size; y++)
    {
        for (int x = 0; x < size; x++)
        {
            const int xm = (x + size - 1) % size;
            const int xp = (x + 1) % size;
            const int ym = (y + size - 1) % size;
            const int yp = (y + 1) % size;
            const float dx = (height[static_cast<size_t>(y) * size + xp] - height[static_cast<size_t>(y) * size + xm]) * 0.5f;
            const float dy = (height[static_cast<size_t>(yp) * size + x] - height[static_cast<size_t>(ym) * size + x]) * 0.5f;
            float nx = -dx * 11.0f;
            float ny = -dy * 11.0f;
            const float len = std::sqrt(nx * nx + ny * ny + 1.0f);
            nx /= len;
            ny /= len;
            const double u = (x + 0.5) / size;
            const double v = (y + 0.5) / size;
            const double body = 0.5 + 1.4 * noiseAt(u, v, 3, 9001u);
            double ridge = 0.5 + 1.8 * noiseAt(u, v, 29, 7007u);
            ridge = ridge < 0.0 ? 0.0 : (ridge > 1.0 ? 1.0 : ridge);
            ridge = ridge * ridge * (3.0 - 2.0 * ridge);
            const double spec = 0.32 + 0.45 * body + 0.55 * ridge;
            const float specClamped = static_cast<float>(spec < 0.0 ? 0.0 : (spec > 1.0 ? 1.0 : spec));
            const float h = height[static_cast<size_t>(y) * size + x];
            const float crest = 0.5f + h * 1.1f;
            unsigned char* p = &pixels[(static_cast<size_t>(y) * size + x) * 4u];
            p[0] = static_cast<unsigned char>((nx * 0.5f + 0.5f) * 255.0f + 0.5f);
            p[1] = static_cast<unsigned char>((ny * 0.5f + 0.5f) * 255.0f + 0.5f);
            p[2] = static_cast<unsigned char>(specClamped * 255.0f + 0.5f);
            p[3] = static_cast<unsigned char>((crest < 0.0f ? 0.0f : (crest > 1.0f ? 1.0f : crest)) * 255.0f + 0.5f);
        }
    }
    gl.glGenTextures(1, &sTexture);
    gl.glBindTexture(GL_TEXTURE_2D, sTexture);
    gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, &pixels[0]);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.glGenerateMipmap(GL_TEXTURE_2D);
    return sTexture;
}

namespace
{
// The shadow kernel's radius (2 -> 5x5 taps, 1 -> 3x3) and whether the clouds throw their shadow on the ground: the
// device's defaults live here so both views compile the same core (the same shadow must have the same edge in the
// top-down view and the 3D view). Phones take the 3x3 kernel and no cloud shadow (turn 277); REG2_3D_PCF and
// REG2_3D_CLOUDSHADOW override either.
int PcfRadius()
{
    static const int sRadius = [] {
        int radius = 2;
#if defined(__ANDROID__)
        radius = 1;
#endif
        const char* pSwitch = getenv("REG2_3D_PCF");
        if (pSwitch && *pSwitch)
        {
            radius = atoi(pSwitch);
        }
        return radius < 1 ? 1 : (radius > 3 ? 3 : radius);
    }();
    return sRadius;
}

int CloudShadowOn()
{
    static const int sOn = [] {
        int on = 1;
#if defined(__ANDROID__)
        on = 0;
#endif
        const char* pSwitch = getenv("REG2_3D_CLOUDSHADOW");
        if (pSwitch && *pSwitch)
        {
            on = atoi(pSwitch) ? 1 : 0;
        }
        return on;
    }();
    return sOn;
}

void ReplaceAll(std::string& text, const char* pMarker, const std::string& value)
{
    const std::string marker(pMarker);
    for (size_t at = text.find(marker); at != std::string::npos; at = text.find(marker, at + value.size()))
    {
        text.replace(at, marker.size(), value);
    }
}
} // namespace

std::string WithCore(const std::string& body)
{
    const size_t at = body.find("SCENE_CORE");
    if (at == std::string::npos)
    {
        return body;
    }
    // The core with this device's kernel radius and cloud switch: built once, the values are fixed for the run.
    static const std::string sCore = [] {
        std::string core(kCoreGlsl);
        ReplaceAll(core, "REG2_PCF_RADIUS", std::to_string(PcfRadius()));
        ReplaceAll(core, "REG2_CLOUD_SHADOW", std::to_string(CloudShadowOn()));
        return core;
    }();
    std::string out(body);
    out.replace(at, strlen("SCENE_CORE"), sCore);
    return out;
}
} // namespace PortScene
