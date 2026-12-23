// The 3D view's sky (kSkyFS in pass3d.cpp before turn 281), shared by the GL sky program and the Vulkan sky
// pipeline (vulkan3d/sky.frag.glsl). The GL path supplies the uniforms, the device's cloud march counts (REG2_SKY_STEPS
// / REG2_SKY_OCT, text-substituted in SkySource) and gl_FragCoord; the Vulkan wrapper defines the same names over its
// push-constant block, the counts as pc.steps/pc.octs, and REG2_SKY_FRAGCOORD as the GL bottom-up fragment coordinate
// (the push block carries the target height for it).
#ifndef REG2_SKY_FRAGCOORD
#define REG2_SKY_FRAGCOORD gl_FragCoord.xy
#endif
#ifndef REG2_VK_UNIFORMS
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

float Hash(vec2 p)
{
  return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}
float Noise(vec2 p)
{
  vec2 i = floor(p), f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  return mix(mix(Hash(i), Hash(i + vec2(1, 0)), f.x), mix(Hash(i + vec2(0, 1)), Hash(i + vec2(1, 1)), f.x),
             f.y);
}
float Fbm(vec2 p)
{
  float v = 0.0, a = 0.5;
  for (int i = 0; i < 5; i++) { v += a * Noise(p); p *= 2.03; a *= 0.5; }
  return v;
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
// The cloud layer: the same field the world's shading samples for the shadows on the ground (scene_shader.cpp,
// SceneCloudDensity): same drift, same warp, same scale, so a shadow on a roof lies under the cloud above it.
float CloudDensity(vec2 p, float time, int octaves)
{
// The wind carries the masses across the sky and the warp turns with time and with the field itself, so the
// clouds change shape as they go instead of sliding like a frozen picture.
  vec2 wind = vec2(time * 0.85, time * 0.28);
  vec2 q = (p + wind) * (1.0 / 150.0);
  q += vec2(sin(time * 0.11 + q.y * 1.7), cos(time * 0.09 + q.x * 1.6)) * 0.34;
  float v = 0.0, a = 0.5;
  for (int i = 0; i < 5; i++)
  {
    if (i >= octaves) { break; }
    v += a * Noise(q);
    q = q * 2.07 + vec2(17.3, 9.1);
    a *= 0.5;
  }
  float cover = clamp(uClouds, 0.0, 1.0);
  float lo = mix(0.70, 0.26, cover);
  float hi = lo + mix(0.30, 0.16, cover);
  return smoothstep(lo, hi, v);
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
void main()
{
  float day = clamp(uDay, 0.0, 1.0);
  vec2 ndc = vUv * 2.0 - 1.0;
  vec3 ray = normalize(uFwd + uRight * (ndc.x * uTanHalf * uAspect) + uUp * (ndc.y * uTanHalf));
  float up = clamp(ray.z, 0.0, 1.0);
  vec3 colour = mix(uHorizon, uTop, pow(up, 0.70));
  // A low glow on the horizon toward the sun (the moon after dark) so the dome reads as air rather than as a
  // two-colour ramp: strongest at the horizon and vanishing before the zenith.
  vec2 sunFlat = normalize(uSunDir.xy + vec2(1e-4, 0.0));
  vec2 rayFlat = normalize(ray.xy + vec2(1e-4, 0.0));
  float toward = max(dot(rayFlat, sunFlat), 0.0);
  colour += uSunColour * pow(toward, 5.0) * (1.0 - up) * (1.0 - up) * (0.02 + 0.16 * day);
  // Stars: only after dark and above the horizon, added before the cloud march so the cloud's transmittance
  // dims them like the sky behind it.
  if (day < 0.75)
  {
    float starFade = (1.0 - smoothstep(0.0, 0.75, day)) * smoothstep(0.02, 0.24, ray.z);
    colour += vec3(0.82, 0.88, 1.0) * (Stars(normalize(ray), uTime) * starFade);
  }
  // The sun by day, the moon at night: a crisp disc with a soft edge, a tight halo and a wide glow. The night
  // tint is close to 1 (it only cools the colour), so the brightness has to follow uDay, not the tint.
  float sun = max(dot(ray, uSunDir), 0.0);
  float sunFade = smoothstep(-0.05, 0.12, ray.z);
  float disc = smoothstep(0.99990, 0.99997, sun);
  float halo = pow(sun, 110.0) * (0.10 + 0.30 * day);
  float glare = pow(sun, 12.0) * (0.015 + 0.05 * day);
  vec3 sunDiscColour = mix(uSunColour, vec3(1.0, 0.95, 0.84), 0.55 * day);
// A cloud between the eye and the sun: the density at the sun's spot on the cloud deck dims the disc and its
// halo, so a passing cloud really covers the sun instead of only hazing the dome around it.
  float sunCloud = 0.0;
  if (uClouds > 0.01 && uSunDir.z > 0.02)
  {
    vec2 sunSpot = uEye.xy + uSunDir.xy * (120.0 / uSunDir.z);
    sunCloud = CloudDensity(sunSpot, uTime, REG2_SKY_OCT - 1);
  }
// A cloud at the sun's spot takes it away, and a closed deck (overcast, rain, storm, fog) hides the disc entirely:
// the sky never shows a bright sun while clouds cover it or rain is falling.
  float sunClear = (1.0 - 0.92 * sunCloud) * (1.0 - 0.95 * smoothstep(0.50, 0.80, uClouds));
  colour += (sunDiscColour * (disc * (1.8 + 1.2 * day)) + uSunColour * (halo + glare)) * (sunFade * sunClear);
  // Clouds: a slab of cloud 120..160 cells above the eye, marched in ten jittered steps. The field is the one
  // the ground's cloud shadows sample (SceneCloudDensity), so a shadow lies under its own cloud; the column has a
  // flat dense base and a top that thins into wisps, so the layer reads as cumulus rather than as one grey sheet.
  // Each sample's density toward the sun is its own little shadow (two distances: the crisp bright edge and the
  // soft body), the sun-facing rim gets a silver lining, and what the march accumulates dims the sky behind it
  // (transmittance) instead of pasting an opaque sprite over it.
  if (ray.z > 0.015 && uClouds > 0.01)
  {
    float h0 = 120.0;
    float thick = 40.0;
    float t0 = h0 / ray.z;
    float t1 = (h0 + thick) / ray.z;
    float jitter = fract(sin(dot(REG2_SKY_FRAGCOORD, vec2(12.9898, 78.233))) * 43758.5453);
    float dt = (t1 - t0) / float(REG2_SKY_STEPS);
    vec3 accum = vec3(0.0);
    float trans = 1.0;
    vec3 shade = mix(uHorizon * 0.72, uTop * 0.86, 0.42);
// A cloud is lit by the sun it stands under and, after dark, only faintly by the moon: the cloud colour follows
// the clock's day weight (uDay), never the sun's tint — the tint stays near 1 all night, so a luminance test on
// it read the moon as a noon sun and left the whole layer white over a dark street.
    vec3 dayLit = mix(uHorizon, vec3(1.0), 0.35) * 1.12 + uSunColour * 0.06;
    vec3 nightLit = mix(uHorizon * 1.10, vec3(0.16, 0.20, 0.30), 0.55);
    vec3 sunLit = mix(nightLit, dayLit, smoothstep(0.0, 1.0, day));
    float fwd = max(dot(normalize(ray), uSunDir), 0.0);
    for (int i = 0; i < REG2_SKY_STEPS; i++)
    {
      float t = t0 + dt * (float(i) + jitter);
      float h = clamp((t * ray.z - h0) / thick, 0.0, 1.0);
      vec2 p = uEye.xy + ray.xy * t;
      float profile = smoothstep(0.0, 0.18, h) * (1.0 - smoothstep(0.42, 1.0, h));
      float d = CloudDensity(p, uTime, REG2_SKY_OCT) * profile;
      if (d > 0.01)
      {
        float dl = CloudDensity(p + uSunDir.xy * 10.0, uTime, REG2_SKY_OCT - 1) * profile;
        float dl2 = CloudDensity(p + uSunDir.xy * 34.0, uTime, REG2_SKY_OCT - 2) * 0.6 * profile;
        float lit = exp(-(dl * 1.8 + dl2 * 1.4));
        vec3 c = mix(shade, sunLit, 0.16 + 0.84 * lit);
        c += uSunColour * pow(fwd, 6.0) * (1.0 - lit) * (0.05 + 0.40 * day);
// A lightning flash lights the cloud deck from inside: the thin edges and the dense bodies both glow.
        c += vec3(0.52, 0.60, 0.82) * (uFlash * (0.16 + 0.26 * lit));
        float a = 1.0 - exp(-d * 0.06 * dt);
        accum += trans * a * c;
        trans *= 1.0 - a;
      }
    }
    // The slab thins into the horizon haze instead of ending on a hard band just above it.
    colour = mix(colour, colour * trans + accum, smoothstep(0.015, 0.10, ray.z));
  }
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
  // REG2_3D_HOLEVIEW: below the horizon is where a missing piece of the level shows through, so it is painted
  // magenta and the gaps can be counted instead of hunted for in a screenshot.
  if (uHoleView > 0.5 && ray.z < -0.005) { colour = vec3(1.0, 0.0, 1.0); }
  oColour = vec4(colour, 1.0);
}
