// reG2-3D, PLAN-VR: the headset on the Vulkan renderer (RENDERER: VULKAN, Windows builds). The OpenXR session is made on that
// renderer's own device (vk3d.cpp), started anew with what the headset's runtime asks for, and its shots of the two eyes go
// straight into the headset's pictures (PortVk3D::WorldParams::mEyeImage). What the game draws with OpenGL whichever renderer
// is chosen, the HUD, the menus and the panels on the wrists, gets there in textures whose memory both share.
#pragma once

#if defined(REG2_VR) && defined(REG2_VR_VULKAN)

#include <openxr/openxr.h>
#include <cstdint>
#include <vector>

namespace PortVR
{
namespace VulkanBridge
{
// Starts the renderer on the graphics card the runtime names, once the system is known. Gives what goes into
// XrSessionCreateInfo::next, or null; the log says why.
const void* Open(PFN_xrGetInstanceProcAddr getProc, XrInstance instance, XrSystemId system);
// After the session is gone: the renderer lets the device go, too.
void Close();

// Whether the format is one the pictures can be copied into: 1 sRGB, 0 plain, -1 neither.
int FormatKind(int64_t format);

// The pictures (VkImage) of an eye's chain, which the renderer fills itself. False with a line in the log.
bool Pictures(XrSwapchain chain, std::vector<unsigned long long>* pOut);

// The window's copy of an eye: the picture (VkImage, 0 without one) this frame's shot writes, and the OpenGL texture with
// the frame before's, which is done.
unsigned long long NextMirror(int width, int height);
unsigned int LastMirror();

// The OpenGL texture that stands for a chain's pictures, and the chain's number for the two below. False with a line in the log.
bool MakeChain(XrSwapchain chain, int width, int height, int64_t format, unsigned int* pTexture, int* pNumber);

// Around the drawing into that texture: first the last copy out of it has to be over, then it is copied, upside down as
// Vulkan has it, into the chain's picture `index`, which the caller has acquired and releases after.
void BeforeDraw(int number);
bool AfterDraw(int number, uint32_t index);
} // namespace VulkanBridge
} // namespace PortVR

#endif
