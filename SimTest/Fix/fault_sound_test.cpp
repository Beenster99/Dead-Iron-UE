// The engine's faults as heard (fault-finding stage D3, Docs/EngineFaults.md "Sounds"): layers laid over her own
// sounds, never in place of them. A sound truck's faults are all silent and the layers add nothing at all to what
// she already sounds like (not one sample changes); each noisy fault dealt on her is heard, loud enough to find
// with the listening rod and never clipping.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "Fix/EngineTests.h"
#include "Fix/Faults.h"
#include "Fix/FixSpec.h"
#include "Fix/Service.h"
#include "TruckSound/FaultLayers.h"
#include "TruckSound/Pipes.h"
#include "Vehicle/Truck.h"
#include "simtest.h"

#define CHECKS(Cond, What) SIMTEST_CHECK(Cond, std::string(What).c_str())

using namespace DeadIronSim;
using namespace DeadIronFix;

namespace
{
struct Flat : ITerrain
{
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return 0.05; }
	int Surface(double, double) const override { return SurfaceHard; }
};

// The soundscape's recorded hints, read once from the shipped files.
const FFaultGrains& Grains()
{
	static FFaultGrains G;
	static bool bRead = false;
	if (!bRead) bRead = true, LoadFaultGrains("Data/Sounds/Faults", G);
	return G;
}

// Two seconds of her with these noises (missing every Miss-th frame if any): the RMS and peak of what is added.
void HeardAt(const FFaultNoise& N, double Rpm, double Fuel, double RpmRise, int Miss, const FFaultGrains* G, double& Rms, double& Peak,
			 int* Shots = nullptr)
{
	FFaultLayers L(48000.0, 99u);
	L.SetGrains(G);
	std::vector<float> Buf(96000, 0.f);
	double R = Rpm;
	for (int b = 0; b < 200; b++)
	{
		R += RpmRise * 0.01;
		L.Set(N, R, Fuel, true, 85, 0.01, 4);
		if (Miss > 0 && b % Miss == 0) L.Missed();
		L.Render(Buf.data() + b * 480, 480);
	}
	double S = 0;
	Peak = 0;
	bool bWas = false;
	if (Shots) *Shots = 0;
	for (int i = 0; i < 96000; i++)
	{
		S += double(Buf[i]) * Buf[i];
		Peak = std::max(Peak, std::fabs(double(Buf[i])));
		const bool bLoud = std::fabs(Buf[i]) > 0.1;
		if (Shots && bLoud && !bWas) ++*Shots;
		if (bLoud) bWas = true;
		else if (i % 4800 == 0) bWas = false;
	}
	Rms = std::sqrt(S / 96000);
}

// A second of her at 1,200 rpm with these noises: the RMS and the peak of what the layers add.
void Heard(const FFaultNoise& N, double& Rms, double& Peak)
{
	FFaultLayers L(48000.0, 99u);
	std::vector<float> Buf(48000, 0.f);
	for (int b = 0; b < 100; b++)
	{
		L.Set(N, 1200, 0.5, true, 85, 0.01);
		L.Render(Buf.data() + b * 480, 480);
	}
	double S = 0;
	Peak = 0;
	for (int i = 24000; i < 48000; i++)
	{
		S += double(Buf[i]) * Buf[i];
		Peak = std::max(Peak, std::fabs(double(Buf[i])));
	}
	Rms = std::sqrt(S / 24000);
}
} // namespace

