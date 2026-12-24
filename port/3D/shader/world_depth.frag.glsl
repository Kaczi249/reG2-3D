in vec2 vUv;
uniform sampler2D uTile;
uniform float uAlphaTest;
out vec4 oColour;
void main()
{
// A tile the game draws as a cut-out (fence, railing, scaffolding) must not cast the shadow of a solid block.
// Turn 543: cut-out tiles are uploaded with PortTileRelief's border (turn 562: 8 texels, 80x80), so the alpha
// test samples the padded interior (water tiles are never cut-outs).
  if (uAlphaTest > 0.5 && texture(uTile, (vUv * 64.0 + 8.0) / 80.0).a < 0.5) { discard; }
  oColour = vec4(1.0);
}
