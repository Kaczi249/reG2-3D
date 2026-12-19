in vec2 vUv;
uniform sampler2D uTex;
out vec4 oColour;
void main()
{
  // The sprite's own silhouette: transparent texels (a fence's gaps, a grating, a tree's crown) cast nothing.
  if (textureLod(uTex, vUv, 0.0).a < 0.5) { discard; }
  oColour = vec4(1.0);
}
