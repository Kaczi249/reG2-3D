// Turn 884: the 3D view's loading work, done where the player is already waiting instead of where the next frame is
// due — the shader programs of the world, the models and the render target are built once, on the game's first
// frame, so entering the 3D view for the first time (and every launch after it) does not stall on a shader compile.
#pragma once

class GLRenderer;

namespace PortStream3D
{
// Compiles the 3D programs (world, world depth, models, sprites) and builds the 3D target, once per process.
// Returns true when it did the work this call — the caller then restores the GL state it left behind (the 3D
// target bound, the depth/cull state). False when it had already run or the renderer is not ready yet.
bool Prewarm(GLRenderer* pRenderer);
} // namespace PortStream3D
