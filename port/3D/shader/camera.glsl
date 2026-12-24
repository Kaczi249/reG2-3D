#ifndef REG2_VK_UNIFORMS
uniform vec3 uEye;
uniform vec3 uRight;
uniform vec3 uUp;
uniform vec3 uFwd;
uniform float uTanHalf;
uniform float uAspect;
uniform vec2 uNearFar;
// The planar-reflection pass clips everything below the water plane so the water surface and everything under it
// cannot appear in its own mirror. Off (0) in every ordinary pass.
uniform float uReflectionClipOn;
uniform float uReflectionClipZ;
#endif
vec4 ProjectWorld(vec3 world, out vec3 viewDir)
{
  vec3 rel = world - uEye;
  vec3 view = vec3(dot(rel, uRight), dot(rel, uUp), dot(rel, uFwd));
  viewDir = normalize(rel);
// The clip w is the true view depth, not clamped to the near plane: clamping gave geometry behind the eye a
// positive w, so a wall right beside the camera was projected across the screen instead of being clipped by the
// near plane. The projection itself is unchanged for view.z > near (clip.xy stay unmultiplied, w = view.z).
  float z = view.z;
  float scale = 1.0 / (uTanHalf * uAspect);
  return vec4(view.x * scale, view.y / uTanHalf, (z * (uNearFar.x + uNearFar.y) - 2.0 * uNearFar.x * uNearFar.y)
              / (uNearFar.y - uNearFar.x), z);
}
