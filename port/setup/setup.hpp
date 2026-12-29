// The game folder, and the first-start setup that fills it.
#pragma once

#include <string>

// reG2-3D: the per-user folder's name (SDL_GetPrefPath). Not upstream's "reG2": the two games must not share settings,
// saves and logs. The shader cache is in it too (3D/shader_common.cpp).
#define PORT_USER_FOLDER "reG2-3D"
#define PORT_OLD_USER_FOLDER "reG2" // upstream's, and reG2-3D's up to 0.1.3: copied from once, never written

// Enters the game folder: dataDir (--data: the game folder or its data folder), else $GTA2_DIR, else
// $RECOMPLAUNCHER_DATA, else the current folder or the executable's when it holds the game's data, else the
// per-user folder. In RecompLauncher's or the per-user one the setup runs if it has no game data (or with
// forceSetup). A server never runs the setup: it checks for its own files only and logs the missing ones.
// Before the game's global constructors, which read files from it. False: quit.
bool port_PrepareGameFolder(bool forceSetup, bool server, const char* dataDir);

// --prepare, RecompLauncher's setup step: the game folder (as above) filled from source without a window, with
// "progress <0 to 1> <text>" lines on stdout. Without source, only checked. The exit code, and why it failed.
int port_Prepare(const char* dataDir, const char* source, std::string* pError);

struct SDL_Window;

// The reG2 logo as the window's icon on Linux. On Windows windows take the exe's icon, on macOS
// the bundle's, which a window icon would replace in the Dock.
void port_SetWindowIcon(SDL_Window* pWindow);
