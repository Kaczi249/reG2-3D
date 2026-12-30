#include "shader_common.hpp"
#include "device_tier.hpp"

#include "reg2_shaders_text.hpp"
#include "../src/build_id.hpp"

#include <SDL3/SDL.h>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace PortShader
{
namespace
{
// A program of the full profile failed on this machine: the 3D view tries the low one (ForceLowProfile).
bool sLowForced;
// What failed last, for the notice on the screen (NoteFailure).
char sFailure[64];

// Turn 1087: every device compiles the full shaders, a phone too. The low profile is the last resort of a driver that
// does not build them (ForceLowProfile), or REG2_3D_LOW=1 for an A/B measurement.
// Turn 1096: a LOW phone with MODERN LIGHTING off takes it too: 4 frames a second at night became 15 on a Mi 9 Lite.
// Turn 694: the low profile's shaders (REG2_LOW in shader/*.glsl) drop the sun shadow taps, the tile
// relief/parallax, the ambient occlusion lookups, the water wave layers, the lamp specular and the model shader's
// procedural detail — the fragment work a weak driver may refuse.
bool LowProfileOn()
{
    if (sLowForced)
    {
        return true;
    }
    static const bool sLow = [] {
        if (const char* pSwitch = getenv("REG2_3D_LOW"))
        {
            if (*pSwitch)
            {
                return atoi(pSwitch) != 0;
            }
        }
        return PortDeviceTier::SimpleShaders(); // turn 1096
    }();
    return sLow;
}

// The GLSL version header the context needs: the port asks for GLES 3.2 on a GLES driver and for 3.3 core elsewhere.
// The int precision is spelled out on the GLES side as well: the fragment stage's default int precision is mediump
// (16 bits), and the lighting indexes its arrays and bit-tests its group counters with ints. Desktop drivers default
// to highp, phones do not, and a 16-bit index into a 256-light table is how a light loop reads the wrong light.
// Turn 1083: the smooth shadow taps (ShadowTap in core.glsl) need textureGather: an extension of GLSL 3.30, part of GLSL ES
// from 3.10 on.
bool GlesTakes310()
{
    static const bool sTakes = [] {
        typedef const GLubyte*(APIENTRY * GetStringFn)(GLenum);
        const GetStringFn getString = reinterpret_cast<GetStringFn>(SDL_GL_GetProcAddress("glGetString"));
        const char* pVersion = getString ? reinterpret_cast<const char*>(getString(GL_VERSION)) : nullptr;
        int major = 0, minor = 0;
        return pVersion && sscanf(pVersion, "OpenGL ES %d.%d", &major, &minor) == 2 && major * 10 + minor >= 31;
    }();
    return sTakes;
}

std::string VersionHeader(bool es)
{
    // sampler3D too: the 3D view's ambient occlusion (SceneOcclusion in lighting.glsl) samples the top-down view's
    // baked AO volumes, and GLSL ES has no default precision for a 3D sampler.
    std::string header = es ? std::string(GlesTakes310() ? "#version 310 es" : "#version 300 es") + "\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n"
                              "precision highp sampler3D;\n"
                            : "#version 330 core\n#extension GL_ARB_texture_gather : enable\n";
    if (LowProfileOn())
    {
        header += "#define REG2_LOW 1\n";
    }
    // Turn 767: the GL 3D programs compile the Vulkan lighting extras (ambient GI hemisphere, the lamps' bounce and
    // shadow fill, the sun's bounce, the soft graded shadows, the highlight shoulder) behind the runtime weight
    // `uVkLook` (REG2_3D_GLVK, default 1; 0 = the OpenGL look of turns 293/363/371). A program that does not upload
    // the uniform sees 0 and keeps the old picture; the top-down scene shader has its own header and never sees the
    // define at all.
    header += "#define REG2_GL_VKLOOK 1\n";
    return header;
}

// Turn 884: the shader program-binary cache.
//
// Every launch compiled every 3D program from source again: the lighting core is ~2 000 lines of GLSL and a phone's
// GLES driver takes hundreds of milliseconds per program — seconds of frozen picture when the 3D view is entered the
// first time after a launch, every launch. The driver already compiles to its own GPU code: glGetProgramBinary hands
// that out and glProgramBinary loads it back (core in GLES 3.0, desktop GL 4.1, an extension on a 3.3 context), so
// the compiled program is stored once in the per-user folder and loaded on the next launch. The key is a hash of
// everything the program depends on — the version header (REG2_LOW, REG2_GL_VKLOOK), both shader bodies, the
// attribute bindings — plus the driver's own identity strings, so a source change, a switch or a driver update
// misses the cache and compiles again. REG2_3D_SHADERCACHE=0 turns it off, REG2_3D_SHADERCACHE_DIR=<dir> picks the
// folder, REG2_3D_SHADERDBG=1 logs every program's compile or load time.
namespace
{
bool ShaderDebug()
{
    static const bool sOn = getenv("REG2_3D_SHADERDBG") != nullptr;
    return sOn;
}

void HashBytes(std::uint64_t* pHash, const void* pData, size_t size)
{
    const unsigned char* pBytes = static_cast<const unsigned char*>(pData);
    for (size_t i = 0; i < size; i++)
    {
        *pHash ^= pBytes[i];
        *pHash *= 1099511628211ull;
    }
}

std::string CacheDir()
{
    static const std::string sDir = [] {
        const char* pSwitch = getenv("REG2_3D_SHADERCACHE");
        if (pSwitch && *pSwitch && atoi(pSwitch) == 0)
        {
            return std::string();
        }
#if defined(_WIN32)
        // The Windows drivers keep a cache of their own; this one runs only when asked for (REG2_3D_SHADERCACHE=1).
        if (!pSwitch || !*pSwitch)
        {
            return std::string();
        }
#endif
        if (const char* pEnv = getenv("REG2_3D_SHADERCACHE_DIR"))
        {
            if (*pEnv)
            {
                std::string dir(pEnv);
                if (dir[dir.size() - 1] != '/' && dir[dir.size() - 1] != '\\')
                {
                    dir += '/';
                }
                return dir;
            }
        }
        char* pPath = SDL_GetPrefPath("reG2-3D", "shadercache");
        if (!pPath)
        {
            return std::string();
        }
        std::string dir(pPath);
        SDL_free(pPath);
        return dir;
    }();
    return sDir;
}

// The driver can hand out program binaries at all: the three entry points exist and the driver reports a format.
bool CacheUsable(const GLFuncs& gl)
{
    if (!gl.glGetProgramBinary || !gl.glProgramBinary || !gl.glProgramParameteri)
    {
        return false;
    }
    static const bool sFormats = [&gl] {
        GLint formats = 0;
        gl.glGetIntegerv(GL_NUM_PROGRAM_BINARY_FORMATS, &formats);
        return formats > 0;
    }();
    return sFormats;
}

const std::uint64_t kShaderCacheMagic = 0x5245325348434143ull; // "RE2SHCAC"

std::string CachePath(const char* tag, std::uint64_t key)
{
    std::string name(tag ? tag : "program");
    for (size_t i = 0; i < name.size(); i++)
    {
        const char c = name[i];
        if (c == '/' || c == '\\' || c == ' ' || c == ':')
        {
            name[i] = '_';
        }
    }
    char suffix[40];
    snprintf(suffix, sizeof(suffix), "_%016llx.bin", static_cast<unsigned long long>(key));
    return CacheDir() + name + suffix;
}

std::uint64_t ProgramKey(const GLFuncs& gl, bool es, const std::string& vs, const std::string& fs, const char* tag,
                         const char* const* pNames, int attributeCount)
{
    std::uint64_t hash = 1469598103934665603ull;
    HashBytes(&hash, "reG2-3D shader cache 2", 22);
    const unsigned char esByte = es ? 1 : 0;
    HashBytes(&hash, &esByte, 1);
    const std::string header = VersionHeader(es);
    HashBytes(&hash, header.data(), header.size());
    HashBytes(&hash, vs.data(), vs.size());
    HashBytes(&hash, fs.data(), fs.size());
    HashBytes(&hash, tag ? tag : "", tag ? strlen(tag) : 0);
    for (int i = 0; i < attributeCount; i++)
    {
        HashBytes(&hash, pNames[i], strlen(pNames[i]));
        const unsigned char index = static_cast<unsigned char>(i);
        HashBytes(&hash, &index, 1);
    }
    // The driver's identity: a binary made by another driver build or another GLSL compiler is not loaded.
    const GLenum names[3] = {GL_VERSION, GL_VENDOR, GL_RENDERER};
    for (int i = 0; i < 3; i++)
    {
        const char* pText = reinterpret_cast<const char*>(gl.glGetString(names[i]));
        if (pText)
        {
            HashBytes(&hash, pText, strlen(pText));
        }
    }
    return hash;
}

// The guard against a driver that takes a binary and then crashes on it: every start after the first would crash.
// guard.txt says "loading" from the first binary taken until the programs have drawn for a while (CacheProven). A start
// that finds it like that follows a crash: it turns the cache off for this driver, and the file says "off" from then on.
enum GuardState
{
    kGuardUnread,
    kGuardOpen,    // the cache may be used, no binary taken yet
    kGuardLoading, // the file says "loading"
    kGuardProven,
    kGuardOff,
};
GuardState sGuard = kGuardUnread;
std::uint64_t sGuardDriver;
int sGuardFrames;

void WriteGuard(const char* state)
{
    if (FILE* pFile = fopen((CacheDir() + "guard.txt").c_str(), "wb"))
    {
        fprintf(pFile, "%016llx %s\n", static_cast<unsigned long long>(sGuardDriver), state);
        fclose(pFile);
    }
}

// False when the cache is off for this driver.
bool GuardAllows(const GLFuncs& gl)
{
    if (sGuard == kGuardUnread)
    {
        sGuard = kGuardOpen;
        sGuardDriver = 1469598103934665603ull;
        HashBytes(&sGuardDriver, "guard 2", 7);
        const GLenum names[3] = {GL_VERSION, GL_VENDOR, GL_RENDERER};
        for (int i = 0; i < 3; i++)
        {
            const char* pText = reinterpret_cast<const char*>(gl.glGetString(names[i]));
            HashBytes(&sGuardDriver, pText ? pText : "", pText ? strlen(pText) : 0);
        }
        if (FILE* pFile = fopen((CacheDir() + "guard.txt").c_str(), "rb"))
        {
            unsigned long long driver = 0;
            const int read = fscanf(pFile, "%16llx", &driver);
            fclose(pFile);
            if (read == 1 && driver == sGuardDriver)
            {
                fprintf(stderr, "[shader] the last start with cached programs did not finish: the cache is off for this driver\n");
                WriteGuard("off");
                sGuard = kGuardOff;
            }
        }
    }
    return sGuard != kGuardOff;
}

// Loads a cached binary into a fresh program; false when the file is missing or the driver rejects the binary.
bool LoadBinary(const GLFuncs& gl, const std::string& path, std::uint64_t key, Program* pProgram)
{
    FILE* pFile = fopen(path.c_str(), "rb");
    if (!pFile)
    {
        return false;
    }
    std::uint64_t magic = 0, fileKey = 0;
    std::uint32_t format = 0, length = 0;
    const bool headerOk = fread(&magic, sizeof(magic), 1, pFile) == 1 && fread(&fileKey, sizeof(fileKey), 1, pFile) == 1 &&
                          fread(&format, sizeof(format), 1, pFile) == 1 && fread(&length, sizeof(length), 1, pFile) == 1;
    if (!headerOk || magic != kShaderCacheMagic || fileKey != key || length == 0 || length > (64u << 20))
    {
        fclose(pFile);
        return false;
    }
    std::vector<unsigned char> bytes(length);
    const bool readOk = fread(&bytes[0], 1, length, pFile) == length;
    fclose(pFile);
    if (!readOk)
    {
        return false;
    }
    if (sGuard != kGuardLoading)
    {
        sGuard = kGuardLoading;
        sGuardFrames = 0;
        WriteGuard("loading");
    }
    const GLuint id = gl.glCreateProgram();
    gl.glProgramBinary(id, static_cast<GLenum>(format), &bytes[0], static_cast<GLsizei>(length));
    GLint ok = 0;
    gl.glGetProgramiv(id, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        // A stale or foreign binary: drop the program and the file, the caller compiles from source.
        gl.glDeleteProgram(id);
        remove(path.c_str());
        return false;
    }
    pProgram->mId = id;
    pProgram->mOk = true;
    return true;
}

void SaveBinary(const GLFuncs& gl, const std::string& path, std::uint64_t key, GLuint program)
{
    GLint length = 0;
    gl.glGetProgramiv(program, GL_PROGRAM_BINARY_LENGTH, &length);
    if (length <= 0 || length > (64 << 20))
    {
        return;
    }
    std::vector<unsigned char> bytes(static_cast<size_t>(length));
    // An error an earlier call left behind is not this one's.
    for (int i = 0; i < 16 && gl.glGetError() != GL_NO_ERROR; i++)
    {
    }
    GLenum format = 0;
    GLsizei written = 0;
    gl.glGetProgramBinary(program, length, &written, &format, &bytes[0]);
    if (written <= 0 || gl.glGetError() != GL_NO_ERROR)
    {
        return;
    }
    const std::string temp = path + ".tmp";
    FILE* pFile = fopen(temp.c_str(), "wb");
    if (!pFile)
    {
        return;
    }
    const std::uint64_t magic = kShaderCacheMagic;
    const std::uint32_t fmt = static_cast<std::uint32_t>(format);
    const std::uint32_t len = static_cast<std::uint32_t>(written);
    bool ok = fwrite(&magic, sizeof(magic), 1, pFile) == 1 && fwrite(&key, sizeof(key), 1, pFile) == 1 &&
              fwrite(&fmt, sizeof(fmt), 1, pFile) == 1 && fwrite(&len, sizeof(len), 1, pFile) == 1 &&
              fwrite(&bytes[0], 1, written, pFile) == static_cast<size_t>(written);
    ok = fclose(pFile) == 0 && ok;
    if (ok)
    {
        remove(path.c_str());
        rename(temp.c_str(), path.c_str());
    }
    else
    {
        remove(temp.c_str());
    }
}
} // namespace

GLuint Compile(const GLFuncs& gl, GLenum type, const char* body, bool es, const char* tag)
{
    const std::string header = VersionHeader(es);
    const char* pHeader = header.c_str();
    GLuint shader = gl.glCreateShader(type);
    const char* sources[2] = {pHeader, body};
    gl.glShaderSource(shader, 2, sources, nullptr);
    gl.glCompileShader(shader);
    GLint ok = 0;
    gl.glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok)
    {
        char log[2048];
        gl.glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        fprintf(stderr, "[%s] shader error: %s\n", tag, log);
        NoteFailure(tag);
        gl.glDeleteShader(shader);
        return 0;
    }
    return shader;
}
} // namespace

