// Oil changes and coolant flushes (Dead Iron UE; the person, 2026-11-30: a removable sump plug and a
// radiator drain tap on every vehicle, a tub to catch it, a place to pour the waste, and a purpose for
// it all). Docs/Fix.md "Oil changes and coolant flushes".
//
// Her oil and coolant wear out as she runs (SystemsState::OilAge, CoolantAge: 0 fresh .. 1 spent).
// Worn oil already thins her oil pressure and drags at her engine (the truck sim's oilAge and
// oldOilFriction, Dead Iron's own); here, as she runs on it, it wears her engine and, well past due,
// her rings (the `compression` fault: she smokes blue, burns oil and loses power). Worn coolant furs
// her radiator's core (its wear: she runs hotter). Topping up only mixes fresh with old (Service.cpp
// Pour): the only way back to clean is to drain her and fill her afresh.
//
// The sump plug is a part (Tools/vehicles/drains.py: place `sumpPlug` under her engine, undone with the
// torque wrench and carried like any part): undone or out, her oil runs out of the hole. The radiator's
// drain tap is turned by hand (FixState::bRadTap). What runs out each tick is given back in litres for
// the game to catch in a drain tub under her, or spill on the ground.
//
// Plain C++17, no Unreal types.
#pragma once

#include "Fix/FixSpec.h"
#include "Fix/Service.h"
#include "Vehicle/Truck.h"

namespace DeadIronFix
{
// The sump plug's place on her (vehicle.json, the workshop's register).
inline constexpr const char* SumpPlug = "sumpPlug";

// Whether her sump is open: her plug undone or out, with her engine in her.
bool SumpOpen(const TruckState& T);
// The radiator's drain tap opened or shut by hand. False if refused (no radiator on her) or no change.
bool SetRadTap(TruckState& T, FixState& F, bool bOpen);

// What ran out of her this tick (litres).
struct Drained
{
	double Oil = 0, Coolant = 0;
};
// Her open sump and open radiator tap for Dt seconds: the levels fall (faster when full, slowing as they
// empty), and what ran out is returned.
Drained StepDrain(const FixSpec& S, TruckState& T, const FixState& F, double Dt);
// Her oil and coolant wearing as she runs for Dt seconds, and what worn oil and coolant do to her.
void StepFluidAge(const FixSpec& S, TruckState& T, double Dt);

// How it looks: her oil on the dipstick (0 clean and golden .. 1 black and thin) and her coolant in the
// radiator's neck (0 clean .. 1 rusty brown), and those in words.
double OilDirt(const TruckState& T);
double CoolantDirt(const TruckState& T);
const char* OilWords(double Dirt);
const char* CoolantWords(double Dirt);
// Her oil or coolant due a change (worn past this, the words say so).
inline constexpr double ChangeDue = 0.6;
} // namespace DeadIronFix
