#ifndef REG2_VK_UNIFORMS
in vec3 vNrm;
in vec3 vWorld;
in vec2 vUv;
in vec3 vLocal;
in vec3 vLocalNrm;
in vec3 vPaintLocal;
in vec2 vDent;
#else
layout(location = 0) in vec3 vNrm;
layout(location = 1) in vec3 vWorld;
layout(location = 2) in vec2 vUv;
layout(location = 3) in vec3 vLocal;
layout(location = 4) in vec3 vLocalNrm;
layout(location = 5) in vec3 vPaintLocal;
layout(location = 6) in vec2 vDent;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uReflectionClipOn;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uReflectionClipZ;
#endif
#ifndef REG2_VK_UNIFORMS
uniform vec3 uColour;
#endif
// The instance scale, needed here for the model-space damage pattern (the vertex stage has the same uniform; the
// Vulkan wrapper takes it from the ModelFrame row).
#ifndef REG2_VK_UNIFORMS
uniform float uScale;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uCrack;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uHasTexture;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uPlanTex;
#endif
#ifndef REG2_VK_UNIFORMS
uniform vec4 uPlanRect;
#endif
#ifndef REG2_VK_UNIFORMS
uniform vec3 uPlanSize;
#endif
// The paint cluster of the car sprite (AnalyzeCarSpritePaint): a clean, averaged lacquer for the body panels, so a
// flat panel is one colour the light can shade instead of a magnified photograph of the artist's pixels.
#ifndef REG2_VK_UNIFORMS
uniform vec3 uPaint;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uGrime;
#endif
// Turn 1015: what stands round a car (frame3d.cpp SetCarSurroundings): the height of the skyline as the sine of its angle, in
// eight directions from +x every 45 degrees; and uSkyOpen: x the share of the sky it sees plus 0.01 (0: not known, not a
// car), y how much of the sky right above is a deck or a roof.
#ifndef REG2_VK_UNIFORMS
uniform vec4 uSkylineA;
uniform vec4 uSkylineB;
uniform vec2 uSkyOpen;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uCloth;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uPlanPaint;
#endif
// One texel of the sprite texture in uv. With the sprite's own texels being the map's texel density, this is
// what tells the shader how tall a rim band really is in the world (see PlanRimUv).
#ifndef REG2_VK_UNIFORMS
uniform vec2 uPlanTexel;
#endif
// The rim textures (built at sprite load): 32-column strips of the band just inside the silhouette — the left
// and right flank rims (uRimTex) and the front and rear rims over the width (uEndTex). When a sprite has them,
// the flanks and the ends read those bands; the fallback below still stretches the plan the old way.
#ifndef REG2_VK_UNIFORMS
uniform sampler2D uRimTex;
#endif
#ifndef REG2_VK_UNIFORMS
uniform sampler2D uEndTex;
#endif
// Per-pixel class map of the sprite (R = glass weight, G = paint weight, B = dominant material): the top faces
// read it so a screen is glass only where the art drew glass, not across the whole rectangular band the mesh was
// built from, and the lacquer blends by the pixel's own paint weight.
#ifndef REG2_VK_UNIFORMS
uniform sampler2D uClassTex;
#endif
// A bumper bar: 1 on the car_bumper material, 0 everywhere else. Its face has no sprite art (a top-down sprite
// never drew the bar's front), so it reads our own generated texture through the model's own uv instead.
#ifndef REG2_VK_UNIFORMS
uniform float uBumper;
#endif
#ifndef REG2_VK_UNIFORMS
uniform sampler2D uDetail;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uRimOn;
#endif
// How many texels the bands were measured to be: x = the rim columns per side, y = the rear band's rows, z = the
// front band's. Every sprite has its own band size, so the uv cannot assume a constant.
#ifndef REG2_VK_UNIFORMS
uniform vec3 uRimBand;
#endif
// The sprite's art projected onto the model at draw time: the top faces read the sprite as a plan, the flanks
// read half of its width from the sill up to the roof line, and the two ends read the sprite's front/rear band.
// The model carries no sprite uv, so none of the game's own art layout is copied into a model file.
// The game's sprite art has the car's *rear* on its first row and its front on the last one (Draw::DrawFigure
// puts uv (0, 0) at the car's left-rear corner), while the model's front is -z: the art's v runs backwards
// along the body, hence (0.5 - p.z / uPlanSize.y) everywhere below.
vec2 PlanUv(vec3 p, vec3 n)
{
  float u0 = uPlanRect.x, v0 = uPlanRect.y, su = uPlanRect.z, sv = uPlanRect.w;
  vec3 q = normalize(n);
  float t = clamp(p.y / max(uPlanSize.z, 1e-4), 0.0, 1.0);
  float along = 0.5 - p.z / uPlanSize.y;
  if (q.y > 0.7)
  {
    return vec2(u0 + (p.x / uPlanSize.x + 0.5) * su, v0 + along * sv);
  }
  if (abs(q.x) >= abs(q.z) && abs(q.x) > 0.15)
  {
    float side = q.x > 0.0 ? 1.0 : -1.0;
    return vec2(u0 + su * 0.5 + side * (1.0 - t) * su * 0.5, v0 + along * sv);
  }
// A face looking at the front or the back: only the very end of the body reads the sprite's end band. A
// raked windscreen is such a face too (its normal leans forward hard once the screens follow the sprite's own
// window rows), and it sits well inside the silhouette — reading the end band there painted the windscreen with
// the bumper's pixels. Depth inside the silhouette decides, the same test PlanRimUv makes.
  float texelZ = uPlanSize.y * uPlanTexel.y / max(uPlanRect.w, 1e-4);
  float insideZ = (0.5 * uPlanSize.y - abs(p.z)) / max(texelZ, 1e-5);
  float endBand = max(1.0, q.z <= 0.0 ? uRimBand.z : uRimBand.y);
  if (insideZ > endBand + 0.5)
  {
    return vec2(u0 + (p.x / uPlanSize.x + 0.5) * su, v0 + along * sv);
  }
  float v = q.z <= 0.0 ? (v0 + sv - t * sv * 0.26) : (v0 + t * sv * 0.26);
  return vec2(u0 + (p.x / uPlanSize.x + 0.5) * su, v);
}
// Where a flank or an end falls in the rim textures. Returns xy = uv, z = 0 for a top face (no rim), 1 for a
// flank (uRimTex), 2 for an end (uEndTex). Column 0 of a band is the outermost pixel of the silhouette and the
// last column is where the top surface begins; the band is uRimBand texels wide, whose size the sprite's own
// pixels were measured for (see BandSize in models3d_draw.cpp).
vec4 PlanRimUv(vec3 p, vec3 n)
{
  vec3 q = normalize(n);
  if (q.y > 0.55) { return vec4(0.0); }
  float height = max(uPlanSize.z, 1e-4);
  float t = clamp(p.y / height, 0.0, 1.0);
// How far inside the sprite's opaque rectangle this point is, in the art's own texels. A face well inside the
// silhouette is the top of the car — the bonnet, the roof, and a raked windscreen, which the sprite draws as
// rows of its plan — and reads the plan. Only the last band of texels along the outline is the body's side,
// and only that reads the strips. (Deciding by the normal alone sent a windscreen — a face tilted 50 degrees,
// not a wall — into the front strip, so a window wore the pixels of the bumper.)
  float texelX = uPlanSize.x * uPlanTexel.x / max(uPlanRect.z, 1e-4);
  float texelZ = uPlanSize.y * uPlanTexel.y / max(uPlanRect.w, 1e-4);
  float insideX = (0.5 * uPlanSize.x - abs(p.x)) / max(texelX, 1e-5);
  float insideZ = (0.5 * uPlanSize.y - abs(p.z)) / max(texelZ, 1e-5);
// A band is a handful of the art's own texels — the pixels of the car's side in the top-down picture — and the
// art is drawn at the map's texel density, so a band of four texels is four texels of the car's height, not the
// whole flank. Stretching it over a flank twenty texels tall is what turned a car's side (and its nose) into
// vertical streaks. So the band is placed at the true scale from the sill up, and the face above it keeps the
// band's innermost pixel — where the top surface begins, that is the body's own colour.
  if (abs(q.x) >= abs(q.z) && abs(q.x) > 0.15)
  {
    float side = q.x > 0.0 ? 1.0 : 0.0;
    float band = max(1.0, uRimBand.x);
    if (insideX > band + 0.5) { return vec4(0.0); }
    float span = clamp(band * texelX / height * 3.0, 0.20, 1.0);
    float tb = clamp(t / span, 0.0, 1.0);
    float v = uPlanRect.y + (0.5 - p.z / uPlanSize.y) * uPlanRect.w;
// w: how far up the flank above the band's own texels this point is (0 in the band, 1 at the roof line). The
// flank above the band has no art of its own — the top-down picture only drew the band — so the shader smooths
// it into a panel colour instead of stretching the band's last column up the whole side (read as vertical
// stripes along the body).
    float above = clamp((t - span) / max(1e-4, 1.0 - span), 0.0, 1.0);
    return vec4((side * band + tb * (band - 1.0) + 0.5) / (2.0 * band), v, 1.0, above);
  }
// The end strip's first rows are the band under the sprite's first row — the car's rear; then come the rows of
// the band under its last row — the front. So a face whose normal points at -z (the model's front) reads the
// front part.
  float front = q.z <= 0.0 ? 1.0 : 0.0;
  float frontBand = max(1.0, uRimBand.z);
  float rearBand = max(1.0, uRimBand.y);
  float band = mix(rearBand, frontBand, front);
  float base = mix(0.0, rearBand, front);
  if (insideZ > band + 0.5) { return vec4(0.0); }
  float span = clamp(band * texelZ / height * 3.0, 0.20, 1.0);
  float tb = clamp(t / span, 0.0, 1.0);
  float u = uPlanRect.x + (p.x / uPlanSize.x + 0.5) * uPlanRect.z;
  float above = clamp((t - span) / max(1e-4, 1.0 - span), 0.0, 1.0);
  return vec4(u, (base + tb * (band - 1.0) + 0.5) / (rearBand + frontBand), 2.0, above);
}
#ifndef REG2_VK_UNIFORMS
uniform float uSpecStrength;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uShininess;
#endif
#ifndef REG2_VK_UNIFORMS
uniform sampler2D uSheet;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uShadowPass;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uDamage;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uSeed;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uGlass;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uLampBroken;
#endif
// Car material micro-detail kind (0 none, 1 tyre, 2 headlamp lens, 3 tail lens, 4 plastic trim): the pattern is
// procedural from vPaintLocal, because those parts carry no uv of their own in the model.
#ifndef REG2_VK_UNIFORMS
uniform float uMatKind;
#endif
// How much of the material's own colour is kept under the level's light: a pedestrian's body is painted with
// the sprite's own (already lit) colours and has to keep them, a car is lit entirely by the street.
#ifndef REG2_VK_UNIFORMS
uniform float uSelfLit;
#endif
// How opaque the body is drawn this frame: 1 well inside the game's own view, towards 0 at the edge of it, so a
// pedestrian or a car comes and goes as the game's sprite of it comes into and leaves its drawing range instead
// of popping. The pass blends, so this goes into the alpha of the pixel.
#ifndef REG2_VK_UNIFORMS
uniform float uFade;
#endif
// Metallic paint: 1 on a car's painted panels, 0 elsewhere. The lacquer's own sheen comes on top of Shade: a
// metal reflects its surroundings (the sky above, the road below, the sun itself) tinted by its own colour, and
// it does so mostly at the grazing angles - which is what makes paint read as metal instead of as flat enamel.
#ifndef REG2_VK_UNIFORMS
uniform float uMetal;
#endif
// A ringing phone's handset glows (the object hook sets mGlow on the handset slot only); every other mesh is 0.
#ifndef REG2_VK_UNIFORMS
uniform float uGlow;
#endif
#ifndef REG2_VK_UNIFORMS
uniform vec3 uGlowColour;
#endif
// A door panel that is swinging open: the angle about the car's up axis and the hinge it turns on (model
// space). Zero for every mesh that is not a door.
#ifndef REG2_VK_UNIFORMS
uniform float uDoorAngle;
#endif
#ifndef REG2_VK_UNIFORMS
uniform vec2 uDoorHinge;
#endif
#ifndef REG2_VK_UNIFORMS
out vec4 oColour;
LIGHTING_GLSL
#else
layout(location = 0) out vec4 oColour;
// Turn 339: the second colour attachment (R32_SFLOAT) carries gl_FragCoord.z, the depth the post pass samples.
layout(location = 1) out vec4 oSceneDepth;
#define REG2_OUT_COLOUR(v) do { oColour = (v); oSceneDepth = vec4(gl_FragCoord.z, 0.0, 0.0, 0.0); } while (false)
#ifdef REG2_PATH
// Turn 1011: the colour and the normal the traced light needs (attachments 2 and 3, PATH TRACING only).
layout(location = 2) out vec4 oPathArt;
layout(location = 3) out vec4 oPathN;
#undef REG2_OUT_COLOUR
#define REG2_PATH_LIT 1
#define REG2_OUT_COLOUR(v) do { oColour = (v); oSceneDepth = vec4(gl_FragCoord.z, 0.0, 0.0, 0.0); oPathArt = vec4(gPathArt * (gPathKeep * gFogKeep), oColour.a); oPathN = vec4(gPathN, gPathMirror * gFogKeep); } while (false)
#endif
#include "shader/core.glsl"
#include "shader/lighting.glsl"
#endif
#ifndef REG2_OUT_COLOUR
#define REG2_OUT_COLOUR(v) oColour = (v)
#endif
#if !defined(REG2_LOW)
float Skyline(int i)
{
  i &= 7;
  return i < 4 ? uSkylineA[i] : uSkylineB[i - 4];
}