int main()
{
	SIMTEST_SECTION("Silent, adding nothing, on a sound truck");
	{
		FFaultLayers L(48000.0, 5u);
		std::vector<float> Buf(4800), Was;
		std::mt19937 R(3);
		for (float& X : Buf) X = std::uniform_real_distribution<float>(-0.5f, 0.5f)(R);
		Was = Buf;
		for (int b = 0; b < 10; b++)
		{
			L.Set(FFaultNoise(), 900 + b * 100, 0.4, true, 70, 0.01);
			L.Render(Buf.data() + b * 480, 480);
		}
		CHECKS(std::memcmp(Buf.data(), Was.data(), Buf.size() * sizeof(float)) == 0, "no faults: not one sample of her own sounds changes");
		CHECKS(!L.Sounding(), "and nothing is sounding");
		// The same with the recorded hints given, and her missing: still not one sample changes.
		FFaultLayers G(48000.0, 5u);
		G.SetGrains(&Grains());
		Buf = Was;
		for (int b = 0; b < 10; b++)
		{
			G.Set(FFaultNoise(), 900 + b * 100, 0.4, true, 70, 0.01, 6);
			G.Missed();
			G.Render(Buf.data() + b * 480, 480);
		}
		CHECKS(std::memcmp(Buf.data(), Was.data(), Buf.size() * sizeof(float)) == 0, "no faults, hints read, misses: not one sample changes");
		CHECKS(!G.Sounding(), "and still nothing is sounding");
	}

	SIMTEST_SECTION("The soundscape's recorded hints (Data/Sounds/Faults)");
	{
		FFaultGrains G;
		std::string Why;
		CHECKS(LoadFaultGrains("Data/Sounds/Faults", G, &Why), "every hint is read: " + Why);
		CHECKS(G.Nail.size() > 480 && G.Tick.size() > 480 && G.Pop.size() > 4800 && G.Spit.size() > 480 && G.Burble.size() > 48000,
			   "each is long enough to be a sound (the burble a loop of seconds)");
		CHECKS(G.Rate == 48000.0, "at 48 kHz");
		// Her pipes at tick-over, as the game plays them (TruckSound/DITruckSound: PipesGain 0.6), to set each hint against.
		FPipesVoice P(48000.0, 4, 2400, PipesSize("ranger"), ExhaustVoice("ranger"), 7u);
		std::vector<float> Pb(96000);
		for (int b = 0; b < 200; b++)
		{
			P.Set(560, 0.1, 0, 1);
			P.Render(Pb.data() + b * 480, 480);
		}
		double Ps = 0;
		for (int i = 48000; i < 96000; i++) Ps += double(Pb[i]) * 0.6 * Pb[i] * 0.6;
		const double Her = std::sqrt(Ps / 48000);
		auto Db = [&](double X) { return 20 * std::log10(std::max(X, 1e-9) / Her); };
		std::printf("  her pipes at tick-over: rms %.4f\n", Her);
		struct H
		{
			const char* Name;
			double FFaultNoise::*Field;
			double Rise;
			int Miss;
			double Lo, Hi;   // its rms against her pipes, dB
		};
		const H Hints[] = {
			{"nail", &FFaultNoise::Nail, 0, 0, -30, -14},
			{"gasket", &FFaultNoise::Gasket, 0, 0, -38, -22},
			{"spark", &FFaultNoise::Spark, 0, 7, -24, -2},
			{"lean", &FFaultNoise::Lean, 1500, 0, -50, -8},
			{"rich", &FFaultNoise::Rich, 0, 0, -30, -14},
		};
		for (const H& X : Hints)
		{
			FFaultNoise N;
			N.*X.Field = 1;
			double Rms = 0, Peak = 0, Bare = 0, BarePeak = 0;
			HeardAt(N, 600, 0.1, X.Rise, X.Miss, &G, Rms, Peak);
			HeardAt(N, 600, 0.1, X.Rise, X.Miss, nullptr, Bare, BarePeak);
			std::printf("  %-7s rms %.4f (%+.1f dB against her) peak %.3f\n", X.Name, Rms, Db(Rms), Peak);
			CHECKS(Rms > 0, std::string("the ") + X.Name + " is heard");
			CHECKS(Db(Rms) > X.Lo && Db(Rms) < X.Hi, std::string("the ") + X.Name + " is subtle: under her, not lost");
			CHECKS(Peak < 0.9, std::string("the ") + X.Name + " doesn't clip");
			CHECKS(Bare == 0, std::string("without the recordings the ") + X.Name + " adds nothing");
		}
		// A dead cylinder misses every cycle: the exhaust bangs now and then, never a bang a cycle.
		FFaultNoise Dead;
		Dead.Spark = 1;
		double Rms = 0, Peak = 0;
		int Bangs = 0;
		HeardAt(Dead, 800, 0.1, 0, 1, &G, Rms, Peak, &Bangs);
		std::printf("  a dead cylinder: %d bangs in 2 s\n", Bangs);
		CHECKS(Bangs >= 1 && Bangs <= 4, "a dead cylinder bangs now and then (1-4 in 2 s), not every cycle");
		// A rich mixture pops on the overrun (off the throttle, revs up), not at tick-over.
		FFaultNoise Rich;
		Rich.Rich = 1;
		int Over = 0, Idle = 0;
		HeardAt(Rich, 2200, 0.0, -300, 0, &G, Rms, Peak, &Over);
		HeardAt(Rich, 600, 0.1, 0, 0, &G, Rms, Peak, &Idle);
		CHECKS(Idle == 0, "a rich engine doesn't pop at tick-over");
	}

	SIMTEST_SECTION("Each noise heard, none clipping");
	{
		const char* Names[] = {"knock", "tap", "whine", "slip", "hiss", "puff"};
		for (int k = 0; k < 6; k++)
		{
			FFaultNoise N;
			double* V[] = {&N.Knock, &N.Tap, &N.Whine, &N.Slip, &N.Hiss, &N.Puff};
			*V[k] = 1;
			double Rms = 0, Peak = 0;
			Heard(N, Rms, Peak);
			std::printf("  %-6s rms %.4f peak %.3f\n", Names[k], Rms, Peak);
			CHECKS(Rms > 0.004, std::string("the ") + Names[k] + " is heard");
			CHECKS(Peak < 0.9, std::string("the ") + Names[k] + " doesn't clip");
		}
		FFaultNoise All;
		All.Knock = All.Tap = All.Whine = All.Slip = All.Hiss = All.Puff = 1;
		double Rms = 0, Peak = 0;
		Heard(All, Rms, Peak);
		CHECKS(Peak < 0.95, "all six at once don't clip");
	}

	SIMTEST_SECTION("Off her parts: a sound truck is quiet, each noisy fault heard");
	{
		std::string E;
		VehicleSpec Spec;
		SimWorld World;
		FixSpec Fix;
		Flat Ground;
		const std::string Path = "Data/Sim/Vehicles/ranger.json";
		CHECKS(VehicleSpec::LoadFile(Path, Spec, &E) && SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &E) &&
				   FixSpec::LoadFiles(Path, "Data/Fix/fix.json", Spec, Fix, nullptr, &E),
			   "the Ranger loads " + E);
		TruckSim Sim(Spec, World);
		std::mt19937 Rng(11);
		auto Rand = [&]() { return std::uniform_real_distribution<double>(0, 1)(Rng); };
		auto Fresh = [&](const char* Fault) {
			TruckState T = Sim.NewTruck("truck-1", 0, 0, 0, Ground);
			FixState F;
			DealCondition(T, F, Fix, "healthy", Rand);
			if (Fault)
				if (const FaultDef* D = FaultById(Fault)) D->Deal(T, F, Fix, Rand);
			return T;
		};
		const FFaultNoise Sound = FaultNoises(Spec, Fresh(nullptr));
		CHECKS(!Sound.Any(), "a sound Ranger makes none of the fault noises");
		const std::pair<const char*, double FFaultNoise::*> Heard[] = {
			{"wornBearings", &FFaultNoise::Knock}, {"stickingValve", &FFaultNoise::Tap}, {"failedWaterPump", &FFaultNoise::Whine},
			{"slackFanBelt", &FFaultNoise::Slip}, {"splitIntakeHose", &FFaultNoise::Hiss}, {"burntValve", &FFaultNoise::Puff},
		};
		for (const auto& H : Heard)
		{
			const FFaultNoise N = FaultNoises(Spec, Fresh(H.first));
			CHECKS(N.*H.second > 0.3, std::string(H.first) + " is heard");
		}
		// The soundscape's hints on the Ranger (diesel).
		const std::pair<const char*, double FFaultNoise::*> Hinted[] = {
			{"dribblingInjector", &FFaultNoise::Nail}, {"blownHeadGasket", &FFaultNoise::Gasket}, {"cloggedAirFilter", &FFaultNoise::Rich}};
		for (const auto& H : Hinted)
		{
			const FFaultNoise N = FaultNoises(Spec, Fresh(H.first));
			CHECKS(N.*H.second > 0.3, std::string(H.first) + " gives its hint");
		}
	}

	SIMTEST_SECTION("Off a petrol truck's parts: her ignition and carburettor give their hints");
	{
		std::string E;
		VehicleSpec Spec;
		SimWorld World;
		FixSpec Fix;
		Flat Ground;
		const std::string Path = "Data/Sim/Vehicles/scout.json";
		CHECKS(VehicleSpec::LoadFile(Path, Spec, &E) && SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &E) &&
				   FixSpec::LoadFiles(Path, "Data/Fix/fix.json", Spec, Fix, nullptr, &E),
			   "the Scout loads " + E);
		CHECKS(Spec.Engine.Petrol, "the Scout is petrol");
		TruckSim Sim(Spec, World);
		std::mt19937 Rng(12);
		auto Rand = [&]() { return std::uniform_real_distribution<double>(0, 1)(Rng); };
		auto Fresh = [&](const char* Fault) {
			TruckState T = Sim.NewTruck("truck-1", 0, 0, 0, Ground);
			FixState F;
			DealCondition(T, F, Fix, "healthy", Rand);
			if (Fault)
				if (const FaultDef* D = FaultById(Fault)) D->Deal(T, F, Fix, Rand);
			return T;
		};
		CHECKS(!FaultNoises(Spec, Fresh(nullptr)).Any(), "a sound Scout makes none of the fault noises");
		const std::pair<const char*, double FFaultNoise::*> Hinted[] = {{"weakCoil", &FFaultNoise::Spark}, {"failedCondenser", &FFaultNoise::Spark},
			{"badLead", &FFaultNoise::Spark}, {"blockedJet", &FFaultNoise::Lean}, {"stuckFloat", &FFaultNoise::Rich}};
		for (const auto& H : Hinted)
		{
			CHECKS(FaultById(H.first) != nullptr, std::string(H.first) + " is a fault");
			const FFaultNoise N = FaultNoises(Spec, Fresh(H.first));
			CHECKS(N.*H.second > 0.3, std::string(H.first) + " gives its hint");
		}
	}
	return SimTest::Finish("fault_sound_test");
}
