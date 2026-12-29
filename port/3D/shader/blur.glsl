// Turn 1004: the gather's blur — the mean over the 4x4 tile its noise repeats in, so the pattern cancels exactly, but
// only over pixels of the same surface (by depth, with the surface's own slope allowed for).
#ifndef REG2_VK_UNIFORMS
uniform vec4 uBlurSize; // xy the full picture's texel, zw the gather's own
uniform vec2 uBlurNearFar;
#endif
float BlurDepth(vec2 uv)
{
#ifdef REG2_HALF_INPUT
  return textureLod(uHalfDepth, uv, 0.0).r;
#else
  float z = textureLod(uDepth, clamp(uv + 0.5 * uBlurSize.xy, vec2(0.0), vec2(1.0)), 0.0).r * 2.0 - 1.0;
  return 2.0 * uBlurNearFar.x * uBlurNearFar.y /
         max(uBlurNearFar.y + uBlurNearFar.x - z * (uBlurNearFar.y - uBlurNearFar.x), 1e-4);
#endif
}
void Blur(vec2 uv, out vec4 oSurface, out vec4 oAir)
{
  vec2 t = uBlurSize.zw;
  float z = BlurDepth(uv);
  float slope = min(abs(BlurDepth(uv + vec2(t.x, 0.0)) - z), abs(BlurDepth(uv - vec2(t.x, 0.0)) - z)) +
                min(abs(BlurDepth(uv + vec2(0.0, t.y)) - z), abs(BlurDepth(uv - vec2(0.0, t.y)) - z));
  float inv = 1.0 / (0.015 * z + 3.0 * slope);
  vec4 surface = vec4(0.0), air = vec4(0.0);
  float sum = 0.0;
  for (int y = -2; y < 2; y++)
  {
    for (int x = -2; x < 2; x++)
    {
      vec2 p = uv + vec2(float(x), float(y)) * t;
      float w = max(1.0 - abs(BlurDepth(p) - z) * inv, 0.001);
      surface += textureLod(uGatherSurface, p, 0.0) * w;
      air += textureLod(uGatherAirTex, p, 0.0) * w;
      sum += w;
    }
  }
  oSurface = surface / sum;
  oAir = air / sum;
}
