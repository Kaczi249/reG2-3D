#ifndef REG2_OUT_COLOUR
#define REG2_OUT_COLOUR(v) oColour = (v)
#endif
// Turn 543: a non-water tile is uploaded with PortTileRelief's border padding (turn 562: 80x80, 8 texels of its
// neighbour on every side) so the relief and the parallax sample can cross a tile edge without leaving the real
// art. Water tiles keep their raw 64x64 texture (their UVs repeat for the sea ring).
#ifndef REG2_UNPAINT
#define REG2_UNPAINT 0.35 // how much of a tile's painted shading is taken out (0 none, 1 all of it)
#endif
vec2 TileTextureUv(vec2 uv)
{
  return (uv * 64.0 + 8.0) / 80.0;
}
// Turn 1009: B is the share of wall in the texel (1) against window (0); the normal's Z is what X and Y leave of it.
vec3 ReliefNormal(vec4 relief)
{
  vec2 xy = relief.xy * 2.0 - 1.0;
  return vec3(xy, sqrt(max(1.0 - dot(xy, xy), 0.0)));
}
#if defined(REG2_RELIEF_RAYS)
// Turn 1006: the point of the tile's relief this pixel sees, for the walk to it and from it to the lights. All zero
// (gReliefNear) far away, on water and where the relief is off.
float gReliefNear = 0.0, gReliefHeight = 0.5, gReliefLod = 0.0, gReliefDepth = 0.0; // the depth in texels
vec2 gReliefUv = vec2(0.0);
vec3 gReliefT = vec3(1.0, 0.0, 0.0), gReliefB = vec3(0.0, 1.0, 0.0), gReliefN = vec3(0.0, 0.0, 1.0);
vec2 ReliefClamp(vec2 uv) { return clamp(uv, vec2(0.5 / 80.0), vec2(79.5 / 80.0)); }
float ReliefAt(vec2 uv) { return textureLod(uTileNrm, ReliefClamp(uv), gReliefLod).a; }
// Turn 1007: the step this pixel sees. x how much of it is drawn (0 none), y where across the tread (0 its nosing, 1 the
// foot of the next riser), z how far up the riser, w the step's height over its depth. gStepUp is level, up the flight.
vec4 gStep = vec4(0.0);
vec3 gStepUp = vec3(1.0, 0.0, 0.0);
float SceneReliefShadow(vec3 toLight)
{
  if (gStep.x > 0.01)
  {
    // The next riser stands between the tread and a light from up the flight.
    float up = dot(toLight, gStepUp);
    if (up <= 1e-4) { return 1.0; }
    float over = gStep.z + max(toLight.z, 0.0) / up * (1.0 - gStep.y) / gStep.w;
    return mix(1.0, smoothstep(0.75, 1.25, over), 0.85 * gStep.x);
  }
  if (gReliefNear <= 0.01) { return 1.0; }
  vec3 l = vec3(dot(toLight, gReliefT), dot(toLight, gReliefB), dot(toLight, gReliefN)) / max(length(toLight), 1e-4);
  if (l.z <= 0.0) { return 1.0; }
  // Up through what relief is left above the point; six reads, closer together near it.
  float room = max(0.86 - gReliefHeight, 0.0);
  vec2 run = l.xy / max(l.z, 0.18) * (gReliefDepth / 80.0);
  float over = 0.0;
  for (int i = 1; i <= 6; i++)
  {
    float t = float(i) / 6.0;
    t = room * t * (0.4 + 0.6 * t);
    over = max(over, (ReliefAt(gReliefUv + run * t) - gReliefHeight - t - 0.02) * (1.0 - 0.4 * float(i) / 6.0));
  }
  return 1.0 - 0.80 * gReliefNear * smoothstep(0.0, 0.16, over);
}
// A magnified texel's own shape: Catmull-Rom in five bilinear reads, held inside what the texture has around the point.
// Turn 1151: the grain's own value noise, in the tile's plane: X the noise (0..1), YZ how it rises along U and V. The four
// corners' hashes are taken together, and the slope comes with the value; five reads of the noise in space cost a fifth of
// the frame on a weak card.
vec3 GrainNoise(vec2 p)
{
  vec2 i = floor(p), f = p - i;
  vec4 a = fract(vec4(i.x, i.x + 1.0, i.x, i.x + 1.0) * 0.1031);
  vec4 b = fract(vec4(i.yy, i.yy + 1.0) * 0.1030);
  vec4 d = a * (2.0 * b + a) + 33.33 * (2.0 * a + b);
  vec4 h = fract((a + b + 2.0 * d) * (a + d));
  vec2 u = f * f * (3.0 - 2.0 * f), du = 6.0 * f * (1.0 - f);
  float x = h.y - h.x, y = h.z - h.x, xy = h.x - h.y - h.z + h.w;
  return vec3(h.x + u.x * x + u.y * y + u.x * u.y * xy, du.x * (x + u.y * xy), du.y * (y + u.x * xy));
}
vec3 TileArtNear(vec2 uv)
{
  vec2 at = uv * 80.0, centre = floor(at - 0.5) + 0.5, f = at - centre;
  vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
  vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f), w12 = w1 + w2;
  vec2 p0 = (centre - 1.0) / 80.0, p3 = (centre + 2.0) / 80.0, p12 = (centre + w2 / w12) / 80.0;
  vec3 mid = textureLod(uTile, p12, 0.0).rgb;
  vec4 sum = vec4(mid, 1.0) * (w12.x * w12.y);
  sum += vec4(textureLod(uTile, vec2(p12.x, p0.y), 0.0).rgb, 1.0) * (w12.x * w0.y);
  sum += vec4(textureLod(uTile, vec2(p0.x, p12.y), 0.0).rgb, 1.0) * (w0.x * w12.y);
  sum += vec4(textureLod(uTile, vec2(p3.x, p12.y), 0.0).rgb, 1.0) * (w3.x * w12.y);
  sum += vec4(textureLod(uTile, vec2(p12.x, p3.y), 0.0).rgb, 1.0) * (w12.x * w3.y);
  return max(sum.rgb / sum.a, vec3(0.0));
}
#endif
// Turn 1208: grass. A tile the game counts as grass is drawn again in layers over itself (world3d.cpp and vk3d.cpp,
// GrassLayer), and here the eye's ray looks for a blade under every layer: thin, leaning, moved by the wind.
// A blade stands only where the tile is green and takes the tile's own colour, so paths and kerbs in the picture stay bare.
#ifndef REG2_GRASS_HEIGHT
#define REG2_GRASS_HEIGHT 0.060 // the longest blade, in cells; also in world_vert_main.glsl
#endif
#ifndef REG2_GRASS_REACH
#define REG2_GRASS_REACH 14.0 // cells; kGrassReach in world3d.hpp
#endif
#if defined(REG2_GRASS) && !defined(REG2_LOW)
// How much of a texel is grass: greener than the mean of its red and blue, and no redder than green. Earth and sand are
// red first, paving is grey.
float GrassGreen(vec3 c)
{
  return smoothstep(0.08, 0.17, (c.g - 0.5 * (c.r + c.b)) / max(c.g, 0.04)) * smoothstep(0.93, 1.0, c.g / max(c.r, 0.02));
}
// The wind at a place, in blades' spacings at their tips.
vec2 GrassWind(vec2 at)
{
  float wave = sin(dot(at, vec2(3.1, 2.3)) - uTime * 1.9) * 0.5 + sin(dot(at, vec2(-1.3, 4.7)) - uTime * 2.7) * 0.3;
  wave *= 0.75 + 0.60 * sin(dot(at, vec2(0.55, 0.31)) - uTime * 0.9); // gusts that cross the lawn
  return vec2(0.80, 0.60) * (0.40 + wave) * 0.60;
}
// Tufts: the height of the blades follows a broad pattern too, not only the single blade.
float GrassTuft(vec2 at)
{
  vec2 p = at * 76.0;
  return 0.80 + 0.20 * sin(p.x * 0.61 + 1.7 * sin(p.y * 0.37)) * cos(p.y * 0.53);
}
// false: no blade here. `t` is the layer's height, 0 the ground to 1 the longest tip.
bool GrassBlade(vec2 at, float t, float far, float tuft, vec2 wind, out vec3 normal, out float tone)
{
  const float kBlades = 76.0; // to a side of a map cell: one in about 5 cm
  float best = 1e9;
  normal = vec3(0.0, 0.0, 1.0);
  tone = 1.0;
  vec2 p = at * kBlades;
  // Turn 1213: from two cells on a blade is a pixel or two wide, and the one that stands in this spacing is enough. The other
  // three only reach in from next door.
  int blades = far < 0.13 ? 4 : 1;
  vec2 base = floor(p - wind * t * t - (blades > 1 ? 0.5 : 0.0));
  for (int i = 0; i < blades; i++)
  {
    vec2 id = base + vec2(float(i & 1), float(i >> 1));
    vec2 key = mod(id, 4096.0);
    vec3 h = fract(vec3(key.xyx) * vec3(0.1031, 0.1030, 0.0973));
    h += dot(h, h.yxz + 33.33);
    h = fract((h.xxy + h.yzz) * h.zyx);
    float a = h.x, b = h.y, c = h.z;
    float tall = (0.42 + 0.58 * a) * tuft;
    if (t >= tall) { continue; }
    float k = t / tall;
    // (which way it bends: a sine and a cosine for every blade a ray looks at were most of the grass's cost)
    vec2 side = normalize(vec2(b - 0.5, fract(b * 61.7) - 0.5) + 1e-3);
    vec2 root = id + 0.5 + (vec2(a, c) - 0.5) * 0.8;
    vec2 d = p - (root + side * (0.55 * k * k) + wind * k * k);
    // A flat blade: wide across, thin along the way it bends, narrowing to its tip. Far off it is drawn wider, or it would
    // fall between two pixels.
    float across = dot(d, vec2(-side.y, side.x)), along = dot(d, side);
    float wide = mix(0.34, 0.50, far) * (1.0 - 0.75 * k * k), thin = mix(0.17, 0.42, far) * (1.0 - 0.6 * k);
    float q = (across * across) / (wide * wide) + (along * along) / (thin * thin);
    if (q < 1.0 && q < best)
    {
      best = q;
      normal.xy = side * (0.55 - 0.35 * k) + vec2(-side.y, side.x) * (across / wide) * 0.30 + wind * k * 0.25;
      tone = 0.86 + 0.28 * c;
    }
  }
  return best < 1.0;
}
#endif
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
    // A tile the game draws as a cut-out (fence, railing, scaffolding, a lamp with a hole in it) must not cast
    // the shadow of a solid block: the depth pass reads the same alpha the visible pass does and drops the
    // transparent pixels, so the sun passes through the gaps. Opaque tiles take the fast path and never sample.
    if (uAlphaTest > 0.5 && texture(uTile, TileTextureUv(vUv)).a < 0.5) { discard; }
    REG2_OUT_COLOUR(vec4(1.0));
    return;
  }
  // Planar reflection pass: everything at or below the water plane (including the water surface itself) is cut,
  // so the mirror target holds only what stands above the water.
  if (uReflectionClipOn > 0.5 && vWorld.z < uReflectionClipZ) { discard; }
  // REG2_3D_SHADOWVIEW: the shadow term itself, white lit and black shadowed. A shadow that never arrives looks
  // exactly like a shadow that was never computed; this tells them apart at a glance.
  if (uShadowView > 0.5) { vec3 sn = normalize(vNrm); if (dot(sn, uEye - vWorld) < 0.0) { sn = -sn; } REG2_OUT_COLOUR(vec4(vec3(SceneShadow(vWorld, sn, max(dot(sn, uSunDir), 0.0))), 1.0)); return; }
