in vec2 vUv;
uniform sampler2D uTile;
uniform float uAlphaTest;
out vec4 oColour;
void main()
{
// A tile the game draws as a cut-out (fence, railing, scaffolding) must not cast the shadow of a solid block.
  if (uAlphaTest > 0.5 && texture(uTile, vUv).a < 0.5) { discard; }
  oColour = vec4(1.0);
}
