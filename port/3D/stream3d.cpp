#include "stream3d.hpp"

#include "gl_renderer.hpp"
#include "models3d_draw.hpp"
#include "pass3d.hpp"
#include "shader_common.hpp"
#include "world3d.hpp"

#include <SDL3/SDL.h>

#include <cstdlib>
#include <cstdio>

bool port_GameRunning();

namespace PortStream3D
{
// Turn 884: shader streaming. The 3D programs were compiled the first time each pass ran — for a player the first
// 3D frame, after the level is loaded — and on a phone's GLES driver that is a compile of every program (world,
// depth, models, sprites; present, post and sky as well when the 2D view has not run them) inside one frame on top
// of the map bake. The binary cache (shader_common.cpp) turns the compile into a driver load on every launch after
// the first; this moves the rest to the game's first frame, where nothing is waiting for a picture yet. The map bake
// itself stays where it is (it needs the loaded level); the build's own phase timings are logged by
// PortWorld3D::Build as `[render3d] build ... ms`.
bool Prewarm(GLRenderer* pRenderer)
{
    static bool sDone;
    if (sDone || !pRenderer)
    {
        // Turns 1030 and 1032: the start's steps end once frames were shown after them: the menu's, then the level's.
        static int sMenu, sLevel;
        if (sDone && sMenu < 5 && ++sMenu == 5)
        {
            PortShader::StartDone();
        }
        if (sDone && sLevel < 60 && port_GameRunning())
        {
            if (sLevel == 0)
            {
                sMenu = 5;
                PortShader::StartStep("the first level");
            }
            if (++sLevel == 60)
            {
                PortShader::StartDone();
            }
        }
        return false;
    }
    if (const char* pSwitch = getenv("REG2_3D_PREWARM"))
    {
        if (pSwitch[0] && atoi(pSwitch) == 0)
        {
            return false;
        }
    }
    if (pRenderer->TargetWidth() <= 0 || pRenderer->TargetHeight() <= 0)
    {
        return false;
    }
    const Uint64 start = SDL_GetTicksNS();
    if (PortShader::StartSkips3D())
    {
        sDone = true;
        return false;
    }
    PortShader::StartStep("the 3D view's frame");
    // The present/post/sky programs and the 3D target come with Ensure; it needs the frame's size, which is why this
    // waits for the first frame with a target (the window may still be 0x0 while it is being created).
    if (!PortPass3D::Ensure(pRenderer))
    {
        return false;
    }
    const GLFuncs& gl = PortPass3D::Funcs();
    const Uint64 afterEnsure = SDL_GetTicksNS();
    PortModels3DDraw::Ensure(gl);
    const Uint64 afterModels = SDL_GetTicksNS();
    PortWorld3D::PrewarmPrograms(gl);
    const Uint64 afterWorld = SDL_GetTicksNS();
    sDone = true;
    if (getenv("REG2_3D_SHADERDBG") || getenv("REG2_3D_PROF"))
    {
        fprintf(stderr, "[stream] prewarm %.1f ms: target + present/post/sky %.1f, models %.1f, world %.1f\n",
                static_cast<double>(afterWorld - start) * 1e-6, static_cast<double>(afterEnsure - start) * 1e-6,
                static_cast<double>(afterModels - afterEnsure) * 1e-6,
                static_cast<double>(afterWorld - afterModels) * 1e-6);
    }
    return true;
}
} // namespace PortStream3D
