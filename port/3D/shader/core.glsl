// The pixel being shaded: a compute shader (vulkan3d/gather.comp.glsl) has no gl_FragCoord and names its own.
#ifndef REG2_FRAGCOORD
#define REG2_FRAGCOORD gl_FragCoord
#endif
#ifndef REG2_VK_UNIFORMS
// The uniforms every pass that includes the core must have (the 3D pass's LIGHTING block and the top-down scene
// shader both feed them): where the eye is, the sun's direction and its colour-scaled strength, the level's
// ambient, the sky the fog fades to, and how thick that fog is.
uniform vec3 uEye;
uniform vec3 uSunDir;
uniform vec3 uSunColour;
uniform vec3 uAmbientLight;
// Turn 329: the global ambient hemisphere added to the flat ambient — sky colour for up-facing surfaces, ground
// bounce for walls and undersides, and the weight (0 in full day, 1 at night). Declared here so the GL programs
// carry them; the Vulkan block (world_frame.glsl) maps the same names onto rows 26/27.
uniform vec3 uAmbientSky;
uniform vec3 uAmbientGround;
uniform float uAmbientHemi;
uniform vec3 uSkyColour;
uniform float uFogDensity;
// Turn 773: the distance at which the world's visible passes stop drawing (PortPass3D::WorldFarCut, 0 = no cut).
// SceneFog fades the last stretch before it into the sky's own colour, so a batch the draw left out is already
// invisible: the fog colour is what the sky is at the horizon behind it.
uniform float uFogFar;
uniform float uShadeLo;
uniform float uModern;
// How diffuse the directional (sun/moon) shadow is: 1 by day, wider under the moon, where a weak light throws a
// soft penumbra instead of a hard box. `uNight` is the clock's own night weight (0 day, 1 full night).
uniform float uShadowSoft;
uniform float uNight;
// How strong the directional light (the sun by day, the moon at night) is right now, 0..1: from the sun's own
// elevation and the hour. A shadow can only take away what the light brought, so the same uShadeLo is a softer
// shadow under a low sun or a weak moon than under a noon sun.
uniform float uSunStrength;
// The cloud layer's clock (seconds, the same clock the sky draws its clouds with) and how much of the sky it
// covers right now (the weather state's cloud cover, 0..1).
uniform float uCloudTime;
uniform float uCloudCover;
// How wet the surfaces are, 0..1 (the weather's rain with a slow drying tail): the world's art darkens and the
// street takes a sheen of standing water that reflects the sky (world_frag_main.glsl). Unset (0) in the other
// programs — models, sprites, the top-down scene.
uniform float uWet;
// How hard it rains now, 0..1: the rings on the water stop with the rain, not when the streets are dry.
uniform float uRain;
// Turn 1005: the picture is kept in half floats until the post pass (PortPass3D::HdrOn), so light above white is not cut
// off where it is drawn; the post pass rolls it off once, over the finished picture.
uniform float uHdr;
uniform vec3 uLightRight;
uniform vec3 uLightUp;
uniform vec3 uLightFwd;
// Turn 1083: the far map is drawn twice a second, so it keeps the basis it was drawn with. Read with the newer one its
// shadows crept away from their casters, a cell at the box's edge, and jumped back.
uniform vec3 uLightFarRight;
uniform vec3 uLightFarUp;
uniform vec3 uLightFarFwd;
uniform vec2 uLightDepth;
uniform float uLightExtent;
uniform vec3 uLightCentre;
uniform sampler2D uShadowMap;
uniform float uShadowTexel;
// The wave map (PortScene::WaterSpecularMap): RG slope, B the lace of foam, A height.
uniform sampler2D uWaterSpecMap;
// The planar reflection of the world in the water plane (the 3D pass renders it from the mirrored camera; alpha
// is the coverage so a pixel with no world behind it falls back to the analytic sky reflection). uReflectionOn is
// 0 whenever no mirror target was drawn (the top-down view, classic lighting, a frame without water).
uniform sampler2D uReflectionTex;
uniform float uReflectionOn;
uniform vec2 uScreenSize;
uniform sampler2D uShadowNearMap;
uniform float uShadowNearTexel;
uniform float uLightNearExtent;
uniform vec2 uLightNearDepth;
#endif
// Turn 767: the GL 3D programs take the Vulkan lighting extras — the ambient GI hemisphere, the lamps' one bounce
// and shadow fill, the sun's bounce, the soft graded shadows and the highlight shoulder — through one runtime weight
// (`REG2_3D_GLVK`, default 1; 0 returns the OpenGL look of turns 293/363/371). The Vulkan programs fold it to 1.0 at
// compile time, the top-down scene shader (which defines neither REG2_VK_UNIFORMS nor REG2_GL_VKLOOK) to 0.0, so
// both keep the picture they had.
#ifdef REG2_VK_UNIFORMS
#define uVkLook 1.0
#elif defined(REG2_GL_VKLOOK)
uniform float uVkLook;
#else
#define uVkLook 0.0
#endif
// Turn 831: which programs carry the world's environment cube map (uEnvCube, the sky around the map): the GL
// world program defines REG2_GL_ENV, the Vulkan world program REG2_VK_ENV, and both declare the sampler in their
// own fragment source (world3d.cpp kFS / vulkan3d/world.frag.glsl) before this file is inserted. The water uses
// it for the sky reflection (SceneWater), the world's glossy surfaces for their sheen (Shade in lighting.glsl);
// the models, the sprites and the top-down view keep the analytic sky reflection.
// Turn 1004: SceneEnv(direction, mip) is how a surface asks for it. OpenGL reads the cube; Vulkan evaluates the very
// formula the cube is filled with (scene_shader.cpp EnvCubePixels) per pixel, so it needs no texture and no upload when
// the light moves. Without either the Vulkan streets had a flat, too bright sky lying in every puddle.
#if defined(REG2_GL_ENV) || defined(REG2_GL_ENV_CUBE)
#define REG2_ENV_CUBE 1
#define SceneEnv(dir, lod) textureLod(uEnvCube, dir, lod).rgb
#elif defined(REG2_VK_ENV)
#define REG2_ENV_CUBE 1
vec3 SceneEnv(vec3 d, float lod)
{
  vec3 sky = mix(uSkyColour, uSkyTop, pow(max(d.z, 0.0), 0.60));
  float sd = max(dot(d, uSunDir), 0.0);
  // The mip chain's blur: a rough surface sees the disc spread wide and dim.
  float tight = exp2(-1.4 * lod);
  sky += uSunColour * (uSunStrength * 1.6 *
                       (pow(sd, 220.0 * tight + 4.0) * 0.85 * tight + pow(sd, 18.0) * 0.14 + pow(sd, 4.0) * 0.030));
  sky *= 1.0 - 0.22 * clamp(uCloudCover, 0.0, 1.0);
  vec3 ground = uAmbientLight * (uAmbientGround * 0.55 + 0.10);
  return clamp(mix(ground, sky, smoothstep(-0.22, 0.0, d.z)), 0.0, 1.0);
}
#endif
// What a pass writes: up to eight times white with the half-float picture, the display's range without it.
#define SceneOut(c) clamp(c, 0.0, uHdr > 0.5 ? 8.0 : 1.0)
// What lights itself (a lamp's lens, a sign) is brighter than any lit surface, which a display-range picture cannot say.
#define SceneEmit (uHdr > 0.5 ? 1.9 : 1.0)
// The per-tile specular map (uTileSpec, R strength, G gloss, B sky reflection weight): the world program's own.
// Turn 859: the GL world program takes the two through REG2_GL_ENV_CUBE / REG2_GL_TILE_SPEC, so REG2_3D_ENVCUBE=0
// and REG2_3D_TILESPEC=0 can switch either off for an A/B without dropping the other.
#if defined(REG2_GL_ENV) || defined(REG2_GL_TILE_SPEC) || defined(REG2_VK_TILE_SPEC)
#define REG2_TILE_SPEC 1
#endif
// One lamp: the falloff, the height it stops at (a headlight does not light a bridge over it), and — for a lamp
// that throws a beam — the cone plus the glow at its source, nothing behind it. This is the arithmetic the
// top-down renderer's LightSum has always used, moved here so the 3D view cannot differ from it.
// `haze` is the beam's own brightness: the top-down pass adds a little of it on top of the light (as a haze in
// the air), the 3D pass lets the fog do that.
// Turn 1033: a car's headlights in the 3D view, both lamps in one light (dir.w 2): `pos` the middle between them, dir.z
// half the way from one to the other. Each lamp throws a bright core and a wide spread along its direction; a dipped
// beam's upper edge keeps it on the road and the lower part of what stands there, and little of it goes higher. The
// numbers are how bright the road is made, so there is no grazing angle in them; SceneHeadlampFacing has the walls'.
// Nothing leaves the sector pass3d.cpp takes the light for (kSpotSpread, a slope of 1.19 to either side).
float SceneHeadlamps(vec3 world, vec3 pos, float reach, vec4 dir)
{
  vec3 d = world - pos;
  float along = dot(d.xy, dir.xy);
  if (along <= 0.0 || along >= reach) { return 0.0; }
  float a = max(along, 0.04);
  float across = d.x * dir.y - d.y * dir.x;
  vec2 h = (vec2(across) + vec2(dir.z, -dir.z)) / a;
  h *= h;
  float lobes = dot(exp(-11.0 * h) * 0.70 + exp(-2.8 * h) * 0.30, vec2(0.5)) * (1.0 - smoothstep(0.85, 1.15, abs(across) / (a + 0.25)));
  float v = d.z / a;
  float height = v > 0.0 ? mix(1.0, 0.08, smoothstep(0.0, 0.30, v)) : exp(-0.9 * v * v);
  float fall = 1.0 / (1.0 + 0.055 * along * along);
  return lobes * height * fall * smoothstep(0.0, 0.12, along) * (1.0 - smoothstep(reach - 1.5, reach, along));
}

// How a surface takes them: the road as it is (above), a wall by how squarely it faces the lamps, its far side nothing.
float SceneHeadlampFacing(vec3 n, vec3 toLamp)
{
  return min(1.35 * max(dot(n, normalize(toLamp)), 0.0) + max(n.z, 0.0), 1.45);
}

