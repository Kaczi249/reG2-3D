in vec3 aPos;
in vec2 aUv;
out vec2 vUv;
LIGHT_GLSL
void main()
{
  vUv = aUv;
  gl_Position = uLampPass > 0.5 ? ProjectLamp(aPos) : ProjectLight(aPos);
}
