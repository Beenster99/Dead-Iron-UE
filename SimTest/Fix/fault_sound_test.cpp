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
	}
	return SimTest::Finish("fault_sound_test");
}