// REG2_3D_LAMPSHADOWVIEW: the lamp shadow terms (0 shadowed, 1 lit) — what night shadows are made of.
  if (uLampShadowView > 1.5) { float d = LampShadowDepth(vWorld, 0); REG2_OUT_COLOUR(vec4(d < 0.0 ? vec3(1.0, 0.0, 0.0) : vec3(d), 1.0)); return; }
  if (uLampShadowView > 0.5) { vec3 lv = normalize(vNrm); if (dot(lv, uEye - vWorld) < 0.0) { lv = -lv; } float sh = 1.0; for (int s = 0; s < kLampShadowSlots; s++) { if (uLampIndexA[s] >= 0) { sh = min(sh, ShadowLampSlot(vWorld, lv, s, kLampShadowStrength)); } } REG2_OUT_COLOUR(vec4(vec3(sh), 1.0)); return; }
  if (uFlat > 0.5) { float d = fract(sin(dot(vUv * 512.0, vec2(12.9898, 78.233))) * 43758.5453); REG2_OUT_COLOUR(vec4(FogAndFade(uFlatColour * (0.78 + 0.44 * d), vWorld), 1.0)); return; }
  vec4 texel = texture(uTile, uWater > 0.5 ? vUv : TileTextureUv(vUv));
#if defined(REG2_GRASS) && !defined(REG2_LOW)
  if (uGrass > 0.0)
  {
    vec3 up = normalize(vNrm);
    float away = distance(uEye, vWorld);
    float far = smoothstep(1.0, 5.5, away);
    // The lawn is drawn to the reach of its layers and thins out before it.
    float fade = 1.0 - smoothstep(0.60, 1.0, away / REG2_GRASS_REACH);
    vec2 gx = dFdx(vUv), gy = dFdy(vUv);
    // The layer is the lid of a slab. The eye's ray goes down through it in a few steps and stops at the first blade, so a
    // pixel is lit once a slab; a layer for every step cost four times as much. How far the ray drifts on its way down is
    // limited, or along the edge of a lawn the blades would stand out over the pavement.
    float slabs = floor(uGrass), lid = fract(uGrass) / max(fade, 0.05), deep = lid / (slabs + 1.0);
    vec3 sight = vWorld - uEye;
    vec2 drift = sight.xy / max(-sight.z, 0.22 * length(sight.xy) + 1e-4) * REG2_GRASS_HEIGHT * fade;
    vec3 broadArt = textureLod(uTile, TileTextureUv(vUv), 2.0).rgb;
    float green = GrassGreen(broadArt);
    if (fade <= 0.02 || green < 0.08) { discard; }
    vec2 wind = GrassWind(vWorld.xy);
    float tuft = GrassTuft(vWorld.xy + drift * 0.5 * deep);
    vec3 bladeN;
    float tone, t = 0.0;
    // Turn 1213: as many steps as the ray needs to cross the blades it passes, no more: one that looks down crosses few. It starts
    // at the tips of this tuft; over them there is nothing to find.
    float skip = clamp(lid - tuft, 0.0, deep);
    float crossed = length(drift) * 76.0 * (deep - skip);
    int steps = int(clamp(ceil(crossed * mix(1.0, 0.5, far) + 0.5), 1.0, mix(8.0, 4.0, far)));
    bool hit = false;
    for (int i = 0; i < steps && i < 20 && !hit; i++)
    {
      float down = mix(skip, deep, (float(i) + 0.5) / float(steps));
      t = lid - down;
      hit = t < 1.0 && GrassBlade(vWorld.xy + drift * down, t, far, tuft, wind, bladeN, tone);
    }
    if (!hit) { discard; }
    // At the edge of the green the blades are few and short.
    if (green < 2.3 * tone - 1.9 || t > green * 1.8) { discard; }
    vec3 own = textureGrad(uTile, TileTextureUv(vUv), gx, gy).rgb;
    // Dark between the roots, the tile's own brightness half way up, lighter at the tips where the light comes through.
    vec3 blade = mix(own, broadArt, 0.55) * mix(tone, 1.0, far) * mix(mix(0.66, 0.98, far), mix(1.42, 1.14, far), smoothstep(0.0, 0.85, t));
    blade *= mix(vec3(1.0), vec3(1.06, 1.03, 0.86), t * 0.8);
    vec3 bn = normalize(up + vec3(normalize(bladeN).xy, 0.0) * mix(0.75, 0.25, far));
    float nook = mix(mix(0.72, 1.0, t), 1.0, far);
    float bao = SceneOcclusion(up, vWorld) * nook;
#ifdef REG2_PATH_LIT
    gPathNook = nook;
#endif
    gFacetNormal = up;
    gNormalTurn = 0.0;
    blade *= mix(1.0, 0.80, clamp(uWet, 0.0, 1.0) * uModern);
    // No gloss: every blade near a neon sign threw a spark of its own.
    gHoldGlint = true;
    vec3 shone = Shade(blade, bn, vWorld, vec3(0.0), 14.0, bao, SceneFaceShade(vShade, up));
    REG2_OUT_COLOUR(vec4(SceneOut(FogAndFade(shone, vWorld)), 1.0));
    return;
  }
