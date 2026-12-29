in vec3 aPos;
in vec3 aNrm;
in vec2 aUv;
out vec2 vUv;
// Turn 1089: the picture's own depth is drawn first with this program (0), and has to be the full program's to the bit.
invariant gl_Position;
uniform float uShadowPass;
CAMERA_GLSL
LIGHT_GLSL
void main()
{
// 2 is the lamp's perspective pass, 1 the sun's orthographic one, 0 the view.
  vec3 dir;
  gl_Position = uShadowPass > 1.5 ? ProjectLamp(aPos) : (uShadowPass > 0.5 ? ProjectLight(aPos) : ProjectWorld(aPos, dir));
  if (FaceHidden(aNrm, uShadowPass > 1.5 ? uLampPos - aPos : (uShadowPass > 0.5 ? -uLightFwd : uEye - aPos)))
  {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
  }
  // A roof's lid seen from below is no surface in the view (world_frag_main.glsl drops it).
  if (uShadowPass < 0.5 && abs(normalize(aNrm).z) > 0.999 && aNrm.z * (uEye.z - aPos.z) < 0.0)
  {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
  }
  vUv = aUv;
}
