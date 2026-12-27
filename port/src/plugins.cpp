// The plugin loader (plugins.hpp): the reG2-3D port of Ultimate ASI Loader's job — find the shared libraries in the
// plugins/ and scripts/ folders and start them — done by the game itself, natively, on every platform it builds for.
#include "plugins.hpp"
#include "modmenu.hpp"
#include "reg2_plugin.h"
#include "build_id.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

#if defined(GTA2_PORT_SDL) && !defined(__EMSCRIPTEN__)
#include <SDL3/SDL.h>
#endif
#if defined(_WIN32)
#include <windows.h>
#include <direct.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

namespace PortPlugins
{
namespace
{
void LogLine(const char* text)
{
#if defined(GTA2_PORT_SDL)
    SDL_Log("plugin: %s", text);
#else
    fprintf(stderr, "plugin: %s\n", text);
#endif
}

bool IsPluginExt(const std::string& name)
{
    const size_t dot = name.find_last_of('.');
    if (dot == std::string::npos)
    {
        return false;
    }
    std::string ext = name.substr(dot);
    for (char& c : ext)
    {
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    }
#if defined(_WIN32)
    return ext == ".asi" || ext == ".dll";
#else
    return ext == ".so" || ext == ".dylib" || ext == ".asi";
#endif
}

std::string ExeDir()
{
    std::string dir;
#if defined(GTA2_PORT_SDL) && !defined(__EMSCRIPTEN__)
    if (const char* pBase = SDL_GetBasePath())
    {
        dir = pBase;
    }
#elif defined(_WIN32)
    char buf[MAX_PATH];
    const DWORD n = GetModuleFileNameA(NULL, buf, sizeof(buf));
    if (n > 0 && n < sizeof(buf))
    {
        dir = buf;
        const size_t slash = dir.find_last_of("\\/");
        dir = slash == std::string::npos ? "" : dir.substr(0, slash + 1);
    }
#endif
    return dir;
}

std::string Cwd()
{
    char buf[4096];
    buf[0] = 0;
#if defined(_WIN32)
    if (_getcwd(buf, sizeof(buf)))
    {
        return std::string(buf) + "/";
    }
#else
    if (_getcwd(buf, static_cast<int>(sizeof(buf))))
    {
        return std::string(buf) + "/";
    }
#endif
    return "";
}

void AddDir(std::vector<std::string>& dirs, const std::string& dir)
{
    if (dir.empty())
    {
        return;
    }
    std::string d = dir;
    if (d.back() != '/' && d.back() != '\\')
    {
        d += '/';
    }
    for (const std::string& have : dirs)
    {
        if (have == d)
        {
            return;
        }
    }
    dirs.push_back(d);
}

void ListDir(const std::string& dir, std::vector<std::string>& out)
{
#if defined(_WIN32)
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((dir + "*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
    {
        return;
    }
    do
    {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            continue;
        }
        const std::string name = fd.cFileName;
        if (IsPluginExt(name))
        {
            out.push_back(dir + name);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#elif !defined(__EMSCRIPTEN__)
    DIR* pDir = opendir(dir.c_str());
    if (!pDir)
    {
        return;
    }
    while (struct dirent* e = readdir(pDir))
    {
        const std::string name = e->d_name;
        if (!IsPluginExt(name))
        {
            continue;
        }
        const std::string path = dir + name;
        struct stat st;
        if (stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode))
        {
            out.push_back(path);
        }
    }
    closedir(pDir);
#else
    (void)dir;
    (void)out;
#endif
}

// A shared library handle, opaque.
void* OpenLib(const std::string& path)
{
#if defined(GTA2_PORT_SDL) && !defined(__EMSCRIPTEN__)
    return SDL_LoadObject(path.c_str());
#elif defined(_WIN32)
    return static_cast<void*>(LoadLibraryA(path.c_str()));
#else
    (void)path;
    return NULL;
#endif
}

void* FindSym(void* lib, const char* name)
{
#if defined(GTA2_PORT_SDL) && !defined(__EMSCRIPTEN__)
    return reinterpret_cast<void*>(SDL_LoadFunction(static_cast<SDL_SharedObject*>(lib), name));
#elif defined(_WIN32)
    return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(lib), name));
#else
    (void)lib;
    (void)name;
    return NULL;
#endif
}

void CloseLib(void* lib)
{
#if defined(GTA2_PORT_SDL) && !defined(__EMSCRIPTEN__)
    SDL_UnloadObject(static_cast<SDL_SharedObject*>(lib));
#elif defined(_WIN32)
    FreeLibrary(static_cast<HMODULE>(lib));
#else
    (void)lib;
#endif
}

void ApiLog(const char* text)
{
    if (text)
    {
        LogLine(text);
    }
}

// The host API passed to reG2_PluginInit (port/include/reg2_plugin.h).
Reg2PluginApi MakeApi()
{
    Reg2PluginApi api = {};
    api.size = static_cast<uint32_t>(sizeof(Reg2PluginApi));
    api.version = REG2_PLUGIN_API_VERSION;
    api.game_version = port_BuildId;
    api.log = ApiLog;
    api.get_money = []() { return PortModMenu::GetMoney(); };
    api.set_money = [](int money) { PortModMenu::SetMoney(money); };
    api.get_health = []() { return PortModMenu::GetHealth(); };
    api.set_health = [](int health) { PortModMenu::SetHealth(health); };
    api.get_wanted_stars = []() { return PortModMenu::GetWantedStars(); };
    api.set_wanted_stars = [](int stars) { PortModMenu::SetWantedStars(stars); };
    api.set_invulnerable = [](int on) { PortModMenu::SetInvulnerable(on != 0); };
    api.set_invisible = [](int on) { PortModMenu::SetInvisible(on != 0); };
    api.give_weapon = [](int kind, int clips) { return PortModMenu::GiveWeapon(kind, clips); };
    api.give_powerup = [](int idx) { return PortModMenu::GivePowerUp(idx); };
    api.spawn_car = [](int model, int remap) { return PortModMenu::SpawnCar(model, remap); };
    api.repair_car = []() { return PortModMenu::RepairCar(); };
    api.get_player_pos = [](float* x, float* y, float* z) { return PortModMenu::GetPlayerPos(x, y, z) ? 1 : 0; };
    api.teleport = [](float x, float y) { return PortModMenu::Teleport(x, y) ? 1 : 0; };
    api.register_tick = [](void (*fn)(void)) { return PortModMenu::RegisterTick(fn); };
    return api;
}

struct Loaded
{
    std::string mPath;
    void* mLib;
    void (*mShutdown)();
};

std::vector<Loaded> sLoaded;
Reg2PluginApi sApi;
bool sLoadedOnce;
bool sAtExitSet;
void ShutdownAtExit()
{
    Shutdown();
}
} // namespace

void Load()
{
    if (sLoadedOnce)
    {
        return;
    }
    sLoadedOnce = true;
    if (const char* pOff = getenv("REG2_3D_NO_PLUGINS"))
    {
        if (*pOff && strcmp(pOff, "0") != 0)
        {
            LogLine("off (REG2_3D_NO_PLUGINS)");
            return;
        }
    }
    sApi = MakeApi();

    std::vector<std::string> dirs;
    if (const char* pEnv = getenv("REG2_3D_PLUGIN_DIR"))
    {
#if defined(_WIN32)
        const char* const kSep = ";";
#else
        const char* const kSep = ":";
#endif
        std::string rest = pEnv;
        size_t pos = 0;
        while (pos <= rest.size())
        {
            const size_t next = rest.find_first_of(kSep, pos);
            AddDir(dirs, rest.substr(pos, next == std::string::npos ? std::string::npos : next - pos));
            if (next == std::string::npos)
            {
                break;
            }
            pos = next + 1;
        }
    }
    const std::string exe = ExeDir();
    const std::string cwd = Cwd();
    if (!exe.empty())
    {
        AddDir(dirs, exe + "plugins");
        AddDir(dirs, exe + "scripts");
    }
    if (!cwd.empty() && cwd != exe)
    {
        AddDir(dirs, cwd + "plugins");
        AddDir(dirs, cwd + "scripts");
    }

    std::vector<std::string> files;
    for (const std::string& dir : dirs)
    {
        ListDir(dir, files);
    }
    if (files.empty())
    {
        return;
    }

    for (const std::string& path : files)
    {
        void* lib = OpenLib(path);
        if (!lib)
        {
#if defined(GTA2_PORT_SDL)
            SDL_Log("plugin: %s: %s", path.c_str(), SDL_GetError());
#else
            LogLine(("failed: " + path).c_str());
#endif
            continue;
        }
        typedef int (*InitFn)(const Reg2PluginApi*);
        typedef void (*AsiFn)();
        InitFn pInit = reinterpret_cast<InitFn>(FindSym(lib, "reG2_PluginInit"));
        AsiFn pAsi = reinterpret_cast<AsiFn>(FindSym(lib, "InitializeASI"));
        void (*pShutdown)() = reinterpret_cast<void (*)()>(FindSym(lib, "reG2_PluginShutdown"));
        if (!pInit && !pAsi)
        {
            LogLine(("no entry point (reG2_PluginInit / InitializeASI): " + path).c_str());
            CloseLib(lib);
            continue;
        }
        if (pInit)
        {
            const int rc = pInit(&sApi);
            if (rc != 0)
            {
                LogLine(("reG2_PluginInit returned " + std::to_string(rc) + ": " + path).c_str());
            }
        }
        if (pAsi)
        {
            pAsi();
        }
        Loaded entry = {path, lib, pShutdown};
        sLoaded.push_back(entry);
        LogLine(("loaded " + path).c_str());
    }
    if (!sLoaded.empty() && !sAtExitSet)
    {
        sAtExitSet = true;
        atexit(ShutdownAtExit);
    }
}

void Shutdown()
{
    for (auto it = sLoaded.rbegin(); it != sLoaded.rend(); ++it)
    {
        if (it->mShutdown)
        {
            it->mShutdown();
        }
        CloseLib(it->mLib);
    }
    sLoaded.clear();
}

int Count()
{
    return static_cast<int>(sLoaded.size());
}
} // namespace PortPlugins
