#include "options3d.hpp"

#include "frame3d.hpp"
#include "lighting3d.hpp"
#include "registry.hpp"
#if defined(REG2_VK3D)
#include "vk3d.hpp"
#endif

#include <stdlib.h>

#if defined(GTA2_PORT_SDL)
// settings.cpp's registry generation: bumped by every write, so a value read many times a frame comes from the
// registry only when something changed.
unsigned port_RegistryGeneration();
#endif

namespace PortOptions3D
{
namespace
{
// The 3D menu rows (settings.cpp: kView3D, kRenderer3D) store their values here.
const char* const kViewKey = "port_view_3d";
const char* const kRendererKey = "port_3d_renderer";

// A measurement switch (REG2_3D_VULKAN, REG2_3D_VULKANFRAME), read once as the switches that used to own these
// decisions did: -1 unset, 0 off, 1 on.
int EnvSwitch(const char* pName)
{
    const char* pValue = getenv(pName);
    if (!pValue || !*pValue)
    {
        return -1;
    }
    return atoi(pValue) != 0 ? 1 : 0;
}

// The two answers the backend switches ask for (VulkanFramePath, VulkanRetainOn), computed again only when the
// registry moved (the RENDERER option changed).
bool sVulkanFrame;
bool sVulkanRetain;
bool sStateValid;
#if defined(GTA2_PORT_SDL)
unsigned sStateAt;
#endif

void ComputeState()
{
    static const int sEnvVulkan = EnvSwitch("REG2_3D_VULKAN");
    static const int sEnvFrame = EnvSwitch("REG2_3D_VULKANFRAME");
    const bool selected = Renderer() != 0;
    const bool vulkanOn = sEnvVulkan >= 0 ? sEnvVulkan != 0 : selected;
    // REG2_3D_VULKAN=1 forces the Vulkan path even while RENDERER is OPENGL — the frame switch follows it unless
    // REG2_3D_VULKANFRAME says otherwise.
    const bool frameOn = sEnvFrame >= 0 ? sEnvFrame != 0 : vulkanOn;
#if defined(REG2_VK3D)
    sVulkanFrame = vulkanOn && frameOn && PortVk3D::Init();
    // Turn 353: the CPU world copies are kept on a desktop whenever the backend exists and REG2_3D_VULKAN=0 does
    // not switch the whole Vulkan path off, so changing RENDERER to VULKAN works without reloading the level. A
    // phone keeps the OpenGL path's memory unless the option (or the switch) asks for Vulkan.
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
    sVulkanRetain = sEnvVulkan >= 0 ? sEnvVulkan != 0 : selected;
#else
    sVulkanRetain = sEnvVulkan != 0;
#endif
#else
    (void)vulkanOn;
    (void)frameOn;
    sVulkanFrame = false;
    sVulkanRetain = false;
#endif
}

// Recomputes the state when the registry changed since it was computed.
void EnsureState()
{
#if defined(GTA2_PORT_SDL)
    const unsigned at = port_RegistryGeneration() + 1;
    if (sStateValid && sStateAt == at)
    {
        return;
    }
    sStateAt = at;
#endif
    sStateValid = true;
    ComputeState();
}
} // namespace

bool View3DEnabled()
{
    return gRegistry.Get_Screen_Setting(kViewKey, 1) != 0;
}

void SetView3DEnabled(bool enabled)
{
    gRegistry.Set_Screen_Setting(kViewKey, enabled ? 1 : 0);
}

int DefaultRenderer()
{
    // Turn 366: OPENGL is the default again — the classic GL top-down and 3D view are the restored base; VULKAN is
    // an independent back-end the RENDERER option selects once the player asks for it.
    return 0;
}

int Renderer()
{
#if defined(__ANDROID__)
    // Turn 695: the Vulkan backend on a phone was measured at ~1 fps (an Adreno 616): the GL draw loop still runs
    // as its capture (glGetUniformfv readbacks) and the shot is composited by a readback. A phone always renders
    // with OPENGL; REG2_3D_VULKAN=1 still forces Vulkan for a measurement.
    if (const char* pEnv = getenv("REG2_3D_VULKAN"))
    {
        if (pEnv[0] == '1')
        {
            return 1;
        }
        return 0;
    }
    return 0;
#elif defined(GTA2_PORT_SDL)
    static int sValue;
    static unsigned sReadAt;
    static bool sRead;
    const unsigned at = port_RegistryGeneration() + 1;
    if (!sRead || sReadAt != at)
    {
        sRead = true;
        sReadAt = at;
        sValue = gRegistry.Get_Screen_Setting(kRendererKey, DefaultRenderer());
    }
    return sValue != 0 ? 1 : 0;
#else
    return gRegistry.Get_Screen_Setting(kRendererKey, DefaultRenderer()) != 0 ? 1 : 0;
#endif
}

bool VulkanRenderer()
{
    EnsureState();
    return sVulkanFrame;
}

bool VulkanRetain()
{
    EnsureState();
    return sVulkanRetain;
}

void Apply(bool modernLighting)
{
    // The environment switches stay measurement overrides: REG2_3D_LIGHTING is read by PortLighting::Modern and
    // REG2_3D_TPP by PortFrame3D's toggle.
    PortLighting::SetModern(modernLighting);
    const char* pView = getenv("REG2_3D_TPP");
    if (!pView || !*pView)
    {
        PortFrame3D::SetView3D(View3DEnabled());
    }
}

const wchar_t* ShaderHelp()
{
    return L"MODERN LIGHTING: PER-PIXEL LIGHTS, THE SUN AND MOON, SHADOWS, SPECULAR AND WATER";
}

const wchar_t* View3DHelp()
{
    return L"START IN THE 3D VIEW BEHIND THE CHARACTER (V SWITCHES THE VIEW IN GAME)";
}

const wchar_t* RendererHelp()
{
    return Renderer() != 0 ? L"VULKAN RENDERS THE 3D VIEW AND THE TOP-DOWN SHADOWS"
                           : L"OPENGL RENDERS THE 3D VIEW AND THE TOP-DOWN SHADOWS";
}
} // namespace PortOptions3D
