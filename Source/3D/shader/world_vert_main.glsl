#ifndef REG2_CLIP_FIX
#define REG2_CLIP_FIX
#endif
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
  REG2_CLIP_FIX
  vWorld = aPos;
  vNrm = aNrm;
  vUv = aUv;
  vShade = aShade;
}
