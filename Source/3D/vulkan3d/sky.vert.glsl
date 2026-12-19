#version 450
// One full screen triangle: the same mapping the GL sky vertex shader builds (kSkyVS in pass3d.cpp), with the one
// difference Vulkan needs — the Y of the clip position is negated.
//
// Vulkan's framebuffer origin is the top-left corner, so clip-space +Y is the *bottom* of the picture (GL: the top).
// The port's camera maths (kCameraGlsl, ProjWorld and the world's own matrices) is the GL one, y up, and it stays
// that way: every Vulkan shader in this folder flips the clip Y at the very end, which makes the rendered picture
// the GL picture row for row — vUv keeps its GL meaning (y = 1 at the top), and a readback comes out top-down.
layout(location = 0) out vec2 vUv;
void main()
{
    vec2 p = vec2((gl_VertexIndex == 1) ? 3.0 : -1.0, (gl_VertexIndex == 2) ? 3.0 : -1.0);
    vUv = (p + 1.0) * 0.5;
    gl_Position = vec4(p.x, -p.y, 0.0, 1.0);
}
