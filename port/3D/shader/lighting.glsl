// The shared core (port/renderer/scene_shader.cpp): uEye, uSunDir, uSunColour, uAmbientLight, uSkyColour,
// uFogDensity and the surface lighting itself — the same functions the top-down view's scene shader includes.
// The sun's box, its shadow map and its shape (ShadowCoord, SceneShadow, SceneSunTerm, uShadeLo, uModern) are
// the shared core's now: the top-down view samples the same map with the same functions.
// The frame's moving lights: the level's lamps and the game's light effects, the same list the top-down view adds
// up (LightSum in gl_renderer.cpp). The 3D view keeps the strongest candidates around the character (256 on a
// desktop): at 128 a busy night street cut off lamps about twenty cells away, so their pools popped in as the
// player walked. How many this program holds is the count PortPass3D::DynLightCount() chose for the driver and
// substituted for REG2_DYN_LIGHT_COUNT below (pass3d.cpp, LightingGlsl).
#define kMaxDynLights REG2_DYN_LIGHT_COUNT
// The grouping the CPU side fills (pass3d.hpp kDynLightGroup / kDynGroups): 16 lights per bounding sphere.
#define kDynLightGroup 16
#define kDynGroups (kMaxDynLights / kDynLightGroup)
// A single group (a phone's 16 lights) is quicker read one by one.
#if REG2_DYN_LIGHT_COUNT > 16
#define REG2_LIGHT_SLABS 1
#define kDynSlabs 64
#define kDynSlabRows ((kMaxDynLights + 127) / 128)
#endif
// The arrays are a std140 uniform block, not plain uniforms. As plain uniforms 256 lights were 1024 fragment
// uniform vectors on their own (three vec4 per light plus its shadow-slot row), and a GLES 3.0 fragment stage may
// report as few as 224 for everything: the world and model programs failed to link on the phone, which is why the
// 3D view drew nothing there while the top-down view (a block already) kept working. A block is sized by
// GL_MAX_UNIFORM_BLOCK_SIZE instead, and one glBufferData replaces the thousand glUniform calls of a pass.
//
// std140, in this order (UploadDynLights in pass3d.cpp writes exactly these offsets, 16 bytes an element):
//   vec4 uDynPosRange[kMaxDynLights]    xyz the light, w its reach in cells
//   vec4 uDynColourCeil[kMaxDynLights]  rgb the light, w the height it stops at
//   vec4 uDynDir[kMaxDynLights]         xy a beam's direction, z its half width, w 1 for a beam
//   int  uDynShadowSlot[kMaxDynLights]  the lamp shadow slot that shadows this light, or -1
//   vec4 uDynGroup[kDynGroups]          one bounding sphere (xyz centre, w radius) per 16 lights
//   int  uDynCount                      how many of the arrays are filled this frame
//   vec4 uDynSlabMap                    xy where the slabs begin, zw slabs a cell (BuildDynLightSlabs in pass3d.cpp)
//   uvec4 uDynSlabs[]                   the lights that reach into each strip of the map, a bit a light: the strips
//                                       across x, then those across y, kDynSlabRows to a strip
#ifndef REG2_DYN_BLOCK_LAYOUT
#define REG2_DYN_BLOCK_LAYOUT layout(std140)
#endif
REG2_DYN_BLOCK_LAYOUT uniform DynLights {
  vec4 uDynPosRange[kMaxDynLights];
  vec4 uDynColourCeil[kMaxDynLights];
  vec4 uDynDir[kMaxDynLights];
  int uDynShadowSlot[kMaxDynLights];
  vec4 uDynGroup[kDynGroups];
  int uDynCount;
#ifdef REG2_LIGHT_SLABS
  vec4 uDynSlabMap;
  uvec4 uDynSlabs[2 * kDynSlabs * kDynSlabRows];
#endif
};
#ifdef REG2_LIGHT_SLABS
// Turn 1027: the lights that can reach a point, 32 to a word: those of its strip across x that are in its strip
// across y as well. The sixteen spheres of the groups each cover a street; most of their lights reached nothing here.
ivec2 LightSlabs(vec3 world)
{
  ivec2 at = ivec2(clamp((world.xy - uDynSlabMap.xy) * uDynSlabMap.zw, vec2(0.0), vec2(float(kDynSlabs) - 0.5)));
  return ivec2(at.x, at.y + kDynSlabs) * kDynSlabRows;
}
uint LightWord(ivec2 slabs, int word)
{
  int row = word >> 2, column = word & 3;
  return uDynSlabs[slabs.x + row][column] & uDynSlabs[slabs.y + row][column];
}
// The number of the lowest bit set: the exponent of that bit as a float (findLSB is not in GLSL ES 3.00).
int LowestBit(uint bits) { return int(floatBitsToUint(float(bits & (~bits + 1u))) >> 23) - 127; }
#endif
// The original's own arithmetic: art times the level's ambient plus the lights that reach the pixel (LightSum in
// gl_renderer.cpp), in the colours the art is drawn in. On top of it, what the top-down view has not got: the sun
// shapes that light and a specular lobe for paint, glass, chrome and water.
//
// The shape is measured against a flat, sunlit surface, not against the sun's own incidence: 1.0 there, so the
// 3D view draws a road or a roof exactly as bright as the top-down view draws the same tile at any hour (with the
// sun at 0.1 the old ndl put the whole level at half the top-down brightness). A face turned from the sun and a
// shadow both fall to uShadeLo; a wall facing a low sun goes a little above 1.
#ifndef REG2_VK_UNIFORMS
// The baked ambient occlusion volumes the top-down scene shader samples (GLRenderer::SetOcclusion: the four wall
// facings in RGBA and up in R, on a grid of half blocks), their grid and the strength — 0 when AO is off.
uniform sampler3D uAoSides;
uniform sampler3D uAoUp;
uniform vec3 uAoGrid;
uniform float uAo;
// The game's per-face tile shade (MapRenderer::set_shading_lev): the top-down view multiplies every tile's art by
// it, so the 3D world does too. The eight distinct values set_shading_lev produces, live: 0 mColourT1 (-x face),
// 1 mRightColour (+x), 2 mColourT2 (+y), 3 mColourT3 (-y), 4 mDcolour (lid), 5 mDiagUpRightColour, 6 mSlopeSouthColour,
// 7 mSlopeEastColour.
uniform vec4 uFaceShadeA;
uniform vec4 uFaceShadeB;
#endif

