// Dead Iron UE's water model for the truck sim (Source/DeadIron/Sim/Vehicle/Wading.h): what each kind
// can ford, a car floated off in spate, the current against her side, drag building with depth,
// wet brakes, damp electrics, water in her fuel, and a drowned engine put right by the fix-and-start
// rules (injectors cracked, turned over, done up, started). Dead Iron's own model is checked against
// its traces in vehicle_test; these check what this game adds. Driven on the proving ground's lane D
// (hard and flat at datum), with still or running water laid across it.
#include <algorithm>
#include <chrono>
#include <memory>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "simtest.h"
#include "Vehicle/GridTerrain.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Vehicle/Wading.h"
#include "Wade/OnFoot.h"
#include "ribbon_water.h"

using namespace DeadIronSim;

namespace
{
bool Verbose = false;
const char* const Wheeled[] = {"ranger", "surveyor", "carrier", "drover", "scout", "wayfarer", "colossus"};
constexpr double Dt = 1.0 / 240;

struct Rig
{
	VehicleSpec Spec;
	std::unique_ptr<TruckSim> Sim;
};

bool Make(Rig& R, const std::string& Kind, const SimWorld& World, const WaterTuning* Tuning)
{
	std::string Err;
	if (!VehicleSpec::LoadFile("Data/Sim/Vehicles/" + Kind + ".json", R.Spec, &Err)) return false;
	R.Sim = std::make_unique<TruckSim>(R.Spec, World);
	R.Sim->SetWater(Tuning);
	return true;
}

// One 60 Hz tick of four small steps.
void Tick(const Rig& R, TruckState& t, const ITerrain& G, const IWater* W)
{
	for (int k = 0; k < 4; k++) R.Sim->Step(t, Dt, G, nullptr, nullptr, nullptr, nullptr, W);
}

// Master on and the starter held until she runs (at most 6 s). True if she runs.
bool Start(const Rig& R, TruckState& t, const ITerrain& G, const IWater* W)
{
	t.Master = true;
	for (int i = 0; i < 360 && !t.Engine.Running; i++)
	{
		t.Starter = true;
		Tick(R, t, G, W);
	}
	t.Starter = false;
	for (int i = 0; i < 60; i++) Tick(R, t, G, W);
	return t.Engine.Running;
}

// Low range, four-wheel drive, second gear, the throttle held for about `V` m/s, steering to keep x = Line going north.
void Cruise(TruckState& t, double V, double Line)
{
	t.Handbrake = false;
	t.Range = 0;
	t.FourWD = true;
	if (t.Gear == 0) t.Gear = 2;
	t.Brake = 0;
	t.Throttle = Clamp((V - t.Speed) * 0.8 + 0.25, 0, 1);
	const double Yaw = std::atan2(2 * (t.Rot.x * t.Rot.z + t.Rot.w * t.Rot.y), 1 - 2 * (t.Rot.x * t.Rot.x + t.Rot.y * t.Rot.y));
	t.Steer = Clamp((Line - t.Pos.x) * 0.6 + Yaw * 2.5, -1, 1);
}

double Drowned(const TruckState& t) { return t.FaultIn("engine", "water"); }
} // namespace

