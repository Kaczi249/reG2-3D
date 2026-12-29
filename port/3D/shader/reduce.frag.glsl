// Turn 1089: the half-size copy the light gather reads its neighbourhood from: the picture, four texels to one, and the
// distance along the view of one of the four (the one the gather stands on, gather.glsl).
uniform sampler2D uImage;
uniform highp sampler2D uDepth;
uniform vec4 uReduce; // xy the full picture's texel, zw the near and the far plane
in vec2 vUv;
layout(location = 0) out vec4 oImage;
layout(location = 1) out highp vec4 oDepth;
void main()
{
  oImage = vec4(textureLod(uImage, vUv, 0.0).rgb, 1.0);
  float z = textureLod(uDepth, vUv + 0.5 * uReduce.xy, 0.0).r * 2.0 - 1.0;
  oDepth = vec4(2.0 * uReduce.z * uReduce.w / max(uReduce.w + uReduce.z - z * (uReduce.w - uReduce.z), 1e-4));
}