// Turn 884: the shader profile the world builder asks about (a tile relief or specular map the low-profile shaders
// never sample is not built).
bool LowProfile()
{
    return LowProfileOn();
}

bool ForceLowProfile()
{
    if (LowProfileOn())
    {
        return false;
    }
    sLowForced = true;
    return true;
}

void NoteFailure(const char* what)
{
    snprintf(sFailure, sizeof(sFailure), "%s", what);
}

const char* LastFailure()
{
    return sFailure;
}

namespace
{
std::uint64_t sStartKey;
bool sStartOpen; // steps are noted
bool sStartSkips3D;
bool sStartSkipsVulkan;

const std::string& StartFile()
{
    static const std::string sFile = [] {
        const char* pSwitch = getenv("REG2_3D_STARTGUARD");
        if (pSwitch && *pSwitch && atoi(pSwitch) == 0)
        {
            return std::string();
        }
        if (!CacheDir().empty())
        {
            return CacheDir() + "start.txt";
        }
        char* pPath = SDL_GetPrefPath("reG2-3D", "shadercache"); // Windows, where the cache is off
        const std::string file = pPath ? std::string(pPath) + "start.txt" : std::string();
        SDL_free(pPath);
        return file;
    }();
    return sFile;
}

// "running <step>": a start is in that step, or ended in it. "off <step>": the step is left out.
void WriteStart(const char* state, const char* what)
{
    if (FILE* pFile = fopen(StartFile().c_str(), "wb"))
    {
        fprintf(pFile, "%016llx %s %s\n", static_cast<unsigned long long>(sStartKey), state, what);
        fclose(pFile);
    }
}

// The question after a start that ended in the 3D's: true to play without it.
bool AskWithout3D(const char* what)
{
    if (getenv("GTA2_NO_MESSAGEBOX"))
    {
        return true;
    }
    char text[640];
    snprintf(text, sizeof(text),
             "The last time, the game ended while it was starting its 3D graphics (%s).\n\n"
             "It can play without them, in the classic top-down view. Switching to the 3D view in the game tries them again at "
             "the next start.",
             what);
    const SDL_MessageBoxButtonData buttons[2] = {
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 1, "Play without 3D"},
        {0, 0, "Try 3D again"}};
    const SDL_MessageBoxData box = {SDL_MESSAGEBOX_WARNING | SDL_MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT, nullptr, "reG2-3D", text, 2,
                                    buttons, nullptr};
    int id = 1;
    return !SDL_ShowMessageBox(&box, &id) || id != 0;
}
} // namespace

