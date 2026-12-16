// V3 mechanics core (Source/DeadIron/Sim/V3/Mechanics, Docs/V3.md M3): the workbook's Core faults against the game's
// fault model on the real Surveyor sim, the output keys they derive, and the diagnostic cases they make playable.
#include "simtest.h"

#include "Fix/Faults.h"
#include "Front/TruckSave.h"
#include "Fix/FixSpec.h"
#include "Fix/Service.h"
#include "V3/Arrival.h"
#include "V3/Mechanics.h"
#include "V3/Research.h"
#include "Vehicle/RunningGear.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"

#include <algorithm>
#include <cstdio>
#include <memory>
#include <random>
#include <set>
#include <string>

using namespace DeadIronSim;
using namespace DeadIronFix;

#define CHECKS(Cond, What) SIMTEST_CHECK(Cond, std::string(What).c_str())

namespace V3MechTest
{
struct Flat : ITerrain
{
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return 0.05; }
	int Surface(double, double) const override { return SurfaceHard; }
};

struct Rig
{
	VehicleSpec Spec;
	SimWorld World;
	FixSpec Fix;
	Flat Ground;
	std::unique_ptr<TruckSim> Sim;
	TruckState T;
	FixState F;
	std::mt19937 Rng{35};

	bool Load()
	{
		std::string E;
		const std::string Path = "Data/Sim/Vehicles/surveyor.json";
		if (!VehicleSpec::LoadFile(Path, Spec, &E) || !SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &E) ||
			!FixSpec::LoadFiles(Path, "Data/Fix/fix.json", Spec, Fix, nullptr, &E))
		{
			std::printf("  can't load the Surveyor: %s\n", E.c_str());
			return false;
		}
		Sim = std::make_unique<TruckSim>(Spec, World);
		return true;
	}
	Random Rand()
	{
		return [this]() { return std::uniform_real_distribution<double>(0, 1)(Rng); };
	}
	// A sound pilot (variant v3), then the game faults dealt.
	void New(const std::vector<std::string>& GameFaults)
	{
		T = Sim->NewTruck("pilot", 0, 0, 0, Ground);
		T.Variant = "v3";
		T.AirKit = bAirKit;   // (as ADITruck sets it for the Surveyor III: V3 M7b)
		DealCondition(T, F, Fix, "healthy", Rand());
		for (const std::string& G : GameFaults)
			if (const FaultDef* D = FaultById(G)) D->Deal(T, F, Fix, Rand());
		Run(2);
	}
	void Run(double Seconds)
	{
		const int Ticks = int(Seconds * 60 + 0.5);
		for (int k = 0; k < Ticks; k++)
		{
			for (int s = 0; s < 4; s++) Sim->Step(T, 1.0 / 240, Ground);
			StepFix(Fix, T, F);
		}
	}
	// Cranks up to 8 s; then whether she is still running 20 s later.
	bool StartsAndRuns()
	{
		T.Master = true;
		T.Stop = false;
		T.Gear = 0;
		T.Starter = true;
		for (int k = 0; k < 8 * 60 && !T.Engine.Running; k++) Run(1.0 / 60);
		T.Starter = false;
		Run(20);
		return T.Engine.Running;
	}
	// On the stop (no fuel), the starter held 3 s: the fastest she turns over (rpm).
	double CrankRpm()
	{
		T.Master = true;
		T.Stop = true;
		T.Gear = 0;
		T.Starter = true;
		double Most = 0;
		for (int k = 0; k < 3 * 60; k++)
		{
			Run(1.0 / 60);
			Most = std::max(Most, T.Engine.Rpm);
		}
		T.Starter = false;
		T.Stop = false;
		Run(1);
		return Most;
	}
	// Started, then off the handbrake in first, full throttle in second for 15 s: how far (m).
	double Pull()
	{
		if (!StartsAndRuns()) return 0;
		const V3 From = T.Pos;
		T.Handbrake = false;
		T.Gear = 2;
		T.Throttle = 1;
		Run(15);
		T.Throttle = 0;
		return (T.Pos - From).Length();
	}
	// (V3 M7b) Her brakes plumbed for air, as the Surveyor III's (false: a plain Surveyor's).
	bool bAirKit = true;
	double Speed0 = 0;   // (her speed when Cruise ended)
	// From the tank empty, started and held at a fast idle: seconds until the governor first cuts out (Most if never).
	double AirUp(double Most = 600)
	{
		T.Run.Air = 0;
		T.Run.AirUnloaded = false;
		if (!StartsAndRuns()) return -1;
		T.Run.Air = 0;
		T.Run.AirUnloaded = false;
		T.HandThrottle = 0.4;
		for (int k = 0; k < int(Most); k++)
		{
			Run(1);
			if (T.Run.AirUnloaded) return k + 1;
		}
		return Most;
	}
	// Rolling at about 6 m/s in third, a full push of the brake with this much air in her tank: how far she goes (m).
	double StopWith(double AirBar)
	{
		if (Cruise() <= 0) return 0;
		T.Throttle = 0;
		T.Gear = 0;
		T.Run.Air = AirBar;
		T.Brake = 1;
		const V3 From = T.Pos;
		for (int k = 0; k < 30 * 60 && std::fabs(T.Speed) > 0.05; k++) Run(1.0 / 60);
		T.Brake = 0;
		return (T.Pos - From).Length();
	}
	// The same pull with her range and front drive levers set first (Range 1 high, 0 low).
	double PullIn(int Range, bool bFourWD)
	{
		T.Range = Range;
		T.FourWD = bFourWD;
		return Pull();
	}
	// Started, then driven off up through second into third on the flat, flat out: her speed (m/s) after.
	double Cruise()
	{
		if (!StartsAndRuns()) return 0;
		T.Handbrake = false;
		T.Gear = 2;
		T.Throttle = 1;
		Run(8);
		T.Gear = 3;
		Run(20);
		Speed0 = T.Speed;
		return std::fabs(T.Speed);
	}
	// Started, then worked hard for a while: full throttle in second (on the flat, so she keeps going), Seconds long.
	void Work(double Seconds)
	{
		if (!StartsAndRuns()) return;
		T.Handbrake = false;
		T.Gear = 2;
		T.Throttle = 1;
		Run(Seconds);
		T.Throttle = 0;
	}
	// Her water as after a good run (her thermostat fully open), for the tests of a hot engine.
	void Hot() { T.Systems.Temp = Spec.Cooling.Thermostat1 + 2; }
	// Started, then held at a fast idle in neutral, Seconds long.
	void Idle(double Seconds, double Throttle = 0.4)
	{
		if (!StartsAndRuns()) return;
		T.Throttle = Throttle;
		Run(Seconds);
	}
	bool Has(const std::string& G) const
	{
		const std::vector<std::string> All = FaultsOf(T, F, Fix);
		return std::find(All.begin(), All.end(), G) != All.end();
	}
};
} // namespace V3MechTest

