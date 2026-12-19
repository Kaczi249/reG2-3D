in vec2 vUv;
in vec3 vWorld;
uniform float uReflectionClipOn;
uniform float uReflectionClipZ;
uniform sampler2D uSheet;
uniform float uShadowPass;
uniform float uEmissive;
uniform float uDamage;
uniform float uLampBroken;
uniform vec4 uSpriteTint;
uniform float uSpriteSoft;
out vec4 oColour;
LIGHTING_GLSL
void main()
{
  {
    vec3 gn = cross(dFdx(vWorld), dFdy(vWorld));
    gFacetNormal = dot(gn, gn) > 1e-24 ? normalize(gn) : vec3(0.0, 0.0, 1.0);
  }
  if (uShadowPass > 0.5)
  {
    // The same cut-out the visible pass uses: a sprite shadow is the sprite's own silhouette, not the rectangle
    // of its quad — a lamp post, a bin or a pick-up otherwise threw a solid box across the pavement.
    if (texture(uSheet, vUv).a < 0.4) { discard; }
    oColour = vec4(1.0);
    return;
  }
  if (uReflectionClipOn > 0.5 && vWorld.z < uReflectionClipZ) { discard; }
  vec4 texel = texture(uSheet, vUv);
  // The port's own soft effect quads: a smooth alpha ramp tinted by the quad's colour (additive and unlit for
  // fire/sparks/water, lit like the world for smoke) instead of the game sprite's hard cut-out.
  if (uSpriteSoft > 0.5)
  {
    float a = texel.a * uSpriteTint.a;
    if (a < 0.004) { discard; }
    vec3 rgb = texel.rgb * uSpriteTint.rgb;
    if (uEmissive > 0.5) { oColour = vec4(rgb, a); return; }
    vec3 lit = Shade(rgb, vec3(0.0, 0.0, 1.0), vWorld, vec3(0.02), 24.0, 1.0);
    oColour = vec4(clamp(FogAndFade(lit, vWorld), 0.0, 1.0), a);
    return;
  }
  if (texel.a < 0.4) { discard; }
  // A flame additive, unlit and un-fogged: its own art is already the fire's colour, and adding it over the
  // frames behind it is what joins the particles into one stream instead of dark cut-out cards.
  if (uEmissive > 0.5)
  {
    oColour = vec4(clamp(texel.rgb * 0.55, 0.0, 1.0), 1.0);
    return;
  }
  // The art as it is, lit the way the tile underneath it is (Shade): a sprite stand-in belongs to the same
  // picture as the ground it stands on, without any grade of its own.
  vec3 lit = Shade(texel.rgb, vec3(0.0, 0.0, 1.0), vWorld, vec3(0.02), 24.0, 1.0);
  oColour = vec4(clamp(FogAndFade(lit, vWorld), 0.0, 1.0), 1.0);
}
