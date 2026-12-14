// Exhaust smoke, steam and heat haze (Source/DeadIron/Sim/Exhaust): black from the big and the old,
// grey from the newer and from cold starts, blue from burning oil, haze when she runs hot; checked on the
// real truck sim and engine model where they can be, and the plume's puffs and fog volumes. Run from the
// repository root (ctest does). See Docs/Exhaust.md.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <string>

#include "Exhaust/Exhaust.h"
#include "Exhaust/Plume.h"
#include "Fix/Faults.h"
#include "Fix/FixSpec.h"
#include "Fix/Service.h"
#include "Vehicle/EngineModel.h"
#include "Vehicle/Truck.h"
#include "simtest.h"

using namespace DeadIronSim;
using namespace DeadIronFix;
using namespace DeadIronExhaust;

namespace
{
struct Flat : ITerrain
{
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return 0.05; }
	int Surface(double, double) const override { return SurfaceHard; }
};

const char* const Kinds[] = {"scout", "wayfarer", "ranger", "carrier", "surveyor", "drover", "colossus", "thane"};

double Luma(const Rgb& C) { return 0.2126 * C.R + 0.7152 * C.G + 0.0722 * C.B; }

struct Rig
{
	std::string Id;
	VehicleSpec Spec;
	SimWorld World;
	FixSpec Fix;
	Flat Ground;
	std::unique_ptr<TruckSim> Sim;
	TruckState T;
	FixState F;
	std::mt19937 Rng{4321};

	bool Load(const char* Kind)
	{
		Id = Kind;
		std::string E;
		const std::string Path = std::string("Data/Sim/Vehicles/") + Kind + ".json";
		if (!VehicleSpec::LoadFile(Path, Spec, &E) || !SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &E) ||
			!FixSpec::LoadFiles(Path, "Data/Fix/fix.json", Spec, Fix, nullptr, &E))
		{
			std::printf("  can't load %s: %s\n", Kind, E.c_str());
			return false;
		}
		Sim = std::make_unique<TruckSim>(Spec, World);
		return true;
	}
	void New(const std::string& Condition)
	{
		T = Sim->NewTruck("truck-1", 0, 0, 0, Ground);
		std::uniform_real_distribution<double> U(0, 1);
		DealCondition(T, F, Fix, Condition, [this, U]() mutable { return U(Rng); });
		Run(2);
	}
	void Run(double Seconds)
	{
		const int Ticks = int(Seconds * 60 + 0.5);
		for (int k = 0; k < Ticks; k++)
		{
			T.Events = 0;
			for (int s = 0; s < 4; s++) Sim->Step(T, 1.0 / 240, Ground);
			StepFix(Fix, T, F);
		}
	}
	bool Start(double Seconds = 12)
	{
		T.Master = true;
		T.Stop = false;
		T.Starter = true;
		for (int k = 0; k < int(Seconds * 60) && !T.Engine.Running; k++) Run(1.0 / 60);
		T.Starter = false;
		Run(1);
		return T.Engine.Running;
	}
	// What the game would feed the look now.
	ExhaustIn In(const LookSpec& L, double Air = 8) const
	{
		const Smoke S = ExhaustSmoke(Fix, T);
		const Gauges G = GaugeReadings(Fix, T, F);
		ExhaustIn I;
		I.White = S.White;
		I.Black = S.Black;
		I.Oil = OilBurn(Spec, T);
		I.Rpm = T.Engine.Rpm;
		I.IdleRpm = Spec.Engine.IdleRpm;
		I.MaxRpm = Spec.Engine.MaxRpm;
		I.Rack = T.Engine.Fuel;
		I.Running = T.Engine.Running;
		I.Cranking = T.Engine.Cranking;
		I.Coolant = G.Coolant > 40.5 ? G.Coolant : T.Systems.Temp;
		I.Air = Air;
		I.Size = Fix.ExhaustSize;
		I.Mass = Spec.Mass;
		const KindLook K = L.Kind(Id);
		I.Year = K.Year;
		I.SootTrim = K.Soot;
		I.Thermostat = Spec.Cooling.Thermostat1;
		I.BoilAt = Spec.Cooling.BoilAt;
		return I;
	}
};

