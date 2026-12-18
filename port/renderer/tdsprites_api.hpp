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
void Capture(STexture* pTexture, float x, float y, float z, float angle, float width, float height);
unsigned int Commit();
int Count();
void DrawShadow(const GLFuncs& gl);
// The top-down car sprite about to be drawn: how many cells above the sprite layer the sun shadow query is taken
// (the car's roof), so the car's own model in the sun map does not shade its body. 0 for every other sprite.
void SetCarSpriteShadowLift(float lift);
float TakeCarSpriteShadowLift();
} // namespace PortTdSprites
