#include "lighting3d.hpp"

#include <stdlib.h>
#include <string.h>

namespace PortLighting
{
namespace
{
// Read once: REG2_3D_LIGHTING=classic|0 is the measurement switch and overrides the menu for the whole run.
bool ReadModernSwitch(bool* pHasSwitch)
{
    const char* pSwitch = getenv("REG2_3D_LIGHTING");
    *pHasSwitch = pSwitch && *pSwitch;
    if (*pHasSwitch)
    {
        return strcmp(pSwitch, "classic") != 0 && strcmp(pSwitch, "0") != 0;
    }
    return true;
}

bool sModern = true;
} // namespace

bool Modern()
{
    static bool sHasSwitch = false;
    static const bool sSwitchModern = ReadModernSwitch(&sHasSwitch);
    return sHasSwitch ? sSwitchModern : sModern;
}

void SetModern(bool modern)
{
    sModern = modern;
}

const char* ModeName()
{
    return Modern() ? "modern" : "classic";
}
} // namespace PortLighting