vec3 SceneLightContribution(vec3 world, vec3 pos, float radius, vec3 colour, float ceiling, vec4 dir, float smoke,
                            out float haze)
{
  haze = 0.0;
  vec3 d = world - pos;
  float d2 = dot(d, d);
  float r = max(radius, 1e-6);
  if (d2 > r * r) { return vec3(0.0); }
  if (dir.w > 1.5)
  {
    haze = SceneHeadlamps(world, pos, r, dir);
    return colour * haze;
  }
  float dist = sqrt(d2);
  float att = (r - dist) / r;
  // Above the light's ceiling it fades out over 0.4 of a cell.
  float below = max(1.0 - smoothstep(ceiling, ceiling + 0.4, world.z), smoke);
  if (dir.w > 0.0)
  {
    float along = dot(d.xy, dir.xy);
    float ahead = max(along, 0.0);
    float sigma = max(dir.z + 0.58 * ahead, 0.05);
    float across = max(dot(d.xy, d.xy) - along * along, 0.0);
    float cone = exp(-ahead / (0.33 * r)) * exp(-across / (2.0 * sigma * sigma));
    float glow = exp(-dot(d.xy, d.xy) / 0.0288);
    float beam = smoothstep(-0.02, 0.08, along) * (1.0 - smoothstep(0.7 * r, r, along)) * (cone + glow) * below;
    haze = beam;
    return colour * beam;
  }
  if (att > 0.0 && below > 0.0) { return colour * att * below; }
  return vec3(0.0);
}

// Turn 1005: how a surface with the normal `n` takes a lamp at `toLamp`, against the flat street at the same spot (1.0
// there, so the pools on the ground keep the original's size and strength in both views): a wall facing the lamp takes
// more, one seen edge on less, its far side a trace of what the street scatters. The original has no such term, and a
// house stood in the lamp's colour on all four sides, its roof with them. The game keeps its lamps half a block over
// the pavement; the light comes from the lantern above that point.
float SceneLampFacing(vec3 n, vec3 toLamp)
{
  vec3 l = normalize(toLamp + vec3(0.0, 0.0, 0.9));
  const float kWrap = 0.22; // a lantern is no point
  float own = max((dot(n, l) + kWrap) / (1.0 + kWrap), 0.0);
  float street = max((l.z + kWrap) / (1.0 + kWrap), 0.45);
  return 0.24 + 0.76 * min(own / street, 1.45);
}

// A Blinn-Phong lobe standing in for the sun's specular on one surface: enough for paint, glass and water.
// `tint` is the surface's specular colour, `shininess` its roughness, `strength` how much of the sun it throws
// back. `ndl` is the sun's own incidence and `shadow` the shadow term, so a face turned from the sun or in
// shadow does not glint.
vec3 SceneSpecular(vec3 normal, vec3 world, vec3 viewDir, vec3 tint, float shininess, float ndl, float shadow)
{
#if defined(REG2_LOW)
  return vec3(0.0);
#else
  vec3 n = normalize(normal);
  vec3 halfDir = normalize(uSunDir + normalize(viewDir));
  float spec = pow(max(dot(n, halfDir), 0.0), shininess) * (shininess + 8.0) / 25.0;
// The glint belongs to the sun, so the classic mode (no sun) has none.
  return tint * uSunColour * spec * ndl * shadow * uModern;
#endif
}

// Turn 1140: how a surface throws a light at `l` (of unit strength, falling straight on it) to the eye, as light and not as
// screen colour: the GGX lobe with its long tail, the grazing view's Fresnel and the microfacets' own shadow. `f0` is what
// it mirrors seen straight on, `alpha` the square of its roughness (SceneAlpha gives it for a Blinn-Phong exponent).
float SceneAlpha(float shininess) { return sqrt(2.0 / (max(shininess, 1.0) + 2.0)); }
vec3 SceneFresnel(vec3 f0, float alpha, float cosine)
{
  float g = 1.0 - clamp(cosine, 0.0, 1.0), g2 = g * g;
  return f0 + (max(vec3(1.0 - alpha), f0) - f0) * (g2 * g2 * g);
}
// How much of the sky a surface sends to the eye, over its whole lobe (Karis's fit of the split sum): a rough one hides most
// of its own grazing light, or grass and brick would shine like a wet road.
vec3 SceneSheen(vec3 f0, float alpha, float ndv)
{
  float rough = sqrt(alpha);
  vec4 r = rough * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
  float a = min(r.x * r.x, exp2(-9.28 * clamp(ndv, 0.0, 1.0))) * r.x + r.y;
  vec2 ab = vec2(-1.04, 1.04) * a + r.zw;
  return f0 * ab.x + max(ab.y, 0.0);
}
vec3 SceneGlint(vec3 n, vec3 v, vec3 l, vec3 f0, float alpha)
{
  float ndl = dot(n, l);
  if (ndl <= 0.0) { return vec3(0.0); }
  float ndv = max(dot(n, v), 0.02);
  vec3 h = normalize(l + v);
  float ndh = max(dot(n, h), 0.0), a2 = alpha * alpha, d = ndh * ndh * (a2 - 1.0) + 1.0;
  float lobe = a2 / (d * d) * 0.5 / mix(2.0 * ndl * ndv, ndl + ndv, alpha);
  return SceneFresnel(f0, alpha, dot(v, h)) * (min(lobe, 40.0) * ndl);
}

// A specular map made from the art itself: the brightness of the pixel says how shiny that bit of surface is.
// The game's sprites and tiles are drawn already shaded — a chrome strip and a lamp lens are pale, rubber and
// matte paint are dark — so the luminance is the specular map, with no second texture to author. `base` is the
// material's own strength (a car's paint, a lamp lens, a tile).
float SceneSpecularMap(vec3 art, float base)
{
#if defined(REG2_LOW)
  return 0.0;
#else
  float luma = dot(art, vec3(0.299, 0.587, 0.114));
  return base * (0.30 + 1.35 * smoothstep(0.30, 0.85, luma));
#endif
}

// A stateless 0..1 hash for the raindrop rings on the water surface (turn 574): two independent values per grid
// cell, so the rings need no vertex data, no texture and no state.
vec2 SceneWaterHash(vec2 p)
{
  vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.xx + p3.yz) * p3.zy);
}

// The planar mirror (turn 597): uReflectionTex holds the world seen from the camera mirrored through the plane, so a
// surface lying in that plane samples it at its own screen position, bent by `warp`. Five premultiplied taps (a
// little wider across the screen than up it, the way a ripple smears a reflection) soften the half-size target;
// the target's alpha is coverage, so a pixel with nothing behind it keeps the analytic `skyRefl`. Both the water
// (SceneWater, bend from its wave normal) and the wet street's puddles (world_frag_main.glsl, bend from a slow
// ripple) call this. Returns `skyRefl` wherever no mirror was drawn (uReflectionOn 0: top-down, classic, a dry frame).
vec3 SceneMirrorReflection(vec3 skyRefl, vec2 warp)
{
  if (uReflectionOn < 0.5)
  {
    return skyRefl;
  }
  vec2 suv = REG2_FRAGCOORD.xy / max(uScreenSize, vec2(1.0));
  vec2 uvR = clamp(suv + warp, vec2(0.002), vec2(0.998));
  // A small blur along the screen axes: a rippled surface softens the mirror instead of giving a sharp
  // pixel-perfect copy, and the refraction of the waves reads as moving blur instead of noise. Turn 574: the
  // mirror target is half the frame's resolution, so a one-texel blur left its pixels showing on the steep
  // edges of the reflected walls.
  vec2 blur = vec2(0.0021 / max(uScreenSize.x, 1.0) * 1024.0, 0.0032 / max(uScreenSize.y, 1.0) * 1024.0);
  vec4 s0 = texture(uReflectionTex, uvR);
  vec4 s1 = texture(uReflectionTex, clamp(uvR + vec2(blur.x, 0.0), vec2(0.002), vec2(0.998)));
  vec4 s2 = texture(uReflectionTex, clamp(uvR - vec2(blur.x, 0.0), vec2(0.002), vec2(0.998)));
  vec4 s3 = texture(uReflectionTex, clamp(uvR + vec2(0.0, blur.y), vec2(0.002), vec2(0.998)));
  vec4 s4 = texture(uReflectionTex, clamp(uvR - vec2(0.0, blur.y), vec2(0.002), vec2(0.998)));
  // Averaged premultiplied: the target's background is transparent black, so blurring straight rgb would draw
  // a dark fringe along every reflected edge.
  vec3 premul = s0.rgb * s0.a * 0.40 + (s1.rgb * s1.a + s2.rgb * s2.a + s3.rgb * s3.a + s4.rgb * s4.a) * 0.15;
  float cover = clamp(s0.a * 0.40 + (s1.a + s2.a + s3.a + s4.a) * 0.15, 0.0, 1.0);
  vec3 worldRefl = (cover > 1e-4 ? premul / cover : skyRefl) * vec3(0.92, 0.97, 1.03);
  return mix(skyRefl, worldRefl, cover);
}

// A bump's or a wave's far side is hidden behind its crest. Shade turns a normal to the eye by flipping it, which lit
// these from the opposite side: hard-edged patches on a wall seen along its length, dark flecks on the water.
vec3 SceneBentNormal(vec3 normal, vec3 viewDir)
{
  return normalize(normal - viewDir * min(dot(normal, viewDir) - 0.01, 0.0));
}

// The rings of the falling rain (turn 574; its own function since turn 1004, when the puddles took them too): how the
// normal tilts at `p` (world cells) and how bright the rims are. Without rain the loop is skipped entirely.
vec2 SceneRainRings(vec2 p, float time, out float ringLight)
{
  ringLight = 0.0;
  vec2 ringN = vec2(0.0);
  float rain = smoothstep(0.05, 0.85, uRain * 1.4); // as the streets' wetness follows it (UpdateWeather)
  if (rain > 0.001)
  {
    const float slot = 0.62; // cells per ring slot: a drop lands in every slot every second or so
    vec2 rp = p / slot;
    vec2 ri = floor(rp);
    for (int j = -1; j <= 1; j++)
    {
      for (int i = -1; i <= 1; i++)
      {
        vec2 id = ri + vec2(float(i), float(j));
        vec2 h = SceneWaterHash(id);
        float period = 0.85 + 0.75 * h.x;          // seconds from one drop in this slot to the next
        float life = period * (0.45 + 0.20 * h.y); // the ring's own lifetime inside that period
        float age = fract(time / period + h.y) * period;
        if (age < life)
        {
          vec2 c = id + 0.25 + 0.50 * fract(h.yx * vec2(7.31, 3.17) + vec2(0.13, 0.57));
          vec2 d = rp - c;
          float r = length(d);
          float u = age / life;
          // One crest inside a trough (cos over the radius, fading with the envelope): two rings walking outward
          // as the radius opens.
          float q = (r - u * 0.36) / (0.05 + 0.06 * u);
          float env = exp(-q * q * 0.75) * (1.0 - u) * (1.0 - u);
          ringN += (r > 1e-4 ? d / r : vec2(0.0)) * (-sin(q * 3.1) * env);
          ringLight += max(cos(q * 3.1), 0.0) * env;
        }
      }
    }
    ringN *= 1.45 * rain;
    ringLight *= rain * 1.6;
  }
  return ringN;
}

