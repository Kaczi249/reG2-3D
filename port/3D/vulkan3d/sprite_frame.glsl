// The sprite program's per-quad block (V2 part 2 of docs-3d/VULKAN-3D.md): the uniforms the GL path sets for one
// sprite card, flame or effect quad (models3d_draw.cpp). Five rows; the camera, sun and shadow uniforms come from
// the WorldFrame block the world pass reads (world_frame.glsl, included first).
layout(set = 0, binding = 13, std140) uniform SpriteFrame
{
    vec4 mRows[5];
} sf;

#define uCentre (sf.mRows[0].xyz)
#define uFlat (sf.mRows[0].w)
#define uSize (sf.mRows[1].xy)
#define uAngle (sf.mRows[1].z)
#define uShadowPass (sf.mRows[1].w)
#define uSpriteTint (sf.mRows[2])
#define uEmissive (sf.mRows[3].x)
#define uSpriteSoft (sf.mRows[3].y)
#define uSpriteSunLift (sf.mRows[3].z)
// Turn 559: the top-down 3D view's sprite cards took the classic 2D colours (Shade's plain form); turn 570 leaves
// them to the normal Shade unless REG2_3D_SPRITEPLAIN=1.
#define uSpritePlain (sf.mRows[3].w)
// Turn 593: soft particles — the fade distance in cells for this quad (models_sprite.frag.glsl), from the
// SpriteDraw the capture recorded (models3d_draw.cpp CaptureSpriteDraw).
#define uSoftFx (sf.mRows[4].x)
// Turn 633: the top-down 3D view's card depth plane (the game's sprite layer, 0 = the card's own world z) and the
// unlit flag of the car's night-light overlay (Sprite::Draw's light-delta quad).
#define uSpriteDepthZ (sf.mRows[4].y)
#define uSpriteUnlit (sf.mRows[4].z)
