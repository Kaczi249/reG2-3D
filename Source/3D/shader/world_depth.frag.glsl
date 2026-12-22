in vec2 vUv;
uniform sampler2D uTile;
uniform float uAlphaTest;
out vec4 oColour;
void main()
{
// A tile the game draws as a cut-out (fence, railing, scaffolding) must not cast the shadow of a solid block.
// Turn 543: cut-out tiles are uploaded with PortTileRelief's 4-texel border (72x72), so the alpha test samples the
// padded interior (water tiles are never cut-outs).
  if (uAlphaTest > 0.5 && texture(uTile, (vUv * 64.0 + 4.0) / 72.0).a < 0.5) { discard; }
  oColour = vec4(1.0);
}