void StartCheck()
{
    if (StartFile().empty())
    {
        return;
    }
    // Another version of the game tries again.
    sStartKey = 1469598103934665603ull;
    HashBytes(&sStartKey, port_BuildId(), strlen(port_BuildId()));
    unsigned long long key = 0;
    char state[16] = "", what[64] = "";
    if (FILE* pFile = fopen(StartFile().c_str(), "rb"))
    {
        const bool read = fscanf(pFile, "%16llx %15s %63[^\n]", &key, state, what) == 3;
        fclose(pFile);
        if (!read || key != sStartKey)
        {
            state[0] = '\0';
        }
    }
    const bool vulkan = strcmp(what, "Vulkan") == 0;
    if (strcmp(state, "running") == 0)
    {
        SDL_Log("3D: the last start ended in \"%s\"", what);
        // Without Vulkan nothing is lost (OpenGL draws the 3D view), so nothing is asked.
        if (vulkan || AskWithout3D(what))
        {
            WriteStart("off", what);
            snprintf(state, sizeof(state), "off");
        }
    }
    if (strcmp(state, "off") == 0)
    {
        sStartSkipsVulkan = vulkan;
        sStartSkips3D = !vulkan;
        SDL_Log("3D: %s off (%s)", vulkan ? "Vulkan is" : "the 3D view and its lighting are", what);
    }
    sStartOpen = !sStartSkips3D;
}

