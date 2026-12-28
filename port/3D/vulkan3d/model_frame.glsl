// The model pass's per-draw block (V2 of docs-3d/VULKAN-3D.md): every uniform the GL model program sets for one
// draw (models3d_draw.cpp), packed into 19 vec4 rows plus the bones and the attach matrix. The rows are filled by
// the capture in vk_models.cpp from the values the GL path had at its glDrawElements; the members carry an `m`
// prefix so no macro name can collide with a member. The camera, sun and shadow uniforms come from the same
// WorldFrame block the world pass reads (world_frame.glsl, included first).
layout(set = 0, binding = 13, std140) uniform ModelFrame
{
    vec4 mRows[19];
    mat4 mAttachMatrix;
} mf;
// Turn 717: the skinning matrices a skinned draw reads, in a block of their own (dynamic: one block per pose). The
// mesh's own block above only holds the 19 rows and the attach matrix, so a pedestrian's dozen meshes bind the same
// bone block instead of carrying a copy each.
layout(set = 0, binding = 15, std140) uniform ModelBones
{
    vec4 mBones[192];  // three rows a joint, 64 joints (PortVkModels::BoneBlock)
} mb;

#define uOffset (mf.mRows[0].xyz)
#define uScale (mf.mRows[0].w)
#define uAngle (mf.mRows[1].x)
#define uProne (mf.mRows[1].y)
#define uShadowPass (mf.mRows[1].z)
#define uShadowPush (mf.mRows[1].w)
#define uTilt (mf.mRows[2].xy)
#define uDoorLift (mf.mRows[2].z)
#define uSkinned (mf.mRows[2].w)
#define uAttach (mf.mRows[3].x)
#define uDoorAngle (mf.mRows[3].y)
#define uTurretAngle (mf.mRows[3].z)
#define uFade (mf.mRows[3].w)
#define uDent (mf.mRows[4])
#define uPlanSize (mf.mRows[5].xyz)
#define uPlanPaint (mf.mRows[5].w)
#define uDoorHinge (mf.mRows[6].xy)
#define uTurretPivot (mf.mRows[6].zw)
#define uColour (mf.mRows[7].xyz)
#define uCrack (mf.mRows[7].w)
#define uHasTexture (mf.mRows[8].x)
#define uPlanTex (mf.mRows[8].y)
#define uDamage (mf.mRows[8].z)
#define uLampBroken (mf.mRows[8].w)
#define uWreck (mf.mRows[9].x)
#define uGlass (mf.mRows[9].y)
#define uSelfLit (mf.mRows[9].z)
#define uMetal (mf.mRows[9].w)
#define uGrime (mf.mRows[10].x)
#define uCloth (mf.mRows[10].y)
#define uGlow (mf.mRows[10].z)
#define uSpecStrength (mf.mRows[10].w)
#define uShininess (mf.mRows[11].x)
#define uBumper (mf.mRows[11].y)
#define uRimOn (mf.mRows[11].z)
#define uDoorSlide (mf.mRows[11].w)
#define uGlowColour (mf.mRows[12].xyz)
#define uPaint (mf.mRows[13].xyz)
// Per-instance damage seed (Draw: a hash of the car's sprite key) packed into the free w slot of the paint row.
#define uSeed (mf.mRows[13].w)
#define uPlanRect (mf.mRows[14])
#define uPlanTexel (mf.mRows[15].xy)
#define uSkyOpen (mf.mRows[15].zw)
#define uSkylineA (mf.mRows[17])
#define uSkylineB (mf.mRows[18])
#define uRimBand (mf.mRows[16].xyz)
#define uMatKind (mf.mRows[16].w)
#define uBones (mb.mBones)
#define uAttachMatrix (mf.mAttachMatrix)
