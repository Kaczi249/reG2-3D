// The lights the game submitted for this frame's top-down pass (gbh_api.cpp's gLights, summed up by LightSum in
// gl_renderer.cpp). The 3D view builds its own lights from this same list: a street lamp, a headlight, a brake light,
// a fire or an explosion is then in both views the same colour, the same reach, at the same height, with the same
// flicker and the same fade of the DAY-NIGHT CYCLE — one source, no second model of the level's lighting.
#pragma once

struct PortFrameLight
{
    float mX, mY, mZ;
    // Colour times brightness: the cycle's share of the lights is already in it, as the top-down tiles get it.
    float mR, mG, mB;
    float mRadius;
    // The height it fades out above (a headlight stops just above itself, so it does not light a bridge over it).
    float mCeiling;
    // A beam spreads along (mDirX, mDirY) from its source instead of lighting a ball around it.
    float mDirX, mDirY;
    float mWidth;
    float mBeam;
    // reG2-3D (docs-3d/PLAN-GTA2-RECOMPILED.md): a boost the frame's 256-light cut applies to the score (0 = none;
    // NEON SIGNS' small coloured lights are only 1.9 blocks wide, so they would lose to dozens of distant lamps).
    float mPriority;
};

// The lights of the frame just drawn, up to `max` of them; the count written. Smoke-only lights are left out.
int port_FrameLights(PortFrameLight* pOut, int max);
// Turn 1033: the scale of the lights added next (1 by night, 0 by day); returns what it was.
float port_SetLightScale(float lights);
