// A phone's quality from the phone itself (turn 1047). Until now every phone got the one low profile, written for a
// Mi 9 Lite; a phone several times faster drew the same 0.4-size picture with 16 lights. Here the first start measures
// the device (device_bench.hpp), picks one of four tiers and sets each quality switch that nobody set by hand
// (REG2_3D_* in the environment still wins). The frame times of real play then correct the pick for the next start.
#pragma once

namespace PortDeviceTier
{
enum Tier
{
    kLow,    // the phone profile as it was (turns 277, 694, 883)
    kMedium, // the same shaders, a larger picture, more lights, a longer reach
    kHigh,   // the full shaders, sun shadows, the relief of the tiles
    kUltra,  // the desktop's picture
    kTierCount
};
// The QUALITY row's values: AUTO, the tiers and, off a phone, FULL (turn 1089): no tier at all, the build's own
// defaults with ray queries, every light and no cut of the reach.
#if defined(__ANDROID__)
constexpr int kSettingCount = kTierCount + 1;
#else
constexpr int kSettingCount = kTierCount + 2;
#endif

// The tier in use, or -1 where none is (a desktop fast enough for FULL).
int Current();
const char* Name(int tier);
// True when the tier was picked from the measurement, not by the player or the environment.
bool Automatic();
// True when the measurement found a desktop fast enough for the full defaults: no tier is set then.
bool AutomaticFull();

// The QUALITY row: 0 AUTO, 1..4 a tier by hand, 5 FULL (kSettingCount). A change applies at the next start; AUTO measures again.
int Setting();
void SetSetting(int value);

// One second of play, from the frame-time controller (frame3d.cpp's UpdateAdaptiveRenderScale): the window's average
// frame, where the controller's levers stand and their limits. Slow frames with a lever at its floor lower the
// next start's tier, fast ones with both at the top raise it.
void NoteWindow(float avgMs, float hiMs, float loMs, float scale, float minScale, float maxScale, float reach,
                float minReach);
// The relief: what a device on a tier gives up in the middle of play, before its picture shrinks. Two slow seconds in a row
// take two thirds of the lights, the clear windows of the cars but the nearest and half of the near shadow map's updates;
// twenty calm ones at the size it started with give them back, once a run. One call a second, from the frame-time controller.
void UpdateRelief(float avgMs, float hiMs, float loMs, bool fullPicture);
bool Relief();
// How many of a budget of lights are lit now, in whole groups.
int ReliefLights(int budget, int group);
// Turn 1096: a phone of the LOW tier with MODERN LIGHTING off takes the cut-down shaders (REG2_LOW). Asked once a start.
bool SimpleShaders();
// The full shaders did not build on this driver (frame3d.cpp's retry with the low profile): no tier above MEDIUM here.
void NoteFullShadersFailed();
} // namespace PortDeviceTier
