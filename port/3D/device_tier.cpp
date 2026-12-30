#include "device_tier.hpp"

#include "device_bench.hpp"
#include "gpu_name.hpp"
#include "registry.hpp"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace PortDeviceTier
{
namespace
{
// The registry's values (the screen section, next to the 3D view's own).
const char* const kSettingKey = "port_tier";         // the QUALITY row: 0 AUTO, 1..4, 5 FULL
const char* const kAutoKey = "port_tier_auto";       // the measured tier + 1 (5 FULL); 0 not measured
const char* const kIdKey = "port_tier_id";           // which GPU and which version of the test kAutoKey is of
const char* const kCeilingKey = "port_tier_ceiling"; // the highest tier play allowed + 1; 0 no limit
const char* const kFillKey = "port_tier_fill";       // the measurement, for the log and a report
const char* const kDrawsKey = "port_tier_draws";

// Raised when the test or the thresholds change: every device measures again.
const int kBenchVersion = 3;

// The thresholds. The fill score is taken against the screen: how many times a second the device shades its own
// screen with the reference shader ("screens a second"), because a phone with twice the pixels needs twice the fill
// for the same picture. kRef* are the Mi 9 Lite's numbers (Adreno 616, 1080x2340), the phone the low profile was
// tuned on.
// Measured on that phone (turn 1048, four first starts): 31, 28, 27, 26 screens a second and 277, 285, 269, 281
// thousand draws a second. REG2_3D_TIER_REF="<screens>,<draws>" replaces them; the log line of the first start has
// the device's own numbers.
const float kRefScreens = 28.0f;
const float kRefDraws = 280.0f;
// A tier needs this many times the reference: MEDIUM, HIGH, ULTRA.
#if defined(__ANDROID__)
const float kFillNeed[3] = {2.5f, 6.0f, 12.0f};
#else
// A desktop is held to 60 frames a second, not a phone's 30. Measured on an integrated Radeon 610M (turn 1089): 296
// screens a second, HIGH 67 to 80 frames a second at 1080p, ULTRA 24 to 29, the full defaults 18 to 28.
const float kFillNeed[3] = {2.5f, 6.0f, 24.0f};
#endif
// From here a desktop needs no tier: FULL.
const float kFillFull = 48.0f;
const int kFull = kTierCount;
const float kDrawsNeed[3] = {1.2f, 1.7f, 2.5f};
const int kRamNeedMb[3] = {0, 3400, 5400}; // "4 GB" and "6 GB" phones report a little less

struct Knob
{
    const char* mName;
    const char* mValue[kTierCount];
};

// Each switch a tier sets, on a phone as on a desktop (REG2_3D_TIER=low there is the phone's picture). A reach of 0 is
// "no cut". Turn 1087: every tier has the PC's own shaders and its lighting, the sun's and the lamps' shadows, the
// occlusion and the glints with it; a tier says only how much of it: how large the maps, how many lights, taps and
// steps. The cut-down shaders (REG2_LOW) are left for a driver that does not build the full ones (ForceLowProfile).
// Turn 1096: and for a phone of the LOW tier with MODERN LIGHTING off (SimpleShaders).
const Knob kKnobs[] = {
    {"REG2_3D_SHADOWSIZE", {"1024", "1024", "2048", "4096"}},
    {"REG2_3D_NEARSHADOWSIZE", {"512", "512", "1024", "2048"}},
    {"REG2_3D_LAMPSHADOWSIZE", {"256", "256", "512", "512"}},
    // How often a second the near map is drawn again for what moves in it: a second walk over every car and body.
    {"REG2_3D_NEARSHADOWHZ", {"20", "30", "30", "160"}},
    {"REG2_3D_SHADOWSNAP", {"16", "16", "8", "4"}},
    {"REG2_3D_DYNLIGHTS", {"16", "32", "48", "128"}},
    {"REG2_3D_LAMPSLOTS", {"2", "2", "4", "8"}},
    {"REG2_3D_PCF", {"1", "1", "1", "2"}},
    {"REG2_3D_SKYSTEPS", {"8", "8", "8", "16"}},
    {"REG2_3D_SKYOCT", {"3", "3", "3", "5"}},
    {"REG2_3D_FOGSTEPS", {"1", "1", "1", "4"}},
    {"REG2_3D_CLOUDSHADOW", {"1", "1", "1", "1"}},
    {"REG2_3D_BUMP", {"0", "0", "1", "1"}},
    {"REG2_3D_WATERREFLECT", {"0", "0", "0", "1"}},
    {"REG2_3D_POST", {"0", "0", "0", "1"}},
    {"REG2_3D_HDR", {"0", "0", "0", "1"}},
    {"REG2_3D_GATHER", {"0", "0", "0", "1"}},
    // Vulkan alone: its gather takes the OpenGL pass's number of samples and sends no rays through the scene.
    {"REG2_3D_GATHERLITE", {"1", "1", "1", "1"}},
    {"REG2_3D_SOFTFX", {"0", "0", "0.35", "0.35"}},
    {"REG2_3D_CLEARGLASS", {"0", "0", "6", "15"}},
    {"REG2_3D_CLUSTER", {"64", "64", "32", "32"}},
    {"REG2_3D_WORLDFAR", {"120", "150", "200", "0"}},
    {"REG2_3D_MODELREACH", {"100", "120", "160", "0"}},
    {"REG2_3D_TREEREACH", {"90", "110", "150", "0"}},
    {"REG2_3D_MESHLOD", {"20", "25", "40", "0"}},
    // Where the coarse copies of the models start (models3d_lod.inl): about a pixel off at the tier's render scale.
    {"REG2_3D_LOD", {"5", "8", "auto", "auto"}},
    {"REG2_3D_FXREACH", {"60", "80", "120", "200"}},
    {"REG2_3D_FXCOUNT", {"900", "1500", "2500", "4096"}},
    // The 3D target's size, of the frame: where the frame-time controller starts and how far it may go either way.
    {"REG2_3D_RENDERSCALE_START", {"0.4", "0.6", "0.75", "1.0"}},
    {"REG2_3D_RENDERSCALE_MAX", {"0.5", "0.75", "1.0", "1.0"}},
    {"REG2_3D_RENDERSCALE_MIN", {"0.25", "0.4", "0.5", "0.6"}},
    {"REG2_3D_ADAPT", {"1", "1", "1", "1"}},
#if defined(__ANDROID__)
    {"REG2_3D_ADAPT_HI", {"35", "35", "35", "35"}},
    {"REG2_3D_ADAPT_LO", {"24", "24", "24", "24"}},
#else
    // 45 frames a second at least; a frame on time on a 60 Hz screen (16.7 ms) counts as calm.
    {"REG2_3D_ADAPT_HI", {"22", "22", "22", "22"}},
    {"REG2_3D_ADAPT_LO", {"17.5", "17.5", "17.5", "17.5"}},
#endif
};

const char* const kNames[kTierCount] = {"LOW", "MEDIUM", "HIGH", "ULTRA"};

int sTier = -1;
bool sAutomatic;
bool sFull; // measured: fast enough for no tier
int sLimit = kFull; // the most AUTO gives this GPU
bool sStarted;

int ClampTier(int tier)
{
    return tier < kLow ? kLow : (tier > kUltra ? kUltra : tier);
}

// -1: not a tier's name.
int ParseTier(const char* pText)
{
    for (int i = 0; i < kTierCount; i++)
    {
        if (SDL_strcasecmp(pText, kNames[i]) == 0)
        {
            return i;
        }
    }
    if (pText[0] >= '1' && pText[0] <= '4' && !pText[1])
    {
        return pText[0] - '1';
    }
    return -1;
}

// Which GPU and which test a stored result belongs to: a card moved to another phone, or an update with a new test,
// measures again.
int DeviceId(const char* pGpu)
{
    unsigned hash = 2166136261u;
    for (const char* p = pGpu; *p; p++)
    {
        hash = (hash ^ static_cast<unsigned char>(*p)) * 16777619u;
    }
    hash = (hash ^ static_cast<unsigned>(kBenchVersion)) * 16777619u;
    const int id = static_cast<int>(hash & 0x7fffffffu);
    return id ? id : 1;
}

int Classify(const PortDeviceBench::Result& bench, int width, int height, int ramMb)
{
    float refScreens = kRefScreens;
    float refDraws = kRefDraws;
    if (const char* pRef = getenv("REG2_3D_TIER_REF"))
    {
        float screens = 0.0f, draws = 0.0f;
        if (sscanf(pRef, "%f,%f", &screens, &draws) == 2 && screens > 0.0f && draws > 0.0f)
        {
            refScreens = screens;
            refDraws = draws;
        }
    }
    const float megapixels = static_cast<float>(width) * static_cast<float>(height) * 1e-6f;
    const float screens = megapixels > 0.0f ? bench.mFill / megapixels : 0.0f;
    int byFill = kLow, byDraws = kLow, byRam = kLow;
    for (int i = 0; i < 3; i++)
    {
        if (screens >= refScreens * kFillNeed[i])
        {
            byFill = i + 1;
        }
        if (bench.mDraws >= refDraws * kDrawsNeed[i])
        {
            byDraws = i + 1;
        }
        if (ramMb <= 0 || ramMb >= kRamNeedMb[i])
        {
            byRam = i + 1;
        }
    }
    int tier = byFill < byDraws ? byFill : byDraws;
    tier = tier < byRam ? tier : byRam;
    fprintf(stderr,
            "[tier] measured \"%s\": fill %.0f Mpx/s = %.0f screens/s of %dx%d (%s), %.0fk draws/s (%s), %d MB (%s), %d "
            "cores; reference %.0f screens/s, %.0fk draws/s\n",
            bench.mGpu, bench.mFill, screens, width, height, kNames[byFill], bench.mDraws, kNames[byDraws], ramMb,
            kNames[byRam], SDL_GetNumLogicalCPUCores(), refScreens, refDraws);
#if !defined(__ANDROID__)
    if (tier == kUltra && screens >= refScreens * kFillFull)
    {
        return kFull;
    }
#endif
    return tier;
}

void Apply(int tier)
{
    for (const Knob& knob : kKnobs)
    {
        // Not over a value somebody set (env.txt on a phone, the shell elsewhere).
        SDL_setenv_unsafe(knob.mName, knob.mValue[tier], 0);
    }
}

void Start(const GLFuncs& gl)
{
    if (sStarted)
    {
        return; // a context made again keeps the first one's answer: the switches are read once
    }
    sStarted = true;

    const char* pEnv = getenv("REG2_3D_TIER");
    bool measure = false;
    if (pEnv && *pEnv)
    {
        if (SDL_strcasecmp(pEnv, "off") == 0 || strcmp(pEnv, "0") == 0)
        {
            fprintf(stderr, "[tier] off (REG2_3D_TIER): the build's own defaults\n");
            return;
        }
        const int tier = ParseTier(pEnv);
        if (tier >= 0)
        {
            sTier = tier;
            Apply(sTier);
            fprintf(stderr, "[tier] %s (REG2_3D_TIER)\n", kNames[sTier]);
            return;
        }
        if (SDL_strcasecmp(pEnv, "full") == 0)
        {
            fprintf(stderr, "[tier] FULL (REG2_3D_TIER)\n");
            return;
        }
        // "auto", "bench": measure now, whatever is stored.
        measure = true;
    }

    const int setting = gRegistry.Get_Screen_Setting(kSettingKey, 0);
    if (!measure && setting >= 1 && setting <= kTierCount)
    {
        sTier = setting - 1;
        Apply(sTier);
        fprintf(stderr, "[tier] %s (the QUALITY setting)\n", kNames[sTier]);
        return;
    }

    if (!measure && setting > kTierCount && setting < kSettingCount)
    {
        fprintf(stderr, "[tier] FULL (the QUALITY setting)\n");
        return;
    }

    sAutomatic = true;
    const char* pGpu = reinterpret_cast<const char*>(gl.glGetString(GL_RENDERER));
    const int id = DeviceId(pGpu ? pGpu : "?");
    int stored = gRegistry.Get_Screen_Setting(kAutoKey, 0);
#if !defined(__ANDROID__)
    // Turn 1118: ULTRA adds the light gather, the half-float picture and the mirror in the water at the full size: half the frames of
    // HIGH on an integrated Radeon 610M. A GPU in the processor gets it only from the player's own hand.
    if (pGpu && PortGpuName::Integrated(pGpu))
    {
        sLimit = kHigh;
        if (stored > kHigh + 1)
        {
            fprintf(stderr, "[tier] an integrated GPU: HIGH, not the stored %s\n", stored == kFull + 1 ? "FULL" : kNames[kUltra]);
            stored = kHigh + 1;
            gRegistry.Set_Screen_Setting(kAutoKey, stored);
        }
    }
#endif
    const bool storedHere = !measure && gRegistry.Get_Screen_Setting(kIdKey, 0) == id;
    if (storedHere && stored == kFull + 1 && stored < kSettingCount)
    {
        sFull = true;
        fprintf(stderr, "[tier] FULL (measured on an earlier start: fill %d Mpx/s, %dk draws/s)\n",
                gRegistry.Get_Screen_Setting(kFillKey, 0), gRegistry.Get_Screen_Setting(kDrawsKey, 0));
        return;
    }
    if (storedHere && stored >= 1 && stored <= kTierCount)
    {
        sTier = stored - 1;
        Apply(sTier);
        fprintf(stderr, "[tier] %s (measured on an earlier start: fill %d Mpx/s, %dk draws/s; ceiling %d)\n",
                kNames[sTier], gRegistry.Get_Screen_Setting(kFillKey, 0), gRegistry.Get_Screen_Setting(kDrawsKey, 0),
                gRegistry.Get_Screen_Setting(kCeilingKey, 0));
        return;
    }

    GLint viewport[4] = {0, 0, 0, 0};
    gl.glGetIntegerv(GL_VIEWPORT, viewport);
    int width = viewport[2], height = viewport[3];
    if (const SDL_DisplayMode* pMode = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay()))
    {
        // On a phone the game's frame is the display's.
        if (pMode->w > 0 && pMode->h > 0 && (width <= 1 || height <= 1))
        {
            width = pMode->w;
            height = pMode->h;
        }
    }
    if (width <= 1 || height <= 1)
    {
        width = 2340;
        height = 1080;
    }
    const PortDeviceBench::Result bench = PortDeviceBench::Run(gl);
    if (!bench.mOk)
    {
        // Nothing stored: the next start tries again.
        sTier = kLow;
        Apply(sTier);
        fprintf(stderr, "[tier] LOW (the measurement did not run on \"%s\")\n", bench.mGpu);
        return;
    }
    int found = Classify(bench, width, height, SDL_GetSystemRAM());
    if (found > sLimit)
    {
        found = sLimit;
        fprintf(stderr, "[tier] an integrated GPU: no higher than %s\n", kNames[found]);
    }
    gRegistry.Set_Screen_Setting(kAutoKey, found + 1);
    gRegistry.Set_Screen_Setting(kIdKey, id);
    gRegistry.Set_Screen_Setting(kCeilingKey, 0);
    gRegistry.Set_Screen_Setting(kFillKey, static_cast<int>(bench.mFill));
    gRegistry.Set_Screen_Setting(kDrawsKey, static_cast<int>(bench.mDraws));
    fprintf(stderr, "[tier] %s (measured now in %.0f + %.0f ms)\n", found == kFull ? "FULL" : kNames[found],
            bench.mFillMs, bench.mDrawsMs);
    if (found == kFull)
    {
        sFull = true;
        return;
    }
    sTier = found;
    Apply(sTier);
}

// Before main: the renderer finds the hook set when its context comes up.
const struct Hook
{
    Hook()
    {
        PortDeviceBench::gStartHook = &Start;
    }
} sHook;

// The play's verdict: seconds of trouble and seconds of ease, counted against each other.
int sSlow;
int sFast;
bool sVerdict; // one change a run
#if defined(__ANDROID__)
const int kSlowSeconds = 30;
#else
const int kSlowSeconds = 15;
#endif

// The relief (UpdateRelief): what a slow second takes at once.
bool sRelief;
bool sReliefKept; // it was given back once and the frames were slow again: it stays for this run
int sReliefSlow;
int sReliefCalm;

void StoreAuto(int tier, int ceiling, const char* pWhy, float avgMs)
{
    sVerdict = true;
    gRegistry.Set_Screen_Setting(kAutoKey, tier + 1);
    if (ceiling >= 0)
    {
        gRegistry.Set_Screen_Setting(kCeilingKey, ceiling + 1);
    }
    fprintf(stderr, "[tier] the next start is %s, not %s: %s (frame %.1f ms)\n", kNames[tier], kNames[sTier], pWhy, avgMs);
}
} // namespace

