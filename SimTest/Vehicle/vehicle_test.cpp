// The truck sim (Source/DeadIron/Sim/Vehicle) against Dead Iron's own TypeScript sim.
//
// SimTest/Vehicle/data/traces/*.json were recorded from Dead Iron at commit 64766a9 by
// Tools/vehicle_sim/record_traces.rec.ts, on Dead Iron's proving ground (data/proving.*). Each
// holds the truck as she was made, every control change at the tick it was made, and her state
// every few ticks. This test makes the same truck on the same ground, replays the controls through
// the same fixed loop (60 Hz ticks of 4 small steps) and checks she does the same, within
// tolerance; then that every kind's tuning loads, the ground reads as Dead Iron's, the sim is
// deterministic, and what a step costs.
//
//   cmake -S SimTest -B build/simtest && cmake --build build/simtest --config Release
//   ctest --test-dir build/simtest -C Release --output-on-failure -R vehicle
//   (or build/simtest/Vehicle/vehicle_test [trace-name] -v   for one trace, with every sample's error)
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "simtest.h"
#include "dead_iron_springs.h"
#include "Ground/DigMap.h"
#include "Vehicle/GridTerrain.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/JackPlaces.h"
#include "Vehicle/Truck.h"
#include "ribbon_water.h"

using namespace DeadIronSim;

