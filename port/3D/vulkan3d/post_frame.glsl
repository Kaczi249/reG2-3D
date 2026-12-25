// The post pass's frame block (V4 of docs-3d/VULKAN-3D.md): the values the GL post program is handed as uniforms
// (pass3d.cpp GetPostFrameValues), in std140 rows. The colour and depth images are bindings 0 and 1 of the
// post set; the names are macros over the block so shader/post.frag.glsl compiles unchanged.
layout(set = 0, binding = 2, std140) uniform PostFrame
{
    vec4 mTexelNearFar;    // xy texel, z near, w far
    vec4 mFocusDofRays;    // x focus, y dof, z rays, w flare
    vec4 mSunUvFront;      // xy sun uv, z sun front, w time
    vec4 mSunColourBlur;   // xyz sun colour, w motion blur strength
    vec4 mEye;             // xyz eye
    vec4 mRight;           // xyz right
    vec4 mUp;              // xyz up
    vec4 mFwd;             // xyz forward
    vec4 mTan;             // xy tan(half fov) x = tanX (aspect times tanY), y = tanY
    vec4 mPrevEye;         // xyz previous eye
    vec4 mPrevRight;       // xyz previous right
    vec4 mPrevUp;          // xyz previous up
    vec4 mPrevFwd;         // xyz previous forward
    vec4 mPrevTan;         // xy previous tanX, tanY
    vec4 mBloomFxaa;       // x bloom strength (GL) / global illumination strength (Vulkan, turn 682; 0 off), y FXAA on (turn 586), z night weight (turn 682), w highlight roll-off (turn 753)
    vec4 mCloudSunFlare;   // turn 896: x cloud cover, y cloud clock, z how much of the sun the deck leaves (uSunCloud), w light-source lens flare strength
    vec4 mLightA[6];       // turn 896: the flare lights — xy screen uv, z view depth (cells), w strength
    vec4 mLightB[6];       // turn 896: the flare lights — rgb colour, a halo radius (screen heights)
} pf;

#define uTexel (pf.mTexelNearFar.xy)
#define uNear (pf.mTexelNearFar.z)
#define uFar (pf.mTexelNearFar.w)
#define uFocus (pf.mFocusDofRays.x)
#define uDof (pf.mFocusDofRays.y)
#define uRays (pf.mFocusDofRays.z)
#define uFlare (pf.mFocusDofRays.w)
#define uSunUv (pf.mSunUvFront.xy)
#define uSunFront (pf.mSunUvFront.z)
#define uTime (pf.mSunUvFront.w)
#define uSunColour (pf.mSunColourBlur.xyz)
#define uBlur (pf.mSunColourBlur.w)
#define uEye (pf.mEye.xyz)
#define uRight (pf.mRight.xyz)
#define uUp (pf.mUp.xyz)
#define uFwd (pf.mFwd.xyz)
#define uTan (pf.mTan.xy)
#define uPrevEye (pf.mPrevEye.xyz)
#define uPrevRight (pf.mPrevRight.xyz)
#define uPrevUp (pf.mPrevUp.xyz)
#define uPrevFwd (pf.mPrevFwd.xyz)
#define uPrevTan (pf.mPrevTan.xy)
#define uBloom (pf.mBloomFxaa.x)
// Turn 682: the Vulkan post pass runs the global illumination in the bloom's place: the same value is its strength.
#define uGi (pf.mBloomFxaa.x)
#define uFxaa (pf.mBloomFxaa.y)
#define uGiNight (pf.mBloomFxaa.z)
// Turn 760: the highlight roll-off over the finished picture (post.frag.glsl).
#define uTone (pf.mBloomFxaa.w)
// Turn 896: the cloud deck (the sun's glare and god rays go behind a cloud), the lens flare of the frame's lights.
#define uClouds (pf.mCloudSunFlare.x)
#define uCloudTime (pf.mCloudSunFlare.y)
#define uSunCloud (pf.mCloudSunFlare.z)
#define uLightFlare (pf.mCloudSunFlare.w)
#define REG2_POST_LIGHTS 6
#define uLightA (pf.mLightA)
#define uLightB (pf.mLightB)