// Turn 295/299: the shade the top-down view gives a tile face. The code comes from the vertex (aShade, the face's
// shade as the game's own draw call gave it: the captured face colour of MapRenderer, so a diagonal wall or a slope
// carries its own colour; or an index into the live group table — -(index + 1) — so a script that changes the shading
// level moves the 3D faces with the top-down ones). >= 0 is a raw shade (1 = unshaded, the ground and the roofs).
// Turn 651: with MODERN LIGHTING on the lid and the sloped faces are drawn unshaded — the sun, its shadow and the
// ambient light shade them, so a sloped road is no darker than the flat one beside it and the tiles the map paints
// shaded under an elevated connector do not read as its shadow. Vertical faces keep the original's wall shading;
// classic lighting keeps every baked face colour. Turn 772: only a face turned UP is the top-down view's lid and
// skips its face colour; a face turned down is a ceiling the map never draws (the fill carries the shade of the
// brick wall its tile came from), and drawing it unshaded hung a full-brightness slab over dark walls.
float SceneFaceShade(float code, vec3 normal)
{
  // Turn 831: with the shaders on (MODERN lighting) the 3D view uses none of the original's baked tile lighting —
  // not the map's lid light levels and not the per-face wall shading `set_shading_lev` gave the walls — so every
  // face is unshaded and the sun, the moon, our own ambient and the lamps (with the level's own colours and
  // brightness) shape it. Classic lighting keeps every baked face colour, as the original draws it.
  if (uModern > 0.5) { return 1.0; }
  if (code >= 0.0) { return code; }
  int idx = int(-code + 0.5) - 1;
  if (idx < 0 || idx > 7) { return 1.0; }
  vec4 g = idx < 4 ? uFaceShadeA : uFaceShadeB;
  int c = idx & 3;
  return c == 0 ? g.x : (c == 1 ? g.y : (c == 2 ? g.z : g.w));
}

#if defined(REG2_GL_WORLD) || defined(REG2_VK_AO)
// How far a lamp's angle goes by the flat face under the relief; less on a step, whose faces are real ones.
float gFacetLean = 1.1;
#endif

// The ambient occlusion at a surface, the top-down view's own lookup (FaceOcclusion / Occlusion in
// port/renderer/gl_renderer.cpp) driven by the 3D surface normal instead of the triangle's axis: the same half-block
// grid, the same weights over the axis facings, the same strength — so a wall gets the same darkening in the 3D view
// as in the top-down one. 1.0 (no AO) in the classic mode and wherever no volume is bound.
// Compiled wherever the AO volumes are declared: the GL programs (the uniform declarations above) and the Vulkan
// world program (bindings 9/10, REG2_VK_AO in vulkan3d/world.frag.glsl). The Vulkan model and sprite programs do
// not call it — they shade with ao = 1.
#if !defined(REG2_VK_UNIFORMS) || defined(REG2_VK_AO)
// The volumes end at the map's border: past it the clamped lookup drew the last cell's shade over the sea to the horizon.
bool InOcclusionVolume(vec3 world)
{
  vec2 onMap = world.xy * 2.0 / uAoGrid.xy;
  return uAo > 0.0 && onMap == clamp(onMap, 0.0, 1.0);
}