#endif
  // A tile the game draws with a cut-out: lamp posts, fences, scaffolding. The rest are opaque even where the
  // palette's entry has no alpha, so the test only runs for the batches the game flagged.
  // REG2_3D_CUTVIEW=2: magenta for every fragment of a cut-out batch, before the alpha test, so a surface that
  // survives the discard can still be told from a batch that is not a cut-out at all.
  if (uCutView > 1.5 && uAlphaTest > 0.5) { REG2_OUT_COLOUR(vec4(0.0, 1.0, 1.0, 1.0)); return; }
  // REG2_3D_POSVIEW: the world position itself, 1/256 of a cell per step, so a pixel can be asked where it is
  // instead of guessed from the picture.
  if (uPosView > 0.5) { REG2_OUT_COLOUR(vec4(fract(vWorld.x), fract(vWorld.y), fract(vWorld.z), 1.0)); return; }
  if (uAlphaTest > 0.5)
  {
    // In the distance a pixel holds the mean of many texels, and the alpha of a thin bar is lost in it. The threshold
    // falls with the tile's size on the screen, so that a lamp post or a wire stays whole, but not below the mean of
    // the whole tile (its smallest mip), or a grating would close.
    float texelsPerPixel = max(length(dFdx(vUv)), length(dFdy(vUv))) * 64.0;
    float tileMean = textureLod(uTile, vec2(0.5), 8.0).a;
    if (texel.a < clamp(tileMean, 0.5 / max(2.0 * texelsPerPixel - 1.0, 1.0), 0.5)) { discard; }
  }
  // REG2_3D_CUTVIEW: everything drawn by a tile the game marks as a cut-out comes out magenta. A surface that
  // is in the wrong place can then be told from the batch it came from instead of from its colour.
  if (uCutView > 0.5 && uAlphaTest > 0.5) { REG2_OUT_COLOUR(vec4(1.0, 0.0, 1.0, 1.0)); return; }
