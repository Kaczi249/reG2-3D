// All particle effects in one draw call (turn 1167, port/3D/particles3d.cpp): the corners come worked out for the camera.
#ifndef REG2_VK_UNIFORMS
in vec3 aAt;
in vec2 aTex;
in vec4 aTint;
in vec4 aFire;
out vec2 vTex;
out vec4 vTint;
out vec4 vFire;
out vec4 vFog;
uniform vec3 uSkyColour;
uniform float uFogDensity;
uniform float uFogFar;
CAMERA_GLSL
#else
layout(location = 0) in vec3 aAt;
layout(location = 1) in vec2 aTex;
layout(location = 2) in vec4 aTint;
layout(location = 3) in vec4 aFire;
layout(location = 0) out vec2 vTex;
layout(location = 1) out vec4 vTint;
layout(location = 2) out vec4 vFire;
layout(location = 3) out vec4 vFog;
#include "shader/camera.glsl"
#endif
void main()
{
  vec3 dir;
  gl_Position = ProjectWorld(aAt, dir);
  vTex = aTex;
  vTint = aTint;
  vFire = aFire;
  // The fog of SceneFog's cheap form, once a corner.
  float away = distance(aAt, uEye);
  float cover = 1.0 - exp(-max(uFogDensity * max(away - 6.0, 0.0), 0.0));
#ifndef REG2_VK_UNIFORMS
  if (uFogFar > 0.0) { cover = max(cover, smoothstep(uFogFar * 0.80, uFogFar, away)); }
#endif
  vFog = vec4(uSkyColour, cover);
#ifdef REG2_VK_UNIFORMS
  gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
  gl_Position.y = -gl_Position.y;
#endif
}
