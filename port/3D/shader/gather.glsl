// Turn 1004: the light gather — one half-resolution pass between the 3D picture and the post pass, the same code in
// OpenGL (a fragment shader with two targets) and in Vulkan (vulkan3d/gather.comp.glsl), in the top-down view and in
// the 3D view. What it finds per pixel:
//   oSurface  rgb the light the surfaces around the pixel throw back at it (post.frag.glsl multiplies the surface by it), a the contact occlusion (1 = open)
//   oAir      rgb the light the air sends to the eye (sun shafts through the shadow map, the lamps' glow in haze and
//             rain, the ground fog seen from above, the bloom of the bright spots), a how much of the picture is
//             left behind the fog seen from above
// blur.glsl smooths both over the 4x4 noise tile and post.frag.glsl lays them over the full picture by depth.
//
// The includer supplies the core (core.glsl), the light table (lighting.glsl), the frame's camera uniforms, uImage /
// uDepth and the three parameter rows below, and calls Gather().
#ifndef REG2_VK_UNIFORMS
uniform vec4 uGatherMix;  // strengths: x occlusion, y bounce, z sun shafts, w bloom
uniform vec4 uGatherAir;  // x the lamps' glow, y the fog from above, z 1 in the top-down view, w Vulkan's ray queries on
uniform vec4 uGatherSize; // xy the full picture's texel, zw this pass's own texel
uniform vec4 uGatherSun;  // xy the sun's (the moon's) place in the picture, z the strength of its rays, 0 without them
#endif
#ifndef REG2_GATHER_TAPS
#define REG2_GATHER_TAPS 10
#endif
#ifndef REG2_SHAFT_STEPS
#define REG2_SHAFT_STEPS 10
#endif
#ifndef REG2_BLOOM_TAPS
#define REG2_BLOOM_TAPS 10
#endif
const float kGatherSky = 200.0; // further than this along the view is the sky dome, not a surface

float GatherLin(float d)
{
  float z = d * 2.0 - 1.0;
  return 2.0 * uNearFar.x * uNearFar.y / max(uNearFar.y + uNearFar.x - z * (uNearFar.y - uNearFar.x), 1e-4);
}
// The view ray of a picture point, one long along the camera's axis. Vulkan's rows run from the top.
vec3 GatherRay(vec2 uv)
{
  vec2 ndc = uv * 2.0 - 1.0;
#ifdef REG2_VK_UNIFORMS
  ndc.y = -ndc.y;
#endif
  return uFwd + uRight * (ndc.x * uTanHalf * uAspect) + uUp * (ndc.y * uTanHalf);
}
vec3 GatherPos(vec2 uv, out float z)
{
  z = GatherLin(textureLod(uDepth, uv, 0.0).r);
  return uEye + GatherRay(uv) * z;
}
// Turn 1089: the far-flung reads take a half-size copy of the picture and of its distances (reduce.frag.glsl): a fifth
// of a screen apart in the full ones, nearly every read missed the chip's cache.
#ifdef REG2_HALF_INPUT
vec3 GatherTapColour(vec2 uv) { return textureLod(uHalfImage, uv, 0.0).rgb; }
float GatherTapSky(vec2 uv) { return step(kGatherSky, textureLod(uHalfDepth, uv, 0.0).r); }
vec3 GatherTapPos(vec2 uv, out float z)
{
  z = textureLod(uHalfDepth, uv, 0.0).r;
  // The place the kept distance was read at.
  uv = (floor(uv / uGatherSize.zw) + 0.5) * uGatherSize.zw + 0.5 * uGatherSize.xy;
  return uEye + GatherRay(uv) * z;
}
#else
vec3 GatherTapColour(vec2 uv) { return textureLod(uImage, uv, 0.0).rgb; }
float GatherTapSky(vec2 uv) { return step(0.9995, textureLod(uDepth, uv, 0.0).r); }
vec3 GatherTapPos(vec2 uv, out float z) { return GatherPos(uv, z); }
#endif
// The surface's own plane out of the depth map: of the two neighbours on an axis the one nearer in depth, so the
// normal at a silhouette is the surface's and not the step's.
vec3 GatherNormal(vec2 uv, vec3 world, float z)
{
  vec2 t = uGatherSize.xy;
  float zl, zr, zu, zd;
  vec3 l = GatherPos(uv - vec2(t.x, 0.0), zl), r = GatherPos(uv + vec2(t.x, 0.0), zr);
  vec3 u = GatherPos(uv - vec2(0.0, t.y), zu), d = GatherPos(uv + vec2(0.0, t.y), zd);
  vec3 dx = abs(zl - z) < abs(zr - z) ? world - l : r - world;
  vec3 dy = abs(zu - z) < abs(zd - z) ? world - u : d - world;
  vec3 n = cross(dx, dy);
  float len = length(n);
  n = len > 1e-12 ? n / len : vec3(0.0, 0.0, 1.0);
  return dot(n, uEye - world) < 0.0 ? -n : n;
}
// 0..15 over a 4x4 tile, every row and column mixed: the tile blur.glsl averages exactly.
float GatherTile(ivec2 px)
{
  int x = px.x & 3, y = px.y & 3;
  int a = x ^ y;
  return float(((a & 1) << 3) | ((y & 1) << 2) | (a & 2) | ((y & 2) >> 1));
}

