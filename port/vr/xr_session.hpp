// reG2-3D, PLAN-VR: the headset and its controllers. An OpenXR session next to the game's own OpenGL context: the
// head's pose becomes the first-person camera, each eye is drawn at the headset's own resolution, the HUD hangs in
// front of the player on a layer of its own, and every other frame (the menu, the view from above) is shown as a flat
// screen two metres ahead. The controllers' buttons, sticks and poses are read here too; what they do in the game is
// port/vr/vr_play.cpp's.
//
// It turns itself on when the game is started from a headset or one is on (vr_detect.cpp); --vr and --desktop decide it.
// The OpenXR loader is opened at run time, and without one the active runtime itself, so the binary starts on a machine with neither, and with no runtime or no headset the game
// plays on its window as before. REG2_VR_FAKE=<yaw,pitch,roll,x,y,z> (degrees, metres) runs the same code with no
// runtime at all: a fixed head and textures of its own in place of the headset's, which REG2_VR_DUMP=<path prefix>
// writes out as <prefix>_eye0.png, _eye1.png, _hud.png and _quad.png. REG2_VR_FAKE_LEFT and REG2_VR_FAKE_RIGHT give the
// hands the same way ("yaw,pitch,roll,x,y,z", from the head's place at the start), REG2_VR_FAKE_KEYS what is held on
// them: "rt=1 rg=0.5 lt lg a b x y ls rs menu lx=1 ly= rx= ry=".
// REG2_VR_FAKE_FILE names a file of "NAME value" lines that sets them while the game runs.
//
// The game's logic is not touched (PLAN-VR 1.1): this reads the camera and writes pictures.
#pragma once

#include "pass3d.hpp"
#include "vr_logic.hpp"

class GLRenderer;

