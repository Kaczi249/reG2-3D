// The sky's full screen triangle (kSkyVS in pass3d.cpp before turn 281), shared by the GL sky program and the
// Vulkan sky pipeline (vulkan3d/sky.vert.glsl). The vertex index is spelled per API (REG2_VERTEX_INDEX: gl_VertexID
// on GL, gl_VertexIndex on Vulkan) and the clip Y flip is Vulkan's (REG2_CLIP_Y_FLIP: empty on GL).
#ifndef REG2_VERTEX_INDEX
#define REG2_VERTEX_INDEX gl_VertexID
#endif
#ifndef REG2_CLIP_Y_FLIP
#define REG2_CLIP_Y_FLIP
#endif
#ifndef REG2_VK_UNIFORMS
out vec2 vUv;
#endif
void main()
{
  vec2 p = vec2((REG2_VERTEX_INDEX == 1) ? 3.0 : -1.0, (REG2_VERTEX_INDEX == 2) ? 3.0 : -1.0);
  vUv = (p + 1.0) * 0.5;
  gl_Position = vec4(p, 0.0, 1.0);
  REG2_CLIP_Y_FLIP
}
