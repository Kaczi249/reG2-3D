// reG2-3D: a crash used to end the process with nothing but an exit code, which is why the intermittent one took a
// whole session to even localise. On Windows this writes the exception code, the faulting address and the call
// stack before letting the process die, so the next run says where it happened; on Linux the same job is done by gdb
// or a -fsanitize=address build. Kept out of compat/src/main.cpp so the port's entry point stays as upstream wrote it
// (docs-3d/UPSTREAM-3D.md).

#include "crash_report.hpp"

#include <cstdio>

#if defined(_WIN32)
#include <windows.h>

namespace
{
LONG WINAPI PortCrashFilter(EXCEPTION_POINTERS* pInfo)
{
    fprintf(stderr, "[crash] exception 0x%08x at %p\n", pInfo->ExceptionRecord->ExceptionCode,
            pInfo->ExceptionRecord->ExceptionAddress);
    void* frames[32];
    const USHORT count = CaptureStackBackTrace(0, 32, frames, NULL);
    for (USHORT i = 0; i < count; i++)
    {
        fprintf(stderr, "[crash]   #%02u %p\n", i, frames[i]);
    }
    fflush(stderr);
    return EXCEPTION_EXECUTE_HANDLER;
}
} // namespace
#endif

void port_InstallWindowsCrashFilter()
{
#if defined(_WIN32)
    SetUnhandledExceptionFilter(PortCrashFilter);
#endif
}
