in vec3 aPos;
in vec3 aNrm;
in vec2 aUv;
out vec2 vUv;
uniform float uShadowPass;
CAMERA_GLSL
LIGHT_GLSL
void main()
{
// 2 is the lamp's perspective pass, 1 the sun's orthographic one.
  gl_Position = uShadowPass > 1.5 ? ProjectLamp(aPos) : ProjectLight(aPos);
  if (FaceHidden(aNrm, uShadowPass > 1.5 ? uLampPos - aPos : -uLightFwd)) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); }
  vUv = aUv;
}
