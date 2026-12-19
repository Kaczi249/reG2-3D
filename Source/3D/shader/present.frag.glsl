in vec2 vUv;
uniform sampler2D uImage;
out vec4 oColour;
void main()
{
  oColour = texture(uImage, vUv);
}