namespace PortVR
{
// A controller this frame, in the player's own space (Rig).
struct Controller
{
    bool mOn = false;    // it is tracked
    Pose mGrip;          // the fist round the controller: -z to the thumb, the fingers along -y
    Pose mAim;           // where it points: -z ahead, y up
    Vec mSpeed;          // metres a second
    HandInput mInput;    // the trigger, the squeeze and the touches
    float mStick[2] = {0.0f, 0.0f}; // right and up positive
    bool mStickClick = false, mPrimary = false, mSecondary = false, mMenu = false; // A or X, B or Y
};
// The head and the hands, seen from the origin: the place and the heading that stand for the character's own eye.
struct Rig
{
    Pose mHead;
    Controller mHand[2]; // left, right
    unsigned mFrame = 0; // counts the headset's frames
};

#if defined(REG2_VR)
// Whether the player asked for the headset. Cheap; true before the session exists.
bool Wanted();
// --vr and --desktop, before the window is made: on, or off whatever is connected. With neither, REG2_VR (0 or 1) and
// REG2_VR_FAKE decide, and without them the game looks for itself (StartedFromHeadset).
void Ask(bool on);
// The game was chosen in the headset's own list, or a headset is on (vr_detect.cpp). `ppWhy` for the log.
bool StartedFromHeadset(const char** ppWhy);
#if defined(_WIN32)
// The Windows game runs on Linux, under Wine or Proton (vr_detect.cpp).
bool UnderWine();
#endif
// The runtime takes the picture of a desktop OpenGL context only, where the game would make an OpenGL ES one. Before the
// window is made.
bool NeedsDesktopGl();
// The headset shows what the chosen RENDERER draws, OPENGL or VULKAN (the Windows build); elsewhere it is always OpenGL.
bool TakesVulkan();
// The Vulkan renderer's device belongs to the headset's session now: it must not be shut down under it.
bool HoldsVulkan();
// The session has begun to open, but the headset does not show the game yet (a movie waits for it).
bool Opening();
// The headset shows the game now and sets its pace: no vsync, no frame limit.
bool Running();
// The head and the hands of the frame under way. False while the headset gives none.
bool ReadRig(Rig* pRig);
// Moves the origin: `by` metres along the player's own axes, then `yaw` round the head to the left.
void MoveOrigin(const Vec& by, float yaw);
// The origin goes under the head. The heading too with `turn`; else only the place.
void Recentre(bool turn);
void Buzz(int hand, float strength, float seconds);
// The player's own settings: the HUD's width and how far ahead it hangs (metres), the controllers' shake against its own
// strength, and how much higher the eyes are than the character's (metres).
void SetHud(float wide, float away);
// Whether what the game draws as its HUD hangs ahead of the player at all. If not, it is a sheet over the left wrist's
// panel that comes up with it. A menu is ahead of him always.
void SetHudAhead(bool ahead);
bool HudAhead();
void SetBuzz(float scale);
void SetHeight(float metres);
// How dark the picture is (0..1), and how far its edge closes in (0..1): for a cut, a wall and a fast ride.
void SetShade(float dark, float vignette);
// A wound's red round the whole view (0..1), for this frame's picture: DAMAGE FLASH asks for it every frame.
void SetHurt(float strength);
// A colour round the whole view that stays until it is set again (the player is wasted or busted).
void SetMood(float red, float green, float blue, float strength);

// The game's menu is open over the level: its picture is larger and stands still in the room, and the level behind it is
// blurred.
void SetMenu(bool open);
// Where on the menu's picture (0..1 from its top left; the main menu's flat screen too) a hand points, and that place in
// the player's space. False beside it.
bool PointAt(const Pose& aim, float* pU, float* pV, Vec* pHit);
// The beam from a hand to the place it points at.
void SetPointer(bool on, const Vec& from, const Vec& to, bool pressed);
// The controllers in the hands, for their picture: 0 the Quest's and the Rift's, 1 the Index's, 2 Windows Mixed Reality's,
// 3 the Vive's. 0 while the headset has not said.
int ControllerKind();

// The panels over the wrists, each kWristWide x kWristTall pixels: where one hangs (its -z away from the player), how
// wide it is (metres) and how far it is open (0..1).
constexpr int kWristWide = 800, kWristTall = 600;
constexpr float kWristDial = 240.0f; // how far under a panel's top the middle of its dial is
void SetWrist(int hand, const Pose& at, float wide, float open);
// The picture beside the thing that is looked at, kTagWide pixels right of the two panels in the same drawing: where it
// hangs, how wide it is (metres), and how far it has come up (0..1, 0 none).
constexpr int kTagWide = 300;
void SetTag(const Pose& at, float wide, float open);
bool WristOpen(int hand);
// The weapon wheel beside the hand: a square picture, as the wrists' panels.
void SetPie(const Pose& at, float wide, float open);
bool PieShown();
// What has been drawn since BeginHud is the two panels and the tag, side by side in the frame's top left corner, so many of the
// frame's pixels altogether; the HUD begins on a clear layer after it.
void TakeWrist(GLRenderer* pRenderer, float width, float height);
// The same for the weapon wheel: the square of the frame whose top left corner is x, y.
void TakePie(GLRenderer* pRenderer, float x, float y, float side);

// The first-person camera of this frame, in and out: the game's eye and heading go in, the head's pose on top of
// them comes out, and the two eyes' cameras are kept for EyeCamera. False (and the camera untouched) while the
// headset shows nothing. cellsPerMetre is the level's scale. `pitch` (up) and `roll` (the right side down), in radians,
// tip the player's whole space in the level: a car on a ramp, the level seen from above.
bool HeadCamera(PortPass3D::Camera* pCamera, float cellsPerMetre, float pitch = 0.0f, float roll = 0.0f);
// Whether HeadCamera gave this frame its eyes.
bool EyesReady();
PortPass3D::Camera EyeCamera(int eye);
// A place and a way in the player's space, in the level (after HeadCamera); and a place of the level back.
PortPass3D::Vec3 PlaceInLevel(const Vec& at);
PortPass3D::Vec3 WayInLevel(const Vec& way);
Vec FromLevel(const PortPass3D::Vec3& at);
// Where on the HUD's layer (0..1 from its top left) the head sees a place of the level. False when it is behind.
bool OnHud(const PortPass3D::Vec3& at, float* pX, float* pY);
// The picture the 3D pass is to draw an eye into (PortPass3D::SetEyeTarget).
void BeginEye(int eye);
// The eye's picture is done: on to the headset.
void SubmitEye(int eye, GLRenderer* pRenderer);
// Both eyes are done: what the game draws from here on is the HUD, on a clear layer.
void BeginHud(GLRenderer* pRenderer);
// The end of the game's frame: the picture in `fbo` is the HUD, or the flat screen if no eyes were drawn, and the frame
// is handed to the headset.
void EndScene(GLRenderer* pRenderer, unsigned int fbo, int width, int height);
#else
inline bool Wanted() { return false; }
inline void Ask(bool) {}
inline bool NeedsDesktopGl() { return false; }
inline bool TakesVulkan() { return false; }
inline bool HoldsVulkan() { return false; }
inline bool Opening() { return false; }
inline bool Running() { return false; }
inline bool ReadRig(Rig*) { return false; }
inline void MoveOrigin(const Vec&, float) {}
inline void Recentre(bool) {}
inline void Buzz(int, float, float) {}
inline void SetHud(float, float) {}
inline void SetHudAhead(bool) {}
inline bool HudAhead() { return true; }
inline void SetBuzz(float) {}
inline void SetHeight(float) {}
inline void SetShade(float, float) {}
inline void SetHurt(float) {}
inline void SetMood(float, float, float, float) {}
inline void SetMenu(bool) {}
inline bool PointAt(const Pose&, float*, float*, Vec*) { return false; }
inline void SetPointer(bool, const Vec&, const Vec&, bool) {}
inline int ControllerKind() { return 0; }
inline void SetWrist(int, const Pose&, float, float) {}
inline void SetTag(const Pose&, float, float) {}
inline bool WristOpen(int) { return false; }
inline void SetPie(const Pose&, float, float) {}
inline bool PieShown() { return false; }
inline void TakeWrist(GLRenderer*, float, float) {}
inline void TakePie(GLRenderer*, float, float, float) {}
inline bool HeadCamera(PortPass3D::Camera*, float, float = 0.0f, float = 0.0f) { return false; }
inline bool EyesReady() { return false; }
inline PortPass3D::Camera EyeCamera(int) { return PortPass3D::Camera(); }
inline PortPass3D::Vec3 PlaceInLevel(const Vec&) { return PortPass3D::Vec3(); }
inline PortPass3D::Vec3 WayInLevel(const Vec&) { return PortPass3D::Vec3(); }
inline Vec FromLevel(const PortPass3D::Vec3&) { return Vec(); }
inline bool OnHud(const PortPass3D::Vec3&, float*, float*) { return false; }
inline void BeginEye(int) {}
inline void SubmitEye(int, GLRenderer*) {}
inline void BeginHud(GLRenderer*) {}
inline void EndScene(GLRenderer*, unsigned int, int, int) {}
#endif
} // namespace PortVR