// A roof lid is a horizontal face the map draws for the view from above: from the street the camera sits under
// it and its art fills the sky over the building (the flat brown "ceiling" over a chamfered corner). The winding
// carries the face's own side — the map's lids wind up, the bake's soffits wind down — so an exactly horizontal
// opaque face is dropped when the eye is on the wrong side of it. Cut-out art (a hanging lamp, an awning, the
// overhead cables) and ramps (their top is the only face the map has) stay two-sided.
  if (uAlphaTest < 0.5 && abs(vNrm.z) > 0.999) { if (vNrm.z * (uEye.z - vWorld.z) < 0.0) { discard; } }
// The tile's own art, exactly as the original draws it: no decode, no tonemap, no grade, no procedural layer on
// top of it (no invented grain on grass, no damp patches on the road, no relief faked out of the pixels). What
// the 3D view adds is the sun's shape and its shadows — in Shade — and the fog.
  vec3 art = texel.rgb;
  vec2 artUv = TileTextureUv(vUv); // where in the tile this pixel looks: the relief moves it
  vec3 n = normalize(vNrm);
// The baked ambient occlusion from the surface's own normal, before the water's ripples turn it: the top-down
// view's AO (SceneOcclusion in the shared lighting), so a wall reads as dark in both views.
  float ao = SceneOcclusion(n, vWorld);
#ifdef REG2_PATH_LIT
  float aoBaked = ao;
#endif
  vec3 geoN = dot(n, uEye - vWorld) < 0.0 ? -n : n;
// Turn 859: how far the relief turns the face's normal (0 on a flat tile, up to ~0.3 on a bumpy one). The specular
// map's gloss is scaled down by it below — specular anti-aliasing: a shininess-96 glint on normals that wander
// per texel is sub-pixel sparkle that flickers as the camera moves, while the same tile's broad, widened sheen
// keeps its brightness.
  float bumpDev = 0.0;
  float glass = 0.0, windowed = 1.0; // smooth glass, and where a lit room may show
  vec3 lieN = geoN; // the face water lies on: the tread of a step
