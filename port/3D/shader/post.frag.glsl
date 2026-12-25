// The post pass (depth of field, motion blur, god rays, lens flare). The GL path declares the inputs as plain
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
uniform float uFlare;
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
// Turn 896: the cloud deck's state and how much of the sun or moon it leaves visible (0..1, from the same cloud
// field the sky marches), so the glare and the god rays go behind a cloud with the disc they come from.
uniform float uClouds;
uniform float uCloudTime;
uniform float uSunCloud;
// Turn 896: the lens flare of the frame's own lights — street lamps, headlights, brake lights, fires, explosions:
// the brightest few, projected by the CPU (pass3d.cpp FillPostValues) with their depth for the occlusion test and
// a halo size. uLightFlare is the strength (0 = off, the LENS FLARE option).
uniform float uLightFlare;
#ifndef REG2_POST_LIGHTS
#define REG2_POST_LIGHTS 6
#endif
uniform vec4 uLightA[REG2_POST_LIGHTS]; // xy screen uv, z view depth (cells), w strength
uniform vec4 uLightB[REG2_POST_LIGHTS]; // rgb colour, a halo radius (screen heights)
out vec4 oColour;
#endif
float Lin(float d)
{
  float z = d * 2.0 - 1.0;
  return 2.0 * uNear * uFar / max(uFar + uNear - z * (uFar - uNear), 1e-4);
}
float Luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
// Turn 760: the highlight roll-off — the soft shoulder a camera (or a film curve) gives the brightest tones. Every
// pixel above 0.86 is compressed on its own brightness instead of being clamped per channel: the ratio of the
// channels stays (the hue is kept — a clipped channel is what turned a lit yellow lamp lens into a white blob), the
// mid-tones are untouched (0.86 stays 0.86), 1.0 lands at 0.95 and only a value far past white reaches it. It is
// applied to the finished picture of both renderers, after the post effects and the fill, so the sky, the sun's
// glint, additive sparks and the lamp emission all pass the same curve.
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
void main()
{
  vec3 col = texture(uImage, vUv).rgb;
  float z = Lin(texture(uDepth, vUv).r);
#ifdef REG2_VK_UNIFORMS
// Turn 682: the global illumination's receiver — the world point and the facet normal, taken once at the top of
// main() so the derivatives stay in uniform control flow.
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
#endif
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
    // visible (the same cloud field the sky marches), so a cloud takes the glare and the rays away with the disc.
    float vis = step(0.9995, occ) * inside * clamp(uSunFront, 0.0, 1.0) * clamp(uSunCloud, 0.0, 1.0);
    if (vis > 0.001)
    {
// God rays: a radial march from the pixel toward the sun through the bright sky near it (the depth mask keeps
// buildings, cars and the ground out of it, so a roof or a wall between sun and pixel leaves its own shaft).
// Turn 896: 20 taps with an interleaved-gradient jitter per pixel (the 12 fixed taps stepped the banding on a
// smooth sky), a weighted decay toward the sun, and the knee lowered from 0.86 to 0.78 so the bright air around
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
// Lens flare: a warm halo around the sun and a row of tinted ghosts mirrored through the screen centre, the
// classic lens signature; the same visibility as the rays (a sun behind a building or a cloud has none).
      if (uFlare > 0.001)
      {
        vec2 s = clamp(uSunUv, vec2(0.0), vec2(1.0));
        float d = length(vUv - s);
        float halo = exp(-d * 12.0) * 0.12 + exp(-d * 4.0) * 0.025;
        col += uSunColour * halo * (uFlare * vis);
        vec2 v = s - 0.5;
        for (int i = 0; i < 5; i++)
        {
          float k = 0.35 + 0.42 * float(i);
          vec2 g = 0.5 - v * k;
          float gd = length(vUv - g);
          float disc = smoothstep(0.045 + 0.018 * float(i), 0.0, gd);
          vec3 tint = (i == 1 || i == 3) ? vec3(0.45, 0.72, 1.0) : vec3(1.0, 0.74, 0.42);
          col += tint * disc * (uFlare * vis * 0.045 * (1.0 - 0.12 * float(i)));
        }
      }
    }
  }
// Turn 896: the lens flare of the frame's own lights. Each of the few the CPU picked (the brightest that face the
// camera) draws a soft halo on its own screen position and two tinted ghosts mirrored through the screen centre,
// along the line its light takes through the lens. The occlusion is the depth at the light's own pixel: a lamp
// behind a wall, a car or the ground peeking over a roof edge leaves no flare. Aspect-corrected distances keep the
// halos round and the same size at any aspect ratio, in screen heights.
  if (uLightFlare > 0.001)
  {
    vec2 aspectFix = vec2(uTexel.y / max(uTexel.x, 1e-6), 1.0);
    vec2 centre = vec2(0.5);
    for (int i = 0; i < REG2_POST_LIGHTS; i++)
    {
      vec4 a = uLightA[i];
      float strength = a.w * uLightFlare;
      if (strength <= 0.002) { continue; }
      vec2 luv = a.xy;
      if (luv.x < -0.25 || luv.x > 1.25 || luv.y < -0.25 || luv.y > 1.25) { continue; }
      vec4 b = uLightB[i];
      float size = max(b.a, 0.01);
      float dh = length((vUv - luv) * aspectFix) / size;
      // The source's own bloom: a hot core and the soft halo the air around it carries.
      float core = exp(-dh * 16.0) * 0.90;
      float halo = exp(-dh * 5.0) * 0.55 + exp(-dh * 1.8) * 0.12;
      // The ghosts: the same light mirrored through the screen centre, a warm disc near the lens' axis and a
      // cooler, larger one further along the line — the classic signature of a real lens.
      vec2 g1 = centre - (luv - centre) * 0.62;
      vec2 g2 = centre - (luv - centre) * 1.18;
      float d1 = clamp(1.0 - length((vUv - g1) * aspectFix) / (size * 1.25), 0.0, 1.0);
      float d2 = clamp(1.0 - length((vUv - g2) * aspectFix) / (size * 1.95), 0.0, 1.0);
      float r1 = d1 * d1 * 0.30;
      float r2 = d2 * d2 * 0.16;
      if (core + halo + r1 + r2 <= 0.002) { continue; }
      // Occlusion: the surface at the light's own pixel. The tolerance is relative (and a little wide) because a
      // light lives on its source — a headlight's lens on the car's bodywork, a lamp on its post — so the nearest
      // surface is routinely a cell or two in front of the light's own centre; what it still catches is a wall,
      // a floor or a whole building between the eye and the light.
      float dz = Lin(texture(uDepth, clamp(luv, vec2(0.0), vec2(1.0))).r);
      if (dz < a.z * 0.82 - 0.5) { continue; }
      vec3 tint = b.rgb * (core + halo);
      tint += mix(b.rgb, vec3(1.0, 0.80, 0.55), 0.35) * r1;
      tint += mix(b.rgb, vec3(0.50, 0.66, 1.0), 0.70) * r2;
      col += tint * strength;
    }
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
  if (uGi > 0.001 && giZ < 150.0)
  {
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
  col = PostHighlightRolloff(col, uTone);
  oColour = vec4(clamp(col, 0.0, 1.0), 1.0);
}
