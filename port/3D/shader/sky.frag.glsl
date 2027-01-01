// The 3D view's sky (kSkyFS in pass3d.cpp before turn 281), shared by the GL sky program and the Vulkan sky
// pipeline (vulkan3d/sky.frag.glsl). The GL path supplies the uniforms, the device's cloud march counts (REG2_SKY_STEPS
// / REG2_SKY_OCT, text-substituted in SkySource) and gl_FragCoord; the Vulkan wrapper defines the same names over its
// push-constant block, the counts as pc.steps/pc.octs, and REG2_SKY_FRAGCOORD as the GL bottom-up fragment coordinate
// (the push block carries the target height for it).
#ifndef REG2_SKY_FRAGCOORD
#define REG2_SKY_FRAGCOORD gl_FragCoord.xy
#endif
// Turn 1089: the clouds are the dear part of the sky and have no sharp edge. REG2_SKY_PART 1 draws them alone into a
// small picture (rgb the light they send, a how much of the sky behind them is left), 2 draws the sky at full size and
// lays that picture over it, 0 does both in one go.
#ifndef REG2_SKY_PART
#define REG2_SKY_PART 0
#endif
#ifndef REG2_VK_UNIFORMS
#if REG2_SKY_PART == 1
uniform highp sampler2D uSceneDepth;
uniform float uSceneDepthOn;
#elif REG2_SKY_PART == 2
uniform sampler2D uCloudTex;
#endif
in vec2 vUv;
uniform vec3 uTop;
uniform vec3 uHorizon;
uniform vec3 uSunDir;
uniform vec3 uSunColour;
uniform vec3 uRight;
uniform vec3 uUp;
uniform vec3 uFwd;
uniform float uTanHalf;
uniform float uAspect;
uniform float uClouds;
uniform float uTime;
uniform float uDay;
uniform float uHoleView;
uniform vec3 uEye;
uniform float uFlash;
uniform float uBoltSeed;
out vec4 oColour;
#endif

// A sine-free hash (the multiply/xor form): the old sin(dot(p, ...)) hash round-tripped through the trig unit,
// whose precision differs between GPU vendors, so the GL and Vulkan skies (and the ground's cloud shadow) could
// disagree on the same cloud by rounding alone. This one rounds the same way everywhere and is cheaper.
float Hash(vec2 p)
{
  vec3 p3 = fract(vec3(p.xyx) * 0.1031);
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.x + p3.y) * p3.z);
}
// Quintic fade: the value noise is C2 across cell borders (a cubic fade leaves a visible grid in the smooth
// gradients of a cloud edge).
float Noise(vec2 p)
{
  vec2 i = floor(p), f = fract(p);
  vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
  return mix(mix(Hash(i), Hash(i + vec2(1, 0)), u.x), mix(Hash(i + vec2(0, 1)), Hash(i + vec2(1, 1)), u.x), u.y);
}
float Hash3(vec3 p)
{
  return fract(sin(dot(p, vec3(127.1, 311.7, 74.7))) * 43758.5453);
}
// The night sky's stars: one candidate per direction cell on the view sphere. The hash says whether a cell
// holds a star and where inside it the star sits, so the field is fixed to the sky, not to the camera, and
// every star is a round dot rather than a pixel of a noise sheet.
float Stars(vec3 d, float time)
{
  vec3 g = d * 190.0;
  vec3 c = floor(g);
  vec3 f = fract(g) - 0.5;
  float h = Hash3(c);
  if (h < 0.973)
  {
    return 0.0;
  }
  vec3 off = (vec3(Hash3(c + vec3(1.3, 0.0, 0.0)), Hash3(c + vec3(0.0, 7.1, 0.0)),
                   Hash3(c + vec3(0.0, 0.0, 13.7))) - 0.5) * 0.6;
  vec3 q = f - off;
  float twinkle = 0.62 + 0.38 * sin(time * (1.3 + 2.4 * h) + h * 41.0);
  return smoothstep(0.045, 0.0, dot(q, q)) * twinkle * (0.5 + 0.5 * Hash3(c + vec3(23.0)));
}
// ---- the cloud deck ---------------------------------------------------------------------------------------------
// One field for the sky and for the shadows on the ground (SceneCloudField / SceneCloudDensity in core.glsl — the
// same numbers, so a shadow on a roof lies under the cloud above it): a broken cumulus deck that drifts on the
// wind and changes shape on the way.
// The wind (cells/s) carries the masses across the sky fast enough that both the clouds and their shadows travel
// visibly; the shape churn comes from CloudBaseField below.
const vec2 kCloudWind = vec2(2.8, 0.92);
// The slab the deck lives in: its base 120 cells above the ground and 55 cells deep.
const float kCloudBase = 120.0;
const float kCloudThick = 55.0;
const float kCloudDetailBase = 30.0;

