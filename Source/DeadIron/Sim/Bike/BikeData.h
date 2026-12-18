// [Dead Iron] A bike's riding numbers from its data file (Data/Bikes/<id>/ride.json, Docs/Bikes.md) into
// Torque Shed's BikeSpec. Torque Shed works a bike's spec out from its catalogue parts (Fit/BikeRideSpec); Dead
// Iron's bikes are whole machines with no parts to swap (the person, 18 Dec 2026: no maintenance at first), so
// each has its numbers written once. Plain C++ (SimTest/Bike).
#pragma once

#include "BikeSpec.h"

#include <string>

namespace DeadIronSim
{
struct Json;
}

namespace TorqueSim
{
// Fills Out from the file's JSON (keys as Data/Bikes/corvano_mx/ride.json) and finishes it (BikeSpec::Finish).
// False, with Error, when something it needs is missing or makes no sense.
bool BikeSpecFromJson(const DeadIronSim::Json& J, BikeSpec& Out, std::string* Error = nullptr);
bool LoadBikeSpec(const std::string& Path, BikeSpec& Out, std::string* Error = nullptr);
// The tank's size (litres) the file gives, 0 when none.
double BikeTankLitres(const DeadIronSim::Json& J);
} // namespace TorqueSim
