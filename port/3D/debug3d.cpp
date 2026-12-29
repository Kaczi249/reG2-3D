#include "debug3d.hpp"

#include "models3d_draw.hpp"
#include "pass3d.hpp"
#include "world3d.hpp"
#include "world3d_capture.hpp"

#include "Draw.hpp"
#include "Frontend.hpp"
#include "frame3d.hpp"
#include "gtx_0x106C.hpp"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

namespace PortDebug3D
{
namespace
{
bool sOn;           // REG2_3D_DEBUGMENU, or the key
bool sToggled;      // the key's state, on top of the switch
// The coordinate block starts hidden (it covered the weapon and ammo icon when a weapon was raised); F5 toggles
// it — the one function key neither the game nor the port binds. REG2_3D_COORDS=1 starts with it on, =0 off.
bool sCoordsShown;
bool sCoordsInitialised;
bool sCoordsWasDown;
int sFrame;
int sTelemetryEvery = 30;
int sFramesSinceLine;
float sFpsMin = 0.0f;
float sFpsMax = 0.0f;
float sFpsSum;
int sFpsCount;
float sLastFrameMs;
unsigned long long sLastTick;
bool sHoleDumpDone;
char sJson[4096];
FILE* sTelemetry;
char sTelemetryPath[512];

// The panel's lines: one wchar_t buffer per row, built once per frame.
wchar_t sLines[24][128];

void Line(int row, const char* text)
{
    if (row < 0 || row >= static_cast<int>(sizeof(sLines) / sizeof(sLines[0])))
    {
        return;
    }
    size_t i = 0;
    for (; text[i] && i + 1 < sizeof(sLines[row]) / sizeof(sLines[row][0]); i++)
    {
        sLines[row][i] = static_cast<wchar_t>(static_cast<unsigned char>(text[i]));
    }
    sLines[row][i] = 0;
}

const char* OnOff(const char* pName, bool on)
{
    static char buffers[4][32];
    static int next;
    char* pBuffer = buffers[next++ & 3];
    snprintf(pBuffer, 32, "%s%s", pName, on ? "+" : "-");
    return pBuffer;
}

float CameraYawDegrees(const PortPass3D::Camera& camera)
{
    return atan2f(camera.mFwd.mY, camera.mFwd.mX) * 57.29578f;
}
} // namespace

void BeginFrame()
{
    const bool want = getenv("REG2_3D_DEBUGMENU") != nullptr;
    sOn = want || sToggled;
    if (!sCoordsInitialised)
    {
        sCoordsInitialised = true;
        const char* pCoords = getenv("REG2_3D_COORDS");
        sCoordsShown = pCoords && strcmp(pCoords, "1") == 0;
    }
    if (!getenv("REG2_3D_NOKEY"))
    {
        const bool* pKeys = SDL_GetKeyboardState(nullptr);
        const bool down = pKeys && pKeys[SDL_SCANCODE_F5];
        if (down && !sCoordsWasDown)
        {
            sCoordsShown = !sCoordsShown;
        }
        sCoordsWasDown = down;
    }
    // The telemetry interval: every frame unless REG2_3D_TELEMETRY_EVERY says otherwise.
    if (const char* pEvery = getenv("REG2_3D_TELEMETRY_EVERY"))
    {
        const int every = atoi(pEvery);
        sTelemetryEvery = every > 0 ? every : 1;
    }
    const unsigned long long now = SDL_GetTicksNS();
    if (sLastTick)
    {
        sLastFrameMs = static_cast<float>(now - sLastTick) / 1.0e6f;
        const float fps = sLastFrameMs > 0.0f ? 1000.0f / sLastFrameMs : 0.0f;
        sFpsSum += fps;
        sFpsCount++;
        sFpsMin = (sFpsMin == 0.0f || fps < sFpsMin) ? fps : sFpsMin;
        sFpsMax = fps > sFpsMax ? fps : sFpsMax;
    }
    sLastTick = now;
    sFrame++;
}

// The coordinates frame: where the view stands and where it looks. Hidden by default (F5 shows/hides it): it used
// to sit under the weapon icon and cover the weapon and ammo when one was raised. It now sits in the lower right,
// clear of the HUD.
void DrawCoords()
{
    if (!PortFrame3D::TppActive() || !sCoordsShown)
    {
        return;
    }
    float x = 0.0f, y = 0.0f, z = 0.0f;
    const bool hasFocus = PortFrame3D::Focus(&x, &y, &z);
    const PortPass3D::Camera& camera = PortPass3D::GetCamera();
    // The heading the game itself uses: 0 looks along +y (north), 90 along +x (east), so the compass names match the
    // minimap's N. The pitch is the camera's own tilt (negative looks down).
    float heading = PortFrame3D::CameraYaw() * 57.29578f;
    while (heading < 0.0f)
    {
        heading += 360.0f;
    }
    while (heading >= 360.0f)
    {
        heading -= 360.0f;
    }
    static const char* const kCompass[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    const char* pCompass = kCompass[static_cast<int>(heading / 45.0f + 0.5f) & 7];
    const float pitch = asinf(camera.mFwd.mZ) * 57.29578f;  // negative looks down, as the camera tilts
    char text[128];
    int rows = 0;
    if (hasFocus)
    {
        // The cell and level the player stands in (the integer parts) and the position to the centimetre: that is
        // what goes into REG2_3D_CAMAT or a report.
        snprintf(text, sizeof(text), "cell %d,%d lvl %d  pos %.2f %.2f %.2f", static_cast<int>(floorf(x)),
                 static_cast<int>(floorf(y)), static_cast<int>(floorf(z)), x, y, z);
        Line(16 + rows++, text);
    }
    {
        const PortPass3D::Camera& camNow = PortPass3D::GetCamera();
        snprintf(text, sizeof(text), "yaw %.0f %s  pitch %.1f  eye %.2f %.2f %.2f", heading, pCompass, pitch,
                 camNow.mEye.mX, camNow.mEye.mY, camNow.mEye.mZ);
        Line(16 + rows++, text);
    }
    // What the reticle in the middle of the screen is on: the cell, level, side and the map's own tile number of the
    // nearest face, then the face itself — the block face it belongs to (a fill or the map's own face), the map's
    // word and the block's shape there, the fill record that painted it and the block's four walls and lid. "There
    // is a black rectangle on the wall" cannot be acted on; "cell 178,103 lvl 4 side 3 tile 596, no fill" can.
    // REG2_3D_COORDS=0 turns the whole block off.
    PortWorld3D::PickResult see;
    if (PortWorld3D::PickAt(0.5f, 0.5f, &see))
    {
        static const char* const kSide[8] = {"+x", "-x", "+y", "-y", "+z", "-z", "?", "?"};
        const float ax = fabsf(see.mNormal[0]), ay = fabsf(see.mNormal[1]), az = fabsf(see.mNormal[2]);
        const int axis = ax > ay && ax > az ? 0 : (ay > az ? 1 : 2);
        const float along = axis == 0 ? see.mNormal[0] : (axis == 1 ? see.mNormal[1] : see.mNormal[2]);
        const int side = axis * 2 + (along < 0.0f ? 1 : 0);
        snprintf(text, sizeof(text), "see %d,%d lvl %d %s tile %d%s%s%.2f", static_cast<int>(floorf(see.mPoint[0])),
                 static_cast<int>(floorf(see.mPoint[1])), static_cast<int>(floorf(see.mPoint[2])), kSide[side & 7],
                 see.mTileNumber, see.mAlpha ? " cut" : "", see.mBake ? " FILL" : " map", see.mDistance);
        Line(16 + rows++, text);
        static const char* const kFace[7] = {"left", "right", "top", "bottom", "lid", "under", "diag"};
        const char* pShape = see.mSlope == 0 || see.mSlope == 0xFC ? "flat"
                             : see.mSlope < 0xB4                    ? "ramp"
                             : see.mSlope < 0xD4                    ? "diag"
                                                                    : "part";
        snprintf(text, sizeof(text), "block %d,%d lvl %d  face %s  shape %02x %s  word %04x%s", see.mBlock[0],
                 see.mBlock[1], see.mBlock[2], kFace[see.mSide & 7], see.mSlope, pShape, see.mMapWord,
                 see.mOneSided ? " 1side" : "");
        Line(16 + rows++, text);
        if (see.mHasFill)
        {
            snprintf(text, sizeof(text), "fill tile %d rot %d flip %d  %s", see.mFillTile, see.mFillRotation,
                     see.mFillFlip, see.mFillKind[0] ? see.mFillKind : "-");
        }
        else
        {
            snprintf(text, sizeof(text), "fill none");
        }
        Line(16 + rows++, text);
        const unsigned short lw = PortWorld3D::LookupMapWord(see.mBlock[0], see.mBlock[1], see.mBlock[2], 0);
        const unsigned short rw = PortWorld3D::LookupMapWord(see.mBlock[0], see.mBlock[1], see.mBlock[2], 1);
        const unsigned short tw = PortWorld3D::LookupMapWord(see.mBlock[0], see.mBlock[1], see.mBlock[2], 2);
        const unsigned short bw = PortWorld3D::LookupMapWord(see.mBlock[0], see.mBlock[1], see.mBlock[2], 3);
        const unsigned short dw = PortWorld3D::LookupMapWord(see.mBlock[0], see.mBlock[1], see.mBlock[2], 4);
        snprintf(text, sizeof(text), "L %04x R %04x T %04x B %04x lid %04x", lw, rw, tw, bw, dw);
        Line(16 + rows++, text);
    }
    for (int i = 0; i < rows; i++)
    {
        // Right-aligned against the HUD's own 640-pixel layout, under the clock and money, clear of the health bars
        // and the minimap. The width comes from the game's own font table so the lines cannot run off the screen.
        const s32 width = Frontend::GetMaxTextWidth(sLines[16 + i], static_cast<u16>(gStyleTextFont));
        const s32 x = 640 - 8 - width;
        DrawStringScaled(sLines[16 + i], x, 320 + i * 17, gStyleTextFont);
    }
}

// The 3D view's notice to the player (PortFrame3D::NoticeLine: the 3D view does not work on this machine, and why),
// centred in the upper half of the HUD's 640x480 layout. A line too wide for it loses its end.
void DrawNotice()
{
    for (int row = 0; row < 4; row++)
    {
        const char* pText = PortFrame3D::NoticeLine(row);
        if (!pText || !*pText)
        {
            continue;
        }
        wchar_t line[64];
        size_t length = 0;
        for (; pText[length] && length + 1 < sizeof(line) / sizeof(line[0]); length++)
        {
            line[length] = static_cast<wchar_t>(static_cast<unsigned char>(pText[length]));
        }
        line[length] = 0;
        s32 width = Frontend::GetMaxTextWidth(line, static_cast<u16>(gStyleTextFont));
        while (width > 620 && length > 1)
        {
            line[--length] = 0;
            width = Frontend::GetMaxTextWidth(line, static_cast<u16>(gStyleTextFont));
        }
        DrawStringScaled(line, (640 - width) / 2, 130 + row * 18, gStyleTextFont);
    }
}

void DrawOverlay()
{
    DrawNotice();
    DrawCoords();
    if (!sOn)
    {
        return;
    }
    const PortWorld3D::Stats world = PortWorld3D::GetStats();
    const PortPass3D::Camera& camera = PortPass3D::GetCamera();
    const float fps = sFpsCount ? sFpsSum / static_cast<float>(sFpsCount) : 0.0f;
    // Short lines on purpose: the HUD's font is wide, and a line that wraps is a line that hides the next one.
    int row = 0;
    char text[72];
    Line(row++, "3D DEBUG");
    snprintf(text, sizeof(text), "world %db %dd %dx %.2fms", world.mBatches, world.mDrawn, world.mDropped,
             world.mDrawMs);
    Line(row++, text);
    snprintf(text, sizeof(text), "shadow %dd %dx %.2fms", world.mShadowDrawn, world.mShadowDropped, world.mShadowMs);
    Line(row++, text);
    snprintf(text, sizeof(text), "tri %d  tiles %d (%d unres %d flat)", world.mTriangles, world.mTiles,
             world.mTileUnresolved, world.mTileFlat);
    Line(row++, text);
    snprintf(text, sizeof(text), "HOLES %d solid, no geom", world.mHoles);
    Line(row++, text);
    snprintf(text, sizeof(text), "models %d  no-tex batches %d", PortModels3DDraw::Count(), world.mUntexturedBatches);
    Line(row++, text);
    snprintf(text, sizeof(text), "cam %.1f %.1f %.1f", camera.mEye.mX, camera.mEye.mY, camera.mEye.mZ);
    Line(row++, text);
    snprintf(text, sizeof(text), "frame %d %.1fms %.0ffps", sFrame, sLastFrameMs, fps);
    Line(row++, text);
    const char* pView = getenv("REG2_3D_DEBUGVIEW");
    snprintf(text, sizeof(text), "view %s", pView && *pView ? pView : "-");
    Line(row++, text);
    snprintf(text, sizeof(text), "%s %s %s %s", OnOff("nocull", getenv("REG2_3D_NOCULL") != nullptr),
             OnOff("occl", getenv("REG2_3D_OCCLUDE") != nullptr),
             OnOff("sprtex", getenv("REG2_3D_SPRITETEX") != nullptr),
             OnOff("pave", getenv("REG2_3D_NOPAVECELLS") == nullptr));
    Line(row++, text);
    for (int i = 0; i < row; i++)
    {
        DrawStringScaled(sLines[i], 8, 40 + i * 18, gStyleTextFont);
    }
}

const char* Json()
{
    const PortWorld3D::Stats world = PortWorld3D::GetStats();
    const PortPass3D::Camera& camera = PortPass3D::GetCamera();
    // The reticle's face goes in the line as well: a telemetry file that names the surface the camera is looking at
    // can be read back after the fact, when the screenshot and the moment are gone.
    char see[320];
    PortWorld3D::PickResult hit;
    if (PortWorld3D::PickAt(0.5f, 0.5f, &hit))
    {
        char fill[96];
        if (hit.mHasFill)
        {
            snprintf(fill, sizeof(fill), "{\"tile\":%d,\"rotation\":%d,\"flip\":%d,\"kind\":\"%s\"}",
                     hit.mFillTile, hit.mFillRotation, hit.mFillFlip, hit.mFillKind);
        }
        else
        {
            snprintf(fill, sizeof(fill), "null");
        }
        snprintf(see, sizeof(see),
                 "{\"point\":[%.2f,%.2f,%.2f],\"normal\":[%.2f,%.2f,%.2f],\"tile\":%d,\"cut\":%d,\"dist\":%.2f,"
                 "\"bake\":%d,\"oneSided\":%d,\"block\":[%d,%d,%d],\"side\":%d,\"mapword\":%d,\"shape\":%d,"
                 "\"fill\":%s}",
                 hit.mPoint[0], hit.mPoint[1], hit.mPoint[2], hit.mNormal[0], hit.mNormal[1], hit.mNormal[2],
                 hit.mTileNumber, hit.mAlpha ? 1 : 0, hit.mDistance, hit.mBake ? 1 : 0, hit.mOneSided ? 1 : 0,
                 hit.mBlock[0], hit.mBlock[1], hit.mBlock[2], hit.mSide, hit.mMapWord, hit.mSlope, fill);
    }
    else
    {
        snprintf(see, sizeof(see), "null");
    }
    snprintf(sJson, sizeof(sJson),
             "{\"frame\":%d,\"ms\":%.2f,\"fps\":%.1f,\"cam\":[%.2f,%.2f,%.2f],\"yaw\":%.1f,\"pitch\":%.1f,"
             "\"world\":{\"batches\":%d,\"drawn\":%d,\"dropped\":%d,\"shadowDrawn\":%d,\"shadowDropped\":%d,"
             "\"triangles\":%d,\"tiles\":%d,\"tileUploaded\":%d,\"tileUnresolved\":%d,\"tileFlat\":%d,"
             "\"untexturedBatches\":%d,\"holes\":%d,\"drawMs\":%.3f,\"shadowMs\":%.3f},"
             "\"see\":%s,\"models\":{\"instances\":%d},\"flags\":{\"nocull\":%d,\"occlude\":%d,\"spritetex\":%d,"
             "\"pave\":%d,\"flat\":%d,\"sprites\":%d}}",
             sFrame, sLastFrameMs, sLastFrameMs > 0.0f ? 1000.0f / sLastFrameMs : 0.0f, camera.mEye.mX, camera.mEye.mY,
             camera.mEye.mZ, CameraYawDegrees(camera), asinf(-camera.mFwd.mZ) * 57.29578f, world.mBatches, world.mDrawn,
             world.mDropped, world.mShadowDrawn, world.mShadowDropped, world.mTriangles, world.mTiles, world.mTileUploaded,
             world.mTileUnresolved, world.mTileFlat, world.mUntexturedBatches, world.mHoles, world.mDrawMs,
             world.mShadowMs, see, PortModels3DDraw::Count(), getenv("REG2_3D_NOCULL") != nullptr,
             getenv("REG2_3D_OCCLUDE") != nullptr, getenv("REG2_3D_SPRITETEX") != nullptr,
             getenv("REG2_3D_NOPAVECELLS") == nullptr, getenv("REG2_3D_FLAT") != nullptr,
             PortModels3DDraw::SpritesInsteadOfModels() ? 1 : 0);
    return sJson;
}

// Turn 797: REG2_3D_MEM=1 — one line every 120 3D frames with what the port's own big allocations hold and the
// process's RSS, so a memory claim can be read off a run instead of estimated from the sources.
void WriteMemory()
{
    static const bool sOn = getenv("REG2_3D_MEM") != nullptr;
    if (!sOn)
    {
        return;
    }
    static int sFrames;
    if ((++sFrames % 120) != 0)
    {
        return;
    }
    double rssMb = 0.0;
    double peakMb = 0.0;
#if defined(__linux__)
    if (FILE* pFile = fopen("/proc/self/status", "r"))
    {
        char line[256];
        while (fgets(line, sizeof(line), pFile))
        {
            unsigned long kb = 0;
            if (sscanf(line, "VmRSS: %lu kB", &kb) == 1)
            {
                rssMb = static_cast<double>(kb) / 1024.0;
            }
            else if (sscanf(line, "VmHWM: %lu kB", &kb) == 1)
            {
                peakMb = static_cast<double>(kb) / 1024.0;
            }
        }
        fclose(pFile);
    }
#endif
    PortWorld3D::MemoryUse world = {};
    PortWorld3D::MemoryStats(&world);
    PortModels3DDraw::SpriteMemory sprites = {};
    PortModels3DDraw::SpriteMemoryStats(&sprites);
    fprintf(stderr,
            "[mem] rss %.0f MB (peak %.0f) | world: %d batches, cpu verts %.1f MB, pick %.1f MB, tiles %.1f MB + bump "
            "%.1f MB, ground/ocean %.2f MB, GL tiles %d (+%d relief), copies %s | sprites: %d entries, art %.1f MB, "
            "strips %.1f MB, %d GL textures\n",
            rssMb, peakMb, world.mBatches, world.mCpuVertices / 1048576.0, world.mPickTris / 1048576.0,
            world.mTilePixels / 1048576.0, world.mTileBumpPixels / 1048576.0, world.mGroundOcean / 1048576.0,
            world.mGlTiles, world.mGlTilesWithBump, world.mCopiesHeld ? "held" : "freed", sprites.mEntries,
            sprites.mSource / 1048576.0, sprites.mStrips / 1048576.0, sprites.mTextures);
}

void WriteTelemetry()
{
    WriteMemory();
    if (!sTelemetry && !sTelemetryPath[0])
    {
        const char* pPath = getenv("REG2_3D_TELEMETRY");
        if (!pPath || !*pPath)
        {
            return;
        }
        snprintf(sTelemetryPath, sizeof(sTelemetryPath), "%s",
                 strcmp(pPath, "1") == 0 ? "reG2-3d-telemetry.jsonl" : pPath);
        sTelemetry = fopen(sTelemetryPath, "a");
        if (!sTelemetry)
        {
            fprintf(stderr, "[debug3d] cannot write telemetry to %s\n", sTelemetryPath);
            return;
        }
    }
    if (!sTelemetry || sTelemetryEvery <= 0 || (++sFramesSinceLine % sTelemetryEvery) != 0)
    {
        return;
    }
    fprintf(sTelemetry, "%s\n", Json());
    fflush(sTelemetry);
}

void WriteHoleCells()
{
    const char* pPath = getenv("REG2_3D_DUMPHOLES");
    if (!pPath || !*pPath || sHoleDumpDone)
    {
        return;
    }
    sHoleDumpDone = true;
    FILE* pFile = fopen(pPath, "w");
    if (!pFile)
    {
        fprintf(stderr, "[debug3d] cannot write hole cells to %s\n", pPath);
        return;
    }
    std::vector<int> cells(PortWorld3D::Holes() * 3 + 3);
    const int found = PortWorld3D::HoleCells(&cells[0], static_cast<int>(cells.size() / 3));
    fprintf(pFile, "level,x,y\n");
    for (int i = 0; i < found; i++)
    {
        fprintf(pFile, "%d,%d,%d\n", cells[i * 3], cells[i * 3 + 1], cells[i * 3 + 2]);
    }
    fclose(pFile);
    fprintf(stderr, "[debug3d] %d solid cells with no geometry written to %s\n", found, pPath);
}
} // namespace PortDebug3D