// The street in a mirror (lacquer, chrome, glass): the road, the houses as high as they stand round this car, the sky over
// them or the deck it is under. The road and the houses are lit by the hour and by the lamps that light the car.
// Turn 1202: `soft` is how far the outlines run into each other (a rough surface's mirror), `lift` how much brighter than the
// dark street of turn 1052 the road and the houses are: metal is nothing but its mirror, and needs them as they look.
vec3 StreetMirrorAt(vec3 r, float soft, float lift)
{
  float az = atan(r.y, r.x + 1e-5);
  float roofs = 0.20;
  if (uSkyOpen.x > 0.0)
  {
    float at = az * 1.2732395 + 8.0;
    int i = int(floor(at));
    roofs = mix(Skyline(i), Skyline(i + 1), smoothstep(0.25, 0.75, at - floor(at)));
  }
  roofs += 0.035 * sin(az * 5.0 + 0.7) + 0.020 * sin(az * 13.0 + 2.1);
  vec3 lamps = min(gLampLight, vec3(1.2));
  // Turn 1052: the street in the mirror stands in the light the street itself stands in (Shade: the level's ambient times
  // the sun's or the moon's tint), so at dusk a flank mirrors a pink road and not a grey one; and the sky's haze over the
  // roofs is as bright as the hour, where a fixed share of white made a car glow against a street at night.
  vec3 hour = uAmbientLight * uSunColour;
  vec3 road = hour * vec3(0.105, 0.100, 0.095) + lamps * 0.13;
  vec3 house = hour * vec3(0.200, 0.185, 0.170) + lamps * 0.07;
  float daylight = clamp(dot(uAmbientLight, vec3(0.30, 0.59, 0.11)), 0.0, 1.0);
  vec3 sky = mix(uSkyColour * 1.75 + vec3(0.06) * daylight, uSkyColour * 0.85, smoothstep(0.15, 0.95, r.z));
  sky = mix(sky, hour * 0.15 + lamps * 0.12, uSkyOpen.y);
  vec3 env = mix(road, house, smoothstep(-0.065 - soft, soft - 0.005, r.z));
  env *= lift * mix(1.0, 0.55, (lift - 1.0) * 0.5 * smoothstep(0.35, 0.95, -r.z)); // straight below is the car's own shadow
  return mix(env, sky, smoothstep(roofs - soft, roofs + soft, r.z));
}
vec3 StreetMirror(vec3 r) { return StreetMirrorAt(r, 0.035, 1.0); }
#endif

#if !defined(REG2_LOW)
// Turn 1027: a car's coat as a street leaves it. Smooth noise in the car's own space, so the dirt rides with the body.
float CoatNoise(vec3 p)
{
  vec3 c = floor(p), f = p - c;
  f = f * f * (3.0 - 2.0 * f);
  vec4 h = vec4(0.0, 157.0, 113.0, 270.0) + dot(c, vec3(1.0, 157.0, 113.0));
  vec4 a = fract(sin(h) * 43.7585453), b = fract(sin(h + 1.0) * 43.7585453);
  vec4 x = mix(a, b, f.x);
  vec2 y = mix(x.xz, x.yw, f.y);
  return mix(y.x, y.y, f.z);
}
#endif

// ---- turn 1166: the picture tubes in the cars (tools/models/carsmith/tubes.py) ----
// But for the streets nothing is stored: the picture is worked out here from the car's own numbers, so every car on the street shows its own
// speed. p runs over the picture in its own heights: x 0 .. ref, y 0 .. 1 downwards; ref is the width the picture was drawn for
// and a glass of another shape (its aspect) shows it whole, with dark margins. gCrtSoft is a pixel's size there.
float gCrtSoft;
float CrtFill(float d) { return 1.0 - smoothstep(-gCrtSoft, gCrtSoft, d); }
float CrtBox(vec2 p, vec2 a, vec2 b)
{
  vec2 q = abs(p - 0.5 * (a + b)) - 0.5 * (b - a);
  return CrtFill(max(q.x, q.y));
}
float CrtLine(vec2 p, vec2 a, vec2 b, float r)
{
  vec2 d = b - a;
  return CrtFill(length(p - a - d * clamp(dot(p - a, d) / max(dot(d, d), 1e-6), 0.0, 1.0)) - r);
}
// A letter of 5 by 6 dots, a bit each from its upper left; q in dots.
float CrtGlyph(int bits, vec2 q)
{
  if (q.x < 0.0 || q.y < 0.0 || q.x >= 5.0 || q.y >= 6.0) { return 0.0; }
  int at = 29 - (int(q.y) * 5 + int(q.x));
  return float((bits >> at) & 1);
}
int CrtDigitDots(int d)
{
  if (d == 0) { return 490399278; }
  if (d == 1) { return 146935950; }
  if (d == 2) { return 1008157215; }
  if (d == 3) { return 1008141374; }
  if (d == 4) { return 623872066; }
  if (d == 5) { return 1057948734; }
  if (d == 6) { return 487540270; }
  if (d == 7) { return 1041305732; }
  if (d == 8) { return 488064558; }
  return 488160302;
}
// A digit of seven bars, a unit high and 0.56 wide. The bars that are off stay as a trace, as on a real tube.
float CrtDigit(int d, vec2 q)
{
  if (q.x < -0.1 || q.x > 0.66 || q.y < -0.1 || q.y > 1.1) { return 0.0; }
  int on = d == 0 ? 119 : d == 1 ? 36 : d == 2 ? 93 : d == 3 ? 109 : d == 4 ? 46 : d == 5 ? 107 : d == 6 ? 123 : d == 7 ? 37 : d == 8 ? 127 : 111;
  float lit = 0.0;
  for (int k = 0; k < 7; k++)
  {
    vec2 a, b;
    if (k == 0) { a = vec2(0.09, 0.0); b = vec2(0.47, 0.0); }
    else if (k == 1) { a = vec2(0.0, 0.09); b = vec2(0.0, 0.41); }
    else if (k == 2) { a = vec2(0.56, 0.09); b = vec2(0.56, 0.41); }
    else if (k == 3) { a = vec2(0.09, 0.5); b = vec2(0.47, 0.5); }
    else if (k == 4) { a = vec2(0.0, 0.59); b = vec2(0.0, 0.91); }
    else if (k == 5) { a = vec2(0.56, 0.59); b = vec2(0.56, 0.91); }
    else { a = vec2(0.09, 1.0); b = vec2(0.47, 1.0); }
    float bar = CrtLine(q - vec2(0.0), a, b, 0.064);
    lit = max(lit, bar * (((on >> k) & 1) == 1 ? 1.0 : 0.07));
  }
  return lit;
}
// Three digits, `at` their upper left, `high` their height; leading noughts are dark.
float CrtNumber(float value, vec2 p, vec2 at, float high)
{
  int v = clamp(int(value + 0.5), 0, 999);
  vec2 q = (p - at) / high;
  float soft = gCrtSoft, lit = 0.0;
  gCrtSoft /= high;
  if (v >= 100) { lit += CrtDigit(v / 100, q); }
  if (v >= 10) { lit += CrtDigit((v / 10) % 10, q - vec2(0.80, 0.0)); }
  lit += CrtDigit(v % 10, q - vec2(1.60, 0.0));
  gCrtSoft = soft;
  return lit;
}
float CrtNoise(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }

// The letter of a quarter of the compass: 0 north, 1 east and on.
int CrtQuarter(int k) { return k == 0 ? 597347889 : (k == 1 ? 1057964575 : (k == 2 ? 520553534 : 588961649)); }

// A letter by its number: 1 A .. 26 Z, 27 nought .. 36 nine, 37 a point, 38 a dash.
int CrtLetter(int c)
{
  if (c == 1) { return 488177201; }
  if (c == 2) { return 1025459774; }
  if (c == 3) { return 520634895; }
  if (c == 4) { return 1025033790; }
  if (c == 5) { return 1057964575; }
  if (c == 6) { return 1057964560; }
  if (c == 7) { return 520865327; }
  if (c == 8) { return 589284913; }
  if (c == 9) { return 474091662; }
  if (c == 11) { return 590236209; }
  if (c == 12) { return 554189343; }
  if (c == 13) { return 599447089; }
  if (c == 14) { return 597347889; }
  if (c == 15) { return 488162862; }
  if (c == 16) { return 1025458704; }
  if (c == 18) { return 1025460785; }
  if (c == 19) { return 520553534; }
  if (c == 20) { return 1044516996; }
  if (c == 21) { return 588826158; }
  if (c == 22) { return 588818756; }
  if (c == 24) { return 581046609; }
  if (c == 25) { return 581046404; }
  if (c == 26) { return 1042424351; }
  if (c == 27) { return 490399278; }
  if (c == 28) { return 146935950; }
  if (c == 30) { return 1008141374; }
  if (c == 34) { return 1041305732; }
  if (c == 37) { return 396; }
  if (c == 38) { return 458752; }
  return 0;
}
// The name of a radio station (pause_menu.cpp, kStations; 0 none, 12 MIXTAPE, 13 RADIO OFF), five letters to a number,
// across the top of the radio's picture.
float CrtStation(int n, vec2 p)
{
  ivec3 w = ivec3(0);
  int count = 1;
  if (n == 0) { w = ivec3(238814409, 121115392, 0); count = 9; }
  else if (n == 1) { w = ivec3(135532800, 302269007, 0); count = 10; }
  else if (n == 2) { w = ivec3(305935059, 335880210, 17863616); count = 14; }
  else if (n == 3) { w = ivec3(189290112, 0, 0); count = 4; }
  else if (n == 4) { w = ivec3(205414793, 1626112, 0); count = 8; }
  else if (n == 5) { w = ivec3(106251602, 251683648, 0); count = 9; }
  else if (n == 6) { w = ivec3(106225741, 151020352, 0); count = 9; }
  else if (n == 7) { w = ivec3(203768329, 355729805, 0); count = 10; }
  else if (n == 8) { w = ivec3(186966464, 477739362, 0); count = 10; }
  else if (n == 9) { w = ivec3(256693203, 155976077, 0); count = 10; }
  else if (n == 10) { w = ivec3(135533957, 238129170, 17863616); count = 14; }
  else if (n == 11) { w = ivec3(186393088, 0, 0); count = 4; }
  else if (n == 12) { w = ivec3(220562689, 269746176, 0); count = 7; }
  else if (n == 13) { w = ivec3(302269007, 3957120, 0); count = 9; }
  float dot0 = min(0.026, 1.40 / float(6 * count - 1));
  vec2 q = (p - vec2(0.1045, 0.20 - 3.0 * dot0)) / dot0;
  int k = int(floor(q.x / 6.0));
  if (q.x < 0.0 || k >= count) { return 0.0; }
  int five = k < 5 ? w.x : (k < 10 ? w.y : w.z);
  return CrtGlyph(CrtLetter((five >> (6 * (4 - k % 5))) & 63), q - vec2(6.0 * float(k), 0.0));
}
// A place of the level out of one number: sixteenths of a cell, twelve bits each way.
vec2 CrtPlace(float code)
{
  float x = floor(code / 4096.0);
  return vec2(x, code - x * 4096.0) / 16.0;
}
// The streets round the car (radar3d.cpp, Navigation): road, house, water and the way to go. The picture goes round on itself
// every 64 cells, so the four texels are read and mixed here.
vec4 CrtStreets(vec2 at)
{
  vec2 c = floor(at - 0.5), f = at - 0.5 - c;
  ivec2 a = ivec2(c) & 63, b = (ivec2(c) + 1) & 63;
  return mix(mix(texelFetch(uSheet, a, 0), texelFetch(uSheet, ivec2(b.x, a.y), 0), f.x),
             mix(texelFetch(uSheet, ivec2(a.x, b.y), 0), texelFetch(uSheet, b, 0), f.x), f.y);
}

