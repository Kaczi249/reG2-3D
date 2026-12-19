out vec2 vUv;
uniform float uFlipY;
void main()
{
  vec2 p = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
  vUv = (p + 1.0) * 0.5;
  gl_Position = vec4(p.x, p.y * uFlipY, 0.0, 1.0);
}