float CloudBaseField(vec2 p, float time, int octaves)
{
  vec2 q = (p + kCloudWind * time) * (1.0 / 150.0);
  // A slow, large warp and a faster, small one: the masses bend while they travel and their edges churn as they
  // pass, so a cloud grows and dissolves instead of sliding across a frozen sky.
  q += vec2(sin(time * 0.22 + q.y * 1.7), cos(time * 0.19 + q.x * 1.6)) * 0.20;
  q += vec2(sin(time * 0.45 + q.y * 3.1 + 2.0), cos(time * 0.39 + q.x * 2.9 + 1.0)) * 0.06;
  float v = 0.0, a = 1.0, norm = 0.0;
  for (int i = 0; i < 5; i++)
  {
    if (i >= octaves) { break; }
    // Every octave drifts a little faster than the one below it (wind shear): the fine detail runs through the
    // large masses, which is what makes the deck look alive rather than merely translated.
    v += a * Noise(q + vec2(time * 0.045, time * 0.032) * float(i + 1));
    norm += a;
    // A rotation per octave: no axis-aligned grid shows through the cloud edges.
    q = mat2(0.8, 0.6, -0.6, 0.8) * q * 2.03 + vec2(17.3, 9.1);
    a *= 0.5;
  }
  return norm > 0.0 ? v / norm : 0.5;
}
// How a cloud cover maps the field to cloud: `cover` lowers the threshold from a few fair-weather puffs (clear,
// 0.22) to a closed deck (overcast/storm, 0.9-1.0) and widens the transition so the edges stay soft.
void CloudCoverRange(float cover, out float lo, out float hi)
{
  cover = clamp(cover, 0.0, 1.0);
  lo = mix(0.74, 0.20, cover);
  hi = lo + mix(0.14, 0.12, cover);
}
// The deck's footprint on its base plane: what the sun-occlusion test here and the ground's cloud shadow
// (SceneCloudDensity) read.
float CloudBaseDensity(vec2 p, float time, int octaves)
{
  float lo, hi;
  CloudCoverRange(uClouds, lo, hi);
  return smoothstep(lo, hi, CloudBaseField(p, time, octaves));
}
// One sample inside the slab at height h (0 base .. 1 top): the field, eroded by a finer noise that also moves
// with the height (so the cloud edge bulges and recedes as the march climbs through it), then shaped into a
// column — a soft base, and a top that thins with the field, which gives the thin fringes of a cumulus. The
// erosion is skipped below four octaves: it is detail, and the shadow probes and phones run without it.
float CloudSample(vec2 p, float time, float h, int octaves)
{
  float lo, hi;
  CloudCoverRange(uClouds, lo, hi);
  float f = CloudBaseField(p, time, octaves);
  if (octaves >= 4)
  {
    vec2 e = (p + vec2(time * 4.2, time * 1.5)) * (1.0 / kCloudDetailBase);
    e += vec2(sin(time * 0.35 + e.y * 2.1), cos(time * 0.31 + e.x * 1.9)) * 0.45;
    e += h * vec2(1.25, -1.05);
    f += (Noise(e) - 0.5) * 0.32;
  }
  float c = smoothstep(lo, hi, f);
  // The column: a soft base and a top that thins with the field (dense cores stand taller than the fringes),
  // with a wide fade so the height samples of the march never read as stacked plates.
  float top = 0.58 + 0.42 * smoothstep(0.18, 0.62, f);
  float prof = smoothstep(0.0, 0.15, h) * (1.0 - smoothstep(top - 0.42, top, h));
  return c * prof;
}
// A high, thin veil of cirrus above the cumulus deck: the same field stretched along a faster wind, low and
// soft, so the sky has depth and keeps moving even when the cumulus layer is sparse. Zero at and below the
// horizon.
float CirrusAlpha(vec3 ray, float time, float cover)
{
  if (ray.z < 0.02) { return 0.0; }
  vec2 p = uEye.xy + ray.xy * (max(235.0 - uEye.z, 1.0) / ray.z);
  // turn 920: the veil drifts on the one wind of the deck (kCloudWind, a little faster here because it is
  // stretched across a farther plane), so the cirrus never runs across the cumulus below it.
  vec2 q = vec2(dot(p, vec2(0.9, 0.45)), dot(p, vec2(-0.45, 0.9))) + kCloudWind * time * 1.55;
  q = vec2(q.x / 260.0, q.y / 125.0);
  q += vec2(sin(time * 0.42 + q.y * 2.0 + 1.0) * 0.55, cos(time * 0.34 + q.x * 1.3) * 0.30);
  float v = 0.0, a = 1.0, norm = 0.0;
  for (int i = 0; i < 4; i++)
  {
    v += a * Noise(q);
    norm += a;
    q = mat2(0.8, 0.6, -0.6, 0.8) * q * 2.03 + vec2(5.3, 1.7);
    a *= 0.55;
  }
  v /= norm;
  float c = clamp(cover, 0.0, 1.0);
  float lo = 0.60 - 0.20 * c;
  return smoothstep(lo, lo + 0.30, v) * (0.16 + 0.22 * c) * smoothstep(0.02, 0.10, ray.z);
}
// Interleaved gradient noise at the fragment (Jimenez): a blue-ish screen-space dither that turns the cloud
// march's step offset (and the sky gradient's 8-bit quantisation) into fine noise instead of banding.
float SkyJitter()
{
  return fract(52.9829189 * fract(dot(REG2_SKY_FRAGCOORD, vec2(0.06711056, 0.00583715))));
}
// A march of few steps (a phone's two: SkySteps in pass3d.cpp) cannot hide them. With the jitter, neighbouring pixels
// saw quite different heights and the clouds were a grid of dots (issue 60); without it every cloud stood there twice.
// Such a march takes the deck as a sheet: every step reads the place where the ray crosses its middle, and only the
// height in the column differs. One outline, the same cost.
bool CloudSheet()
{
  return REG2_SKY_STEPS < 8;
}
// turn 920: the stacked decks. The cumulus slab (kCloudBase, kCloudThick) is the deck the shadows on the ground
// read; the sky now also carries an altostratus sheet above it and a ragged scud sheet below it. All three sample
// the one CloudBaseField on the one kCloudWind at the one uTime and read the one uClouds cover, so they move as one
// weather system: a change in the cover moves every layer, the same masses pass through all of them at once, and
// only the height, the thickness, the detail scale (which divides the wind — a farther plane drifts slower, so the
// layers slide against each other the way a real sky stacks) and a fixed offset that keeps the masses from lining
// up dead vertically differ. Returns (light scattered, transmittance): the caller mixes colour * a + rgb.
const int kDeckSteps = 6;
vec4 CloudDeck(vec3 ray, float time, float base, float thick, float scale, vec2 shift, float coverLo,
               float coverHi, float densityK, float bright, int octaves, vec3 shade, vec3 sunLit, float day,
               float dusk, float fwd)
{
  float gate = smoothstep(coverLo, coverHi, uClouds);
  if (gate <= 0.002 || ray.z <= 0.015) { return vec4(0.0, 0.0, 0.0, 1.0); }
  float t0 = max(base - uEye.z, 0.0) / ray.z;
  float t1 = (base + thick - uEye.z) / ray.z;
  float dt = (t1 - t0) / float(kDeckSteps);
  float jitter = SkyJitter();
  vec3 accum = vec3(0.0);
  float trans = 1.0;
  for (int i = 0; i < kDeckSteps; i++)
  {
    float t = t0 + dt * (float(i) + jitter);
    float h = clamp((uEye.z + t * ray.z - base) / thick, 0.0, 1.0);
    vec2 p = (uEye.xy + ray.xy * t) * scale + shift;
    float d = CloudSample(p, time, h, octaves) * gate;
    if (d > 0.01)
    {
      // One probe toward the sun (the body is a sheet, not a tower): Beer's law plus the wide scatter term, as in
      // the cumulus deck, so a sheet lights the same way its neighbour below does.
      float od = CloudSample(p + uSunDir.xy * 9.0, time, clamp(h + uSunDir.z * 9.0 / thick, 0.0, 1.0),
                             octaves) * 1.6;
      float lit = exp(-od * 2.3) * 0.62 + exp(-od * 0.45) * 0.38;
      float hShade = 0.66 + 0.34 * smoothstep(0.05, 0.70, h);
      vec3 c = (shade * (hShade * (1.0 - lit)) + sunLit * lit) * bright;
      c += mix(uSunColour, vec3(1.0, 0.70, 0.42), dusk) *
           (pow(fwd, 6.0) * (1.0 - lit) * 0.20 * (0.05 + 0.95 * day) * (1.0 + 0.8 * dusk));
      float hz = pow(clamp((t - 250.0) / 1400.0, 0.0, 1.0), 1.5);
      c = mix(c, uHorizon, hz);
      c += vec3(0.52, 0.60, 0.82) * (uFlash * (0.12 + 0.22 * lit));
      float a = 1.0 - exp(-d * densityK * dt);
      accum += trans * a * c;
      trans *= 1.0 - a;
      if (trans < 0.01) { break; }
    }
  }
  return vec4(accum, trans);
}
// A lightning bolt on the sky dome: a jagged stroke climbing from near the horizon into the cloud deck at the
// azimuth the seed picks (seed 0 = no bolt). Measured in an equal-angle sky plane so the stroke keeps about the
// same width at any view angle; the seed changes with every strike.
float LightningBolt(vec3 ray, float seed)
{
  if (seed <= 0.0 || ray.z < 0.015) { return 0.0; }
  float az0 = (Hash(vec2(seed, 3.7)) * 2.0 - 1.0) * 3.14159265;
  float a = atan(ray.y, ray.x);
  float da = a - az0;
  da = atan(sin(da), cos(da));
  float e = asin(clamp(ray.z, 0.0, 1.0));
  float x = da * cos(e) * 30.0;
  float y = (e - 0.05) * 30.0;
  if (x < -18.0 || x > 18.0 || y < 0.0 || y > 30.0) { return 0.0; }
  float py = 0.0;
  float px = (Hash(vec2(seed, 1.1)) * 2.0 - 1.0) * 4.0;
  float dmin = 100.0;
  for (int i = 0; i < 12; i++)
  {
    float ny = float(i + 1) * (30.0 / 12.0);
    float step = (Hash(vec2(seed + 3.0, float(i) * 5.17 + 1.0)) * 2.0 - 1.0) * 2.6;
    float nx = clamp(px * 0.88 + step, -13.0, 13.0);
    vec2 pa = vec2(x - px, y - py);
    vec2 ba = vec2(nx - px, ny - py);
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-4), 0.0, 1.0);
    vec2 qv = pa - ba * h;
    dmin = min(dmin, dot(qv, qv));
    px = nx;
    py = ny;
  }
  dmin = sqrt(dmin);
  float core = smoothstep(0.16, 0.025, dmin);
  float glow = exp(-dmin * 1.7) * 0.11;
  return core + glow;
}
#if REG2_SKY_PART == 1
// Whether the finished world covers this small pixel and everything the full-size read reaches from here: no cloud is
// seen there and none is marched. A hole thinner than the grid of the reads shows clear sky, which nobody can tell.
bool SkyCovered()
{
  ivec2 size = textureSize(uSceneDepth, 0);
#ifdef REG2_VK_UNIFORMS
  vec2 at = vec2(vUv.x, 1.0 - vUv.y) * vec2(size); // Vulkan's rows start at the top
#else
  if (uSceneDepthOn < 0.5) { return false; }
  vec2 at = vUv * vec2(size);
#endif
  float furthest = 0.0;
  for (int y = 0; y < 4; y++)
  {
    for (int x = 0; x < 4; x++)
    {
      ivec2 p = clamp(ivec2(at + (vec2(float(x), float(y)) - 1.5) * 2.7), ivec2(0), size - 1);
      furthest = max(furthest, texelFetch(uSceneDepth, p, 0).r);
    }
  }
  return furthest < 1.0;
}
#endif
#if REG2_SKY_PART == 2
// Four reads between the texels: a soft 3x3 mean, which takes the march's dither out.
vec4 SkyCloudPicture()
{
  vec2 texel = 0.5 / vec2(textureSize(uCloudTex, 0));
  return 0.25 * (textureLod(uCloudTex, vUv + vec2(-texel.x, -texel.y), 0.0) +
                 textureLod(uCloudTex, vUv + vec2(texel.x, -texel.y), 0.0) +
                 textureLod(uCloudTex, vUv + vec2(-texel.x, texel.y), 0.0) +
                 textureLod(uCloudTex, vUv + vec2(texel.x, texel.y), 0.0));
}
#endif
void main()
{
#if REG2_SKY_PART == 1
  if (SkyCovered()) { oColour = vec4(0.0, 0.0, 0.0, 1.0); return; }
#endif
  float day = clamp(uDay, 0.0, 1.0);
  // The weight of dawn/dusk (0 at noon and at midnight, 1 at the half-light): it warms the sky toward the sun.
  float dusk = 4.0 * day * (1.0 - day);
  vec2 ndc = vUv * 2.0 - 1.0;
  vec3 ray = normalize(uFwd + uRight * (ndc.x * uTanHalf * uAspect) + uUp * (ndc.y * uTanHalf));
  float up = clamp(ray.z, 0.0, 1.0);
  // How far this ray points toward the sun's azimuth (the broad glow, the warm band and the cloud lighting all turn
  // with it): 1 straight at the sun, 0 at and behind the opposite side.
  vec2 sunFlat = normalize(uSunDir.xy + vec2(1e-4, 0.0));
  vec2 rayFlat = normalize(ray.xy + vec2(1e-4, 0.0));
  float toward = max(dot(rayFlat, sunFlat), 0.0);
  vec4 clouds = vec4(0.0, 0.0, 0.0, 1.0); // rgb the clouds' light, a what they leave of the sky behind them
#if REG2_SKY_PART == 1
  if (ray.z <= 0.015 || uClouds <= 0.01) { oColour = clouds; return; }
#else
  // uHorizon and uTop already carry the clock's hue (warm at dawn and dusk, cool at night — pass3d's WeatherSky).
  // At the half-light the horizon turns across the sky: warm on the sun's side and a cooler violet opposite it (the
  // earth's shadow), so a sunset is not one flat warm band all the way round the dome. The haze goes through the
  // horizon itself so the sky at up = 0 stays the fog colour the world fades into.
  vec3 horizon = mix(uHorizon * vec3(0.74, 0.78, 1.06), uHorizon, 1.0 - 0.60 * dusk + 0.60 * dusk * pow(toward, 1.5));
  vec3 colour = mix(horizon, uTop, pow(up, 0.62));
  // A deeper zenith keeps the dome from reading as a flat two-colour ramp: deeper blue by day, a deep blue-violet at
  // the half-light, nearly black overhead at night (the horizon keeps the glow).
  colour = mix(colour, uTop * vec3(0.80, 0.88, 1.0),
               smoothstep(0.30, 1.0, up) * (0.45 * day + 0.25 * dusk + 0.40 * (1.0 - day) * (1.0 - day)));
  colour = mix(colour, uHorizon, exp(-up * 9.0) * (0.25 * day));
  // A low glow on the horizon toward the sun (the moon after dark): one broad lobe for the air near the horizon and
  // a tighter one around the sun's azimuth.
  colour += uSunColour * pow(toward, 5.0) * (1.0 - up) * (1.0 - up) * (0.02 + 0.16 * day);
  colour += uSunColour * pow(toward, 24.0) * (1.0 - up) * (1.0 - up) * (1.0 - up) * (0.03 + 0.10 * day);
  // The warm band a low sun throws across the sky on its own side: strongest at the horizon and fading before the
  // zenith, only in the half-light.
  colour += vec3(1.0, 0.58, 0.30) * (dusk * pow(toward, 2.5) * pow(1.0 - up, 3.0) * 0.35);
  // Stars: only after dark and above the horizon, added before the cloud march so the cloud's transmittance
  // dims them like the sky behind it.
  if (day < 0.75)
  {
    float starFade = (1.0 - smoothstep(0.0, 0.75, day)) * smoothstep(0.02, 0.24, ray.z);
    colour += vec3(0.82, 0.88, 1.0) * (Stars(normalize(ray), uTime) * starFade);
  }
#endif
#if REG2_SKY_PART != 2
  // The cloud palette, shared by the cirrus veil and the cumulus deck. A cloud is lit by the sun it stands under
  // and, after dark, only faintly by the moon: the cloud colour follows the clock's day weight (uDay), never the
  // sun's tint — the tint stays near 1 all night, so a luminance test on it read the moon as a noon sun and left
  // the whole layer white over a dark street.
  // The sunlit colour also follows the weather's own sky brightness (the clear horizon is ~0.80 luma, overcast
  // ~0.63, a storm ~0.33): a closed dark deck must not glow white over a storm-dark sky.
  vec3 shade = mix(uHorizon * 0.62, uTop * 0.90, 0.50);
  float skyLuma = dot(uHorizon, vec3(0.299, 0.587, 0.114));
  vec3 dayLit = mix(uHorizon, vec3(1.0), 0.35) * 1.03 + uSunColour * 0.05;
  dayLit *= mix(0.58, 1.0, smoothstep(0.25, 0.85, skyLuma)) * day + (1.0 - day);
  // Turn 968: the dark half of a night cloud takes the clock's own hue — the concept art's city glow (violet under
  // the sodium-lit sky, Anywhere City #291F27 / the race render #55243D). Turn 973: the luminance comes down from
  // the old fixed cold blue's 0.199 to 0.14 — the user's darker nights: the clouds were the brightest thing in the
  // night sky over a dark street, and the art's night sky is a clean dark glow with the city under it.
  vec3 nightHue = uHorizon / max(dot(uHorizon, vec3(0.299, 0.587, 0.114)), 1e-4);
  vec3 nightLit = mix(uHorizon * 1.10, nightHue * 0.14, 0.55);
  vec3 sunLit = mix(nightLit, dayLit, smoothstep(0.0, 1.0, day));
  // How far the view ray points at the sun: the forward lobe of every deck (warm rims toward a low sun).
  float fwd = max(dot(ray, uSunDir), 0.0);
  // The low sun of dawn and dusk turns the deck with the sky: the face toward the sun catches warm gold, the far
  // side is left a cool violet, and the unlit underside deepens — the clouds no longer stay white through a sunset.
  vec3 duskLit = mix(vec3(0.64, 0.68, 0.98), vec3(1.28, 0.86, 0.50), pow(toward, 1.4));
  sunLit = mix(sunLit, sunLit * duskLit * 1.5, dusk);
  shade = mix(shade, shade * vec3(0.68, 0.70, 0.96), dusk);
#endif
#if REG2_SKY_PART != 1
  // The sun by day, the moon at night: a crisp disc with a soft edge, a tight halo and a wide glow. The night
  // tint is close to 1 (it only cools the colour), so the brightness has to follow uDay, not the tint.
  float sun = max(dot(ray, uSunDir), 0.0);
  float sunFade = smoothstep(-0.05, 0.12, ray.z);
  float disc = smoothstep(0.99993, 0.99998, sun);
  float halo = pow(sun, 110.0) * (0.10 + 0.30 * day);
  float glare = pow(sun, 12.0) * (0.015 + 0.05 * day);
  vec3 sunDiscColour = mix(uSunColour, vec3(1.0, 0.95, 0.84), 0.55 * day);
  // A low sun reddens: at the half-light the disc and its glow take the warm amber of the horizon.
  sunDiscColour = mix(sunDiscColour, vec3(1.0, 0.62, 0.32), 0.85 * dusk);
  vec3 glowColour = mix(uSunColour, vec3(1.0, 0.66, 0.38), 0.80 * dusk);
// A cloud between the eye and the sun: the density at the sun's spot on the cloud deck dims the disc and its
// halo, so a passing cloud really covers the sun instead of only hazing the dome around it.
  float sunCloud = 0.0;
  if (uClouds > 0.01 && uSunDir.z > 0.02)
  {
    vec2 sunSpot = uEye.xy + uSunDir.xy * (kCloudBase / uSunDir.z);
    sunCloud = CloudBaseDensity(sunSpot, uTime, max(REG2_SKY_OCT - 1, 1));
  }
// A cloud at the sun's spot takes it away, and a closed deck (overcast, rain, storm, fog) hides the disc entirely:
// the sky never shows a bright sun while clouds cover it or rain is falling.
  float sunClear = (1.0 - 0.92 * sunCloud) * (1.0 - 0.95 * smoothstep(0.50, 0.80, uClouds));
  colour += (sunDiscColour * (disc * (1.8 + 1.2 * day)) + glowColour * (halo + glare)) * (sunFade * sunClear);
#endif
#if REG2_SKY_PART == 2
  if (ray.z > 0.015 && uClouds > 0.01) { clouds = SkyCloudPicture(); }
#else
  // The high cirrus veil: thin, soft, above the cumulus deck and drifting faster than it, so the sky has depth and
  // keeps moving even where the cumulus layer is sparse.
  if (uClouds > 0.01 && ray.z > 0.02)
  {
    float cirrus = CirrusAlpha(ray, uTime, uClouds);
    clouds = vec4(sunLit * (1.05 * cirrus), 1.0 - cirrus);
  }
  // The altostratus sheet above the cumulus deck (turn 920): 200..232 cells up, a third of the wind (scale 1.75),
  // thin — it comes in with the first broken cloud and closes over as the cover thickens, and it stays behind the
  // cumulus, so the deck below is seen against it instead of against the bare gradient. Phones (2 octaves) skip
  // the extra decks: the field has no detail at that budget and the cost is the phone's.
  if (REG2_SKY_OCT >= 3 && uClouds > 0.01 && ray.z > 0.02)
  {
    vec4 hi = CloudDeck(ray, uTime, 200.0, 32.0, 1.75, vec2(41.3, 17.7), 0.24, 0.60, 0.009, 0.94,
                        min(REG2_SKY_OCT, 4), shade, sunLit, day, dusk, fwd);
    clouds = vec4(clouds.rgb * hi.a + hi.rgb, clouds.a * hi.a);
  }
  // The cumulus deck: a slab of cloud 120..175 cells above the ground, marched in jittered steps. The field is the
  // one the ground's cloud shadows sample (SceneCloudDensity), so a shadow lies under its own cloud. Every sample
  // looks toward the sun for how much cloud stands between it and the light (two probes: the crisp edge and the
  // soft body); the lit side takes the sun's colour, the base and the far side the sky's own shade, and the thin
  // edges toward the sun get a silver lining. The march accumulates the light it scatters and what it leaves
  // reaches the rest of the sky (transmittance) instead of an opaque sprite being pasted over it.
  if (ray.z > 0.015 && uClouds > 0.01)
  {
    float t0 = max(kCloudBase - uEye.z, 0.0) / ray.z;
    float t1 = (kCloudBase + kCloudThick - uEye.z) / ray.z;
    float jitter = CloudSheet() ? 0.5 : SkyJitter();
    float dt = (t1 - t0) / float(REG2_SKY_STEPS);
    int octLight = max(REG2_SKY_OCT - 2, 1);
    vec3 accum = vec3(0.0);
    float trans = 1.0;
    for (int i = 0; i < REG2_SKY_STEPS; i++)
    {
      float t = t0 + dt * (float(i) + jitter);
      float h = clamp((uEye.z + t * ray.z - kCloudBase) / kCloudThick, 0.0, 1.0);
      vec2 p = uEye.xy + ray.xy * (CloudSheet() ? 0.5 * (t0 + t1) : t);
      float d = CloudSample(p, uTime, h, REG2_SKY_OCT);
      if (d > 0.01)
      {
        float od = CloudSample(p + uSunDir.xy * 7.0, uTime,
                               clamp(h + uSunDir.z * 7.0 / kCloudThick, 0.0, 1.0), octLight) * 1.5 +
                   CloudSample(p + uSunDir.xy * 28.0, uTime,
                               clamp(h + uSunDir.z * 28.0 / kCloudThick, 0.0, 1.0), octLight) * 0.9;
        // Beer's law through the cloud toward the sun, with a second, wider term standing in for the light that
        // scatters back out of the bright parts (a single term leaves the shaded side too black).
        float sunT = exp(-od * 2.3);
        float lit = sunT * 0.70 + exp(-od * 0.45) * 0.30;
        // The base of a cloud sits in the sky's own shade; the forward lobe of the scattered light brightens the
        // thin edges against the sun (the silver lining).
        float hShade = 0.70 + 0.30 * smoothstep(0.05, 0.70, h);
        vec3 c = shade * (hShade * (1.0 - lit)) + sunLit * lit;
        c += mix(uSunColour, vec3(1.0, 0.70, 0.42), dusk) *
             (pow(fwd, 6.0) * (1.0 - lit) * 0.35 * (0.05 + 0.95 * day) * (1.0 + 0.8 * dusk));
        // Aerial perspective: far clouds take the horizon's haze instead of staying crisp past the fog.
        float hz = pow(clamp((t - 250.0) / 1400.0, 0.0, 1.0), 1.5);
        c = mix(c, uHorizon, hz);
// A lightning flash lights the cloud deck from inside: the thin edges and the dense bodies both glow.
        c += vec3(0.52, 0.60, 0.82) * (uFlash * (0.16 + 0.26 * lit));
        // The sheet's edge is not smeared along the ray as the march's is, so it thins out more slowly by itself.
        float a = 1.0 - exp(CloudSheet() ? -d * d * 1.3 : -d * 0.075 * dt);
        accum += trans * a * c;
        trans *= 1.0 - a;
        if (trans < 0.01) { break; }
      }
    }
    // The slab thins into the horizon haze instead of ending on a hard band just above it.
    float slab = smoothstep(0.02, 0.18, ray.z);
    float left = 1.0 - slab * (1.0 - trans);
    clouds = vec4(clouds.rgb * left + accum * slab, clouds.a * left);
  }
  // The ragged scud under the deck (turn 920): 78..94 cells up, the wind faster than the cumulus below it in the
  // stack (scale 0.70 — it is the nearest layer), and only in a closed sky (it needs half cover to start). It is
  // the dark breaking cloud a front drags along its base, and the last thing before the lightning.
  if (REG2_SKY_OCT >= 3 && uClouds > 0.01 && ray.z > 0.02)
  {
    vec4 lo = CloudDeck(ray, uTime, 78.0, 16.0, 0.70, vec2(-23.5, 55.0), 0.52, 0.92, 0.030, 0.80,
                        min(REG2_SKY_OCT, 3), shade, sunLit, day, dusk, fwd);
    clouds = vec4(clouds.rgb * lo.a + lo.rgb, clouds.a * lo.a);
  }
#endif
#if REG2_SKY_PART == 1
  oColour = clouds;
#else
  colour = colour * clouds.a + clouds.rgb;
// Lightning: the flash lifts the whole dome — clouds and all — and a seeded bolt stands on the sky for the first
// quarter second of the strike (`uFlash` is the strike's envelope, 0 between strikes).
  if (uFlash > 0.001)
  {
    colour += vec3(0.14, 0.17, 0.26) * (uFlash * (0.35 + 0.65 * smoothstep(0.0, 0.55, ray.z)));
    if (uBoltSeed > 0.0)
    {
      float bolt = LightningBolt(ray, uBoltSeed);
      colour += vec3(0.88, 0.94, 1.0) * (bolt * 2.6 * clamp(uFlash * 1.6, 0.0, 1.0));
    }
  }
  // Below the horizon there is no sky: the map's empty cells look down into this, and a sky there read as a bright
  // hole in the ground. The band is narrow and it ends near black, because a cell the map leaves empty is the
  // original view's black void, and a soft horizon colour there read as a wall whose texture never loaded.
  // It starts under the far plane's edge (220 cells), where the open sea ends: a black bar stood on the sea otherwise.
  float seaEdge = max(uEye.z, 0.0) / 220.0;
  colour *= 1.0 - 0.93 * smoothstep(seaEdge, seaEdge + 0.06, -ray.z);
  // A one-step dither of the gradient: an 8-bit target shows the smooth sky ramp as bands without it, and the
  // interleaved gradient noise pattern is the same one the cloud march jitters its steps with.
  colour += vec3((SkyJitter() - 0.5) / 255.0);
  // REG2_3D_HOLEVIEW: below the horizon is where a missing piece of the level shows through, so it is painted
  // magenta and the gaps can be counted instead of hunted for in a screenshot.
  if (uHoleView > 0.5 && ray.z < -0.005) { colour = vec3(1.0, 0.0, 1.0); }
  oColour = vec4(colour, 1.0);
#endif
}
