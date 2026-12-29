// reG2-3D: the 3D view's own options in the game's menus.
//
// MODERN LIGHTING (the old SHADERS option, GRAPHICS page) switches the modern lighting pass both views share
// (PortLighting::Modern): per-pixel lights (the old PIXEL LIGHTING option, merged into it), the sun, its shadows, the
// specular and the water. 3D VIEW (CAMERA page) starts the game in the third-person view; the V key switches it in
// game and keeps the menu's value in step.
// RENDERER (GRAPHICS page) picks the API of the 3D layer: OPENGL (the classic GL 3D view and top-down shadow maps)
// or VULKAN (the Vulkan backend draws the 3D view and renders the top-down shadow maps). The backend switches
// (VulkanFramePath, VulkanRetainOn, TopDownShadowsVulkan) read this option.
#pragma once

namespace PortOptions3D
{
// Stored registry value (screen section), default on.
bool View3DEnabled();

// Keep the registry in step with the V key's view toggle.
void SetView3DEnabled(bool enabled);

// The 3D view is the first-person one (the V key's third view), stored beside it; default off.
bool FppEnabled();
void SetFppEnabled(bool enabled);

// RENDERER: 0 OPENGL, 1 VULKAN. A setup that never saved one is checked on its first start (a desktop): VULKAN where
// the machine has a Vulkan GPU the backend starts on, OPENGL elsewhere; the answer is saved and the menu changes it.
// DefaultRenderer is the stored value before that check (2 on a desktop, 0 OPENGL on a phone and the web).
int Renderer();
int DefaultRenderer();
// Whether the Vulkan backend draws the 3D view and renders the top-down shadow maps: RENDERER is VULKAN and the
// device initialised, unless a measurement switch says otherwise (REG2_3D_VULKAN=0, REG2_3D_VULKANFRAME=0).
bool VulkanRenderer();
// Whether the CPU copies of the world's batches and tile pixels are kept for the Vulkan world pass (kept on a
// desktop with the backend so switching RENDERER to VULKAN needs no level reload; REG2_3D_VULKAN=0 turns it off).
bool VulkanRetain();

// Turn 1028: the Vulkan backend keeps failing at run time: OPENGL draws from here on, until RENDERER is set to VULKAN
// again or the game starts anew. The setting itself is left alone.
void VulkanFailed();

// PATH TRACING (GRAPHICS page, turn 1011): off by default. The option as saved (REG2_3D_PATHTRACE overrides it); the
// backend draws with rays only where the device has them and MODERN LIGHTING is on.
bool PathTracing();

// Called by PortSettings::ApplyRenderOptions at start-up and whenever an option changes, with MODERN LIGHTING's value.
void Apply(bool modernLighting);

const wchar_t* ShaderHelp();
const wchar_t* View3DHelp();
const wchar_t* RendererHelp();
const wchar_t* PathTracingHelp();
} // namespace PortOptions3D