// power: how far the tube has warmed up. A line across the middle first, which then opens into the picture.
vec3 Crt(vec2 uv, vec3 tone, float power)
{
  float speed = uPaint.x, heading = floor(uPaint.y), whole = min(1.0, fract(uPaint.y) / 0.98), clock = uPaint.z;
  int page = int(uMatKind - 10.0);
  float aspect = fract(uMatKind) * 10.0;
  float ref = page == 0 ? 1.364 : (page == 2 ? 1.609 : (page == 3 ? 1.786 : (page == 7 ? 1.60 : (page == 8 ? 0.676 : (page == 9 ? 1.60 : (page == 6 ? 1.30 : 1.0))))));
  float pixel = fwidth(uv.y);
  float line = smoothstep(0.0, 0.30, power), open = max(smoothstep(0.25, 0.85, power), 0.012);
  vec2 face = uv;
  uv.y = (uv.y - 0.5) / open + 0.5;
  if (uv.y < 0.0 || uv.y > 1.0 || abs(uv.x - 0.5) > 0.5 * line) { return tone * 0.03 * power; }
  float hurt = smoothstep(0.55, 0.05, whole);
  // A damaged car's set: the lines slip sideways in bands, the picture rolls now and then.
  float beat = floor(clock * 11.0);
  float slip = step(0.80 - 0.25 * hurt, CrtNoise(vec2(floor(uv.y * 14.0), beat))) * hurt;
  vec2 at = uv;
  at.x += slip * (CrtNoise(vec2(beat, floor(uv.y * 14.0))) - 0.5) * 0.24;
  at.y = fract(at.y + step(0.93, CrtNoise(vec2(floor(clock * 2.0), 3.0))) * hurt * fract(clock * 2.0));
  float fit = max(ref / aspect, 1.0);
  vec2 p = vec2((at.x - 0.5) * aspect * fit + 0.5 * ref, (at.y - 0.5) * fit + 0.5);
  gCrtSoft = clamp(0.7 * pixel * fit, 0.004, 0.08);
  float ink = 0.0, dim = 0.0;
  bool blink = fract(clock * 1.5) < 0.6;
  if (page == 0)
  {
    // The terminal: the speed large, the car's state as a row of blocks under it.
    ink += CrtGlyph(520553534, (p - vec2(0.0900, 0.1000)) / 0.0180) + CrtGlyph(1025458704, (p - vec2(0.1980, 0.1000)) / 0.0180) + CrtGlyph(1057964575, (p - vec2(0.3060, 0.1000)) / 0.0180) + CrtGlyph(1057964575, (p - vec2(0.4140, 0.1000)) / 0.0180) + CrtGlyph(1025033790, (p - vec2(0.5220, 0.1000)) / 0.0180);
    ink += (blink ? 1.0 : 0.0) * CrtBox(p, vec2(1.18, 0.10), vec2(1.235, 0.208));
    ink += CrtBox(p, vec2(0.09, 0.245), vec2(1.27, 0.254)) * 0.6;
    ink += CrtNumber(speed, p, vec2(0.12, 0.335), 0.35);
    ink += CrtGlyph(590236209, (p - vec2(0.9300, 0.6000)) / 0.0165) + CrtGlyph(599447089, (p - vec2(1.0290, 0.6000)) / 0.0165) + CrtGlyph(35787024, (p - vec2(1.1280, 0.6000)) / 0.0165) + CrtGlyph(589284913, (p - vec2(1.2270, 0.6000)) / 0.0165);
    ink += CrtGlyph(589284913, (p - vec2(0.0900, 0.8000)) / 0.0125) + CrtGlyph(588826158, (p - vec2(0.1650, 0.8000)) / 0.0125) + CrtGlyph(554189343, (p - vec2(0.2400, 0.8000)) / 0.0125) + CrtGlyph(554189343, (p - vec2(0.3150, 0.8000)) / 0.0125);
    float cell = (p.x - 0.42) / 0.082;
    float block = CrtBox(vec2(fract(cell) * 0.082, p.y), vec2(0.010, 0.80), vec2(0.072, 0.905)) * step(0.0, cell) * step(cell, 10.0);
    ink += block * (floor(cell) < whole * 10.0 - 0.05 ? (whole < 0.35 && !blink ? 0.2 : 0.9) : 0.12);
  }
  else if (page == 1)
  {
    // The scanner of a police car: rings, a beam going round, echoes that fade behind it. Words only beside the rings.
    vec2 q = p - vec2(0.5);
    float r = length(q), a = atan(q.y, q.x) / 6.28318530718;
    for (int k = 1; k <= 3; k++) { dim += CrtFill(abs(r - 0.145 * float(k)) - 0.004); }
    dim += CrtFill(abs(q.x) - 0.003) * step(r, 0.44) + CrtFill(abs(q.y) - 0.003) * step(r, 0.44);
    float behind = fract(clock * 0.28 - a);
    ink += step(r, 0.435) * (0.55 * pow(1.0 - behind, 7.0) + smoothstep(0.988, 1.0, 1.0 - behind) * 0.7);
    for (int k = 0; k < 5; k++)
    {
      float turn = floor(clock * 0.28 - float(k) * 0.2);
      float ea = float(k) * 0.2 + 0.12 * CrtNoise(vec2(float(k), turn)), er = 0.10 + 0.30 * CrtNoise(vec2(turn, float(k) + 7.0));
      float age = fract(clock * 0.28 - ea);
      ink += CrtFill(length(q - er * vec2(cos(ea * 6.28318530718), sin(ea * 6.28318530718))) - 0.022) * pow(1.0 - age, 2.0) * 1.2;
    }
    if (aspect > 1.45)
    {
      p.x += 0.5 * aspect - 0.5;
      ink += CrtGlyph(520553534, (p - vec2(0.0600, 0.0800)) / 0.0180) + CrtGlyph(520634895, (p - vec2(0.1680, 0.0800)) / 0.0180) + CrtGlyph(488177201, (p - vec2(0.2760, 0.0800)) / 0.0180) + CrtGlyph(597347889, (p - vec2(0.3840, 0.0800)) / 0.0180);
      p.x -= aspect;
      ink += CrtGlyph(588826158, (p - vec2(-0.3600, 0.8400)) / 0.0145) + CrtGlyph(597347889, (p - vec2(-0.2730, 0.8400)) / 0.0145) + CrtGlyph(474091662, (p - vec2(-0.1860, 0.8400)) / 0.0145) + CrtGlyph(1044516996, (p - vec2(-0.0990, 0.8400)) / 0.0145);
    }
  }
  else if (page == 2)
  {
    // The radio: the station's name as large as it goes, its frequency, and what it plays as a row of columns. uPaint.x is
    // the station's number and the frequency (models3d_draw.cpp, RadioCode).
    int station = int(speed / 10000.0), tuned = int(speed + 0.5) - station * 10000;
    ink += CrtStation(station, p) * (station == 0 && !blink ? 0.2 : 1.0);
    if (tuned > 0)
    {
      ink += CrtGlyph(1057964560, (p - vec2(0.1200, 0.3600)) / 0.0165) + CrtGlyph(599447089, (p - vec2(0.2190, 0.3600)) / 0.0165);
      vec2 d = (p - vec2(1.06, 0.36)) / 0.0165;
      ink += (tuned >= 1000 ? CrtGlyph(CrtDigitDots(tuned / 1000), d) : 0.0) + CrtGlyph(CrtDigitDots((tuned / 100) % 10), d - vec2(6.0, 0.0));
      ink += CrtGlyph(CrtDigitDots((tuned / 10) % 10), d - vec2(12.0, 0.0)) + CrtGlyph(CrtDigitDots(tuned % 10), d - vec2(20.0, 0.0));
      ink += CrtFill(max(abs(d.x - 18.0), abs(d.y - 5.5)) * 0.0165 - 0.010);
    }
    bool plays = station > 0 && station != 13;
    float cell = (p.x - 0.12) / 0.098, k = floor(cell);
    if (cell > 0.0 && cell < 14.0)
    {
      float beatAt = clock * (2.1 + 0.4 * CrtNoise(vec2(k, 1.0)));
      float high = mix(CrtNoise(vec2(k, floor(beatAt))), CrtNoise(vec2(k, floor(beatAt) + 1.0)), smoothstep(0.0, 1.0, fract(beatAt)));
      high *= plays ? 0.35 + 0.65 * sin(3.14159 * (k + 1.5) / 16.0) : 0.0;
      float row = (0.90 - p.y) / 0.062;
      float bar = CrtBox(vec2(fract(cell) * 0.098, fract(row) * 0.062), vec2(0.012, 0.010), vec2(0.086, 0.052)) * step(0.0, row) * step(row, 6.0);
      ink += bar * (floor(row) <= high * 6.0 ? 0.95 : 0.07);
    }
  }
  else if (page == 3)
  {
    // The sports cars': an arc of blocks that fills with the speed, the number in it.
    vec2 q = p - vec2(0.5 * ref, 0.86);
    float r = length(q * vec2(0.86, 1.0)), a = 1.0 - atan(-q.y, q.x) / 3.14159265;
    if (q.y < 0.02)
    {
      float cell = a * 26.0;
      float band = CrtFill(abs(r - 0.655) - 0.065) * smoothstep(0.10, 0.10 + 26.0 * gCrtSoft, 0.5 - abs(fract(cell) - 0.5));
      ink += band * (floor(cell) < speed / 140.0 * 26.0 ? 1.0 : 0.10);
      ink += CrtFill(abs(r - 0.545) - 0.005) * 0.5;
    }
    ink += CrtNumber(speed, p, vec2(0.545, 0.46), 0.30);
    ink += CrtGlyph(590236209, (p - vec2(0.7350, 0.8300)) / 0.0155) + CrtGlyph(599447089, (p - vec2(0.8280, 0.8300)) / 0.0155) + CrtGlyph(35787024, (p - vec2(0.9210, 0.8300)) / 0.0155) + CrtGlyph(589284913, (p - vec2(1.0140, 0.8300)) / 0.0155);
  }
  else if (page == 4)
  {
    // The car from above: its panels go out as it is knocked about.
    vec2 q = p - vec2(0.5, 0.44);
    float side = abs(abs(q.x) - 0.165), body = max(abs(q.x) - 0.165, abs(q.y) - 0.33) + 0.05 * smoothstep(0.20, 0.33, abs(q.y));
    ink += CrtFill(abs(body) - 0.009);
    ink += CrtLine(vec2(abs(q.x), q.y), vec2(0.0, -0.13), vec2(0.13, -0.09), 0.008) + CrtLine(vec2(abs(q.x), q.y), vec2(0.0, 0.18), vec2(0.12, 0.15), 0.008);
    for (int k = 0; k < 4; k++)
    {
      vec2 c = vec2((k % 2) == 0 ? -0.235 : 0.235, k < 2 ? -0.20 : 0.21);
      ink += CrtBox(q, c - vec2(0.028, 0.065), c + vec2(0.028, 0.065)) * 0.8;
    }
    float row = (q.y + 0.31) / 0.062;
    dim += step(body, -0.03) * step(0.25, fract(row)) * (floor(row) >= (1.0 - whole) * 10.0 ? 1.6 : 0.0);
    ink += (whole < 0.35 && !blink ? 0.0 : 1.0) * (whole < 0.35 ? CrtGlyph(1025033790, (p - vec2(0.2000, 0.8300)) / 0.0170) + CrtGlyph(488177201, (p - vec2(0.3020, 0.8300)) / 0.0170) + CrtGlyph(599447089, (p - vec2(0.4040, 0.8300)) / 0.0170) + CrtGlyph(488177201, (p - vec2(0.5060, 0.8300)) / 0.0170) + CrtGlyph(520865327, (p - vec2(0.6080, 0.8300)) / 0.0170) + CrtGlyph(1057964575, (p - vec2(0.7100, 0.8300)) / 0.0170) : CrtGlyph(488162862, (p - vec2(0.4050, 0.8300)) / 0.0190) + CrtGlyph(590236209, (p - vec2(0.5190, 0.8300)) / 0.0190));
  }
  else if (page == 5)
  {
    // An oscilloscope on the engine: the faster it goes the quicker and higher the wave.
    vec2 q = p - vec2(0.5);
    float side = 0.5 * max(aspect, 1.0);
    vec2 net = abs(fract(q / 0.125 + 0.5) - 0.5) * 0.125;
    dim += (CrtFill(min(net.x, net.y) - 0.0015) * 0.55 + CrtFill(min(abs(q.x), abs(q.y)) - 0.003)) * step(abs(q.y), 0.44);
    float go = clamp(speed / 140.0, 0.0, 1.0), rate = 9.0 + 14.0 * go;
    float high = (0.09 + 0.20 * go) * (0.75 + 0.25 * sin(q.x * 5.0 + clock * 2.3));
    float wx = q.x * rate + clock * 7.0;
    float wave = high * (sin(wx) + 0.35 * sin(wx * 2.0 + clock * 3.1)), slope = high * rate * (cos(wx) + 0.70 * cos(wx * 2.0 + clock * 3.1));
    float off = abs(q.y - wave) / sqrt(1.0 + slope * slope);
    ink += (CrtFill(off - 0.012) + 0.30 * smoothstep(0.07, 0.0, off)) * smoothstep(side, side - 0.08, abs(q.x));
  }
  else if (page == 6)
  {
    // The compass: a tape of the quarters that slides under a mark, the degrees below it.
    float across = p.x - 0.5 * ref, at10 = heading + across * 62.0, tick = floor(at10 / 10.0 + 0.5);
    float away = abs(at10 - tick * 10.0) / 62.0, major = step(abs(fract(tick / 3.0 + 0.5) - 0.5), 0.05);
    ink += CrtFill(max(away - 0.007, abs(p.y - 0.50) - 0.035 - 0.03 * major)) * (0.5 + 0.4 * major);
    float quarter = floor(at10 / 90.0 + 0.5);
    ink += CrtGlyph(CrtQuarter(int(mod(quarter, 4.0))), vec2((at10 - quarter * 90.0) / 62.0 + 0.105, p.y - 0.13) / 0.042);
    ink += CrtFill(max(abs(across) - 0.45 * (0.66 - p.y), 0.60 - p.y)) * step(p.y, 0.66) + CrtBox(p, vec2(0.5 * ref - 0.004, 0.08), vec2(0.5 * ref + 0.004, 0.60)) * 0.35;
    int deg = int(heading);
    vec2 d = (p - vec2(0.5 * ref - 0.215, 0.71)) / 0.0255;
    ink += CrtGlyph(CrtDigitDots(deg / 100), d) + CrtGlyph(CrtDigitDots((deg / 10) % 10), d - vec2(6.0, 0.0)) + CrtGlyph(CrtDigitDots(deg % 10), d - vec2(12.0, 0.0));
  }
  else if (page == 7)
  {
    // The taximeter. uPaint.x is the way gone with this fare, in km.
    int cents = min(99990, 350 + int(speed * 120.0) * 10);
    ink += CrtGlyph(1057964560, (p - vec2(0.1000, 0.1000)) / 0.0220) + CrtGlyph(488177201, (p - vec2(0.2320, 0.1000)) / 0.0220) + CrtGlyph(1025460785, (p - vec2(0.3640, 0.1000)) / 0.0220) + CrtGlyph(1057964575, (p - vec2(0.4960, 0.1000)) / 0.0220);
    ink += (blink ? 1.0 : 0.25) * (CrtGlyph(589284913, (p - vec2(0.9800, 0.1150)) / 0.0175) + CrtGlyph(474091662, (p - vec2(1.0850, 0.1150)) / 0.0175) + CrtGlyph(1025460785, (p - vec2(1.1900, 0.1150)) / 0.0175) + CrtGlyph(1057964575, (p - vec2(1.2950, 0.1150)) / 0.0175) + CrtGlyph(1025033790, (p - vec2(1.4000, 0.1150)) / 0.0175));
    ink += CrtBox(p, vec2(0.10, 0.265), vec2(1.50, 0.274)) * 0.6;
    ink += CrtGlyph(524752836, (p - vec2(0.1100, 0.4600)) / 0.0400);
    ink += CrtNumber(float(cents / 100), p, vec2(0.36, 0.38), 0.34);
    ink += CrtBox(p, vec2(1.16, 0.69), vec2(1.19, 0.72));
    ink += CrtGlyph(CrtDigitDots((cents / 10) % 10), (p - vec2(1.23, 0.55)) / 0.028) + CrtGlyph(CrtDigitDots(cents % 10), (p - vec2(1.40, 0.55)) / 0.028);
    ink += CrtGlyph(590236209, (p - vec2(0.1000, 0.8350)) / 0.0125) + CrtGlyph(599447089, (p - vec2(0.1750, 0.8350)) / 0.0125);
    ink += CrtBox(p, vec2(0.28, 0.855), vec2(0.28 + 1.20 * fract(speed * 4.0), 0.895)) * 0.9 + CrtBox(p, vec2(0.28, 0.87), vec2(1.48, 0.88)) * 0.35;
  }
  else if (page == 8)
  {
    // Two columns: the speed and what is left of the car.
    float row = (0.80 - p.y) / 0.058;
    float block = step(0.0, row) * step(row, 12.0);
    vec2 in1 = vec2(p.x, fract(row) * 0.058);
    ink += block * CrtBox(in1, vec2(0.09, 0.008), vec2(0.29, 0.050)) * (floor(row) < speed / 140.0 * 12.0 ? 1.0 : 0.12);
    ink += block * CrtBox(in1, vec2(0.386, 0.008), vec2(0.586, 0.050)) * (floor(row) < whole * 12.0 - 0.05 ? (whole < 0.35 && !blink ? 0.25 : 1.0) : 0.12);
    ink += CrtGlyph(588818756, (p - vec2(0.1450, 0.8550)) / 0.0180) + CrtGlyph(589284913, (p - vec2(0.4410, 0.8550)) / 0.0180);
  }
  else if (page == 10)
  {
    // The navigation: the streets round the car, its own way up. uPaint.x is where it is, uSeed where it is bound for, or
    // below nought. The way there comes from the game's own junctions (radar3d.cpp).
    const float kCells = 26.0; // over the picture's height
    vec2 me = CrtPlace(speed), q = p - vec2(0.5, 0.60);
    float turn = heading * 0.01745329252;
    vec2 ahead = vec2(sin(turn), -cos(turn)), right = vec2(cos(turn), sin(turn));
    vec4 land = CrtStreets(me + (right * q.x - ahead * q.y) * kCells);
    float soft = clamp(gCrtSoft * kCells * 0.6, 0.05, 0.45);
    dim += 0.80 * smoothstep(0.5 - soft, 0.5 + soft, land.r) + 0.45 * land.g * step(0.5, fract((p.x + p.y) * 26.0));
    dim += 0.60 * land.b * step(0.72, fract(p.y * 24.0 + 0.10 * sin(p.x * 40.0)));
    ink += 0.34 * (1.0 - smoothstep(0.5 * soft, 0.5 * soft + 0.14, abs(land.r - 0.5)));
    ink += smoothstep(0.5 - soft, 0.5 + soft, land.a) * (1.05 + 0.15 * sin(clock * 5.0));
    vec2 edge = vec2(0.5 * max(aspect, 1.0), 0.5) - 0.085;
    float metres = -1.0;
    if (uSeed >= 0.0)
    {
      vec2 off = CrtPlace(uSeed) - me;
      metres = length(off) * 4.15;
      vec2 mark = clamp(vec2(dot(off, right), -dot(off, ahead)) / kCells + vec2(0.0, 0.10), -edge, edge) - vec2(0.0, 0.10);
      float away = length(q - mark);
      ink = ink * smoothstep(0.045, 0.065, away) + CrtFill(abs(away - 0.036) - 0.009) + CrtFill(away - 0.014) * (blink ? 1.0 : 0.0);
    }
    // North, on the edge.
    vec2 north = vec2(-ahead.x, ahead.y);
    vec2 at0 = (q + vec2(0.0, 0.10) - north * min(edge.x / max(abs(north.x), 1e-3), edge.y / max(abs(north.y), 1e-3))) / 0.0150 + vec2(2.5, 3.0);
    float plate = step(-1.0, at0.x) * step(at0.x, 6.0) * step(-1.0, at0.y) * step(at0.y, 7.0);
    ink = mix(ink, CrtGlyph(597347889, at0), plate);
    dim *= 1.0 - plate;
    // The way that is left as the crow flies, in metres.
    vec2 d = (p - vec2(0.5 - edge.x - 0.02, 0.865)) / 0.0150;
    int left = int(metres);
    float wide = metres < 0.0 ? 18.0 : 30.0;
    plate = step(-1.5, d.x) * step(d.x, wide) * step(-1.5, d.y) * step(d.y, 7.5);
    ink *= 1.0 - plate;
    dim *= 1.0 - plate;
    if (metres < 0.0) { ink += plate * (CrtGlyph(520865327, d) + CrtGlyph(1025458704, d - vec2(6.0, 0.0)) + CrtGlyph(520553534, d - vec2(12.0, 0.0))); }
    else
    {
      float lit = (left >= 1000 ? CrtGlyph(CrtDigitDots((left / 1000) % 10), d) : 0.0) + (left >= 100 ? CrtGlyph(CrtDigitDots((left / 100) % 10), d - vec2(6.0, 0.0)) : 0.0);
      lit += (left >= 10 ? CrtGlyph(CrtDigitDots((left / 10) % 10), d - vec2(12.0, 0.0)) : 0.0) + CrtGlyph(CrtDigitDots(left % 10), d - vec2(18.0, 0.0)) + CrtGlyph(599447089, d - vec2(24.0, 0.0));
      ink += plate * lit;
    }
    // The car.
    float half0 = 0.42 * (q.y + 0.055);
    float arrow = max(abs(q.x) - half0, q.y - 0.040 + 0.55 * max(0.040 - abs(q.x), 0.0));
    ink *= smoothstep(0.004, 0.020, arrow);
    dim *= smoothstep(0.004, 0.020, arrow);
    ink += 1.15 * CrtFill(arrow);
  }
  else if (page == 11)
  {
    // The tank's own: the hull from above, its front up, and where the gun points over it. uPaint.x is the turret's turn
    // against the hull in degrees, to the right.
    vec2 q = p - vec2(0.5, 0.53);
    float turn = speed * 0.01745329252;
    vec2 to = vec2(sin(turn), -cos(turn)), side = vec2(-to.y, to.x);
    vec2 g = vec2(dot(q, side), dot(q, to)); // in the turret's own axes: to its right, ahead
    for (int k = 0; k < 12; k++)
    {
      float a = float(k) * 0.52359877560;
      vec2 ray = vec2(sin(a), -cos(a));
      dim += CrtLine(q, ray * (k % 3 == 0 ? 0.415 : 0.435), ray * 0.455, 0.004) * 1.3;
    }
    // The tracks with their links, and the hull between them.
    float track = CrtFill(max(abs(abs(q.x) - 0.165) - 0.045, abs(q.y) - 0.30));
    dim += track * (fract(q.y * 18.0) < 0.55 ? 1.9 : 0.9);
    float hull = max(abs(q.x) - 0.115, abs(q.y) - 0.275);
    ink += CrtFill(abs(hull) - 0.007) * 0.75;
    // Its front: a broad arrowhead.
    vec2 nose = q + vec2(0.0, 0.225);
    ink += CrtFill(max(abs(nose.x) - 0.065 - 0.9 * nose.y, abs(nose.y) - 0.030)) * 0.85;
    // The turret and its gun, over the hull.
    float body = length(g * vec2(1.0, 0.92)) - 0.098;
    float gun = max(abs(g.x) - 0.017, abs(g.y - 0.215) - 0.170);
    float muzzle = max(abs(g.x) - 0.030, abs(g.y - 0.372) - 0.024);
    float over = min(min(body, gun), muzzle);
    ink *= smoothstep(0.006, 0.022, over);
    dim *= smoothstep(0.006, 0.022, over);
    ink += 1.10 * CrtFill(min(gun, muzzle)) + CrtFill(abs(body) - 0.008) + 0.30 * CrtFill(body);
    ink = min(ink, 1.15);
    // The turn in degrees, in the corner.
    int off = int(abs(speed) + 0.5);
    vec2 d = (p - vec2(0.055, 0.055)) / 0.0165;
    ink += (off >= 100 ? CrtGlyph(CrtDigitDots(off / 100), d) : 0.0) + (off >= 10 ? CrtGlyph(CrtDigitDots((off / 10) % 10), d - vec2(6.0, 0.0)) : 0.0) +
           CrtGlyph(CrtDigitDots(off % 10), d - vec2(12.0, 0.0));
  }
  else
  {
    // Nothing but the speed.
    ink += CrtNumber(speed, p, vec2(0.18, 0.10), 0.56);
    ink += CrtGlyph(590236209, (p - vec2(0.6045, 0.7900)) / 0.0170) + CrtGlyph(599447089, (p - vec2(0.7065, 0.7900)) / 0.0170) + CrtGlyph(35787024, (p - vec2(0.8085, 0.7900)) / 0.0170) + CrtGlyph(589284913, (p - vec2(0.9105, 0.7900)) / 0.0170);
    ink += CrtBox(p, vec2(0.12, 0.835), vec2(0.45, 0.845)) * 0.6 + CrtBox(p, vec2(1.15, 0.835), vec2(1.48, 0.845)) * 0.6;
  }
  float light = min(ink, 1.15) + dim * 0.28;
  // The tube: the picture's faint own light, its lines (gone where they are finer than the pixels), a band of brightness that
  // rolls down, the corners rounded off and darker.
  float lines = 1.0 - 0.34 * (0.5 + 0.5 * cos(uv.y * 6.28318530718 * 72.0)) * (1.0 - smoothstep(0.25, 0.55, pixel * 72.0));
  float roll = 1.0 + 0.16 * smoothstep(0.80, 1.0, fract(clock * 0.19 - uv.y));
  float snow = hurt * 0.26 * CrtNoise(floor(uv * vec2(110.0, 72.0)) + fract(clock) * 61.0);
  vec2 edge = abs(face - 0.5) * 2.0;
  vec2 round = max(edge - vec2(0.80, 0.76), 0.0) / vec2(0.20, 0.24);
  float inside = 1.0 - smoothstep(0.80, 1.0, length(round));
  float corner = 1.0 - 0.38 * dot(edge * edge, vec2(0.5));
  light = (light + 0.055 + snow) * lines * roll * corner * inside * (1.0 - 0.05 * fract(clock * 25.0));
  light *= 1.0 - hurt * 0.75 * step(0.90, CrtNoise(vec2(floor(clock * 17.0), 5.0)));
  // All of the beam on a line while it opens.
  light = mix(1.3, light, smoothstep(0.0, 0.7, open)) * min(1.0, power * 4.0);
  // Where it is brightest the phosphor goes towards white.
  return tone * light + vec3(0.30) * smoothstep(0.75, 1.15, light) * light;
}

