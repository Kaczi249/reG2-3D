// PUNCH: attack with the fists even with a weapon drawn (port/src/punch.hpp).
#include "punch.hpp"

#if defined(GTA2_PORT)

#include "Game.hpp"
#include "Player.hpp"
#include "input_bits.hpp"
#include "loading.hpp"
#include "saves.hpp"
#include "settings.hpp"
#include "winmain.hpp"
#include "../vr/vr_play.hpp" // reG2-3D (PLAN-VR)
#include <stdio.h>
#include <stdlib.h>

// compat/src/pad.cpp: the PUNCH control held (its pad button, key or second key), and the option's switch (whether
// the pad button shared with HORN OR TAUNT is the punch's).
bool port_PunchHeld();
bool port_PunchOn();

namespace PortPunch
{
namespace
{
// REG2_3D_PUNCHDBG=1: the input word's attack bit and the fists following the control.
const bool sDbg = getenv("REG2_3D_PUNCHDBG") != NULL;
bool sWas;
} // namespace

bool Enabled()
{
    return PortSettings::Punch() && !IsNetworkGame();
}

bool Held()
{
    Player* p = gGame_0x40 ? gGame_0x40->mLocalPlayer : NULL;
    // On foot only: a punched car fires nothing (the rat port's PUNCH is the on-foot button).
    const bool onFoot = p && p->mPlayerPed && p->mPlayerPed->get_car() == NULL;
    const bool on = Enabled() && !PortSaves::Replaying() && port_PunchHeld() && onFoot;
    if (sDbg && on != sWas)
    {
        sWas = on;
        fprintf(stderr, "[punch] %s\n", on ? "held: the fists, the weapon stays drawn" : "released");
    }
    return on;
}

u32 InputWord(u32 inputs)
{
    if (Held())
    {
        inputs |= input_bit::Attack;
    }
    // reG2-3D (PLAN-VR): the magazine, the holsters and the blows of the headset's hands
    inputs = PortVRPlay::InputWord(inputs);
    return PortLoading::InputWord(inputs); // reG2-3D (turn 1136): not what was pressed while the level loaded
}
} // namespace PortPunch

bool port_PunchOn()
{
    return PortPunch::Enabled();
}
#endif
