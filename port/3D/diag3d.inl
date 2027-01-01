// What reG23D.log tells of a running game (turn 1193), for a report from somebody whose machine nobody can look at: how fast the
// picture came, every stall, and what the car the player sits in has on its dashboard. Included by frame3d.cpp.

constexpr float kDiagEvery = 60.0f;  // seconds between two lines of state
constexpr float kDiagStall = 1.0f;   // a frame that took this long gets a line of its own
constexpr int kDiagStalls = 20;      // at most this many of them in one start

void DiagGlErrors()
{
    typedef unsigned int(SDLCALL * GetErrorFn)(void);
    static const GetErrorFn sGetError = reinterpret_cast<GetErrorFn>(SDL_GL_GetProcAddress("glGetError"));
    if (!sGetError || !SDL_GL_GetCurrentContext())
    {
        return;
    }
    for (int i = 0; i < 8; i++)
    {
        const unsigned int code = sGetError();
        if (code == 0)
        {
            return;
        }
        static unsigned int sTold; // each kind once: 0x0500 to 0x0507
        const unsigned int bit = 1u << (code & 31);
        if ((sTold & bit) == 0)
        {
            sTold |= bit;
            LogLine("[render3d] OpenGL error 0x%04x%s%s\n", code, code == 0x0505 ? " (out of memory)" : "",
                    PortPass3D::VulkanOnly() ? " (left by the game's own frame: the 3D picture is Vulkan's)" : "");
        }
    }
}

// The displays of the car he got into: which the model has, then, once they have had the time to warm up, how they are drawn.
void DiagDisplays(const Car* pCar)
{
    static const Car* sCar;
    static Uint64 sSince;
    static bool sTold;
    if (pCar != sCar)
    {
        sCar = pCar;
        sSince = SDL_GetTicks();
        sTold = false;
        PortModels3DDraw::TubesDrawn(true);
    }
    if (!pCar || sTold || SDL_GetTicks() - sSince < 4000)
    {
        return;
    }
    sTold = true;
    const int number = static_cast<int>(pCar->mCarInfoIdx);
    const int model = PortModels3D::FindCar(number);
    char has[160], drawn[160];
    PortModels3DDraw::TubeNames(model >= 0 ? PortModels3DDraw::TubesOf(model) : 0u, has, sizeof(has));
    PortModels3DDraw::TubeNames(PortModels3DDraw::TubesDrawn(true), drawn, sizeof(drawn));
    LogLine("[render3d] car %d: displays %s; drawn %s, lit %.2f, map picture %s%s, radio station %d, view %s\n", number, has, drawn,
            KeptState(sCarSteer, pCar).mTubes, PortModels3DDraw::TubeMapThere() ? "there" : "none", bStartNetworkGame ? " (network game)" : "",
            PortPauseMenu::StationNow(), !sTppOn ? "top-down" : (EyeViewNow() ? "first person" : "behind the back"));
}

// Once a frame, in every view.
void DiagFrame()
{
    static Uint64 sLast, sFrom;
    static int sFrames, sSlow, sStalls;
    static float sWorst;
    const Uint64 now = SDL_GetTicksNS();
    const float took = sLast ? static_cast<float>(now - sLast) * 1e-9f : 0.0f;
    sLast = now;
    const Ped* pPed = gGame_0x40 && gGame_0x40->mDrawPlayer ? gGame_0x40->mDrawPlayer->GetCameraModePed() : nullptr;
    DiagDisplays(pPed ? pPed->mCar : nullptr);
    if (!sFrom)
    {
        sFrom = now;
        return;
    }
    sFrames++;
    sSlow += took > 0.05f;
    sWorst = std::max(sWorst, took);
    if (took > kDiagStall && sStalls < kDiagStalls)
    {
        sStalls++;
        LogLine("[render3d] stall: one frame took %.1f s%s\n", took, sStalls == kDiagStalls ? " (the last one told)" : "");
    }
    const float span = static_cast<float>(now - sFrom) * 1e-9f;
    static bool sFirst = true;          // the first line early: many a report is of a short game
    if (span < (sFirst ? 10.0f : kDiagEvery))
    {
        return;
    }
    sFirst = false;
    const Sprite* pSprite = pPed ? (pPed->mCar ? pPed->mCar->mCarSprite : pPed->GetSprite()) : nullptr;
    LogLine("[render3d] state: %.0f frames a second, worst frame %.0f ms, %d of %d over 50 ms; %s, view %s, scale %.2f, hour %.1f, at %.1f %.1f %.1f%s\n",
            static_cast<float>(sFrames) / span, sWorst * 1000.0f, sSlow, sFrames, PortPass3D::VulkanOnly() ? "Vulkan" : "OpenGL",
            !sTppOn ? "top-down" : (EyeViewNow() ? "first person" : "behind the back"), PortPass3D::RenderScale(), PortDayNight::Hour(),
            pSprite ? ToF(pSprite->mXy.x) : 0.0f, pSprite ? ToF(pSprite->mXy.y) : 0.0f, pSprite ? ToF(pSprite->mZpos) : 0.0f,
            pPed && pPed->mCar ? ", in a car" : "");
    DiagGlErrors();
    sFrom = now;
    sFrames = sSlow = 0;
    sWorst = 0.0f;
}