void StartStep(const char* what)
{
    if (sStartOpen)
    {
        WriteStart("running", what);
        // REG2_3D_STARTCRASH=<step>: the process ends there, to try the guard
        const char* pCrash = getenv("REG2_3D_STARTCRASH");
        if (pCrash && strcmp(pCrash, what) == 0)
        {
            std::_Exit(3);
        }
    }
}

void StartDone()
{
    if (sStartOpen)
    {
        if (sStartSkipsVulkan)
        {
            WriteStart("off", "Vulkan");
        }
        else
        {
            remove(StartFile().c_str());
        }
    }
}

void StartClose()
{
    StartDone();
    sStartOpen = false;
}

void StartRetry()
{
    if (sStartSkips3D)
    {
        remove(StartFile().c_str());
    }
}

bool StartSkips3D()
{
    return sStartSkips3D;
}

bool StartSkipsVulkan()
{
    return sStartSkipsVulkan;
}

void CacheProven()
{
    if (sGuard == kGuardLoading)
    {
        sGuard = kGuardProven;
        remove((CacheDir() + "guard.txt").c_str());
    }
}

void CountCacheFrame()
{
    if (sGuard == kGuardLoading && ++sGuardFrames >= 120)
    {
        CacheProven();
    }
}

Program Build(const GLFuncs& gl, bool es, const char* vs, const char* fs, const char* tag)
{
    return BuildWithAttributes(gl, es, vs, fs, tag, nullptr, 0);
}

