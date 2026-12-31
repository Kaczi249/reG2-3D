// The post pass's frame block (V4 of docs-3d/VULKAN-3D.md): the values the GL post program is handed as uniforms
// (pass3d.cpp GetPostFrameValues), in 16 std140 rows. The colour and depth images are bindings 0 and 1 of the
// post set; the names are macros over the block so shader/post.frag.glsl compiles unchanged.
layout(set = 0, binding = 2, std140) uniform PostFrame
{
    vec4 mTexelNearFar;    // xy texel, z near, w far
    vec4 mFocusDofRays;    // x focus, y dof, z rays, w unused (the old lens flare, removed in turn 901)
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
    vec4 mCloudSun;        // turn 896: x how much of the sun the cloud deck leaves visible (uSunCloud); turn 921: y how many heat sources follow (uHeatCount), z the heat shown as a ramp (uHeatDebug); w the picture is resolved (uResolved)
    vec4 mHeat[8];         // turn 921: the 3D views' heat shimmer sources (uHeat[]): xyz world cell, w level 0..1
    vec4 mGather;          // turn 1004: x whether the light gather ran, yz the size of its pictures, w unused
    vec4 mWave[8];         // turn 1145: the blasts' shock waves, two rows each: xyz middle, w radius; x strength (0 none), y thickness
} pf;

#define uTexel (pf.mTexelNearFar.xy)
#define uNear (pf.mTexelNearFar.z)
#define uFar (pf.mTexelNearFar.w)
#define uFocus (pf.mFocusDofRays.x)
#define uDof (pf.mFocusDofRays.y)
#define uRays (pf.mFocusDofRays.z)
// Turn 901: w (the old sun lens flare) is unused.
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
// Turn 896: the cloud deck (the sun's god rays go behind a cloud with the disc).
#define uSunCloud (pf.mCloudSun.x)
// Turn 921: the 3D views' heat shimmer over the fires (post.frag.glsl PostHeatOffset).
#define uHeatCount (int(pf.mCloudSun.y + 0.5))
#define uHeat (pf.mHeat)
#define uHeatDebug (pf.mCloudSun.z)
#define uWave (pf.mWave)
#define uResolved (pf.mCloudSun.w)
#define uHdrPost (pf.mGather.w)
#define uGatherOn (pf.mGather.x)
#define uGatherDim (pf.mGather.yz)
