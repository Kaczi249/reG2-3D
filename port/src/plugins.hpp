// The plugin loader: shared libraries (reG2-3D's plugin API, port/include/reg2_plugin.h) from the `plugins` and
// `scripts` folders next to the game binary and in the game folder. Port of the idea of Ultimate ASI Loader
// (ThirteenAG) for every platform reG2-3D runs on: there is no PE proxy DLL here — the loader is the game itself,
// and a plugin is a native shared library of the platform.
//
//   Windows                      *.asi, *.dll
//   Linux / macOS / Android      *.so, *.dylib, *.asi (when the file is an ELF / Mach-O shared object)
//
// REG2_3D_NO_PLUGINS=1 turns the loader off; REG2_3D_PLUGIN_DIR=<dir>[;<dir>] (':' on Unix) adds folders to search.
#pragma once

namespace PortPlugins
{
// Opens the plugins, once: the first call from the main entry, a later one is a no-op. Safe to call without a game.
void Load();
// Calls the plugins' reG2_PluginShutdown and unloads them (at exit).
void Shutdown();
// How many plugins are loaded.
int Count();
} // namespace PortPlugins
