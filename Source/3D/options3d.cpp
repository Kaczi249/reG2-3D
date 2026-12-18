#include "options3d.hpp"

#include "frame3d.hpp"
#include "lighting3d.hpp"
#include "registry.hpp"

#include <stdlib.h>

namespace PortOptions3D
{
namespace
{
// The 3D menu rows (settings.cpp: kShaders3D, kView3D) store their values here.
const char* const kShaderKey = "port_3d_shaders";
const char* const kViewKey = "port_view_3d";
} // namespace

bool ShaderEnabled()
{
    return gRegistry.Get_Screen_Setting(kShaderKey, 1) != 0;
}

bool View3DEnabled()
{
    return gRegistry.Get_Screen_Setting(kViewKey, 1) != 0;
}

void SetView3DEnabled(bool enabled)
{
    gRegistry.Set_Screen_Setting(kViewKey, enabled ? 1 : 0);
}

void Apply()
{
    // The environment switches stay measurement overrides: REG2_3D_LIGHTING is read by PortLighting::Modern and
    // REG2_3D_TPP by PortFrame3D's toggle.
    PortLighting::SetModern(ShaderEnabled());
    const char* pView = getenv("REG2_3D_TPP");
    if (!pView || !*pView)
    {
        PortFrame3D::SetView3D(View3DEnabled());
    }
}

const wchar_t* ShaderHelp()
{
    return L"MODERN LIGHTING: THE SUN AND MOON, SHADOWS, SPECULAR AND WATER";
}

const wchar_t* View3DHelp()
{
    return L"START IN THE 3D VIEW BEHIND THE CHARACTER (V SWITCHES THE VIEW IN GAME)";
}
} // namespace PortOptions3D