// The neighbourhood of a surface point: how much of it is closed off close by, and the light it throws back.
vec4 GatherSurface(vec2 uv, vec3 world, vec3 n, float z, float noise)
{
  const float kReach = 2.6; // cells: a street's half width
  vec2 reach = vec2(kReach) / (2.0 * uTanHalf * z * vec2(uAspect, 1.0));
  reach *= min(1.0, 0.16 / reach.y);
  float turn = noise * 6.2831853 / 16.0;
  vec3 light = vec3(0.0);
  float lightW = 0.0, closed = 0.0;
  for (int i = 0; i < REG2_GATHER_TAPS; i++)
  {
    float t = (float(i) + (noise + 0.5) / 16.0) / float(REG2_GATHER_TAPS);
    float a = float(i) * 2.39996323 + turn;
    vec2 p = uv + vec2(cos(a), sin(a)) * reach * (0.04 + 0.96 * t * sqrt(t));
    if (p.x <= 0.0 || p.y <= 0.0 || p.x >= 1.0 || p.y >= 1.0) { continue; }
    float zs;
    vec3 d = GatherTapPos(p, zs) - world;
    if (zs > kGatherSky) { continue; }
    float d2 = dot(d, d);
    if (d2 < 1e-5) { continue; }
    float len = sqrt(d2);
    float c = dot(n, d) / len;
    // Occlusion is a matter of the nearest cell; the baked volumes (SceneOcclusion) already know the walls.
    closed += max(c - 0.12, 0.0) * (1.0 - smoothstep(0.35, 1.30, len));
    if (c > 0.04)
    {
      float w = c / (1.0 + 0.45 * d2) * (1.0 - smoothstep(0.8 * kReach, 1.5 * kReach, len));
      light += min(GatherTapColour(p), vec3(0.90)) * w;
      lightW += w;
    }
  }
  vec3 around = light / max(lightW, 1e-4);
  // Weighed by how much of the surface's sky those around it fill.
  vec3 fill = around * clamp(lightW * 5.0 / float(REG2_GATHER_TAPS), 0.0, 1.0);
  float open = 1.0 - clamp(closed * 2.6 / float(REG2_GATHER_TAPS), 0.0, 0.85);
  return vec4(fill * uGatherMix.y, mix(1.0, open, uGatherMix.x));
}

// One look at the sun from a point in the air: the near map where it reaches, else the far one.
float GatherSunSeen(vec3 p)
{
  vec2 uv;
  if (uShadowNearTexel > 0.0)
  {
    float zn = ShadowCoordAt(p, uLightCentre, uLightNearExtent, uLightNearDepth, uv);
    if (uv.x > 0.01 && uv.x < 0.99 && uv.y > 0.01 && uv.y < 0.99)
    {
      return step(zn - 0.0006, textureLod(uShadowNearMap, uv, 0.0).r);
    }
  }
  float z = ShadowFarCoordAt(p, uv);
  if (uv.x < 0.01 || uv.x > 0.99 || uv.y < 0.01 || uv.y > 0.99 || z > 0.999) { return 1.0; }
  return step(z - 0.0006, textureLod(uShadowMap, uv, 0.0).r);
}