// Turn 543: relief from the tile's normal map (uTileNrm; the map's border heights were made equal to those of the
// tiles the map puts next to it, so the bumps of neighbours line up) and an optional parallax slide of the art and
// the relief along the view. The tangent frame comes from the world and UV derivatives, which follows the tile's
// rotation and flip flags for free. Only the shading normal is perturbed: AO, the sun/lamp shadow lookups
// (gFacetNormal) and the wet mask keep the geometric one. Both fade out as a tile's texel shrinks below a pixel.
#if !defined(REG2_LOW)
  if (uBumpStrength > 0.0 && uWater < 0.5 && uModern > 0.5)
  {
    vec2 duvx = dFdx(vUv);
    vec2 duvy = dFdy(vUv);
    vec3 dpx = dFdx(vWorld);
    vec3 dpy = dFdy(vWorld);
    float det = duvx.x * duvy.y - duvx.y * duvy.x;
    float longest = max(length(duvx), length(duvy)) * 64.0;
    // Turn 1137: a street or a ramp runs away from the eye along one side of its texels only, and the filter follows that
    // side (textureGrad): the relief goes by both sides, and reaches up to two and a half times as far.
    float texels = max(sqrt(length(duvx) * length(duvy)) * 64.0, longest * 0.4);
    // Turn 1130: from five texels a pixel on `fade` below is 0 and the face is flat: all that is left of the relief is
    // which part of it is window, and that only matters after dark. A slope may be a flight of steps, which stay longer.
    bool slope = uParallax > 0.0 && geoN.z > 0.2 && geoN.z < 0.999;
    if (texels >= 5.0 && !slope && uBumpView < 0.5)
    {
      if (uNight > 0.05)
      {
        windowed = smoothstep(0.3, 0.7, 1.0 - textureGrad(uTileNrm, TileTextureUv(vUv), duvx * 0.8, duvy * 0.8).b);
      }
      n = SceneBentNormal(geoN, normalize(uEye - vWorld));
    }
    else if (abs(det) > 1e-8)
    {
      vec3 T = (dpx * duvy.y - dpy * duvx.y) / det;
      vec3 B = (dpy * duvx.x - dpx * duvy.x) / det;
      float tlen = length(T);
      float blen = length(B);
      if (tlen > 1e-6 && blen > 1e-6)
      {
        T /= tlen;
        B /= blen;
        vec2 tileUv = TileTextureUv(vUv);
        vec4 relief = vec4(0.5, 0.5, 1.0, 0.5);
        float fade = 1.0 - smoothstep(1.5, 5.0, texels);
        // Turn 1006: the eye's ray walks down through the relief and stops where it meets it, so a stone hides the joint
        // behind it and a window lies back in its wall. Height 0.5 is the tile's plane; the walk stays inside the border
        // of the neighbour's own texels (8). Only where a texel is about a pixel or more; further off the plain normal
        // map stays.
        // What is walked on is laid flatter than a wall is built.
        float underfoot = mix(1.0, 0.52, smoothstep(0.5, 0.9, abs(geoN.z)));
        vec3 stepN = geoN;
#if defined(REG2_TILE_SPEC)
        // Turn 1007: a flight of steps. The map has a slope with steps painted on it; the slope's plane is the one through
        // their nosings, and under it the eye's ray meets either the tread or the riser behind it.
        int flight = 0;
        if (uParallax > 0.0 && uAlphaTest < 0.5 && geoN.z > 0.2 && geoN.z < 0.999)
        {
          flight = int(texelFetch(uTileSpec, ivec2(0, 0), 0).a * 255.0 + 0.5);
        }
        float lean = sqrt(max(1.0 - geoN.z * geoN.z, 0.0));
        if (flight > 1 && flight < 32 && abs(B.z) > 0.9 * lean)
        {
          float upV = B.z > 0.0 ? 1.0 : -1.0, rows = 64.0 / float(flight);
          gStepUp = normalize(vec3(B.xy * upV, 0.0));
          // The riser stands at the uphill end of the painted line, which stays on the tread as the shade in its corner.
          float line = texelFetch(uTileSpec, ivec2(1, 0), 0).a * 255.0 / 8.0;
          float across = fract((upV * (vUv.y * 64.0 - line) - 1.0) / rows);
          float run = blen / float(flight) * geoN.z, rise = blen / float(flight) * lean;
          vec3 d = normalize(vWorld - uEye);
          float ahead = dot(d, gStepUp);
          float toTread = d.z < -1e-4 ? across * rise / -d.z : 1e3;
          float toRiser = ahead > 1e-4 ? (1.0 - across) * run / ahead : 1e3;
          float reach = min(min(toTread, toRiser), 2.0 * run);
          float pixel = max(length(vec2(duvx.y, duvy.y)) * 64.0 / rows, 1e-4);
          // Turn 1137: as much riser as the pixel's own stretch of the flight holds, however many steps that is: the
          // steps melt into their mean far up a long flight, where they used to give way to a bare slope.
          float corner0 = d.z >= -1e-4 ? 0.0 : ahead <= 1e-4 ? 1.0 : (run / ahead) / (run / ahead + rise / -d.z);
          vec2 ends = across + vec2(-0.5, 0.5) * pixel;
          vec2 upTo = floor(ends) * (1.0 - corner0) + max(fract(ends) - corner0, vec2(0.0));
          float riser = clamp((upTo.y - upTo.x) / pixel, 0.0, 1.0);
          float many = smoothstep(0.55, 1.2, pixel);
          float there = mix(clamp(across + reach * ahead / run, 0.0, 1.0), 0.5, many);
          float height = mix(clamp(across + reach * d.z / rise, 0.0, 1.0), 0.5, many);
          float drawn = 1.0 - smoothstep(0.30, 0.65, pixel);
          vec2 onTread = vec2(reach * dot(d, T) / tlen, upV * (there - across) * rows / 64.0);
          vec2 onRiser = vec2(onTread.x, upV * ((1.0 - across) * rows - 0.9 + 0.9 * height) / 64.0);
          vec2 near = TileTextureUv(vUv + mix(onTread, onRiser, step(0.5, riser)));
          tileUv = clamp(mix(tileUv, near, drawn), vec2(0.5 / 80.0), vec2(79.5 / 80.0));
          artUv = tileUv;
          // The riser is seen by the street and not by the sky, and the corner by neither.
          float corner = mix(exp(-(1.0 - there) * run / rise * 1.6), exp(-height * 2.2), riser);
          art = textureGrad(uTile, artUv, duvx * 0.8, duvy * 0.8).rgb;
          ao *= 1.0 - 0.38 * mix(corner, 0.42, many);
          // The edge people tread on is worn paler.
          art *= 1.0 + 0.16 * mix(1.0 - smoothstep(0.04, 0.14, there), 0.09, many) * (1.0 - riser);
          // From below, past the height of the eye, only risers are left to see: the worn lip along each one's top and the
          // shade at its foot are what tells them apart up there.
          float lip = clamp((height - 0.74) / max(0.12, pixel * 0.5), 0.0, 1.0);
          art *= 1.0 + 0.34 * riser * mix(lip, 0.20, many);
          stepN = normalize(mix(vec3(0.0, 0.0, 1.0), -gStepUp, riser));
          lieN = stepN;
          gStep = vec4(1.0, there, height, rise / run);
          gFacetLean = 0.25;
          relief = vec4(128.0 / 255.0, 128.0 / 255.0, 1.0, 0.5);
        }
#endif
        gReliefNear = gStep.x <= 0.0 && uParallax > 0.0 && uAlphaTest < 0.5 ? 1.0 - smoothstep(0.55, 1.4, texels) : 0.0;
        if (gReliefNear > 0.01)
        {
          vec3 V = normalize(uEye - vWorld);
          vec3 Vt = vec3(dot(V, T), dot(V, B), dot(V, geoN));
          gReliefT = T; gReliefB = B; gReliefN = geoN;
          gReliefLod = max(log2(texels), 0.0);
          gReliefDepth = uParallax * underfoot;
          vec2 slope = Vt.xy / max(Vt.z, 0.42) * (gReliefDepth * gReliefNear / 80.0);
          int steps = int(mix(16.0, 6.0, clamp(Vt.z, 0.0, 1.0)));
          float drop = 0.90 / float(steps), h = 0.95, was = 0.0, over = h - ReliefAt(tileUv + slope * (h - 0.5));
          for (int i = 0; i < steps && over > 0.0; i++)
          {
            was = over;
            h -= drop;
            over = h - ReliefAt(tileUv + slope * (h - 0.5));
          }
          h += drop * clamp(-over / max(was - over, 1e-4), 0.0, 1.0);
          artUv = ReliefClamp(tileUv + slope * (h - 0.5));
          gReliefUv = artUv;
          gReliefHeight = ReliefAt(artUv);
          vec2 gx = duvx * 0.8, gy = duvy * 0.8;
          relief = textureGrad(uTileNrm, artUv, gx, gy);
          art = textureGrad(uTile, artUv, gx, gy).rgb;
        }
        else if (gStep.x <= 0.0)
        {
          relief = textureGrad(uTileNrm, tileUv, duvx * 0.8, duvy * 0.8);
        }
        vec3 nt = gStep.x > 0.0 ? vec3(0.0, 0.0, 1.0) : ReliefNormal(relief);
        // Close up, where a texel covers many pixels: a sharper filter, and the grain of the material the texel is too
        // coarse for. It fades with distance and leaves glass alone.
        float close = 1.0 - smoothstep(0.18, 0.60, texels);
        if (close > 0.01 && uBumpView > -0.5 && uAlphaTest < 0.5)
        {
          art = mix(art, TileArtNear(artUv), close);
          // In cells along the tile, each tile further along the noise than the last.
          vec3 cell = floor(vWorld - geoN * 0.5);
          vec2 at = artUv * 1.25 + mod(cell.xy + cell.z * vec2(7.0, 13.0), 64.0);
          float grain = GrainNoise(at * 150.0).x * 0.6 + GrainNoise(at * 390.0).x * 0.4 - 0.5;
          grain *= relief.b; // glass has no grain
          art *= 1.0 + grain * 0.26 * close;
          // Turn 1007: and the grain is rough: a light from the side catches it.
          vec2 tilt = GrainNoise(at * 90.0).yz * 0.50;
          nt.xy -= tilt * (0.42 * close * relief.b);
        }
        // Turn 1009: what is flat in a wall is mostly window: smooth, with the sky in it where it is seen aslant.
        windowed = smoothstep(0.3, 0.7, 1.0 - relief.b);
        glass = uAlphaTest < 0.5 ? (1.0 - relief.b) * (1.0 - smoothstep(0.15, 0.35, abs(geoN.z))) * fade : 0.0;
        nt.xy *= uBumpStrength * fade * mix(1.0, underfoot, 0.6);
        // What lies in a joint or between two tufts sees less of the sky.
        ao *= 1.0 - 0.30 * fade * clamp((0.47 - relief.a) * 3.0, 0.0, 1.0);
        vec3 pn = normalize(stepN * max(nt.z, 0.15) + T * nt.x + B * nt.y);
        if (gStep.x <= 0.0 && dot(pn, geoN) < 0.25)
        {
          pn = normalize(mix(geoN, pn, 0.6));
        }
        bumpDev = clamp(1.0 - dot(pn, stepN), 0.0, 1.0);
        if (uBumpView > 1.5)
        {
          REG2_OUT_COLOUR(vec4(vec3(relief.a), 1.0));
          return;
        }
        if (uBumpView > 0.5)
        {
          REG2_OUT_COLOUR(vec4(clamp(nt * 0.5 + 0.5, 0.0, 1.0), 1.0));
          return;
        }
        n = SceneBentNormal(pn, normalize(uEye - vWorld));
      }
    }
  }
  else if (uBumpView > 0.5)
  {
    REG2_OUT_COLOUR(vec4(0.5, 0.5, 1.0, 1.0));
    return;
  }
