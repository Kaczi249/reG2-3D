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
const char* const kPathKey = "port_3d_path_tracing";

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
    // Turn 786: the CPU copies of the world (the batch vertices and the tile pixels and relief maps the Vulkan pass
    // uploads from) are kept only while the Vulkan path is the one in use. They used to be kept on a desktop in the
    // OpenGL renderer too (~89 MB: sBatchVerts 38 MB + the tiles and their relief maps 51 MB, turn 353) so that
    // changing RENDERER to VULKAN in the menu needed no level reload; now the switch to Vulkan re-bakes the world
    // (BakeWorld sees the change and calls PortWorld3D::Reset(true) + Build) and the switch back to OpenGL frees the
    // copies (PortWorld3D::ReleaseRetained).
    sVulkanRetain = vulkanOn;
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

bool PathTracing()
{
    if (const char* pEnv = getenv("REG2_3D_PATHTRACE"))
    {
        return atoi(pEnv) != 0;
    }
#if defined(__ANDROID__)
    return false;
#elif defined(GTA2_PORT_SDL)
    static bool sValue;
    static unsigned sReadAt; // the registry's generation + 1 when read, 0 not yet
    const unsigned at = port_RegistryGeneration() + 1;
    if (sReadAt != at)
    {
        sReadAt = at;
        sValue = gRegistry.Get_Screen_Setting(kPathKey, 0) != 0;
    }
    return sValue;
#else
    return gRegistry.Get_Screen_Setting(kPathKey, 0) != 0;
#endif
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

const wchar_t* PathTracingHelp()
{
#if defined(REG2_VK3D)
    if (VulkanRenderer() && !PortVk3D::PathTracingAvailable())
    {
        return L"THIS GRAPHICS CARD OR ITS DRIVER CANNOT TRACE RAYS";
    }
#endif
    return L"LIGHT, SHADOWS AND REFLECTIONS BY TRACED RAYS. NEEDS A FAST GRAPHICS CARD";
}
} // namespace PortOptions3D
