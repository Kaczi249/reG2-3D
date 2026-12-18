// The 3D provider (miles3d.cpp) as the 2D mixer (miles.cpp) drives it.
#pragma once

const int Miles3D_kRate = 44100;

// Adds the 3D samples to an interleaved stereo float mix; false when no provider is open.
bool Miles3D_Render(float* pMix, int frames);

void Miles3D_SetMasterVolume(S32 volume);

// reG2-3D (docs-3d/UPSTREAM-3D.md)
// The camera of the 3D view as the listener: `x`, `y` where it stands relative to the game's own listener in the
// map's plane, `height` above the street, `f` the look direction and `u` the up vector, all in the game's axes.
// False restores the top-down placement.
void Miles3D_SetListenerPose(bool active, float x, float y, float height, float fx, float fy, float fz, float ux,
                             float uy, float uz);