#endif
// Specular mapping: the tile's own bright pixels (chrome, a lamp, painted metal, wet stone) glint, the dark ones
// stay matte. Turn 831: the tile's own specular map (PortTileRelief::Result::mSpec — R strength, G gloss, B sky
// reflection weight, derived from the art's pixels and its local contrast), sampled with the same padded UV as
// the art; a tile without one (water, art the relief builder skipped) keeps the luminance fallback, and the water
// surface gets its own values from SceneWater below.
  float specTint = SceneSpecularMap(art, 0.035);
  float shininess = 24.0;
#if defined(REG2_TILE_SPEC)
  if (uWater < 0.5)
  {
    vec4 specTex = texture(uTileSpec, artUv);
    specTint = 0.012 + 0.050 * specTex.r;
    // Turn 859: the relief's own tilt narrows the gloss the tile can carry (bumpDev above) — specular anti-aliasing.
    // A bumpy tile's per-pixel normals turned a shininess-96 lobe into sub-pixel glints that sparkled and flickered
    // as the camera moved; the widened lobe keeps the sheen and drops the sparkle. Flat glossy tiles stay sharp.
    shininess = mix(10.0, 96.0, specTex.g * (1.0 - clamp(bumpDev * 6.0, 0.0, 0.88)));
    specTint = max(specTint, 0.050 * glass);
    shininess = mix(shininess, 90.0, glass);
  }
