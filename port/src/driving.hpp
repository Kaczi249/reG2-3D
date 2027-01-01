// VEHICLE HANDLING: a second handling model for the player's vehicles, beside the original one (docs-3d/REFERENCE-3D.md,
// "VEHICLE HANDLING").
//
// ORIGINAL is the game's own (Source/CarPhysics.cpp), untouched. MODERN replaces only the part of a physics step between
// the pedals and the new velocity: the steering, the engine, the brakes and the tyres. Collisions, slopes, damage, the
// skid marks, the sounds and every per-model number (data/nyc.gci) stay the game's.
//
// MODERN drives the car the player sits in, in single player. Traffic, a cab with its trailer, the trains, a car in the
// air, in water or spinning on oil, and network games keep the original handling. A replay has the one it was recorded with.
#pragma once

#include "types.hpp"

class CarPhysics;

namespace PortDriving
{
// The option is MODERN, in a game it applies to (compat/src/pad.cpp: the stick's whole travel steers then).
bool Modern();
// A level starts: nothing is carried over from the last one.
void Start();
// One step of the MODERN handling, in place of UpdateSteeringAngle, ApplyInputsAndIntegratePhysics,
// StabilizeVelocityAtSpeed and EnforceGearSensitiveMaxSpeed. False: this car's step is the original's.
bool Step(CarPhysics* pPhysics);
// REG2_3D_DRIVEDBG=1: a line per step of the player's car, whichever handling drove it.
void Trace(CarPhysics* pPhysics);
} // namespace PortDriving
