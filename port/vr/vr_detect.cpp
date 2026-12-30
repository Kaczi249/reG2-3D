// reG2-3D, PLAN-VR (turn 1109): was the game started from a headset, or is one on? Then it plays there by itself, with no
// switch in the menu. Only looked at from outside, through the system's list of processes: asking OpenXR would start
// SteamVR on a PC whose headset is in a drawer, and wait for WiVRn's headset for as long as it is off.
#if defined(REG2_VR)

#include "xr_session.hpp"

#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#else
#include <unistd.h>
#endif
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>

namespace PortVR
{
namespace
{
struct Process
{
    unsigned mId = 0, mParent = 0;
    std::string mName; // without its folder and .exe
};

#if defined(_WIN32)
std::vector<Process> Processes()
{
    std::vector<Process> list;
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 entry;
    entry.dwSize = sizeof(entry);
    for (BOOL more = snapshot != INVALID_HANDLE_VALUE && Process32First(snapshot, &entry); more; more = Process32Next(snapshot, &entry))
    {
        std::string name = entry.szExeFile;
        name = name.size() > 4 && !_stricmp(name.c_str() + name.size() - 4, ".exe") ? name.substr(0, name.size() - 4) : name;
        list.push_back({entry.th32ProcessID, entry.th32ParentProcessID, name});
    }
    if (snapshot != INVALID_HANDLE_VALUE)
    {
        CloseHandle(snapshot);
    }
    return list;
}
#endif

// Linux's own list. `pProc` is where /proc is seen from: Wine shows it on its drive Z.
std::vector<Process> LinuxProcesses(const char* pProc)
{
    std::vector<Process> list;
    DIR* pDir = opendir(pProc);
    while (const dirent* pEntry = pDir ? readdir(pDir) : nullptr)
    {
        if (!isdigit(static_cast<unsigned char>(pEntry->d_name[0])))
        {
            continue;
        }
        char path[64], line[512];
        snprintf(path, sizeof(path), "%.20s/%.20s/stat", pProc, pEntry->d_name);
        FILE* pFile = fopen(path, "r");
        const bool read = pFile && fgets(line, sizeof(line), pFile);
        if (pFile)
        {
            fclose(pFile);
        }
        // "id (name) state parent ...", the name with any brackets of its own.
        char* pOpen = read ? strchr(line, '(') : nullptr;
        char* pClose = pOpen ? strrchr(line, ')') : nullptr;
        unsigned parent = 0;
        if (pClose && sscanf(pClose + 1, " %*c %u", &parent) == 1)
        {
            list.push_back({static_cast<unsigned>(atoi(line)), parent, std::string(pOpen + 1, pClose)});
        }
    }
    if (pDir)
    {
        closedir(pDir);
    }
    return list;
}

// The programs that start a game chosen in the headset (/proc gives fifteen letters of a name).
bool Starts(const std::string& name)
{
    static const char* const kNames[] = {"wivrn-server", "vrserver", "vrdashboard", "vrmonitor", "monado-service", "alvr_dashboard",
                                         "OVRServer_x64", "OculusClient", "OculusDash", "VirtualDesktop.Streamer"};
    for (const char* pName : kNames)
    {
        if (name == pName || (strlen(pName) > 15 && name == std::string(pName, 15)))
        {
            return true;
        }
    }
    return false;
}
} // namespace

#if defined(_WIN32)
bool UnderWine()
{
    const HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    return ntdll && GetProcAddress(ntdll, "wine_get_version");
}
#endif

bool StartedFromHeadset(const char** ppWhy)
{
    *ppWhy = "no headset is on and none started the game";
#if !defined(_WIN32)
    // WiVRn starts what is chosen in the headset as a service of its own, "wivrn-application-...".
    if (FILE* pFile = fopen("/proc/self/cgroup", "r"))
    {
        char line[1024];
        bool found = false;
        while (fgets(line, sizeof(line), pFile))
        {
            found = found || strstr(line, "wivrn-application");
        }
        fclose(pFile);
        if (found)
        {
            *ppWhy = "started from the headset (WiVRn)";
            return true;
        }
    }
    unsigned id = static_cast<unsigned>(getpid());
#else
    unsigned id = GetCurrentProcessId();
#endif
#if defined(_WIN32)
    std::vector<Process> list = Processes();
#else
    const std::vector<Process> list = LinuxProcesses("/proc");
#endif
    const auto find = [&](unsigned which) -> const Process* {
        for (const Process& process : list)
        {
            if (process.mId == which)
            {
                return &process;
            }
        }
        return nullptr;
    };
    for (int up = 0; up < 24; up++)
    {
        const Process* pOwn = find(id);
        const Process* pParent = pOwn && pOwn->mParent != id ? find(pOwn->mParent) : nullptr;
        if (!pParent)
        {
            break;
        }
        if (Starts(pParent->mName))
        {
            *ppWhy = "started from the headset";
            return true;
        }
        id = pParent->mId;
    }
#if defined(_WIN32)
    // Under Wine or Proton the headset's server is a Linux program, which the Windows list does not show. The two lists number
    // their processes apart, so Linux's takes the other's place only now that the parents are done.
    if (UnderWine())
    {
        list = LinuxProcesses("Z:/proc");
    }
#endif
    for (const Process& process : list)
    {
        // SteamVR's server lives only while SteamVR does. WiVRn's waits for the headset and gives a connected one a second
        // process of its own.
        if (process.mName == "vrserver")
        {
            *ppWhy = "SteamVR is on";
            return true;
        }
        const Process* pParent = process.mName == "wivrn-server" ? find(process.mParent) : nullptr;
        if (pParent && pParent->mName == "wivrn-server")
        {
            *ppWhy = "a headset is connected to WiVRn";
            return true;
        }
    }
    return false;
}
} // namespace PortVR

#endif // REG2_VR
