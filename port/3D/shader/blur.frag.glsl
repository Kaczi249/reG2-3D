in vec2 vUv;
layout(location = 0) out vec4 oSurface;
layout(location = 1) out vec4 oAir;
void main() { Blur(vUv, oSurface, oAir); }
