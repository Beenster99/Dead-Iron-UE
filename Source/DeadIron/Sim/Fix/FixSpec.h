// The numbers the find-and-fix rules read that the truck sim's VehicleSpec does not keep: from the
// same kind file (Data/Sim/Vehicles/<kind>.json, Dead Iron's own key names: look one up in its
// src/config.ts), and from Data/Fix/fix.json (Dead Iron CONFIG.tools and the dash's lamps).
// Plain C++17, no Unreal types.
#pragma once

#include <array>
#include <string>

#include "Vehicle/VehicleSpec.h"

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronFix
{
// Dead Iron CONFIG.tools (and dash): the same for every kind.
struct ToolSpec
{
	// Cans, litres when full; pour rates, litres a second; the radiator's and sump's full litres.
	double Jerry = 20, Water = 10, EngineOil = 5;
	double PourJerry = 2.5, PourWater = 1.2, PourOil = 0.5;
	// Gear oil (a squeezed bottle into a level plug) and brake fluid (into the reservoir), litres a second;
	// how long the spanner held on a bleed nipple takes to push every bubble out of her pipes (s).
	double PourGearOil = 0.25, PourBrakeFluid = 0.12, BleedFull = 8.0;
	double Radiator = 18, Sump = 12;
	// The foot pump: a tyre's pressure gained per second of pumping (0 flat .. 1 right), and lost per second
	// with the chuck's release button held (the tyre let down at its valve).
	double PumpPerSecond = 0.11, LetDownPerSecond = 0.06;
	// Driven off faster than this (m/s) with the booster's leads on, they pull off.
	double BoosterSlipSpeed = 1.5;
	// The dash's warning lamps: oil below this (bar), water at or above this (deg C).
	double OilWarn = 1.0, TempWarn = 98;
	// Desktop: a stroke of the primer every this many seconds while the button is held; the stop
	// lever worked this much of a full push or pull a second.
	double PrimeBeat = 0.75, StopWorkRate = 1.6;
	// The bleed screw: a turn of the spanner takes this long (s).
	double BleedTurn = 0.6;
	// Oiled with penetrating oil: how long a squirt takes (s).
	double OilSquirt = 0.8;
	// Water dispersant sprayed on a damp starter and dynamo: how much of the damp a second of spraying
	// takes off (Dead Iron UE: Wading.h's damp electrics).
	double DispersantRate = 0.4;
	// (Dead Iron UE) Oil and coolant draining (Sim/Fix/Drain.h, Data/Fix/fix.json "drain"): what runs out
	// of her sump with the plug out and her radiator with its tap open (litres a second when full; it
	// slows as the level falls), how long her oil and coolant last (seconds of running at idle revs, more
	// revs wear it faster), and what worn oil and coolant do to her as she runs: her engine wears (a
	// second at age 1; it goes with the square of the age), her rings go past OilRingsFrom, her
	// radiator's core furs up.
	double SumpFlow = 0.35, TapFlow = 0.3;
	double OilLife = 10800, CoolantLife = 36000;
	double DirtyWear = 0.00004, DirtyRings = 0.00002, OilRingsFrom = 0.7, CoolantFur = 0.00002;

	bool FromJson(const DeadIronSim::Json& J);
};

// A kind's own numbers for the rules (beside its VehicleSpec).
struct FixSpec
{
	const DeadIronSim::VehicleSpec* Truck = nullptr;
	ToolSpec Tools;

	// electrics.flat: a worn-out pair's health, and the charge they are found at.
	double FlatHealth = 0.22;
	std::array<double, 2> FlatCharge{0.06, 0.3};
	// fuelSystem
	double Capacity = 120, AbandonedTank = 22, StuckSender = 0.3, Stroke = 0.03, ShutLimit = 0.4;
	double StopWorkOiled = 0.13, StopWorkDry = 0.004;
	std::array<double, 2> WaterDealt{0.72, 1};
	// cooling.start, oil.start: what an old truck is found with (shares of full).
	double CoolantStart = 0.45, OilStart = 0.55;
	std::array<double, 2> LeakDealt{0.5, 1};
	// engine
	std::array<double, 2> WornDealt{0.55, 0.8};
	double WornSmoke = 0.45;
	struct
	{
		double Clean = 0.15, Haze = 0.14, Puff = 0.85, Step = 0.3, Early = 0.2, Sound = 0.3, ColdSound = 0.3, Petrol = 0.25;
		std::array<double, 2> Size{0.5, 1.7};
	} OldSmoke;
	double CompressionSound = 30, CompressionFullAt = 150;
	// running.dealt.perished, brakes.slack
	std::array<double, 2> PerishedDealt{0.6, 1}, SlackDealt{0.85, 1};
	// Her best torque beside the Ranger's (how big her exhaust is: Dead Iron exhaustSize).
	double ExhaustSize = 1;

	// Reads a kind file (the one VehicleSpec was loaded from) and the tools' file. `Ranger` is the
	// Ranger's own spec for the exhaust's size (null: her own size is 1).
	bool FromJson(const DeadIronSim::Json& Kind, const DeadIronSim::Json* Tools, const DeadIronSim::VehicleSpec& Spec, const DeadIronSim::VehicleSpec* Ranger,
				  std::string* Error = nullptr);
	static bool LoadFiles(const std::string& KindPath, const std::string& ToolsPath, const DeadIronSim::VehicleSpec& Spec, FixSpec& Out,
						  const DeadIronSim::VehicleSpec* Ranger = nullptr, std::string* Error = nullptr);
};
} // namespace DeadIronFix
