// reG2-3D, PLAN-VR stage 2: the headset. An OpenXR session next to the game's own OpenGL context: the head pose becomes
// the first-person camera, each eye's picture goes to the headset, and every other frame (the menu, the view from
// above) is shown there as a flat screen two metres ahead.
//
// REG2_VR=1 turns it on. The OpenXR loader is opened at run time, so the binary starts without one, and with no
// runtime, no headset or no EGL context the game plays on its window as before. REG2_VR_FAKE=<yaw,pitch,roll,x,y,z>
// (degrees, metres) runs the same code with no runtime at all: a fixed head pose and textures of its own in place of
// the headset's, which REG2_VR_DUMP=<path prefix> writes out as <prefix>_eye0.png, _eye1.png and _quad.png.
//
// The game's logic is not touched (PLAN-VR 1.1): this reads the camera and writes pictures.
#pragma once

#include "pass3d.hpp"

class GLRenderer;

namespace PortVR
{
#if defined(REG2_VR)
// Whether the player asked for the headset (REG2_VR or REG2_VR_FAKE). Cheap; true before the session exists.
bool Wanted();
// The first-person camera of this frame, in and out: the game's eye and heading go in, the head's pose on top of
// them comes out, and the two eyes' cameras are kept for EyeCamera. False (and the camera untouched) while the
// headset shows nothing. cellsPerMetre is the level's scale.
bool HeadCamera(PortPass3D::Camera* pCamera, float cellsPerMetre);
// Whether HeadCamera gave this frame its eyes.
bool EyesReady();
PortPass3D::Camera EyeCamera(int eye);
// The eye's picture, taken from its half of the game's frame once the frame is composed.
void SubmitEye(int eye, GLRenderer* pRenderer);
// The end of the game's frame: the picture in `fbo` goes to the flat screen if no eyes were drawn, and the frame is
// handed to the headset.
void EndScene(GLRenderer* pRenderer, unsigned int fbo, int width, int height);
#else
inline bool Wanted()
{
    return false;
}
inline bool HeadCamera(PortPass3D::Camera*, float)
{
    return false;
}
inline bool EyesReady()
{
    return false;
}
inline PortPass3D::Camera EyeCamera(int)
{
    return PortPass3D::Camera();
}
inline void SubmitEye(int, GLRenderer*)
{
}
inline void EndScene(GLRenderer*, unsigned int, int, int)
{
}
#endif
} // namespace PortVR
