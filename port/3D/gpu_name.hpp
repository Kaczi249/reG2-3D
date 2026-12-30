#pragma once

#include <ctype.h>
#include <string.h>

// Is this GL_RENDERER a graphics unit inside the processor? It shares the memory with it, which the start's measurement
// (device_bench.hpp) hardly touches and a frame with many targets does. A name not known here counts as a card.
namespace PortGpuName
{
inline bool Integrated(const char* pName)
{
    const auto has = [pName](const char* pText) { return strstr(pName, pText) != nullptr; };
    if (has("Intel"))
    {
        // Cards: Arc A380, A770, B580 and the like, Iris Xe MAX. "Arc(TM) Graphics" and "Arc 140V" are in the processor.
        const char* pArc = strstr(pName, "Arc");
        for (const char* p = pArc; p && *p && *p != ','; p++)
        {
            if ((p[0] == 'A' || p[0] == 'B') && p > pName && p[-1] == ' ' && isdigit(static_cast<unsigned char>(p[1])))
            {
                return false;
            }
        }
        return !has("Xe MAX") && !has("(DG1") && !has("(DG2") && !has("(BMG");
    }
    if (has("AMD") || has("Radeon") || has("ATI "))
    {
        if (has("8050S") || has("8060S"))
        {
            return false; // as fast as a middling card
        }
        if (has("Ryzen") || has("Athlon"))
        {
            return true; // Mesa names the processor
        }
        if (has("navi") || has("NAVI") || has("vega10") || has("vega20"))
        {
            return false; // a card Mesa has no name for yet: "AMD Radeon Graphics (radeonsi, navi48, ...)"
        }
        const char* pRadeon = strstr(pName, "Radeon");
        if (!pRadeon)
        {
            return false;
        }
        if (has("Graphics") && (!has(" RX ") || has("Vega")))
        {
            return true; // "Radeon(TM) Graphics", "Radeon(TM) RX Vega 10 Graphics"
        }
        // "Radeon 610M" to "890M"; a notebook's card is an RX and has four digits.
        for (const char* p = pRadeon; *p; p++)
        {
            if (p[0] == ' ' && isdigit(static_cast<unsigned char>(p[1])) && isdigit(static_cast<unsigned char>(p[2])) &&
                isdigit(static_cast<unsigned char>(p[3])) && p[4] == 'M')
            {
                return true;
            }
        }
        return false;
    }
    return has("Adreno");
}
} // namespace PortGpuName