// How much of a lamp's light the haze along the ray sends to the eye: the falloff (1 - d^2/r^2)^2 has a closed
// integral along a straight line, plus a tight core round the lamp itself. No march, so a lamp costs a few dozen
// instructions and never bands.
float GatherLampAir(vec3 toLamp, vec3 dir, float tMax, float radius, float dense)
{
  float b = dot(toLamp, dir);
  float h2 = max(dot(toLamp, toLamp) - b * b, 0.0);
  float r2 = radius * radius;
  if (h2 >= r2) { return 0.0; }
  float s = sqrt(r2 - h2);
  float x0 = max(-s, -b), x1 = min(s, tMax - b);
  if (x1 <= x0) { return 0.0; }
  float A = 1.0 - h2 / r2, B = 1.0 / r2;
  vec2 x = vec2(x0, x1);
  vec2 x3 = x * x * x;
  vec2 f = A * A * x - (2.0 / 3.0) * A * B * x3 + 0.2 * B * B * x3 * x * x;
  // Turn 1162: the thicker the air, the wider and the duller the glow round the lamp, and the sooner it is lost.
  float k = sqrt(h2 + 0.05 + 0.55 * dense);
  float core = (atan(x1 / k) - atan(x0 / k)) / k;
  // A street's worth of lamps seen end to end must not add up to a white sky: the far ones fade out.
  return ((f.y - f.x) * 0.45 + core * (0.16 + 0.16 * dense) * A * A) * exp(-(0.045 + 0.05 * dense) * max(b, 0.0));
}

vec3 GatherLamps(vec3 dir, float tMax)
{
  float dense = SceneFogBlur();
  vec3 sum = vec3(0.0);
  int lightCount = uDynCount < kMaxDynLights ? uDynCount : kMaxDynLights;
  int groupCount = (lightCount + kDynLightGroup - 1) / kDynLightGroup;
  for (int g = 0; g < groupCount; g++)
  {
    // The ray against the group's sphere: most of the sixteens are nowhere near it.
    vec4 bound = uDynGroup[g];
    vec3 q = bound.xyz - uEye;
    float along = clamp(dot(q, dir), 0.0, tMax);
    vec3 off = q - dir * along;
    if (dot(off, off) > bound.w * bound.w) { continue; }
    int first = g * kDynLightGroup;
    int last = min(first + kDynLightGroup, lightCount);
    for (int i = first; i < last; i++)
    {
      vec4 posRange = uDynPosRange[i];
      vec3 toLamp = posRange.xyz - uEye;
      vec4 beam = uDynDir[i];
      if (beam.w > 0.0)
      {
        // A headlight: its beam where the ray passes it closest, over the width it has there.
        float t = clamp(dot(toLamp, dir), 0.0, tMax);
        float thick = 1.1;
        if (beam.w > 1.5)
        {
          // Car headlights reach far: the ray's nearest point to the line the beam runs along, and the more air the wider.
          vec3 axis = vec3(beam.xy, 0.0);
          float c = dot(axis, dir);
          float s = clamp((c * dot(toLamp, dir) - dot(toLamp, axis)) / max(1.0 - c * c, 0.02), 0.0, posRange.w);
          t = clamp(dot(toLamp + axis * s, dir), 0.0, tMax);
          // Turn 1124: half of what it was: a car turning at the corner washed the whole picture yellow, sky and all.
          thick = 0.18 + 0.18 * s;
        }
        vec3 p = uEye + dir * t;
        vec3 d = p - posRange.xyz;
        if (dot(d, d) > posRange.w * posRange.w) { continue; }
        float haze;
        SceneLightContribution(p, posRange.xyz, posRange.w, vec3(1.0), 1e6, beam, 0.0, haze);
        sum += uDynColourCeil[i].rgb * (haze * thick);
        continue;
      }
      sum += uDynColourCeil[i].rgb * GatherLampAir(toLamp, dir, tMax, max(posRange.w, 1e-3), dense);
    }
  }
  return sum;
}

