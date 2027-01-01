// On-screen controls for touch screens (Android): the web page's layout (web/site/touch.js) drawn by the renderer.
// They drive a virtual gamepad, so the port's pad support does the rest (compat/src/pad.cpp):
// - on foot, a floating stick on the left half walks where it points on the screen; in the right corner, ATTACK, JUMP
//   and ENTER; with TWIN STICK, the right half is a second floating stick that aims and fires while pushed far
//   reG2-3D: enough; the stick pushed past its ring sprints;
// - on foot in the 3D view, whatever the controls setting, the right half turns the camera by the finger's travel, and so
//   does a drag that starts on ATTACK; AIM is held by a tap until the next;
// - in a vehicle, the left stick steers; GAS, BRAKE (RT, LT), HANDBRAKE and FIRE in the right corner; in the 3D view
//   the rest of the right half looks around the vehicle;
// - a row of two small buttons under the HUD's weapon: the previous and the next weapon on foot, HORN and EXIT in a
//   vehicle; a strip of small ones along the top, left of the HUD: PAUSE and the camera;
// - in the menus, taps reach the game as the mouse; a d-pad, OK (A) and BACK (B); a tap skips the intro;
// reG2-3D: these two are in the strip now
// - in a network game's round, SCORES (Back) and CHAT (F10) in the strip; its results take the menus' d-pad and OK;
// - typing text brings up the system's on-screen keyboard.
#pragma once

union SDL_Event;

namespace PortTouch
{
// Every SDL event as the message loop pumps them: true if the controls took it (a finger on them).
bool Event(const SDL_Event& e);
// After the events: held buttons' minimum press, the d-pad's steps and repeats, the virtual pad's state.
void Update();
// Over the frame, as its scene ends.
void Draw();
// The controls are on the screen.
bool Shown();
// A density-independent pixel in units of a canvas 480 high over the whole frame.
float Dp();
// The left edge of the menus' OK and BACK while shown, in frame pixels; else the frame's width.
float MenuButtonsLeft();
// reG2-3D: The left edge of the buttons at the bottom right in a game while shown, in frame pixels; else the frame's width.
float GameButtonsLeft();
// The top of the left stick at rest, in frame pixels.
float LeftStickTop();
} // namespace PortTouch
