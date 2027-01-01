#version 450
// The headset's picture behind the open menu (EyeBlur in vk3d_eye_blur.inl): one step down to half the size or up to twice it.
// Each step weighs its neighbours smoothly (the "dual Kawase" filter); halving and enlarging alone left squares in the picture.
// BlurProgram in vr/xr_session.cpp is the same for OpenGL.
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 0, binding = 0) uniform sampler2D uFrom;
layout(set = 0, binding = 1, rgba16f) uniform writeonly image2D oTo;
layout(push_constant) uniform Step { vec4 uTexel; ivec4 uTo; }; // the source's texel; the size drawn to and 1 on the way up
vec4 At(vec2 uv, float x, float y) { return textureLod(uFrom, uv + vec2(x, y) * uTexel.xy, 0.0); }
void main()
{
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);
    if (px.x >= uTo.x || px.y >= uTo.y) { return; }
    vec2 uv = (vec2(px) + 0.5) / vec2(uTo.xy);
    vec4 sum;
    if (uTo.z == 0)
    {
        sum = At(uv, 0.0, 0.0) * 4.0 + At(uv, -1.0, -1.0) + At(uv, 1.0, -1.0) + At(uv, -1.0, 1.0) + At(uv, 1.0, 1.0);
        sum /= 8.0;
    }
    else
    {
        sum = At(uv, -1.0, 0.0) + At(uv, 1.0, 0.0) + At(uv, 0.0, -1.0) + At(uv, 0.0, 1.0);
        sum += 2.0 * (At(uv, -0.5, -0.5) + At(uv, 0.5, -0.5) + At(uv, -0.5, 0.5) + At(uv, 0.5, 0.5));
        sum /= 12.0;
    }
    imageStore(oTo, px, sum);
}