namespace
{
struct Tally
{
    std::mutex mLock;
    // name -> built in order; a name built again (a profile change, a renderer switch) keeps its last result.
    std::map<std::string, bool> mResults[2];
    bool mChanged = false;
};

Tally& TheTally()
{
    static Tally sTally;
    return sTally;
}

void DumpSources(bool es, const char* vs, const char* fs, const char* tag)
{
    static const char* spDir = getenv("REG2_3D_SHADERDUMP");
    if (!spDir || !*spDir)
    {
        return;
    }
    static std::map<std::string, int> sSeen;
    static std::mutex sLock;
    std::lock_guard<std::mutex> lock(sLock);
    std::string name(tag);
    for (char& c : name)
    {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_'))
        {
            c = '_';
        }
    }
    // A tag compiled with several bodies (a variant per option) gets a number.
    const int nth = sSeen[name]++;
    char stem[1024];
    snprintf(stem, sizeof(stem), "%s/%s%s_%d", spDir, LowProfileOn() ? "low_" : "", name.c_str(), nth);
    const char* const bodies[2] = {vs, fs};
    const char* const stages[2] = {"vert", "frag"};
    for (int s = 0; s < 2; s++)
    {
        for (int e = 0; e < 2; e++)
        {
            // ".used" marks the header this context compiles; the other one is the same body for the other kind.
            const std::string path = std::string(stem) + (e ? ".es" : ".gl") + ((e != 0) == es ? ".used." : ".") + stages[s];
            if (FILE* pFile = fopen(path.c_str(), "wb"))
            {
                fputs(VersionHeader(e != 0).c_str(), pFile);
                fputs(bodies[s], pFile);
                fclose(pFile);
            }
        }
    }
}

Program BuildProgram(const GLFuncs& gl, bool es, const char* vs, const char* fs, const char* tag, const char* const* pNames,
                     int attributeCount);
} // namespace