float SceneOcclusion(vec3 normal, vec3 world)
{
#if defined(REG2_LOW)
  return 1.0;
#else
  if (!InOcclusionVolume(world)) { return 1.0; }
  vec3 n = normalize(normal);
  if (dot(n, uEye - world) < 0.0) { n = -n; }
  vec3 a = abs(n);
  vec3 w = a * a;
  w *= w;
  w *= w;
  float ws = w.x + w.y + w.z;
  if (ws < 1e-6) { return 1.0; }
  w /= ws;
  vec3 p = (floor(world * 64.0) + 0.5) / 64.0;
  float occ = 0.0;
  // Turn 772: the up volume is sampled for a face turned down as well — the solid mass above a ceiling is what
  // occludes it, and skipping the lookup left every ceiling in an enclosed storey as unoccluded as an open field.
  if (w.z > 0.01)
  {
    occ += w.z * textureLod(uAoUp, (vec3(p.xy, world.z) * 2.0 + 0.5) / uAoGrid, 0.0).r;
  }
  if (w.x > 0.01)
  {
    vec4 s = textureLod(uAoSides, (vec3(world.x, p.yz) * 2.0 + 0.5) / uAoGrid, 0.0);
    occ += w.x * (n.x > 0.0 ? s.r : s.g);
  }
  if (w.y > 0.01)
  {
    vec4 s = textureLod(uAoSides, (vec3(p.x, world.y, p.z) * 2.0 + 0.5) / uAoGrid, 0.0);
    occ += w.y * (n.y > 0.0 ? s.b : s.a);
  }
  return 1.0 - uAo * occ;
#endif
}

// Turn 549: the baked sky visibility at a point — the AO up volume's G channel, the share of the cosine-weighted
// upper hemisphere open to the sky there (SkyOpen in the AO bake shader: 1 in the open, about half in a narrow
// street, 0 under a deck). 1.0 with no volume (AO off, classic preset). Sampled without the cell snap so the
// trilinear volume gives a smooth gradient over a street and a wall.
float SceneSkyVisibility(vec3 world)
{
#if defined(REG2_LOW)
  return 1.0;
#else
  if (!InOcclusionVolume(world)) { return 1.0; }
  return clamp(textureLod(uAoUp, (world * 2.0 + 0.5) / uAoGrid, 0.0).g, 0.0, 1.0);
#endif
}
#endif

// 0 for a surface whose colour is the sky's own light already: the reflection in the water, lit by the sky once more,
// was white by day and glowed at night (Vulkan only, as the sky's light on a surface is).
float gSkyLit = 1.0;

// Whether the sun reaches the fragment (Shade leaves it here): a clear coat mirrors no sun in the shade.
float gSunReach = 1.0;
// How much of what a cast shadow takes a surface keeps (a car's body: models.frag.glsl). 0: the tiles' own shadow.
float gShadeEase = 0.0;

// Turn 1015: a varnished surface (models.frag.glsl: a car's lacquer, chrome, glass) asks for the lamps' own mirror
// images: it sets gCoat and the mirrored view direction and finds the images in gCoatLamps. gLampLight is the lamps'
// light at the fragment, which the street in its reflection is lit by; gModelSky how much of the sky it stands under.
float gCoat = 0.0;
vec3 gCoatDir = vec3(0.0, 0.0, 1.0);
vec3 gCoatLamps = vec3(0.0);
vec3 gLampLight = vec3(0.0);
float gModelSky = 0.85;
// What the lit street round a body sends back up at its sides: a share of what a face turned from the lamp goes without.
float gStreetFill = 0.0;
// Turn 1033: how much of a car's headlights gets here: little into a closed cabin, past the seats and the posts.
float gHeadlampShare = 1.0;
#ifdef REG2_PATH_LIT
// Turn 1011: PATH TRACING. The surface leaves its colour and its normal for the traced light (vulkan3d/trace_rt.comp.glsl)
// and draws only what is not the light on it: the glints, what shines by itself, the fog.
vec3 gPathArt = vec3(0.0), gPathN = vec3(0.0, 0.0, 1.0);
float gPathKeep = 1.0;   // the share of the lit surface left under a coat or a glow
float gPathMirror = 0.0; // how much of a traced reflection lies on it
float gPathNook = 1.0;   // the occlusion of the tile's own relief, too fine for the rays
#endif

// Turn 1140: what the surface mirrors (the sun's, the lamps' and the sky's glints), summed as light. Shade lays it on the
// colour itself, unless the caller asks to do so later (gHoldGlint: a pedestrian, whose own light comes in between).
vec3 gGlint = vec3(0.0);
// How much the normal turns within the pixel, squared (the fragment programs set it: a vertex stage has no derivatives). It
// widens the lobe by as much: a glint finer than a pixel would sparkle.
float gNormalTurn = 0.0;
bool gHoldGlint = false;
// Turn 1205: one light for the map, the cars and the people. What Shade lit this surface with, for a person's own light
// (models.frag.glsl): the sky and the ground as they light a face turned to them with the sun away, and the sun on a level street.
vec3 gLightSky = vec3(0.65), gLightGround = vec3(0.45), gLightSun = vec3(0.70);
// Turn 1145: smoke, spray and dust (models_sprite.frag.glsl) have no side turned to the eye: they take the light from all round.
// With a normal that turns to the eye a jet of water was four times as bright below the horizon as above it, cut by a line.
bool gCloudLit = false;
// Light over light: a glint shows on a dark coat and is lost on a white wall, as the eye has it.
vec3 SceneAddGlint(vec3 colour, vec3 glint)
{
  return sqrt(colour * colour + glint);
}