bool Relief()
{
    return sRelief;
}

int ReliefLights(int budget, int group)
{
    if (!sRelief)
    {
        return budget;
    }
    const int third = budget / 3 / group * group;
    return third < group ? group : third;
}

void UpdateRelief(float avgMs, float hiMs, float loMs, bool fullPicture)
{
    if (sTier < 0)
    {
        return;
    }
    if (!sRelief)
    {
        sReliefSlow = avgMs > hiMs ? sReliefSlow + 1 : 0;
        if (sReliefSlow >= 2)
        {
            sRelief = true;
            sReliefCalm = 0;
            fprintf(stderr, "[tier] slow frames (%.1f ms): fewer lights, clear windows and near shadow updates\n", avgMs);
        }
        return;
    }
    sReliefCalm = fullPicture && avgMs < loMs ? sReliefCalm + 1 : 0;
    if (sReliefCalm >= 20 && !sReliefKept)
    {
        sRelief = false;
        sReliefKept = true;
        sReliefSlow = 0;
        fprintf(stderr, "[tier] calm frames (%.1f ms): every light is back\n", avgMs);
    }
}

bool SimpleShaders()
{
#if defined(__ANDROID__)
    return sTier == kLow && gRegistry.Get_Screen_Setting("port_3d_shaders", 0) == 0;
#else
    return false;
#endif
}