namespace
{
const char* const Kinds[] = {"ranger", "surveyor", "carrier", "drover", "scout", "wayfarer", "colossus"};
const char* const Traces[] = {"settle", "start_idle", "straight", "circle", "hill_low", "soft", "humps_split", "bog", "reverse", "scout_straight", "scout_split", "carrier_soft", "faulty_start", "ruts", "wade_ranger", "wade_scout_drown", "wade_scout_snorkel", "wade_pond"};

// How close she must stay to Dead Iron's own truck (the worst over the whole trace).
struct Tolerance
{
	// (Here, on GCC, she follows to about 1e-13 m over 45 s. The margin is for other compilers'
	// sin and cos, which may differ in the last bit.)
	double Pos = 1e-4;      // m
	double Vel = 1e-4;      // m/s
	double Rot = 1e-5;      // quaternion components
	double Rpm = 0.05;      // rpm
	double Omega = 1e-3;    // rad/s, a wheel's spin
	double Length = 1e-5;   // m, a spring
	double Load = 1;        // N, a wheel's load
	double Sink = 1e-5;     // m
	double Temp = 1e-4;     // degrees
};

void ApplyControl(TruckState& t, const std::string& C, const Json& V)
{
	const double X = V.T == Json::Type::Bool ? (V.B ? 1 : 0) : V.N;
	const bool On = X != 0;
	// (On a tracked vehicle her steer moves her two levers, and a lever worked by hand sets her steer: Dead Iron's intents.)
	if (C == "steer") SteerTracked(t, X);
	else if (C == "leverL") PullLever(t, 0, X);
	else if (C == "leverR") PullLever(t, 1, X);
	else if (C == "throttle") t.Throttle = X;
	else if (C == "brake") t.Brake = X;
	else if (C == "handThrottle") t.HandThrottle = X;
	else if (C == "handbrake") t.Handbrake = On;
	else if (C == "gear") t.Gear = int(X);
	else if (C == "range") t.Range = int(X);
	else if (C == "fourWD") t.FourWD = On;
	else if (C == "diffLock") t.DiffLock = On;
	else if (C == "master") t.Master = On;
	else if (C == "starter") t.Starter = On;
	else if (C == "stop") t.Stop = On;
	else std::printf("  (unknown control %s)\n", C.c_str());
}

// A trace's setup: what it changed on the new truck before driving her (systems, engine, faults on her parts).
bool ApplySetup(TruckState& t, const Json* Setup)
{
	if (!Setup) return true;
	bool Known = true;
	if (const Json* Sy = Setup->Get("systems"))
		for (const auto& KV : Sy->O)
		{
			const double V = KV.second.T == Json::Type::Bool ? (KV.second.B ? 1 : 0) : KV.second.N;
			if (KV.first == "primed") t.Systems.Primed = V;
			else if (KV.first == "charge") t.Systems.Charge = V;
			else if (KV.first == "tank") t.Systems.Tank = V;
			else if (KV.first == "temp") t.Systems.Temp = V;
			else if (KV.first == "coolant") t.Systems.Coolant = V;
			else if (KV.first == "oilLevel") t.Systems.OilLevel = V;
			else Known = false;
		}
	if (const Json* En = Setup->Get("engine"))
		for (const auto& KV : En->O)
		{
			if (KV.first == "warm") t.Engine.Warm = KV.second.N;
			else Known = false;
		}
	if (const Json* Fa = Setup->Get("faults"))
		for (const Json& F : Fa->A) t.SetFault(F.A[0].S.c_str(), F.A[1].S.c_str(), F.A[2].N);
	// (A tracked vehicle's track tensioners backed off.)
	if (const Json* Sl = Setup->Get("slack"))
		for (size_t i = 0; i < 2 && i < Sl->Size(); i++) t.Slack[i] = Sl->A[i].B;
	return Known;
}

V3 Vec(const Json* J) { return J ? V3(J->At(0), J->At(1), J->At(2)) : V3(); }

struct Worst
{
	double V = 0;
	int Tick = 0;
	void Take(double E, int T)
	{
		if (E > V || std::isnan(E))
		{
			V = std::isnan(E) ? INFINITY : E;
			Tick = T;
		}
	}
};

uint32_t EventBit(const std::string& K)
{
	if (K == "start") return EvStart;
	if (K == "stall") return EvStall;
	if (K == "stop") return EvStop;
	if (K == "click") return EvClick;
	if (K == "clunk") return EvClunk;
	if (K == "knock") return EvKnock;
	if (K == "overheat") return EvOverheat;
	if (K == "winchSlip") return EvWinchSlip;
	return 0;
}

bool RunTrace(const std::string& Name, const SimWorld& World, const GridTerrain& Ground, bool Verbose)
{
	std::string Err;
	Json Tr;
	if (!SIMTEST_CHECK(Json::ParseFile("SimTest/Vehicle/data/traces/" + Name + ".json", Tr, &Err), ("trace " + Name + " loads " + Err).c_str())) return false;
	const std::string Kind = Tr.Str("kind");
	VehicleSpec Spec;
	// (Dead Iron's Scout was a diesel when these were recorded; Dead Iron UE's is its petrol four
	// (Docs/SparkPlugs.md), so her traces run on the diesel she was: SimTest/Vehicle/data/scout_diesel.json.)
	const std::string SpecPath = Kind == "scout" ? std::string("SimTest/Vehicle/data/scout_diesel.json") : "Data/Sim/Vehicles/" + Kind + ".json";
	// (Dead Iron's radiators were sized for 100 C at full power on a 30 C day; Dead Iron UE's, since the 0.15.1
	// playtest, for 96 C on a 40 C day (SimTest/Cooling). Her traces run on Dead Iron's.)
	Json SpecJ;
	if (!SIMTEST_CHECK(Json::ParseFile(SpecPath, SpecJ, &Err), ("spec loads " + Err).c_str())) return false;
	if (Json* Co = SpecJ.O.count("cooling") ? &SpecJ.O["cooling"] : nullptr)
		if (Co->O.count("design"))
		{
			Co->O["design"].O["ambient"].N = 30;
			Co->O["design"].O["temp"].N = 100;
		}
	if (!SIMTEST_CHECK(Spec.FromJson(SpecJ, &Err), ("spec loads " + Err).c_str())) return false;
	// (Dead Iron's gears went in the instant the lever moved; Dead Iron UE's take their time (engine plan E4,
	// Shift.inl). Her traces run on Dead Iron's.)
	Spec.Gearbox.ShiftTime = 0;
	Spec.Engine.Turbo.DeadIronSpool = true;
	DeadIronSprings(Spec);
	TruckSim Sim(Spec, World);
	const Json& St = *Tr.Get("start");
	TruckState t = Sim.NewTruck("truck-1", St.Num("x"), St.Num("z"), St.Num("yaw"), Ground);
	t.MassOff = Tr.Num("massOff");
	t.OwnWear = Tr.Num("ownWear");
	SIMTEST_CHECK(ApplySetup(t, Tr.Get("setup")), (Name + ": its setup is understood").c_str());
	// Driven with Dead Iron's dig map (CONFIG.dig as it was, the Ground thread's FDigMap defaults), fresh from tick 0.
	std::unique_ptr<FDigMap> DigMap;
	if (Tr.Bool("dig")) DigMap = std::make_unique<FDigMap>();
	// (A wading trace: the proving ground's water as Dead Iron had it, and what she had off her as she
	// came, which says whether her snorkel is on.)
	std::unique_ptr<RibbonWater> Water;
	const std::string WaterName = Tr.Str("water");
	if (!WaterName.empty())
	{
		Json Wj;
		Water = std::make_unique<RibbonWater>();
		SIMTEST_CHECK(Json::ParseFile("SimTest/Vehicle/data/" + WaterName + ".json", Wj, &Err) && Water->Load(Wj, Ground), (Name + ": its water loads " + Err).c_str());
		t.Gone.clear();
		if (const Json* Gn = Tr.Get("initial")->Get("gone"))
			for (const Json& G0 : Gn->A) t.Gone.push_back(G0.S);
	}

	// She is made as Dead Iron makes her.
	const Json& In = *Tr.Get("initial");
	{
		double E = (t.Pos - Vec(In.Get("pos"))).Length();
		const Json& Q = *In.Get("quat");
		E = std::max(E, std::fabs(t.Rot.x - Q.At(0)) + std::fabs(t.Rot.y - Q.At(1)) + std::fabs(t.Rot.z - Q.At(2)) + std::fabs(t.Rot.w - Q.At(3)));
		const Json& Ws = *In.Get("wheels");
		bool Same = Ws.Size() == t.Wheels.size();
		for (size_t i = 0; Same && i < t.Wheels.size(); i++)
		{
			E = std::max(E, std::fabs(t.Wheels[i].Length - Ws.A[i].Num("length")));
			E = std::max(E, std::fabs(t.Wheels[i].Load - Ws.A[i].Num("load")));
		}
		const Json& Sy = *In.Get("systems");
		E = std::max(E, std::fabs(t.Systems.Volts - Sy.Num("volts")) + std::fabs(t.Systems.Tank - Sy.Num("tank")) + std::fabs(t.Systems.Temp - Sy.Num("temp")));
		// The cooling sized for her engine, as Dead Iron sizes it.
		const Json& Co = *Tr.Get("cooling");
		E = std::max(E, std::fabs(Spec.Cool.Ua - Co.Num("ua")) / Co.Num("ua") + std::fabs(Spec.Cool.RatedRpm - Co.Num("ratedRpm")));
		SIMTEST_CHECK(Same && E < 1e-9, (Name + ": made as Dead Iron makes her").c_str());
	}

	const int Sub = int(Tr.Num("substeps", 4));
	const double Dt = Tr.Num("dt");
	const Json& Controls = *Tr.Get("controls");
	const Json& Samples = *Tr.Get("samples");
	const Json& Events = *Tr.Get("events");
	int LastTick = 0;
	for (const Json& S : Samples.A) LastTick = std::max(LastTick, int(S.Num("tick")));

	Tolerance Tol;
	Worst Pos, Vel, Rot, Rpm, Omega, Length, Load, Sink, Temp, Running, Wading, Drowned;
	double MostWading = 0;
	size_t NextControl = 0, NextSample = 1;
	std::vector<std::pair<int, uint32_t>> Heard;
	for (int Tick = 0; Tick < LastTick; Tick++)
	{
		while (NextControl < Controls.A.size() && int(Controls.A[NextControl].Num("tick")) == Tick)
		{
			const Json& C = Controls.A[NextControl++];
			ApplyControl(t, C.Str("control"), *C.Get("value"));
		}
		t.Events = 0;
		for (int k = 0; k < Sub; k++) Sim.Step(t, Dt / Sub, Ground, DigMap.get(), nullptr, nullptr, nullptr, Water.get());
		if (t.Events) Heard.push_back({Tick, t.Events});
		if (NextSample < Samples.A.size() && int(Samples.A[NextSample].Num("tick")) == Tick + 1)
		{
			const Json& S = Samples.A[NextSample++];
			const int At = Tick + 1;
			Pos.Take((t.Pos - Vec(S.Get("pos"))).Length(), At);
			Vel.Take((t.Vel - Vec(S.Get("vel"))).Length(), At);
			const Json& Q = *S.Get("quat");
			Rot.Take(std::max(std::max(std::fabs(t.Rot.x - Q.At(0)), std::fabs(t.Rot.y - Q.At(1))), std::max(std::fabs(t.Rot.z - Q.At(2)), std::fabs(t.Rot.w - Q.At(3)))), At);
			const Json& Eg = *S.Get("engine");
			Rpm.Take(std::fabs(t.Engine.Rpm - Eg.Num("rpm")), At);
			Running.Take(t.Engine.Running != Eg.Bool("running") ? 1 : 0, At);
			Temp.Take(std::fabs(t.Systems.Temp - S.Get("systems")->Num("temp")), At);
			if (Water)
			{
				Wading.Take(std::fabs(t.Wading - S.Num("wading")), At);
				Drowned.Take(std::fabs(t.FaultIn("engine", "water") - S.Num("drowned")), At);
				MostWading = std::max(MostWading, S.Num("wading"));
			}
			const Json& Ws = *S.Get("wheels");
			for (size_t i = 0; i < t.Wheels.size() && i < Ws.A.size(); i++)
			{
				Omega.Take(std::fabs(t.Wheels[i].Omega - Ws.A[i].Num("omega")), At);
				Length.Take(std::fabs(t.Wheels[i].Length - Ws.A[i].Num("length")), At);
				Load.Take(std::fabs(t.Wheels[i].Load - Ws.A[i].Num("load")), At);
				Sink.Take(std::fabs(t.Wheels[i].Sink - Ws.A[i].Num("sink")), At);
			}
			if (Verbose)
				std::printf("    t %6.2f  pos err %.2e  rpm %7.1f (%7.1f)  speed %6.2f  gear %d\n", At * Dt, (t.Pos - Vec(S.Get("pos"))).Length(), t.Engine.Rpm, Eg.Num("rpm"), t.Speed, t.Gear);
		}
	}

	std::printf("  %s (%s, %.0f s): worst pos %.2e m @%d, vel %.2e @%d, rot %.2e, rpm %.2e @%d, omega %.2e, spring %.2e, load %.2e, sink %.2e, temp %.2e\n", Name.c_str(), Kind.c_str(), LastTick * Dt,
				Pos.V, Pos.Tick, Vel.V, Vel.Tick, Rot.V, Rpm.V, Rpm.Tick, Omega.V, Length.V, Load.V, Sink.V, Temp.V);
	const std::string P = Name + ": ";
	SIMTEST_CHECK(Pos.V <= Tol.Pos, (P + "position follows Dead Iron's").c_str());
	SIMTEST_CHECK(Vel.V <= Tol.Vel, (P + "velocity follows").c_str());
	SIMTEST_CHECK(Rot.V <= Tol.Rot, (P + "attitude follows").c_str());
	SIMTEST_CHECK(Rpm.V <= Tol.Rpm, (P + "engine revs follow").c_str());
	SIMTEST_CHECK(Running.V == 0, (P + "engine runs when Dead Iron's runs").c_str());
	SIMTEST_CHECK(Omega.V <= Tol.Omega, (P + "wheel spins follow").c_str());
	SIMTEST_CHECK(Length.V <= Tol.Length, (P + "springs follow").c_str());
	SIMTEST_CHECK(Load.V <= Tol.Load, (P + "wheel loads follow").c_str());
	SIMTEST_CHECK(Sink.V <= Tol.Sink, (P + "sinkage follows").c_str());
	SIMTEST_CHECK(Temp.V <= Tol.Temp, (P + "coolant temperature follows").c_str());

	// The same sounds at the same ticks (start, stall, the starter's clunk...).
	std::vector<std::pair<int, uint32_t>> Want;
	for (const Json& E : Events.A)
	{
		const int Tk = int(E.Num("tick"));
		const uint32_t Bit = EventBit(E.Str("kind"));
		if (!Want.empty() && Want.back().first == Tk) Want.back().second |= Bit;
		else Want.push_back({Tk, Bit});
	}
	bool SameEvents = Want.size() == Heard.size();
	for (size_t i = 0; SameEvents && i < Want.size(); i++) SameEvents = Want[i] == Heard[i];
	if (!SameEvents) std::printf("       events: Dead Iron %zu, here %zu\n", Want.size(), Heard.size());
	SIMTEST_CHECK(SameEvents, (P + "the same events at the same ticks").c_str());
	if (Water)
	{
		std::printf("       wading: worst %.2e m @%d (deepest %.3f m), drowned %.2e @%d\n", Wading.V, Wading.Tick, MostWading, Drowned.V, Drowned.Tick);
		SIMTEST_CHECK(Wading.V <= 1e-4, (P + "her intake under the water as Dead Iron's").c_str());
		SIMTEST_CHECK(Drowned.V <= 1e-4, (P + "the water in her cylinders as Dead Iron's").c_str());
	}
	if (DigMap) SIMTEST_CHECK(DigMap->Size() > 0 && DigMap->OpsIssued > 100, (P + "her wheels pressed ruts into the dig map").c_str());
	return true;
}
} // namespace