vec3 GatherShafts(vec3 dir, float tMax, float sigma, float noise)
{
  if (uShadowTexel <= 0.0 || uSunStrength <= 0.01 || uModern < 0.5) { return vec3(0.0); }
  // Forward scattering: the haze is bright towards the sun; from above the eye looks away from it.
  // Turn 1159: a thick fog scatters the light many times over: it comes from all sides, and there is less of it.
  float dense = smoothstep(0.010, 0.040, sigma);
  float g = mix(0.60, 0.25, dense);
  float c = dot(dir, uSunDir);
  float phase = (1.0 - g * g) / pow(1.0 + g * g - 2.0 * g * c, 1.5);
  phase = max(phase, uGatherAir.z > 0.5 ? 0.80 : 0.20);
  // From above nothing but the storeys over the street holds haze: the steps go where it is.
  float t0 = dir.z < -0.5 ? max((uEye.z - 7.0) / -dir.z, 0.0) : 0.4;
  float t1 = min(tMax, 60.0);
  if (t1 <= t0) { return vec3(0.0); }
  float dt = (t1 - t0) / float(REG2_SHAFT_STEPS);
  float acc = 0.0, tau = 0.0;
  for (int i = 0; i < REG2_SHAFT_STEPS; i++)
  {
    vec3 p = uEye + dir * (t0 + dt * (float(i) + (noise + 0.5) / 16.0));
    float dtau = sigma * dt * min(exp(-0.30 * (p.z - 2.0)), 1.4);
    tau += dtau;
    acc += mix(GatherSunSeen(p), 0.65, 0.80 * dense) * dtau * exp(-tau); // turn 1162: the fog lights its own shadows
  }
  float cloud = SceneCloudShadow(uEye + dir * min(t1, 12.0), uSunDir, uCloudTime);
  vec3 shafts = uSunColour * (uSunStrength * cloud * phase * acc);
  return shafts / (1.0 + max(max(shafts.r, shafts.g), shafts.b) * 2.5 * dense);
}

vec3 GatherBloom(vec2 uv, float noise)
{
  vec3 sum = vec3(0.0);
  float turn = noise * 6.2831853 / 16.0;
  for (int i = 0; i < REG2_BLOOM_TAPS; i++)
  {
    float r = sqrt((float(i) + (noise + 0.5) / 16.0) / float(REG2_BLOOM_TAPS));
    float a = float(i) * 2.39996323 + turn;
    vec2 p = uv + vec2(cos(a) / uAspect, sin(a)) * r * r * 0.034;
    vec3 c = GatherTapColour(clamp(p, vec2(0.0), vec2(1.0)));
    // The brightest channel decides, so a red tail lamp blooms as a white one does.
    float hi = max(max(c.r, c.g), c.b);
    // With the half-float picture only what is over white: a sunlit wall is bright, it does not glow.
    sum += uHdr > 0.5 ? min(c * smoothstep(0.95, 1.7, hi), vec3(3.0)) : c * smoothstep(0.84, 1.0, hi);
  }
  return sum / float(REG2_BLOOM_TAPS);
}

// Turn 1029: the rays that fan out from the sun or the moon in the picture, out of the post pass: there they cost twenty
// far-flung reads for each full pixel, a millisecond at 1440p whenever the disc was in view. Here a quarter of the pixels
// take ten, and the blur over the noise tile makes 160 evenly spaced ones of them.
vec3 GatherSunRays(vec2 uv, float noise)
{
  const int kTaps = 10;
  vec2 sun = clamp(uGatherSun.xy, vec2(0.0), vec2(1.0));
  float off = max(abs(uGatherSun.x - 0.5), abs(uGatherSun.y - 0.5));
  if (off >= 0.8) { return vec3(0.0); }
  // Turn 1124: how much of the disc shows, read at nine spots over it: with one, a pole or a wire in front of it put the
  // rays of the whole picture out and on again as one walked by.
  float open = 0.0;
  for (int i = 0; i < 9; i++)
  {
    float a = float(i) * 2.39996323;
    vec2 at = sun + vec2(cos(a) / uAspect, sin(a)) * sqrt(float(i) / 9.0) * 0.016;
    open += textureLod(uDepth, clamp(at, vec2(0.0), vec2(1.0)), 0.0).r < 0.9995 ? 0.0 : 1.0;
  }
  open *= (1.0 - smoothstep(0.55, 0.8, off)) / 9.0;
  if (open <= 0.0) { return vec3(0.0); }
  vec3 sum = vec3(0.0);
  for (int i = 0; i < kTaps; i++)
  {
    float t = (float(i) + (noise + 0.5) / 16.0) / float(kTaps);
    // A twentieth of the way past the middle of the disc, so that both its halves count.
    vec2 p = clamp(mix(uv, sun, t + 0.05), vec2(0.0), vec2(1.0));
    vec3 c = GatherTapColour(p);
    float m = max(dot(c, vec3(0.299, 0.587, 0.114)) - 0.74, 0.0) * GatherTapSky(p);
    sum += c * (m * (1.0 - 0.55 * t)); // the air near the disc carries more light
  }
  return sum / float(kTaps) * uSunColour * (uGatherSun.z * open);
}