// The mirror under a wavy surface: `warp` bends it, `smear` (screen heights) is how far the waves too small or too far
// to be drawn pull it out, up and down the screen as a real sea does. Seven reads, closer together near the middle.
vec3 SceneWaterMirror(vec3 skyRefl, vec2 warp, float smear)
{
  if (uReflectionOn < 0.5) { return skyRefl; }
  vec2 uv = REG2_FRAGCOORD.xy / max(uScreenSize, vec2(1.0)) + warp;
  vec4 sum = vec4(0.0);
  float weights = 0.0;
  for (int i = -3; i <= 3; i++)
  {
    float t = float(i) / 3.0;
    float w = exp(-2.2 * t * t);
    vec2 at = uv + vec2((mod(float(i), 2.0) - 0.5) * 0.0016, t * abs(t) * smear + t * 0.0022);
    vec4 s = texture(uReflectionTex, clamp(at, vec2(0.002), vec2(0.998)));
    sum += vec4(s.rgb * s.a, s.a) * w;
    weights += w;
  }
  float cover = clamp(sum.a / weights, 0.0, 1.0);
  return mix(skyRefl, sum.a > 1e-4 ? sum.rgb / sum.a : skyRefl, cover);
}

// One layer of the wave map: `turn` is the cosine and sine its page is turned by, so no two layers repeat together.
// XY the slope in the world, Z the height, W the lace of foam.
vec4 SceneWaveLayer(vec2 p, vec2 turn, float page, float run)
{
  vec2 q = vec2(dot(p, turn), dot(p, vec2(-turn.y, turn.x))) / page;
  vec4 m = texture(uWaterSpecMap, q - vec2(run / page, 0.0));
  vec2 s = m.rg * 2.0 - 1.0;
  return vec4(s.x * turn - s.y * vec2(turn.y, -turn.x), m.a * 2.0 - 1.0, m.b);
}

// Water (turn 1010): four layers of a wave map (WaterSpecularPixels: a wind sea with sharp crests) add up to a slope;
// what the distance blurs out of them goes into the roughness, so the far sea is a soft sheen and does not shimmer.
// The light under the surface and the light off it are two things: the return value is the first (the caller lights it,
// with its shadows), `mirror` the second (the sky, the planar mirror), which is light already and is added as it is.
//   art      the tile's own picture here, artMean the mean of the whole tile: the sea keeps the tile's colour, while its
//            drawing, the same in every cell, fades into it
//   shore    0 open water .. 1 against a quay or a wall
//   foot     how many cells of water the pixel spans
// `time` is the pass's clock in seconds, lengths are in world cells. In the rain (uRain) rings tilt the slope too.
vec3 SceneWaterSurface(vec3 art, vec3 artMean, float shore, float foot, vec3 world, float time,
                       out vec3 outNormal, out float specTint, out float shininess, out vec3 mirror)
{
  mirror = vec3(0.0);
#if defined(REG2_LOW)
  outNormal = vec3(0.0, 0.0, 1.0);
  specTint = 0.0;
  shininess = 1.0;
  return art;
#else
  vec3 toEye = uEye - world;
  float dist = length(toEye);
  vec3 viewW = toEye / max(dist, 1e-4);
  bool fromAbove = uReflectionOn < 0.5;
  float wind = 1.0 + 0.45 * clamp(uRain, 0.0, 1.0);
  // The crests stand above the plane: the big waves are read where the eye meets them.
  vec2 p = world.xy;
  vec4 big = SceneWaveLayer(p, vec2(0.940, 0.342), 12.5, time * 0.42);
  p += viewW.xy / max(viewW.z, 0.30) * (big.z * 0.10 * wind);
  vec4 a = SceneWaveLayer(p, vec2(0.940, 0.342), 12.5, time * 0.42);
  vec4 b = SceneWaveLayer(p, vec2(0.755, -0.656), 7.1, time * 0.34);
  vec4 c = SceneWaveLayer(p + a.xy * 0.10, vec2(0.259, 0.966), 2.9, time * 0.19);
  vec4 d = SceneWaveLayer(p + b.xy * 0.06, vec2(-0.407, -0.914), 1.13, time * 0.10);
  // Water in the lee of a wall is calmer.
  float calm = 1.0 - 0.45 * shore;
  vec4 amp = vec4(0.29, 0.31, 0.34, 0.31) * (wind * calm);
  vec2 slope = a.xy * amp.x + b.xy * amp.y + c.xy * amp.z + d.xy * amp.w;
  float height = clamp((a.z * 0.55 + b.z * 0.35 + c.z * 0.12) * calm, -1.0, 1.0);
  // The slope variance a pixel cannot show: each layer's own share, once the pixel spans a good part of its waves.
  vec4 lost = clamp(foot * vec4(0.9, 1.6, 4.5, 11.0), 0.0, 1.0);
  float rough = 0.0042 + dot(amp * amp * 0.045, lost);
  float ringLight;
  slope -= SceneRainRings(world.xy, time, ringLight) * 0.55;
  outNormal = SceneBentNormal(normalize(vec3(-slope, 1.0)), viewW);

  // Foam: a wash that comes and goes along the walls, and caps where a crest is high in the wind.
  float lace = b.w * 0.45 + c.w * 0.55;
  float wash = shore * 0.80 + 0.10 * sin(time * 0.9 + (a.z + b.z) * 3.0 + dot(world.xy, vec2(0.7, 0.5))) * smoothstep(0.1, 0.5, shore);
  float foam = smoothstep(0.60, 1.10, wash + (lace - 0.45) * 0.95);
  foam = max(foam, smoothstep(0.62, 1.0, height + (lace - 0.5) * 0.7) * (0.30 + 0.5 * uRain));
  foam *= 0.85;

  // Under the surface: the tile's colour, deep in the troughs, the sun through the thin tops of the waves.
  vec3 body = artMean + (art - artMean) * (0.40 / (1.0 + foot * 14.0));
  body = mix(body * vec3(0.44, 0.49, 0.64), body * vec3(0.86, 0.88, 1.04) + vec3(0.004, 0.014, 0.018), 0.42 + 0.36 * height);
  body += artMean * vec3(0.22, 0.30, 0.26) * (shore * 0.55);
  float towards = clamp(dot(viewW.xy, -uSunDir.xy) * 0.5 + 0.5, 0.0, 1.0);
  body += vec3(0.020, 0.105, 0.085) * (towards * towards * max(height + 0.15, 0.0) * uSunStrength);
  body = mix(body, vec3(0.66, 0.74, 0.76), foam);
  body += vec3(0.055, 0.065, 0.070) * clamp(ringLight, 0.0, 1.0);

  // Off the surface: Schlick over a rough sea (a wave hides its own steepest faces, so the far water never becomes a
  // perfect mirror).
  float ndv = max(dot(outNormal, viewW), 0.0);
  float sigma = sqrt(rough);
  float fres = 0.02 + 0.98 * pow(1.0 - ndv, 5.0 * exp(-1.6 * sigma)) / (1.0 + 9.0 * sigma * sqrt(sigma));
  vec3 refl = reflect(-viewW, outNormal);
  if (fromAbove)
  {
    // From straight above water reflects a few percent: the waves are given a share of the sky to be seen by, and
    // reach further down it than their slope does.
    fres = max(fres, 0.17);
    refl = reflect(-viewW, normalize(vec3(-slope * 2.4, 1.0)));
  }
  refl.z = abs(refl.z) + 0.02; // what a wave throws downwards meets the next wave, and goes up from it
  refl = normalize(refl);
#if defined(REG2_ENV_CUBE)
  vec3 sky = SceneEnv(refl, 0.8 + 10.0 * sigma);
#else
  vec3 sky = mix(uSkyColour, uSkyColour * vec3(0.55, 0.68, 0.90), clamp(refl.z, 0.0, 1.0));
#endif
  // The slope as the screen sees it: across the view, and along it.
  vec2 along = normalize(viewW.xy + vec2(1e-4, 0.0));
  vec2 seen = vec2(dot(slope, vec2(-along.y, along.x)), dot(slope, along));
  mirror = SceneWaterMirror(sky, vec2(seen.x * 0.045, seen.y * 0.085), 0.012 + 0.22 * sigma);
  float share = clamp(fres, 0.0, 0.92) * (1.0 - 0.85 * foam);
  mirror *= share;
  // The sun's, the moon's and the lamps' own glints: tight where the waves are drawn, wide where they are not.
  shininess = clamp(1.6 / rough, 24.0, 420.0);
  specTint = (0.10 + 0.45 * fres) * (1.0 - 0.8 * foam);
  return body * (1.0 - share);
#endif
}

// The same for a pass with no light of its own to add (the classic renderer's top-down picture).
vec3 SceneWater(vec3 art, vec3 normal, vec3 world, float time, out vec3 outNormal, out float specTint,
                out float shininess)
{
  vec3 mirror;
  vec3 body = SceneWaterSurface(art, art, 0.0, 0.02, world, time, outNormal, specTint, shininess, mirror);
  return body + mirror;
}

