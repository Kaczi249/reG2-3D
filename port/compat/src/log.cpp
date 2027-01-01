// The log: SDL's log lines kept in memory and written to a file for a crash or an error box, in $RECOMPLAUNCHER_DATA, // reG2-3D
// else next to the executable when that folder is writable, else in the per-user folder.
// $GTA2_LOG_FILE: every line written to that file as it comes.
// reG2-3D (turn 1026): one log, named after the executable: reG23D.log (a network server's: reG23D-server.log, so a
// client beside it keeps its own). The 3D layer's lines (port_LogText) go to it too and start it, from a thread of its
// own: a line on a slow disk measured 6.3 ms, a stall in the frame (turn 910).
#include "port_platform.hpp"
#include "../../src/build_id.hpp"
#include "../../setup/setup.hpp" // reG2-3D: PORT_USER_FOLDER
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <algorithm> // reG2-3D
#include <chrono> // reG2-3D
#include <condition_variable>
#include <deque>
#include <mutex> // reG2-3D
#include <string>
#include <thread> // reG2-3D
#include <vector>

#if !defined(_WIN32)
#include <fcntl.h>
#include <sys/utsname.h>
#include <unistd.h>
#endif

namespace
{
#if defined(_WIN32)
typedef HANDLE File;
File NoFile()
{
    return INVALID_HANDLE_VALUE;
}
const char kEol[] = "\r\n";
#else
typedef int File;
File NoFile()
{
    return -1;
}
const char kEol[] = "\n";
#endif

const size_t kFirstLines = 200;
const size_t kLastLines = 300;

struct State
{
    // In memory until the file is written: the first lines (the start-up) and the latest.
    std::vector<std::string> mFirst;
    std::deque<std::string> mLast;
    size_t mDropped = 0;
    File mFile = NoFile();
    std::string mPath;

    // reG2-3D (turn 1026): the lines on their way to the file. On the heap for the life of the process: a thread may
    // still wait on the signal while the exit runs.
    std::timed_mutex mFileLock; // the file; taken before mLock
    std::timed_mutex mLock; // the lines
    std::condition_variable_any mSignal;
    std::deque<std::string> mQueue;
    std::string mPartial; // port_LogText's line without its end yet
    std::thread mWriter;
    bool mToFile = false; // lines go to mQueue, not to mFirst and mLast
    bool mEnding = false;
    std::string mSame; // reG2-3D (turn 1193): the last line without its time, and how often it came again
    unsigned mRepeats = 0;
};

// Not for ever: a crash may have left a lock held, and its report goes on without it.
struct Guard
{
    std::unique_lock<std::timed_mutex> mHeld;
    explicit Guard(std::timed_mutex& lock) : mHeld(lock, std::chrono::milliseconds(500))
    {
    }
};

// Built on first use: the log starts in a constructor that may run before this file's.
State& S()
{
    static State* pState = new State;
    return *pState;
}

bool sWriteTried;
bool sEveryLine; // $GTA2_LOG_FILE
const char* sLogName = "reG23D.log"; // reG2-3D (turn 1026)
SDL_LogOutputFunction sDefaultOutput;
void* sDefaultUserData;
bool sMainReturned;

#if defined(_WIN32)
std::string Utf8(const wchar_t* s)
{
    const int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, NULL, 0, NULL, NULL);
    std::string out(n > 0 ? n - 1 : 0, '\0');
    if (n > 1)
    {
        WideCharToMultiByte(CP_UTF8, 0, s, -1, &out[0], n, NULL, NULL);
    }
    return out;
}
#endif

// No allocation: also used from the crash handler.
File Create(const char* path)
{
#if defined(_WIN32)
    wchar_t wide[2048];
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 2048))
    {
        return NoFile();
    }
    return CreateFileW(wide, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
#else
    return open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
#endif
}

