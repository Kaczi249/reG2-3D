// The world pass's frame block (V1 of docs-3d/VULKAN-3D.md): one std140 uniform buffer with every per-frame value
// the shared GLSL reads. The GL path declares the same names as plain uniforms (port/3D/shader/*.glsl, the
// declarations wrapped in #ifndef REG2_VK_UNIFORMS); here the names are macros over the block's rows, so the shared
// functions compile unchanged. The rows are filled by GetWorldFrameValues in pass3d.cpp. The members carry an `m`
// prefix so no macro name can collide with a member.
layout(set = 0, binding = 0, std140) uniform WorldFrame
{
    vec4 mEyeNearFar;            // xyz eye, w near plane
    vec4 mRightTanHalf;          // xyz camera right, w tan(half vertical fov)
    vec4 mUpAspect;              // xyz camera up, w aspect
    vec4 mFwdFar;                // xyz camera forward, w far plane
    vec4 mSunDirStrength;        // xyz sun direction, w sun strength
    vec4 mSunColourShade;        // xyz sun colour, w shadeLo
    vec4 mAmbientNight;          // xyz ambient light, w night weight
    vec4 mSkyFog;                // xyz sky colour, w fog density
    vec4 mModernSoftCloud;       // x modern, y shadowSoft, z cloud clock, w cloud cover
    vec4 mLightRightExtent;      // xyz sun light right, w light extent
    vec4 mLightUpTexel;          // xyz sun light up, w sun shadow texel
    vec4 mLightFwdPad;           // xyz sun light forward, w the sky's top colour, red (uSkyTop)
    vec4 mLightCentreNearExtent; // xyz sun light centre, w near cascade extent
    vec4 mLightDepthNearDepth;   // xy sun depth range, zw near cascade depth range
    vec4 mNearFlags;             // x near shadow texel, y reflection clip on, z clip z, w reflection on
    vec4 mLampPosPass;           // xyz lamp position, w lamp pass flag
    vec4 mLampRightPad;          // xyz lamp right, w the sky's top colour, green
    vec4 mLampUpPad;             // xyz lamp up, w the sky's top colour, blue
    vec4 mLampFwdShadow;         // xyz lamp forward, w lamp shadow texel
    vec4 mLampNearFarTan;        // x lamp near, y lamp far, z lamp tan, w the half-float picture is on (uHdr)
    vec4 mScreenTime;            // xy screen size, z water time, w wetness (uWet)
    vec4 mFlatColourPad;         // xyz flat colour, w the mirror plane's height (uMirrorZ, turn 597)
    vec4 mCutViewFlags;          // x cut view, y pos view, z shadow view, w lamp shadow view
    vec4 mAoGridStrength;        // xyz AO volume grid, w AO strength (0 = no AO)
    vec4 mFaceShadeA;            // the game's face-shade groups 0..3 (-x, +x, +y, -y)
    vec4 mFaceShadeB;            // groups 4..7 (lid, diag up-right, slope south, slope east)
    vec4 mAmbientHemiSky;        // xyz global ambient sky colour, w the hemisphere weight (0 by day, 1 at night)
    vec4 mAmbientGroundPad;      // xyz global ambient ground bounce, w how hard it rains (uRain)
    vec4 mLightFarRight;         // xyz the sun's basis the far map was drawn with (turn 1083)
    vec4 mLightFarUp;
    vec4 mLightFarFwd;
    vec4 mCloudMap;              // the clouds' shadow map (turn 1089): xy its middle, z 1 / its width in cells, w on
} wf;

#define uEye (wf.mEyeNearFar.xyz)
#define uNearFar (vec2(wf.mEyeNearFar.w, wf.mFwdFar.w))
#define uRight (wf.mRightTanHalf.xyz)
#define uTanHalf (wf.mRightTanHalf.w)
#define uUp (wf.mUpAspect.xyz)
#define uAspect (wf.mUpAspect.w)
#define uFwd (wf.mFwdFar.xyz)
#define uSunDir (wf.mSunDirStrength.xyz)
#define uSunStrength (wf.mSunDirStrength.w)
#define uSunColour (wf.mSunColourShade.xyz)
#define uShadeLo (wf.mSunColourShade.w)
#define uAmbientLight (wf.mAmbientNight.xyz)
#define uAmbientSky (wf.mAmbientHemiSky.xyz)
#define uAmbientHemi (wf.mAmbientHemiSky.w)
#define uAmbientGround (wf.mAmbientGroundPad.xyz)
#define uNight (wf.mAmbientNight.w)
#define uSkyColour (wf.mSkyFog.xyz)
#define uSkyTop (vec3(wf.mLightFwdPad.w, wf.mLampRightPad.w, wf.mLampUpPad.w))
#define uFogDensity (wf.mSkyFog.w)
#define uModern (wf.mModernSoftCloud.x)
#define uShadowSoft (wf.mModernSoftCloud.y)
#define uCloudTime (wf.mModernSoftCloud.z)
#define uCloudCover (wf.mModernSoftCloud.w)
#define uCloudMapAt (wf.mCloudMap)
#define uLightRight (wf.mLightRightExtent.xyz)
#define uLightExtent (wf.mLightRightExtent.w)
#define uLightUp (wf.mLightUpTexel.xyz)
#define uShadowTexel (wf.mLightUpTexel.w)
#define uLightFwd (wf.mLightFwdPad.xyz)
#define uLightFarRight (wf.mLightFarRight.xyz)
#define uLightFarUp (wf.mLightFarUp.xyz)
#define uLightFarFwd (wf.mLightFarFwd.xyz)
#define uLightCentre (wf.mLightCentreNearExtent.xyz)
#define uLightNearExtent (wf.mLightCentreNearExtent.w)
#define uLightDepth (wf.mLightDepthNearDepth.xy)
#define uLightNearDepth (wf.mLightDepthNearDepth.zw)
#define uShadowNearTexel (wf.mNearFlags.x)
#define uReflectionClipOn (wf.mNearFlags.y)
#define uReflectionClipZ (wf.mNearFlags.z)
#define uReflectionOn (wf.mNearFlags.w)
#define uLampPos (wf.mLampPosPass.xyz)
#define uLampPass (wf.mLampPosPass.w)
#define uLampRight (wf.mLampRightPad.xyz)
#define uLampUp (wf.mLampUpPad.xyz)
#define uLampFwd (wf.mLampFwdShadow.xyz)
#define uLampShadowTexel (wf.mLampFwdShadow.w)
#define uLampNearFar (wf.mLampNearFarTan.xy)
#define uLampTan (wf.mLampNearFarTan.z)
#define uScreenSize (wf.mScreenTime.xy)
#define uTime (wf.mScreenTime.z)
#define uWet (wf.mScreenTime.w)
#define uHdr (wf.mLampNearFarTan.w)
#define uRain (wf.mAmbientGroundPad.w)
#define uFlatColour (wf.mFlatColourPad.xyz)
#define uMirrorZ (wf.mFlatColourPad.w)
#define uCutView (wf.mCutViewFlags.x)
#define uPosView (wf.mCutViewFlags.y)
#define uShadowView (wf.mCutViewFlags.z)
#define uLampShadowView (wf.mCutViewFlags.w)
#define uAoGrid (wf.mAoGridStrength.xyz)
#define uAo (wf.mAoGridStrength.w)
#define uFaceShadeA (wf.mFaceShadeA)
#define uFaceShadeB (wf.mFaceShadeB)
