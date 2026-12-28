// reG2-3D plugin API (the loader: port/src/plugins.cpp; docs-3d/REFERENCE-3D.md, "Plugins").
//
// A plugin is a shared library put in `plugins/` or `scripts/` next to the game binary or in the game folder
// (reG2-3D's own folders; an ASI plugin built for the original gta2.exe cannot run here, its code points at the
// original executable's addresses and the Windows API):
//
//   Windows                      *.asi, *.dll     a PE DLL built against this header
//   Linux / macOS / Android      *.so, *.dylib, *.asi (an ELF / Mach-O shared object)
//
// The loader opens every plugin at start-up and calls, when the library exports them:
//
//   int  reG2_PluginInit(const Reg2PluginApi* api)   the reG2 entry, the host API table below
//   void InitializeASI(void)                          the ASI loader's entry, no arguments (called after reG2_PluginInit)
//   void reG2_PluginShutdown(void)                    optional, at exit
//
// `reG2_PluginInit` returns 0 when the plugin is fine; nothing breaks when it returns something else. The API is
// versioned: check `api->version` (and `api->size` before reading fields past what the host has).
#ifndef REG2_PLUGIN_H
#define REG2_PLUGIN_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define REG2_PLUGIN_API_VERSION 1u

#if defined(_WIN32)
#define REG2_PLUGIN_EXPORT __declspec(dllexport)
#else
#define REG2_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif

typedef struct Reg2PluginApi
{
    uint32_t size;    // sizeof(Reg2PluginApi) of the host
    uint32_t version; // REG2_PLUGIN_API_VERSION

    const char* (*game_version)(void); // the game's version string ("0.1.0-dev" etc.)
    void (*log)(const char* text);     // a line in the game's log

    // The local player. Every function returns 0 / false while no single-player game is running.
    int (*get_money)(void);
    void (*set_money)(int money);
    int (*get_health)(void);
    void (*set_health)(int health);
    int (*get_wanted_stars)(void);
    void (*set_wanted_stars)(int stars);
    void (*set_invulnerable)(int on);
    void (*set_invisible)(int on);
    int (*give_weapon)(int weapon_kind, int clips); // weapon_type (0 pistol .. 10 dual pistol), clips of 10 rounds
    int (*give_powerup)(int powerup_index);         // power_up_indices (0 multiplier .. 12 instant gang)

    // The current vehicle (0 / false without one).
    int (*spawn_car)(int model, int remap); // a car_model_enum model spawned by the player; remap -1 random
    int (*repair_car)(void);

    // Position in the game's world units (blocks).
    int (*get_player_pos)(float* x, float* y, float* z);
    int (*teleport)(float x, float y);

    // A function called every game logic step (about 30 a second): the plugin's upkeep. 0 when the table is full.
    int (*register_tick)(void (*fn)(void));
} Reg2PluginApi;

#ifdef __cplusplus
}
#endif

#endif // REG2_PLUGIN_H
