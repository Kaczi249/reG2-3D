// One particle's texel (turn 1167). The picture (tools/effects/make_particles.py) holds heat, light from above and
// thickness, so that one lump is a ball of fire while it is hot and lit smoke once it has cooled. Multiplied by its cover
// already (ONE, ONE_MINUS_SRC_ALPHA): what glows and what covers go into one sorted draw.
//   vTint  the light on it times its own colour, by a half; a: how thick
//   vFire  x heat by a half, y brightness by an eighth, z over how many cells it fades at a surface, w what glows without covering
#ifndef REG2_VK_UNIFORMS
in vec2 vTex;
in vec4 vTint;
in vec4 vFire;
in vec4 vFog;
uniform sampler2D uSheet;
uniform sampler2D uSceneDepth;
uniform float uSoftFx;
uniform vec2 uNearFar;
uniform vec2 uScreenSize;
uniform float uHdr;
out vec4 oColour;
#define REG2_OUT_COLOUR(v) oColour = (v)
#else
layout(location = 0) in vec2 vTex;
layout(location = 1) in vec4 vTint;
layout(location = 2) in vec4 vFire;
layout(location = 3) in vec4 vFog;
layout(location = 0) out vec4 oColour;
layout(location = 1) out vec4 oSceneDepth;
#ifdef REG2_PATH
layout(location = 2) out vec4 oPathArt;
layout(location = 3) out vec4 oPathN;
#define REG2_OUT_COLOUR(v) do { oColour = (v); oSceneDepth = vec4(gl_FragCoord.z, 0.0, 0.0, 0.0); oPathArt = oPathN = vec4(0.0, 0.0, 0.0, oColour.a); } while (false)
#else
#define REG2_OUT_COLOUR(v) do { oColour = (v); oSceneDepth = vec4(gl_FragCoord.z, 0.0, 0.0, 0.0); } while (false)
#endif
#endif
float ViewDepth(float d)
{
  float z = d * 2.0 - 1.0;
  return 2.0 * uNearFar.x * uNearFar.y / max(uNearFar.y + uNearFar.x - z * (uNearFar.y - uNearFar.x), 1e-4);
}
void main()
{
  vec4 t = texture(uSheet, vTex);
  float a = t.a * vTint.a;
  if (a < 0.003) { discard; }
  if (uSoftFx > 0.001 && vFire.z > 0.0)
  {
    float scene = ViewDepth(texture(uSceneDepth, gl_FragCoord.xy / max(uScreenSize, vec2(1.0))).r);
    a *= clamp((scene - ViewDepth(gl_FragCoord.z)) / vFire.z, 0.0, 1.0);
  }
  // Black, dark red, orange, yellow, nearly white.
  float h = t.r * vFire.x * 2.0;
  // What is flame alone (w near 1) is not there where it is cold.
  a *= mix(1.0, smoothstep(0.0, 0.30, h), smoothstep(0.60, 0.75, vFire.w));
  vec3 fire = vec3(smoothstep(0.0, 0.40, h), 0.80 * smoothstep(0.06, 0.95, h), 0.42 * smoothstep(0.50, 1.10, h)) * vFire.y * 8.0;
  vec3 rgb = vTint.rgb * 2.0 * t.g * (1.0 - min(h, 1.0)) + fire;
  rgb = mix(rgb, vFog.rgb, vFog.a);
  rgb = clamp(rgb, 0.0, uHdr > 0.5 ? 8.0 : 1.0);
  REG2_OUT_COLOUR(vec4(rgb * a, a * (1.0 - vFire.w * min(h * 1.6, 1.0))));
}