#endif
// Turn 1005: the light the artist painted, and the light that ought to be there.
  vec3 paneGlow = vec3(0.0);
#if !defined(REG2_LOW)
  if (uModern > 0.5 && uWater < 0.5 && uAlphaTest < 0.5)
  {
    const vec3 kLuma = vec3(0.299, 0.587, 0.114);
    // A tile carries its own shading: dark along a kerb, under a sill, at the foot of a wall. Occlusion, relief and the
    // sun do that now, so where the tile's broad light falls under its own mean it is lifted part of the way back. What
    // is small (the mortar, a crack, a marking) is not broad and stays; nothing is darkened.
    float broad = dot(textureLod(uTile, artUv, 3.0).rgb, kLuma);
    float mean = dot(textureLod(uTile, vec2(0.5), 8.0).rgb, kLuma);
    art *= clamp(pow((mean + 0.04) / (broad + 0.04), REG2_UNPAINT), 1.0, 1.30);
#if defined(REG2_TILE_SPEC)
    // The window panes (uTileSpec's alpha, found when the map loads): after dark some of the rooms have a light on, each
    // block and storey for itself. A pane painted lit shines in its own colours, a dark one gets a room behind it.
    if (uNight > 0.05 && abs(geoN.z) < 0.35)
    {
      vec3 cell = floor(vWorld - geoN * 0.5);
      vec3 h = fract(cell * vec3(0.1031, 0.1030, 0.0973));
      h += dot(h, h.yzx + 33.33);
      float home = fract((h.x + h.y) * h.z);
      float pane = (1.0 - texture(uTileSpec, artUv).a) * step(home, 0.42) * uNight * windowed;
      vec3 room = mix(vec3(1.0, 0.70, 0.36), vec3(0.78, 0.86, 1.0), step(0.34, home)) * (0.34 + 0.4 * home);
      paneGlow = max(room, art * 1.3) * pane;
    }
#endif
  }