int main(int argc, char** argv)
{
	std::string Only;
	bool Verbose = false;
	for (int i = 1; i < argc; i++)
	{
		if (!std::strcmp(argv[i], "-v")) Verbose = true;
		else Only = argv[i];
	}
	std::string Err;

	SIMTEST_SECTION("Tuning (Data/Sim/Vehicles)");
	SimWorld World;
	SIMTEST_CHECK(SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err), ("the world's numbers load " + Err).c_str());
	// (Dead Iron's traces: its ground always gave, firm or soft; the game's give, MudContact::Give, is SimTest/Coast's.)
	World.Mud.GiveFrom = World.Mud.GiveFull = 0;
	for (const char* K : Kinds)
	{
		VehicleSpec S;
		const bool Ok = VehicleSpec::LoadFile(std::string("Data/Sim/Vehicles/") + K + ".json", S, &Err);
		SIMTEST_CHECK(Ok && S.Id == K && S.Mass > 0 && S.Gearbox.Gears.size() >= 6 && S.Engine.TorqueCurve.size() > 3, (std::string(K) + " loads").c_str());
	}

	SIMTEST_SECTION("The proving ground reads as Dead Iron's");
	GridTerrain Ground;
	SIMTEST_CHECK(Ground.Load("SimTest/Vehicle/data/proving", &Err), ("proving ground loads " + Err).c_str());
	{
		Json Probes;
		Json::ParseFile("SimTest/Vehicle/data/proving_probes.json", Probes, &Err);
		double EH = 0, ES = 0;
		int ESurf = 0;
		for (const Json& P : Probes.A)
		{
			const double X = P.At(0), Z = P.At(1);
			EH = std::max(EH, std::fabs(Ground.Height(X, Z) - P.At(2)));
			ES = std::max(ES, std::fabs(Ground.Softness(X, Z) - P.At(5)));
			ESurf += Ground.Surface(X, Z) != int(P.At(6));
		}
		SIMTEST_CHECK(Probes.Size() == 400 && EH < 1e-12, "heights the same at 400 points");
		SIMTEST_CHECK(ES < 1e-12, "softness the same");
		SIMTEST_CHECK(ESurf == 0, "surfaces the same");
	}

	SIMTEST_SECTION("The wading traces' water reads as Dead Iron's waterAt");
	{
		Json Wj;
		RibbonWater Wt;
		const bool Ok = Json::ParseFile("SimTest/Vehicle/data/wading_water.json", Wj, &Err) && Wt.Load(Wj, Ground);
		double E = 0;
		int Wrong = 0, Wet = 0;
		for (const Json& P : Wj.Get("probes")->A)
		{
			WaterHere H;
			const bool Is = Wt.At(P.At(0), P.At(1), H);
			Wrong += Is != (P.At(2) > 0.5);
			if (!Is || P.At(2) < 0.5) continue;
			Wet++;
			E = std::max({E, std::fabs(H.Surface - P.At(3)), std::fabs(H.Depth - P.At(4)), std::fabs(H.CurrentX - P.At(5)), std::fabs(H.CurrentZ - P.At(6))});
		}
		SIMTEST_CHECK(Ok && Wrong == 0 && Wet > 100, "wet and dry in the same places");
		SIMTEST_CHECK(E < 1e-12, "surface, depth and current the same");
	}

	SIMTEST_SECTION("Driving traces from Dead Iron's TypeScript sim");
	for (const char* Name : Traces)
		if (Only.empty() || Only == Name) RunTrace(Name, World, Ground, Verbose);

	if (Only.empty())
	{
		SIMTEST_SECTION("Deterministic, and cheap");
		VehicleSpec Spec;
		VehicleSpec::LoadFile("Data/Sim/Vehicles/ranger.json", Spec, &Err);
		DeadIronSprings(Spec); // (Dead Iron's numbers below were recorded on its springs.)
		TruckSim Sim(Spec, World);
		auto Drive = [&](TruckState& t, int Ticks) {
			for (int Tick = 0; Tick < Ticks; Tick++)
			{
				t.Master = true;
				t.Starter = !t.Engine.Running && Tick < 240;
				if (Tick > 200)
				{
					t.Handbrake = false;
					t.Gear = 2;
					t.Throttle = 1;
					t.Steer = std::sin(Tick * 0.01);
				}
				for (int k = 0; k < 4; k++) Sim.Step(t, 1.0 / 240, Ground);
			}
		};
		TruckState A = Sim.NewTruck("a", 0, 60, 0, Ground), B2 = Sim.NewTruck("b", 0, 60, 0, Ground);
		Drive(A, 1200);
		Drive(B2, 1200);
		SIMTEST_CHECK(A.Pos.x == B2.Pos.x && A.Pos.z == B2.Pos.z && A.Engine.Rpm == B2.Engine.Rpm && A.Rot.w == B2.Rot.w, "two runs of the same inputs end bit for bit the same");
		TruckState C = Sim.NewTruck("c", 0, 60, 0, Ground);
		const auto T0 = std::chrono::steady_clock::now();
		Drive(C, 3600);
		const double Us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - T0).count() / (3600 * 4);
		std::printf("  one small step of one truck: %.1f us (a 60 Hz tick of 4 for 8 trucks: %.2f ms)\n", Us, Us * 4 * 8 / 1000);
		// A 60 fps frame has 16.7 ms; the trucks' sim should take a small corner of it on the host.
		SIMTEST_CHECK(Us < 60, "a small step costs under 60 us");

		SIMTEST_SECTION("Worked ground (Docs/Ground.md): the same soft lane driven over and over bogs her down");
		{
			// Trip after trip down lane A's soft section, a fresh truck each time on the same dig map. With
			// worked ground on, the churned lane gets softer and she gets less far each time; without it the
			// pressed ruts firm up and carry her better.
			auto Trips = [&](bool bWork, double& LastSink, double& Worked) {
				FDigConfig Dc;
				Dc.bWork = bWork;
				FDigMap Map(Dc);
				std::vector<double> Far;
				for (int Trip = 0; Trip < 12; ++Trip)
				{
					TruckState T = Sim.NewTruck("w", 0, 17, 0, Ground);
					double Sink = 0;
					for (int Tick = 0; Tick < 900; Tick++)
					{
						T.Master = true;
						T.Starter = !T.Engine.Running && Tick < 240;
						if (Tick > 200)
						{
							T.Handbrake = false;
							T.Gear = 2;
							T.Throttle = 1;
						}
						for (int k = 0; k < 4; k++) Sim.Step(T, 1.0 / 240, Ground, &Map);
						if (Tick > 600) for (const auto& W : T.Wheels) Sink = std::max(Sink, W.Sink);
					}
					Far.push_back(17 - T.Pos.z);
					LastSink = Sink;
				}
				// (The most worked along the lane, either wheel line.)
				Worked = 0;
				for (double Z = 17; Z > -40; Z -= 0.5)
					for (double X = -1.5; X <= 1.5; X += 0.25) Worked = std::max(Worked, Map.Worked(X, Z));
				if (Verbose) for (double Z = 16; Z > -40; Z -= 6) std::printf("       z %.0f soft %.2f worked %.2f\n", Z, Ground.Softness(0.8, Z), Map.Worked(0.8, Z));
				if (Verbose) for (double F : Far) std::printf("       %s trip: %.2f m\n", bWork ? "worked" : "plain", F);
				return Far;
			};
			double SinkOff = 0, SinkOn = 0, WorkedOff = 0, WorkedOn = 0;
			const std::vector<double> Off = Trips(false, SinkOff, WorkedOff), On = Trips(true, SinkOn, WorkedOn);
			std::printf("       12th trip: %.1f m sinking %.3f m plain, %.1f m sinking %.3f m worked (lane worked %.2f)\n", Off.back(), SinkOff, On.back(), SinkOn, WorkedOn);
			SIMTEST_CHECK(WorkedOff == 0 && WorkedOn > 0.2, "the lane is worked up only with worked ground on");
			SIMTEST_CHECK(std::fabs(On.front() - Off.front()) < 0.05 * Off.front(), "the first trip is much the same");
			SIMTEST_CHECK(Off.back() >= Off[2], "plain: the pressed ruts carry her as well or better each time");
			SIMTEST_CHECK(On.back() < On[2] * 0.85, "worked: each trip gets her less far than the last few");
			SIMTEST_CHECK(On.back() < Off.back() * 0.75, "and far less far than on ground that is never worked");
		}

		SIMTEST_SECTION("Deep mud (Docs/Ground.md): deeper in bog, mud pushed aside and ahead, harder going");
		{
			// The same soft lane, worked ground on, with and without deep mud: four trips each.
			auto Trips = [&](bool bDeep, double& MostSink, double& MostBerm, double& Deepest) {
				FDigConfig Dc;
				Dc.bWork = true;
				Dc.bDeep = bDeep;
				Dc.MaxSteps = bDeep ? 600 : 255;
				FDigMap Map(Dc);
				std::vector<double> Far;
				MostSink = 0;
				for (int Trip = 0; Trip < 4; ++Trip)
				{
					TruckState T = Sim.NewTruck("d", 0, 17, 0, Ground);
					for (int Tick = 0; Tick < 900; Tick++)
					{
						T.Master = true;
						T.Starter = !T.Engine.Running && Tick < 240;
						if (Tick > 200)
						{
							T.Handbrake = false;
							T.Gear = 2;
							T.Throttle = 1;
						}
						for (int k = 0; k < 4; k++) Sim.Step(T, 1.0 / 240, Ground, &Map);
						if (Tick % 6 == 0) Map.Slump(Ground, 8);
						for (const auto& W : T.Wheels) MostSink = std::max(MostSink, W.Sink);
					}
					Far.push_back(17 - T.Pos.z);
				}
				MostBerm = Deepest = 0;
				for (double Z = 17; Z > -40; Z -= 0.25)
					for (double X = -2.0; X <= 2.0; X += 0.125)
					{
						MostBerm = std::max(MostBerm, Map.HeightAt(X, Z));
						Deepest = std::max(Deepest, Map.DepthAt(X, Z));
					}
				return Far;
			};
			double SinkOff = 0, BermOff = 0, DeepOff = 0, SinkOn = 0, BermOn = 0, DeepOn = 0;
			const std::vector<double> Off = Trips(false, SinkOff, BermOff, DeepOff), On = Trips(true, SinkOn, BermOn, DeepOn);
			std::printf("       4th trip: %.1f m (sink %.2f, rut %.2f, berm %.2f m) without deep mud, %.1f m (sink %.2f, rut %.2f, berm %.2f m) with\n",
				Off.back(), SinkOff, DeepOff, BermOff, On.back(), SinkOn, DeepOn, BermOn);
			SIMTEST_CHECK(SinkOn > SinkOff + 0.05, "her wheels sink deeper in deep mud");
			SIMTEST_CHECK(BermOn > BermOff, "the mud they push out stands higher beside the ruts");
			SIMTEST_CHECK(On.back() < Off.back(), "and she gets less far through it");
			SIMTEST_CHECK(On.front() > 3, "but a first trip still moves her (not stuck where she stands)");
		}

		SIMTEST_SECTION("Deep mud leaves a soft field as it was (a spinning wheel's own mound held it, 8 Dec)");
		{
			struct FFlat : ITerrain
			{
				double S = 0.45;
				double Height(double, double) const override { return 0; }
				double Softness(double, double) const override { return S; }
				int Surface(double, double) const override { return SurfaceGrass; }
			};
			// A Carrier pulling away at full throttle in 1st on a flat field, softness 0.45 (dry grass on the estate):
			// with deep mud on it must get as far as without (bog proper starts at deepFrom 0.55).
			VehicleSpec Cs;
			VehicleSpec::LoadFile("Data/Sim/Vehicles/carrier.json", Cs, &Err);
			TruckSim CSim(Cs, World);
			auto Pull = [&](bool bDeep) {
				FFlat F;
				FDigConfig Dc;
				Dc.bWork = true;
				Dc.bDeep = bDeep;
				Dc.MaxSteps = bDeep ? 600 : 255;
				FDigMap Map(Dc);
				TruckState T = CSim.NewTruck("f", 0, 0, 0, F);
				for (int Tick = 0; Tick < 1800; Tick++)
				{
					T.Master = true;
					T.Starter = !T.Engine.Running && Tick < 240;
					if (Tick > 200)
					{
						T.Handbrake = false;
						T.Gear = 1;
						T.Throttle = 1;
					}
					for (int k = 0; k < 4; k++) CSim.Step(T, 1.0 / 240, F, &Map);
					if (Tick % 6 == 0) Map.Slump(F, 8);
				}
				return std::sqrt(T.Pos.x * T.Pos.x + T.Pos.z * T.Pos.z);
			};
			const double Plain = Pull(false), Deep = Pull(true);
			std::printf("       Carrier on a 0.45 field in 30 s: %.1f m without deep mud, %.1f m with\n", Plain, Deep);
			SIMTEST_CHECK(Plain > 30 && Deep > 0.9 * Plain, "a soft field does not bog a Carrier with deep mud on");
		}

		SIMTEST_SECTION("A propeller shaft off her drives nothing at its end (Dead Iron UE: Workshop running gear)");
		{
			// Started, then first gear and full throttle for five seconds: how far she gets.
			auto Went = [&](const std::vector<std::string>& Gone, bool FourWD) {
				TruckState t = Sim.NewTruck("s", 0, 60, 0, Ground);
				t.Gone = Gone;
				for (int Tick = 0; Tick < 540; Tick++)
				{
					t.Master = true;
					t.Starter = !t.Engine.Running && Tick < 240;
					t.FourWD = FourWD;
					if (Tick > 240)
					{
						t.Handbrake = false;
						t.Gear = 1;
						t.Throttle = 1;
					}
					for (int k = 0; k < 4; k++) Sim.Step(t, 1.0 / 240, Ground);
				}
				return (t.Pos - V3(0, t.Pos.y, 60)).Length();
			};
			const double Whole = Went({}, false), NoRear = Went({"shaft1"}, false), FrontOnly = Went({"shaft1"}, true), NoFront = Went({"shaft0"}, true), Neither = Went({"shaft0", "shaft1"}, true);
			if (Verbose) std::printf("  5 s in first: whole %.2f m, rear shaft off %.2f m, and in four-wheel drive %.2f m, front shaft off %.2f m, both off %.2f m\n", Whole, NoRear, FrontOnly, NoFront, Neither);
			SIMTEST_CHECK(Whole > 3, "whole, she drives off");
			SIMTEST_CHECK(NoRear < 0.2, "her rear shaft off, in rear drive she goes nowhere");
			SIMTEST_CHECK(FrontOnly > 2, "but her front axle engaged takes her away on the front wheels");
			SIMTEST_CHECK(NoFront > 3, "her front shaft off, she drives on her rear wheels as ever");
			SIMTEST_CHECK(Neither < 0.2, "both off, the engine turns nothing");
		}

		SIMTEST_SECTION("Her engine's fittings off her (Dead Iron UE: Tools/vehicles/ancillaries.py)");
		{
			// Started and idling for some seconds, then (if any) a fitting taken off her and ten seconds more.
			auto Idle = [&](const char* Off, TruckState& t, int Ticks = 1200, double Throttle = 0, int OffAt = 600) {
				t = Sim.NewTruck("f", 0, 60, 0, Ground);
				for (int Tick = 0; Tick < Ticks; Tick++)
				{
					t.Master = true;
					t.Starter = !t.Engine.Running && Tick < 240;
					if (Tick > 300) t.Throttle = Throttle;
					if (Off && Tick == OffAt) t.Gone.push_back(Off);
					for (int k = 0; k < 4; k++) Sim.Step(t, 1.0 / 240, Ground);
				}
			};
			TruckState Whole, NoPump, NoLift, NoFilter, NoDynamo, NoFan;
			Idle(nullptr, Whole), Idle("injection", NoPump), Idle("fuelPump", NoLift), Idle("fuelFilter", NoFilter);
			// (Revved out of gear for ten minutes: fast enough to charge, long enough to warm through.)
			TruckState Revved;
			Idle(nullptr, Revved, 36000, 0.5), Idle("charging", NoDynamo, 36000, 0.5, 0), Idle("fan", NoFan, 36000, 0.5);
			if (Verbose) std::printf("  10 min revved: whole %s charge %.4f temp %.2f; no dynamo charge %.4f; no fan temp %.2f\n", Revved.Engine.Running ? "running" : "stopped", Revved.Systems.Charge, Revved.Systems.Temp, NoDynamo.Systems.Charge, NoFan.Systems.Temp);
			SIMTEST_CHECK(Whole.Engine.Running, "whole, she idles on");
			SIMTEST_CHECK(!NoPump.Engine.Running && !NoLift.Engine.Running && !NoFilter.Engine.Running, "her injection pump, lift pump or fuel filter off: no fuel, she stops");
			SIMTEST_CHECK(NoPump.Systems.Primed == 0, "and her fuel line is full of air: bleed and prime it when the part is back");
			SIMTEST_CHECK(NoDynamo.Engine.Running && NoDynamo.Systems.Charge < Revved.Systems.Charge, "her dynamo off: she runs, and her batteries get nothing back");
			SIMTEST_CHECK(NoFan.Engine.Running && NoFan.Systems.Temp > Revved.Systems.Temp + 5, "her fan off: she runs hotter standing");
		}

		SIMTEST_SECTION("A jack lifts a corner clear (Dead Iron wheelFree)");
		{
			TruckState J = Sim.NewTruck("j", 20, 60, 0, Ground);
			for (int Tick = 0; Tick < 120; Tick++)
				for (int k = 0; k < 4; k++) Sim.Step(J, 1.0 / 240, Ground);
			const double Before = J.Wheels[0].Load;
			// Under her front left, pumped up as a player would: a stroke's worth at a time to the top.
			J.Wheels[0].Jack = 0;
			for (int Tick = 0; Tick < 600; Tick++)
			{
				J.Wheels[0].Jack = std::min(Spec.Running.Jack.Most, J.Wheels[0].Jack + Spec.Running.Jack.Lift / 60.0);
				for (int k = 0; k < 4; k++) Sim.Step(J, 1.0 / 240, Ground);
			}
			if (Verbose) std::printf("  front left load %.0f N standing; jacked %.0f %.0f %.0f %.0f N\n", Before, J.Wheels[0].Load, J.Wheels[1].Load, J.Wheels[2].Load, J.Wheels[3].Load);
			SIMTEST_CHECK(Before > 3000 && J.Wheels[0].Load < 200, "jacked, her front left wheel carries next to nothing");
			// (Dead Iron's own model, driven the same way at 64766a9: loads 0, 10469.836, 0, 28908.970 N, centre of
			// mass at 20.179494416, 1.247031905, 60.053426627. Lifted that high she tips onto her front right and
			// back right wheels, her back left hanging: a stiff frame on a corner jack.)
			SIMTEST_CHECK(std::fabs(J.Wheels[1].Load - 10469.836) < 0.01 && J.Wheels[2].Load < 0.01 && std::fabs(J.Wheels[3].Load - 28908.970) < 0.01, "the other wheels carry what Dead Iron's do");
			SIMTEST_CHECK((J.Pos - V3(20.179494416, 1.247031905, 60.053426627)).Length() < 1e-8, "and she stands where Dead Iron's does");
			const V3 At = J.Pos;
			for (int Tick = 0; Tick < 300; Tick++)
				for (int k = 0; k < 4; k++) Sim.Step(J, 1.0 / 240, Ground);
			SIMTEST_CHECK((J.Pos - At).Length() < 0.005, "and stays still on it");
		}

		SIMTEST_SECTION("Jacking points beyond the axle ends: an axle's middle, a sill (Dead Iron UE)");
		{
			const std::vector<JackPlace> Places = JackPlaces(Spec, Sim.Kit());
			int Ends = 0, Middles = 0, Sills = 0, Cross = 0;
			for (const JackPlace& P : Places)
			{
				if (P.Wheel >= 0) Ends++;
				else if (P.Name.find("sill") != std::string::npos) Sills++;
				else if (P.Name.find("crossmember") != std::string::npos) Cross++;
				else Middles++;
				if (Verbose) std::printf("  %-44s at %6.2f %6.2f %6.2f lifts %x\n", P.Name.c_str(), P.P.x, P.P.y, P.P.z, P.Lifts);
			}
			SIMTEST_CHECK(Ends == 4 && Middles == 2 && Sills == 4, "the Ranger: four axle ends, two axle middles, four sill points");
			SIMTEST_CHECK(Cross == 2 && Places.back().Name.find("back crossmember") != std::string::npos && Places.back().Lifts == 0xc && Places[Places.size() - 2].Lifts == 0x3,
				"and two crossmembers, last in the list: under her engine (her front pair) and behind her back axle (her back pair)");
			bool Clear = true;
			for (const JackPlace& P : Places)
				if (P.Wheel >= 0) Clear &= std::fabs(std::fabs(P.P.x) - std::fabs(Sim.Kit().Mounts[size_t(P.Wheel)].P.x)) > Spec.Wheel.Width * 0.5;
			SIMTEST_CHECK(Clear, "an axle end's point is inboard of its tyre, not inside it");
			auto Lifted = [&](const char* Name, int Wheel) {
				TruckState J = Sim.NewTruck("j2", 40, 60, 0, Ground);
				for (int Tick = 0; Tick < 120; Tick++)
					for (int k = 0; k < 4; k++) Sim.Step(J, 1.0 / 240, Ground);
				const double Before = J.Wheels[size_t(Wheel)].Load, Y0 = J.Pos.y;
				for (const JackPlace& P : Places)
					if (P.Name == Name) J.FrameJacks.push_back(FrameJack{P.P, 0.0, -1.0});
				if (J.FrameJacks.empty()) return 1e9;
				for (int Tick = 0; Tick < 600; Tick++)
				{
					J.FrameJacks[0].Lift = std::min(Spec.Running.Jack.Most, J.FrameJacks[0].Lift + Spec.Running.Jack.Lift / 60.0);
					for (int k = 0; k < 4; k++) Sim.Step(J, 1.0 / 240, Ground);
				}
				if (Verbose) std::printf("  %s: wheel %d %.0f N standing, %.0f N jacked; she rose %.2f m\n", Name, Wheel, Before, J.Wheels[size_t(Wheel)].Load, J.Pos.y - Y0);
				return J.Wheels[size_t(Wheel)].Load;
			};
			SIMTEST_CHECK(Lifted("the middle of her front axle", 0) < 200 && Lifted("the middle of her front axle", 1) < 200, "under her front axle's middle, both front wheels come clear");
			SIMTEST_CHECK(Lifted("her left sill, behind her front wheel", 0) < 200, "under her left sill behind the front wheel, her front left wheel comes clear");
		}

		SIMTEST_SECTION("Jacks by weight: the hand jack's 4 t, the heavy lift trolley jack's 20 t (Dead Iron UE, 2026-12-03)");
		{
			const std::vector<JackPlace> Places = JackPlaces(Spec, Sim.Kit());
			const int N = int(Sim.Kit().Mounts.size());
			bool EndsByHand = true;
			double Most = 0;
			for (const JackPlace& P : Places)
			{
				const double T = JackLoadTonnes(Spec.Mass, P.Lifts, N);
				if (P.Wheel >= 0) EndsByHand &= JackTakes(HandJackTonnes, T);
				Most = std::max(Most, T);
			}
			SIMTEST_CHECK(EndsByHand, "the Ranger: the hand jack lifts any of her axle ends");
			SIMTEST_CHECK(JackTakes(20.0, Most), "and the heavy lift jack any of her places");
			SIMTEST_NEAR(JackLoadTonnes(17500, 0x3, 6), 17500.0 * 2 / 6 / 1000, 1e-9, "a Drover's axle middle: two of her six wheels' share");
			SIMTEST_CHECK(!JackTakes(HandJackTonnes, JackLoadTonnes(17500, 0x3, 6)), "too much for the hand jack");
			SIMTEST_CHECK(JackTakes(HandJackTonnes, JackLoadTonnes(17500, 0x1, 6)), "but one of her wheels is not");
			SIMTEST_NEAR(JackLoadTonnes(1000, 0x1, 0), 0.0, 1e-12, "no wheels: nothing");
		}

		SIMTEST_SECTION("An axle stand under her: jacked up, the stand set under her, let down onto it (Dead Iron UE)");
		{
			const std::vector<JackPlace> Places = JackPlaces(Spec, Sim.Kit());
			auto Find = [&](const char* Name) {
				for (const JackPlace& P : Places)
					if (P.Name == Name) return &P;
				return (const JackPlace*)nullptr;
			};
			const JackPlace* Jk = Find("her left sill, behind her front wheel");
			const JackPlace* St = Find("her front axle's left end");
			SIMTEST_CHECK(Jk && St, "her left sill and her front axle's left end are jacking places");
			if (Jk && St)
			{
				TruckState J = Sim.NewTruck("st", 40, 60, 0, Ground);
				for (int Tick = 0; Tick < 120; Tick++)
					for (int k = 0; k < 4; k++) Sim.Step(J, 1.0 / 240, Ground);
				auto Above = [&](const JackPlace& P) {
					const V3 W = P.P.Rotated(J.Rot) + J.Pos;
					return W.y - Ground.Height(W.x, W.z);
				};
				if (Verbose)
					for (const JackPlace& P : Places) std::printf("  standing: %-44s %.3f m over the ground\n", P.Name.c_str(), Above(P));
				const V3 Rest = J.Pos;
				// A stand set a little under her where she stands never lifts her.
				{
					TruckState L = J;
					const V3 W = St->P.Rotated(L.Rot) + L.Pos;
					L.FrameJacks.push_back(FrameJack{St->P, -1, -1, W.y - 0.02});
					for (int Tick = 0; Tick < 240; Tick++)
						for (int k = 0; k < 4; k++) Sim.Step(L, 1.0 / 240, Ground);
					SIMTEST_CHECK(std::fabs(L.Pos.y - Rest.y) < 0.005, "a stand set just under her doesn't lift her");
				}
				J.FrameJacks.push_back(FrameJack{Jk->P, 0.0, -1.0});
				for (int Tick = 0; Tick < 600; Tick++)
				{
					J.FrameJacks[0].Lift = std::min(Spec.Running.Jack.Most, J.FrameJacks[0].Lift + Spec.Running.Jack.Lift / 60.0);
					for (int k = 0; k < 4; k++) Sim.Step(J, 1.0 / 240, Ground);
				}
				const double Up = Above(*St);
				const V3 Under = St->P.Rotated(J.Rot) + J.Pos;
				// The stand's head a centimetre under the point (it is put under her, then wound up to it).
				const double Head = Under.y - 0.01;
				J.FrameJacks.push_back(FrameJack{St->P, -1, -1, Head});
				if (Verbose)
					for (const JackPlace& P : Places) std::printf("  jacked %.2f m: %-44s %.3f m over the ground\n", Spec.Running.Jack.Most, P.Name.c_str(), Above(P));
				// Let down: the jack wound back to nothing, then taken away.
				for (int Tick = 0; Tick < 900; Tick++)
				{
					J.FrameJacks[0].Lift = std::max(0.0, J.FrameJacks[0].Lift - Spec.Running.Jack.Lower / 60.0);
					for (int k = 0; k < 4; k++) Sim.Step(J, 1.0 / 240, Ground);
				}
				J.FrameJacks[0].Lift = -1;
				for (int Tick = 0; Tick < 480; Tick++)
					for (int k = 0; k < 4; k++) Sim.Step(J, 1.0 / 240, Ground);
				const V3 Now = St->P.Rotated(J.Rot) + J.Pos;
				if (Verbose)
					std::printf("  on the stand: its head %.3f m over the ground (the point was %.3f jacked), the point %.3f; wheel 0 %.0f N, wheel 1 %.0f N; speed %.3f m/s\n",
						Head - Ground.Height(Under.x, Under.z), Up, Now.y - Ground.Height(Now.x, Now.z), J.Wheels[0].Load, J.Wheels[1].Load, J.Vel.Length());
				SIMTEST_CHECK(J.Wheels[0].Load < 200, "let down onto the stand, her front left wheel stays clear of the ground (it can come off)");
				SIMTEST_CHECK(std::fabs(Now.y - Head) < 0.03, "she rests on the stand's head");
				SIMTEST_CHECK(J.Vel.Length() < 0.05, "and stays there, still");
			}
		}

		SIMTEST_SECTION("A truck on her side is stood back on her wheels (Dead Iron UE's Right)");
		{
			TruckState R = Sim.NewTruck("r", -20, 60, 0.7, Ground);
			// Rolled onto her right side, as she would lie after going over.
			R.Rot = Quat::Mul(Quat::FromAxisAngle(V3(0, 1, 0), 0.7), Quat::FromAxisAngle(V3(0, 0, 1), -1.5707963));
			R.Pos.y += 0.6;
			for (int Tick = 0; Tick < 240; Tick++)
				for (int k = 0; k < 4; k++) Sim.Step(R, 1.0 / 240, Ground);
			SIMTEST_CHECK(TruckSim::Lean(R) > 1.0, "left alone she stays on her side");
			const double Tank = R.Systems.Tank;
			Sim.Right(R, Ground);
			if (Verbose) std::printf("  righted at once: lean %.3f rad (the ground's slope under her)\n", TruckSim::Lean(R));
			SIMTEST_CHECK(TruckSim::Lean(R) < 0.2, "righted, she stands on her wheels at once, with the ground's slope");
			for (int Tick = 0; Tick < 240; Tick++)
				for (int k = 0; k < 4; k++) Sim.Step(R, 1.0 / 240, Ground);
			const V3 F = V3(0, 0, -1).Rotated(R.Rot);
			if (Verbose) std::printf("  righted: lean %.3f rad, heading %.3f rad, speed %.3f m/s\n", TruckSim::Lean(R), std::atan2(-F.x, -F.z), R.Vel.Length());
			SIMTEST_CHECK(TruckSim::Lean(R) < 0.1 && R.Vel.Length() < 0.05, "and settles on her wheels, still");
			SIMTEST_CHECK(std::fabs(std::atan2(-F.x, -F.z) - 0.7) < 0.05, "facing the way she lay");
			SIMTEST_CHECK(R.Systems.Tank == Tank, "with everything else as it was");
		}

		SIMTEST_SECTION("A long truck righted on a bank stands on its slope, clear of the ground (8 Dec)");
		{
			// The Carrier righted level on a 20 degree bank had its uphill end a metre in the ground and the
			// physics engine threw her back over. Righted, she lies with the bank, every wheel and body point clear.
			struct FBank : ITerrain
			{
				double Height(double x, double z) const override { return 0.36 * x + 0.1 * z; }
				double Softness(double, double) const override { return 0; }
				int Surface(double, double) const override { return SurfaceGravel; }
			};
			const FBank Bank;
			VehicleSpec Cs;
			VehicleSpec::LoadFile("Data/Sim/Vehicles/carrier.json", Cs, &Err);
			const TruckSim CSim(Cs, World);
			for (const double Yaw : {0.0, 0.8, 1.5707963})
			{
				TruckState R = CSim.NewTruck("bank", 0, 0, Yaw, Bank);
				R.Rot = Quat::Mul(Quat::FromAxisAngle(V3(0, 1, 0), Yaw), Quat::FromAxisAngle(V3(0, 0, 1), 3.05));
				R.Pos.y += 3.0;
				CSim.Right(R, Bank);
				const V3 Up = V3(0, 1, 0).Rotated(R.Rot), Want = V3(-0.36, 1, -0.1).Normalized();
				double Least = 1e9, Most = -1e9;
				for (size_t i = 0; i < CSim.Kit().Mounts.size(); i++)
				{
					const V3 Foot = CSim.Kit().Mounts[i].P.Rotated(R.Rot) + R.Pos - Up * (CSim.RestLengthOf(i) + CSim.Kit().R);
					const double Gap = Foot.y - Bank.Height(Foot.x, Foot.z);
					Least = std::min(Least, Gap);
					Most = std::max(Most, Gap);
				}
				for (const V3& P : CSim.Kit().BodyPoints)
				{
					const V3 W = P.Rotated(R.Rot) + R.Pos;
					Least = std::min(Least, W.y - Bank.Height(W.x, W.z));
				}
				const V3 F = V3(0, 0, -1).Rotated(R.Rot).Normalized();
				if (Verbose) std::printf("  righted on the bank, yaw %.2f: up (%.2f %.2f %.2f) want (%.2f %.2f %.2f), clear %.3f..%.3f m, heading %.3f\n", Yaw, Up.x, Up.y, Up.z, Want.x, Want.y, Want.z, Least, Most, std::atan2(-F.x, -F.z));
				SIMTEST_CHECK(Up.Dot(Want) > 0.999, "righted on a bank, she lies with its slope");
				SIMTEST_CHECK(Least > 0.05 && Most < 0.4, "every wheel and body point just clear of the bank");
				SIMTEST_CHECK(std::fabs(std::remainder(std::atan2(-F.x, -F.z) - Yaw, 6.283185307)) < 0.1, "facing the way she lay");
			}
		}

		SIMTEST_SECTION("Two trucks meet as Dead Iron's do (her posts)");
		{
			// Standing, her posts are down her middle at the design z, 1 m up, about her centre of mass.
			TruckState P = Sim.NewTruck("p", 10, 40, 0, Ground);
			std::vector<Obstacle> Posts;
			Sim.AsPosts(P, Posts);
			bool Ok = Posts.size() == Spec.Body.Posts.size() && Spec.Body.PostRadius > 0;
			for (size_t i = 0; Ok && i < Posts.size(); i++)
				Ok = std::fabs(Posts[i].X - 10) < 1e-9 && std::fabs(Posts[i].Z - (40 + Spec.Body.Posts[i] - Spec.Com.z)) < 1e-9 && Posts[i].R == Spec.Body.PostRadius;
			SIMTEST_CHECK(Ok, "her posts stand down her middle");
			// One driven at another standing still stops against her, never through.
			TruckState Mover = Sim.NewTruck("m", 0, 30, 0, Ground), Still = Sim.NewTruck("s", 0, 14, 0, Ground);
			std::vector<Obstacle> Others;
			for (int Tick = 0; Tick < 1800; Tick++)
			{
				Mover.Master = true;
				Mover.Starter = !Mover.Engine.Running && Tick < 240;
				if (Tick > 240) { Mover.Handbrake = false; Mover.Gear = 1; Mover.Range = 0; Mover.Throttle = 0.6; }
				for (int k = 0; k < 4; k++)
				{
					Others.clear();
					Sim.AsPosts(Still, Others);
					Sim.Step(Mover, 1.0 / 240, Ground, nullptr, &Others);
					Others.clear();
					Sim.AsPosts(Mover, Others);
					Sim.Step(Still, 1.0 / 240, Ground, nullptr, &Others);
				}
			}
			if (Verbose) std::printf("  mover at z %.2f, still at z %.2f\n", Mover.Pos.z, Still.Pos.z);
			SIMTEST_CHECK(Mover.Pos.z > Still.Pos.z + 3.0 && Mover.Pos.z < 30 - 3.0, "driven into another, she stops against her");
		}
	}
	return SimTest::Finish("vehicle_test");
}
