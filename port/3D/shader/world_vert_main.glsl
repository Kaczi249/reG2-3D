#ifndef REG2_CLIP_FIX
#define REG2_CLIP_FIX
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
  vec3 shadowPos = aPos;
// 2 is the lamp's perspective pass, 1 the sun's orthographic one, 0 the view itself.
  gl_Position = uShadowPass > 1.5 ? ProjectLamp(shadowPos) :
                (uShadowPass > 0.5 ? ProjectLight(shadowPos) : ProjectWorld(aPos, dir));
  if (FaceHidden(aNrm, uShadowPass > 1.5 ? uLampPos - aPos : (uShadowPass > 0.5 ? -uLightFwd : uEye - aPos)))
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
  REG2_CLIP_FIX
  vWorld = aPos;
  vNrm = normalize(aNrm);
  vUv = aUv;
  vShade = aShade;
}
