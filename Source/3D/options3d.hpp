// reG2-3D: the two 3D view options in the game's menus.
//
// SHADERS (GRAPHICS page) switches the modern lighting pass both views share (PortLighting::Modern): the sun, its
// shadows, the specular and the water. 3D VIEW (GAME page) starts the game in the third-person view; the V key
// switches it in game and keeps the menu's value in step.
#pragma once

namespace PortOptions3D
{
// Stored registry values (screen section), default on.
bool ShaderEnabled();
bool View3DEnabled();

// Keep the registry in step with the V key's view toggle.
void SetView3DEnabled(bool enabled);

// Called by PortSettings::ApplyRenderOptions at start-up and whenever an option changes.
void Apply();

const wchar_t* ShaderHelp();
const wchar_t* View3DHelp();
} // namespace PortOptions3D