void Write(const char* text, size_t size)
{
    const File file = S().mFile;
    if (file == NoFile())
    {
        return;
    }
#if defined(_WIN32)
    DWORD written;
    WriteFile(file, text, (DWORD)size, &written, NULL);
#else
    while (size > 0)
    {
        const ssize_t n = write(file, text, size);
        if (n <= 0)
        {
            return;
        }
        text += n;
        size -= (size_t)n;
    }
#endif
}

void WriteLine(const std::string& line)
{
    Write(line.data(), line.size());
    Write(kEol, sizeof(kEol) - 1);
}

void Keep(const std::string& line)
{
    State& s = S();
    if (s.mFirst.size() < kFirstLines)
    {
        s.mFirst.push_back(line);
        return;
    }
    if (s.mLast.size() == kLastLines)
    {
        s.mLast.pop_front();
        s.mDropped++;
    }
    s.mLast.push_back(line);
}

// reG2-3D (turn 1193): one shape for every line, in columns: the time, the level, the part of the program, the text.
//     [  12.343] INFO  [render3d] world baked: 288645 triangles
// The part is the tag a line starts with ("[vr] ..."), else the engine. A plain line that tells of a failure is a WARN, so
// that one search finds them all. Further lines of one message stand under its text.
bool TellsOfFailure(const std::string& text)
{
    std::string low;
    for (const char c : text)
    {
        low += (char)SDL_tolower((unsigned char)c);
    }
    for (const char* pWord : {"failed", "error", "could not", "cannot", "not loaded", "damaged", "context lost", "low on memory"})
    {
        const size_t at = low.find(pWord);
        if (at != std::string::npos && (at < 2 || low.compare(at - 2, 2, "0 ") != 0 || (at > 2 && SDL_isdigit((unsigned char)low[at - 3]))))
        {
            return true;
        }
    }
    return false;
}

unsigned sWarnings, sErrors;

std::string Stamped(const char* level, std::string text) // reG2-3D
{
    const Uint64 ms = SDL_GetTicks();
    std::string part = "[engine]";
    size_t tag = text.find(']');
    if (text[0] == '[' && tag != std::string::npos && tag < 32)
    {
        part = text.substr(0, tag + 1);
        text.erase(0, std::min(text.find_first_not_of(' ', tag + 1), text.size()));
        const size_t sub = part.find('/'); // "[render3d/world] ...": a program of the part
        if (sub != std::string::npos)
        {
            text = part.substr(sub + 1, tag - sub - 1) + ": " + text;
            part = part.substr(0, sub) + "]";
        }
    }
    if (!*level)
    {
        level = TellsOfFailure(text) ? "WARN" : "INFO";
    }
    sWarnings += strcmp(level, "WARN") == 0;
    sErrors += strcmp(level, "ERROR") == 0;
    char head[64];
    const int indent = snprintf(head, sizeof(head), "[%4u.%03u] %-5s %-10s ", (unsigned)(ms / 1000), (unsigned)(ms % 1000), level, part.c_str());
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
    {
        text.pop_back();
    }
    for (size_t eol = 0; (eol = text.find('\n', eol)) != std::string::npos; eol += 1 + indent)
    {
        text.insert(eol + 1, indent, ' ');
    }
    return head + text;
}

void OpenLog();
void TellRepeats(State& s); // reG2-3D

// The lines so far go to the file from here on, the start-up's first.
void ToFile(State& s)
{
    if (s.mToFile)
    {
        return;
    }
    s.mToFile = true;
    s.mQueue.insert(s.mQueue.end(), s.mFirst.begin(), s.mFirst.end());
    if (s.mDropped)
    {
        s.mQueue.push_back("(" + std::to_string(s.mDropped) + " lines not kept)");
    }
    s.mQueue.insert(s.mQueue.end(), s.mLast.begin(), s.mLast.end());
    s.mFirst.clear();
    s.mLast.clear();
}

// Writes the lines that wait, on this thread.
void Drain()
{
    State& s = S();
    Guard file(s.mFileLock);
    OpenLog();
    std::deque<std::string> lines;
    {
        Guard lock(s.mLock);
        lines.swap(s.mQueue);
    }
    for (const std::string& line : lines)
    {
        WriteLine(line);
    }
} // reG2-3D

