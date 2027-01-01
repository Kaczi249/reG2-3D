#ifndef REG2_CLIP_FIX
#define REG2_CLIP_FIX
#endif
#ifndef REG2_GRASS_HEIGHT
#define REG2_GRASS_HEIGHT 0.060 // the longest blade, in cells
#endif
invariant gl_Position; // the depth drawn first (world_depth.vert.glsl) is compared with it
void main()
{
  vec3 dir;
  // A depth-only pass from the sun's side shares the geometry and nothing else.
  // It writes the surface where it is, with no push along the normal: that push (0.04 for grazing angles, when
  // the sun could still drop to 0.35) slid every wall sideways off its floor edge and opened a hairline crack at
  // each wall foot and corner, which showed in the top-down shadow mask as a thin lit streak in the shade. The
  // sun stays above 0.78 now, so the push has nothing left to fix.
  vec3 pos = aPos;
#ifdef REG2_GRASS
  // Turn 1208: a layer of the grass stands this far over its tile (world_frag_main.glsl, GrassBlade).
  if (uGrass > 0.0) { pos.z += fract(uGrass) * REG2_GRASS_HEIGHT; }
#endif
  vec3 shadowPos = pos;
// 2 is the lamp's perspective pass, 1 the sun's orthographic one, 0 the view itself.
  gl_Position = uShadowPass > 1.5 ? ProjectLamp(shadowPos) :
                (uShadowPass > 0.5 ? ProjectLight(shadowPos) : ProjectWorld(pos, dir));
  if (FaceHidden(aNrm, uShadowPass > 1.5 ? uLampPos - pos : (uShadowPass > 0.5 ? -uLightFwd : uEye - pos)))
  {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
  }
#ifdef REG2_VK_UNIFORMS
  // -1 is the view's depth ahead of its colour (vk3d.cpp): a roof's lid seen from below is no surface there
  // (world_frag_main.glsl drops it), and that pass has no fragment stage to say so.
  if (uShadowPass < -0.5 && abs(normalize(aNrm).z) > 0.999 && aNrm.z * (uEye.z - aPos.z) < 0.0)
  {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
  }
#endif
#ifdef REG2_GRASS
  // Only what faces up grows grass: a block's sides wear the same tile.
  if (uGrass > 0.0 && aNrm.z < 0.6 * length(aNrm)) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); }
#endif
  REG2_CLIP_FIX
  vWorld = pos;
  vNrm = normalize(aNrm);
  vUv = aUv;
  vShade = aShade;
}
