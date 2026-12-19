in vec3 aPos;
in vec2 aUv;
out vec2 vUv;
uniform float uShadowPass;
CAMERA_GLSL
LIGHT_GLSL
void main()
{
// 2 is the lamp's perspective pass, 1 the sun's orthographic one.
  gl_Position = uShadowPass > 1.5 ? ProjectLamp(aPos) : ProjectLight(aPos);
  vUv = aUv;
}