// The fog is a volume the ray walks through, not a distance ramp: the same in every pass, so a model and the
// tiles behind it disappear into the same air. uFogDensity is the whole of it: a uniform haze plus a ground layer
// whose density falls off with height, exp(-k (y - base)); drifting banks (3D value noise on the cloud clock's
// wind) thicken and thin the layer; and the sun scatters into it — a forward lobe in the view-sun angle — so the
// haze glows towards the sun and the far end of a street fades into lit air.
// Turn 896: the segment is walked in four layers and each one takes its own density (the height profile there and
// the bank noise at that point, which also moves in the height coordinate), so the near bank is thick and the
// same bank far down the street is thin, the layers parallax as the camera moves, and the ground layer hugs the
// street instead of being one mean over the whole ray. The in-scattered light of each layer is accumulated with
// its own optical depth. Turn 1159: what is lost of the surface is what comes of the air, colour * exp(-tau) + lit * (1 - exp(-tau));
// the plain sum of dtau * lit burnt out in a thick fog.
// Every term is proportional to uFogDensity: the top-down view passes 0 (its own haze is the game's cloud sprites,
// port/src/weather.cpp), so it reads the very colours it did, and the 3D pass's weather sets it (pass3d.cpp).
// The layers the ray is walked in: four on a desktop, one on the low profile; REG2_3D_FOGSTEPS overrides it for
// an A/B of the bank detail against the frame time (scene_shader.cpp WithCore substitutes the count).
#ifdef REG2_VK_UNIFORMS
layout(constant_id = 1) const int REG2_FOG_STEPS = 4; // see kPcfRadius
#elif !defined(REG2_FOG_STEPS)
#define REG2_FOG_STEPS 4
#endif
float SceneFogHash(vec3 p)
{
  p = fract(p * vec3(0.1031, 0.1030, 0.0973));
  p += dot(p, p.yxz + 33.33);
  return fract((p.x + p.y) * p.z);
}
float SceneFogNoise(vec3 p)
{
  vec3 i = floor(p), f = p - i;
  f = f * f * (3.0 - 2.0 * f);
  float a = mix(mix(SceneFogHash(i), SceneFogHash(i + vec3(1.0, 0.0, 0.0)), f.x),
                mix(SceneFogHash(i + vec3(0.0, 1.0, 0.0)), SceneFogHash(i + vec3(1.0, 1.0, 0.0)), f.x), f.y);
  float b = mix(mix(SceneFogHash(i + vec3(0.0, 0.0, 1.0)), SceneFogHash(i + vec3(1.0, 0.0, 1.0)), f.x),
                mix(SceneFogHash(i + vec3(0.0, 1.0, 1.0)), SceneFogHash(i + vec3(1.0, 1.0, 1.0)), f.x), f.y);
  return mix(a, b, f.z);
}
#ifdef REG2_PATH
float gFogKeep = 1.0; // turn 1011: what the fog leaves of the surface's own light
#endif
vec3 SceneFog(vec3 colour, vec3 world)
{
  vec3 ray = world - uEye;
  float dist = length(ray);
  if (dist < 1e-4 || uFogDensity <= 0.0) { return colour; }
#if defined(REG2_LOW)
  float cover = 1.0 - exp(-max(uFogDensity * max(dist - 6.0, 0.0), 0.0));
  vec3 tint = mix(uSkyColour, colour, 0.45);
  if (uFogFar > 0.0)
  {
    float cut = smoothstep(uFogFar * 0.80, uFogFar, dist);
    cover = max(cover, cut);
    tint = mix(tint, uSkyColour, cut);
  }
  return mix(colour, tint, clamp(cover, 0.0, 1.0));
#else
  vec3 dir = ray / dist;
  const float kFogBase = 2.0;   // the street: a block's ground tile
  const float kFogFall = 0.55;  // the ground layer halves about every 1.3 cells up
  const float kFogShare = 0.55; // the density's share in that layer; the rest is uniform haze
  // The banks read only once there is fog: the clear sky's haze stays smooth.
  float thick = clamp(uFogDensity * 50.0, 0.0, 1.0);
  // Turn 1004: in clear weather the banks were a tenth of a haze nobody can see, for 64 hashes a pixel. They come in
  // with the fog itself.
  float banks = thick * smoothstep(0.16, 0.34, thick);
  // The light the air scatters: the sky's horizon carried a little of the surface's own colour, and the sun's
  // forward lobes (the haze glows towards the sun and the far end of a street fades into lit air). One colour for
  // the whole ray — the phase depends on the view direction, which a straight ray keeps.
  float cosSun = max(dot(dir, uSunDir), 0.0);
  float glow = (0.55 * pow(cosSun, 6.0) + 1.05 * pow(cosSun, 40.0)) * thick;
  vec3 lit = mix(uSkyColour, colour, 0.40) + uSunColour * (glow * max(uSunStrength, 0.0) * uModern);
  // Nothing fogs within six cells of the eye: the character, the weapon and the wall next to the lens stay clear.
  // Turn 1159: a thick fog comes nearer.
  float kFogStart = mix(6.0, 2.5, smoothstep(0.022, 0.080, uFogDensity));
  float span = max(dist - kFogStart, 0.0);
  float tau = 0.0;
  if (span > 0.0)
  {
    const int kFogSteps = REG2_FOG_STEPS;
    float stepLen = span / float(kFogSteps);
    for (int i = 0; i < kFogSteps; i++)
    {
      float t = kFogStart + stepLen * (float(i) + 0.5);
      vec3 p = uEye + dir * t;
      float dens = (1.0 - kFogShare) + kFogShare * min(exp(-kFogFall * max(p.z - kFogBase, 0.0)), 1.5);
      if (banks > 0.0)
      {
        vec3 q = p * vec3(0.30, 0.60, 0.30) + vec3(uCloudTime * 0.42, uCloudTime * 0.15, 0.0);
        float n = SceneFogNoise(q) * 0.62 + SceneFogNoise(q * 2.3 + vec3(11.0, 3.0, 7.0)) * 0.38;
        dens *= mix(1.0, 0.30 + 1.70 * n, banks);
      }
      float dtau = uFogDensity * dens * stepLen;
      tau += dtau;
    }
  }
  vec3 outColour = colour * exp(-tau) + lit * (1.0 - exp(-tau));
#ifdef REG2_PATH
  gFogKeep = exp(-tau) + 0.40 * (1.0 - exp(-tau));
#endif
#ifndef REG2_VK_UNIFORMS
  // The GL far cut (WorldFarCut, a phone's reach): the Vulkan frame block has no such uniform and draws no cut.
  if (uFogFar > 0.0)
  {
    float cut = smoothstep(uFogFar * 0.80, uFogFar, dist);
    outColour = mix(outColour, uSkyColour, cut);
  }
#endif
  return outColour;
#endif
}

// --- the sun: one shadow map, one shape, one direction — the same in both views -------------------------
// What the sun does to a surface: it multiplies the level's own light (ambient + lamps) by a shape, and shadows
// the part of it the shadow map says is behind something. The top-down view and the 3D view both run this, so
// the same street has the same sun at the same hour in both.
// uModern 0 is the classic mode: no sun, no shadows, no glint — the original's flat light.
// Light-space position to a shadow map's 0..1 range, same basis the depth pass used.
float ShadowCoordAt(vec3 world, vec3 centre, float extent, vec2 depthRange, out vec2 uv)
{
  vec3 rel = world - centre;
  vec3 view = vec3(dot(rel, uLightRight), dot(rel, uLightUp), dot(rel, uLightFwd));
  uv = vec2(view.x, view.y) / (2.0 * extent) + 0.5;
  return (view.z - depthRange.x) / (depthRange.y - depthRange.x);
}
float ShadowFarCoordAt(vec3 world, out vec2 uv)
{
  vec3 rel = world - uLightCentre;
  vec3 view = vec3(dot(rel, uLightFarRight), dot(rel, uLightFarUp), dot(rel, uLightFarFwd));
  uv = view.xy / (2.0 * uLightExtent) + 0.5;
  return (view.z - uLightDepth.x) / (uLightDepth.y - uLightDepth.x);
}
// 5x5 PCF. The depth a tap is compared against is the receiver's own plane, moved along the light the way the tap
// moves across it, not the fragment's depth with a bias wide enough for the worst case: on a plane with the normal n,
// moving across the light by du (across) and dv (up) changes the light-space depth by -(du*n.R + dv*n.U)/(n.F). A
// flat road seen at a low sun therefore still compares against the road, and the bias can stay a couple of centimetres
// - the old slope-scaled one grew to half a block at the sun's 0.35 elevation and swallowed every shadow shorter
// than that (a kerb, a fence, a low wall, a person's legs). One function for both maps: the near cascade of the
// 3D view runs it with its own extent, depth range and texel size.
// The rasterised facet normal, taken once per fragment in uniform control flow by each shader's main(). The
// lamp bias needs the triangle's own plane (smoothed body normals lie about it), but computing dFdx/dFdy inside
// the conditional/looped shadow lookup is undefined and wedged the AMD driver. Every main sets this before any
// branch, discard or Shade call.
vec3 gFacetNormal = vec3(0.0, 0.0, 1.0);
// Turn 452: the 3D view's shadow diffusion — a bounded Vogel disk of REG2_PCF_TAPS taps (twelve on the desktop
// kernel, six on a phone's) turned per pixel by interleaved gradient noise, graded lit-to-shaded across the
// penumbra instead of a hard step. The top-down view keeps the 5x5 grid and the step (uShadowNearTexel is zero
// there), so its picture is unchanged; the 3D view's edge is its own addition, as its extra shadow weight is.
#ifdef REG2_VK_UNIFORMS
// Vulkan's shaders are compiled with the build, so a device's own count (REG2_3D_PCF) is a specialization constant
// there: vk3d.cpp ShaderModule writes it into the module.
layout(constant_id = 0) const int kPcfRadius = REG2_PCF_RADIUS;
#define REG2_PCF_TAPS (kPcfRadius >= 2 ? 12 : 6)
#elif REG2_PCF_RADIUS >= 2
#define REG2_PCF_TAPS 12
#else
#define REG2_PCF_TAPS 6
#endif
// Turn 734: the disk's unit vectors as a constant table, turned per pixel by the noise angle — the loop used to
// recompute sqrt and a sin/cos pair of `float(i) * 2.39996323 + ang` for every tap (24 SFU ops per shadow lookup,
// on the sun's two cascades and on every lamp's pool, every pixel) and glslc cannot fold them because `ang` is
// per pixel and the loop stays rolled. The table holds r * (cos, sin) of each tap's own angle; the pixel's turn
// is one sin/cos pair and a rotation per tap, mathematically the same offsets. The two tables differ
// only in r = sqrt((i + 0.5) / taps).
#ifdef REG2_VK_UNIFORMS
const vec2 kVogelDisk12[12] = vec2[12](
  vec2(0.2041241, 0.0000000), vec2(-0.2606993, 0.2388219), vec2(0.0399042, -0.4546878),
  vec2(0.3285945, 0.4285934), vec2(-0.6030114, -0.1066642), vec2(0.5712250, -0.3633666),
  vec2(-0.1910636, 0.7107470), vec2(-0.3643790, -0.7015896), vec2(0.7905567, 0.2887100),
  vec2(-0.8224425, 0.3394923), vec2(0.3964716, -0.8472368), vec2(0.2929824, 0.9340742));
