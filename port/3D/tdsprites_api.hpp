// The game-side half of the top-down sprite shadow capture (renderer/tdsprites.cpp): declarations with no renderer
// headers, so the game's own translation units (which define their own STexture) can call them.
#pragma once

struct STexture;
struct GLFuncs;

namespace PortTdSprites
{
void BeginCapture();
void StopCapture();
bool Capturing();
// facesSun turns the card to face the light (peds): a top-down sprite stood on edge as an oriented panel swung
// like a vane as the body turned, so its shadow shrank to a sliver and grew back with every step. A card turned
// square to the light keeps one silhouette however the sprite is drawn.
void Capture(STexture* pTexture, float x, float y, float z, float angle, float width, float height,
             bool facesSun = false);
unsigned int Commit();
int Count();
void DrawShadow(const GLFuncs& gl);
// The top-down car sprite about to be drawn: how many cells above the sprite layer the sun shadow query is taken
// (the car's roof), so the car's own model in the sun map does not shade its body. 0 for every other sprite.
void SetCarSpriteShadowLift(float lift);
float TakeCarSpriteShadowLift();
// Drops the quads and the GL names (the level or the context is gone).
void Shutdown();
} // namespace PortTdSprites