// Turn 540: `shadowWorld` is the point the sun's and the lamps' shadow maps are queried at. It is `world` for
// every surface; the top-down 3D view's sprite cards pass their own point lifted to the roof of the shadow-only
// model they lie under (uSpriteSunLift), so a car or a body does not shade its own picture.
// Turn 559: `plain` keeps a surface to the classic 2D renderer's own lighting — the art times the level's flat
// ambient and the moving lights — with none of the 3D view's sun shape, shadow, GI, AO, sun tint or specular.
// Turn 570: only the A/B switch REG2_3D_SPRITEPLAIN=1 uses it for the top-down sprite cards; normally they take
// the full Shade like the world and the 3D models.
vec3 Shade(vec3 art, vec3 normal, vec3 world, vec3 shadowWorld, vec3 specular, float shininess, float ao,
           float shade, float plain)
{
  vec3 n = normalize(normal);
// Facing the eye, not gl_FrontFacing: the world's triangles carry a winding-derived normal whose sign is whatever
// the block capture produced (world3d.cpp), and this camera's basis is mirrored on purpose (right = up x fwd, see
// BuildCamera), so gl_FrontFacing says the opposite of "towards the camera" in the 3D view — it turned every
// normal away from the eye, which made ndl 0 on every surface and the whole level uShadeLo dark (measured: the
// 3D view drew 0.45 of the top-down brightness, at any hour, with no sun on any face).
  if (!gCloudLit && dot(n, uEye - world) < 0.0) { n = -n; }
// Turn 293: the level's ambient flat, the very number the top-down scene shader lights a tile with (uAmbientLight,
// times the AO below) — the base picture of the 3D view is the top-down one 1:1. Everything the top-down view has
// not got — the sun's shape, the sun's and the lamps' specular — is added on top of this base, in the shaders.
// Turn 329: global ambient illumination, added (never subtracted, so the flat base stays) — a sky/ground hemisphere
// on top of the flat ambient: an up-facing surface takes the sky colour, a wall or an underside the ground bounce.
// uAmbientHemi is 0 in full day (the by-day parity with the top-down view is the flat number alone) and rises at
// dusk/night; the AO below scales the sum, so the corners of the hemisphere stay dark.
// Turn 371: the hemisphere is Vulkan-only (REG2_VK_UNIFORMS); OPENGL keeps the turn-293 flat ambient on every face,
// the very number the top-down shader lights a tile with, so the two views and the two back-ends are independent.
// Turn 549: physical ambient global illumination. The ambient is no longer the flat level number plus a night-only
// hemisphere: it is the sky's irradiance on the upper hemisphere (cool by day, warm while the sun is low, moonlit
// blue at night) and the light the sunlit ground bounces back from the lower hemisphere (warm, gone at night),
// each weighted by the surface's own cosine to that hemisphere (0.5 + 0.5 n.z for the sky, the rest for the
// ground) and the sky by its baked visibility — a roof or an open street takes the sky whole, a wall half of it
// plus the street's bounce, an underside the bounce alone, and a yard or a passage under a deck far less sky.
// `uAmbientSky`/`uAmbientGround` are those two irradiances relative to the level's flat ambient (`uAmbientLight`
// scales them with the hour and the level's own night ambient) and `uAmbientHemi` is the GI weight (the switch
// `REG2_3D_AMBIENTHEMI`: 0 returns the flat ambient of turns 293/363). Turn 767: the GL 3D programs take the same
// hemisphere through uVkLook (REG2_3D_GLVK), so the two back-ends' shade now agrees.
#if defined(REG2_VK_UNIFORMS) || defined(REG2_GL_VKLOOK)
  float skyUp = 0.5 + 0.5 * n.z;
#if defined(REG2_VK_AO) || defined(REG2_GL_WORLD)
// Sampled three quarters of a cell off the surface along its normal (the facet's own: a bent one leads back into
// the wall): the baked volume marks a building's inside solid (sky visibility 0 there), and a wall's own surface
// sits on that boundary — the open-air value is the one the wall can actually see.
  float skyVis = SceneSkyVisibility(world + gFacetNormal * (dot(gFacetNormal, uEye - world) < 0.0 ? -0.75 : 0.75));
#else
  float skyVis = gModelSky;
#endif
// A vertical face leans towards the street's bounce near its foot and towards the open sky higher up — the
// canyon above it widens with height, which the local sky visibility follows — instead of taking the same 50/50
// mix at every height. A roof (skyUp 1) and an underside (skyUp 0) are already decided by the normal.
  float wallMix = 1.0 - abs(n.z);
  float skyShare = clamp(skyUp + (skyVis - 0.5) * 0.7 * wallMix, 0.0, 1.0);
  float groundShare = 1.0 - skyShare;
  vec3 gi = uAmbientSky * (skyShare * skyVis) + uAmbientGround * groundShare;
// The classic lighting mode (uModern 0) keeps the original flat ambient, as the hemisphere did.
  // Turn 1140: the sky is brighter round the sun, so a wall and a body in the shade still have a side; and what a relief
  // turns away from the open street sees less of it, or its shape is gone wherever the sun does not reach.
  float sunSide = dot(n.xy, uSunDir.xy) * uSunStrength * (1.0 - uNight);
  gi *= 1.0 + 0.34 * sunSide;
#if defined(REG2_VK_AO) || defined(REG2_GL_WORLD)
  gi *= 1.0 - 0.60 * clamp(1.0 - abs(dot(n, gFacetNormal)), 0.0, 1.0);
#endif
  vec3 ambient = uAmbientLight * mix(vec3(1.0), gi, uAmbientHemi * uModern * gSkyLit * (1.0 - plain) * uVkLook);
#else
  vec3 ambient = uAmbientLight;
#endif
  // Turn 1015: classic lighting is the original's sum and nothing else: no bounce, no lamp shadow, no glint, no shoulder.
  float extras = uVkLook * uModern;
  vec3 lamps = vec3(0.0);
  // Turn 1005: with the shaders on the lights are summed as light, not as screen colours: squared (the display's curve,
  // near enough), added, and the root taken at the end. Two lamps over one spot no longer add up to a white patch, and
  // a lamp's edge runs out softly. Classic lighting sums the way the original does.
  bool linear = uModern > 0.5 && plain < 0.5;
  vec3 lampN = n;
#if defined(REG2_GL_WORLD) || defined(REG2_VK_AO)
  // A tile's relief is guessed from its picture: a lamp a cell away, low over the ground, made hills of it.
  lampN = normalize(n + gFacetLean * (dot(gFacetNormal, uEye - world) < 0.0 ? -gFacetNormal : gFacetNormal));
#endif
  // Turn 359: the lights' single bounce — what a light sends out comes back scattered off the surfaces it lights, so
  // the lamps (and the sun, below) fill the scene beyond their own direct contribution. kLampBounce is the share of
  // a lamp's own unshadowed light that returns as diffuse fill (a wall beside a street lamp catches its glow); the
  // part a lamp's shadow map blocked (kLampShadowFill) comes back from the lit surroundings instead of leaving the
  // shadow black. No glint is added for it — it is diffuse only.
  // The vulkan3d programs (REG2_VK_UNIFORMS) and, since turn 764, the GL 3D programs (uVkLook, REG2_3D_GLVK) take
  // the bounce; the GL top-down keeps the flat ambient + direct lights it had (turn 363).
  vec3 lampIndirect = vec3(0.0);
#if defined(REG2_VK_UNIFORMS) || defined(REG2_GL_VKLOOK)
  const float kLampBounce = 0.10;
  float kLampShadowFill = linear ? 0.20 : 0.30; // turn 1007: 0.30 read as light coming through the house
  // Turn 657: the sun's own bounce a little stronger (0.18 -> 0.26) — a shadowed face next to a sunlit one read
  // as a cut-out, the fill is what makes the shadow sit in the picture.
  const float kSunBounce = 0.26;
#endif
  // The moving lights, with the very falloff, ceiling and beam the top-down renderer gives them (LightSum in
  // gl_renderer.cpp): the same numbers, so a lamp lights a street the same way in both views.
  vec3 spots = vec3(0.0);
// The lights' own specular lobe (wet road under a street lamp, chrome and paint at night): a Blinn-Phong
// half vector per light against the view, tinted after the loop by the material's own specular map, so a
// matte tile stays matte and a lamp only glints where the art says the surface is shiny.
  vec3 viewDir = normalize(uEye - world);
  vec3 lampSpec = vec3(0.0);
  float fogBlur = SceneFogBlur();
  float alpha = SceneAlpha(shininess);
  alpha = sqrt(min(alpha * alpha + min(0.8 * gNormalTurn, 0.20), 1.0));
#if defined(REG2_LOW)
  float shadowTexelOn = 0.0;
#else
  float shadowTexelOn = uLampShadowTexel > 0.0 && uModern > 0.5 ? 1.0 : 0.0;
#endif
  int lightCount = uDynCount < kMaxDynLights ? uDynCount : kMaxDynLights;
  int groupCount = (lightCount + kDynLightGroup - 1) / kDynLightGroup;
#if defined(REG2_RELIEF_RAYS)
  int reliefRays = 3;
#endif
#ifdef REG2_LIGHT_SLABS
  ivec2 lightSlabs = LightSlabs(world);
  for (int word = 0; word * 32 < lightCount; word++)
  {
    uint lightBits = LightWord(lightSlabs, word);
    while (lightBits != 0u)
    {
      int i = word * 32 + LowestBit(lightBits);
      lightBits &= lightBits - 1u;
#else
  for (int g = 0; g < groupCount; g++)
  {
// The group's bounding sphere first: the set is sorted spatially (SetDynamicLights in pass3d.cpp), so most
// groups are nowhere near the pixel and cost one dot product instead of sixteen light tests.
    vec4 groupBounds = uDynGroup[g];
    vec3 toGroup = world - groupBounds.xyz;
    if (dot(toGroup, toGroup) > groupBounds.w * groupBounds.w) { continue; }
    int first = g * kDynLightGroup;
    int last = first + kDynLightGroup < lightCount ? first + kDynLightGroup : lightCount;
    for (int i = first; i < last; i++)
    {
#endif
// The reach test, reading only the light's position and radius: a pixel is out of reach of most of the lights,
// and fetching their colour, ceiling, beam and shadow slot (or calling the contribution with its sqrt and
// ceiling test) only to get a zero back was the per-pixel cost of every night frame.
      vec4 posRange = uDynPosRange[i];
      vec3 toLamp = posRange.xyz - world;
      float r = max(posRange.w, 1e-6);
      float len2 = dot(toLamp, toLamp);
      if (len2 > r * r) { continue; }
// The lamp itself is SceneLightContribution in the shared core — the same function the top-down scene shader
// calls, so a street lamp lights the street identically in both views.
      vec4 colourCeil = uDynColourCeil[i];
      vec4 beamDir = uDynDir[i];
      float haze = 0.0;
      vec3 lampRaw = SceneLightContribution(world, posRange.xyz, posRange.w, colourCeil.rgb, colourCeil.w, beamDir,
                                            0.0, haze);
      bool headlamps = beamDir.w > 1.5;
      float facing = !linear ? 1.0 : headlamps ? SceneHeadlampFacing(lampN, toLamp) : SceneLampFacing(lampN, toLamp);
      if (gCloudLit) { facing = 0.62; }
      if (headlamps) { lampRaw *= gHeadlampShare; }
      else { facing += gStreetFill * max(1.0 - facing, 0.0); }
      // Turn 1162: in fog the light arrives from the lit air round the lamp, too: on every side of a thing, and into its shadow.
      facing = mix(facing, max(facing * 0.75, 0.50), fogBlur);
      vec3 lamp = lampRaw * facing;
// Every light that has a slot this frame (up to kLampShadowSlots nearby lamps) shadows its own pool: a body standing in one
// keeps its own shadow, and the next lamp down the street does not wait to be the chosen one. The slot is
// already resolved per light index by UploadLight, so there is no loop over the slot table here.
#if !defined(REG2_LOW)
      // Turn 1151: a face turned from the lamp, or at the end of its reach, has nothing for the shadow to take away.
      if (shadowTexelOn > 0.5 && max(lamp.r, max(lamp.g, lamp.b)) > 0.003)
      {
        int shadowSlot = uDynShadowSlot[i];
        if (shadowSlot >= 0)
        {
// Turn 452: a strongly coloured lamp keeps more of its light through its own shadow (a saturated neon or sodium
// lamp reads as a shade of its own colour, not a black cut-out); white lamps keep the turn-387 strength.
          vec3 lc = colourCeil.rgb;
          float cmax = max(max(lc.r, lc.g), lc.b);
          float cmin = min(min(lc.r, lc.g), lc.b);
          float sat = cmax > 1e-4 ? (cmax - cmin) / cmax : 0.0;
          lamp *= ShadowLampSlot(shadowWorld, n, shadowSlot, (headlamps ? 0.96 : kLampShadowStrength * (1.0 - 0.22 * sat)) *
                                                                      (1.0 - 0.70 * fogBlur));
        }
      }
#endif
#if defined(REG2_RELIEF_RAYS)
      // The strongest few: a row of lamps must not cost a walk through the relief each.
      if (linear && reliefRays > 0 && max(lamp.r, max(lamp.g, lamp.b)) > 0.05)
      {
        reliefRays--;
        lamp *= SceneReliefShadow(toLamp + vec3(0.0, 0.0, 0.5));
      }
#endif
// Turn 359: the light's single bounce (see kLampBounce/kLampShadowFill above): a share of the unshadowed lamp as
// diffuse fill, plus a share of the part this lamp's shadow map blocked, returning off the lit surroundings.
#if defined(REG2_VK_UNIFORMS) || defined(REG2_GL_VKLOOK)
      lampIndirect += (lampRaw * kLampBounce + (lampRaw * facing - lamp) * kLampShadowFill) * extras;
#endif
      vec3 lampSum = linear ? lamp * lamp : lamp;
      if (beamDir.w > 0.0) { spots += lampSum; }
      else { lamps += lampSum; }
#if !defined(REG2_LOW)
      if (uModern > 0.5 && lampRaw.r + lampRaw.g + lampRaw.b > 0.002)
      {
        if (gCoat > 0.5 && len2 > 1e-4)
        {
          float image = max(dot(gCoatDir, toLamp * inversesqrt(len2)), 0.0);
          gCoatLamps += sqrt(max(lamp, vec3(0.0))) * (pow(image, 700.0) * 1.30 + pow(image, 48.0) * 0.10);
        }
        if (len2 > 1e-4 && max(lamp.r, max(lamp.g, lamp.b)) > 0.003)
        {
          // A lantern is half a cell wide to a surface close by: its image is as much wider.
          float near = clamp(alpha + 0.05 / sqrt(len2 + 0.05), 0.0, 1.0);
          lampSpec += lamp * lamp * SceneGlint(n, viewDir, toLamp * inversesqrt(len2), specular, near);
        }
      }
#endif
    }
  }
  // The beams together add no more than this (kSpotCap in gbh_api.cpp): a row of cars must not light a junction.
  lamps += min(spots, vec3(linear ? 0.75 : 0.6));
  gLampLight = linear ? sqrt(max(lamps * 1.55, vec3(0.0))) : lamps;
  // Ambient occlusion with the top-down scene shader's own weights: the ambient takes all of it, the moving lights a
  // quarter (kAoOfLights in gbh_api.cpp), the sun none.
// The top-down view's own face shade (SceneFaceShade), applied as that shader applies it: the ambient takes it in
// daylight and not at night (unlitAmbient = 1 - uNight, the game's light scale), the lamps take it squared.
    vec3 ambientTerm = ambient * ao * mix(shade, 1.0, uNight);
    vec3 lampTerm = (lamps + lampIndirect) * mix(1.0, ao, 0.25) * shade * shade;
// (lampIndirect is zero in the GL programs — the #ifdef above leaves the sum to the direct lamps.)
// The sun's shape on this surface, and the shadow that goes with it (SceneSunTerm in the shared core): 1.0 on a
// flat lit face, uShadeLo in shadow, 1.0 everywhere in the classic mode.
  float ndl = 0.0;
  float shadow = 1.0;
  float shape = 1.0;
#if !defined(REG2_LOW)
  if (plain < 0.5) { shape = SceneSunTerm(n, shadowWorld, ndl, shadow); }
  if (shape < 1.0) { shape = mix(shape, 1.0, gShadeEase * (1.0 - shadow)); }
  gSunReach = shadow;
#endif
  // Turn 387: a shadow weighs only the light it blocks. The sun/moon's shape is the directional (sky) term's own
  // modulation — it darkens `ambientTerm` alone; each lamp's shadow (ShadowLampSlot in the loop above) already
  // removes a share of that lamp's term only. So a moon shadow reads where the moon/sky is the light (a building
  // outside the lamp pools) and fades where a street lamp fills the spot in by its share, and every lamp casts its
  // own shadow from its own place instead of one direction for everything.
// Turn 359: the sun's single bounce. Whatever the sun is blocked from (shadow < 1) comes back scattered off the
// sunlit ground and walls as warm fill, weighted towards walls (hemiUp: a roof sees the sky, which the hemisphere
// already carries; a wall sees the ground, which the sun lights). It is scaled by the sun's own strength and
// elevation, so there is no sun bounce at night and none in the classic mode (uModern 0 -> shape 1, shadow 1), and by
// no more than the surface faces the sun: only that much was blocked (SceneSunTerm asks no shadow where it is 0).
  vec3 sunBounce = vec3(0.0);
#if defined(REG2_VK_UNIFORMS) || defined(REG2_GL_VKLOOK)
  sunBounce = vec3(max(uSunStrength, 0.0) * clamp(uSunDir.z, 0.0, ndl) * (1.0 - shadow) * (1.0 - 0.6 * clamp(n.z, 0.0, 1.0)) *
                   kSunBounce * uModern * (1.0 - plain) * uVkLook);
#endif
  vec3 colour;
  if (linear)
  {
    // The sun's or the moon's tint belongs to its own light, not to the lamps'.
#if defined(REG2_LOW)
    vec3 skyLight = (ambientTerm * shape + sunBounce) * uSunColour;
#else
    // Turn 1205: the sky and the sun are two lights, added as light, as a renderer does it. The sky comes from all round, and only
    // it is lost in a corner or a narrow street; the sun is as strong in every street, and falls on a wall by its angle. Before, the
    // sun was a share of the sky's light: a sunlit spot between tall houses was dull, and a wall square to the sun no brighter
    // than the road. `kept` is what a street keeps when the sun leaves it.
    float kept = 1.0 - (1.0 - mix(uShadeLo, 1.0, 0.10)) * uSunStrength;
    kept = mix(kept, 1.0, gShadeEase * (1.0 - shadow));
    vec3 level = vec3(1.0);
#if defined(REG2_VK_UNIFORMS) || defined(REG2_GL_VKLOOK)
    level = mix(vec3(1.0), uAmbientSky, 0.5 * clamp(uAmbientHemi * uVkLook, 0.0, 1.0));
    gLightSky = uAmbientSky * kept;
    gLightGround = uAmbientGround * kept;
#endif
    gLightSun = level * level * (1.0 - kept * kept);
    vec3 skyPart = ambientTerm * kept;
    vec3 sunPart = uAmbientLight * uAmbientLight * gLightSun * (min(ndl / max(uSunDir.z, 0.02), 1.35) * shadow);
    vec3 skyLight = (sqrt(skyPart * skyPart + sunPart) + sunBounce * 0.6) * uSunColour;
#endif
    // Turn 1137: what the sun is kept from is lit by the sky alone, and is the bluer for it; most when the sun is low and
    // warm, not at all under the moon.
    float skyOnly = (1.0 - shadow) * min(ndl / max(uSunDir.z, 0.02), 1.0) * uSunStrength * (1.0 - uNight) * (1.0 - plain);
    skyLight *= mix(vec3(1.0), vec3(0.90, 0.99, 1.15), skyOnly * clamp(1.75 - uSunDir.z * 1.3, 0.0, 1.0));
    float lampAo = mix(1.0, ao, 0.25) * shade * shade;
    colour = art * sqrt(skyLight * skyLight + (lamps * 1.55 + lampIndirect * lampIndirect) * (lampAo * lampAo));
  }
  else
  {
    colour = art * (ambientTerm * shape + lampTerm + sunBounce) * mix(vec3(1.0), uSunColour, 1.0 - plain);
  }
#ifdef REG2_PATH_LIT
  if (gSkyLit > 0.5)
  {
    gPathArt = art * gPathNook;
    gPathN = n;
    colour = vec3(0.0);
  }
#endif
#if !defined(REG2_LOW)
  // Turn 1140: the glints are light like the rest: the sun as strong as it lies on the street, the lamps as they lie on the
  // spot, the sky by the Fresnel of a rough surface. What stands under a deck or in a corner has no sky to mirror.
  if (plain < 0.5 && uModern > 0.5)
  {
    vec3 sunLight = uAmbientLight * uSunColour;
    // Grass, brick and rough paving are deeper than any lobe: they hide most of what they mirror in themselves.
    float open = mix(1.0, 0.20, smoothstep(0.14, 0.36, alpha));
    gGlint = SceneGlint(n, viewDir, uSunDir, specular, alpha) * sunLight * sunLight * (1.7 * uSunStrength * shadow * mix(open, 1.0, 0.2));
    gGlint = (gGlint + lampSpec * 1.55) * (1.0 - 0.90 * fogBlur);
#if defined(REG2_ENV_CUBE)
    // Water has its own reflection (SceneWater: gSkyLit 0).
    if (gSkyLit > 0.5)
    {
      vec3 mirrored = SceneSheen(specular, alpha, dot(n, viewDir)) * open;
#if (defined(REG2_VK_UNIFORMS) || defined(REG2_GL_VKLOOK)) && (defined(REG2_VK_AO) || defined(REG2_GL_WORLD))
      mirrored *= ao * clamp(skyVis * 1.3, 0.0, 1.0);
#endif
#ifdef REG2_PATH_LIT
      float traced = dot(mirrored, vec3(0.3333));
      gPathMirror = traced * smoothstep(0.05, 0.12, traced) * (1.0 - smoothstep(0.20, 0.40, alpha));
      mirrored *= 1.0 - gPathMirror / max(traced, 1e-4);
#endif
      vec3 mirrorDir = reflect(-viewDir, n);
      vec3 env = SceneEnv(mirrorDir, alpha * 6.0);
      // A wall's window faces the houses over the street, and has the sky only from above their roofs.
      env *= mix(1.0, mix(0.30, 1.0, smoothstep(0.10, 0.60, mirrorDir.z)), 1.0 - abs(n.z));
      // The street under an eave or a deck lies in that deck's own shade.
      env *= 1.0 - 0.70 * clamp(-n.z, 0.0, 1.0);
      gGlint += env * env * mirrored;
    }
#endif
#ifdef REG2_PATH_LIT
    // The traced light comes on top later: as much as the glint adds to a surface lit about halfway.
    if (gSkyLit > 0.5 && !gHoldGlint)
    {
      vec3 middle = art * 0.6;
      colour += SceneAddGlint(middle, gGlint) - middle;
    }
    else
#endif
    if (!gHoldGlint) { colour = SceneAddGlint(colour, gGlint); }
  }
#endif
#if defined(REG2_VK_UNIFORMS) || defined(REG2_GL_VKLOOK)
// Turn 657: the user's "światło jest zbyt ostre i prześwietlone" — a shoulder above 0.80 instead of a hard clip.
// The sunlit face, the glint on paint and the pale pavement all ran into 1.0 and came out as flat white patches
// with a hard edge where the light ended; the shoulder keeps them under 1.0 and keeps their gradation (v = 1.0
// lands at 0.93, 1.5 at 0.99, and only past that does it reach white). Turn 767: the GL 3D programs take it too
// with uVkLook (REG2_3D_GLVK); the post pass's own roll-off (turn 760) then works on the result in both.
  if (plain < 0.5 && extras > 0.5 && uHdr < 0.5)
  {
    vec3 hi = max(colour - vec3(0.80), vec3(0.0));
    colour = min(colour, vec3(0.80)) + 0.20 * (vec3(1.0) - exp(-hi / 0.20));
  }
#endif
  return colour;
}

vec3 Shade(vec3 art, vec3 normal, vec3 world, vec3 shadowWorld, vec3 specular, float shininess, float ao,
           float shade)
{
  return Shade(art, normal, world, shadowWorld, specular, shininess, ao, shade, 0.0);
}

vec3 Shade(vec3 art, vec3 normal, vec3 world, vec3 specular, float shininess, float ao, float shade)
{
  return Shade(art, normal, world, world, specular, shininess, ao, shade, 0.0);
}

vec3 FogAndFade(vec3 colour, vec3 world)
{
  return SceneFog(colour, world);
}
