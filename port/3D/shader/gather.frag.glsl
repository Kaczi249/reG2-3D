in vec2 vUv;
uniform sampler2D uImage;
uniform sampler2D uDepth;
layout(location = 0) out vec4 oSurface;
layout(location = 1) out vec4 oAir;
void main() { Gather(vUv, ivec2(gl_FragCoord.xy), oSurface, oAir); }
