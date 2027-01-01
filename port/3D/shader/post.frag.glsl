// The post pass (depth of field, motion blur, god rays). The GL path declares the inputs as plain
// uniforms; the Vulkan path (vulkan3d/post.frag.glsl) declares them in the PostFrame block (vulkan3d/post_frame.glsl)
// and binds the colour and depth images as samplers, so the body below is compiled by both.
#ifndef REG2_VK_UNIFORMS
in vec2 vUv;
uniform sampler2D uImage;
uniform sampler2D uDepth;
uniform vec2 uTexel;
uniform float uNear;
uniform float uFar;
uniform float uFocus;
uniform float uDof;
uniform float uRays;
uniform vec2 uSunUv;
uniform float uSunFront;
uniform vec3 uSunColour;
uniform float uTime;
// Camera basis of this frame and of the previous one, for the per-pixel motion vectors of the motion blur: the
// world point under the pixel is rebuilt from the depth target and reprojected into the last frame's camera.
uniform vec3 uEye;
uniform vec3 uRight;
uniform vec3 uUp;
uniform vec3 uFwd;
uniform vec2 uTan;
uniform vec3 uPrevEye;
uniform vec3 uPrevRight;
uniform vec3 uPrevUp;
uniform vec3 uPrevFwd;
uniform vec2 uPrevTan;
uniform float uBlur;
// Turn 586: the post pass's image effects — bloom strength (0 off) and FXAA (1 on).
// Turn 682: the Vulkan programs take the same slot as uGi (post_frame.glsl) — the global illumination strength; the
// GL programs keep the bloom they had.
uniform float uBloom;
uniform float uFxaa;
// Turn 760: the highlight roll-off (0 off, 1 on): the camera's soft shoulder over the finished 3D picture.
uniform float uTone;
// Turn 896: how much of the sun or moon's disc the cloud deck leaves visible (0..1, from the same cloud field the
// sky marches), so the god rays go behind a cloud with the disc they come from.
uniform float uSunCloud;
// Turn 921: the 3D views' heat shimmer — how many fires uHeat holds and, per fire, its cell (xyz) and level (w),
// strongest first (the heat haze module's own list, PortHeatHaze::Sources3D).
uniform int uHeatCount;
uniform vec4 uHeat[8];
// GTA2_HAZE3D_DEBUG=1: the heat of the pixel as a colour ramp instead of the shimmer (the 3D twin of the 2D view's
// GTA2_HAZE_DEBUG).
uniform float uHeatDebug;
// Turn 1145: the shock waves of the blasts (PortBlastExtras::ShockWaves), two rows each: the middle and the radius in cells,
// then the strength (0: no more waves) and the thickness of the front.
uniform vec4 uWave[8];
// Turn 1004: the light gather (gather.glsl, blur.glsl): its two half-size pictures, their size and whether it ran.
uniform sampler2D uGatherSurface;
uniform sampler2D uGatherAirTex;
uniform vec2 uGatherDim;
uniform float uGatherOn;
// Turn 1005: the picture is in half floats and still holds what is brighter than white.
uniform float uHdrPost;
// The picture has been through the temporal anti-aliasing (taa.glsl), the depth has not.
uniform float uResolved;
out vec4 oColour;
#endif
float Lin(float d)
{
  float z = d * 2.0 - 1.0;
  return 2.0 * uNear * uFar / max(uFar + uNear - z * (uFar - uNear), 1e-4);
}
float Luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
// Turn 921: the heat shimmer over the fires in the 3D views (the 2D view's own haze is port/renderer/haze.cpp:
// it masks the flame sprites, which the 3D pipeline does not draw, so the fires' world positions come from the same
// heat haze module instead). A pixel is lifted to a fire's depth plane and its distance to a column that starts at
// the fire's base, peaks half a cell above it and thins out by two and a half cells; a pixel nearer than the fire
// (a wall in front of it) gets none. The shimmer is a scrolling two-phase turbulence in the world — it flows
// upward (+z) and does not swim with the camera — and moves the picture by about 3 cm at the fire's depth.
// Turn 1145: a blast's front is a shell of dense air that runs out from it. It bends what is seen through its rim, and what it
// passes over: the road, the walls and the cars where they stand just now that far from the middle. Returns how far off the
// picture is read; `glow` is how much light the front adds.
vec2 PostWaveOffset(vec2 uv, float z, out float glow)
{
  glow = 0.0;
  vec2 off = vec2(0.0);
#ifndef REG2_LOW
  if (uWave[1].x <= 0.0) { return off; }
  vec2 ndc = uv * 2.0 - 1.0;
  vec3 ray = uFwd + uRight * (ndc.x * uTan.x) + uUp * (ndc.y * uTan.y); // one cell of depth long
  float ray2 = dot(ray, ray);
  for (int i = 0; i < 4; i++)
  {
    vec4 ball = uWave[i * 2];
    vec2 front = uWave[i * 2 + 1].xy;
    if (front.x <= 0.0) { break; }
    vec3 mid = ball.xyz - uEye;
    // The rim: where the line of sight grazes the shell, unless something stands nearer.
    float graze = dot(mid, ray) / ray2;
    vec3 out1 = ray * graze - mid;
    float s1 = (length(out1) - ball.w) / front.y;
    float rim = graze > 0.1 ? exp(-s1 * s1) * smoothstep(-0.15, 0.15, z - graze) * smoothstep(0.7, 2.0, graze) : 0.0;
    // And the surface the front runs over.
    vec3 out2 = ray * z - mid;
    float s2 = (length(out2) - ball.w) / (front.y * 0.8);
    float over = exp(-s2 * s2) * 0.8 * smoothstep(0.9, 2.4, z); // not the player's own back
    bool first = rim > over;
    vec3 away = first ? out1 : out2;
    float depth = max(first ? graze : z, 0.4), lens = max(rim, over);
    vec2 way = vec2(dot(away, uRight), dot(away, uUp));
    // The dense air draws the picture outwards, most in the middle of the front.
    float bend = lens * front.x * 0.16;
    off -= way / max(length(way), 1e-3) * bend * vec2(0.5 / (uTan.x * depth), 0.5 / (uTan.y * depth));
    glow += lens * front.x * (first ? 0.30 : 0.16);
  }
  off = clamp(off, vec2(-0.035), vec2(0.035));
#endif
  return off;
}
float HeatHash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float HeatNoise(vec2 p)
{
  vec2 i = floor(p), f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  float a = mix(HeatHash(i), HeatHash(i + vec2(1.0, 0.0)), f.x);
  float b = mix(HeatHash(i + vec2(0.0, 1.0)), HeatHash(i + vec2(1.0, 1.0)), f.x);
  return mix(a, b, f.y) * 2.0 - 1.0;
}
vec2 PostHeatOffset(vec2 uv, float z, out float heat)
{
  heat = 0.0;
#ifndef REG2_LOW
  int n = uHeatCount;
  if (n <= 0) { return vec2(0.0); }
  vec2 ndc = uv * 2.0 - 1.0;
  // The strongest fire's column at this pixel (a flamethrower stream or a stack of fires reports many sources at
  // one place: the heat of a pixel is one column, not their sum).
  float best = 0.0;
  vec3 bestP = vec3(0.0);
  float bestFz = 1.0;
  for (int i = 0; i < 8; i++)
  {
    if (i >= n) { break; }
    vec4 s = uHeat[i];
    vec3 rel = s.xyz - uEye;
    float fz = dot(rel, uFwd);
    if (fz <= 0.05 || z < fz - 0.4) { continue; }
    vec3 p = uEye + uFwd * fz + uRight * (ndc.x * uTan.x * fz) + uUp * (ndc.y * uTan.y * fz);
    vec3 d = p - s.xyz;
    float horiz = 1.0 - smoothstep(0.30, 1.00, length(d.xy));
    float vert = smoothstep(-0.30, 0.40, d.z) * (1.0 - smoothstep(0.9, 2.4, d.z));
    // A fire right before the eye (the driver of a burning car) shook the whole cabin: the bend grows with one over the
    // distance, and the cabin is no farther away than the fire.
    float h = s.w * horiz * vert * smoothstep(0.7, 1.6, fz);
    if (h > best)
    {
      best = h;
      bestP = p;
      bestFz = fz;
    }
  }
  heat = best;
  if (best < 0.01) { return vec2(0.0); }
  float t = uTime * 0.5;
  float pa = fract(t), pb = fract(t + 0.5);
  float wa = 1.0 - abs(1.0 - 2.0 * pa);
  vec2 q = vec2(dot(bestP, uRight), bestP.z) * 4.0;
  vec2 na = vec2(HeatNoise(q + vec2(3.7, -pa * 1.8)), HeatNoise(q + vec2(31.7, 17.3 - pa * 1.8)));
  vec2 nb = vec2(HeatNoise(q * 1.7 + vec2(11.3, -pb * 1.8)), HeatNoise(q * 1.7 + vec2(4.1, 27.9 - pb * 1.8)));
  vec2 wobble = na * wa + nb * (1.0 - wa);
  return wobble * (best * 0.03) * vec2(0.5 / (uTan.x * bestFz), 0.5 / (uTan.y * bestFz));
#else
  // No (void)uv: a cast to void is C, and GLSL ES compilers refuse it (Adreno: "'void' : cannot construct this type").
  return vec2(0.0);
#endif
}
// Turn 760: the highlight roll-off — the soft shoulder a camera (or a film curve) gives the brightest tones. Every
// pixel above 0.86 is compressed on its own brightness instead of being clamped per channel: the ratio of the
// channels stays (the hue is kept — a clipped channel is what turned a lit yellow lamp lens into a white blob), the
// mid-tones are untouched (0.86 stays 0.86), 1.0 lands at 0.95 and only a value far past white reaches it. It is
// applied to the finished picture of both renderers, after the post effects and the fill, so the sky, the sun's
// glint, additive sparks and the lamp emission all pass the same curve.
// Turn 1005: the one shoulder of the half-float picture. Everything up to 0.76 stays as it is; above it the light bends
// towards white and never gets there. The brightest channel sets the curve, so a colour keeps its hue, and only what is
// far over white (a headlight, the sun's disc, a flash) pales the way film does.
vec3 PostFilmShoulder(vec3 c)
{
  float hi = max(max(c.r, c.g), c.b);
  if (hi <= 0.76) { return c; }
  float shoulder = 0.76 + 0.24 * (1.0 - exp(-(hi - 0.76) / 0.34));
  return mix(c / hi, vec3(1.0), 0.45 * smoothstep(1.3, 4.0, hi)) * shoulder;
}
vec3 PostHighlightRolloff(vec3 c, float amount)
{
  if (amount <= 0.001) { return c; }
  float hi = max(max(c.r, c.g), c.b);
  if (hi > 0.86)
  {
    float shoulder = 0.86 + 0.14 * (1.0 - exp(-(hi - 0.86) / 0.14));
    c *= mix(hi, shoulder, amount) / hi;
  }
  return c;
}
// Turn 682: the world point under a texel, rebuilt from the depth target and the camera basis (the motion blur's
// own reconstruction, shared with the global illumination).
vec3 PostWorldPos(vec2 uv, out float z)
{
  z = Lin(textureLod(uDepth, uv, 0.0).r);
  vec2 ndc = uv * 2.0 - 1.0;
  return uEye + uFwd * z + uRight * (ndc.x * uTan.x * z) + uUp * (ndc.y * uTan.y * z);
}
#ifdef REG2_VK_UNIFORMS
#ifndef REG2_GI_TAPS
#define REG2_GI_TAPS 8
#endif
// Turn 682: the world-space normal of the surface under the pixel, from the depth reconstruction's neighbours
// (the post pass has no normal target: this one is the facet normal the depth map implies, exact on a flat wall,
// the road or a roof and only smeared across a genuine depth step, where the cosine weight below throws the tap
// away anyway). The taps are taken one texel either side rather than from dFdx/dFdy: screen derivatives differ
// between the pixels of one 2x2 quad, so the cosine weight came out per-pixel and left a faint stipple on the road.
vec3 PostWorldNormal(vec3 world, vec3 dx, vec3 dy)
{
  vec3 n = cross(dx, dy);
  float l = length(n);
  n = l > 1e-12 ? n / l : vec3(0.0, 0.0, 1.0);
  return dot(n, uEye - world) < 0.0 ? -n : n;
}
#endif
// FXAA (turn 586): the 3D view renders into a single-sample target, so thin world lines (poles, fences, roof
// edges, car outlines) arrive as staircases. The four corner lumas give an edge's direction and two or four taps
// along it blend across the edge only — the luma range keeps flat areas untouched, so tile art and text stay
// exactly as they are. Runs on the raw 3D picture, before the depth of field and the blur soften it.
vec3 PostFxaa(vec3 centre)
{
  vec2 tx = uTexel;
  vec3 nw = texture(uImage, clamp(vUv + vec2(-tx.x, -tx.y), vec2(0.0), vec2(1.0))).rgb;
  vec3 ne = texture(uImage, clamp(vUv + vec2(tx.x, -tx.y), vec2(0.0), vec2(1.0))).rgb;
  vec3 sw = texture(uImage, clamp(vUv + vec2(-tx.x, tx.y), vec2(0.0), vec2(1.0))).rgb;
  vec3 se = texture(uImage, clamp(vUv + vec2(tx.x, tx.y), vec2(0.0), vec2(1.0))).rgb;
  float lNW = Luma(nw), lNE = Luma(ne), lSW = Luma(sw), lSE = Luma(se), lM = Luma(centre);
  float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
  float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
  if (lMax - lMin < max(0.0312, lMax * 0.125)) { return centre; }
  vec2 dir = vec2(-((lNW + lNE) - (lSW + lSE)), (lNW + lSW) - (lNE + lSE));
  float dirReduce = max((lNW + lNE + lSW + lSE) * (0.25 / 8.0), 1.0 / 128.0);
  float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
  dir = clamp(dir * rcpDirMin, vec2(-8.0), vec2(8.0)) * tx;
  vec3 a = 0.5 * (texture(uImage, clamp(vUv + dir * (1.0 / 3.0 - 0.5), vec2(0.0), vec2(1.0))).rgb +
                  texture(uImage, clamp(vUv + dir * (2.0 / 3.0 - 0.5), vec2(0.0), vec2(1.0))).rgb);
  vec3 b = a * 0.5 + 0.25 * (texture(uImage, clamp(vUv - dir * 0.5, vec2(0.0), vec2(1.0))).rgb +
                             texture(uImage, clamp(vUv + dir * 0.5, vec2(0.0), vec2(1.0))).rgb);
  float lB = Luma(b);
  return (lB < lMin || lB > lMax) ? a : b;
}
// Turn 1004: the gather's half-size pictures at a full-size pixel: the four texels around it, each counted by how near
// its surface is in depth, so the light of a roof does not run over its edge onto the street below.
void PostGather(vec2 uv, float z, out vec4 surface, out vec4 air)
{
  vec2 q = uv * uGatherDim - 0.5;
  vec2 b = floor(q), f = q - b;
  surface = vec4(0.0);
  air = vec4(0.0);
  float sum = 0.0;
  for (int i = 0; i < 4; i++)
  {
    vec2 o = vec2(float(i & 1), float(i >> 1));
    vec2 p = clamp((b + o + 0.5) / uGatherDim, 0.5 / uGatherDim, 1.0 - 0.5 / uGatherDim);
#ifdef REG2_HALF_INPUT
    float zs = textureLod(uHalfDepth, p, 0.0).r;
#else
    float zs = Lin(textureLod(uDepth, p + 0.5 * uTexel, 0.0).r);
#endif
    vec2 g = mix(1.0 - f, f, o);
    float w = (g.x * g.y + 0.02) / (0.004 + abs(zs - z) / z);
    surface += textureLod(uGatherSurface, p, 0.0) * w;
    air += textureLod(uGatherAirTex, p, 0.0) * w;
    sum += w;
  }
  surface /= sum;
  air /= sum;
}
vec3 PostLight(vec3 col, vec4 surface, vec4 air)
{
  float lum = Luma(col);
  col *= mix(surface.a, 1.0, smoothstep(0.65, 1.0, lum));
// Light falls on the material: it multiplies what the surface shows, so the texture keeps its contrast. What is lit
// already has its light; a floor of its own lets a surface near black take a little too.
  col += (col * 1.25 + 0.015) * surface.rgb * (1.0 - smoothstep(0.30, 0.85, lum));
  return col * air.a + air.rgb;
}
#ifdef REG2_JOIN
// Ahead of the temporal anti-aliasing the gather is laid over the target by itself (vulkan3d/join.comp.glsl, RunTaa in
// pass3d.cpp) and the post pass finds it in the picture.
vec3 PostJoined(vec3 col, float z)
{
  vec4 surface, air;
  PostGather(vUv, z, surface, air);
  return PostLight(col, surface, air);
}
#ifndef REG2_VK_UNIFORMS
void main()
{
  oColour = vec4(PostJoined(texture(uImage, vUv).rgb, Lin(texture(uDepth, vUv).r)), 1.0);
}
#endif
#else
void main()
{
  vec3 col = texture(uImage, vUv).rgb;
  float z = Lin(texture(uDepth, vUv).r);
  if (uResolved > 0.5)
  {
// The depth moves by a part of a pixel every frame: at an outline it is now the pole, now the sky behind it, and the depth of
// field flickered there. The nearest surface around the pixel is the same one in every frame.
    vec2 t = 1.0 / vec2(textureSize(uDepth, 0));
    float a = min(texture(uDepth, vUv + vec2(t.x, 0.0)).r, texture(uDepth, vUv - vec2(t.x, 0.0)).r);
    float b = min(texture(uDepth, vUv + vec2(0.0, t.y)).r, texture(uDepth, vUv - vec2(0.0, t.y)).r);
    float c = min(texture(uDepth, vUv + t).r, texture(uDepth, vUv - t).r);
    float d = min(texture(uDepth, vUv + vec2(t.x, -t.y)).r, texture(uDepth, vUv + vec2(-t.x, t.y)).r);
    z = min(z, Lin(min(min(a, b), min(c, d))));
// What the history's filter took from the finest detail, back within the colours around the pixel: no halo beside an edge.
    vec3 n = texture(uImage, vUv + vec2(0.0, uTexel.y)).rgb, s = texture(uImage, vUv - vec2(0.0, uTexel.y)).rgb;
    vec3 e = texture(uImage, vUv + vec2(uTexel.x, 0.0)).rgb, w = texture(uImage, vUv - vec2(uTexel.x, 0.0)).rgb;
    col = clamp(col + (col - 0.25 * (n + s + e + w)) * 0.5, min(col, min(min(n, s), min(e, w))), max(col, max(max(n, s), max(e, w))));
  }
// Turn 921: the heat shimmer over the fires, ahead of the image effects: the picture is read a little off where a
// fire's rising air is, so the flames' own outline and everything behind it wobble without any colour change.
  {
    float heat = 0.0;
    vec2 heatOff = PostHeatOffset(vUv, z, heat);
    if (uHeatDebug > 0.5 && heat > 0.01)
    {
      col = mix(col, vec3(heat, 0.3 * heat, 1.0 - heat), 0.6);
    }
    else if (heatOff.x != 0.0 || heatOff.y != 0.0)
    {
      vec2 hq = clamp(vUv + heatOff, vec2(0.001), vec2(0.999));
// A nearer body (the player standing in front of the fire) is not part of the hot air: where the offset would read
// one, the pixel keeps its own colour instead of taking a ghost outline of him.
      if (Lin(texture(uDepth, hq).r) >= z - 0.5)
      {
        col = texture(uImage, hq).rgb;
      }
    }
  }
  {
    float glow = 0.0;
    vec2 waveOff = PostWaveOffset(vUv, z, glow);
    if (glow > 0.004)
    {
      vec2 wq = clamp(vUv + waveOff, vec2(0.001), vec2(0.999));
      // The two ends of the spectrum part a little in it.
      vec2 wr = clamp(vUv + waveOff * 1.12, vec2(0.001), vec2(0.999));
      // A body nearer than the front is not drawn a second time beside itself.
      if (min(Lin(texture(uDepth, wq).r), Lin(texture(uDepth, wr).r)) >= min(z, 40.0) * 0.6)
      {
        col = vec3(texture(uImage, wr).r, texture(uImage, wq).gb);
      }
      col = col * (1.0 + glow) + vec3(0.10, 0.095, 0.085) * glow;
    }
  }
  if (uFxaa > 0.5) { col = PostFxaa(col); }
// Depth of field: the eye's focus is the character (uFocus, cells along the view); a surface off it is blurred
// by its circle of confusion with a small golden-angle disc of the scene (depth-aware so an edge does not smear
// the foreground across the background).
  if (uDof > 0.001)
  {
// The blur is kept off everything the player works with: the character and the street around him stay sharp
// (the first version blurred anything past twice the focus distance, so a car across the road and a sign over
// the roof came out smeared). Only what is far away softens (from six cells past the focus to forty-five), and
// something right against the lens.
    float farCoc = smoothstep(6.0, 45.0, z - uFocus) * 0.60;
    float nearCoc = (1.0 - smoothstep(0.18 * uFocus, 0.55 * uFocus, z)) * 0.50;
    float coc = clamp(farCoc + nearCoc, 0.0, 1.0) * uDof;
    if (coc > 0.02)
    {
      vec2 rad = uTexel * (1.0 + coc * 9.0);
      vec3 acc = col;
      float wsum = 1.0;
      for (int i = 0; i < 10; i++)
      {
        float fi = float(i);
        float a = fi * 2.39996323;
        float r = sqrt((fi + 0.5) / 10.0);
        vec2 p = vUv + vec2(cos(a), sin(a)) * r * rad;
        float zs = Lin(texture(uDepth, p).r);
        float ws = max(1.0 - abs(zs - z) / max(z, 1.0) * 0.7, 0.12);
        acc += texture(uImage, p).rgb * ws;
        wsum += ws;
      }
      col = acc / wsum;
    }
  }
// Motion blur: the world point under the pixel is rebuilt from the depth target (view depth from Lin, the ray from
// the camera basis) and carried into the previous frame's camera — the difference of the two screen positions is
// that point's motion on screen. The colour is the average along that vector (six taps, jittered per pixel so the
// banding of a fixed tap pattern does not show). A pixel whose reprojection lands behind the old camera is left
// alone; the sky (depth 1) only gets the rotation of the view.
  if (uBlur > 0.001)
  {
    vec2 ndc = vUv * 2.0 - 1.0;
    vec3 world = uEye + uFwd * z + uRight * (ndc.x * uTan.x * z) + uUp * (ndc.y * uTan.y * z);
    vec3 rel = world - uPrevEye;
    float pz = dot(rel, uPrevFwd);
    if (pz > 0.05)
    {
      vec2 puv = vec2(0.5) + 0.5 * vec2(dot(rel, uPrevRight) / (pz * uPrevTan.x),
                                      dot(rel, uPrevUp) / (pz * uPrevTan.y));
      vec2 vel = (vUv - puv) * uBlur;
// Clamp the streak by its length: a wall a hand's width from the lens reprojects across half the screen in one
// frame, and letting that through smeared the whole picture into one grey (the blur has to stay a streak, not a
// wash). 0.012 of the frame is about 30 pixels on a 2560 wide target.
      float vl = length(vel);
      vel *= vl > 0.012 ? 0.012 / vl : 1.0;
      if (vl > 1e-5)
      {
        float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
        vec3 acc = vec3(0.0);
        for (int i = 0; i < 8; i++)
        {
          float t = (float(i) + jitter) / 8.0 - 0.5;
          acc += texture(uImage, clamp(vUv + vel * t, vec2(0.0), vec2(1.0))).rgb;
        }
        col = acc / 8.0;
      }
    }
  }
  if (uSunFront > 0.0)
  {
    float inside = (uSunUv.x > -0.3 && uSunUv.x < 1.3 && uSunUv.y > -0.3 && uSunUv.y < 1.3) ? 1.0 : 0.0;
    float occ = texture(uDepth, clamp(uSunUv, vec2(0.0), vec2(1.0))).r;
    // Turn 896: the sun or moon sits behind the cloud deck: uSunCloud is how much of its disc the deck leaves
    // visible (the same cloud field the sky marches), so a cloud takes the rays away with the disc.
    float vis = step(0.9995, occ) * inside * clamp(uSunFront, 0.0, 1.0) * clamp(uSunCloud, 0.0, 1.0);
    if (vis > 0.001)
    {
// God rays: a radial march from the pixel toward the sun through the bright sky near it (the depth mask keeps
// buildings, cars and the ground out of it, so a roof or a wall between sun and pixel leaves its own shaft).
// Turn 896: 20 taps with an interleaved-gradient jitter per pixel (the 12 fixed taps stepped the banding on a
// smooth sky), a weighted decay toward the sun, and the knee lowered from 0.86 to 0.74 so the bright air around
// the disc feeds the rays too. Low and mid sun the air is thicker: uSunCloud and the sun's own colour scale it.
#if defined(REG2_LOW)
      const int kRayTaps = 10;
#else
      const int kRayTaps = 20;
#endif
      if (uRays > 0.001)
      {
        vec2 sunP = clamp(uSunUv, vec2(0.0), vec2(1.0));
        vec2 dir = (sunP - vUv) / float(kRayTaps);
        float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
        vec3 acc = vec3(0.0);
        vec2 p = vUv + dir * jitter;
        for (int i = 0; i < kRayTaps; i++)
        {
          p += dir;
          vec2 q = clamp(p, vec2(0.0), vec2(1.0));
          vec3 c = texture(uImage, q).rgb;
          float m = max(Luma(c) - 0.74, 0.0) * step(0.9995, texture(uDepth, q).r);
          // The air nearer the sun carries more light: the taps close to the disc weigh more than the far end.
          float w = 1.0 - 0.55 * (float(i) + 0.5) / float(kRayTaps);
          acc += c * (m * w);
        }
        col += acc / float(kRayTaps) * uSunColour * (uRays * vis * 1.35);
      }
    }
  }
  if (uGatherOn > 0.5)
  {
// Turn 1004: the contact occlusion spares what glows by itself, then the bounce, and the air goes over everything.
    vec4 surface, air;
    PostGather(vUv, z, surface, air);
// REG2_3D_GATHERVIEW: 1 the bounce, 2 the occlusion, 3 the air's light, 4 what the fog from above leaves.
    if (uGatherOn > 1.5)
    {
      vec3 view = uGatherOn < 2.5 ? surface.rgb * 2.0 : (uGatherOn < 3.5 ? vec3(surface.a) : (uGatherOn < 4.5 ? air.rgb * 2.0 : vec3(air.a)));
      oColour = vec4(clamp(view, 0.0, 1.0), 1.0);
      return;
    }
    col = PostLight(col, surface, air);
  }
#ifdef REG2_VK_UNIFORMS
// Global illumination (turn 682): on the Vulkan path this replaces the bloom pass — the BLOOM option's strength
// (row 14.x, uGi) now feeds a screen-space diffuse bounce instead of a glow. Each surface point gathers the
// finished 3D picture of the surfaces around it with a golden-angle spiral of 8 taps, weighted by the cosine to
// the receiver's own normal (a wall beside a sunlit street takes the street's bounce, a roof faces up and takes
// none of the sunlit wall's) and by the disc's area at that radius (the taps sum like solid angle). The disc is
// sized in world cells at the pixel's depth (the street at your feet and the roof across the road collect the
// same neighbourhood) and clamped to 3 % of the screen; the sky is never a surface to bounce off (the world
// shader's sky irradiance owns that light). What the pixel receives is the part of that gathered light brighter
// than the pixel itself, tinted by the receiver's own hue (its colour without its brightness) — so a shaded
// street takes the light of the sunlit facade beside it, and a lit surface does not gain from sampling itself.
  if (uGi > 0.001 && z < 150.0)
  {
// The receiver: the world point and the facet normal (six depth reads, so only where the bounce runs).
  float giZ = 0.0;
  vec3 giP = PostWorldPos(vUv, giZ);
// The centres of the first and the last texel: with a fixed margin both neighbours of a pixel at the picture's edge
// were the same point, and its normal pointed straight up.
  vec2 giLo = 0.5 * uTexel;
  vec2 giHi = vec2(1.0) - giLo;
  float giDz;
  vec3 giN = PostWorldNormal(giP,
                             PostWorldPos(clamp(vUv + vec2(uTexel.x, 0.0), giLo, giHi), giDz) -
                             PostWorldPos(clamp(vUv - vec2(uTexel.x, 0.0), giLo, giHi), giDz),
                             PostWorldPos(clamp(vUv + vec2(0.0, uTexel.y), giLo, giHi), giDz) -
                             PostWorldPos(clamp(vUv - vec2(0.0, uTexel.y), giLo, giHi), giDz));
    float gi = min(uGi, 1.6);
    float reachW = 1.0 + 2.5 * gi;
    vec2 reachUv = vec2(reachW / max(2.0 * uTan.x * giZ, 1e-3), reachW / max(2.0 * uTan.y * giZ, 1e-3));
    reachUv = min(reachUv, vec2(0.03));
    vec3 bsum = vec3(0.0);
    float wsum = 0.0;
    for (int i = 0; i < REG2_GI_TAPS; i++)
    {
      float r = sqrt((float(i) + 0.5) / float(REG2_GI_TAPS));
      float a = float(i) * 2.39996323;
      vec2 off = vec2(cos(a), sin(a)) * r;
      vec2 p = clamp(vUv + off * reachUv, giLo, giHi);
      float zs;
      vec3 ws = PostWorldPos(p, zs);
// The sky (the far plane) is not a surface to bounce off, and a tap further than the disc's reach means a depth
// step the screen-space disc crossed (a wall behind the street).
      if (zs > 150.0) { continue; }
      vec3 d = ws - giP;
      float dist2 = dot(d, d);
      if (dist2 < 1e-4 || dist2 > reachW * reachW * 6.25) { continue; }
      float cosR = dot(giN, d * inversesqrt(dist2));
      if (cosR <= 0.05) { continue; }
      vec3 sc = textureLod(uImage, p, 0.0).rgb;
// The taps fall in the same spiral in every pixel — a per-pixel rotation or radius dither at 8 taps showed up as a
// stipple on the flat road and on the walls — so the kernel shape alone carries the average: the outer ring of the
// disc is weighted up (r2) and the near taps, which mostly look at the pixel's own surface, down.
      float w = (r * r) * (cosR / (1.0 + dist2 * 1.4));
      bsum += min(sc, vec3(0.62)) * w;
      wsum += w;
    }
// The gathered colour is the neighbourhood's light. What the surface gets is only the part of it brighter than the
// surface itself: a lit van's own pixels gain nothing from sampling the lit van (the first version added the whole
// gather, which washed every bright body out and drew a halo of blurred copies around the police vans), while the
// shaded street beside them takes their light. The receiver's own hue tints it (faded to neutral in the near-black
// where a hue would be noise), so a red brick wall bounces red light and grey tarmac stays grey.
    vec3 around = bsum / max(wsum, 1e-4);
    vec3 fill = max(around - col, vec3(0.0));
    float lum = Luma(col);
    vec3 hue = mix(vec3(1.0), clamp(col / max(lum, 1e-3), vec3(0.0), vec3(1.8)), smoothstep(0.02, 0.16, lum));
// How much of the disc is that light (the r2 weights of all taps add up to half their number): one tap that hits a van
// is a small part of it, and with the whole colour of it each tap stamped a copy of the van's outline beside it. A
// surface never gets brighter than the light around it. A surface within a cell or two of the eye is the character
// himself, whose arm would light his own vest: the bounce fades in over the first cells of depth (turn 701).
    float cover = wsum / (0.5 * float(REG2_GI_TAPS)) * smoothstep(1.4, 2.4, giZ);
// After dark the frame is already dim and the same fill would wash the night out: 45 % less of it under the moon.
    col += min(hue * fill * (uGi * 3.2 * cover), fill) * (1.0 - 0.45 * uGiNight);
  }
#else
// Bloom (turn 586): the bright spots of the 3D picture (lamps, headlights, the explosion and muzzle-flash quads,
// the sun's disc and glint) glow into the air around them. A golden-angle spiral of 16 taps over the raw 3D
// picture, weighted by a brightness knee so only the bright parts bloom, added to the finished frame; the BLOOM
// option scales the glow and widens its reach (0 = the pass is skipped).
  if (uBloom > 0.001)
  {
// The reach is in pixels of a 1440-high target so the glow keeps its size relative to the picture at any resolution.
    float reach = (6.0 + 26.0 * min(uBloom, 1.6)) * (1.0 / max(uTexel.y, 1e-6)) / 1440.0;
    float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    vec3 glow = vec3(0.0);
    for (int i = 0; i < 16; i++)
    {
      float fi = float(i) + jitter;
      float r = sqrt((fi + 0.5) / 16.0);
      float a = fi * 2.39996323;
      vec2 p = clamp(vUv + vec2(cos(a), sin(a)) * r * reach * uTexel, vec2(0.0), vec2(1.0));
      vec3 s = texture(uImage, p).rgb;
      float l = max(max(s.r, s.g), s.b);
// Turn 760: the knee sat at 0.62..0.92, so the sky and the pavement — anything past mid-bright — fed the glow and
// the bloom added back up to 44 % of a bright pixel's own colour: at noon 12.4 % of the sky came out clipped white
// (measured, GL vs Vulkan with the bloom off: 0 %). 0.86..1.0 keeps the glow to the highlights that are actually
// near white (a lamp lens, the sun, a muzzle flash) and the gain is lower, so the halo stays and the sky does not
// blow out.
      glow += s * smoothstep(0.86, 1.0, l);
    }
    col += glow * (uBloom * 0.85 / 16.0);
  }
#endif
#ifndef REG2_VK_UNIFORMS
// Turn 962: the view change's veil and defocus (shader/veil.glsl, prepended to this source by pass3d.cpp). This pass
// draws the 3D picture straight into the game's frame, under the HUD the game draws next, so the HUD stays sharp —
// it used to run in the renderer's final present, over the HUD as well. The Vulkan frame takes the same veil in its
// composite instead (pass3d.cpp CompositeVulkanFrame, through present.frag.glsl); the Vulkan post pass leaves it out.
  col = Veil(col, uImage, vUv);
#endif
  col = uHdrPost > 0.5 ? PostFilmShoulder(col) : PostHighlightRolloff(col, uTone);
  oColour = vec4(clamp(col, 0.0, 1.0), 1.0);
}
#endif
