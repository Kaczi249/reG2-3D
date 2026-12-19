#version 450
// The post pass's vertex stage in Vulkan (V4 of docs-3d/VULKAN-3D.md): a full-screen triangle from gl_VertexID,
// the GL path's own present vertex (shader/present.vert.glsl) without the Y flip — the colour image is sampled
// with Vulkan's top-down uv, so the same uv the fragment is given addresses the same picture row.
layout(location = 0) out vec2 vUv;
void main()
{
    float x = (gl_VertexIndex == 1) ? 3.0 : -1.0;
    float y = (gl_VertexIndex == 2) ? 3.0 : -1.0;
    vUv = (vec2(x, y) + 1.0) * 0.5;
    gl_Position = vec4(x, y, 0.0, 1.0);
}