const vec2 kVogelDisk6[6] = vec2[6](
  vec2(0.2886751, 0.0000000), vec2(-0.3686844, 0.3377451), vec2(0.0564331, -0.6430256),
  vec2(0.4647029, 0.6061226), vec2(-0.8527869, -0.1508460), vec2(0.8078342, -0.5138780));
vec2 VogelTap(int i) { return kPcfRadius >= 2 ? kVogelDisk12[i] : kVogelDisk6[min(i, 5)]; }
#else
#if REG2_PCF_RADIUS >= 2
const vec2 kVogelDisk[REG2_PCF_TAPS] = vec2[REG2_PCF_TAPS](
  vec2(0.2041241, 0.0000000), vec2(-0.2606993, 0.2388219), vec2(0.0399042, -0.4546878),
  vec2(0.3285945, 0.4285934), vec2(-0.6030114, -0.1066642), vec2(0.5712250, -0.3633666),
  vec2(-0.1910636, 0.7107470), vec2(-0.3643790, -0.7015896), vec2(0.7905567, 0.2887100),
  vec2(-0.8224425, 0.3394923), vec2(0.3964716, -0.8472368), vec2(0.2929824, 0.9340742));
#else
const vec2 kVogelDisk[REG2_PCF_TAPS] = vec2[REG2_PCF_TAPS](
  vec2(0.2886751, 0.0000000), vec2(-0.3686844, 0.3377451), vec2(0.0564331, -0.6430256),
  vec2(0.4647029, 0.6061226), vec2(-0.8527869, -0.1508460), vec2(0.8078342, -0.5138780));