void TallyNote(const char* backend, const char* name, bool ok)
{
    Tally& tally = TheTally();
    std::lock_guard<std::mutex> lock(tally.mLock);
    std::map<std::string, bool>& results = tally.mResults[strcmp(backend, "vulkan") == 0 ? 1 : 0];
    const std::map<std::string, bool>::iterator it = results.find(name);
    if (it == results.end() || it->second != ok)
    {
        tally.mChanged = true;
    }
    results[name] = ok;
}

void TallyLine(char* pOut, int size)
{
    Tally& tally = TheTally();
    std::lock_guard<std::mutex> lock(tally.mLock);
    std::string line;
    std::string failed;
    for (int b = 0; b < 2; b++)
    {
        int built = 0;
        int bad = 0;
        for (const std::pair<const std::string, bool>& result : tally.mResults[b])
        {
            if (result.second)
            {
                built++;
            }
            else
            {
                bad++;
                failed += std::string(failed.empty() ? "" : ", ") + (b ? "vulkan " : "opengl ") + result.first;
            }
        }
        char part[96];
        snprintf(part, sizeof(part), "%s%s %d built %d failed", b ? "; " : "", b ? "vulkan" : "opengl", built, bad);
        line += part;
    }
    if (!failed.empty())
    {
        line += ": " + failed;
    }
    snprintf(pOut, static_cast<size_t>(size), "%s", line.c_str());
}

int TallyFailed()
{
    Tally& tally = TheTally();
    std::lock_guard<std::mutex> lock(tally.mLock);
    int bad = 0;
    for (int b = 0; b < 2; b++)
    {
        for (const std::pair<const std::string, bool>& result : tally.mResults[b])
        {
            bad += result.second ? 0 : 1;
        }
    }
    return bad;
}

void TallyLog()
{
    {
        Tally& tally = TheTally();
        std::lock_guard<std::mutex> lock(tally.mLock);
        if (!tally.mChanged)
        {
            return;
        }
        tally.mChanged = false;
    }
    char line[2048];
    TallyLine(line, sizeof(line));
    fprintf(stderr, "[shaders] %s\n", line);
}

Program BuildWithAttributes(const GLFuncs& gl, bool es, const char* vs, const char* fs, const char* tag,
                            const char* const* pNames, int attributeCount)
{
    DumpSources(es, vs, fs, tag);
    const Program program = BuildProgram(gl, es, vs, fs, tag, pNames, attributeCount);
    TallyNote("opengl", tag, program.mOk);
    return program;
}

