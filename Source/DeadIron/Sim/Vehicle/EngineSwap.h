// A truck's tuning with the engine in her (Docs/DieselConversion.md), plain C++ with no Unreal types.
//
// A kind's bay may take other engines than her own: each is a place of its own in her vehicle.json (the
// Scout's `engineDiesel`, in instead of her `engine`), and her tuning (Data/Sim/Vehicles/<kind>.json) says
// under "engines" what each changes: its own "engine" block (fuel, torque curve, cylinders, starter, glow
// plugs or ignition) and her "slots" (an injection pump in place of a carburettor). So the engine fitted
// decides whether she is petrol or diesel and how she pulls: the game builds her a TruckSim of her own
// from WithEngine's tuning (VehicleUpgrades/DIVehicleUpgradeSubsystem), and the fixing reads its FixSpec
// from the same.
#pragma once

#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;

// The engine places her tuning has an "engines" entry for (her own "engine" is not among them).
std::vector<std::string> EngineChoices(const Json& Tuning);
// Her tuning with the engine at Place in her: every key of its entry put in place of hers ("slots"
// merged key by key: a null slot is one she then hasn't got). Place "" or "engine": as she is. False (and
// Error says why) if her tuning has no such entry.
bool WithEngine(Json& Tuning, const std::string& Place, std::string* Error = nullptr);
// "petrol" or "diesel": the fuel of the engine at Place ("" or "engine": her own).
std::string EngineFuel(const Json& Tuning, const std::string& Place);
} // namespace DeadIronSim