#ifdef REG2_RAY_QUERY
vec4 GatherTraced(vec3 world, vec3 n, float z, float tile, vec4 screen); // vulkan3d/gather_rays.glsl
#endif
void Gather(vec2 uv, ivec2 px, out vec4 oSurface, out vec4 oAir)
{
  // The middle of one full texel, not the corner between four.
  uv += 0.5 * uGatherSize.xy;
  float noise = GatherTile(px);
  float z;
  vec3 world = GatherPos(uv, z);
  bool sky = z > kGatherSky;
  oSurface = vec4(0.0, 0.0, 0.0, 1.0);
  if (!sky && uGatherMix.x + uGatherMix.y > 0.0)
  {
    vec3 n = GatherNormal(uv, world, z);
    oSurface = GatherSurface(uv, world, n, z, noise);
#ifdef REG2_RAY_QUERY
    if (z < 60.0) { oSurface = GatherTraced(world, n, z, noise, oSurface); }
#endif
  }
  vec3 ray = GatherRay(uv);
  vec3 dir = normalize(ray);
  float dist = min(length(ray) * z, 90.0);
  // What hangs in the air: the weather's fog, the rain, and a trace that is always there.
  float sigma = uFogDensity + 0.005 * uRain + 0.0012;
  vec3 air = vec3(0.0);
  if (uGatherMix.z > 0.0) { air += GatherShafts(dir, dist, sigma, noise) * uGatherMix.z; }
  if (uGatherAir.x > 0.0) { 
    // Rolled off: many lamps over one another glow, they do not burn out.
    vec3 glow = GatherLamps(dir, dist) * (min(sigma, 0.022) * uGatherAir.x); // a thicker fog hides as much of it as it lights
    air += glow / (1.0 + max(max(glow.r, glow.g), glow.b) * 1.6);
  }
  float left = 1.0;
  float thick = max(uFogDensity - 0.0045, 0.0);
  thick = thick / (1.0 + 48.0 * thick) * uGatherAir.y; // turn 1159: however thick, the street is seen from above
  if (uGatherAir.z > 0.5 && thick > 0.0)
  {
    // The street's fog from above: SceneFog starts six cells from the eye, which from up here is the pavement. It
    // lies in the streets and thins out over the roofs; two drifting layers above the ground give it depth.
    vec2 low = (uEye + ray * max(z - 0.4, 0.1)).xy;
    vec2 high = (uEye + ray * max(z - 1.4, 0.1)).xy;
    float n = SceneFogNoise(vec3(low * 0.42 + uCloudTime * vec2(0.30, 0.11), uCloudTime * 0.10)) * 0.6 +
              SceneFogNoise(vec3(high * 0.95 - uCloudTime * vec2(0.16, -0.23), 7.0 + uCloudTime * 0.13)) * 0.4;
    float tau = thick * 24.0 * exp(-0.38 * max(world.z - 2.0, 0.0)) * (0.20 + 1.70 * smoothstep(0.18, 0.82, n));
    left = max(exp(-tau), 0.50);
    air = air * (0.5 + 0.5 * left) + uSkyColour * (1.0 - left);
  }
  if (uGatherMix.w > 0.0) { air += GatherBloom(uv, noise) * uGatherMix.w; }
  air = min(air, vec3(1.5));
  // Past the limit: one reading in sixteen meets the disc, far over white, and the blur spreads it.
  if (uGatherSun.z > 0.001) { air += GatherSunRays(uv, noise); }
  oAir = vec4(air, left);
}