#endif
// Wet streets (uWet 0..1: the weather's rain with a slow drying tail): the tile's art darkens and its specular map
// strengthens, and an up-facing surface takes a film of standing water — broken into puddles by a slow world-space
// pattern — that reflects the sky at grazing angles. Classic mode (uModern 0) keeps the original flat look and the
// water surface itself is left to SceneWater.
  float wet = clamp(uWet, 0.0, 1.0) * uModern * (1.0 - step(0.5, uWater));
  vec3 eyeN = lieN;
  float wetUp = wet * smoothstep(0.25, 0.85, eyeN.z);
  float puddle = 0.0, pool = 0.0, rims = 0.0;
  vec3 poolN = eyeN;
  if (wetUp > 0.001)
  {
    // Turn 1004: the water stands where two octaves of noise are high, with a shoreline; the more it rains the further
    // it spreads. Between the pools only the film is left.
#if defined(REG2_LOW)
    puddle = 0.5 * smoothstep(0.25, 0.85, wetUp);
#else
    float hollow = SceneFogNoise(vec3(vWorld.xy * 0.55, 3.0)) * 0.66 + SceneFogNoise(vec3(vWorld.xy * 1.9, 8.0)) * 0.34;
    float shore = mix(0.80, 0.50, wetUp);
    pool = smoothstep(shore, shore + 0.10, hollow) * smoothstep(0.92, 0.99, eyeN.z);
    puddle = smoothstep(0.25, 0.85, wetUp) * (0.22 + 0.78 * pool);
    if (pool > 0.01)
    {
      // Still water: flat over the paving, with the drops' rings on it; the lamps and the sun glint in it sharply.
      vec2 ringN = vec2(0.0);
      if (distance(uEye, vWorld) < 26.0) { ringN = SceneRainRings(vWorld.xy * 1.6, uTime, rims); }
      poolN = normalize(eyeN + vec3(ringN * 0.30, 0.0));
      n = normalize(mix(n, poolN, 0.85 * pool));
      shininess = mix(shininess, 90.0, pool);
      art *= mix(1.0, 0.78, pool);
    }
#endif
    art *= mix(1.0, 0.62, wetUp);
    specTint = mix(specTint, specTint * 2.3 + 0.05, wetUp);
  }
  art *= mix(1.0, 0.80, wet * (1.0 - wetUp)); // walls and undersides dampen a little too
  // Water (modern lighting only): SceneWaterSurface in the shared core. Classic lighting leaves the tile flat.
  vec3 waterMirror = vec3(0.0);
  if (uWater > 0.5 && uModern > 0.5)
  {
    float shore = 0.0;
#if !defined(REG2_LOW)
    // How solid the map is half a cell away, to any side, in the block over the water. The water's own block counts for
    // a sixth of it.
    if (InOcclusionVolume(vWorld))
    {
      vec4 sides = textureLod(uAoSides, (vec3(vWorld.xy, vWorld.z + 0.5) * 2.0 + 0.5) / uAoGrid, 0.0);
      shore = clamp(max(max(sides.r, sides.g), max(sides.b, sides.a)) * 1.5 - 0.27, 0.0, 1.0);
    }
#endif
    vec3 waterN;
    art = SceneWaterSurface(art, textureLod(uTile, vec2(0.5), 8.0).rgb, shore, 0.7 * length(fwidth(vWorld.xy)), vWorld, uTime,
                            waterN, specTint, shininess, waterMirror);
    n = waterN;
    gSkyLit = 0.0;
  }
#ifdef REG2_PATH_LIT
  gPathNook = clamp(ao / max(aoBaked, 0.05), 0.0, 1.0);
#endif
#if !defined(REG2_LOW)
  {
    vec3 turnX = dFdx(n), turnY = dFdy(n);
    gNormalTurn = dot(turnX, turnX) + dot(turnY, turnY);
  }
#endif
  vec3 lit = Shade(art, n, vWorld, vec3(specTint), shininess, ao, SceneFaceShade(vShade, geoN));
  lit = max(lit, paneGlow * SceneEmit) + waterMirror;
#if !defined(REG2_LOW)
  if (puddle > 0.001)
  {
    vec3 vd = normalize(uEye - vWorld);
    float fres = 0.04 + 0.96 * pow(1.0 - clamp(dot(eyeN, vd), 0.0, 1.0), 4.0);
    // From straight above Schlick leaves four percent, and no pool would show at all: they keep a sky of their own.
    fres = max(fres, 0.20 * pool);
    // Turn 597: a puddle is a flat sheet of water, so in a wet frame it reflects the city through the same lookup
    // the water uses (SceneMirrorReflection), bent by a slow ripple instead of a wave normal. Only a puddle lying in
    // the plane this frame's mirror was taken across samples it (uMirrorZ: the water surface when water is on
    // screen, the wet street when the mirror was drawn for the puddles); anything else keeps the analytic sky.
    vec3 refl = uSkyColour;
#if defined(REG2_ENV_CUBE)
    // Turn 831: the environment cube map is the puddle's own reflection when the frame has no planar mirror.
    refl = SceneEnv(reflect(-vd, poolN), 1.2);
#endif
    if (uReflectionOn > 0.5 && abs(vWorld.z - uMirrorZ) < 0.05)
    {
      vec4 pw = texture(uWaterSpecMap, vWorld.xy * 0.19 + uTime * vec2(0.011, 0.007));
#if defined(REG2_ENV_CUBE)
      vec3 skyRefl = SceneEnv(reflect(-vd, poolN), 1.2);
#else
      vec3 horizon = mix(uSkyColour, vec3(1.0, 0.99, 0.96), 0.60);
      vec3 zenith = mix(uSkyColour, vec3(0.50, 0.66, 0.92), 0.55);
      vec3 skyRefl = mix(horizon, zenith, clamp(reflect(-vd, eyeN).z * 0.90, 0.0, 1.0));
#endif
      refl = SceneMirrorReflection(skyRefl, (pw.rg - 0.5) * 0.045 + (poolN.xy - eyeN.xy) * 0.12);
    }
#ifdef REG2_PATH_LIT
    gPathMirror += puddle * fres * wetUp * 0.75;
    refl = vec3(0.0);
#endif
    lit += (refl + vec3(0.30) * rims * pool * (0.2 + dot(refl, vec3(0.333)))) * (puddle * fres * wetUp * 0.75) + uSkyColour * (wetUp * 0.035);
  }
#endif
  vec3 outv = FogAndFade(lit, vWorld);
  REG2_OUT_COLOUR(vec4(SceneOut(outv), 1.0));
}
