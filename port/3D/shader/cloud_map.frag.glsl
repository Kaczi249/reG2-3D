// Turn 1089: the clouds' shadow on the ground as a picture (core.glsl, SceneCloudShadow): the plane z = 0, each point
// standing for the whole sunbeam through it. The includer supplies the core.
in vec2 vUv;
uniform highp vec4 uCloudArea; // xy the middle, z the width in cells
out vec4 oColour;
void main()
{
  vec2 ground = uCloudArea.xy + (vUv - 0.5) * uCloudArea.z;
  oColour = vec4(SceneCloudShadowField(vec3(ground, 0.0), uSunDir, uCloudTime));
}
