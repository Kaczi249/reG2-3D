// SDL's main library on Android (android/README.md): the setup, then the game. The setup's dialogs can't run in the
// game's global constructors there: those run while the system's loader is locked, which the dialogs' threads need.
#include "setup.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <android/log.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h> // reG2-3D: PumpLog's memmove
#include <unistd.h>

namespace
{
int sLogPipe[2];

// reG2-3D: the pipe is read with read(), not through a FILE: a thread waiting in fgets holds its stream's lock, and the
// fflush(NULL) at the end of the game's main (and exit's own) waits for every stream's. The game then never ended:
// QUIT left its last frame on the screen (GitHub #64).
void* PumpLog(void*)
{ // reG2-3D: no fdopen
    char line[1024];
    size_t used = 0; // reG2-3D
    for (;;)
    {
        // reG2-3D
        const ssize_t got = read(sLogPipe[0], line + used, sizeof(line) - 1 - used);
        if (got <= 0)
        {
            break;
        }
        used += static_cast<size_t>(got);
        // reG2-3D: each whole line; a line longer than the buffer in pieces.
        size_t start = 0;
        for (size_t i = 0; i < used; i++)
        {
            if (line[i] == '\n' || (i + 1 == sizeof(line) - 1 && start == 0))
            {
                const char last = line[i + 1];
                line[i + 1] = 0;
                __android_log_write(ANDROID_LOG_INFO, "reG2", line + start);
                line[i + 1] = last;
                start = i + 1;
            }
        }
        memmove(line, line + start, used - start); // reG2-3D
        used -= start;
    }
    return NULL;
}

// stdout and stderr to logcat: an app's go nowhere, and the port's diagnostics print there (GTA2GL_STATS, crashes).
void LogStdio()
{
    pthread_t thread;
    if (pipe(sLogPipe) == 0 && pthread_create(&thread, NULL, PumpLog, NULL) == 0)
    {
        setvbuf(stdout, NULL, _IOLBF, 0);
        setvbuf(stderr, NULL, _IOLBF, 0);
        dup2(sLogPipe[1], STDOUT_FILENO);
        dup2(sLogPipe[1], STDERR_FILENO);
        pthread_detach(thread);
    }
}
} // namespace

int main(int argc, char** argv)
{
    LogStdio();
    // The app's "Import GTA2 files" shortcut (GameActivity.java): the setup's screens even with the game's data there.
    const bool forceSetup = getenv("REG2_SETUP") != NULL;
    unsetenv("REG2_SETUP");
    if (!port_PrepareGameFolder(forceSetup, false, NULL))
    {
        return 0; // the player left the setup
    }
    void* pGame = dlopen("libmain.so", RTLD_NOW | RTLD_GLOBAL);
    SDL_main_func gameMain = pGame ? reinterpret_cast<SDL_main_func>(dlsym(pGame, "SDL_main")) : NULL;
    if (!gameMain)
    {
        SDL_Log("libmain.so: %s", dlerror());
        return 1;
    }
    return gameMain(argc, argv);
}