void main()
{
// One derivative pair per fragment before any branch/discard: lamp shadows read this facet normal.
#if !defined(REG2_LOW)
  {
    vec3 gn = cross(dFdx(vWorld), dFdy(vWorld));
    gFacetNormal = dot(gn, gn) > 1e-24 ? normalize(gn) : normalize(vNrm);
  }
#endif
  if (uShadowPass > 0.5)
  {
// A body fades in at the edge of the game's drawing range (uFade); its shadow has to fade over the same band. A
// full-strength depth write from a still-transparent body put a shadow on the street before the body existed. A
// world-space hash gives the depth pass a stable stipple; the shadow kernels' PCF softens the holes.
    if (uFade < 0.999)
    {
      float d = fract(sin(dot(vWorld.xy, vec2(12.9898, 78.233))) * 43758.5453);
      if (d >= uFade) { discard; }
    }
// A foliage card is cut out in the depth pass too (uHasTexture 2 = the leaf atlas), so a tree throws the shadow
// of its leaves instead of the shadow of a rectangle. Cars and peds keep their sheet at 1: their sheets are
// sprite pages and a transparent texel there is not a hole in the body.
    if (uHasTexture > 1.5 && vUv.x >= 0.0 && texture(uSheet, vUv).a < 0.4) { discard; }
    REG2_OUT_COLOUR(vec4(1.0)); return;
  }
  if (uReflectionClipOn > 0.5 && vWorld.z < uReflectionClipZ) { discard; }
  vec4 texel = vec4(0.0);
// A negative u says this face is not part of a sprite: a car's glass, tyres and lamps keep their material colour.
// A painted panel of a car samples the game's own sprite, its uv projected from the model-space vertex.
  bool planPaint = uPlanTex > 0.5 && uPlanPaint > 0.5;
// A canopy car's dome glass panes carry the sprite's plan uv (build_car.py bake_plan_uv): they wear the art's own
// glass band (the dome's shading, the windscreen rows), where every other car's glass has no uv and keeps its tint.
  bool glassArt = uGlass > 0.5 && vUv.x >= 0.0 && uPlanTex < 0.5 && uHasTexture > 0.5;
  vec2 spriteUv = planPaint ? PlanUv(vPaintLocal, vLocalNrm) : vUv;
  vec4 rimUv = (planPaint && uRimOn > 0.5) ? PlanRimUv(vPaintLocal, vLocalNrm) : vec4(0.0);
  bool bumperFace = uBumper > 0.5;
// The tyre's uv is its tread (build_car.py: round the wheel, across the width), so the tyre must not read the
// sprite sheet through it: it keeps its material colour and the detail tile does its pattern.
  bool tyreMat = uMatKind > 0.5 && uMatKind < 1.5;
  if (bumperFace)
  {
    texel = texture(uDetail, vUv);
  }
  else if (uHasTexture > 0.5 && !tyreMat && uMatKind < 9.5 && (planPaint || (vUv.x >= 0.0 && (uGlass < 0.5 || glassArt))))
  {
    // The flanks and the ends read the rim bands (the side of the body the sprite draws just inside its
    // silhouette) instead of the plan; only the top faces sample the sprite itself.
// A car whose sprite gave no rim bands still has flanks to paint, and the plan stretched over a side is the
// smear of the roof's art: without a band, a side or an end wears the lacquer colour the sprite's paint cluster
// measured, which the level's light then shades like any other panel.
    bool noBand = rimUv.z < 0.5 && abs(normalize(vLocalNrm).y) < 0.55 && dot(uPaint, uPaint) > 1e-4;
    if (noBand) { texel = vec4(mix(uPaint, texture(uSheet, spriteUv).rgb, 0.18), 1.0); }
    else if (rimUv.z > 1.5) { texel = texture(uEndTex, rimUv.xy); }
    else if (rimUv.z > 0.5) { texel = texture(uRimTex, rimUv.xy); }
    else { texel = texture(uSheet, spriteUv); }
// Above the band the face has no art of its own: the sprite is a photograph of the roof, and its band is only a
// few texels tall. Stretched over a whole flank that band drew vertical stripes along the car (one column of the
// sprite smeared up the side). So above the band the colour is the average of the strip's last row of texels
// across a few rows of the sprite — a smooth panel the light can shade, with the band's own pixels still at the
// sill where the sprite really drew them, and the top of the falloff at the roof line.
#if !defined(REG2_LOW)
    if (rimUv.w > 0.0)
    {
      float panel = smoothstep(0.10, 0.78, rimUv.w);
      vec3 acc = texel.rgb;
      if (rimUv.z > 1.5)
      {
        float step_u = uPlanTexel.x;
        for (int i = 1; i <= 3; i++)
        {
          acc += texture(uEndTex, rimUv.xy + vec2(float(i) * step_u, 0.0)).rgb;
          acc += texture(uEndTex, rimUv.xy - vec2(float(i) * step_u, 0.0)).rgb;
        }
      }
      else
      {
// The band runs along the body, so a narrow average keeps whatever the sprite painted there — a long bus's
// rows of windows and stripes — smeared up the flank as vertical bars. Average a window in the art's own
// texels (fine + wide taps), which is the body's colour rather than a column of its picture.
        float step_v = uPlanTexel.y;
        acc *= 5.0;
        for (int i = 1; i <= 3; i++)
        {
          acc += texture(uRimTex, rimUv.xy + vec2(0.0, float(i) * step_v)).rgb * 2.0;
          acc += texture(uRimTex, rimUv.xy - vec2(0.0, float(i) * step_v)).rgb * 2.0;
        }
        for (int i = 1; i <= 4; i++)
        {
          acc += texture(uRimTex, rimUv.xy + vec2(0.0, float(i * 5) * step_v)).rgb;
          acc += texture(uRimTex, rimUv.xy - vec2(0.0, float(i * 5) * step_v)).rgb;
        }
        acc /= 25.0;
      }
      if (rimUv.z > 1.5) { acc /= 7.0; }
      texel.rgb = mix(texel.rgb, acc, panel);
    }
#endif
    // A sprite sheet is transparent around the art: cutting it keeps the sprite's own silhouette. A plan face
    // lands on such a corner now and then, and there the paint colour is the honest answer, not a hole.
    if (texel.a < 0.4 && uPlanTex < 0.5) { discard; }
// The body paint wears the sprite's averaged paint colour as a lacquer: the class map says which pixels are
// paint, so the windows, stripes, decals and lamps keep the sprite's own pixels (a car stays recognisable) while
// the flat panels stop being a magnified picture — one colour, with only the sprite's broad shading kept.
#if !defined(REG2_LOW)
    if (planPaint && rimUv.z < 0.5 && abs(normalize(vLocalNrm).y) >= 0.55)
    {
      vec4 clsLacquer = texture(uClassTex, spriteUv);
      float baseLum = max(dot(uPaint, vec3(0.299, 0.587, 0.114)), 0.05);
      float texLum = dot(texel.rgb, vec3(0.299, 0.587, 0.114));
// A sprite the analyser could not split into paint/glass (no class map: alpha 0) still has panels: a pixel near
// the paint's own brightness is paint and a dark one is a window or a shadow, so the panel gets the same lacquer
// instead of the sprite's magnified photograph. Turn 384: the class map's paint channel is the pixel's own paint
// weight (AnalyzeCarSpritePaint's material model), so the lacquer blends by how much paint the pixel is — a full
// paint pixel takes the lacquer, a highlight or a trim pixel beside it keeps part of its own art.
      float paintMask = clsLacquer.a > 0.5 ? smoothstep(0.35, 0.65, clsLacquer.g)
          : ((texLum > 0.60 * baseLum && texLum < 1.70 * baseLum) ? 1.0 : 0.0);
      if (paintMask > 0.01)
      {
        float shade = clamp(texLum / baseLum, 0.70, 1.35);
        vec3 lacquer = uPaint * mix(0.86, 1.10, clamp((shade - 0.70) / 0.65, 0.0, 1.0));
        texel.rgb = mix(texel.rgb, lacquer, 0.90 * paintMask);
      }
    }
#endif
// No unsharp mask and no saturation boost here: the sprite is upscaled four times with Lanczos-3 at load
// (see SpriteTexture) and linearly filtered, so its curves arrive sharp and the mask would only add halos.
  }
  vec3 albedo = texel.a >= 0.4 ? texel.rgb : uColour;
  if (uMatKind > 9.5) { albedo = vec3(0.018, 0.022, 0.020); }
// Faint patterns on the car parts that have no sprite uv: tyre tread and sidewall, ribbed lamp lenses, matte
// plastic grain on the trim. Kept low so the sampled palette colour still rules the look.
#if !defined(REG2_LOW)
  if (uMatKind > 0.5)
  {
    if (uMatKind < 1.5)
    {
      float side = abs(normalize(vLocalNrm).x);
// A tyre with no uv at all (the tank's track rollers: build_car.py has no wheel centre to run the tread round)
// keeps the procedural tread even when the tile loaded.
      if (uCloth < 0.001 || vUv.x < -0.5)
      {
        float ang = atan(vPaintLocal.y, vPaintLocal.z);
        float tread = 0.91 + 0.09 * sin(ang * 18.0 + vPaintLocal.x * 70.0);
        albedo *= mix(tread, 1.0, smoothstep(0.35, 0.65, side));
      }
      albedo *= 1.0 + 0.06 * smoothstep(0.55, 1.0, side);
    }
    else if (uMatKind < 2.5)
    {
      // Turn 1202: a headlamp is clear glass before a silvered bowl, whatever pixel of the sprite its colour came from.
      if (uModern > 0.5)
      {
        float lens = dot(albedo, vec3(0.299, 0.587, 0.114));
        albedo = mix(albedo, vec3(0.93, 0.90, 0.80) * clamp(0.55 + 0.6 * lens, 0.60, 1.0), 0.85);
      }
      albedo *= 0.94 + 0.06 * sin(vPaintLocal.x * 210.0 + vPaintLocal.y * 40.0);
    }
    else if (uMatKind < 3.5)
    {
      albedo *= 0.86 + 0.14 * sin(vPaintLocal.x * 210.0);
    }
    else if (uMatKind < 4.5)
    {
      if (uCloth < 0.001)
      {
        float grain = sin(vPaintLocal.x * 120.0) * sin(vPaintLocal.y * 150.0) * sin(vPaintLocal.z * 130.0);
        albedo *= 1.0 + 0.05 * grain;
      }
    }
    else if (uMatKind < 5.5)
    {
      // Metallic flake under the lacquer: a faint grain in the model space, faded out once a texel footprint
      // grows past it so it does not shimmer at a distance. The car_paint tile replaces it when it loaded.
      if (uCloth < 0.001)
      {
        vec3 q = floor(vPaintLocal * 340.0);
        float flake = fract(sin(dot(q, vec3(12.9898, 78.233, 37.719))) * 43758.5453);
        float foot = fwidth(vPaintLocal.x) + fwidth(vPaintLocal.y) + fwidth(vPaintLocal.z);
        float fade = 1.0 - smoothstep(0.004, 0.012, foot);
        albedo *= 1.0 + (flake * 0.055 - 0.0275) * fade;
      }
    }
  }
#endif
// The cars' own tiling detail tiles (tools/atlas/detail_textures.py -> car_paint, car_tyre, car_trim.rgba, unit 11):
// the tile stores a grey delta around 0.5 and uCloth is the swing the runtime set for the material, so a texel of
// 0.5 leaves the colour alone and mipmapping to the tile's mean fades it out at a distance. Paint and trim carry no
// uv to spare (theirs is the sprite atlas), so their tile uv is a planar projection of the model position on the
// plane the face looks at; the tyre's uv is the tread the wheel carries (build_car.py).
#if !defined(REG2_LOW)
  if (uMatKind > 0.5 && uCloth > 0.001)
  {
    vec3 an = abs(normalize(vLocalNrm));
    vec2 duv;
    float swing = uCloth;
    if (uMatKind < 1.5)
    {
// A tyre without a tread uv (u < 0) takes no tile: the procedural tread above covers it.
      duv = max(vUv, vec2(0.0));
      swing *= (vUv.x < -0.5 ? 0.0 : 1.0) * (1.0 - smoothstep(0.35, 0.65, an.x));
    }
    else
    {
      duv = (an.x > an.y && an.x > an.z) ? vPaintLocal.yz : (an.y > an.z ? vPaintLocal.xz : vPaintLocal.xy);
// Trim and underbody: the grain tile at 12.5 cm; paint: the flake tile at 6.25 cm of the car (a quarter of the
// model's unit, a texel is about a millimetre of the coat).
// A hand weapon's material (uMatKind 6): its tile at 13 cm, as the trim's.
      duv *= (uMatKind < 4.5 || uMatKind > 5.5) ? 32.0 : 16.0;
    }
// All three channels: the cars' and the pedestrians' tiles are grey, a weapon's material tile carries its colour
// (rust on the tank, the grain of the walnut).
    albedo *= 1.0 + (texture(uDetail, duv).rgb - 0.5) * swing;
  }
#endif
// Glass: the sprite's own window pixels, pulled a little towards the glass's dark tint, with the sky's colour
// on top by a Schlick fresnel at a grazing angle. The tint and the reflection are kept small on purpose: a
// windscreen is one flat face, so it sits inside the fresnel's bright end all at once and the whole window
// turns into the same pale slab the art never had — the sprite draws its windows dark, and that is what a car
// in this street is supposed to look like. The level's light still shades it below (Shade), as the body is.
// Glass per pixel: the faces the model builds as glass are glass, and the class map only turns a paint face into
// glass where the sprite draws a dark window (a mesh that kept the screens inside its paint range). A bright
// pixel over a glass face is not allowed to turn it back into paint: on the bodies whose plan rows under the
// screen hold the radiator grille, that rule painted the grille straight onto the windscreen.
  bool glassFace = uGlass > 0.5;
  float glassSolid = 0.0; // how much of a clear pane a crack has turned white
#if !defined(REG2_LOW)
  if (planPaint && abs(normalize(vLocalNrm).y) >= 0.55)
  {
    vec4 cls = texture(uClassTex, spriteUv);
    float texLum = dot(texel.rgb, vec3(0.299, 0.587, 0.114));
    if (uGlass < 0.5 && cls.r > 0.5 && texLum < 0.32) { glassFace = true; }
  }
#endif
  if (glassFace)
  {
// A screen is the glass material's own smoked tint on every face of it (the sprite's plan never goes on glass):
// side windows have no art in a top-down sprite at all, and a screen that read the plan showed whatever rows of
// the picture happened to project under it (a grille, a bumper, a headlight). A canopy's glass panes are the
// exception: they lie over the dome whose top-down art the sprite really draws, so they wear that art's pixels.
    albedo = glassArt && texel.a >= 0.4 ? texel.rgb : uColour;
// Near-black glass: the art's canopy hue stays as a hint (the sprite's remap colours the windows), the pane
// itself is a dark solid — the shine is the reflection added after Shade, not a pale albedo (turn 418).
    albedo = mix(albedo, vec3(0.015, 0.018, 0.024), (glassArt ? 0.55 : 0.72) * (uModern > 0.5 ? 1.0 : 0.45));
  }
// Pedestrian detail: the sprite gives a body eight flat palette colours and a 16x18 pixel sprite cannot hold pores,
// a weave, strands or grain. Those are the renderer's own tiling textures now (tools/atlas/detail_textures.py ->
// assets/atlases/ped_skin.rgba, ped_cloth.rgba, ped_hair.rgba, ped_leather.rgba): models3d_draw.cpp picks the tile
// for the material slot (skin, cloth, hair, leather) and binds it to uDetail, the model carries the uv that runs over
// it in tiles (build_ped.py: UV_DENSITY 16 per metre), and uCloth is only how strongly the texel modulates the
// palette colour (1 cloth, 0.6 shoes, 0 no tile). Nothing is calculated from the vertex position here any more: the
// pattern is the texture, so it is the same one the renderer draws on every body (turn 426).
#if !defined(REG2_LOW)
  if (uCloth > 0.001 && uMatKind < 5.5)
  {
    albedo *= mix(vec3(1.0), texture(uDetail, vUv).rgb, uCloth);
  }
#endif
#if !defined(REG2_LOW)
  // Turn 1204: hair. A cut is a smooth shell, and read as moulded plastic. Its surface is strands (or cropped stubble, or
  // curls) now: a relief that leans the normal (hairLean), a tone for every lock, and an outline that frays.
  bool hair = uSelfLit > 0.5 && uMatKind < -1.5 && uMatKind > -5.5;
  vec3 hairLean = vec3(0.0);
  if (hair)
  {
    vec3 at = vPaintLocal;
    float relief, tone, fray, deep;
    float foot = length(fwidth(at));
    if (uMatKind > -2.5 || uMatKind < -4.5)
    {
      // Cut in locks of their own (-2), the model's uv runs along them. A combed cut (-5) has only a flat one: there the
      // strands fall from the crown, round the axis of the head, with a slow swing. The place on the circle is a point of
      // the noise, so there is no seam at the back.
      vec3 run = vec3(vUv.x, 0.0, vUv.y * 1.2);
      if (uMatKind < -4.5)
      {
        vec2 off = vec2(at.x, at.z - 0.002);
        float r = length(off), down = (at.y - r * 0.7) * 16.0;
        float swing = (CoatNoise(vec3(at.x * 130.0, down * 2.2, at.z * 130.0)) - 0.5) * 0.30;
        vec2 dir = off / max(r, 1e-5);
        run = vec3((dir + vec2(-dir.y, dir.x) * swing) * 0.36, down);
      }
      float broad = CoatNoise(run * vec3(24.0, 24.0, 1.1) + 3.0);
      float lock = CoatNoise(run * vec3(95.0, 95.0, 1.7) + 11.0);
      float strand = CoatNoise(run * vec3(300.0, 300.0, 2.6) + 23.0);
      float near = 1.0 - smoothstep(0.00020, 0.00060, foot);
      strand = mix(0.5, strand, near);
      relief = broad * 0.8 + lock * 0.5 + strand * 0.22;
      tone = 0.66 + 0.24 * broad + 0.24 * lock + 0.34 * strand;
      fray = mix(lock, CoatNoise(run * vec3(300.0, 300.0, 9.0) + 41.0), 0.6);
      deep = 0.00070;
    }
    else if (uMatKind > -3.5)
    {
      float near = 1.0 - smoothstep(0.00025, 0.00080, foot);
      float stub = mix(0.5, CoatNoise(at * vec3(1900.0, 900.0, 1900.0)), near);
      relief = stub * 0.5 + CoatNoise(at * 420.0) * 0.5;
      tone = 0.72 + 0.50 * stub + 0.16 * CoatNoise(at * 130.0);
      fray = stub;
      deep = 0.00045;
    }
    else
    {
      vec3 turn = at + 0.0016 * vec3(CoatNoise(at * 310.0), CoatNoise(at * 310.0 + 7.0), CoatNoise(at * 310.0 + 19.0));
      float curl = 1.0 - abs(2.0 * CoatNoise(turn * 420.0) - 1.0);
      float small = mix(0.5, 1.0 - abs(2.0 * CoatNoise(turn * 980.0) - 1.0), 1.0 - smoothstep(0.00020, 0.00070, foot));
      relief = curl * 1.0 + small * 0.6;
      tone = 0.36 + 0.50 * curl + 0.44 * small;
      fray = CoatNoise(at * 900.0);
      deep = 0.00110;
    }
    albedo *= tone;
    vec3 hn = normalize(vNrm), hv = normalize(uEye - vWorld);
    float ndv = abs(dot(hn, hv));
    if (fray > 0.30 + ndv * (abs(uMatKind + 4.0) < 0.5 ? 2.2 : 3.0)) { discard; }
    vec3 px = dFdx(vWorld), py = dFdy(vWorld);
    vec3 r1 = cross(py, hn), r2 = cross(hn, px);
    float det = dot(px, r1);
    hairLean = -sign(det) * deep * (dFdx(relief) * r1 + dFdy(relief) * r2) / max(abs(det), 1e-14);
    hairLean *= min(1.0, 0.7 / max(length(hairLean), 1e-4));
  }
#endif
// The shade baked into a pedestrian (build_ped.py, bake_shade): how much of the sky a point of the body sees — under
// the chin, in the folds, at the roots of the hair. It comes as the length of the model's normal, and falls a little
// warm, the way light that has bounced off skin and cloth does.
  if (uSelfLit > 0.001)
  {
    float sky = length(vLocalNrm);
    if (abs(uMatKind + 1.0) < 0.5)
    {
// Skin (uMatKind -1): four fifths of the range are the shade, what is over them the blood under the skin (the cheeks, the
// nose, the ears), and light that has gone through flesh falls redder still.
      sky *= 1.25;
      albedo *= mix(vec3(1.0), vec3(1.05, 0.80, 0.78), clamp((sky - 1.0) * 4.0, 0.0, 1.0));
      albedo *= pow(vec3(clamp(sky, 0.05, 1.0)), vec3(0.78, 1.08, 1.18));
    }
    else
    {
#if !defined(REG2_LOW)
      // The short hair along a hairline (-6, the part behind it how dark the hair is beside the skin): it ends in the hair's
      // own brown, not in black, which drew a line round the forehead.
      float root = uMatKind < -5.5 ? clamp((-6.0 - uMatKind) * 2.8, 0.0, 1.0) : 0.0;
      if (root > 0.0) { sky = root + (1.0 - root) * smoothstep(0.10, 1.0, sky); }
#endif
      albedo *= pow(vec3(clamp(sky, 0.05, 1.0)), vec3(0.90, 1.04, 1.10));
    }
  }
#if !defined(REG2_LOW)
// An authored street object (the phone booth) has loose texels of its own, so its grime is procedural: a
// blocky grain of small cells, vertical streaks running down from the hood, and the darkening a wall takes
// where it meets the pavement and up under the lip. Kept faint: the models carry their own panels and edges, and
// strong streaks drew wood grain over them.
  if (uGrime > 0.5)
  {
    vec3 cell = floor(vLocal * vec3(120.0, 100.0, 120.0));
    float grain = fract(sin(dot(cell, vec3(12.9898, 78.233, 37.719))) * 43758.5453);
    vec3 col2 = floor(vLocal * vec3(95.0, 5.0, 95.0));
    float streak = fract(sin(dot(col2, vec3(93.989, 67.345, 11.111))) * 24634.6345);
    float grime = (0.94 + 0.08 * grain) * (1.0 - 0.09 * smoothstep(0.55, 1.0, streak));
    float foot = mix(0.72, 1.0, smoothstep(0.0, 0.12, vLocal.y));
    float lip = mix(0.80, 1.0, 1.0 - smoothstep(0.33, 0.50, vLocal.y));
    albedo *= grime * foot * lip;
  }
#endif
// A lens the game's own damage has already smashed: the lamp goes dark and loses its shine, where the car's
// `mDamagedAreas` says so. Only the glass or lamp materials (the translucent ones) are touched.
// Turn 1125: uLampBroken has a bit for each lamp: 1 and 2 smashed, 4 and 8 without light, the first of either at +x.
  float lampGlow = uGlow;
  if (uLampBroken > 0.5)
  {
    float lampBit = vLocal.x > 0.0 ? 1.0 : 2.0;
    bool smashed = mod(floor(uLampBroken / lampBit + 0.01), 2.0) > 0.5;
    if (smashed) { albedo *= 0.16; }
    if (smashed || mod(floor(uLampBroken / (lampBit * 4.0) + 0.01), 2.0) > 0.5) { lampGlow = 0.0; }
  }
// Damage: the sprite's own folds and burnt patches (vDent), with scratches through them in model space
// (vPaintLocal, before the door rotation, so a scratch stays on the door while it swings), converted to the level's
// axes and scale; the per-instance seed keeps two cars of the same model from wearing the same scratches. World
// space made the pattern slide over the body every frame the car moved or turned.
#if defined(REG2_LOW)
  if (uGlass < 0.5 && vDent.y != 1.0) { albedo *= vDent.y; }
#else
// Only where the sprite's own damage art is (vDent, from the vertex stage): its dark folds and burnt patches darken the
// paint and take its colour, its light ones show bare metal, and the deeper the fold the more scores run through it.
  float dented = smoothstep(0.02, 0.35, vDent.x);
  if (uGlass < 0.5 && vDent.y != 1.0)
  {
    float grey = dot(albedo, vec3(0.299, 0.587, 0.114));
    albedo = mix(albedo, vec3(grey), clamp((1.0 - vDent.y) * 0.75, 0.0, 0.6)) * min(vDent.y, 1.0);
    albedo = mix(albedo, vec3(0.62, 0.61, 0.59), clamp((vDent.y - 1.12) * 0.8, 0.0, 0.5));
  }
  if (dented > 0.0)
  {
    vec3 pLocal = vec3(vPaintLocal.x, -vPaintLocal.z, vPaintLocal.y) * uScale;
    vec2 q = vec2(pLocal.x + pLocal.y * 0.6 + uSeed * 17.0, pLocal.z * 2.3 - pLocal.y * 0.4 + uSeed * 9.0) * 11.0;
    float row = floor(q.y);
    float seed = fract(sin(row * 12.9898) * 43758.5453);
    float dash = step(0.86, fract(q.x * 0.55 + seed));
    float lane = step(0.70, fract(row * 0.31 + seed * 3.0));
// Broken up along the row so a scratch reads as a score in the paint, not as a barcode down the whole body.
    float gap = step(0.45, fract(q.x * 0.13 + seed * 7.0));
    float scratch = dash * lane * gap;
    albedo = mix(albedo, albedo * 0.40 + vec3(0.24, 0.23, 0.21), scratch * dented * 0.70);
  }
  // Cracked glass: the game's own `WindshieldDamage_4` bit (uCrack) is the windscreen alone, so only a pane that looks
  // ahead is smashed: cracks run out from the place that was hit, broken rings go round it, and the glass turns milky.
  if (uGlass > 0.5 && uCrack > 0.5 && normalize(vLocalNrm).z < -0.30)
  {
    vec2 c = vec2(vLocal.x - (uSeed - 0.5) * 0.16, vLocal.y - uPlanSize.z * 0.80);
    float r = length(c), a = atan(c.y, c.x);
    float ray = abs(sin(a * 6.5 + sin(r * 60.0 + uSeed * 6.0) * 0.35)) * r;
    float ring = abs(fract(r * 26.0 + sin(a * 5.0) * 0.22) - 0.5) / 26.0;
    float broken = step(0.35, fract(sin(floor(r * 26.0) * 7.1 + floor(a * 4.1) * 3.7) * 43.7));
    float wide = max(fwidth(vLocal.x) + fwidth(vLocal.y), 0.0006);
    float crack = max(1.0 - smoothstep(0.0009, 0.0009 + wide, ray / 6.5), (1.0 - smoothstep(0.0006, 0.0006 + wide, ring)) * broken * step(r, 0.13));
    float milk = 0.10 + 0.30 * (1.0 - smoothstep(0.0, 0.10, r));
    glassSolid = max(milk, crack * 0.75);
    albedo = mix(albedo, vec3(0.58, 0.61, 0.64), milk);
    albedo = mix(albedo, vec3(0.84, 0.87, 0.90), crack * 0.75);
  }
#endif
// The specular strength comes from the art: the bright pixels of the sprite (chrome, a lamp lens, a highlight the
// artist painted) throw the sun back, the dark ones (rubber, the shade under the car) do not. A specular map
// built from the sprite's own luminance — SceneSpecularMap in the shared shader core. A material with no sheet uv
// (chrome, rims, lamps, pedestrians) has texel = 0, so its own colour is what feeds the map: passing the zeroed
// texel gave every one of them the map's dark minimum.
#if !defined(REG2_LOW)
  // A burnt-out wreck (uMetal -1): charred metal with rust in patches, as its sprite is drawn, its mean colour kept.
  if (uMetal < -0.5)
  {
    vec3 q = vPaintLocal * 13.0;
    float rust = sin(q.x + 1.7 * sin(q.z * 0.8)) * sin(q.z + 1.3 * sin(q.y * 1.1 + q.x)) + 0.5 * sin(q.x * 2.7 + q.y * 3.1) * sin(q.z * 2.9 + q.x);
    float fine = sin(vPaintLocal.x * 95.0 + 3.0 * sin(q.z * 3.0)) * sin(vPaintLocal.z * 88.0 + 2.0 * sin(q.x * 3.7));
    albedo *= mix(vec3(0.74, 0.76, 0.80), vec3(1.62, 1.25, 0.96), smoothstep(-0.25, 0.85, rust + 0.25 * fine));
  }
#endif
  // reG2-3D (lacquer lift): a car's sprite is drawn already lit - its roof is the colour the artist meant the car to
  // have in daylight - and the top-down view shows it as it is. The model's panels are lit a second time by the scene,
  // which left a roof at half the brightness of its own picture (measured at noon: 0.41-0.61 of the lacquer strip).
  // The lacquer is lifted by what the scene takes, so that the body in the 3D view has the colour of its sprite.
  // The sky and the clear coat's reflections then lay a pale veil over it, which a yellow or an orange shows as olive
  // and beige: the lacquer was also taken away from its own grey by a quarter.
  // Turn 1027: with the thinner coat below there is no such veil, and the lift with that push made candy of the paint
  // in a street of grey stone: less of the one, and a little towards the grey instead of away from it.
  float coatDirt = 0.0;
  if (uMetal > 0.001 && uMetal <= 1.4)
  {
    float lacquerGrey = dot(albedo, vec3(0.299, 0.587, 0.114));
    float lacquerMax = max(albedo.r, max(albedo.g, albedo.b));
    float vivid = (lacquerMax - min(albedo.r, min(albedo.g, albedo.b))) / max(lacquerMax, 0.02);
    // Turn 1052: measured against the car's own sprite in the classic view, on the same paving at noon, dusk and night
    // (the ground reads the same in both views): the cars were a tenth to a fifth darker than their street and the vivid
    // paints a quarter greyer, so every car was the same dull brown beside tiles that kept their colour. The paint keeps
    // its sprite's colour now, and the lift is what the measurement asks for.
    // By night less: the moon is weak and shapes a body little, so the scene takes next to nothing for a lift to give
    // back, and the cars were a sixth brighter than their street after dark in all three levels (measured unlit, parked).
    vec2 lift = uModern > 0.5 ? vec2(mix(1.00, 0.90, smoothstep(0.45, 0.90, vivid)), mix(1.14, 1.02, uNight)) : vec2(1.02, 1.06);
#if defined(REG2_LOW)
    // The phone's flat light takes less from a body than the sun's shape does.
    if (uModern > 0.5) { lift.y = 0.92; }
#endif
#ifdef REG2_PATH_LIT
    // PATH TRACING: the traced light falls on a car as it falls on a tile and on the car's sprite, and takes next to
    // nothing that a lift has to give back: with the 1.34 of the plain view the cars were 1.4 times as bright as the paving.
    if (uModern > 0.5) { lift.y = 1.05; }
#endif
    albedo = max(mix(vec3(lacquerGrey), albedo, lift.x), vec3(0.0)) * lift.y;
#if !defined(REG2_LOW)
    // Sun-bleached and unevenly worn paint, dust that settles on what faces up, road dirt thrown up from the wheels
    // and rain streaks down the sides. How much of it there is differs from car to car (uSeed).
    if (uModern > 0.5)
    {
      vec3 p = vPaintLocal + uSeed * vec3(19.0, 7.0, 31.0);
      vec3 ln = normalize(vLocalNrm);
      float wear = 0.55 + 0.45 * fract(uSeed * 7.31);
      float broad = CoatNoise(p * 9.0);
      float patchy = broad * 0.6 + CoatNoise(p * 27.0) * 0.4;
      float fine = mix(0.5, CoatNoise(p * 110.0), 1.0 - smoothstep(0.003, 0.009, fwidth(p.x) + fwidth(p.y) + fwidth(p.z)));
      float high = clamp(vLocal.y / max(uPlanSize.z, 0.05), 0.0, 1.0);
      float side = 1.0 - smoothstep(0.35, 0.80, abs(ln.y));
      float splash = (1.0 - smoothstep(0.12, 0.30 + 0.34 * patchy, high)) * (0.45 + 0.55 * side);
      float streak = CoatNoise(vec3(p.x * 130.0, p.y * 6.0 + broad * 3.0, p.z * 130.0)) * 0.6 + CoatNoise(vec3(p.x * 47.0, p.y * 4.0 + broad * 5.0, p.z * 47.0)) * 0.4;
      streak = smoothstep(0.52, 0.92, streak) * side * smoothstep(0.15, 0.55, high);
      float settled = smoothstep(0.45, 0.85, patchy) * max(ln.y, 0.0);
      // Turn 1052: the tiles of the map carry no dirt of their own, so a car wears a trace of it and not a crust.
      coatDirt = clamp((splash * 0.75 + streak * 0.34 + settled * 0.30) * wear * (0.75 + 0.50 * fine) * 0.26, 0.0, 0.22);
      albedo *= 1.0 + (patchy - 0.5) * 0.07 * wear + (fine - 0.5) * 0.03;
      albedo = mix(albedo, vec3(0.200, 0.185, 0.155), coatDirt);
    }
#endif
  }
#if !defined(REG2_LOW)
  // Turn 1202: a car's bright metal is steel. Its colour came from the sprite's palest pixels, which are as often pink or
  // blue as grey; only a strong colour (gold, a painted rim) is the artist's own. What it mirrors is laid on below.
  bool carMetal = uModern > 0.5 && uMetal > 1.4 && uMetal < 3.5 && uSkyOpen.x > 0.0;
  vec3 steel = vec3(0.0);
  if (carMetal)
  {
    float grey = dot(albedo, vec3(0.299, 0.587, 0.114));
    float most = max(albedo.r, max(albedo.g, albedo.b));
    float hue = (most - min(albedo.r, min(albedo.g, albedo.b))) / max(most, 0.02);
    steel = mix(vec3(0.97, 0.985, 1.0) * mix(grey, 0.86, 0.6), albedo * 1.15, smoothstep(0.22, 0.45, hue));
    albedo = steel * 0.42;
  }
#endif
  vec3 specBase = texel.a >= 0.4 ? texel.rgb : albedo;
  float shine = SceneSpecularMap(specBase, uSpecStrength);
// A car's lacquer (uMetal of the painted panels) wears a clear coat, below: its highlights are the coat's own, so the
// broad lobe that only made the paint paler is taken down here and the lamps' lobe is tightened.
#if !defined(REG2_LOW)
  bool lacquered = uMetal > 0.001 && uMetal <= 1.4;
// The back of a car's outer panel, seen from inside through a gap of the lining: bare dark metal, no varnish.
  if (lacquered && dot(gFacetNormal, vNrm) * dot(gFacetNormal, uEye - vWorld) < 0.0)
  {
    albedo = vec3(0.030);
    shine = 0.0;
    lacquered = false;
  }
#else
  bool lacquered = false;
#endif
// Folded metal: the normals are the whole body's, so the folds take theirs from the moved surface itself.
  vec3 nrm = normalize(vNrm);
#if !defined(REG2_LOW)
  if (hair) { nrm = normalize(nrm + hairLean); }
  if (dented > 0.0)
  {
    vec3 fold = cross(dFdx(vWorld), dFdy(vWorld));
    if (dot(fold, fold) > 1e-20)
    {
      fold = normalize(fold);
      if (dot(fold, vNrm) < 0.0) { fold = -fold; }
      nrm = normalize(mix(normalize(vNrm), fold, dented * 0.8));
    }
  }
#endif
// Turn 1015: MODERN LIGHTING off is the original's flat light: no varnish, no chrome, no mirror in the glass. What is left
// is the original's own way to give a block its shape, a fixed shade for each way a face looks (the top full, the sides
// darker), here smooth because a body is round. A pedestrian carries its own shading.
  float faceShade = 1.0;
  float bodyAo = 1.0;
#if defined(REG2_LOW)
  bool flatLight = true; // the phone's shaders have no sun to shape a body with
#else
  bool flatLight = uModern < 0.5;
#endif
  if (flatLight)
  {
    if (uSelfLit < 0.001)
    {
      vec3 w = nrm * nrm;
      faceShade = w.x * (nrm.x > 0.0 ? 0.80 : 0.88) + w.y * (nrm.y > 0.0 ? 0.84 : 0.76) + w.z * (nrm.z > 0.0 ? 1.0 : 0.60);
    }
    lacquered = false;
    shine = 0.0;
  }
  if (uGlass < -0.5) { gHeadlampShare = 0.18; }
  if (uSelfLit > 0.001) { gRoundBody = 1.0; }
  if (uModern > 0.5)
  {
    if (uSkyOpen.x > 0.0)
    {
// The sky a car sees where it stands (its surroundings, frame3d.cpp SetCarSurroundings), and what its own body and the road
// under it hide: the sills, the wheels and the skirts are darker than the shoulders.
      gThinShell = 1.0;
      gStreetFill = 0.25; // turn 1052: 0.45 lit every side of a car as if it faced the lamp
      // Turn 1059: the tiles' own sky visibility at the car. It is a flat ground's, read at one point for the whole body: a
      // deck overhead took the sky from the flanks too, which look out at the open street, on top of the sun its shadow
      // takes. Driving into a shadow the whole car went out at once. A part of that loss, and a quarter of the shadow's, is
      // given back: the roof still darkens with the road, the body keeps its colour.
      gModelSky = mix(1.0, uSkyOpen.x - 0.01, mix(0.55, 0.80, clamp(nrm.z, 0.0, 1.0)));
      gShadeEase = 0.25;
      float up = clamp(vLocal.y / max(uPlanSize.z, 0.05), 0.0, 1.0);
      bodyAo = 1.0 - 0.38 * (1.0 - smoothstep(0.02, 0.50, up)) * (1.0 - clamp(nrm.z, 0.0, 1.0));
    }
#if !defined(REG2_LOW)
    if (lacquered || glassFace || (uMetal > 0.001 && uMetal < 3.5))
    {
      vec3 v = normalize(uEye - vWorld);
      gCoat = 1.0;
      gCoatDir = reflect(-v, dot(nrm, v) < 0.0 ? -nrm : nrm);
    }
#endif
  }
  // Turn 1140: what the surface mirrors seen straight on. The materials' strengths are painters' numbers, up to six tenths; a
  // real surface that is no metal has two to eight hundredths, and its polish says the rest.
  bool person = uSelfLit > 0.5;
  vec3 mirrorF0 = vec3(lacquered ? shine * 0.12 : clamp(shine * 0.42, 0.0, 0.25));
  float polish = lacquered ? 220.0 : uShininess;
  if (person && uSpecStrength < 0.15)
  {
    // Skin has a soft gloss of its own oil; cloth, hair and boots next to none, but for the edge the light runs along.
    bool skin = abs(uMatKind + 1.0) < 0.5;
    mirrorF0 = vec3(skin ? 0.045 : 0.040);
    polish = skin ? 22.0 : 6.0;
  }
  else if (person)
  {
    // Hair, leather, an eye: the strength is the material's own, not its colour's, or dark hair would have no shine at all.
    mirrorF0 = vec3(clamp(uSpecStrength * 0.25, 0.035, 0.15));
  }
  gHoldGlint = uSelfLit > 0.001;
#if !defined(REG2_LOW)
  if (hair || (person && uMatKind < -5.5))
  {
    // Turn 1204: next to no gloss: the strands break it up.
    mirrorF0 = vec3(0.012);
    polish = 2.0;
  }
  {
    vec3 turnX = dFdx(nrm), turnY = dFdy(nrm);
    gNormalTurn = dot(turnX, turnX) + dot(turnY, turnY);
  }
#endif
  vec3 lit = Shade(albedo, nrm, vWorld, mirrorF0, polish, bodyAo, faceShade);
#if !defined(REG2_LOW)
  // The sky and the street in a dull surface: hardly there straight on, and a pale rim where it turns from the eye. The
  // varnish, the metals and the glass have their sharp mirror below.
  if (uModern > 0.5 && !lacquered && !glassFace && uMetal <= 0.001)
  {
    vec3 rv = normalize(uEye - vWorld);
    vec3 rn = dot(nrm, rv) < 0.0 ? -nrm : nrm;
    float rough = SceneAlpha(polish);
    vec3 around = mix(uAmbientLight * uSunColour * 0.16 + min(gLampLight, vec3(1.2)) * 0.12, uSkyColour * 1.15 * gModelSky,
                      smoothstep(-0.55, 0.65, reflect(-rv, rn).z));
    float baked = uSelfLit > 0.001 ? clamp(length(vLocalNrm), 0.0, 1.0) : 1.0;
    vec3 rim = around * around * SceneSheen(mirrorF0, rough, dot(rn, rv)) * (bodyAo * baked * baked * (person && uMatKind < -1.5 ? 0.12 : person ? 0.62 : 0.8));
    if (gHoldGlint) { gGlint += rim; }
    else { lit = SceneAddGlint(lit, rim); }
  }
#endif
// The metallic sheen of a car's lacquer: the paint reflects the street it stands in — the sky above, the road
// below and the sun as a sharp glint — tinted by the paint's own colour (a metal's reflection carries the
// colour of the metal) and strongest at a grazing view, which is the Fresnel a metal shows. It is added to the
// level's own light rather than replacing it, so the car keeps matching the sprite the street is drawn with.
#if !defined(REG2_LOW)
  if (lacquered)
  {
// The clear coat: a thin colourless varnish that mirrors the street sharply and lets the paint through where it does
// not. It takes from the paint what it reflects (a mix, not a sum), so a glossy car is no paler than a matt one: the
// colour stays the sprite's, the gloss is in the edges of the reflection sliding over the panels.
    vec3 cn = nrm;
    vec3 cview = normalize(uEye - vWorld);
    if (dot(cn, cview) < 0.0) { cn = -cn; }
    vec3 cr = reflect(-cview, cn);
// Turn 1027: a varnish mirrors a twenty-fifth of what it faces, not a tenth: that tenth, everywhere and as sharp as
// glass, was the wax on every car. The dirt takes the mirror with it, and spreads the sun's glint.
    float cfres = 0.04 + 0.96 * pow(1.0 - max(dot(cn, cview), 0.0), 5.0);
    vec3 cenv = StreetMirror(cr);
// Dents and soot take the shine off with the paint.
    float gloss = (1.0 - 0.55 * dented) * clamp(vDent.y, 0.25, 1.0) * (1.0 - coatDirt);
#ifdef REG2_PATH_LIT
    gPathMirror = clamp(cfres * 0.60, 0.0, 0.30) * gloss;
    gPathKeep = 1.0 - gPathMirror;
    cenv = vec3(0.0);
#endif
    // Turn 1052: no more than three tenths of mirror at the grazing edge (was 0.45): the sky on a flank took the hour's
    // tint off the paint, and the street beside it has no mirror at all.
    // Turn 1202: mixed as light and not as screen colour, the varnish may have its whole Fresnel: nothing of it is left
    // straight on, where it was the wax, and the edges of the body carry the sky as they do in a traced picture.
#ifdef REG2_PATH_LIT
    lit = mix(lit, cenv, clamp(cfres * 0.60, 0.0, 0.30) * gloss);
#else
    cenv = StreetMirrorAt(cr, 0.12, 2.0);
    float mirror = clamp(cfres, 0.0, 0.42) * gloss;
    lit = sqrt(lit * lit * (1.0 - mirror) + cenv * cenv * mirror);
#endif
// The sun: a small hard glint with a faint halo of the varnish round it.
    float s = max(dot(cr, uSunDir), 0.0);
    lit += uSunColour * (pow(s, 420.0) * 0.55) * gloss * gSunReach * smoothstep(0.04, 0.30, uSunStrength);
    // The broad shine of the paint under the varnish, which shows how a panel curves.
    lit = SceneAddGlint(lit, uAmbientLight * uSunColour * (pow(s, 26.0) * 0.13 * gloss * gSunReach * smoothstep(0.04, 0.30, uSunStrength)));
    lit += gCoatLamps * gloss * 0.60;
  }
  else if (carMetal)
  {
    // Turn 1202: steel is its mirror: the bright sky over the houses and the darker street under them, a little blurred.
    vec3 mn = dot(nrm, uEye - vWorld) < 0.0 ? -nrm : nrm;
    vec3 mview = normalize(uEye - vWorld);
    vec3 mrefl = reflect(-mview, mn);
    vec3 env = StreetMirrorAt(mrefl, 0.20, 3.0);
    float sunLobe = gSunReach * smoothstep(0.04, 0.30, uSunStrength);
    float s = max(dot(mrefl, uSunDir), 0.0);
    vec3 f = mix(steel * steel, vec3(1.0), 0.6 * pow(1.0 - max(dot(mn, mview), 0.0), 5.0)) * 0.72 * mix(bodyAo, 1.0, 0.4);
    lit = sqrt(lit * lit + env * env * f);
    lit += uSunColour * (pow(s, 180.0) * 0.55 * sunLobe) + gCoatLamps * 0.9;
  }
  else if (uModern > 0.5 && uMetal > 0.001 && uMetal < 3.5)
  {
    vec3 mn = normalize(vNrm);
    if (dot(mn, uEye - vWorld) < 0.0) { mn = -mn; }
    vec3 mview = normalize(uEye - vWorld);
    vec3 mrefl = reflect(-mview, mn);
    float mndv = max(dot(mn, mview), 0.0);
    float mfres = 0.04 + 0.96 * pow(1.0 - mndv, 5.0);
    vec3 env = StreetMirror(mrefl);
// The sun's own reflection: a tight lobe on the mirrored direction (the clear coat's gloss), only while the sun
// is up and the panel faces it, plus a broad sheen over the sky.
// Turn 760: the lobe was 24 with a 1.15 sun — a 28-degree wide spot of more than a full sun colour added on top of
// the paint, which laid a blown white sheet over a horizontal bonnet at noon (the "over-lit" light the user asked
// to reduce). 64 is a clear-coat glint a few degrees wide and 0.90 keeps it under the highlight shoulder.
    float sunLobe = pow(max(dot(mrefl, uSunDir), 0.0), 64.0) * gSunReach;
    env += uSunColour * sunLobe * 0.90 + gCoatLamps * 1.5;
// A metal's mirror term is strong at every angle (its F0 is close to 0.5-0.8, not the 0.04 of a dielectric),
// and the Fresnel lifts it further at the grazing view. Turn 329: the lacquer is not a metal — the old formula
// (0.30 base, a third of the reflection plain white) lifted a sunlit bonnet by a quarter in white light and
// washed the pigment out: the sprite's copper read as pale salmon. The paint now reflects the street tinted by
// its own colour and mostly near the grazing angles (clear-coat Fresnel), so a flat panel stays the sprite's
// colour and the sky shows on the flank and the roof's edge; chrome and the rims keep the metal response.
    bool metalBody = uMetal > 1.4;
// Turn 1027: a car's chrome (uSkyOpen: only a car has its surroundings) is grey steel dulled by the road, not a mirror.
    float dull = metalBody && uSkyOpen.x > 0.0 ? 0.68 : 1.0;
    if (dull < 1.0) { lit = mix(vec3(dot(lit, vec3(0.299, 0.587, 0.114))), lit, 0.55) * 0.80; }
    vec3 tinted = metalBody ? mix(vec3(1.0), albedo * 1.5 + vec3(0.08), 0.62)
                            : (albedo * 1.45 + vec3(0.035));
    // Turn 699: the clear coat's base went 0.07 -> 0.10 (a little more of the street on a flat panel, most of it
    // still at the grazing angle) and the sun's lobe 20 -> 24 (a tighter glint on the lacquer).
    float reflectAt = metalBody ? (0.30 + 0.70 * mfres) : (0.10 + 0.90 * mfres);
    lit += env * tinted * uMetal * reflectAt * (0.55 + 0.45 * mndv) * dull;
  }
#endif
// Glass reflects what it faces: the sky above and the street below, by the mirrored view direction, so the sheen
// slides over the pane as the camera moves — that is what reads as glossy glass. The old term mixed a fixed sky
// tint by the normal's own up-ness, capped at 12 %, which looked like matte grey paint (turn 418). A dielectric's
// Fresnel starts at 0.04 and climbs to 1 at a grazing view, so a windscreen seen from behind stays dark while the
// roof rail and the side glass catch the sky; the sun adds a tight glint while the modern light is on.
#if !defined(REG2_LOW)
  vec3 glassBody = lit;
  vec3 glassSheen = vec3(0.0);
  if (glassFace && uModern > 0.5)
  {
    vec3 gn = normalize(vNrm);
    // A pane seen from its back is seen from inside the cabin (the first-person view): there the mirrored
    // direction points into the car, not at the sky, and the sheen it found there painted the windscreen over.
    float gInside = dot(gn, uEye - vWorld) < 0.0 ? 0.10 : 1.0;
    if (gInside < 0.5) { gn = -gn; }
    vec3 gview = normalize(uEye - vWorld);
    vec3 grefl = reflect(-gview, gn);
    float gndv = max(dot(gn, gview), 0.0);
    float gfres = 0.04 + 0.96 * pow(1.0 - gndv, 5.0);
    vec3 genv = StreetMirrorAt(grefl, 0.06, 1.6);
#ifdef REG2_PATH_LIT
    gPathMirror = min(0.16 + 0.84 * gfres, 1.0);
    genv = vec3(0.0);
#endif
    genv += uSunColour * pow(max(dot(grefl, uSunDir), 0.0), 64.0) * gSunReach * 1.80;
    // Turn 1202: as light: a pane is dark and clear straight on, and a mirror only at its edge (a flat 0.16 was milk).
    glassSheen = (genv * sqrt(0.02 + 0.98 * gfres * 0.8) * mix(0.55, 1.0, smoothstep(0.05, 0.5, gfres)) + gCoatLamps * 0.8) * gInside;
    lit += glassSheen;
  }
#endif
// The sprite art of a pedestrian is drawn lit from above and its palette is the colour of that light, so the
// body keeps most of it at any hour: the top of the head and the shoulders (the surfaces the sprite itself
// shows) read as the art does, while the sides still shade with the level.
  if (uSelfLit > 0.001)
  {
    vec3 n = normalize(vNrm);
#if !defined(REG2_LOW)
    if (hair) { n = nrm; }
    if (dot(n, uEye - vWorld) < 0.0) { n = -n; }
#endif
    float up = clamp(n.z * 0.5 + 0.5, 0.0, 1.0);
// A soft key from over one shoulder, so a face and a fold have a lit side and a shaded one at any hour.
    float key = clamp(dot(n, vec3(-0.46, 0.55, 0.70)) * 0.5 + 0.5, 0.0, 1.0);
// The hour rules how much of it there is: the level's own ambient (white 1 at noon, about 0.2 and cool at night,
// pink at dusk) tints the term, dims it and takes its share down, so after dark a body stands in the light of the
// street — the ambient and the lamps around it — and not in a light of its own.
    float hour = clamp(dot(uAmbientLight, vec3(0.30, 0.59, 0.11)), 0.0, 1.0);
    vec3 tint = mix(vec3(1.0), uAmbientLight / max(hour, 0.02), 0.6 * (1.0 - hour));
// A little is left at night (half of the brightness, half the share), so a dark suit still parts from a dark wall.
    float keep = pow(hour, 0.45);
    vec3 own = vec3(0.54 + 0.29 * up + 0.45 * key * key);
    float share = uSelfLit * (0.45 + 0.55 * hour);
#if !defined(REG2_LOW)
    if (person && uModern > 0.5)
    {
      // Turn 1140: the key is the sun, where there is one: from its side, in its colour, and gone in the shade. A person used
      // to look the same at nine, at noon and at five. Light goes some way through skin before it comes out, the red
      // furthest: the edge of the shadow on a face is soft and warm.
      float sunny = smoothstep(0.10, 0.45, uSunStrength) * (1.0 - uNight);
      vec3 wrap = abs(uMatKind + 1.0) < 0.5 ? vec3(0.42, 0.24, 0.17) : vec3(hair ? 0.35 : 0.12);
      vec3 lay = max((vec3(dot(n, uSunDir)) + wrap) / (vec3(1.0) + wrap), vec3(0.0));
      // Turn 1202: the sky and the sun are added as light. Summed as screen colours they left a body the same all round; the
      // side away from the sun is the sky's alone now, and what looks down has the street's faint warm light.
      // Turn 1205: both are the very lights the street and the cars stand in (Shade).
      vec3 sky = mix(gLightGround, gLightSky, up);
      vec3 day = sqrt(sky * sky + uSunColour * uSunColour * gLightSun * lay * (gSunReach / max(uSunDir.z, 0.35)));
      own = mix(own, day, sunny);
      share *= mix(0.92, 0.85, sunny);
    }
#endif
    lit = mix(lit, albedo * tint * keep * own, share);
#if !defined(REG2_LOW)
    if (gHoldGlint) { lit = SceneAddGlint(lit, gGlint); }
#endif
  }
// A ringing phone's handset, a lit lamp lens, the taxi's roof sign: the surfaces that light themselves. The draw
// loop hands uGlow to the material and zero to the rest of the model.
// Turn 760: the emission keeps the lamp's own colour instead of adding past white. The additive form
// (lit += colour * (0.55 + 0.45 g) * g) put a full unit on top of the sunlit surface, so the taxi's roof sign and
// the headlamps came out as flat white blobs at noon (measured 254/254/203 on the roof sign) and as pure white
// discs at night. Blending toward the lamp's colour leaves the surface untouched where it is already brighter (a
// lens in sunlight) and everywhere else lifts it to the lamp's colour at 0.94 of the display range — the yellow
// stays yellow, the red tail lamp stays red.
#if !defined(REG2_LOW)
  // uLampBroken below nought (models3d_draw.cpp, TubeLight): the light a picture tube throws about its cabin. uRimBand is where
  // it stands, uGlowColour what comes off its whole face.
  if (uLampBroken < -0.5)
  {
    vec3 way = uRimBand - vWorld;
    float far2 = dot(way, way);
    float facing = clamp(0.25 + 0.75 * dot(nrm, way) * inversesqrt(max(far2, 1e-8)), 0.0, 1.0);
    lit += (albedo + vec3(0.02)) * uGlowColour * (facing * SceneEmit / (far2 + 0.0028));
  }
#endif
  if (uMatKind > 9.5)
  {
    // A picture tube: dark glass with the street's light on it, and the picture behind that.
    lit = lit * 0.75 + Crt(vUv, uGlowColour, uGlow) * (0.92 * SceneEmit);
  }
  else if (lampGlow > 0.001)
  {
    float g = clamp(lampGlow, 0.0, 1.0);
    vec3 lamp = uGlowColour * ((0.62 + 0.32 * g) * SceneEmit);
    lit = mix(lit, max(lit, lamp), g);
  }
#ifdef REG2_PATH_LIT
  // What the body lights itself with takes its share of the traced light's place, and so does a lamp's lens.
  gPathKeep *= (1.0 - uSelfLit * (0.45 + 0.55 * clamp(dot(uAmbientLight, vec3(0.30, 0.59, 0.11)), 0.0, 1.0))) *
               (1.0 - clamp(lampGlow, 0.0, 1.0));
#endif
  float seen = uFade;
#if !defined(REG2_LOW)
// A clear window (uGlass 1..2, models3d_draw.cpp): the pane is a thin smoked film and what it mirrors. The pass blends by
// alpha, so the film's part and the mirror's are put into one colour whose weight is as large as both together.
  if (glassFace && uGlass > 1.001)
  {
    float film = max(0.30, glassSolid);
    float mirror = clamp(dot(glassSheen, vec3(0.30, 0.59, 0.11)) * 1.25, 0.0, 0.92);
    float cover = film + (1.0 - film) * mirror;
    float clear = clamp(uGlass - 1.0, 0.0, 1.0);
    lit = mix(lit, (glassBody * film + glassSheen) / cover, clear);
    seen *= mix(1.0, cover, clear);
  }
#endif
  REG2_OUT_COLOUR(vec4(SceneOut(FogAndFade(lit, vWorld)), seen));
}