void WriterMain()
{
    State& s = S();
    for (;;)
    {
        {
            std::unique_lock<std::timed_mutex> lock(s.mLock);
            s.mSignal.wait(lock, [&s] { return !s.mQueue.empty() || s.mEnding; });
            if (s.mEnding)
            {
                return; // EndWriter writes the rest
            }
        }
        Drain();
    }
}

void EndWriter()
{
    State& s = S();
    {
        Guard lock(s.mLock);
        TellRepeats(s);
        s.mEnding = true;
    }
    s.mSignal.notify_all();
    if (s.mWriter.joinable())
    {
        s.mWriter.join();
    }
    if (s.mToFile)
    {
        Drain();
    }
}

// The count of the line that came again, before another one is written. Under mLock.
void TellRepeats(State& s)
{
    if (s.mRepeats == 0)
    {
        return;
    }
    const std::string line = Stamped("INFO", "(the line above came " + std::to_string(s.mRepeats) + " more times)");
    s.mRepeats = 0;
    if (s.mToFile)
    {
        s.mQueue.push_back(line);
    }
    else
    {
        Keep(line);
    }
}

// start: the line starts the file (the 3D layer's do, SDL's wait in memory for one, a crash or an error box).
void Add(const std::string& line, bool start)
{
    State& s = S();
    bool now = false;
    {
        Guard lock(s.mLock);
        if (start)
        {
            ToFile(s);
        }
        // reG2-3D (turn 1193): the same line again and again is counted, not written
        const size_t text = line.find(']');
        if (text != std::string::npos && line.compare(text, std::string::npos, s.mSame) == 0)
        {
            s.mRepeats++;
            return;
        }
        TellRepeats(s);
        s.mSame = text != std::string::npos ? line.substr(text) : "";
        if (!s.mToFile)
        {
            Keep(line);
            return;
        }
        s.mQueue.push_back(line);
#if defined(__EMSCRIPTEN__)
        now = true;
#else
        now = s.mEnding || (sEveryLine && !start);
        if (!now && !s.mWriter.joinable())
        {
            s.mWriter = std::thread(WriterMain);
        }
#endif
    }
    if (now)
    {
        Drain();
    }
    else
    {
        s.mSignal.notify_one(); // reG2-3D
    }
} // reG2-3D

void SDLCALL LogOutput(void*, int category, SDL_LogPriority priority, const char* message)
{
    const char* level = priority >= SDL_LOG_PRIORITY_ERROR ? "ERROR" : priority == SDL_LOG_PRIORITY_WARN ? "WARN" : ""; // reG2-3D (turn 1193)
    Add(Stamped(level, message), false);
    if (sDefaultOutput)
    {
        sDefaultOutput(sDefaultUserData, category, priority, message);
    }
}

// reG2-3D (turn 1026): the last crash of an earlier start, which the file about to be created replaces: the report and
// the lines before it, or the part an earlier log carried here already.
const char kCarried[] = "===== The last crash, from an earlier start:";
const char kCarriedEnd[] = "===== This start:";

std::string LastCrash(const std::string& path)
{
#if defined(_WIN32) // reG2-3D
    size_t size = 0;
    char* pData = static_cast<char*>(SDL_LoadFile(path.c_str(), &size));
    const std::string old(pData ? pData : "", pData ? size : 0);
    SDL_free(pData);
    const size_t crash = old.rfind("CRASH: ");
    if (crash == std::string::npos)
    {
        return "";
    }
    size_t end = old.find(kCarriedEnd);
    if (end != std::string::npos && crash < end)
    {
        const size_t start = old.find(kCarried);
        return start < end ? old.substr(start, end - start) : "";
    }
    const size_t own = end == std::string::npos ? 0 : old.find('\n', end) + 1;
    size_t start = crash;
    for (int i = 0; i < 40 && start > own; i++)
    {
        const size_t eol = old.rfind('\n', start - 1);
        start = eol == std::string::npos || eol < own ? own : eol;
    }
    start += old[start] == '\n';
    return std::string(kCarried) + kEol + old.substr(start, 64 * 1024) + kEol;
#else
    (void)path;
    return ""; // only Windows writes its crash report here
#endif
}

