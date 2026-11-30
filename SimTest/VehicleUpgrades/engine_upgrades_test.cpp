// Vehicle upgrades, plan stage V2 (Docs/VehicleUpgrades.md "Engine, fuel, electrics and the wading kit"):
// each one, on a Ranger on the proving ground, against the same Ranger without it. More pull with more
// fuel burned and more heat made (pump tune, turbo kit); cooler with an auxiliary radiator; a bigger
// tank; harder cranking and faster charging; a cold engine catching sooner; water kept out of her fuel;
// and the wading kit: a Ranger with her snorkel, breathers and stack exhaust through a ford that drowns
// the standard one, and stalled in deep water without the stack her engine fills through her exhaust.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "simtest.h"
#include "Fix/FixSpec.h"
#include "Fix/Service.h"
#include "Vehicle/EngineModel.h"
#include "Vehicle/GridTerrain.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Vehicle/VehicleSpec.h"
#include "Vehicle/Wading.h"
#include "VehicleUpgrades/VehicleUpgrades.h"
#include "Workshop/PartsRegister.h"
#include "../Vehicle/ribbon_water.h"

using namespace DeadIronVehicleUpgrades;
using namespace DeadIronSim;

namespace
{
constexpr double Dt = 1.0 / 240;
static const char* Kinds[] = {"ranger", "surveyor", "carrier", "drover", "scout", "wayfarer", "colossus", "thane", "sixty", "boxtrailer"};
static const char* V2[] = {"pumpTune", "turboKit", "auxRadiator", "oilCooler", "longRangeTank", "jerryRack", "secondBattery", "bigDynamo",
						   "coldStart", "waterTrap", "breathers", "stackExhaust"};

// A Ranger tuned with these upgrades on her (none: as she comes), with Dead Iron UE's water model.
struct Rig
{
	VehicleSpec Spec;
	std::unique_ptr<TruckSim> Sim;
};

const Book* TheBook = nullptr;
Json Base;
SimWorld World;
WaterTuning Water;
GridTerrain Ground;

bool Make(Rig& R, const std::vector<std::string>& On, std::string* Err = nullptr, const Upgrade* Extra = nullptr)
{
	Json J = Base;
	for (const std::string& Id : On)
	{
		const Upgrade* U = TheBook->Find(Id);
		if (!U || !ApplyEdits(J, *U, 1.0, Err)) return false;
	}
	if (Extra && !ApplyEdits(J, *Extra, 1.0, Err)) return false;
	if (!R.Spec.FromJson(J, Err)) return false;
	R.Sim = std::make_unique<TruckSim>(R.Spec, World);
	R.Sim->SetWater(&Water);
	return true;
}

void Tick(const Rig& R, TruckState& t, const IWater* W = nullptr)
{
	for (int k = 0; k < 4; k++) R.Sim->Step(t, Dt, Ground, nullptr, nullptr, nullptr, nullptr, W);
}

// The starter held until she runs (at most `Most` s); then a second to settle. The time it took, or -1.
double Start(const Rig& R, TruckState& t, const IWater* W = nullptr, double Most = 6)
{
	t.Master = true;
	t.Stop = false;
	int I = 0;
	for (; I < int(Most * 60) && !t.Engine.Running; I++)
	{
		t.Starter = true;
		Tick(R, t, W);
	}
	t.Starter = false;
	const double Took = t.Engine.Running ? I / 60.0 : -1;
	for (int i = 0; i < 60; i++) Tick(R, t, W);
	return t.Engine.Running ? Took : -1;
}

// Low range, four-wheel drive, the given gear, throttle as asked, steering to keep x = Line going north.
void Drive(TruckState& t, int Gear, double Throttle, double Line = 90)
{
	t.Handbrake = false;
	t.Range = 0;
	t.FourWD = true;
	t.Gear = Gear;
	t.Brake = 0;
	t.Throttle = Throttle;
	const double Yaw = std::atan2(2 * (t.Rot.x * t.Rot.z + t.Rot.w * t.Rot.y), 1 - 2 * (t.Rot.x * t.Rot.x + t.Rot.y * t.Rot.y));
	t.Steer = Clamp((Line - t.Pos.x) * 0.6 + Yaw * 2.5, -1, 1);
}

// A hard pull: full throttle in low second against her brakes held on at `Brake` for `Seconds`, from a
// warm start. What she did: how far she went, the fuel she burned (l), her water's temperature at the end.
struct Pull
{
	double Metres = 0, Litres = 0, Temp = 0;
	bool Running = false;
};
Pull HardPull(const Rig& R, double Seconds, double Brake = 0.25, int Gear = 2, int Range = 0)
{
	TruckState t = R.Sim->NewTruck("t", 90, 140, 0, Ground);
	t.Systems.Temp = 80; // (warm, thermostat just opening: the heat she makes shows in her water)
	Start(R, t);
	const double Tank = t.Systems.Tank;
	const V3 From = t.Pos;
	for (int i = 0; i < int(Seconds * 60); i++)
	{
		Drive(t, Gear, 1);
		t.Range = Range;
		t.Brake = Brake;
		Tick(R, t);
	}
	Pull P;
	P.Metres = (t.Pos - From).Length();
	P.Litres = Tank - t.Systems.Tank;
	P.Temp = t.Systems.Temp;
	P.Running = t.Engine.Running;
	return P;
}

double Drowned(const TruckState& t) { return t.FaultIn("engine", "water"); }
void SnorkelOn(TruckState& t) { t.Gone.erase(std::remove(t.Gone.begin(), t.Gone.end(), std::string("snorkel")), t.Gone.end()); }
} // namespace