#endif
#define VogelTap(i) kVogelDisk[i]
#endif
// Turn 1162: how far the fog scatters the light before it lands, 0 in clear air and in rain, 1 in the thickest fog: a
// shadow's edge widens and the shadow fades, a lamp lights from all round, a glint blurs away.
float SceneFogBlur() { return uModern > 0.5 ? smoothstep(0.012, 0.070, uFogDensity) : 0.0; }
float ShadowIgn()
{
  return fract(52.9829189 * fract(dot(REG2_FRAGCOORD.xy, vec2(0.06711056, 0.00583715))));
}
// Turn 1083: how far this pixel's depth lies in front of the map's, weighed between the four texels round the spot. A tap
// that reads the nearest texel flips whole when the sun's next step moves the grid under it, and every shadow's edge
// glittered ten times a second; weighed, it changes by what the light moved. Only where the driver has textureGather
// (Vulkan, GLSL ES 3.10, the extension of 3.30).
#if REG2_PCF_RADIUS >= 2 && (__VERSION__ >= 400 || (defined(GL_ES) && __VERSION__ >= 310) || defined(GL_ARB_texture_gather))
#define REG2_SMOOTH_TAPS 1
// Turn 1137: with the receiver's plane asked at each of the four texels' own middles, not at the spot between them: the bias
// has no texel's worth of slope to cover any more.
// Turn 1151: counted in texels of the map, so that what a whole shadow has in common is worked out once. `p0` is the spot,
// `slope` the depth the plane gains over a texel across and up, `corner` what that makes at each of the four from the lowest
// (ShadowCorners), `at` the spot the tap reads.
vec4 ShadowCorners(vec2 slope) { return vec4(slope.y, slope.x + slope.y, slope.x, 0.0); }
float ShadowTapPlane(sampler2D map, vec2 p0, vec2 at, float z, float perSoft, float texel, vec2 slope, vec4 corner)
{
  vec2 i = floor(at), f = at - i;
  // Asked for at the corner the four share, so that the driver's own rounding cannot pick others than `f` weighs.
  vec4 d = clamp(0.5 + (textureGather(map, (i + 1.0) * texel) - (z + dot(i - p0, slope)) - corner) * perSoft, 0.0, 1.0);
  vec2 side = mix(d.wx, d.zy, f.x);
  return mix(side.x, side.y, f.y);
}
#endif
// Turn 1137: how far what stands in the light is from what it shades, so that a shadow is sharp at its caster's foot and
// opens with the distance, by the width of its light. Seven reads of four texels within `reach` texels of the spot: x is the
// mean gap to those in the way, in the map's own depth, y the share of them (0 none: lit, 1 all: in the shade). The spot and
// the receiver's plane are given as in the taps.
#ifdef REG2_SMOOTH_TAPS
#define REG2_SHADOW_GAP 1
vec2 ShadowGap(sampler2D map, vec2 p0, float z, vec2 slope, vec4 corner, float reach, float texel, float margin)
{
  vec2 rim[7] = vec2[7](vec2(0.0), vec2(1.0, 0.0), vec2(0.5, 0.866), vec2(-0.5, 0.866), vec2(-1.0, 0.0), vec2(-0.5, -0.866),
                        vec2(0.5, -0.866));
  float gap = 0.0, count = 0.0, perMargin = 1.0 / margin;
  for (int n = 0; n < 7; n++)
  {
    // Two texels past the last tap, whose edge stood out in blocks where this missed it.
    vec2 i = floor(p0 + rim[n] * (reach + 2.0));
    vec4 nearer = (z + dot(i - p0, slope)) + corner - textureGather(map, (i + 1.0) * texel);
    vec4 in4 = clamp(nearer * perMargin, 0.0, 1.0);
    gap += dot(nearer, in4);
    count += dot(in4, vec4(1.0));
  }
  return vec2(gap / max(count, 1e-4), count / 28.0);
}
#endif
// Turn 1137: the width of the light in the sky: the tangent of half the angle it is seen under. The sun's is far above
// the real 0.005, for the maps' texels and for the look; low in the haze it is wider, the moon's wider still, and behind
// a closed layer of cloud the whole bright part of the sky is the light.
float SkyLightSpread()
{
  float low = clamp((0.78 - uSunDir.z) / 0.28, 0.0, 1.0);
  return mix(0.026 + 0.016 * low, 0.050, uNight) + 0.075 * smoothstep(0.60, 1.0, uCloudCover) +
         0.16 * SceneFogBlur();
}
float ShadowTaps(sampler2D map, vec3 world, vec2 uv, float z, vec3 nn, float ndl, float extent, vec2 depthRange,
                 float texel, float widen, out float edge)
{
  edge = max(abs(uv.x - 0.5), abs(uv.y - 0.5)) * 2.0;
  if (uv.x < 0.002 || uv.x > 0.998 || uv.y < 0.002 || uv.y > 0.998 || z > 0.999) { return 1.0; }
  float range = max(depthRange.y - depthRange.x, 1e-4);
  float facing = dot(nn, uLightFwd);
  // A face almost parallel to the light has no usable plane slope; there the slope-scaled bias is the safer one.
  bool plane = abs(facing) > 0.06;
  // The depth it is compared in is the map's own 0..1 range, so the slope goes through the same range.
  float kx = plane ? -dot(nn, uLightRight) * 2.0 * extent / (facing * range) : 0.0;
  float ky = plane ? -dot(nn, uLightUp) * 2.0 * extent / (facing * range) : 0.0;
// The bias is the shadow's second displacement: a caster has to stand bias / sin(elevation) above the receiver
// before it shades anything, so 0.045 left a body's feet lit and pulled every shadow another 5 cm off its
// caster. The plane-slope term already follows the receiving surface, so 0.020 (a 3 cm gap) is enough; the
// grazing case keeps the slope-scaled fallback.
  float biasWorld = plane ? 0.020 : 0.020 + 0.30 * sqrt(max(1.0 - ndl * ndl, 0.0)) / max(ndl, 0.20);
#ifdef REG2_SHADOW_GAP
  if (plane && REG2_PCF_TAPS == 12 && extent < 40.0 && uShadowNearTexel > 0.0) { biasWorld = 0.011; }
#endif
  float bias = biasWorld / range + 0.00003;
  if (uShadowNearTexel > 0.0)
  {
// The 3D view's penumbra: it widens as the sun gets low (the apparent disc of a low sun is a wider light, and a
// long shadow's edge is further from what cast it), under the moon (uShadowSoft) and toward the far box (widen).
// The disk's radius is in texels; the ramp is the world width of that radius, so the edge matches the tap spread.
// Turn 657: a wider penumbra in the Vulkan programs — at noon the disk was 1.6 texels (about 1 cm on the near
// cascade), which read as a razor-cut edge wherever a sunlit face met its shadow (the user's "światło jest zbyt
// ostre"). Twice the disk by day, and the low-sun term stays on top of it. Turn 767: the GL 3D programs take it
// too through uVkLook (REG2_3D_GLVK); the top-down view's map lookup folds uVkLook to 0 and keeps its own disk.
    float daySoft = 1.0 + uVkLook * (1.0 - uNight) + 0.9 * (1.0 - uNight) * clamp((0.78 - uSunDir.z) / 0.30, 0.0, 1.0);
    float radius = max(uShadowSoft, 1.0) * max(daySoft, 1.0) * (1.0 + 1.4 * widen) * 1.6;
#ifdef REG2_SMOOTH_TAPS
    vec2 p0 = uv / texel - 0.5, slope = vec2(kx, ky) * texel;
    vec4 corner = ShadowCorners(slope);
#endif
#ifdef REG2_SHADOW_GAP
    // Turn 1137: one width for a whole hour made a puddle of a pedestrian's shadow, as soft at his boots as a roof's edge.
    if (REG2_PCF_TAPS == 12)
    {
      float cell = 1.0 / (2.0 * extent * texel); // texels to a cell
      float spread = SkyLightSpread();
      float reach = clamp(spread * 6.0 * cell, 3.0, 6.5 + 7.5 * SceneFogBlur());
      vec2 gap = ShadowGap(map, p0, z - bias, slope, corner, reach, texel, 0.004 / range);
      if (gap.y <= 0.0) { return 1.0; }
      if (gap.y > 0.999) { return 0.0; }
      radius = clamp(gap.x * range * spread * cell, 1.15, reach) * (1.0 + 0.8 * widen);
    }
#endif
// Turn 1083: the smooth taps overlap up to a disk of five texels and need no noise there; wider ones are turned per
// pixel by as much as their gaps ask for.
#ifdef REG2_SMOOTH_TAPS
    float ang = (ShadowIgn() - 0.5) * 6.2831853 * clamp((radius - 5.0) / 4.0, 0.0, 1.0);
#else
    float ang = ShadowIgn() * 6.2831853;
#endif
    float ca = cos(ang), sa = sin(ang);
    float soft = (2.0 * extent * texel) * radius / range;
    float perSoft = 1.0 / max(soft, 1e-5);
    float lit = 0.0;
    // Turn 1089: from the rim inwards. Where the outer half of the disk agrees, all lit or all shaded, the inner half
    // has nothing to add: that is nearly every pixel, and only the penumbra pays for the whole disk.
    for (int i = REG2_PCF_TAPS - 1; i >= 0; i--)
    {
      if (i == REG2_PCF_TAPS / 2 - 1 && (lit < 0.001 || lit > float(REG2_PCF_TAPS - REG2_PCF_TAPS / 2) - 0.001))
      {
        return lit < 0.001 ? 0.0 : 1.0;
      }
      vec2 v = VogelTap(i);
      vec2 turned = vec2(v.x * ca - v.y * sa, v.x * sa + v.y * ca) * radius;
#ifdef REG2_SMOOTH_TAPS
      lit += ShadowTapPlane(map, p0, p0 + turned, z - bias, perSoft, texel, slope, corner);
#else
      vec2 offset = turned * texel;
      float at = z + offset.x * kx + offset.y * ky - bias;
      float depth = textureLod(map, uv + offset, 0.0).r;
      lit += clamp(0.5 + (depth - at) * perSoft, 0.0, 1.0);
#endif
    }
    return lit / float(REG2_PCF_TAPS);
  }
  // A 5x5 kernel, turned by a per-pixel hash and spaced a texel and a quarter: the taps then land on different
  // texels of the map for every pixel, which turns the regular stripes an aligned grid leaves on a flat road into
  // slight grain the eye reads as softness.
  float ang = fract(sin(dot(world.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.2831853;
  float ca = cos(ang), sa = sin(ang);
  // The kernel widens under the moon (uShadowSoft): the moon is a weak, broad light, so its shadow reads as a
  // diffuse penumbra rather than the sun's crisp edge.
  // The kernel widens only for the far box (widen, from the distance to the eye): far down the street the same
  // shadow is spread over the far box's 6.8 cm texels and a one-texel kernel breaks into stripes, while a real
  // penumbra grows with the distance between the blocker and what it shades. The close box — the 3D view's near
  // cascade and the top-down view's own map, which are one box at one map size — is always sampled with the same
  // fixed kernel, so the same shadow has the same edge in both views.
  float spacing = max(uShadowSoft, 1.0) * (1.0 + 1.4 * widen);
// The vulkan3d programs (#define REG2_VK_UNIFORMS) grade a tap from lit to shaded across the world width of one map
// texel instead of taking a hard step: the 25 taps then make a soft penumbra, where a hard step left a stippled
// 1-bit edge from the rotated kernel (the fixed grain on a road) and a shadow that reads as a cut-out. Turn 767: the
// GL 3D programs take the same grading through uVkLook (REG2_3D_GLVK); the top-down scene shader folds it to 0 and
// keeps the step (turn 363).
  float soft = max((2.0 * extent * texel) * spacing * 1.6 / range, 1e-5);
  float lit = 0.0;
// The kernel's radius is the device's (WithCore substitutes REG2_PCF_RADIUS): 2 is the 5x5 desktop kernel, 1 the
// 3x3 a phone takes (9 taps instead of 25, twice per pixel for the two cascades).
#ifdef REG2_VK_UNIFORMS
  const int kGridRadius = kPcfRadius;
#else
  const int kGridRadius = REG2_PCF_RADIUS;
#endif
  for (int y = -kGridRadius; y <= kGridRadius; y++)
  {
    for (int x = -kGridRadius; x <= kGridRadius; x++)
    {
      vec2 g = vec2(float(x), float(y)) * spacing;
      vec2 offset = vec2(g.x * ca - g.y * sa, g.x * sa + g.y * ca) * texel;
      float depth = textureLod(map, uv + offset, 0.0).r;
      float tap = depth - (z + offset.x * kx + offset.y * ky - bias);
      lit += uVkLook > 0.5 ? clamp(0.5 + tap / soft, 0.0, 1.0) : step(0.0, tap);
    }
  }
  return lit / float((2 * kGridRadius + 1) * (2 * kGridRadius + 1));
}
float SceneShadow(vec3 world, vec3 n, float ndl)
{
  vec3 nn = normalize(n);
// The receiver is lifted along its own normal before the lookup, to clear the acne the level's own kerbs make
// (0.1 cells high, so a road pixel compared its plane against the kerb beside it and read it as an occluder: at
// 13:00 six percent of the street the sun reaches was reported in shade, found by casting the bake's own
// triangles at the sun, tools/suncheck.py). The lift is across the surface, not along the light, so it does not
// shorten a shadow — but it does slide every shadow away from its caster by lift / tan(elevation): 0.07 cells
// left a 10 cm gap between a post and its own shadow, which is what the user saw on the crane mast and on the
// sprite cards beside it (turn 265). 0.02 leaves 3 cm and still clears the kerbs.
  vec3 lifted = world + nn * 0.02;
  // Turn 1137: the close map's texels are 1.6 hundredths of a cell and its taps are weighed: half of the lift is enough
  // there, and the shadow reaches the boot.
#ifdef REG2_SHADOW_GAP
  vec3 liftedNear = world + nn * (REG2_PCF_TAPS == 12 ? 0.009 : 0.02);
#else
  vec3 liftedNear = lifted;
#endif
  vec2 uv;
  float z = ShadowFarCoordAt(lifted, uv);
  float edge;
  float widen = uShadowNearTexel > 0.0 ? clamp((length(world - uEye) - 6.0) / 50.0, 0.0, 1.0) : 0.0;
// The 3D view's near cascade: a tight 32-cell map over the character. Inside it the shadow is the top-down view's
// sharpness; at its edge it crossfades to the far map instead of stopping on a line. Off in the top-down view
// (uShadowNearTexel is zero there). Turn 382: the near cascade is sampled first and its crossfade weight decides
// whether the far map is read at all — inside the near box the weight is 1 (the far map's 25 taps were thrown away
// by the mix) and outside its fade the weight is 0 (the near map's taps were), so half of the shadow sampling every
// pixel of the 3D view paid for was buying nothing. The pixels stay the same: a mix with weight 1 or 0 returns the
// other operand exactly.
  float litNear = 1.0;
  float weightNear = 0.0;
  if (uShadowNearTexel > 0.0)
  {
    vec2 uvNear;
    float zNear = ShadowCoordAt(liftedNear, uLightCentre, uLightNearExtent, uLightNearDepth, uvNear);
    float edgeNear = max(abs(uvNear.x - 0.5), abs(uvNear.y - 0.5)) * 2.0;
    weightNear = 1.0 - smoothstep(0.80, 0.96, edgeNear);
    if (weightNear > 0.0)
    {
      float edgeOut;
      litNear = ShadowTaps(uShadowNearMap, world, uvNear, zNear, nn, ndl, uLightNearExtent, uLightNearDepth,
                           uShadowNearTexel, 0.0, edgeOut);
    }
    if (weightNear >= 1.0)
    {
      return litNear;
    }
  }
  float lit = ShadowTaps(uShadowMap, world, uv, z, nn, ndl, uLightExtent, uLightDepth, uShadowTexel, widen, edge);
  // Shadows fade out towards the edge of the sun's box instead of stopping on a line: a hard edge reads as
  // "the light ends here", which is what a short box looked like from a car at speed.
  float shadow = mix(lit, 1.0, smoothstep(0.78, 1.0, edge));
  if (weightNear > 0.0)
  {
    shadow = mix(shadow, litNear, weightNear);
  }
  return shadow;
}
// ---- the cloud layer -----------------------------------------------------------------------------------------
// One noise field for the sky and for the shadows it throws on the ground: the sky raymarches the same density
// through a slab of air, the ground projects the point along the sun onto the same plane, so the shadow a roof
// stands in sits exactly under the cloud the sky draws. The layer drifts on the wind and changes shape on the
// way, so the sky keeps moving and re-forming through the day. The numbers (wind, warp, octave shear, coverage
// range, hash and fade) are the ones in sky.frag.glsl's CloudBaseField / CloudCoverRange — keep the two copies
// in step, or a shadow slips from under its cloud.
float SceneCloudHash(vec2 p)
{
  vec3 p3 = fract(vec3(p.xyx) * 0.1031);
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.x + p3.y) * p3.z);
}
float SceneCloudNoise(vec2 p)
{
  vec2 i = floor(p), f = fract(p);
  vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
  return mix(mix(SceneCloudHash(i), SceneCloudHash(i + vec2(1.0, 0.0)), u.x),
             mix(SceneCloudHash(i + vec2(0.0, 1.0)), SceneCloudHash(i + vec2(1.0, 1.0)), u.x), u.y);
}
// The raw field (0..1, before the cover mapping): the sky's CloudBaseField and this must stay in step. The shadow
// below reads it too — the field's own value is what gives a cloud its height (a dense core stands taller).
float SceneCloudField(vec2 p, float time, int octaves)
{
  vec2 q = (p + vec2(2.8, 0.92) * time) * (1.0 / 150.0);
  q += vec2(sin(time * 0.22 + q.y * 1.7), cos(time * 0.19 + q.x * 1.6)) * 0.20;
  q += vec2(sin(time * 0.45 + q.y * 3.1 + 2.0), cos(time * 0.39 + q.x * 2.9 + 1.0)) * 0.06;
  float v = 0.0, a = 1.0, norm = 0.0;
  for (int i = 0; i < 5; i++)
  {
    if (i >= octaves) { break; }
    v += a * SceneCloudNoise(q + vec2(time * 0.045, time * 0.032) * float(i + 1));
    norm += a;
    q = mat2(0.8, 0.6, -0.6, 0.8) * q * 2.03 + vec2(17.3, 9.1);
    a *= 0.5;
  }
  return norm > 0.0 ? v / norm : 0.5;
}
float SceneCloudDensity(vec2 p, float time, int octaves)
{
  float f = SceneCloudField(p, time, octaves);
  float cover = clamp(uCloudCover, 0.0, 1.0);
  float lo = mix(0.74, 0.20, cover);
  float hi = lo + mix(0.14, 0.12, cover);
  return smoothstep(lo, hi, f);
}
// How much of the sun a cloud takes away at a world point: 1 = full sun. The point is carried along the sun's
// own direction up through the cloud slab (120..175 cells up, the sky's kCloudBase / kCloudThick) and the cloud
// there is integrated in three layers: each layer samples the field where the ray crosses that height and weighs
// it by the column's own shape — the top the sky's CloudSample gives a cloud (0.58 + 0.42 f), so a dense core
// stands taller than the fringe beside it. Beer's law over the column: thick cores darken the ground deeply, thin
// edges only a little, and a low sun runs through much more cloud, so the shadow lengthens and shifts with the
// cloud's height instead of a single flat footprint at the base.
// It costs three field probes (nine octaves). Turn 1089: every point on one sunbeam has the same answer, so it is a
// flat picture seen along the sun: the 3D view draws that picture once (cloud_map.frag.glsl, REG2_CLOUD_MAP) and a
// lit pixel reads it with one lookup. The top-down renderer still asks the field itself.
#if REG2_CLOUD_SHADOW
float SceneCloudShadowField(vec3 world, vec3 sunDir, float time)
{
  if (sunDir.z < 0.06 || uCloudCover < 0.03) { return 1.0; }
  const float kCloudBase = 120.0;
  const float kCloudThick = 55.0;
  float tBase = (kCloudBase - world.z) / sunDir.z;
  if (tBase < 0.0) { return 1.0; }
  float cover = clamp(uCloudCover, 0.0, 1.0);
  float lo = mix(0.74, 0.20, cover);
  float hi = lo + mix(0.14, 0.12, cover);
  float od = 0.0;
  for (int i = 0; i < 3; i++)
  {
    float h = (float(i) + 0.5) / 3.0;
    vec2 p = world.xy + sunDir.xy * (tBase + h * kCloudThick / sunDir.z);
    float f = SceneCloudField(p, time, 3);
    float d = smoothstep(lo, hi, f);
    float top = 0.58 + 0.42 * smoothstep(0.18, 0.62, f);
    float prof = smoothstep(0.0, 0.15, h) * (1.0 - smoothstep(top - 0.42, top, h));
    od += d * prof;
  }
  // A closed dense column's three layers add up to ~2.35; exp(-0.52 * 2.35) = 0.30 is the 70 % the old flat
  // footprint took away at full density.
  return exp(-0.52 * od);
}
#if defined(REG2_CLOUD_MAP)
#ifndef REG2_VK_UNIFORMS
uniform highp sampler2D uCloudMap;
uniform highp vec4 uCloudMapAt; // xy the middle, on the ground plane along the sun; z 1 / the width in cells; w 1 with a map
#endif
float SceneCloudShadow(vec3 world, vec3 sunDir, float time)
{
  if (uCloudMapAt.w < 0.5 || sunDir.z < 0.06 || uCloudCover < 0.03) { return 1.0; }
  vec2 ground = world.xy - sunDir.xy * (world.z / sunDir.z);
  return textureLod(uCloudMap, (ground - uCloudMapAt.xy) * uCloudMapAt.z + 0.5, 0.0).r;
}
#else
float SceneCloudShadow(vec3 world, vec3 sunDir, float time) { return SceneCloudShadowField(world, sunDir, time); }
#endif
#else
float SceneCloudShadow(vec3 world, vec3 sunDir, float time) { return 1.0; }
#endif
// The sun's shape on a surface, measured against a flat, sunlit face: 1.0 there (so a road or a roof comes out
// the brightness the top-down view draws the same tile at, at any hour of the day), uShadeLo in shadow or turned
// away from the sun, a little above 1 on a wall facing a low sun. `ndl` and `shadow` come back for the glint.
#if (defined(REG2_GL_WORLD) || defined(REG2_VK_AO)) && !defined(REG2_LOW)
#define REG2_RELIEF_RAYS 1
// Turn 1006: how much of a light from `toLight` the tile's own relief lets through (world_frag_main.glsl).
float SceneReliefShadow(vec3 toLight);
#endif
float SceneSunTerm(vec3 n, vec3 world, out float ndl, out float shadow)
{
  ndl = max(dot(n, uSunDir), 0.0);
  shadow = 1.0;
  if (uModern < 0.5) { return 1.0; }
  if (ndl > 0.0 && uShadowTexel > 0.0) { shadow = SceneShadow(world, n, ndl); }
// A cloud between the sun and this point dims the direct light (the ambient key stays: the sky, not the sun,
// is what a cloud leaves).
  // Turn 1004: nine noise reads, so only where the sun still reaches.
  // Turn 1137: in the 3D view a passing cloud leaves a third of the sun more: under it the people on a street in fair
  // weather had no shadow of their own at all.
  if (ndl > 0.0 && shadow > 0.004)
  {
    shadow *= mix(1.0, SceneCloudShadow(world, uSunDir, uCloudTime), uShadowNearTexel > 0.0 ? 0.70 : 1.0);
  }
#if defined(REG2_RELIEF_RAYS)
  if (ndl > 0.0 && shadow > 0.004) { shadow *= SceneReliefShadow(uSunDir); }
#endif
// The sun's own elevation divides out: without it the same road was half as bright at 18:00 as at noon.
  float facing = ndl / max(uSunDir.z, 0.02);
  float shape = uShadeLo + (1.0 - uShadeLo) * clamp(facing * shadow, 0.0, 1.2);
// The top-down view additionally darkens with the game's own soft shadow mask (GLRenderer's oShadow pass), so its
// shadowed patches come out about a tenth deeper than the sun's shape alone; the 3D view has no such mask and
// looked lighter next to it. uShadowNearTexel is the 3D view's near cascade (zero in the top-down view), so the
// last step is taken here for the 3D only. A face the sun hardly reaches has hardly a shadow: taken whole, the step
// drew a hard-edged patch wherever the relief of a wall turned from the sun leans towards it.
  if (uShadowNearTexel > 0.0 && shadow < 1.0) { shape *= 1.0 - 0.10 * (1.0 - shadow) * min(facing, 1.0); }
// The directional light's strength (uSunStrength, from the sun's elevation and the hour) scales the shape's
// contrast: a flat sunlit face stays at 1 (so the 3D and the top-down view keep the same brightness at any
// hour), while the shadow floor rises under a low sun or the moon — the same shadow takes away less of a
// weaker light — and a wall facing a low sun is boosted less.
  return 1.0 + (shape - 1.0) * uSunStrength;
}
// The lamps' atlas: up to kLampShadowSlots perspective maps in a 4x4 grid, each looked along its own light.
// The scalar lamp uniforms are the vertex stage's projection of the pass being drawn; the arrays below are the
// slots the fragment stage shadows with.
#ifndef REG2_VK_UNIFORMS
uniform sampler2D uLampShadowMap;
uniform float uLampShadowTexel;
uniform vec3 uLampPos;
uniform vec3 uLampRight;
uniform vec3 uLampUp;
uniform vec3 uLampFwd;
uniform float uLampTan;
uniform vec2 uLampNearFar;
#endif
#define kLampShadowSlots 16
// The slot tables in a std140 block, not plain uniforms: sixteen slots of eight plain arrays were 128 fragment
// uniform vectors, a third of what a GLES 3.0 fragment stage is allowed to have (224 at its lowest). The block is
// 2 KB and costs the fragment uniform budget nothing. Declared here, in the shared core, because the top-down
// view shadows its own lights with the same tables (SceneLampShadow). Layout, 16 bytes an element, written by
// UploadLampSlots in pass3d.cpp: index, pos, shadowPos, right, up, fwd, tan, nearFar (each its own vec4 row). Turn
// 332 appends a ninth row array with the slot's cull reach, which only the CPU (the Vulkan depth passes) reads, so
// the block below stays as it was.
#ifndef REG2_LAMP_BLOCK_LAYOUT
#define REG2_LAMP_BLOCK_LAYOUT layout(std140)
#endif
REG2_LAMP_BLOCK_LAYOUT uniform LampSlots {
  int uLampIndexA[kLampShadowSlots];
// Where the light is (that is what picks this slot for a light), and where its depth camera stands: the same
// point for a beam, far above a plain lamp looking straight down.
  vec4 uLampPosA[kLampShadowSlots];
  vec4 uLampShadowPosA[kLampShadowSlots];
  vec4 uLampRightA[kLampShadowSlots];
  vec4 uLampUpA[kLampShadowSlots];
  vec4 uLampFwdA[kLampShadowSlots];
  vec4 uLampTanA[kLampShadowSlots];
  vec4 uLampNearFarA[kLampShadowSlots];
};
// How much of that lamp reaches this point: 0 in its shadow, 1 in its light. `strength` is how much of the lamp
// its own shadow takes away (the GL builds keep kLampShadowStrength; the Vulkan programs add their own bounce,
// kLampShadowFill in lighting.glsl, and keep 1.0). The top-down view keeps the 3x3 kernel and its step; the 3D
// view (uShadowNearTexel) takes the same Vogel-disk diffusion as the sun.
const float kLampShadowStrength = 0.78;
// Turn 1124: 1 for a car: a face of it that looks away from a lamp is in the shade of its own other side. The ceiling of a
// cabin lies closer under the roof than the bias is deep, and the light of every lamp passed went through in blots.
float gThinShell = 0.0;
// 1 for a pedestrian: a small round body, whose sides stand along the light of a lamp overhead (ShadowLampSlot).
float gRoundBody = 0.0;
float ShadowLampSlot(vec3 world, vec3 normal, int slot, float strength)
{
  vec3 p = uLampShadowPosA[slot].xyz;
  vec3 r = uLampRightA[slot].xyz;
  vec3 u = uLampUpA[slot].xyz;
  vec3 f = uLampFwdA[slot].xyz;
  float tanHalf = uLampTanA[slot].x;
  vec2 nearFar = uLampNearFarA[slot].xy;
  vec3 rel = world - p;
  vec3 v = vec3(dot(rel, r), dot(rel, u), dot(rel, f));
  if (v.z <= nearFar.x || v.z >= nearFar.y) { return 1.0; }
  vec2 uv = v.xy / (tanHalf * v.z) * 0.5 + 0.5;
  float edge = min(min(uv.x, 1.0 - uv.x), min(uv.y, 1.0 - uv.y));
  if (edge < 0.004) { return 1.0; }
  float range = max(nearFar.y - nearFar.x, 1e-4);
  float z = (v.z - nearFar.x) / range;
// Plane-aware bias, the same idea as the sun's ShadowTaps: a tap moved across the light changes the depth the
// receiver's own plane sits at, so a flat road compares against the road instead of a fixed offset that has to
// cover the worst slope. The old constant bias was ~0.13 cells in world units at 512 tiles — larger than a
// pedestrian's limb, which is what pulled every shadow away from its caster.
// The receiver plane has to be the triangle actually rasterised, not the shaded normal: car and body meshes
// carry smoothed normals that can turn far from the facet, and a plane-aware bias driven by them lands on the
// wrong depth and covers the body in its own shadow. gFacetNormal was derived from the world position once, in
// uniform control flow (see above); falling back to the passed normal keeps callers without derivatives valid.
  vec3 nn = dot(gFacetNormal, gFacetNormal) > 0.5 ? gFacetNormal : normalize(normal);
  float nR = dot(nn, r), nU = dot(nn, u), nF = dot(nn, f);
  bool plane = abs(nF) > 0.06;
  float kx = plane ? -nR * 2.0 * tanHalf * v.z / (nF * range) : 0.0;
  float ky = plane ? -nU * 2.0 * tanHalf * v.z / (nF * range) : 0.0;
  float ndl = abs(dot(nn, f));
  float biasWorld = plane ? 0.024 : 0.024 + 0.20 * sqrt(max(1.0 - ndl * ndl, 0.0)) / max(ndl, 0.20);
  // Turn 1007: both are lengths along the light's own ray. Measured down the map's axis they were longer than the gap
  // under a far wall's foot, and a strip of light lay along it.
  float slant = uModern > 0.5 ? max(v.z / max(length(v), 1e-4), 0.25) : 1.0;
  float bias = biasWorld * slant / range + 0.00004;
#ifdef REG2_SMOOTH_TAPS
  // The four texels of a smooth tap lie up to a texel off the spot the plane was asked at: on a face steep to the light that
  // is more than the bias, and stripes ran over steering wheels and mirrors.
  if (uShadowNearTexel > 0.0) { bias += min((abs(kx) + abs(ky)) * uLampShadowTexel, 0.10 / range); }
#endif
  if (gThinShell > 0.5) { bias *= mix(-0.5, 1.0, smoothstep(-0.05, 0.10, -dot(normal, rel) / max(length(rel), 1e-4))); }
  // Where a body's surface runs along the light, the bias above grows past the whole body and the map's few texels cannot
  // tell its two sides apart: bands and specks of lamp light lay under the chest and down the arms. There the normal says
  // what is in the shade, evenly and with a soft edge, and the map only what something else throws on the lit side.
  float bodyLit = 1.0;
  if (gRoundBody > 0.5)
  {
    bodyLit = smoothstep(-0.10, 0.45, -dot(normal, rel) / max(length(rel), 1e-4));
    bias = 0.030 * slant / range;
    kx = clamp(kx, -0.6 / range, 0.6 / range);
    ky = clamp(ky, -0.6 / range, 0.6 / range);
  }
// The atlas is 4x4 tiles (sixteen lights): the tile is a quarter of the texture across and a quarter down, so the
// sampling offset and the atlas texel are scaled by the same counts; the bias stays in the tile's own texels.
  vec2 tileCount = vec2(4.0, 4.0);
  vec2 tile = vec2(float(slot % 4), float(slot / 4));
  vec2 atlasUv = (tile + uv) / tileCount;
  float lit = 0.0;
  if (uShadowNearTexel > 0.0)
  {
// The 3D view's lamp shadow: a Vogel disk whose radius grows from the centre of the pool outward (contact sharp
// under the lamp, wider across the pool) and a little at night; the ramp is the world width of one map texel at
// the receiver's depth, so the penumbra matches the tap spread.
    float pool = clamp(length(uv * 2.0 - 1.0), 0.0, 1.0);
    float radius = (0.75 + 0.9 * pool) * (1.0 + 0.25 * uNight);
    float unmixed = -1.0; // the whole answer, where the search for casters has it already
#ifdef REG2_SMOOTH_TAPS
    float atlasTexel = uLampShadowTexel / tileCount.x;
    vec2 p0 = atlasUv / atlasTexel - 0.5, slope = vec2(kx, ky) * uLampShadowTexel;
    vec4 corner = ShadowCorners(slope);
#endif
#ifdef REG2_SHADOW_GAP
    // Turn 1137: the lamp's own width (uLampTanA.y, cells) seen past the edge of what stands in its light: a street lamp's
    // globe opens a shadow fast, a headlamp hardly.
    if (REG2_PCF_TAPS == 12 && uLampTanA[slot].y > 0.0)
    {
      float cell = 1.0 / (2.0 * tanHalf * v.z * uLampShadowTexel);
      float reach = clamp(uLampTanA[slot].y * 2.0 * cell, 2.5, 6.5);
      vec2 gap = ShadowGap(uLampShadowMap, p0, z - bias, slope, corner, reach, atlasTexel, 0.004 / range);
      // Turn 1151: as the sun's: nothing in the way, or nothing else, needs no taps.
      unmixed = gap.y <= 0.0 ? 1.0 : gap.y > 0.999 ? 0.0 : -1.0;
      float away = gap.x * range;
      radius = clamp(uLampTanA[slot].y * away / max(v.z - away, 0.05) * cell, 0.9, reach);
      // What crosses a tile's rim is another lamp's map: the taps stay inside.
      radius = min(radius, max(edge / uLampShadowTexel - 1.5, 0.75));
    }
#endif
    // Turn 1124: the smooth taps here too. The noise stood still on the glass while the street moved under it, and every
    // lamp's shadow crawled with each turn of the head.
#ifdef REG2_SMOOTH_TAPS
    const float ca = 1.0, sa = 0.0;
#else
    float ang = ShadowIgn() * 6.2831853;
    float ca = cos(ang), sa = sin(ang);
#endif
    float soft = (2.0 * tanHalf * v.z * uLampShadowTexel) * radius * slant / range;
    float perSoft = 1.0 / max(soft, 1e-5);
    // From the rim inwards, as the sun's (ShadowTaps).
    float asked = float(REG2_PCF_TAPS);
    for (int i = unmixed < 0.0 ? REG2_PCF_TAPS - 1 : -1; i >= 0; i--)
    {
      if (i == REG2_PCF_TAPS / 2 - 1 && (lit < 0.001 || lit > float(REG2_PCF_TAPS - REG2_PCF_TAPS / 2) - 0.001))
      {
        asked = float(REG2_PCF_TAPS - REG2_PCF_TAPS / 2);
        break;
      }
      vec2 v = VogelTap(i);
      vec2 turned = vec2(v.x * ca - v.y * sa, v.x * sa + v.y * ca) * radius;
#ifdef REG2_SMOOTH_TAPS
      lit += ShadowTapPlane(uLampShadowMap, p0, p0 + turned, z - bias, perSoft, atlasTexel, slope, corner);
#else
      vec2 off = turned * uLampShadowTexel;
      float at = z + off.x * kx + off.y * ky - bias;
      lit += clamp(0.5 + (textureLod(uLampShadowMap, atlasUv + off / tileCount, 0.0).r - at) * perSoft, 0.0, 1.0);
#endif
    }
    lit = unmixed < 0.0 ? lit / asked : unmixed;
  }
  else
  {
    for (int y = -1; y <= 1; y++)
    {
      for (int x = -1; x <= 1; x++)
      {
        vec2 off = vec2(float(x), float(y)) * uLampShadowTexel;
        lit += step(z + off.x * kx + off.y * ky - bias,
                   textureLod(uLampShadowMap, atlasUv + off / tileCount, 0.0).r);
      }
    }
    lit /= 9.0;
  }
// Fade the shadow out over the last rings of the tile instead of dropping it on a hard line: a lamp that sits
// close to the road lights far past its shadow cone, and the cutoff inside the pool read as the shadow being
// cut off halfway across the street.
  // Turn 1124: a lamp near the end of the table's list has part of its shadow only (BeginLampShadows).
  float fade = smoothstep(0.004, 0.05, edge) * uLampNearFarA[slot].z;
// Turn 767: at strength 1.0 the map takes the whole lamp and the Vulkan bounce (kLampShadowFill in lighting.glsl)
// puts a share of what was blocked back; the GL 3D programs do the same with uVkLook (REG2_3D_GLVK), the GL
// top-down keeps kLampShadowStrength.
  strength = mix(strength, 1.0, uVkLook);
// reG2-3D (turn 387): how much of a light its own shadow takes away. At 1.0 the map takes the whole lamp, so a
// pedestrian or a car inside a pool was a black cut-out — at night the lamp is the only light there is. The lit
// surroundings scatter a share of it back into the shade, so the map takes `strength` of the lamp and the shadow
// stays a shade of the pool.
  return mix(1.0, mix(1.0, lit * bodyLit, strength), fade);
}
// The depth one tile holds at this point (1 where nothing was drawn). Only for the debug view.
float LampShadowDepth(vec3 world, int slot)
{
  vec3 rel = world - uLampShadowPosA[slot].xyz;
  vec3 v = vec3(dot(rel, uLampRightA[slot].xyz), dot(rel, uLampUpA[slot].xyz), dot(rel, uLampFwdA[slot].xyz));
  vec2 nearFar = uLampNearFarA[slot].xy;
  if (v.z <= nearFar.x || v.z >= nearFar.y) { return -1.0; }
  vec2 uv = v.xy / (uLampTanA[slot].x * v.z) * 0.5 + 0.5;
  if (uv.x < 0.004 || uv.x > 0.996 || uv.y < 0.004 || uv.y > 0.996) { return -1.0; }
  vec2 tile = vec2(float(slot % 4), float(slot / 4));
  return textureLod(uLampShadowMap, (tile + uv) / vec2(4.0, 4.0), 0.0).r;
}
// The top-down view's lamps were authored by the game's own LightSum: each light is separate, so to put a
// lamp's shadow on its own light the shader finds the one that matches a shadow slot by its position (the
// slot was chosen from the same frame light list), and multiplies only that light by the slot's map.
float SceneLampShadow(vec3 world, vec3 normal, vec3 lightPos, float beam)
{
  if (uLampShadowTexel <= 0.0) { return 1.0; }
// The slot was chosen from the same frame light list, but the 3D light set is eased between frames while the
// top-down LightSum keeps the game's own un-eased positions: a moving headlight can be a couple of cells behind
// its smoothed slot, so a beam matches within two cells and a static street lamp within 0.7.
  float bestDist = beam > 0.5 ? 4.0 : 0.49;
  int best = -1;
  for (int s = 0; s < kLampShadowSlots; s++)
  {
    if (uLampIndexA[s] < 0) { continue; }
    vec3 e = lightPos - uLampPosA[s].xyz;
    float d = dot(e, e);
    if (d < bestDist) { bestDist = d; best = s; }
  }
  return best >= 0 ? ShadowLampSlot(world, normal, best, kLampShadowStrength) : 1.0;
}