namespace
{
Program BuildProgram(const GLFuncs& gl, bool es, const char* vs, const char* fs, const char* tag, const char* const* pNames,
                     int attributeCount)
{
    Program program = {0, false};
    // REG2_3D_FAILSHADER=<part of a tag>: that program fails to build, as on a driver that refuses it, to try the
    // low profile's second attempt and the notice (frame3d.cpp); REG2_3D_FAILSHADER_LOW=1 fails the low profile too.
    const char* pFail = getenv("REG2_3D_FAILSHADER");
    if (pFail && *pFail && strstr(tag, pFail) && (!LowProfileOn() || getenv("REG2_3D_FAILSHADER_LOW")))
    {
        fprintf(stderr, "[%s] shader error: REG2_3D_FAILSHADER\n", tag);
        NoteFailure(tag);
        return program;
    }
    StartStep(tag); // turn 1030
    const auto start = std::chrono::steady_clock::now();
    // Turn 884: the program-binary cache first: a hit is one glProgramBinary instead of two compiles and a link.
    const bool cache = !CacheDir().empty() && CacheUsable(gl) && GuardAllows(gl);
    const std::uint64_t key = cache ? ProgramKey(gl, es, vs, fs, tag, pNames, attributeCount) : 0;
    const std::string path = cache ? CachePath(tag, key) : std::string();
    if (cache && LoadBinary(gl, path, key, &program))
    {
        if (ShaderDebug())
        {
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            fprintf(stderr, "[shader] %s: binary cache hit, loaded in %.1f ms\n", tag, ms);
        }
        return program;
    }
    GLuint vert = Compile(gl, GL_VERTEX_SHADER, vs, es, tag);
    GLuint frag = Compile(gl, GL_FRAGMENT_SHADER, fs, es, tag);
    if (!vert || !frag)
    {
        if (vert)
        {
            gl.glDeleteShader(vert);
        }
        if (frag)
        {
            gl.glDeleteShader(frag);
        }
        return program;
    }
    program.mId = gl.glCreateProgram();
    gl.glAttachShader(program.mId, vert);
    gl.glAttachShader(program.mId, frag);
    for (int i = 0; i < attributeCount; i++)
    {
        gl.glBindAttribLocation(program.mId, static_cast<GLuint>(i), pNames[i]);
    }
    if (cache)
    {
        // The binary is asked for after the link: a driver only keeps it when the program said so beforehand.
        gl.glProgramParameteri(program.mId, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
    }
    gl.glLinkProgram(program.mId);
    gl.glDeleteShader(vert);
    gl.glDeleteShader(frag);
    GLint ok = 0;
    gl.glGetProgramiv(program.mId, GL_LINK_STATUS, &ok);
    if (!ok)
    {
        char log[2048];
        gl.glGetProgramInfoLog(program.mId, sizeof(log), nullptr, log);
        fprintf(stderr, "[%s] link error: %s\n", tag, log);
        NoteFailure(tag);
        return program;
    }
    program.mOk = true;
    if (cache)
    {
        SaveBinary(gl, path, key, program.mId);
    }
    if (ShaderDebug())
    {
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        fprintf(stderr, "[shader] %s: compiled in %.1f ms%s\n", tag, ms, cache ? " (binary cached)" : "");
    }
    return program;
}
} // namespace

GLint Uniform(const GLFuncs& gl, const Program& program, const char* name)
{
    return program.mOk ? gl.glGetUniformLocation(program.mId, name) : -1;
}

// World position from the instance transform, then the camera's basis: the port has no matrix uniforms in its
// function table, so the view is three dot products and the projection is written out.
const char* kCameraGlsl = PortShaderText::kCamera;

// The sun's side: the basis the depth pass renders from and the fragment stage samples with. An orthographic box
// around the character, `uLightExtent` cells to each side, `uLightDepth` from the near to the far plane along the sun.
const char* kLightGlsl = PortShaderText::kLight;

// The lighting, in the top-down view's own arithmetic: the art as it is, times the level's ambient, times the lights
// that reach the pixel. Nothing is decoded, tonemapped or graded — the palette of the tiles is the palette the
// original draws with. The 3D view adds only what the top-down view has not got: a sun (or moon) direction and its
// shadows, which modulate that light instead of replacing it.
const char* kLightingGlsl = PortShaderText::kLighting;
} // namespace PortShader
