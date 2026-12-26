in vec2 vUv;
uniform sampler2D uImage;
// Turn 773: the unsharp mask of the upscale. uTexel is the target's texel size (0 = plain blit) and uSharpen its
// strength: the 3D target is often smaller than the frame on a phone and a bilinear stretch of it reads soft.
uniform vec2 uTexel;
uniform float uSharpen;
// Turn 962: the view change's veil and defocus (shader/veil.glsl, prepended to this source by pass3d.cpp). It is
// applied here, over the 3D picture this draw puts into the game's frame — under the HUD the game draws next — so
// the HUD stays sharp (it used to run in the renderer's final present, over the HUD as well).
out vec4 oColour;
void main()
{
  vec4 colour = texture(uImage, vUv);
  if (uSharpen > 0.0 && uTexel.x > 0.0)
  {
    vec3 blur = texture(uImage, vUv + vec2(uTexel.x, 0.0)).rgb + texture(uImage, vUv - vec2(uTexel.x, 0.0)).rgb +
                texture(uImage, vUv + vec2(0.0, uTexel.y)).rgb + texture(uImage, vUv - vec2(0.0, uTexel.y)).rgb;
    colour.rgb = clamp(colour.rgb + (colour.rgb - blur * 0.25) * uSharpen, 0.0, 1.0);
  }
  colour.rgb = Veil(colour.rgb, uImage, vUv);
  oColour = colour;
}
