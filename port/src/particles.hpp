// One description of an effect particle for every view: the particle-effects rebuild (docs-3d/STATUS-3D.md open
// item 38, turn 619).
//
// An emitter calls Emit once per particle per frame with the particle's cell, size, angle and colour. The view that
// is drawing takes the picture from that one description: the 3D view (behind the back, and the top-down 3D camera)
// draws it as an effect quad of the shared procedural texture set (PortModels3DDraw::AddEffect: depth-tested,
// lit by the scene, soft-particle fade, into the Vulkan capture), the classic top-down view projects it to the
// screen at its cell through the port's 2D particle path (port_DrawParticles) with that same texture — so an effect
// looks the same and stands in the same place in both views, instead of each view having its own copy of the numbers.
#pragma once

#include "Function.hpp"

namespace PortParticles
{
// One particle, in world cells. mTexture is one of the shared effect textures (models3d_draw.cpp MakeEffectPixels,
// 64x64 RGBA): 0 smoke puff, 1 fire blob, 2 spark, 3 water spray, 4 flash star, 5 spent casing, 6 soot mark,
// 7 metal shard, 8 rain streak, 9 splash ring, 10 beam cone, 11 lamp glow. From kFireball up: fire, smoke and water in
// frames (turn 1021, port/3D/effect_pixels.hpp), which port/src/effect_looks.cpp puts together into the effects.
enum FxSlot
{
    kFireball = 12, // a ball of fire from white-hot to rags in soot, by age
    kFireballFrames = 8,
    kFlame = 20, // a tongue of flame standing on the quad's lower edge, by age
    kFlameFrames = 8,
    kBillow = 28, // a lump of smoke, four shapes
    kBillowShapes = 4,
    kMist = 32,   // fine spray
    kDrops = 33,  // loose drops
    kStream = 34, // a length of a jet, along the quad's x
    kCrown = 35,  // water thrown up from the quad's lower edge
    kRainSheet = 36, // many small falling drops at once (turn 1034)
    kNumSlots = 37,
};
struct Quad
{
    f32 mX, mY, mZ;      // centre
    f32 mWidth, mHeight; // extent in cells
    f32 mAngle;          // radians, anticlockwise on screen
    f32 mColour[4];      // tint, alpha included
    u8 mTexture;
    bool mAdditive;      // additive and unlit (fire, sparks, flashes)
    bool mFlat;          // lies in the map plane: a decal on the ground (a scorch, a splash ring)
    bool mNoDepth;       // drawn over the bodies (a flash at the shooter's own gun)
    // Unlit like an additive quad, but laid over the picture by its alpha (the 3D views; the classic top-down view
    // adds it): a ball of fire. Any number of them over one another stay the fire's own colour and hide what is
    // behind, where added they summed to a flat white-pink wall in the half-float picture.
    bool mGlow = false;
    // The classic top-down view: the lowest layer it may be drawn in, its owner's (PortView::LayerOf); 0: its height's. On a
    // slope the owner is drawn one layer up, after the slope's own blocks, which would cover what stays below.
    s32 mLayer = 0;
    bool mSharp = false; // keeps its strength right at a wall; the others fade out there (a gun's aim dot, PLAN-VR)
    const void* mMuzzle = nullptr; // a shot's flash in the 3D views: the sprite of the ped whose gun it is at
    bool mMuzzleLeft = false;      // the gun in the left hand
};

// The quad angle that lays its x along a direction in the map (z up), in the view being drawn. pShare: how much of the
// direction's length that view sees (0 looking along it). pAt: where it lies; near the eye a thing that goes away from it runs towards the vanishing
// point on the screen, which its direction alone does not say.
f32 AngleAlong(f32 dx, f32 dy, f32 dz, f32* pShare, const f32* pAt = nullptr);

// A new frame's list: the previous frame's undrawn 2D quads are dropped (frame_loop.cpp BeginDraw).
void BeginFrame();

// One particle of this frame. In the 3D view it goes straight into the effect pass; in the classic top-down view it
// waits for its layer (Draw2DLayer), so an emitter that runs per layer pushes a particle in its own layer's call.
void Emit(const Quad& q);

// The classic top-down view's layer about to be drawn (MapRenderer::Draw, layers 1 to 7): draws this layer's
// particles as screen quads of the shared textures, and drops them from the list. Nothing while the 3D frame draws.
void Draw2DLayer(s32 layer);

// Everything still queued after the layer calls (turn 637: the weather's rain streaks and splash rings are emitted
// by PortWeather::DrawTopDown, which runs after the map's layer loop): drawn as the top-most layer would be.
void Flush2D();

// REG2_3D_PARTICLES=0: the shared 2D picture off (the A/B, and the way back if a texture does not upload).
bool Enabled();

// The number of quads waiting for the 2D view.
s32 Pending();

// REG2_3D_TESTPART=1 (view.cpp BeginDraw): one quad of each shared texture in a row around that cell, for a view
// pair check — the same row in the classic top-down view and in the 3D view.
void EmitTestRow(float x, float y, float z);
} // namespace PortParticles