int main(int argc, char** argv)
{
	for (int i = 1; i < argc; i++)
		if (!std::strcmp(argv[i], "-v")) Verbose = true;
	std::string Err;
	SimWorld World;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), "the world's numbers load");
	WaterTuning Tuning;
	SIMTEST_CHECK(WaterTuning::LoadFile("Data/Sim/Vehicles/_water.json", Tuning, &Err), ("the water model's numbers load " + Err).c_str());
	GridTerrain Ground;
	SIMTEST_CHECK(Ground.Load("SimTest/Vehicle/data/proving", &Err), "proving ground loads");

	SIMTEST_SECTION("Tuning (Data/Sim/Vehicles/_water.json)");
	for (const char* K : Wheeled)
	{
		Rig R;
		const bool Ok = Make(R, K, World, &Tuning);
		const auto& Kd = Tuning.KindOf(K);
		SIMTEST_CHECK(Ok && R.Spec.Intake.y > 0.8 && Kd.Sealed > 0 && Kd.HasFiller && Tuning.Kinds.count(K), (std::string(K) + ": intake, sealed share and filler known").c_str());
		SIMTEST_CHECK(std::fabs(CircleSegment(0.5, 1.0) - Pi * 0.25) < 1e-12 && std::fabs(CircleSegment(0.5, 0.5) - Pi * 0.125) < 1e-12, (std::string(K) + ": a tyre's wetted side (circle segment)").c_str());
		if (std::strcmp(K, "ranger")) continue;
		// (Dead Iron's own snorkel: on, the Ranger's safe ford is her snorkel's head's, not her intake's.)
		SIMTEST_CHECK(R.Spec.HasSnorkel && SafeWadeDepth(R.Spec, true) > SafeWadeDepth(R.Spec, false) + 0.5, "with her snorkel on, the Ranger fords far deeper");
	}

	SIMTEST_SECTION("Each kind's safe ford: through at a walk at SafeWadeDepth, drowned over her intake");
	{
		FlatWater W;
		W.Ground = &Ground;
		W.Z0 = 95;
		W.Z1 = 112;
		for (const char* K : Wheeled)
		{
			Rig R;
			Make(R, K, World, &Tuning);
			for (int Deep = 0; Deep < 2; Deep++)
			{
				const double Safe = SafeWadeDepth(R.Spec, false);
				W.Surface = Deep ? R.Spec.Intake.y + 0.1 : Safe;
				TruckState t = R.Sim->NewTruck("t", 90, 140, 0, Ground);
				Start(R, t, Ground, &W);
				double MostWading = 0, MostLine = 0;
				bool Through = false;
				for (int i = 0; i < 60 * 70 && !Through; i++)
				{
					Cruise(t, 1.5, 90);
					Tick(R, t, Ground, &W);
					MostWading = std::max(MostWading, t.Wading);
					MostLine = std::max(MostLine, t.WaterLine);
					Through = t.Pos.z < 85;
				}
				std::printf("  %-9s %s ford %.2f m: %s, intake %.2f m under at most, water line %.2f m, drowned %.2f, running %d\n", K, Deep ? "deep" : "safe", W.Surface, Through ? "through" : "stuck", MostWading, MostLine, Drowned(t), t.Engine.Running);
				if (!Deep)
				{
					SIMTEST_CHECK(Through && t.Engine.Running && Drowned(t) == 0, (std::string(K) + ": through her safe ford, engine running and dry").c_str());
					SIMTEST_CHECK(MostLine > 0.8 * Safe, (std::string(K) + ": and the water stood up her body (her water line)").c_str());
				}
				else SIMTEST_CHECK(!t.Engine.Running && Drowned(t) >= R.Spec.Engine.Drown.LockAt, (std::string(K) + ": over her intake she drinks it and locks solid").c_str());
			}
		}
	}

	SIMTEST_SECTION("A car floats off in spate; a truck does not");
	{
		// Standing in the ford, handbrake on, engine off, as water rises round her: still, then a spate's 2.5 m/s.
		auto Stand = [&](const char* Kind, double Surface, double Current, double& Moved, double& LeastLoad, double& Flooded) {
			Rig R;
			Make(R, Kind, World, &Tuning);
			FlatWater W;
			W.Ground = &Ground;
			W.Surface = Surface;
			W.CurrentX = Current;
			TruckState t = R.Sim->NewTruck("t", 90, 100, 0, Ground);
			const V3 At = t.Pos;
			LeastLoad = 1e9;
			for (int i = 0; i < 60 * 20; i++)
			{
				Tick(R, t, Ground, &W);
				if (i > 120)
				{
					double L = 0;
					for (const WheelState& Wh : t.Wheels) L += Wh.Load;
					LeastLoad = std::min(LeastLoad, L / (R.Spec.Mass * 9.81));
				}
			}
			Moved = Len2(t.Pos.x - At.x, t.Pos.z - At.z);
			Flooded = t.Flooded;
		};
		double Moved, Load, Flooded;
		Stand("wayfarer", 0.95, 0, Moved, Load, Flooded);
		if (Verbose) std::printf("  wayfarer, still 0.95 m: moved %.2f m, least wheel load %.2f of her weight, cab %.2f full\n", Moved, Load, Flooded);
		SIMTEST_CHECK(Load < 0.25 && Moved < 1.0, "the car in still water to her sills goes light on her wheels but stays put");
		Stand("wayfarer", 0.95, 2.5, Moved, Load, Flooded);
		std::printf("  wayfarer in spate (0.95 m, 2.5 m/s): carried %.1f m in 20 s, least wheel load %.2f of her weight, cab %.2f full\n", Moved, Load, Flooded);
		SIMTEST_CHECK(Moved > 5, "in spate she floats off downstream");
		Stand("wayfarer", 0.3, 2.5, Moved, Load, Flooded);
		SIMTEST_CHECK(Moved < 0.5, "but a shallow spate (0.3 m) does not shift her");
		Stand("ranger", 0.95, 2.5, Moved, Load, Flooded);
		std::printf("  ranger in spate (0.95 m, 2.5 m/s): moved %.2f m, least wheel load %.2f of her weight\n", Moved, Load);
		SIMTEST_CHECK(Moved < 0.5 && Load > 0.4, "the Ranger in the same spate stands her ground");
	}

	SIMTEST_SECTION("The current pushes far harder on her side than on her nose");
	{
		// Parked (handbrake on, in gear, engine off) in 0.85 m running 1.9 m/s, broadside on and nose on.
		auto Drift = [&](double Cx, double Cz) {
			Rig R;
			Make(R, "scout", World, &Tuning);
			FlatWater W;
			W.Ground = &Ground;
			W.Surface = 0.85;
			W.CurrentX = Cx;
			W.CurrentZ = Cz;
			TruckState t = R.Sim->NewTruck("t", 90, 100, 0, Ground);
			t.Gear = 1;
			const V3 At = t.Pos;
			for (int i = 0; i < 60 * 10; i++) Tick(R, t, Ground, &W);
			return Len2(t.Pos.x - At.x, t.Pos.z - At.z);
		};
		const double Side = Drift(1.9, 0), Nose = Drift(0, 1.9);
		std::printf("  scout parked in 0.85 m running 1.9 m/s: broadside shoved %.2f m, nose on %.2f m in 10 s\n", Side, Nose);
		SIMTEST_CHECK(Side > 1 && Nose < 0.3, "broadside she is shoved downstream; nose on she holds (her side has over twice her nose's area)");
	}

	SIMTEST_SECTION("Drag builds with depth");
	{
		auto Slowed = [&](double Surface) {
			Rig R;
			Make(R, "ranger", World, &Tuning);
			FlatWater W;
			W.Ground = &Ground;
			W.Surface = Surface;
			W.Z0 = 90;
			W.Z1 = 130;
			TruckState t = R.Sim->NewTruck("t", 90, 136, 0, Ground);
			t.Handbrake = false;
			t.Vel = V3(0, 0, -4); // rolling north at 4 m/s, out of gear, into it
			for (int i = 0; i < 60 * 3; i++) Tick(R, t, Ground, &W);
			return -t.Vel.z;
		};
		const double Dry = Slowed(-1), Shallow = Slowed(0.3), Deep = Slowed(1.0);
		std::printf("  ranger rolling in at 4 m/s, after 3 s: dry %.2f, 0.3 m %.2f, 1.0 m %.2f m/s\n", Dry, Shallow, Deep);
		SIMTEST_CHECK(Dry > Shallow + 0.05 && Shallow > Deep + 0.3, "slowed more the deeper the water");
	}

	SIMTEST_SECTION("Wet brakes: soaked in the ford, weak, drying as she drives on");
	{
		Rig R;
		Make(R, "ranger", World, &Tuning);
		FlatWater W;
		W.Ground = &Ground;
		W.Surface = 0.7;
		W.Z0 = 110;
		W.Z1 = 125;
		auto StopFrom = [&](TruckState& t) {
			// From 6 m/s, out of gear, all the foot brake: how far to a stop.
			t.Gear = 0;
			t.Throttle = 0;
			t.Handbrake = false;
			t.Vel = V3(0, 0, -6).Rotated(t.Rot);
			for (WheelState& Wh : t.Wheels) Wh.Omega = 6 / R.Sim->Kit().R;
			const double Z = t.Pos.z;
			t.Brake = 1;
			for (int i = 0; i < 60 * 10 && (i == 0 || t.Speed > 0.05); i++) Tick(R, t, Ground, nullptr);
			t.Brake = 0;
			return Z - t.Pos.z;
		};
		TruckState Dry = R.Sim->NewTruck("d", 90, 100, 0, Ground);
		Dry.Handbrake = false;
		for (int i = 0; i < 60; i++) Tick(R, Dry, Ground, nullptr);
		const double DryStop = StopFrom(Dry);
		TruckState t = R.Sim->NewTruck("t", 90, 140, 0, Ground);
		Start(R, t, Ground, &W);
		double MostWet = 0;
		for (int i = 0; i < 60 * 40 && t.Pos.z > 100; i++)
		{
			Cruise(t, 1.5, 90);
			Tick(R, t, Ground, &W);
			for (const WheelState& Wh : t.Wheels) MostWet = std::max(MostWet, Wh.BrakeWet);
		}
		const double WetStop = StopFrom(t);
		std::printf("  ranger from 6 m/s: dry brakes stop in %.1f m, just out of a 0.7 m ford in %.1f m (drums %.2f wet)\n", DryStop, WetStop, MostWet);
		SIMTEST_CHECK(MostWet > 0.8, "her drums soaked in the ford");
		SIMTEST_CHECK(WetStop > DryStop * 1.4, "wet, she takes far longer to stop");
		// Driving on, dabbing the brakes as a driver does to dry them.
		for (int i = 0; i < 60 * 60; i++)
		{
			Cruise(t, 3, 90);
			if ((i / 60) % 4 == 0) t.Brake = 0.3;
			Tick(R, t, Ground, nullptr);
		}
		double Wet = 0;
		for (const WheelState& Wh : t.Wheels) Wet = std::max(Wet, Wh.BrakeWet);
		std::printf("  after a minute on, dabbing them: %.2f wet\n", Wet);
		SIMTEST_CHECK(Wet < 0.25, "they dry as she drives on and brakes");
	}

	SIMTEST_SECTION("Damp electrics and water in her fuel");
	{
		Rig R;
		Make(R, "ranger", World, &Tuning);
		FlatWater W;
		W.Ground = &Ground;
		W.Surface = 1.3; // over her starter (0.89 m) and her filler (1.1 m), under her intake (1.62 m); her softer springs (0.17.0) let the water float her a little higher
		TruckState t = R.Sim->NewTruck("t", 90, 100, 0, Ground);
		const double ChargeBefore = t.Systems.Charge;
		for (int i = 0; i < 60 * 30; i++) Tick(R, t, Ground, &W);
		const double Damp = t.FaultIn("starter", "damp"), Fuel = t.FaultIn("fuelFilter", "water");
		std::printf("  ranger standing 30 s in 1.3 m: starter damp %.2f, water in fuel %.3f, charge %.3f -> %.3f\n", Damp, Fuel, ChargeBefore, t.Systems.Charge);
		SIMTEST_CHECK(Damp > 0.9, "her starter is damp (\"starter\", \"damp\")");
		SIMTEST_CHECK(Fuel > 0.05, "water has got into her fuel (\"fuelFilter\", \"water\")");
		SIMTEST_CHECK(t.Systems.Charge < ChargeBefore, "and her batteries leak down");
		// Cranked on dry land, damp, she turns slower than dry.
		auto Crank = [&](TruckState& s) {
			s.Master = true;
			s.Stop = true; // (held off, so she cranks and never fires)
			double Most = 0;
			for (int i = 0; i < 120; i++)
			{
				s.Starter = true;
				Tick(R, s, Ground, nullptr);
				Most = std::max(Most, s.Engine.Rpm);
			}
			s.Starter = false;
			s.Stop = false;
			return Most;
		};
		TruckState Dry = R.Sim->NewTruck("d", 90, 60, 0, Ground);
		TruckState Damped = R.Sim->NewTruck("e", 90, 60, 0, Ground);
		Damped.SetFault("starter", "damp", 1);
		const double DryRpm = Crank(Dry), DampRpm = Crank(Damped);
		std::printf("  cranking: dry %.0f rpm, damp %.0f rpm\n", DryRpm, DampRpm);
		SIMTEST_CHECK(DampRpm < DryRpm * 0.85, "a damp starter cranks her slower");
		for (int i = 0; i < 60 * 600; i++) Tick(R, Damped, Ground, nullptr);
		SIMTEST_CHECK(Damped.FaultIn("starter", "damp") < 0.5, "and dries out over ten minutes on dry land");
	}

	SIMTEST_SECTION("Drowned at speed: a bent rod (Dead Iron's rule)");
	{
		Rig R;
		Make(R, "scout", World, &Tuning);
		FlatWater W;
		W.Ground = &Ground;
		W.Surface = 0.75;
		W.Z0 = 95;
		W.Z1 = 112;
		TruckState t = R.Sim->NewTruck("t", 90, 160, 0, Ground);
		SIMTEST_CHECK(Start(R, t, Ground, &W), "the Scout starts");
		// In third, flat out at the ford: her bow wave reaches her intake.
		bool Knock = false;
		for (int i = 0; i < 60 * 20 && t.Pos.z > 85; i++)
		{
			t.Handbrake = false;
			t.Range = 1;
			if (t.Gear == 0) t.Gear = 1;
			if (t.Engine.Rpm > 3400 && t.Gear < 3 && t.Engine.Locked) t.Gear++;
			t.Throttle = 1;
			t.Events = 0;
			Tick(R, t, Ground, &W);
			Knock |= (t.Events & EvKnock) != 0;
		}
		std::printf("  scout fast into 0.75 m: knock %d, running %d, water in her %.2f, compression fault %.2f\n", Knock, t.Engine.Running, Drowned(t), t.FaultIn("engine", "compression"));
		SIMTEST_CHECK(Knock && !t.Engine.Running && Drowned(t) >= R.Spec.Engine.Drown.LockAt, "she drinks it through her intake, knocks and stops dead");
		SIMTEST_CHECK(t.FaultIn("engine", "compression") > 0.2, "drowned at speed, a rod is bent: low compression for good");
	}

	SIMTEST_SECTION("A drowned engine, put right by the fix-and-start rules");
	{
		// Idling in neutral as a burn rises over her intake (a spate): she drinks it slowly, no rod bent.
		Rig R;
		Make(R, "scout", World, &Tuning);
		FlatWater W;
		W.Ground = &Ground;
		W.Surface = 1.2;
		TruckState t = R.Sim->NewTruck("t", 90, 100, 0, Ground);
		SIMTEST_CHECK(Start(R, t, Ground, nullptr), "the Scout starts, on dry ground");
		bool Knock = false;
		for (int i = 0; i < 60 * 30 && t.Engine.Running; i++)
		{
			t.Events = 0;
			Tick(R, t, Ground, &W);
			Knock |= (t.Events & EvKnock) != 0;
		}
		std::printf("  scout idling as the water rises over her intake: knock %d, running %d, water in her %.2f, compression fault %.2f\n", Knock, t.Engine.Running, Drowned(t), t.FaultIn("engine", "compression"));
		SIMTEST_CHECK(Knock && !t.Engine.Running && Drowned(t) >= R.Spec.Engine.Drown.LockAt, "the water over her intake, she drinks it and locks");
		SIMTEST_CHECK(t.FaultIn("engine", "compression") < 0.05, "at idle, no rod bent");
		// Towed out to dry ground (moved there), she will not turn on the starter. (Her starter is damp
		// too after that: dried for a while first, as a fixer would wait.)
		t.Pos = V3(90, t.Pos.y, 60);
		t.SetFault("starter", "damp", 0);
		t.Vel = V3();
		t.Gear = 0;
		t.Throttle = 0;
		double Turned = 0;
		for (int i = 0; i < 120; i++)
		{
			t.Starter = true;
			Tick(R, t, Ground, nullptr);
			Turned = std::max(Turned, t.Engine.Rpm);
		}
		t.Starter = false;
		std::printf("  on the starter, locked: %.0f rpm at most\n", Turned);
		SIMTEST_CHECK(Turned < 5, "hydraulically locked, the starter cannot turn her");
		// The fix (Dead Iron's drownedEngine): open her cylinders, turn her over to blow it out, close them, start
		// her. The Scout is a petrol engine (Docs/SparkPlugs.md): her plugs screwed out, not injectors cracked.
		const bool Petrol = R.Spec.Engine.Petrol;
		if (Petrol) t.Loosened = {"plug0", "plug1", "plug2", "plug3"};
		else t.Systems.Cracked = true;
		for (int i = 0; i < 60 * 8 && Drowned(t) > 0; i++)
		{
			t.Starter = true;
			Tick(R, t, Ground, nullptr);
		}
		t.Starter = false;
		SIMTEST_CHECK(Drowned(t) == 0, "plugs out (injectors cracked), turned over, the water blows out");
		t.Loosened.clear();
		t.Systems.Cracked = false;
		const bool Runs = Start(R, t, Ground, nullptr);
		SIMTEST_CHECK(Runs, "done up again, she starts");
	}

	SIMTEST_SECTION("On foot: slowed by depth, pushed by the current, swept off in deep fast water");
	{
		SIMTEST_CHECK(WadePace(0) == 1 && WadePace(0.1) > 0.85 && std::fabs(WadePace(0.5) - 0.6) < 0.08 && WadePace(1.0) < 0.45 && WadePace(1.0) > 0.3, "ankle deep barely slows, knee deep about half pace, waist deep a slog");
		SIMTEST_CHECK(WadePace(1.6) == 0.3 && Wade(1.6, 0, 0, 0, 0).Swimming, "past the chest they swim");
		// Where they are swept off their feet standing in a current: depth x speed against flood guidance (0.6 to 1.2 m^2/s).
		for (double D : {0.3, 0.5, 0.8, 1.0, 1.2})
		{
			double V = 0;
			while (V < 6 && !Wade(D, V, 0, 0, 0).Swept) V += 0.01;
			std::printf("  standing %.1f m deep: swept off at %.2f m/s (depth x speed %.2f m^2/s)\n", D, V, D * V);
			SIMTEST_CHECK(D * V > 0.55 && D * V < 1.25, ("swept off " + std::to_string(D) + " m deep where flood guidance says").c_str());
		}
		const WadeResult Lean = Wade(0.5, 1.0, 0, 0, 0), Swept = Wade(1.0, 2.0, 0, 0, 0);
		SIMTEST_CHECK(!Lean.Swept && Lean.PushX > 0 && Lean.PushX < 0.5 && Lean.Margin > 0.3, "knee deep in a gentle burn they lean into it and are nudged downstream");
		SIMTEST_CHECK(Swept.Swept && Swept.PushX > 1.5 && Swept.SpeedScale <= 0.15, "waist deep in a fast one they are carried off");
		SIMTEST_CHECK(Wade(0, 3, 0, 0, 0).PushX == 0 && Wade(0, 3, 0, 0, 0).SpeedScale == 1, "dry, nothing");
		const WadeResult With = Wade(0.6, 1.5, 0, 1.5, 0);
		SIMTEST_CHECK(std::fabs(With.PushX) < 1e-9, "walking with the current at its speed, it does not push them");
	}

	SIMTEST_SECTION("Trailers and Dead Iron's model in water: nothing odd");
	{
		Rig R;
		const bool Ok = Make(R, "boxtrailer", World, &Tuning);
		FlatWater W;
		W.Ground = &Ground;
		W.Surface = 1.0;
		TruckState t = R.Sim->NewTruck("t", 90, 100, 0, Ground);
		for (int i = 0; i < 60 * 10; i++) Tick(R, t, Ground, &W);
		SIMTEST_CHECK(Ok && std::isfinite(t.Pos.y) && t.Wading == 0 && t.WaterLine > 0.5, "the box trailer stands in a metre of water, no intake to drown, wetted");
		Rig D;
		Make(D, "boxtrailer", World, nullptr);
		TruckState u = D.Sim->NewTruck("u", 90, 100, 0, Ground);
		for (int i = 0; i < 60 * 10; i++) Tick(D, u, Ground, &W);
		SIMTEST_CHECK(std::isfinite(u.Pos.y) && u.Wading == 0, "and in Dead Iron's model");
	}

	SIMTEST_SECTION("Cheap: the water costs little on the host");
	{
		Rig R;
		Make(R, "carrier", World, &Tuning);
		FlatWater W;
		W.Ground = &Ground;
		W.Surface = 0.6;
		TruckState t = R.Sim->NewTruck("t", 90, 140, 0, Ground);
		Start(R, t, Ground, &W);
		const auto T0 = std::chrono::steady_clock::now();
		for (int i = 0; i < 1200; i++)
		{
			Cruise(t, 2, 90);
			Tick(R, t, Ground, &W);
		}
		const double Us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - T0).count() / (1200 * 4);
		std::printf("  one small step of a six-wheeler in water: %.1f us\n", Us);
		SIMTEST_CHECK(Us < 60, "a small step in water costs under 60 us");
	}
	return SimTest::Finish("wading_test");
}