int main()
{
	using namespace V3MechTest;
	std::string Err;
	DeadIronV3::Research R;
	std::vector<std::string> Errs;
	SIMTEST_CHECK(R.Load("", &Errs), "the research data loads");
	Json J;
	SIMTEST_CHECK(Json::ParseFile("Data/V3/fault_map.json", J, &Err), ("Data/V3/fault_map.json reads " + Err).c_str());
	DeadIronV3::FaultMap M;
	Errs.clear();
	const bool bMap = M.Read(J, R, &Errs);
	for (const std::string& E : Errs) std::printf("       %s\n", E.c_str());
	SIMTEST_CHECK(bMap, "every Core fault is mapped, to a game fault or a new one, and nothing else is");

	Rig G;
	if (!G.Load()) return SimTest::Finish("v3_mech_test");

	SIMTEST_SECTION("Each Core fault the game already has is dealt on the pilot as itself");
	int Same = 0, Near = 0, New = 0;
	for (const auto& [Id, L] : M.Links)
	{
		if (L.Game.empty())
		{
			++New;
			CHECKS(!L.Plan.empty() && FaultById(L.New) == nullptr, Id + ": to build as " + L.New + ", with a plan");
			continue;
		}
		(L.bNear ? Near : Same)++;
		const FaultDef* D = FaultById(L.Game);
		CHECKS(D != nullptr, Id + ": the game's " + L.Game + " exists");
		if (!D) continue;
		CHECKS(D->bModelled, Id + ": " + L.Game + " is modelled by the truck sim");
		CHECKS(FaultApplies(*D, G.Spec), Id + ": the Surveyor can have " + L.Game);
		G.New({L.Game});
		CHECKS(G.Has(L.Game), Id + ": dealt, the pilot has " + L.Game);
		const std::vector<std::string> Back = M.ResearchOf(FaultsOf(G.T, G.F, G.Fix));
		CHECKS(std::find(Back.begin(), Back.end(), Id) != Back.end(), Id + ": and it reads back as " + Id);
	}
	std::printf("  Core faults: %d the game's own, %d played closely, %d to build (M3b, M7)\n", Same, Near, New);
	SIMTEST_CHECK(Same + Near + New == 38, "all 38 Core faults accounted for");

	SIMTEST_SECTION("Output keys: healthy, gated, MIN and MAX");
	{
		const DeadIronV3::Context Warm{false, false}, Worked{true, false}, Cold{false, true};
		auto All = DeadIronV3::Outputs(R, {}, Warm);
		bool bHealthy = All.size() == R.Outputs.size();
		for (const auto& [K, V] : All) bHealthy &= V == R.Outputs.at(K).Healthy;
		SIMTEST_CHECK(bHealthy, "D15: no faults, every key at its healthy value");
		SIMTEST_CHECK(DeadIronV3::Outputs(R, {"F001"}, Warm)["CrankTorque"] == 0.55, "D01: a flat battery, CrankTorque 0.55");
		SIMTEST_CHECK(DeadIronV3::Outputs(R, {"F001", "F004"}, Warm)["CrankTorque"] == 0.0, "two faults on one MIN key: the worse wins");
		SIMTEST_CHECK(DeadIronV3::Outputs(R, {"F036"}, Warm)["HeatRejection"] == 1.0 && DeadIronV3::Outputs(R, {"F036"}, Worked)["HeatRejection"] == 0.55, "blocked fins only tell under load");
		SIMTEST_CHECK(DeadIronV3::Outputs(R, {"F021"}, Warm)["ColdStartAssist"] == 1.0 && DeadIronV3::Outputs(R, {"F021"}, Cold)["ColdStartAssist"] == 0.55, "a dirty heater filter only tells when cold");
		SIMTEST_CHECK(DeadIronV3::Outputs(R, {"F071"}, Warm)["RollingDrag"] == 0.8, "a seized brake raises the MAX key RollingDrag");
		const auto Two = DeadIronV3::Outputs(R, {"F001", "F015"}, Warm);
		SIMTEST_CHECK(Two.at("CrankTorque") == 0.55 && Two.at("FuelSupply") == 0.55, "two independent faults show on their own keys");
	}

	SIMTEST_SECTION("Diagnostic cases, played on the pilot's real sim");
	{
		G.New({});
		SIMTEST_CHECK(G.StartsAndRuns(), "D15: a sound pilot starts and keeps running");
		for (const auto& [Id, C] : R.Cases)
		{
			if (!C.bCore || C.Faults.empty()) continue;
			std::vector<std::string> NotBuilt;
			const std::vector<std::string> Game = M.GameOf(C.Faults, &NotBuilt);
			if (!NotBuilt.empty())
			{
				std::string N;
				for (const std::string& X : NotBuilt) N += " " + X;
				std::printf("  %s %s: waits for%s\n", Id.c_str(), C.Scenario.c_str(), N.c_str());
				continue;
			}
			G.New(Game);
			bool bAll = true;
			for (const std::string& X : Game) bAll &= G.Has(X);
			CHECKS(bAll, Id + " " + C.Scenario + ": dealt");
			const std::vector<std::string> Back = M.ResearchOf(FaultsOf(G.T, G.F, G.Fix));
			bool bBack = true;
			for (const std::string& X : C.Faults) bBack &= std::find(Back.begin(), Back.end(), X) != Back.end();
			CHECKS(bBack, Id + ": reads back as its research faults");
		}
		// The cases as the player meets them: the sim, not a script, makes each clue.
		G.New({});
		const double Crank = G.CrankRpm();
		G.New({});
		const double Far = G.Pull();
		G.New(M.GameOf({"F001"}));
		const double FlatCrank = G.CrankRpm();
		G.New(M.GameOf({"F001"}));
		SIMTEST_CHECK(!G.StartsAndRuns(), "D01 no crank: a flat battery and she won't run");
		G.New(M.GameOf({"F003"}));
		const double EarthCrank = G.CrankRpm();
		std::printf("  cranking on the stop: sound %.0f rpm, flat battery %.0f, corroded earth %.0f\n", Crank, FlatCrank, EarthCrank);
		SIMTEST_CHECK(FlatCrank < Crank * 0.8 && EarthCrank < Crank * 0.95, "D01/D02: both crank slower than a sound truck: the same clue, two causes");
		G.New(M.GameOf({"F015"}));
		const double Starved = G.Pull();
		std::printf("  a 15 s pull in second: sound %.1f m, blocked fuel filter %.1f m\n", Far, Starved);
		SIMTEST_CHECK(Starved < Far * 0.9, "D03 fuel flow: a blocked filter costs her pull");

		// M6: a failed injection pump: bled and fed, she cranks and never fires.
		G.New({"failedInjectionPump"});
		SIMTEST_CHECK(!G.StartsAndRuns(), "F017: a failed injection pump and she never fires");
		SIMTEST_CHECK(G.T.Systems.Primed >= G.Spec.FuelSystem.FireAt, "F017: though her fuel is there, bled to the pump");
		// M3b: the five built for the pilot, each a cause on a part the sim plays out.
		G.New({"crushedFuelLine"});
		const double Crushed = G.Pull();
		G.New({"blockedFinalFilter"});
		const double Final = G.Pull();
		std::printf("  pull: crushed fuel line %.1f m, blocked final filter %.1f m (sound %.1f)\n", Crushed, Final, Far);
		SIMTEST_CHECK(Crushed > 0 && Crushed < Far * 0.9, "F010: a crushed line starts her but costs her pull");
		SIMTEST_CHECK(Final > 0 && Final < Far * 0.9, "F016: a choked final filter starts her but costs her pull");
		G.New({});
		G.Idle(240);
		const double SoundWater = G.T.Systems.Coolant;
		G.New({"leakingWaterPump"});
		G.Idle(240);
		const double WeepWater = G.T.Systems.Coolant;
		std::printf("  water after 4 min running: sound %.3f, weeping pump %.3f\n", SoundWater, WeepWater);
		SIMTEST_CHECK(WeepWater < SoundWater - 0.02, "F029: a weeping pump's water goes down while she runs");
		G.New({});
		G.Hot();
		G.Idle(180, 0.0);
		const double IdleSound = G.T.Systems.Temp;
		G.New({"blockedRadiatorFins"});
		G.Hot();
		G.Idle(180, 0.0);
		const double IdleFins = G.T.Systems.Temp;
		G.New({});
		G.Hot();
		G.Work(120);
		const double WorkSound = G.T.Systems.Temp;
		G.New({"blockedRadiatorFins"});
		G.Hot();
		G.Work(120);
		const double WorkFins = G.T.Systems.Temp;
		std::printf("  water temp: tick-over sound %.0f / fins %.0f; worked sound %.0f / fins %.0f\n", IdleSound, IdleFins, WorkSound, WorkFins);
		SIMTEST_CHECK(WorkFins - WorkSound > IdleFins - IdleSound && WorkFins > WorkSound + 2, "F036: packed fins tell working hard, more than at tick-over");
		G.New({});
		G.Hot();
		G.Idle(240, 0.0);
		const double OilSound = G.T.Systems.OilPressure;
		G.New({"blockedPickupScreen"});
		G.Hot();
		G.Idle(240, 0.0);
		const double OilPickup = G.T.Systems.OilPressure;
		std::printf("  oil pressure hot at tick-over: sound %.2f, sludged pickup %.2f\n", OilSound, OilPickup);
		SIMTEST_CHECK(OilPickup < OilSound * 0.8, "F040: a sludged pickup screen drops the oil pressure, hot");

		// M7: the drivetrain. A bent range linkage: whatever the levers ask, high range on her rear wheels.
		namespace RG = DeadIronSim::RunningGear;
		G.New({});
		const double High = G.PullIn(1, false);
		G.New({});
		const double Low = G.PullIn(0, true);
		G.New({"bentTransferLinkage"});
		const double BentLow = G.PullIn(0, true);
		std::printf("  15 s pull in second: high range %.1f m, low range + front drive %.1f m, low asked with a bent linkage %.1f m\n", High, Low, BentLow);
		SIMTEST_CHECK(Low < High * 0.8, "low range gears her down (the sound pilot)");
		SIMTEST_CHECK(std::fabs(BentLow - High) < High * 0.05, "F053: a bent linkage keeps her in high range, as if the levers never moved");
		SIMTEST_CHECK(RG::RangeIn(G.T) == 1 && !RG::FrontDriveIn(G.T) && G.T.Range == 0 && G.T.FourWD, "F053: the levers ask, the transfer box never gets it");
		// A bent propeller shaft: a shake that grows with her road speed, and a little drag.
		G.New({});
		const double Sound = G.Cruise();
		const double SoundShake = RG::ShaftShake(G.T, G.T.Wheels[2].Omega);
		G.New({"bentPropShaft"});
		const double Bent = G.Cruise();
		const double Now = RG::ShaftShake(G.T, G.T.Wheels[2].Omega), Road = RG::ShaftShake(G.T, G.T.Wheels[2].Omega * 2.5);
		std::printf("  flat out in third: sound %.2f m/s (shake %.2f), bent shaft %.2f m/s (shake %.2f; %.2f at 2.5 times the speed)\n", Sound, SoundShake, Bent, Now, Road);
		SIMTEST_CHECK(SoundShake == 0, "a sound shaft doesn't shake her");
		SIMTEST_CHECK(Now > 0 && Road > 0.4 && Road > Now * 3, "F057: a bent shaft shakes her, more the faster she goes");
		SIMTEST_CHECK(Bent <= Sound && Bent > Sound * 0.9, "F057: and drags a little, not like a brake on");
	}

	SIMTEST_SECTION("M7b: air-assisted brakes");
	{
		namespace RG = DeadIronSim::RunningGear;
		G.New({});
		const double Up = G.AirUp();
		double Lo = 99, Hi = 0;
		for (int k = 0; k < 240; k++)
		{
			G.Run(1);
			Lo = std::min(Lo, G.T.Run.Air);
			Hi = std::max(Hi, G.T.Run.Air);
		}
		std::printf("  air from empty at a fast idle: cut-out at %.0f s; then it cycles %.2f..%.2f bar (%.0f..%.0f lb/sq in)\n", Up, Lo, Hi, Lo * 14.5, Hi * 14.5);
		SIMTEST_CHECK(Up > 30 && Up < 100, "a sound compressor fills her tank to cut-out well inside two minutes");
		SIMTEST_CHECK(Lo > RG::AirCutIn() - 0.3 && Hi < RG::AirCutOut() + 0.2, "the governor holds it between cut-in and cut-out");
		SIMTEST_CHECK(std::fabs(RG::AirGaugePsi(G.Spec, G.T) - G.T.Run.Air * 14.5038) < 1e-6, "the AIR gauge reads her tank in lb/sq in");
		G.New({});
		const double Full = G.StopWith(RG::AirCutOut());
		G.New({});
		const double Empty = G.StopWith(0);
		std::printf("  stopping from %.1f m/s: tank full %.1f m, tank empty %.1f m\n", std::fabs(G.Speed0), Full, Empty);
		SIMTEST_CHECK(Full > 0 && Empty > Full * 1.3, "with no air her brakes are heavy and weak: she stops much longer");
		G.New({"weakAirCompressor"});
		const double Weak = G.AirUp();
		G.New({"leakingBrakeAirLine"});
		const double Leak = G.AirUp();
		std::printf("  to cut-out: tired compressor %.0f s, leaking line %.0f s (600: never)\n", Weak, Leak);
		SIMTEST_CHECK(Weak > 120, "F068: a tired compressor takes far longer than two minutes");
		SIMTEST_CHECK(Leak > 120, "F069: a leaking line is slow to build, or never gets there");
		auto Holds = [&](const std::vector<std::string>& F) {
			G.New(F);
			G.T.Run.Air = RG::AirCutOut();
			G.Run(120);
			return RG::AirCutOut() - G.T.Run.Air;
		};
		const double SoundDrop = Holds({}), LeakDrop = Holds({"leakingBrakeAirLine"}), WeakDrop = Holds({"weakAirCompressor"});
		std::printf("  stopped two minutes from cut-out, lost: sound %.2f bar, leaking line %.2f, tired compressor %.2f\n", SoundDrop, LeakDrop, WeakDrop);
		SIMTEST_CHECK(SoundDrop < 0.3 && WeakDrop < 0.3 && LeakDrop > 1.0, "F069: only the leaking line lets the gauge fall, stopped");
		G.New({"leakingBrakeAirLine"});
		G.T.Run.Air = RG::AirCutOut();
		SIMTEST_CHECK(RG::AirHiss(G.Spec, G.T) > 0.5, "F069: and it hisses with the tank up");
		// A plain Surveyor, not plumbed for air: her brakes as ever, nothing filled.
		G.bAirKit = false;
		G.New({});
		G.AirUp(60);
		SIMTEST_CHECK(G.T.Run.Air == 0 && RG::AirAssist(G.Spec, G.T) == 1.0 && RG::AirGaugePsi(G.Spec, G.T) == 0, "a plain Surveyor has no air system: her brakes as before");
		G.bAirKit = true;
	}

	SIMTEST_SECTION("M8: what the air brakes tell her sounds (events, the compressor's pumping, the buzzer)");
	{
		namespace RG = DeadIronSim::RunningGear;
		G.New({});
		G.T.Events = 0;
		G.T.Run.Air = 0;
		G.T.Run.AirUnloaded = false;
		SIMTEST_CHECK(RG::AirLowBuzzer(G.Spec, G.T, true) && !RG::AirLowBuzzer(G.Spec, G.T, false), "an empty tank sounds the low-air buzzer, with her master switch on");
		const double Up = G.AirUp();
		SIMTEST_CHECK(Up > 0 && (G.T.Events & DeadIronSim::EvAirBlow), "the governor blows off as the tank reaches cut-out");
		SIMTEST_CHECK(!RG::AirLowBuzzer(G.Spec, G.T, true), "a full tank: no buzzer");
		SIMTEST_CHECK(RG::AirPump(G.Spec, G.T) < 0.5, "unloaded, the compressor only turns over (a little of its sound)");
		G.T.Run.Air = RG::AirCutIn() - 0.5;
		G.Run(1);
		SIMTEST_CHECK(RG::AirPump(G.Spec, G.T) == 1.0, "under cut-in it pumps again (all of its sound)");
		// Each blow-off once, not every step it sits at cut-out.
		G.T.Events = 0;
		G.T.Run.Air = RG::AirCutOut() - 0.01;
		int Blows = 0;
		for (int k = 0; k < 600; k++)
		{
			G.Run(1.0 / 60);
			if (G.T.Events & DeadIronSim::EvAirBlow) Blows++;
			G.T.Events = 0;
		}
		SIMTEST_CHECK(Blows == 1, "one blow-off at cut-out, not one each step");
		// A firm push of the pedal and let up: one puff from the brake valve; a feather of the pedal: none.
		G.T.Events = 0;
		G.T.Brake = 0.8;
		G.Run(0.5);
		SIMTEST_CHECK(!(G.T.Events & DeadIronSim::EvAirRelease), "no puff while the pedal is held");
		G.T.Brake = 0;
		G.Run(0.1);
		SIMTEST_CHECK(G.T.Events & DeadIronSim::EvAirRelease, "the pedal let up after a firm push: the brake valve exhausts");
		G.T.Events = 0;
		G.T.Brake = 0.15;
		G.Run(0.5);
		G.T.Brake = 0;
		G.Run(0.1);
		SIMTEST_CHECK(!(G.T.Events & DeadIronSim::EvAirRelease), "a feather of the pedal: no puff");
		G.T.HandThrottle = 0;
		G.T.Stop = true;
		G.Run(10);
		std::printf("  stopped: %.0f rpm, running %d\n", G.T.Engine.Rpm, int(G.T.Engine.Running));
		SIMTEST_CHECK(RG::AirPump(G.Spec, G.T) == 0, "her engine stopped: the compressor is still");
		G.T.Stop = false;
		// A plain Surveyor (not plumbed for air) makes none of it.
		G.bAirKit = false;
		G.New({});
		G.T.Events = 0;
		G.Idle(60);
		SIMTEST_CHECK(!(G.T.Events & (DeadIronSim::EvAirBlow | DeadIronSim::EvAirRelease)) && RG::AirPump(G.Spec, G.T) == 0 && !RG::AirLowBuzzer(G.Spec, G.T, true),
					  "a truck without the kit: no air sounds at all");
		G.bAirKit = true;
	}

	SIMTEST_SECTION("M6: how the pilot arrives (Data/V3/arrival.json)");
	{
		Json AJ;
		SIMTEST_CHECK(Json::ParseFile("Data/V3/arrival.json", AJ, &Err), "Data/V3/arrival.json reads");
		std::vector<std::string> AErr;
		const DeadIronV3::Arrival A = DeadIronV3::ReadArrival(AJ, M, &AErr);
		for (const std::string& E : AErr) std::printf("       %s\n", E.c_str());
		SIMTEST_CHECK(AErr.empty() && !A.Runner.empty(), "its runner list names only built Core faults");
		// Every built fault, played on the pilot: the runner list must be exactly the ones she starts and runs with.
		std::string Runs, Dies;
		for (const auto& [Id, L] : M.Links)
		{
			if (L.Game.empty()) continue;
			G.New({L.Game});
			const bool bRuns = G.StartsAndRuns();
			(bRuns ? Runs : Dies) += " " + Id;
			const bool bListed = std::find(A.Runner.begin(), A.Runner.end(), Id) != A.Runner.end();
			if (bListed) CHECKS(bRuns, Id + " (" + L.Game + ") is on the runner list: she starts and runs with it");
		}
		std::printf("  starts and runs with:%s\n  won't (or not for long):%s\n", Runs.c_str(), Dies.c_str());
		std::mt19937 Rng(5);
		auto R = [&]() { return std::uniform_real_distribution<double>(0, 1)(Rng); };
		auto Fits = [&](const std::string& Gf) { const FaultDef* D = FaultById(Gf); return D && FaultApplies(*D, G.Spec); };
		bool bDistinct = true, bRunnerOnly = true, bNotHad = true;
		for (int k = 0; k < 200; k++)
		{
			const bool bRunner = k % 2 == 0;
			const std::vector<std::string> Had = {"flatBatteries"};
			const std::vector<std::string> P = DeadIronV3::PickArrival(A, M, bRunner, Had, Fits, R);
			bDistinct &= int(P.size()) == (bRunner ? A.RunnerExtra : A.NonStarterExtra) && std::set<std::string>(P.begin(), P.end()).size() == P.size();
			for (const std::string& Gf : P)
			{
				bNotHad &= Gf != "flatBatteries";
				if (bRunner)
				{
					const std::vector<std::string> Back = M.ResearchOf({Gf});
					bool bOn = false;
					for (const std::string& Rid : Back) bOn |= std::find(A.Runner.begin(), A.Runner.end(), Rid) != A.Runner.end();
					bRunnerOnly &= bOn;
				}
			}
		}
		SIMTEST_CHECK(bDistinct, "each arrival deals its count of different faults");
		SIMTEST_CHECK(bNotHad, "never one she was already found with");
		SIMTEST_CHECK(bRunnerOnly, "a runner only gets faults she still runs with");
		// A rough runner pilot, as ordered: she still starts and runs, with more than one thing wrong.
		G.New({});
		for (const std::string& Gf : DeadIronV3::PickArrival(A, M, true, {}, Fits, R))
			if (const FaultDef* D = FaultById(Gf)) D->Deal(G.T, G.F, G.Fix, G.Rand());
		SIMTEST_CHECK(G.StartsAndRuns(), "a runner pilot dealt its extra faults still starts and runs");
	}

	SIMTEST_SECTION("M9: a found wreck's story (Data/V3/wrecks.json) and her saves");
	{
		Json WJ;
		SIMTEST_CHECK(Json::ParseFile("Data/V3/wrecks.json", WJ, &Err), "Data/V3/wrecks.json reads");
		std::vector<std::string> WErr;
		const DeadIronV3::WreckStories W = DeadIronV3::ReadWreckStories(WJ, R, &WErr);
		for (const std::string& E : WErr) std::printf("       %s\n", E.c_str());
		SIMTEST_CHECK(WErr.empty(), "every story it names is a research wreck, every lie a wreck's lie");
		// (Sim/Wreck's lies, Wreck.h Lie: every one of them has stories.)
		for (const char* Lie : {"barn", "trees", "buried", "sections", "fire", "flood"})
			CHECKS(DeadIronV3::PickWreck(W, R, Lie, 0.5) != nullptr, std::string("a wreck lying '") + Lie + "' has a story");
		SIMTEST_CHECK(DeadIronV3::PickWreck(W, R, "", 0.5) == nullptr && DeadIronV3::PickWreck(W, R, "ditch", 0.5) == nullptr, "no lie, no story");
		// Each lie's stories all come up, by their weights, from the deal's luck.
		for (const auto& [Lie, List] : W.ByLie)
		{
			std::set<std::string> Seen;
			for (int k = 0; k < 400; k++) Seen.insert(DeadIronV3::PickWreck(W, R, Lie, (k + 0.5) / 400.0)->Id);
			CHECKS(Seen.size() == List.size(), Lie + ": every one of its stories comes up");
		}
		std::mt19937 Rng(9);
		auto Rn = [&]() { return std::uniform_real_distribution<double>(0, 1)(Rng); };
		auto Fits = [&](const std::string& Gf) { const FaultDef* D = FaultById(Gf); return D && D->bModelled && FaultApplies(*D, G.Spec); };
		// Every story used: it deals all of its fixed list that is built, its pool's count of others, each once.
		std::set<std::string> Used;
		for (const auto& [Lie, List] : W.ByLie)
			for (const auto& P : List) Used.insert(P.first);
		std::string Lines;
		for (const std::string& Id : Used)
		{
			const DeadIronV3::Wreck& St = R.Wrecks.at(Id);
			std::vector<std::string> NotBuilt;
			const std::vector<std::string> Fixed = M.GameOf(St.Fixed, &NotBuilt);
			bool bAll = true, bOnce = true, bSome = true;
			for (int k = 0; k < 20; k++)
			{
				const std::vector<std::string> P = DeadIronV3::WreckFaults(W, St, M, {}, Fits, Rn);
				for (const std::string& Gf : Fixed) bAll &= !Fits(Gf) || std::find(P.begin(), P.end(), Gf) != P.end();
				bOnce &= std::set<std::string>(P.begin(), P.end()).size() == P.size();
				bSome &= !P.empty();
				if (k == 0)
				{
					Lines += "  " + Id + " " + St.Name + ":";
					for (const std::string& Gf : P) Lines += " " + Gf;
					Lines += "\n";
				}
			}
			CHECKS(bAll && bOnce && bSome, Id + " (" + St.Name + ") deals every built fault of its fixed list and some of its pool, each once");
			// A fault she was already found with is not dealt again.
			const std::vector<std::string> Again = DeadIronV3::WreckFaults(W, St, M, Fixed, Fits, Rn);
			bool bNone = true;
			for (const std::string& Gf : Fixed) bNone &= std::find(Again.begin(), Again.end(), Gf) == Again.end();
			CHECKS(bNone, Id + ": not one she already has");
		}
		std::printf("%s", Lines.c_str());

		// The flooded valley's wreck, played on the pilot: water in her fuel, a bad earth, a blocked pick-up and a
		// seized brake shoe. All of it (and her brakes' air) comes back from a save as it was.
		const DeadIronV3::Wreck& Flood = R.Wrecks.at("W03");
		G.New({});
		for (const std::string& Gf : DeadIronV3::WreckFaults(W, Flood, M, {}, Fits, Rn))
			if (const FaultDef* D = FaultById(Gf)) D->Deal(G.T, G.F, G.Fix, G.Rand());
		G.T.Run.Air = 3.2;
		const std::vector<std::string> Had = FaultsOf(G.T, G.F, G.Fix);
		CHECKS(std::find(Had.begin(), Had.end(), "seizedShoe") != Had.end() && std::find(Had.begin(), Had.end(), "waterInFilter") != Had.end(),
			"the flooded wreck has its seized shoe and water in its fuel");
		const bool bRanBefore = [&]() { TruckState T0 = G.T; FixState F0 = G.F; const bool b = G.StartsAndRuns(); G.T = T0; G.F = F0; return b; }();
		const std::string SimText = DeadIronSave::SaveTruck(G.T), FixText = DeadIronSave::SaveFix(G.F);
		G.New({});
		G.T.Variant.clear();
		SIMTEST_CHECK(DeadIronSave::LoadTruck(SimText, G.T) && DeadIronSave::LoadFix(FixText, G.F), "her save reads back");
		std::vector<std::string> Back = FaultsOf(G.T, G.F, G.Fix);
		std::vector<std::string> HadS = Had;
		std::sort(Back.begin(), Back.end());
		std::sort(HadS.begin(), HadS.end());
		CHECKS(Back == HadS, "after a save and load she has the same faults");
		SIMTEST_CHECK(std::abs(G.T.Run.Air - 3.2) < 1e-9 && G.T.Variant == "v3", "and her brakes' air and her variant");
		SIMTEST_CHECK(G.StartsAndRuns() == bRanBefore, "and starts (or doesn't) as she did");
	}
	return SimTest::Finish("v3_mech_test");
}