bool CreateLog(const std::string& path, bool carry = true)
{
    const std::string crash = carry ? LastCrash(path) : "";
    if (carry) // reG2-3D (turn 1193): the start before this one stays readable beside it: reG23D-previous.log
    {
        const size_t dot = path.rfind(".log");
        SDL_RenamePath(path.c_str(), (path.substr(0, dot) + "-previous.log").c_str());
    }
    S().mFile = Create(path.c_str());
    if (S().mFile == NoFile())
    {
        return false;
    }
    S().mPath = path;
    if (!crash.empty()) // reG2-3D
    {
        Write(crash.data(), crash.size());
        WriteLine(kCarriedEnd);
    }
    return true;
} // reG2-3D

// Creates the file, once.
void OpenLog()
{
    if (sWriteTried)
    {
        return;
    }
    sWriteTried = true;
    bool created = false;
    const char* data = SDL_getenv("RECOMPLAUNCHER_DATA");
    if (data && *data)
    {
        created = CreateLog(std::string(data) + "/" + sLogName);
    }
#if !defined(__APPLE__)
    // A macOS bundle must not change: its signature covers the folder.
    else if (const char* base = SDL_GetBasePath())
    {
        created = CreateLog(std::string(base) + sLogName);
    }
#endif
    if (!created)
    {
        if (char* pref = SDL_GetPrefPath("", PORT_USER_FOLDER))
        {
            CreateLog(std::string(pref) + sLogName);
            SDL_free(pref);
        }
    }
}

std::string OsVersion()
{
#if defined(_WIN32)
    // GetVersionEx answers 6.2 to programs whose manifest does not list Windows 10.
    char version[96] = "Windows";
    SDL_SharedObject* ntdll = reinterpret_cast<SDL_SharedObject*>(GetModuleHandleA("ntdll.dll"));
    typedef LONG(WINAPI * RtlGetVersionFn)(OSVERSIONINFOW*);
    RtlGetVersionFn getVersion = ntdll ? reinterpret_cast<RtlGetVersionFn>(SDL_LoadFunction(ntdll, "RtlGetVersion")) : NULL;
    OSVERSIONINFOW info = {};
    info.dwOSVersionInfoSize = sizeof(info);
    if (getVersion && getVersion(&info) == 0)
    {
        snprintf(version, sizeof(version), "Windows %lu.%lu.%lu", info.dwMajorVersion, info.dwMinorVersion, info.dwBuildNumber);
    }
    typedef const char*(__cdecl * WineVersionFn)();
    WineVersionFn wine = ntdll ? reinterpret_cast<WineVersionFn>(SDL_LoadFunction(ntdll, "wine_get_version")) : NULL;
    return wine ? std::string(version) + " (wine " + wine() + ")" : version;
#else
    struct utsname u;
    return uname(&u) == 0 ? std::string(u.sysname) + " " + u.release + " " + u.machine : "?";
#endif
}

const char* Arch()
{
#if defined(__x86_64__)
    return "x86_64";
#elif defined(__i386__)
    return "x86";
#elif defined(__aarch64__)
    return "arm64";
#else
    return "?";
#endif
}

void LogExitWithoutReturn()
{
    if (!sMainReturned)
    {
        SDL_Log("exit() called before the game returned");
    }
}
} // namespace

