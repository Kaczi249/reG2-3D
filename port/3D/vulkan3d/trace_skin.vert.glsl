#version 450
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
// Turn 1011: PATH TRACING - a walking body or a dented car as the rays are to meet it. The model pass's own vertex stage
// (shader/models.vert.glsl) bends it, one point a vertex, and what it finds goes into a buffer; nothing is drawn.
#define REG2_VK_UNIFORMS 1
#include "vulkan3d/world_frame.glsl"
#include "vulkan3d/model_frame.glsl"
layout(buffer_reference, std430, buffer_reference_align = 4) writeonly buffer Floats { float f[]; };
layout(push_constant) uniform SkinRows { uvec2 mTo; uint mFirst; } sk;
#define main ModelMain
#include "shader/models.vert.glsl"
#undef main
void main()
{
    ModelMain();
    Floats to = Floats(sk.mTo);
    uint at = (sk.mFirst + uint(gl_VertexIndex)) * 3u;
    to.f[at] = vWorld.x;
    to.f[at + 1u] = vWorld.y;
    to.f[at + 2u] = vWorld.z;
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    gl_PointSize = 1.0;
}