bool Finite(double V) { return std::isfinite(V); }
} // namespace

int main()
{
	LookSpec L;
	std::string E;
	SIMTEST_SECTION("The look's numbers");
	SIMTEST_CHECK(LookSpec::LoadFile("Data/Exhaust/exhaust.json", L, &E), "Data/Exhaust/exhaust.json loads");
	if (!E.empty()) std::printf("  %s\n", E.c_str());
	for (const char* K : Kinds)
	{
		const bool bNamed = L.Kinds.count(K) == 1;
		SIMTEST_CHECK(bNamed, (std::string("names ") + K).c_str());
	}

	SIMTEST_SECTION("Black for the big and the old");
	{
		double SootyBig = 1, SootySmall = 0;
		VehicleSpec S;
		for (const char* K : Kinds)
		{
			if (!VehicleSpec::LoadFile(std::string("Data/Sim/Vehicles/") + K + ".json", S, &E)) continue;
			const KindLook Kl = L.Kind(K);
			const double Sooty = Sootiness(L, Kl.Year, S.Mass, Kl.Soot);
			std::printf("  %-9s %4.0f %6.0f kg  sooty %.2f\n", K, Kl.Year, S.Mass, Sooty);
			if (std::string(K) == "colossus" || std::string(K) == "thane" || std::string(K) == "drover") SootyBig = std::min(SootyBig, Sooty);
			if (std::string(K) == "scout" || std::string(K) == "wayfarer") SootySmall = std::max(SootySmall, Sooty);
		}
		SIMTEST_CHECK(SootyBig > SootySmall + 0.3, "the big old trucks are far sootier than the small new ones");
		SIMTEST_CHECK(Sootiness(L, 1960, 3000, 0) > Sootiness(L, 1990, 3000, 0) + 0.3, "an old small engine is sootier than a new one");
		SIMTEST_CHECK(Sootiness(L, 1990, 20000, 0) > Sootiness(L, 1990, 3000, 0) + 0.3, "a big new one is sootier than a small new one");

		// Warm, healthy, pulling hard: the big old Colossus smokes black, the small newish Scout doesn't.
		Rig Big, Small;
		if (SIMTEST_CHECK(Big.Load("colossus") && Small.Load("scout"), "Colossus and Scout load"))
		{
			ExhaustLook Lb, Ls;
			for (Rig* R : {&Big, &Small})
			{
				R->New("healthy");
				SIMTEST_CHECK(R->Start(), (R->Id + " starts").c_str());
				R->T.Engine.Warm = 1;
				R->T.Systems.Temp = 85;
				R->Run(2);
				// Her foot to the floor: the thickest smoke while she picks up (the rack open, the turbo behind).
				R->T.Throttle = 1;
				ExhaustLook& O = R == &Big ? Lb : Ls;
				ExhaustIn Seen;
				for (int k = 0; k < 120; k++)
				{
					R->Run(1.0 / 60);
					ExhaustIn In = R->In(L);
					In.Coolant = 85;
					const ExhaustLook Now = Look(L, In);
					if (Now.Opacity > O.Opacity)
					{
						O = Now;
						Seen = In;
					}
				}
				std::printf("  %-9s picking up: white %.2f black %.2f rack %.2f rpm %.0f -> colour %.3f %.3f %.3f opacity %.2f rate %.1f\n", R->Id.c_str(),
					Seen.White, Seen.Black, Seen.Rack, Seen.Rpm, O.Colour.R, O.Colour.G, O.Colour.B, O.Opacity, O.Rate);
			}
			SIMTEST_CHECK(Luma(Lb.Colour) < 0.08, "the Colossus under load smokes black");
			SIMTEST_CHECK(Luma(Ls.Colour) > Luma(Lb.Colour) * 2.5, "the Scout under load is far lighter");
			SIMTEST_CHECK(Lb.Opacity > Ls.Opacity, "and the Colossus's smoke is thicker");
			SIMTEST_CHECK(Lb.Rate > 0 && Lb.Opacity > 0.3, "and there is plenty of it");
		}
	}

	SIMTEST_SECTION("Grey for the newer and cold starts");
	{
		Rig R;
		if (SIMTEST_CHECK(R.Load("wayfarer"), "Wayfarer loads"))
		{
			R.New("healthy");
			R.T.Systems.Temp = 6;
			R.T.Engine.Warm = 0;
			// Turning over: unburnt fuel.
			R.T.Master = true;
			R.T.Starter = true;
			R.Run(0.8);
			const ExhaustLook Crank = Look(L, R.In(L, 6));
			std::printf("  cranking: colour %.3f %.3f %.3f share %.2f\n", Crank.Colour.R, Crank.Colour.G, Crank.Colour.B, Crank.Share);
			R.T.Starter = false;
			R.New("healthy");
			R.T.Systems.Temp = 6;
			SIMTEST_CHECK(R.Start(), "she starts from cold");
			ExhaustIn In = R.In(L, 6);
			In.Coolant = 8;
			const ExhaustLook Cold = Look(L, In);
			std::printf("  just started cold: colour %.3f %.3f %.3f opacity %.2f share %.2f\n", Cold.Colour.R, Cold.Colour.G, Cold.Colour.B, Cold.Opacity, Cold.Share);
			SIMTEST_CHECK(Luma(Cold.Colour) > 0.25, "a cold start smokes pale grey, not black");
			SIMTEST_CHECK(std::fabs(Cold.Colour.B - Cold.Colour.R) < 0.06, "and grey, not blue");
			SIMTEST_CHECK(Cold.Share > 0.15, "and plenty of it");
			R.T.Engine.Warm = 1;
			R.T.Systems.Temp = 85;
			R.Run(1);
			In = R.In(L, 6);
			In.Coolant = 85;
			const ExhaustLook Warm = Look(L, In);
			std::printf("  warm at idle: share %.2f opacity %.2f\n", Warm.Share, Warm.Opacity);
			SIMTEST_CHECK(Warm.Share < Cold.Share * 0.6, "warm, she smokes far less");
		}
	}

	SIMTEST_SECTION("Blue when she burns oil");
	{
		Rig R;
		if (SIMTEST_CHECK(R.Load("ranger"), "Ranger loads"))
		{
			R.New("healthy");
			R.T.Engine.Running = true;
			R.T.Engine.Rpm = 1400;
			R.T.Engine.Fuel = 0.3;
			SIMTEST_NEAR(OilBurn(R.Spec, R.T), 0.0, 1e-9, "a sound engine burns no oil");
			R.T.SetFault("engine", "compression", 0.7);
			const double Burn = OilBurn(R.Spec, R.T);
			std::printf("  worn rings: oil burn %.2f\n", Burn);
			SIMTEST_CHECK(Burn > 0.4, "worn rings burn oil");
			R.T.Engine.Fuel = 0;
			R.T.Engine.Rpm = 1900;
			SIMTEST_CHECK(OilBurn(R.Spec, R.T) > Burn, "more on the overrun");
			R.T.Systems.OilLevel = 0;
			SIMTEST_NEAR(OilBurn(R.Spec, R.T), 0.0, 1e-9, "none with her sump dry");
			R.T.Systems.OilLevel = 0.9;
			R.T.Engine.Running = false;
			SIMTEST_NEAR(OilBurn(R.Spec, R.T), 0.0, 1e-9, "none with her stopped");

			ExhaustIn In = R.In(L);
			In.Running = true;
			In.Rpm = 1400;
			In.Rack = 0.3;
			In.Coolant = 85;
			In.White = 0.1;
			In.Black = 0.05;
			In.Oil = 0.6;
			const ExhaustLook O = Look(L, In);
			std::printf("  burning oil: colour %.3f %.3f %.3f\n", O.Colour.R, O.Colour.G, O.Colour.B);
			SIMTEST_CHECK(O.Colour.B > O.Colour.R * 1.3 && O.Colour.B > O.Colour.G * 1.1, "her smoke is bluish");
			In.Oil = 0;
			const ExhaustLook N = Look(L, In);
			SIMTEST_CHECK(N.Colour.B < N.Colour.R * 1.15, "without the oil it isn't");
		}
	}

	SIMTEST_SECTION("Heat haze when she runs hot, steam when she boils");
	{
		ExhaustIn In;
		In.Running = true;
		In.Rpm = 1200;
		In.Rack = 0.3;
		In.Thermostat = 88;
		In.BoilAt = 106;
		In.Coolant = 80;
		ExhaustLook O = Look(L, In);
		SIMTEST_CHECK(O.HazeRadiator < 0.01 && O.HazeStack < 0.1, "at a normal temperature: next to no haze");
		In.Coolant = 100;
		O = Look(L, In);
		SIMTEST_CHECK(O.HazeRadiator > 0.3 && O.HazeStack > 0.25, "running hot: haze over her radiator and stack");
		SIMTEST_NEAR(O.Steam, 0.0, 1e-9, "but no steam yet");
		In.Coolant = 110;
		O = Look(L, In);
		SIMTEST_CHECK(O.HazeRadiator > 0.95 && O.Steam > 0.3, "boiling: full haze and steam off her radiator");
		In.Running = false;
		In.Rpm = 0;
		O = Look(L, In);
		SIMTEST_NEAR(O.HazeStack, 0.0, 1e-9, "stopped: no gas, no haze at the stack");
		SIMTEST_CHECK(O.HazeRadiator > 0.4, "but her radiator still shimmers");
		SIMTEST_NEAR(O.Rate, 0.0, 1e-9, "and no smoke");

		// On the real sim: an hour of hard work on a hot day with a clogged radiator heats her up.
		Rig R;
		if (R.Load("ranger"))
		{
			R.New("healthy");
			SIMTEST_CHECK(R.Start(), "the Ranger starts");
			R.T.Systems.Temp = 104;
			R.Run(0.5);
			ExhaustIn Hot = R.In(L);
			const ExhaustLook H = Look(L, Hot);
			std::printf("  Ranger at %.0f C: haze stack %.2f radiator %.2f\n", Hot.Coolant, H.HazeStack, H.HazeRadiator);
			SIMTEST_CHECK(H.HazeRadiator > 0.5, "her gauge at 104 C: the radiator shimmers");
		}
	}

	SIMTEST_SECTION("The plume");
	{
		ExhaustIn In;
		In.Running = true;
		In.Rpm = 1500;
		In.Rack = 0.8;
		In.Black = 0.6;
		In.Mass = 20000;
		In.Year = 1965;
		const ExhaustLook O = Look(L, In);
		Plume P(80, 7);
		const P3 Mouth(0, 0, 3), Up(0, 0, 1), Wind(2, 0, 0);
		size_t Most = 0;
		for (int k = 0; k < 600; k++)
		{
			P.Step(1.0 / 60, Mouth, P3(), Up, O, Wind);
			Most = std::max(Most, P.All().size());
		}
		SIMTEST_CHECK(Most > 20, "puffs come out");
		SIMTEST_CHECK(int(Most) <= P.MaxPuffs(), "never more than its most");
		double Mx = 0, Mz = 0;
		bool bOk = true;
		for (const Puff& Pf : P.All())
		{
			Mx += Pf.At.X;
			Mz += Pf.At.Z;
			bOk = bOk && Finite(Pf.At.X) && Finite(Pf.At.Z) && Pf.OpacityNow() >= 0 && Pf.OpacityNow() <= 1;
		}
		Mx /= double(P.All().size());
		Mz /= double(P.All().size());
		SIMTEST_CHECK(bOk, "every puff is finite, its opacity 0..1");
		SIMTEST_CHECK(Mz > Mouth.Z + 0.5, "they rise");
		SIMTEST_CHECK(Mx > 0.5, "and drift downwind");
		const std::vector<FogBlob> B = P.Gather(3);
		SIMTEST_CHECK(!B.empty() && B.size() <= 3, "the body gathers into at most three volumes");
		bOk = true;
		for (const FogBlob& F : B)
			bOk = bOk && Finite(F.At.X) && F.Radius > 0 && F.Radius < 20 && F.Extinction >= 0 && F.Extinction <= 6 && F.At.Z > Mouth.Z - 1;
		SIMTEST_CHECK(bOk, "each volume is sane: above the stack, a sensible size and thickness");
		if (!B.empty()) std::printf("  volumes: %zu, first at %.1f %.1f %.1f r %.2f ext %.2f\n", B.size(), B[0].At.X, B[0].At.Y, B[0].At.Z, B[0].Radius, B[0].Extinction);

		// Same seed, same plume.
		Plume Q(80, 7);
		for (int k = 0; k < 600; k++) Q.Step(1.0 / 60, Mouth, P3(), Up, O, Wind);
		SIMTEST_CHECK(Q.All().size() == P.All().size() && std::fabs(Q.All()[0].At.X - P.All()[0].At.X) < 1e-12, "the same seed gives the same plume");

		// Under a shed roof 2.5 m over the mouth, still air: it rises to the roof and spreads under it.
		Plume Shed(80, 7);
		Shed.SetCeiling(Mouth.Z + 2.5);
		for (int k = 0; k < 600; k++) Shed.Step(1.0 / 60, Mouth, P3(), Up, O, P3());
		double Top = -1e9, Wide = 0;
		for (const Puff& Pf : Shed.All())
		{
			Top = std::max(Top, Pf.At.Z);
			Wide = std::max(Wide, std::hypot(Pf.At.X, Pf.At.Y));
		}
		SIMTEST_CHECK(!Shed.All().empty() && Top <= Mouth.Z + 2.5 + 1e-9, "under a roof the smoke stays under it");
		SIMTEST_CHECK(Top > Mouth.Z + 1.5, "it still rises up to the roof");
		SIMTEST_CHECK(Wide > 0.4, "and spreads out along it");

		// She stops: it clears.
		ExhaustLook Off = O;
		Off.Rate = 0;
		for (int k = 0; k < 600; k++) P.Step(1.0 / 60, Mouth, P3(), Up, Off, Wind);
		SIMTEST_CHECK(P.All().empty(), "stopped, the smoke clears");
		// Far away (scale 0.25): a quarter of the puffs.
		Plume Far(80, 7);
		size_t FarMost = 0;
		for (int k = 0; k < 600; k++)
		{
			Far.Step(1.0 / 60, Mouth, P3(), Up, O, Wind, 0.25);
			FarMost = std::max(FarMost, Far.All().size());
		}
		SIMTEST_CHECK(FarMost < Most / 2 + 2, "far off, it draws fewer puffs");
	}

	SIMTEST_SECTION("A tailpipe's gas leaves along the pipe, then rises (0.13.0: the Scout's went straight up)");
	{
		ExhaustIn In;
		In.Running = true;
		In.Rpm = 900;
		In.Rack = 0.2;
		In.Mass = 1600;
		In.Year = 1988;
		const ExhaustLook O = Look(L, In);
		Plume P(80, 11);
		const P3 Mouth(0, 0, 0.4), Back(-1, 0, 0), Calm(0, 0, 0);
		for (int k = 0; k < 600; k++) P.Step(1.0 / 60, Mouth, P3(), Back, O, Calm);
		double YoungX = 0, YoungZ = 0, OldZ = 0;
		int NY = 0, NO = 0;
		for (const Puff& Pf : P.All())
		{
			if (Pf.Age < 0.25) { YoungX += Mouth.X - Pf.At.X; YoungZ += Pf.At.Z - Mouth.Z; NY++; }
			else if (Pf.Age > 1.0) { OldZ += Pf.At.Z - Mouth.Z; NO++; }
		}
		if (SIMTEST_CHECK(NY > 0 && NO > 0, "young and old puffs both there"))
		{
			YoungX /= NY, YoungZ /= NY, OldZ /= NO;
			std::printf("  young puffs %.2f m back, %.2f m up; old ones %.2f m up\n", YoungX, YoungZ, OldZ);
			SIMTEST_CHECK(YoungX > 2.0 * std::max(0.0, YoungZ), "the young puffs go back along the pipe more than up");
			SIMTEST_CHECK(OldZ > YoungZ + 0.1, "then rise with their own heat");
		}
	}

	SIMTEST_SECTION("A misfire coughs at the stack: a gap, then a thicker, paler puff (10 Dec 2026)");
	{
		SIMTEST_CHECK(L.Cough.Puffs >= 1 && L.Cough.Thick > 1 && L.Cough.Size > 1 && L.Cough.Gap > 0, "the cough's numbers load");
		ExhaustIn In;
		In.Running = true;
		In.Rpm = 600;
		In.Rack = 0.1;
		In.Mass = 7000;
		In.Year = 1966;
		In.Coolant = 85;   // (warm: a sooty old engine's dark smoke, so its cough shows paler)
		const ExhaustLook O = Look(L, In);
		const P3 Mouth(0, 0, 1), Up(0, 0, 1), Calm(0, 0, 0);
		Plume P(80, 5);
		for (int k = 0; k < 120; k++) P.Step(1.0 / 60, Mouth, P3(), Up, O, Calm);
		double SteadyThick = 0, SteadyR = 0;
		for (const Puff& Pf : P.All()) { SteadyThick = std::max(SteadyThick, Pf.Thick); SteadyR = std::max(SteadyR, Pf.Radius); }
		const size_t Before = P.All().size();
		SIMTEST_CHECK(P.Cough(L), "a missed beat starts a cough");
		SIMTEST_CHECK(!P.Cough(L), "a second miss straight after doesn't (no pouring)");
		// The gap: nothing new comes out for its length.
		int Born = 0;
		const int GapSteps = std::max(1, int(L.Cough.Gap * 60) - 1);
		for (int k = 0; k < GapSteps; k++)
		{
			P.Step(1.0 / 60, Mouth, P3(), Up, O, Calm);
			for (const Puff& Pf : P.All()) Born += Pf.Age < 0.5 / 60 ? 1 : 0;
		}
		SIMTEST_CHECK(Born == 0, "the missed beat leaves a gap in the smoke");
		SIMTEST_CHECK(P.All().size() <= Before, "no puffs added during the gap");
		for (int k = 0; k < 4; k++) P.Step(1.0 / 60, Mouth, P3(), Up, O, Calm);
		SIMTEST_CHECK(P.Coughs() == 1, "then the cough comes out");
		double CoughThick = 0, CoughR = 0, CoughLuma = 0;
		int N = 0;
		for (const Puff& Pf : P.All())
			if (Pf.Thick > SteadyThick * 1.05)
			{
				CoughThick = std::max(CoughThick, Pf.Thick);
				CoughR = std::max(CoughR, Pf.Radius);
				CoughLuma += Luma(Pf.Colour);
				N++;
			}
		std::printf("  steady puffs %.2f thick, %.3f m; cough %d puffs, %.2f thick, %.3f m\n", SteadyThick, SteadyR, N, CoughThick, CoughR);
		if (SIMTEST_CHECK(N >= 1, "the cough's puffs are thicker than her steady smoke"))
		{
			SIMTEST_CHECK(CoughR > SteadyR * 1.2, "and bigger");
			SIMTEST_CHECK(CoughLuma / N > Luma(O.Colour) + 0.02, "and paler with the unburnt fuel");
		}
		// A rough idle, a miss every frame it can: it chuffs, no more often than the cough's spacing allows.
		Plume R(80, 9);
		for (int k = 0; k < 600; k++)
		{
			R.Cough(L);
			R.Step(1.0 / 60, Mouth, P3(), Up, O, Calm);
		}
		const double Most = 10.0 / L.Cough.Every + 1;
		std::printf("  a miss on every frame for 10 s: %d coughs (at most %.0f)\n", R.Coughs(), Most);
		SIMTEST_CHECK(R.Coughs() > 10 && R.Coughs() <= int(Most), "a very rough engine chuffs, not pours");
		bool bFinite = true;
		for (const Puff& Pf : R.All()) bFinite = bFinite && Finite(Pf.At.X) && Finite(Pf.At.Z) && Finite(Pf.Thick);
		SIMTEST_CHECK(bFinite && int(R.All().size()) <= R.MaxPuffs(), "stays within its puffs");
	}

	return SimTest::Finish("exhaust_test");
}