void port_StartLog(int argc, char** argv)
{
#if defined(_WIN32)
    const wchar_t* pEnvPath = _wgetenv(L"GTA2_LOG_FILE");
    if (pEnvPath)
    {
        CreateLog(Utf8(pEnvPath), false); // reG2-3D
    }
#else
    if (const char* pEnvPath = getenv("GTA2_LOG_FILE"))
    {
        CreateLog(pEnvPath, false); // reG2-3D
    }
#endif
    sWriteTried = sEveryLine = S().mToFile = S().mFile != NoFile(); // reG2-3D
    for (int i = 1; i < argc; i++)
    {
        sLogName = strcmp(argv[i], "--server") ? sLogName : "reG23D-server.log"; // reG2-3D
    }
    SDL_GetLogOutputFunction(&sDefaultOutput, &sDefaultUserData);
    SDL_SetLogOutputFunction(LogOutput, NULL);

#if defined(_WIN32)
    wchar_t exe[MAX_PATH] = L"";
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    const std::string exePath = Utf8(exe);
    const std::string cmdLine = Utf8(GetCommandLineW());
#else
    const std::string exePath = argc > 0 ? argv[0] : "?";
    std::string cmdLine;
    for (int i = 0; i < argc; i++)
    {
        cmdLine += (i ? " " : "") + std::string(argv[i]);
    }
#endif
    char date[32] = "";
    const time_t now = time(NULL);
    strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", localtime(&now));
    // reG2-3D (turn 1193): what a report needs first, a line each
    SDL_Log("===== reG2-3D %s, %s, started %s =====", port_BuildId(), Arch(), date);
    SDL_Log("System: %s, %d processor threads, %d MB of memory", OsVersion().c_str(), SDL_GetNumLogicalCPUCores(), SDL_GetSystemRAM());
    SDL_Log("Program: %s", exePath.c_str());
    SDL_Log("Command line: %s", cmdLine.c_str());
    char klid[KL_NAMELENGTH] = "";
    GetKeyboardLayoutNameA(klid);
    std::string locales;
    if (SDL_Locale** ppLocales = SDL_GetPreferredLocales(NULL))
    {
        for (int i = 0; ppLocales[i] && i < 4; i++)
        {
            locales += (i ? ", " : "") + std::string(ppLocales[i]->language) + (ppLocales[i]->country ? std::string("-") + ppLocales[i]->country : "");
        }
        SDL_free(ppLocales);
    }
    SDL_Log("Keyboard layout %s, locales %s", klid, locales.c_str());
    atexit(EndWriter); // reG2-3D (turn 1026): after the next
    atexit(LogExitWithoutReturn);
}

const char* port_WriteLog()
{
    { // reG2-3D
        Guard lock(S().mLock);
        ToFile(S());
    }
    Drain();
    return S().mPath.c_str();
}

// reG2-3D (turn 1026): the 3D layer's text: whole lines, or parts of one.
void port_LogText(const char* text)
{
    std::vector<std::string> lines;
    {
        State& s = S(); // reG2-3D
        Guard lock(s.mLock);
        s.mPartial += text;
        for (size_t eol; (eol = s.mPartial.find('\n')) != std::string::npos; s.mPartial.erase(0, eol + 1))
        {
            if (eol) // reG2-3D
            {
                lines.push_back(Stamped("", s.mPartial.substr(0, eol))); // reG2-3D
            }
        }
    } // reG2-3D
    for (const std::string& line : lines) // reG2-3D
    {
#if defined(__EMSCRIPTEN__)
        Add(line, false);
#else
        Add(line, true);
#endif
    }
} // reG2-3D

std::string port_WithLogPath(const char* text)
{
    const char* path = port_WriteLog();
    return *path ? std::string(text) + "\n\nThe log: " + path : text;
}

void port_LogWrite(const char* text, size_t size)
{
    Write(text, size);
}

void port_LogExit(int code)
{
    sMainReturned = true;
    SDL_Log("===== Exit code %d after %.0f s, %u warnings, %u errors in this log =====", code, SDL_GetTicks() / 1000.0, sWarnings, sErrors);
    // reG2-3D (turn 1026): Android ends the process without the exit handlers
    if (S().mToFile)
    {
        Drain();
    }
}
