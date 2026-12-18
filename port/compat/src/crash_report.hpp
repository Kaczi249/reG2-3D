#pragma once
// reG2-3D: the Windows half of the crash report (port_InstallCrashReport in compat/src/main.cpp covers the
// Unix signal handlers). No-op on platforms without SEH.
void port_InstallWindowsCrashFilter();
