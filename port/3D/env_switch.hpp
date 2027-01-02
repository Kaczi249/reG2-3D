#pragma once

#include <atomic>
#include <cstdlib>

// Turn 1213: a switch that is asked for inside a loop. getenv walks the whole environment, and the walks of a frame asked it some
// 800 times, once for every body of every pass. PORT_ENV("NAME") asks it once and again only after the test API's `env` has
// changed something (ApiSetEnv in frame3d.cpp).
namespace PortEnv
{
inline std::atomic<unsigned int> gChanges{1u};

inline const char* Ask(const char* pName, unsigned int& at, const char*& pValue)
{
    const unsigned int now = gChanges.load(std::memory_order_relaxed);
    if (at != now)
    {
        pValue = getenv(pName);
        at = now;
    }
    return pValue;
}
} // namespace PortEnv

#define PORT_ENV(name)                                \
    ([]() -> const char* {                            \
        static thread_local unsigned int sAt = 0;     \
        static thread_local const char* spValue = nullptr; \
        return PortEnv::Ask(name, sAt, spValue);      \
    }())
