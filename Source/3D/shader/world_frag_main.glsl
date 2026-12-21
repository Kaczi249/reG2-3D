#ifndef REG2_OUT_COLOUR
#define REG2_OUT_COLOUR(v) oColour = (v)
#endif
void main()
{
// One derivative pair per fragment before any branch/discard: lamp shadows read this facet normal.
  {
    vec3 gn = cross(dFdx(vWorld), dFdy(vWorld));
    gFacetNormal = dot(gn, gn) > 1e-24 ? normalize(gn) : normalize(vNrm);
  }
  if (uShadowPass > 0.5)
  {
    // A tile the game draws as a cut-out (fence, railing, scaffolding, a lamp with a hole in it) must not cast
    // the shadow of a solid block: the depth pass reads the same alpha the visible pass does and drops the
    // transparent pixels, so the sun passes through the gaps. Opaque tiles take the fast path and never sample.
    if (uAlphaTest > 0.5 && texture(uTile, vUv).a < 0.5) { discard; }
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
  vec4 texel = texture(uTile, vUv);
  // A tile the game draws with a cut-out: lamp posts, fences, scaffolding. The rest are opaque even where the
  // palette's entry has no alpha, so the test only runs for the batches the game flagged.
  // REG2_3D_CUTVIEW=2: magenta for every fragment of a cut-out batch, before the alpha test, so a surface that
  // survives the discard can still be told from a batch that is not a cut-out at all.
  if (uCutView > 1.5 && uAlphaTest > 0.5) { REG2_OUT_COLOUR(vec4(0.0, 1.0, 1.0, 1.0)); return; }
  // REG2_3D_POSVIEW: the world position itself, 1/256 of a cell per step, so a pixel can be asked where it is
  // instead of guessed from the picture.
  if (uPosView > 0.5) { REG2_OUT_COLOUR(vec4(fract(vWorld.x), fract(vWorld.y), fract(vWorld.z), 1.0)); return; }
  if (uAlphaTest > 0.5 && texel.a < 0.5) { discard; }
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
  vec3 n = normalize(vNrm);
// The baked ambient occlusion from the surface's own normal, before the water's ripples turn it: the top-down
// view's AO (SceneOcclusion in the shared lighting), so a wall reads as dark in both views.
  float ao = SceneOcclusion(n, vWorld);
// Specular mapping: the tile's own bright pixels (chrome, a lamp, painted metal, wet stone) glint, the dark ones
// stay matte, through the shared SceneSpecularMap instead of one constant for every wall and roof.
  float specTint = SceneSpecularMap(art, 0.035);
  float shininess = 24.0;
  // Water (modern lighting only, like the top-down pass): the tile's art stays, directional wave trains turn
  // the normal, the specular map modulates the sun's glint and a Fresnel term pulls the sky into it at grazing
  // angles — the one surface the map has that reflects. In classic mode (uModern 0) the tile is left flat.
  if (uWater > 0.5 && uModern > 0.5)
  {
// The ripple, the Fresnel and the glint are SceneWater in the shared core (port/renderer/scene_shader.cpp).
    vec3 waterN;
    art = SceneWater(art, n, vWorld, uTime, waterN, specTint, shininess);
    n = waterN;
  }
  vec3 lit = Shade(art, n, vWorld, vec3(specTint), shininess, ao, SceneFaceShade(vShade));
  vec3 outv = FogAndFade(lit, vWorld);
  REG2_OUT_COLOUR(vec4(clamp(outv, 0.0, 1.0), 1.0));
}