int main()
{
	std::string Err;
	Book B;
	SIMTEST_CHECK(B.LoadFile("Data/VehicleUpgrades/upgrades.json", &Err), ("the upgrades read " + Err).c_str());
	TheBook = &B;
	SIMTEST_CHECK(Json::ParseFile("Data/Sim/Vehicles/ranger.json", Base, &Err), "the Ranger's tuning reads");
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the world's numbers load");
	SIMTEST_CHECK(WaterTuning::LoadFile("Data/Sim/Vehicles/_water.json", Water, &Err), "the water model's numbers load");
	SIMTEST_CHECK(Ground.Load("SimTest/Vehicle/data/proving", &Err), "proving ground loads");

	SIMTEST_SECTION("The V2 upgrades: listed, each on her where it fits, none drawing through another");
	{
		const Family* F = nullptr;
		for (const Family& Fa : B.Families)
			if (Fa.Id == "engine") F = &Fa;
		SIMTEST_CHECK(F && F->Stage == "V2", "the family Engine, fuel and electrics is stage V2");
		for (const char* Id : V2)
		{
			const Upgrade* U = B.Find(Id);
			SIMTEST_CHECK(U && U->Family == "engine" && U->Needs == "engine", (std::string(Id) + ": in the list, for a vehicle with an engine").c_str());
			if (!U) continue;
			Json J = Base;
			SIMTEST_CHECK(ApplyEdits(J, *U, 1.0, &Err), (std::string(Id) + ": its edits are numbers her tuning has " + Err).c_str());
			VehicleSpec S;
			SIMTEST_CHECK(S.FromJson(J, &Err), (std::string(Id) + ": she reads with it on").c_str());
		}
		// (Two that no kind takes together, each home to a different kind, never meet: V5's role kits.)
		std::vector<std::vector<std::string>> TakenBy(B.List.size());
		for (const char* K : Kinds)
		{
			Json V;
			if (!Json::ParseFile(std::string("Data/Vehicles/") + K + "/vehicle.json", V)) continue;
			if (const Json* Ps = V.Get("parts"))
				for (const Json& Pt : Ps->A)
					for (size_t I = 0; I < B.List.size(); ++I)
						if (Pt.Str("upgrade") == B.List[I].Id) TakenBy[I].push_back(K);
		}
		const auto Together = [&](size_t I, size_t K) {
			for (const std::string& A : TakenBy[I])
				if (std::find(TakenBy[K].begin(), TakenBy[K].end(), A) != TakenBy[K].end()) return true;
			return false;
		};
		int Overlaps = 0;
		for (size_t I = 0; I < B.List.size(); ++I)
			for (size_t K = I + 1; K < B.List.size(); ++K)
				if (Together(I, K) && Overlap(B.List[I], B.List[K]))
				{
					++Overlaps;
					std::printf("  %s and %s overlap at her %s\n", B.List[I].Id.c_str(), B.List[K].Id.c_str(), B.List[I].Point.c_str());
				}
		SIMTEST_CHECK(Overlaps == 0, "no two upgrades at one point share any of it (all of them can be on her at once, no z-fighting)");
		// Every kind with an engine and the point takes it, in her point's box; a trailer never does.
		for (const char* K : Kinds)
		{
			Points P;
			if (!P.LoadFile(std::string("Data/Vehicles/") + K + "/points.json")) continue;
			DeadIronWorkshop::Register R;
			R.LoadFile(std::string("Data/Vehicles/") + K + "/vehicle.json");
			const bool bEngine = R.Find("engine") != nullptr || std::string(K) == "thane";
			int Takes = 0;
			for (const char* Id : V2)
			{
				const FitResult Fr = Fits(*B.Find(Id), K, P, bEngine);
				Takes += Fr ? 1 : 0;
				if (!bEngine) SIMTEST_CHECK(!Fr && Fr.Why == "she has no engine to drive it", (std::string(K) + ": " + Id + " refused, no engine").c_str());
			}
			if (bEngine) SIMTEST_CHECK(Takes >= 11, (std::string(K) + ": takes the V2 kit (" + std::to_string(Takes) + " of 12)").c_str());
		}
		Upgrade Wide = *B.Find("coldStart");
		Wide.Offset[0] = 0.12;
		Points Ranger;
		Ranger.LoadFile("Data/Vehicles/ranger/points.json");
		const FitResult Fr = Fits(Wide, "ranger", Ranger, true);
		SIMTEST_CHECK(!Fr && Fr.Why == "no room for it on her engine bay", ("out of its point's box: \"" + Fr.Why + "\"").c_str());
	}

	SIMTEST_SECTION("Engine tunes: more pull, with more fuel burned and more heat made");
	{
		Rig Plain, Tuned, Turbo, Both, Cooled;
		SIMTEST_CHECK(Make(Plain, {}) && Make(Tuned, {"pumpTune"}) && Make(Turbo, {"turboKit"}) && Make(Both, {"pumpTune", "turboKit"}) &&
						  Make(Cooled, {"pumpTune", "turboKit", "auxRadiator"}, &Err),
					  ("the rigs build " + Err).c_str());
		SIMTEST_NEAR(Tuned.Sim->FullTorque(1400), Plain.Sim->FullTorque(1400) * 1.12, 1e-6, "a pump tune: an eighth more torque on her curve");
		SIMTEST_NEAR(Both.Sim->FullTorque(1400), Plain.Sim->FullTorque(1400) * 1.12 * 1.22, 1e-6, "with the turbo kit too: the two together");
		SIMTEST_NEAR(Plain.Sim->FullTorque(1400), CurveTorque(Plain.Spec, 1400), 1e-12, "as she comes: her own curve (Dead Iron's)");
		// The pull: full throttle in high fourth against her brakes, so her engine, not her governor, sets
		// how fast she goes. Heat made: the same pull with her radiator blanked (test only), so all the
		// heat she makes stays in her water.
		Upgrade Blank;
		Blank.Id = "blank";
		Blank.Edits = {{"cooling.radiator", Edit::EOp::Set, 0.0}};
		Rig PlainB, TunedB, BothB;
		Make(PlainB, {}, nullptr, &Blank);
		Make(TunedB, {"pumpTune"}, nullptr, &Blank);
		Make(BothB, {"pumpTune", "turboKit"}, nullptr, &Blank);
		const Pull P0 = HardPull(Plain, 30, 0.15, 4, 1), P1 = HardPull(Tuned, 30, 0.15, 4, 1), P2 = HardPull(Both, 30, 0.15, 4, 1);
		const Pull H0 = HardPull(PlainB, 30, 0.15, 4, 1), H1 = HardPull(TunedB, 30, 0.15, 4, 1), H2 = HardPull(BothB, 30, 0.15, 4, 1);
		const Pull C2 = HardPull(Both, 60, 0.1, 4, 1), C3 = HardPull(Cooled, 60, 0.1, 4, 1);
		std::printf("  30 s pull: plain %.1f m %.3f l; pump tune %.1f m %.3f l; + turbo kit %.1f m %.3f l\n", P0.Metres, P0.Litres, P1.Metres, P1.Litres, P2.Metres, P2.Litres);
		std::printf("  heat made (radiator blanked): water plain %.1f C, pump tune %.1f C, + turbo kit %.1f C\n", H0.Temp, H1.Temp, H2.Temp);
		std::printf("  a minute's pull tuned: %.1f C; with the auxiliary radiator %.1f C\n", C2.Temp, C3.Temp);
		SIMTEST_CHECK(P0.Running && P1.Running && P2.Running, "each pulls through without stalling");
		SIMTEST_CHECK(P1.Metres > P0.Metres * 1.05 && P2.Metres > P1.Metres * 1.05, "more pull: each step goes further against the same brakes");
		SIMTEST_CHECK(P1.Litres > P0.Litres * 1.05 && P2.Litres > P1.Litres * 1.03, "more fuel burned with each step");
		SIMTEST_CHECK(H1.Temp > H0.Temp + 0.3 && H2.Temp > H1.Temp + 0.3, "more heat made with each step");
		SIMTEST_CHECK(C3.Temp < C2.Temp - 0.5, "an auxiliary radiator takes the extra heat off her");
		// The turbo's lag: held at 1,200 rpm (spooling) and the throttle opened, she answers slower at
		// first than without it, then pulls past.
		auto Snap = [](const Rig& R, double& Later) {
			TruckState t = R.Sim->NewTruck("a", 90, 140, 0, Ground);
			Start(R, t);
			t.HandThrottle = (1200 - R.Spec.Engine.IdleRpm) / (R.Spec.Engine.MaxRpm - R.Spec.Engine.IdleRpm);
			for (int i = 0; i < 120; i++) Tick(R, t);
			const double From = t.Engine.Rpm;
			t.Throttle = 1;
			for (int i = 0; i < 15; i++) Tick(R, t);
			const double Soon = t.Engine.Rpm - From;
			for (int i = 0; i < 30; i++) Tick(R, t);
			Later = t.Engine.Rpm;
			return Soon;
		};
		double LaterA = 0, LaterB = 0;
		const double SoonA = Snap(Plain, LaterA), SoonB = Snap(Turbo, LaterB);
		std::printf("  throttle opened at 1,200 rpm: in a quarter second plain +%.0f rpm, turbo kit +%.0f rpm\n", SoonA, SoonB);
		SIMTEST_CHECK(SoonB < SoonA, "a turbo kit: slow to answer while it spools");
	}

	SIMTEST_SECTION("Oil cooler: her oil keeps its pressure hot");
	{
		Rig Plain, Oil;
		Make(Plain, {});
		Make(Oil, {"oilCooler"});
		auto HotBar = [](const Rig& R) {
			TruckState t = R.Sim->NewTruck("t", 90, 140, 0, Ground);
			Start(R, t);
			for (int i = 0; i < 60 * 5; i++)
			{
				t.Systems.Temp = 115;
				Tick(R, t);
			}
			return t.Systems.OilPressure;
		};
		const double A = HotBar(Plain), Bb = HotBar(Oil);
		std::printf("  oil pressure at 115 C, tickover: plain %.2f bar, oil cooler %.2f bar\n", A, Bb);
		SIMTEST_CHECK(Bb > A * 1.1, "hot, an oil cooler keeps more pressure");
		SIMTEST_CHECK(Oil.Spec.Cooling.Radiator > Plain.Spec.Cooling.Radiator && Oil.Spec.Cool.Ua > Plain.Spec.Cool.Ua, "and sheds a little more heat");
	}

	SIMTEST_SECTION("Range: a long-range tank and the reserve cans");
	{
		Rig Plain, Long, Cans, Both;
		Make(Plain, {});
		Make(Long, {"longRangeTank"});
		Make(Cans, {"jerryRack"});
		Make(Both, {"longRangeTank", "jerryRack"});
		SIMTEST_NEAR(Long.Spec.FuelSystem.Capacity, 120 * 1.75, 1e-9, "long-range tanks: 210 l");
		SIMTEST_NEAR(Cans.Spec.FuelSystem.Capacity, 160, 1e-9, "reserve cans: forty litres more");
		SIMTEST_NEAR(Both.Spec.FuelSystem.Capacity, 250, 1e-9, "both: 250 l");
		// The fix rules fill her and read her gauge by her own tank, not her kind's.
		DeadIronFix::FixSpec FS;
		FS.Capacity = 120;
		DeadIronFix::FixState Fx;
		Fx.bFuelCap = true;
		TruckState t = Long.Sim->NewTruck("t", 90, 140, 0, Ground);
		t.Systems.Tank = 100;
		SIMTEST_NEAR(DeadIronFix::TankLitres(FS, t), 210, 1e-9, "her tank's litres are her own");
		SIMTEST_NEAR(DeadIronFix::RoomFor(FS, t, Fx, "jerry"), 110, 1e-9, "a can tops her up to 210 l");
		SIMTEST_NEAR(DeadIronFix::GaugeReadings(FS, t, Fx).Fuel, 0.0, 1e-9, "(master off: her gauge reads nothing)");
		t.Master = true;
		SIMTEST_NEAR(DeadIronFix::GaugeReadings(FS, t, Fx).Fuel, 100.0 / 210, 1e-9, "her gauge reads against her own tank");
		TruckState s = Plain.Sim->NewTruck("s", 90, 140, 0, Ground);
		s.Systems.Tank = 100;
		SIMTEST_NEAR(DeadIronFix::RoomFor(FS, s, Fx, "jerry"), 20, 1e-9, "the same Ranger without: 20 l of room");
	}

	SIMTEST_SECTION("Electrics: a second battery cranks harder and longer; a bigger dynamo charges faster");
	{
		Rig Plain, Batt, Dyn;
		Make(Plain, {});
		Make(Batt, {"secondBattery"});
		Make(Dyn, {"bigDynamo"});
		auto Crank = [](const Rig& R, double Charge, double Seconds, double& Rpm) {
			TruckState t = R.Sim->NewTruck("t", 90, 140, 0, Ground);
			t.Systems.Charge = Charge;
			t.Master = true;
			t.Stop = true; // (held off: she cranks and never fires)
			double Most = 0;
			for (int i = 0; i < int(Seconds * 60); i++)
			{
				t.Starter = true;
				Tick(R, t);
				if (i < 120) Most = std::max(Most, t.Engine.Rpm);
			}
			Rpm = Most;
			return t.Systems.Charge;
		};
		double R0 = 0, R1 = 0;
		const double C0 = Crank(Plain, 0.5, 20, R0), C1 = Crank(Batt, 0.5, 20, R1);
		std::printf("  cranking half-flat: plain %.0f rpm, charge left after 20 s %.3f; second battery %.0f rpm, %.3f\n", R0, C0, R1, C1);
		SIMTEST_CHECK(R1 > R0 * 1.05, "a second battery: she cranks faster");
		SIMTEST_CHECK(0.5 - C1 < (0.5 - C0) * 0.7, "and drains it slower");
		auto Charged = [](const Rig& R, double Rpm) {
			TruckState t = R.Sim->NewTruck("t", 90, 140, 0, Ground);
			t.Systems.Charge = 0.6;
			Start(R, t);
			const double From = t.Systems.Charge;
			for (int i = 0; i < 60 * 20; i++)
			{
				t.HandThrottle = Rpm;
				Tick(R, t);
			}
			return t.Systems.Charge - From;
		};
		const double G0 = Charged(Plain, 0.25), G1 = Charged(Dyn, 0.25);
		std::printf("  20 s at a fast tickover: charged plain %.3f, heavy-duty dynamo %.3f\n", G0, G1);
		SIMTEST_CHECK(G1 > G0 * 1.5, "a heavy-duty dynamo charges far faster");
		SIMTEST_CHECK(Dyn.Spec.Electrics.ChargeRpm < Plain.Spec.Electrics.ChargeRpm && Dyn.Spec.Electrics.ChargeRpm > Plain.Spec.Engine.IdleRpm,
					  "and starts charging lower, still above her tickover");
	}

	SIMTEST_SECTION("Cold-start heater: a cold engine catches sooner and runs smoother");
	{
		Rig Plain, Heat;
		Make(Plain, {});
		Make(Heat, {"coldStart"});
		double Sum0 = 0, Sum1 = 0, Miss0 = 0, Miss1 = 0;
		int N = 0;
		for (int Seed = 0; Seed < 8; Seed++)
		{
			for (int Which = 0; Which < 2; Which++)
			{
				const Rig& R = Which ? Heat : Plain;
				TruckState t = R.Sim->NewTruck("c" + std::to_string(Seed), 90, 140, 0, Ground);
				t.Systems.Charge = 0.45; // (a tired battery on a cold morning)
				t.Engine.Firing = Seed * 997;
				const double Took = Start(R, t, nullptr, 12);
				int Missed = 0;
				for (int i = 0; i < 120; i++)
				{
					Tick(R, t);
					Missed += t.Engine.Rough > 0.5 ? 1 : 0;
				}
				(Which ? Sum1 : Sum0) += Took < 0 ? 12 : Took;
				(Which ? Miss1 : Miss0) += Missed;
			}
			N++;
		}
		std::printf("  cold starts on a tired battery: plain %.2f s, heater %.2f s; rough ticks after: %.0f, %.0f\n", Sum0 / N, Sum1 / N, Miss0, Miss1);
		SIMTEST_CHECK(Sum1 < Sum0, "she catches sooner with the heater");
		SIMTEST_CHECK(Miss1 <= Miss0, "and runs no rougher while she warms");
		SIMTEST_CHECK(Heat.Spec.Engine.FirstStart.MissCold < Plain.Spec.Engine.FirstStart.MissCold * 0.5, "far fewer cold misses");
	}

	SIMTEST_SECTION("Fuel water trap: water must build far higher before it reaches her engine");
	{
		Rig Plain, Trap;
		Make(Plain, {});
		Make(Trap, {"waterTrap"});
		TruckState t = Plain.Sim->NewTruck("t", 90, 140, 0, Ground), u = Trap.Sim->NewTruck("u", 90, 140, 0, Ground);
		t.SetFault("fuelFilter", "water", 0.6);
		u.SetFault("fuelFilter", "water", 0.6);
		std::printf("  water in her filter 0.6: reaches the engine plain %.2f, with the trap %.2f\n", WaterInFuel(Plain.Spec, t), WaterInFuel(Trap.Spec, u));
		SIMTEST_CHECK(WaterInFuel(Plain.Spec, t) > 0.3, "without: she misses on it");
		SIMTEST_CHECK(WaterInFuel(Trap.Spec, u) == 0, "with the trap: none reaches her engine yet");
		SIMTEST_CHECK(Trap.Spec.FuelSystem.Water.Reach < Trap.Spec.FuelSystem.Water.Drowned, "(and enough still drowns her: drain it at the tap)");
	}

	SIMTEST_SECTION("Raised breathers: no water into her fuel standing in a ford over her filler");
	{
		Rig Plain, Br;
		Make(Plain, {});
		Make(Br, {"breathers"});
		FlatWater W;
		W.Ground = &Ground;
		W.Surface = 1.25; // over her filler (1.1 m), under her intake (1.62 m)
		TruckState t = Plain.Sim->NewTruck("t", 90, 100, 0, Ground), u = Br.Sim->NewTruck("u", 90, 100, 0, Ground);
		Start(Plain, t, &W);
		Start(Br, u, &W);
		for (int i = 0; i < 60 * 30; i++)
		{
			Tick(Plain, t, &W);
			Tick(Br, u, &W);
		}
		std::printf("  30 s running in 1.25 m: water in fuel plain %.3f, breathers %.3f\n", t.FaultIn("fuelFilter", "water"), u.FaultIn("fuelFilter", "water"));
		SIMTEST_CHECK(t.FaultIn("fuelFilter", "water") > 0.05, "without: water into her fuel");
		SIMTEST_CHECK(u.FaultIn("fuelFilter", "water") == 0, "with raised breathers: none");
	}

	SIMTEST_SECTION("Stack exhaust: stalled in deep water, her engine stays dry");
	{
		Rig Plain, Stack;
		Make(Plain, {});
		Make(Stack, {"stackExhaust"});
		SIMTEST_CHECK(Plain.Spec.Water.HasExhaust && Stack.Spec.Water.Exhaust > Plain.Spec.Water.Exhaust + 1.5, "her outlet lifted above her cab");
		FlatWater W;
		W.Ground = &Ground;
		W.Surface = 0.82; // over her exhaust (0.6 m), under her starter (0.89 m) and intake (1.62 m)
		TruckState t = Plain.Sim->NewTruck("t", 90, 100, 0, Ground), u = Stack.Sim->NewTruck("u", 90, 100, 0, Ground);
		Start(Plain, t, &W);
		Start(Stack, u, &W);
		// Stopped there (the knob) for a minute and a half.
		t.Stop = u.Stop = true;
		for (int i = 0; i < 60 * 90; i++)
		{
			Tick(Plain, t, &W);
			Tick(Stack, u, &W);
		}
		t.Stop = u.Stop = false;
		std::printf("  90 s stopped in 0.82 m: water in her engine plain %.3f, stack %.3f\n", Drowned(t), Drowned(u));
		SIMTEST_CHECK(Drowned(t) >= Plain.Spec.Engine.Drown.LockAt, "without: water ran up her exhaust and she is locked solid");
		SIMTEST_CHECK(Start(Plain, t, &W) < 0, "and won't start");
		SIMTEST_CHECK(Drowned(u) == 0 && Start(Stack, u, &W) >= 0, "with the stack: dry, and she starts and drives on");
		// Running, her exhaust under water does her no harm (it blows it clear).
		TruckState r = Plain.Sim->NewTruck("r", 90, 100, 0, Ground);
		Start(Plain, r, &W);
		for (int i = 0; i < 60 * 60; i++) Tick(Plain, r, &W);
		std::printf("  running a minute in 0.82 m: running %d, water in her engine %.3f\n", int(r.Engine.Running), Drowned(r));
		SIMTEST_CHECK(r.Engine.Running && Drowned(r) == 0, "running in it a minute: no harm");
	}

	SIMTEST_SECTION("The wading kit: a ford that drowns the standard Ranger, crossed with snorkel, breathers and stack");
	{
		Rig Plain, Kit;
		Make(Plain, {});
		Make(Kit, {"breathers", "stackExhaust"});
		FlatWater W;
		W.Ground = &Ground;
		W.Z0 = 95;
		W.Z1 = 112;
		W.Surface = Plain.Spec.Intake.y + 0.15; // over her own intake, under her snorkel's head (2.3 m)
		struct Run
		{
			bool Through = false;
			double Drowned = 0, Fuel = 0;
			bool Running = false;
		};
		auto Cross = [&](const Rig& R, bool Snorkel) {
			TruckState t = R.Sim->NewTruck("t", 90, 140, 0, Ground);
			if (Snorkel) SnorkelOn(t);
			Start(R, t, &W);
			Run Out;
			for (int i = 0; i < 60 * 90 && !Out.Through; i++)
			{
				Drive(t, 2, Clamp((1.5 - t.Speed) * 0.8 + 0.25, 0, 1));
				Tick(R, t, &W);
				Out.Through = t.Pos.z < 85;
			}
			Out.Drowned = Drowned(t);
			Out.Fuel = t.FaultIn("fuelFilter", "water");
			Out.Running = t.Engine.Running;
			return Out;
		};
		const Run A = Cross(Plain, false), K = Cross(Kit, true);
		std::printf("  ford %.2f m: standard %s, drowned %.2f, running %d; wading kit %s, drowned %.2f, water in fuel %.3f, running %d\n", W.Surface,
					A.Through ? "through" : "stuck", A.Drowned, A.Running, K.Through ? "through" : "stuck", K.Drowned, K.Fuel, K.Running);
		SIMTEST_CHECK(!A.Running && A.Drowned >= Plain.Spec.Engine.Drown.LockAt, "the standard Ranger drinks it at her intake and locks solid");
		SIMTEST_CHECK(K.Through && K.Running && K.Drowned == 0 && K.Fuel == 0, "with the wading kit she is through, running, her engine and fuel dry");
		SIMTEST_CHECK(SafeWadeDepth(Kit.Spec, true) > SafeWadeDepth(Plain.Spec, false) + 0.5, "her safe ford is her snorkel's head's");
	}

	SIMTEST_SECTION("Worn, they do less (the V0 rule)");
	{
		const Upgrade& U = *B.Find("pumpTune");
		Json J = Base;
		ApplyEdits(J, U, EffectOf(B.Tune, Wear(0, 0.575)));
		VehicleSpec S;
		S.FromJson(J);
		SIMTEST_CHECK(S.Engine.Power > 1.03 && S.Engine.Power < 1.09, "a pump tune half worn: about half the gain");
	}
	return SimTest::Finish("engine_upgrades_test");
}
