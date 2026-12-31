#ifndef REG2_VK_UNIFORMS
in vec2 vUv;
in vec3 vWorld;
#else
layout(location = 0) in vec2 vUv;
layout(location = 1) in vec3 vWorld;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uReflectionClipOn;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uReflectionClipZ;
#endif
#ifndef REG2_VK_UNIFORMS
uniform sampler2D uSheet;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uShadowPass;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uEmissive;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uDamage;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uLampBroken;
#endif
#ifndef REG2_VK_UNIFORMS
uniform vec4 uSpriteTint;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uSpriteSoft;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uSpriteSunLift;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uSpritePlain;
#endif
#ifndef REG2_VK_UNIFORMS
uniform float uSpriteUnlit;
#endif
#ifndef REG2_VK_UNIFORMS
uniform vec2 uSize;
#endif
#ifndef REG2_VK_UNIFORMS
// Turn 593: soft particles — the scene-depth copy the effect quads sample (models3d_draw.cpp), the fade distance
// in cells (0 = off), the uniform the fragment reads from the vertex stage (uFlat: a flat quad is a decal on the
// ground and keeps its edge) and the camera's near/far for the depth linearisation (camera.glsl is vertex-only on
// this path). Vulkan maps the same names in sprite_frame.glsl and world_frame.glsl.
uniform sampler2D uSceneDepth;
uniform float uSoftFx;
uniform float uFlat;
uniform vec2 uNearFar;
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
// A sprite is a picture with its own light: it only covers what lies behind it.
#define REG2_OUT_COLOUR(v) do { oColour = (v); oSceneDepth = vec4(gl_FragCoord.z, 0.0, 0.0, 0.0); oPathArt = oPathN = vec4(0.0, 0.0, 0.0, oColour.a); } while (false)
#endif
#include "shader/core.glsl"
#include "shader/lighting.glsl"
#endif
#ifndef REG2_OUT_COLOUR
#define REG2_OUT_COLOUR(v) oColour = (v)
#endif
// Turn 593: the view-space depth of a non-linear window depth (the depth texture and gl_FragCoord both hold it),
// the same linearisation the post pass uses.
float SoftFxViewDepth(float d)
{
  float z = d * 2.0 - 1.0;
  return 2.0 * uNearFar.x * uNearFar.y / max(uNearFar.y + uNearFar.x - z * (uNearFar.y - uNearFar.x), 1e-4);
}
void main()
{
#if !defined(REG2_LOW)
  {
    vec3 gn = cross(dFdx(vWorld), dFdy(vWorld));
    gFacetNormal = dot(gn, gn) > 1e-24 ? normalize(gn) : vec3(0.0, 0.0, 1.0);
  }
#endif
  if (uShadowPass > 0.5)
  {
    // The same cut-out the visible pass uses: a sprite shadow is the sprite's own silhouette, not the rectangle
    // of its quad — a lamp post, a bin or a pick-up otherwise threw a solid box across the pavement.
    if (texture(uSheet, vUv).a < 0.4) { discard; }
    REG2_OUT_COLOUR(vec4(1.0));
    return;
  }
  if (uReflectionClipOn > 0.5 && vWorld.z < uReflectionClipZ) { discard; }
  vec4 texel = texture(uSheet, vUv);
  // The port's own soft effect quads: a smooth alpha ramp tinted by the quad's colour (additive and unlit for
  // fire/sparks/water, lit like the world for smoke) instead of the game sprite's hard cut-out.
  if (uSpriteSoft > 0.5)
  {
    // Thinner the closer the eye is for the quad's size: a fire the camera stands in would fill the screen. Two cells
    // at most, as the fog's wisps are up to thirteen wide and have to stay.
    float a = texel.a * uSpriteTint.a * smoothstep(0.2, 1.0, length(vWorld - uEye) / min(uSize.x, 2.0));
    if (a < 0.004) { discard; }
// Soft particles (turn 593): a quad that meets a wall, a body or the street fades out over uSoftFx cells instead
// of cutting a hard edge there — the scene depth was copied right before the quads were drawn (GL) or is the
// previous shot's depth (Vulkan). A flat quad (a splash or a scorch ring lying on the ground) keeps its edge.
    if (uSoftFx > 0.001 && uFlat < 0.5)
    {
      vec2 screenUv = gl_FragCoord.xy / max(uScreenSize, vec2(1.0));
      float sceneZ = SoftFxViewDepth(texture(uSceneDepth, screenUv).r);
      float fragZ = SoftFxViewDepth(gl_FragCoord.z);
      a *= clamp((sceneZ - fragZ) / uSoftFx, 0.0, 1.0);
      if (a < 0.004) { discard; }
    }
    vec3 rgb = texel.rgb * uSpriteTint.rgb;
    if (uEmissive > 0.5) { REG2_OUT_COLOUR(vec4(rgb, a)); return; }
    gCloudLit = uFlat < 0.5;
    vec3 lit = Shade(rgb, vec3(0.0, 0.0, 1.0), vWorld, vec3(0.02), 24.0, 1.0, 1.0);
    REG2_OUT_COLOUR(vec4(SceneOut(FogAndFade(lit, vWorld)), a));
    return;
  }
  float cardAlpha = uSpriteTint.a;
  // A mark on the ground (uSpriteSoft 0.25: a skid, oil, a pool of blood): the art's outline melts into the road over
  // about a pixel of the art instead of a hard cut (a cell is 64 pixels).
  if (uSpriteSoft > 0.1)
  {
    vec2 px = 0.7 / (max(uSize, vec2(0.01)) * 64.0);
    vec4 sum = vec4(texel.rgb * texel.a, texel.a) * 2.0;
    for (int i = 0; i < 8; i++)
    {
      float turn = float(i) * 0.7853982;
      vec4 tap = texture(uSheet, clamp(vUv + vec2(cos(turn), sin(turn)) * px, 0.0, 1.0));
      sum += vec4(tap.rgb * tap.a, tap.a);
    }
    if (sum.a < 0.3) { discard; }
    texel = vec4(sum.rgb / sum.a, 1.0);
    cardAlpha *= smoothstep(0.0, 0.9, sum.a * 0.1);
  }
  if (texel.a < 0.4) { discard; }
  // A flame additive, unlit and un-fogged: its own art is already the fire's colour, and adding it over the
  // frames behind it is what joins the particles into one stream instead of dark cut-out cards.
  if (uEmissive > 0.5)
  {
    REG2_OUT_COLOUR(vec4(texel.rgb * uSpriteTint.rgb, uSpriteTint.a));
    return;
  }
  // Turn 633: the car's night-light overlay — the game's light deltas drawn as a second colour-keyed, unlit quad
  // over the car at dusk/night (Sprite::Draw's pgbh_DrawQuad(128, ...)): the art as it is.
  if (uSpriteUnlit > 0.5)
  {
    REG2_OUT_COLOUR(vec4(texel.rgb, uSpriteTint.a));
    return;
  }
  // Turn 559: the top-down 3D view's cards took the original 2D sprite colours — the art times the level's flat
  // ambient and the moving lights (Shade's plain form) — with none of the 3D view's sun shape, shadow, GI, AO, sun
  // tint or distance fog. Turn 570: off by default; the cards take the normal Shade/FogAndFade below, and
  // REG2_3D_SPRITEPLAIN=1 selects this branch for an A/B.
  if (uSpritePlain > 0.5)
  {
    vec3 plainLit = Shade(texel.rgb, vec3(0.0, 0.0, 1.0), vWorld, vWorld, vec3(0.0), 24.0, 1.0, 1.0, 1.0);
    REG2_OUT_COLOUR(vec4(SceneOut(plainLit), uSpriteTint.a));
    return;
  }
  // The art as it is, lit the way the tile underneath it is (Shade): a sprite stand-in belongs to the same
  // picture as the ground it stands on, without any grade of its own. The tint alpha is the 2D <-> 3D view
  // change's cross-fade (1 on an ordinary frame): a sprite dissolving out under its model fades through it.
  // Turn 540: in the top-down 3D view the card lies under its own shadow-only model, so the shadow maps are
  // queried at the roof height (uSpriteSunLift) instead of at the card — the body does not shade its picture.
  vec3 lit = Shade(texel.rgb, vec3(0.0, 0.0, 1.0), vWorld, vWorld + vec3(0.0, 0.0, uSpriteSunLift), vec3(0.02),
                   24.0, 1.0, 1.0);
  REG2_OUT_COLOUR(vec4(SceneOut(FogAndFade(lit, vWorld)), cardAlpha));
}
