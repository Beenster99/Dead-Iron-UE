// THE FAULT MODEL: every fault a truck can be found with, as data, the same for every kind
// (Dead Iron src/sim/faults.ts at 64766a9), and the starting conditions that deal them
// (faults.ts CONDITION_FAULTS, systems.ts newSystems). Plain C++17, no Unreal types.
//
// Each fault names the system it belongs to, the slot it lives on (null: a supply run out), how
// it is DEALT onto a truck (a starting state, no more) and how much of it she has NOW (0 once it
// has been put right). What a fault does is never written here: the engine, batteries, fuel and
// cooling in Sim/Vehicle read the state and every symptom follows from it. That is the rule the
// whole stage keeps (Dead Iron's "model, not script"): nothing anywhere says "this truck has a
// flat battery"; the volts are low, so the starter clicks.
//
// Where a fault's state is a running quantity (a battery's charge, the air in the fuel line, the
// stop lever's rust) it is on TruckState::Systems (the truck sim's) or FixState (Service.h: the
// few quantities Dead Iron keeps that the drive does not need); where it is a property of the part
// (a starter's worn brushes, a radiator's leak) it is the part's own record (TruckState::Fit), so
// a fault on a part that comes off goes with the part (the teardown's rules).
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Fix/FixSpec.h"
#include "Fix/Service.h"
#include "Vehicle/Truck.h"

namespace DeadIronFix
{
using DeadIronSim::TruckState;
using DeadIronSim::VehicleSpec;

// Dead Iron's FaultSystem (the owner's list).
enum class ESystem
{
	Electrical,
	Ignition,
	Fuel,
	Lubrication,
	Cooling,
	Engine,
	Drivetrain,
	Brakes,
	Steering,
	Tyres,
};

// A uniform random number in [0, 1): the caller's (seeded on the host, so a game is replayable).
using Random = std::function<double()>;

struct FaultDef
{
	const char* Id;
	ESystem System;
	// Her slot it lives on (nullptr: a supply run out, the tank).
	const char* Slot;
	// What putting it right takes (Dead Iron severity.ts): 1 a quick fix with what a truck carries,
	// 2 a part carried out to her, 3 a major part lifted in by a crane, 4 not mended out there.
	int Needs;
	// What it is, in plain words (for the docs and the tests: the game never says it).
	const char* What;
	// Not dealt onto an estate's wrecks, only asked for by name.
	bool bEstate;
	// Whether the truck sim models what it does yet (petrol ignition and tracks are not ported:
	// Docs/VehicleSim.md). A fault that isn't is never dealt.
	bool bModelled;
	void (*Deal)(TruckState& T, FixState& F, const FixSpec& S, const Random& R);
	double (*Present)(const TruckState& T, const FixState& F, const FixSpec& S);
};

// Every fault, in Dead Iron's order.
const std::vector<FaultDef>& Faults();
const FaultDef* FaultById(const std::string& Id);

// Dead Iron's Condition: how she was found. `healthy` and the bodges/situations are here too.
// The yard's three starting faults (Dead Iron's first slice, docs/SPEC.md) are
// "batteries", "fuel" (a dry tank and air in the line) and "stop" (a seized stop lever).
const std::vector<std::string>& Conditions();
// The faults a condition deals (empty for healthy, neglected, stuck, jumped, rushed).
std::vector<std::string> ConditionFaults(const std::string& Condition);
// Whether a fault can be had on this kind: she has the slot it lives on (a petrol engine has no
// stop lever). (Dead Iron faultApplies.)
bool FaultApplies(const FaultDef& F, const VehicleSpec& Kind);
// Whether every fault a condition deals (or its stand-in) can be had on this kind, and is modelled.
bool ConditionFits(const std::string& Condition, const VehicleSpec& Kind);

// Sets her up as found in this condition (Dead Iron newSystems, then faultsAtStart): she has stood
// for years, so low on coolant and oil, stopped by the stop (the pump's lever over at stop), her
// fuel gauge's sender stuck; then the condition's faults, each dealt by its own rule. `T` must be a
// truck the sim has just made healthy (TruckSim::NewTruck); F is reset first. False if the
// condition is unknown (she is left healthy).
bool DealCondition(TruckState& T, FixState& F, const FixSpec& S, const std::string& Condition, const Random& R);

// (D3) The conditions the parts book's "Won't run" picks from ("random"), and the small running troubles a
// rough runner ("neglected") has RoughChance of being found with one of. Docs/EngineFaults.md.
const std::vector<std::string>& WontRunConditions();
// How many of Faults() are fault-finding stage D3's engine faults (EngineFaults.inl).
size_t EngineFaultCount();
const std::vector<std::string>& RoughConditions();
constexpr double RoughChance = 0.6;
// "random" (or empty): one of WontRunConditions her kind can have, by R; any other condition as it is.
std::string PickCondition(const std::string& Condition, const VehicleSpec& Kind, const Random& R);

// The faults she has now, by id (for the tests and the host's log; the game never names them).
std::vector<std::string> FaultsOf(const TruckState& T, const FixState& F, const FixSpec& S);

// (D4, Docs/RunningGear.md) The running gear's faults (charging and lamps, clutch and gearbox, axles, brakes,
// steering and suspension), by id; the ones an old truck has picked up with age (Age 0 new .. 1 a wreck: none
// below 0.5, one or two from 0.8, two or three on a wreck), only those her kind can have; and dealing them.
const std::vector<std::string>& RunningGearFaults();
std::vector<std::string> GearWear(const VehicleSpec& Kind, double Age, const Random& R);
void DealGearWear(TruckState& T, FixState& F, const FixSpec& S, double Age, const Random& R);
// How old a truck found in that condition is, for her running gear's wear (DealGearWear): 0 a sound one.
double ConditionAge(const std::string& Condition);
} // namespace DeadIronFix
