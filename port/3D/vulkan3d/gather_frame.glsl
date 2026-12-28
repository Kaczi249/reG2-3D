// The gather's parameter rows (pass3d.cpp GatherValues), the same four vec4 the OpenGL pass takes as uniforms.
layout(push_constant) uniform GatherRows
{
    vec4 mMix;
    vec4 mAir;
    vec4 mSize;
    vec4 mSun;
} gr;
#define uGatherMix (gr.mMix)
#define uGatherAir (gr.mAir)
#define uGatherSize (gr.mSize)
#define uGatherSun (gr.mSun)
#define uBlurSize (gr.mSize)