int Current()
{
    return sTier;
}

const char* Name(int tier)
{
    return tier >= 0 && tier < kTierCount ? kNames[tier] : "-";
}

bool Automatic()
{
    return sAutomatic && sTier >= 0;
}

bool AutomaticFull()
{
    return sFull;
}

int Setting()
{
    const int value = gRegistry.Get_Screen_Setting(kSettingKey, 0);
    return value < 0 || value >= kSettingCount ? 0 : value;
}

void SetSetting(int value)
{
    value = value < 0 || value >= kSettingCount ? 0 : value;
    gRegistry.Set_Screen_Setting(kSettingKey, value);
    if (value == 0)
    {
        // AUTO chosen again: what play decided is forgotten and the next start measures.
        gRegistry.Set_Screen_Setting(kAutoKey, 0);
        gRegistry.Set_Screen_Setting(kCeilingKey, 0);
    }
}

void NoteWindow(float avgMs, float hiMs, float loMs, float scale, float minScale, float maxScale, float reach,
                float minReach)
{
    if (!Automatic() || sVerdict)
    {
        return;
    }
    // One lever at its floor is enough: the controller puts back the one that did not help.
    const bool atFloor = scale <= minScale + 0.01f || reach <= minReach + 0.01f;
    const bool atTop = scale >= maxScale - 0.01f && reach >= 0.99f && !sRelief;
    // Slow: well over the mark that already made the controller give everything it has.
    if (atFloor && avgMs > hiMs * 1.15f)
    {
        sSlow++;
        sFast = 0;
    }
    else if (sSlow > 0 && avgMs <= hiMs)
    {
        sSlow--;
    }
    // Fast: under the low mark with a quarter to spare, nothing given up. One slow second costs ten fast ones.
    if (atTop && avgMs < loMs * 0.75f)
    {
        sFast++;
    }
    else if (avgMs > hiMs)
    {
        sFast = sFast > 10 ? sFast - 10 : 0;
    }
    if (sSlow >= kSlowSeconds && sTier > kLow)
    {
        StoreAuto(sTier - 1, sTier - 1, "slow with the smallest picture and the shortest reach", avgMs);
        return;
    }
    if (sFast >= 120 && sTier < kUltra && sTier < sLimit)
    {
        const int ceiling = gRegistry.Get_Screen_Setting(kCeilingKey, 0);
        if (ceiling >= 1 && sTier + 1 > ceiling - 1)
        {
            sVerdict = true; // the tier above was tried on this device and was too much
            return;
        }
        StoreAuto(sTier + 1, -1, "two minutes of fast frames with the full picture", avgMs);
    }
}

void NoteFullShadersFailed()
{
    if (!Automatic() || sTier <= kMedium)
    {
        return;
    }
    StoreAuto(kMedium, kMedium, "the full shaders did not build on this driver", 0.0f);
}
} // namespace PortDeviceTier
