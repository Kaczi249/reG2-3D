// The lamp's perspective projection: the same light the fragment stage shadows from, rendered as a depth map
// along its own direction (a street lamp looks down, a headlight along its beam).
#ifndef REG2_VK_UNIFORMS
uniform float uLampPass;
uniform vec3 uLampPos;
uniform vec3 uLampRight;
uniform vec3 uLampUp;
uniform vec3 uLampFwd;
uniform float uLampTan;
uniform vec2 uLampNearFar;
// A real perspective projection (w = z) instead of clamping the depth: a wall that rises past the lamp has half
// its quad behind it, and a clamped w = 1 vertex there drew a depth triangle across the whole map — the street
// under the lamp went black. With w = z the GPU's own clipping drops exactly what is behind the light.
#endif
vec4 ProjectLamp(vec3 world)
{
  vec3 rel = world - uLampPos;
  float x = dot(rel, uLampRight);
  float y = dot(rel, uLampUp);
  float z = dot(rel, uLampFwd);
  float ndc = (z - uLampNearFar.x) / max(uLampNearFar.y - uLampNearFar.x, 1e-4) * 2.0 - 1.0;
  return vec4(x / uLampTan, y / uLampTan, ndc * z, z);
}
#ifndef REG2_VK_UNIFORMS
uniform vec3 uLightRight;
uniform vec3 uLightUp;
uniform vec3 uLightFwd;
uniform vec2 uLightDepth;
uniform float uLightExtent;
uniform vec3 uLightCentre;
#endif
vec4 ProjectLight(vec3 world)
{
  vec3 rel = world - uLightCentre;
  float x = dot(rel, uLightRight) / uLightExtent;
  float y = dot(rel, uLightUp) / uLightExtent;
  float z = (dot(rel, uLightFwd) - uLightDepth.x) / (uLightDepth.y - uLightDepth.x);
  return vec4(x, y, z * 2.0 - 1.0, 1.0);
}
// One of two faces back to back (its normal is 2 long: DedupeCapturedFrom), seen from the other one's side.
bool FaceHidden(vec3 normal, vec3 toViewer)
{
  return dot(normal, normal) > 2.0 && dot(normal, toViewer) < 0.0;
}
