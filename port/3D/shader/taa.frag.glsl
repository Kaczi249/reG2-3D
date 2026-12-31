// OpenGL's side of taa.glsl, which pass3d.cpp puts between these declarations and main().
in vec2 vUv;
uniform highp sampler2D uTaaColour;
uniform highp sampler2D uTaaDepth;
uniform highp sampler2D uTaaHistory;
uniform highp vec4 uTaa[REG2_TAA_ROWS];
out vec4 oColour;
void main()
{
  oColour = TaaResolve(vUv);
}
