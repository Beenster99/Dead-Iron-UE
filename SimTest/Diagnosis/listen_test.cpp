// The listening rod, heard (the person, 16 Dec 2026: "when used it does need to make the sound so that we can hear the
// difference. This is how we will learn what we are hearing"). Every place the board's recorder gives the rod is a
// spot it hears; at each spot its own faults come up and her engine goes dull; a fault she hasn't stays silent
// however close; and taking the rod off puts everything back as it was.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Diagnosis/Recorder.h"
#include "TruckSound/FaultLayers.h"
#include "TruckSound/Listen.h"
#include "simtest.h"

using namespace DeadIronSim;

namespace
{
// Her faults heard for two seconds at tick-over, as the listener hears them with the rod at L: the RMS.
double Heard(const FFaultNoise& N, EListen L)
{
	FFaultLayers F(48000.0, 99u);
	F.SetFocus(ListenMix(L).Faults);
	std::vector<float> Buf(4800);
	double Sum = 0;
	long Count = 0;
	for (int Block = 0; Block < 20; ++Block)
	{
		F.Set(N, 750, 0.2, true, 85, 0.1, 6);
		std::fill(Buf.begin(), Buf.end(), 0.f);
		F.Render(Buf.data(), int(Buf.size()));
		if (Block < 5) continue;   // (the layers ease in)
		for (float S : Buf) Sum += double(S) * S, ++Count;
	}
	return std::sqrt(Sum / std::max(Count, 1L));
}

double SineThrough(double Hz, double Gain, double Tone)
{
	FRodMuffle M(48000.0);
	M.Set(Gain, Tone);
	std::vector<float> Buf(48000);
	for (size_t i = 0; i < Buf.size(); ++i) Buf[i] = float(std::sin(2 * 3.14159265358979 * Hz * double(i) / 48000.0));
	M.Run(Buf.data(), int(Buf.size()));
	double Sum = 0;
	for (size_t i = 24000; i < Buf.size(); ++i) Sum += double(Buf[i]) * Buf[i];
	return std::sqrt(Sum / 24000.0) * std::sqrt(2.0);
}
} // namespace

int main()
{
	SIMTEST_SECTION("Where the rod is");
	{
		SIMTEST_CHECK(ListenAt("listen-bottom") == EListen::Bottom && ListenAt("listen-top") == EListen::Top && ListenAt("listen-pump") == EListen::Pump,
			"low on the block, the rocker cover, the water pump");
		SIMTEST_CHECK(ListenAt("exhaust") == EListen::Exhaust && ListenAt("listen-exhaust") == EListen::Exhaust, "the exhaust");
		SIMTEST_CHECK(ListenAt("check:clutch-listen") == EListen::Clutch && ListenAt("check:air-listen") == EListen::Air, "the clutch housing and the air line");
		SIMTEST_CHECK(ListenAt("thermometer") == EListen::None && ListenAt("") == EListen::None, "nothing else is the rod's");
		// Every part the board lets the rod be held on is a spot it hears (Diagnosis/Recorder PartTest).
		const char* Slots[] = {"engine", "sump", "cylinderHead", "rockerCover", "waterPump", "exhaust", "clutch", "releaseBearing", "gearbox", "airLine", "airTank",
			"airCompressor", "radiator", "hoseTop", "battery", "wheel0"};
		int Rod = 0, Hears = 0;
		for (const char* S : Slots)
		{
			const char* P = DeadIronDiagnosis::PartTest("listeningRod", S);
			if (!P || !*P) continue;
			++Rod;
			if (ListenAt(P) != EListen::None) ++Hears;
			else std::printf("    the rod on %s gives the board '%s', which it doesn't hear\n", S, P);
		}
		SIMTEST_CHECK(Rod >= 11 && Hears == Rod, "every place the rod gives the board is a spot it hears");
	}

	SIMTEST_SECTION("What each spot brings up");
	{
		const FListenMix Off = ListenMix(EListen::None);
		SIMTEST_CHECK(Off.Engine == 1 && Off.Tone == 0 && Off.Layers == 1 && Off.LayersTone == 0 && Off.Faults.Knock == 1 && Off.Faults.Whine == 1 && Off.Release == 1 &&
						  Off.AirLeak == 1,
			"nobody listening: everything as it is");
		for (EListen L : {EListen::Bottom, EListen::Top, EListen::Pump, EListen::Exhaust, EListen::Clutch, EListen::Air})
		{
			const FListenMix M = ListenMix(L);
			const FFaultFocus& F = M.Faults;
			const double Up = std::max({F.Knock, F.Tap, F.Whine, F.Slip, F.Hiss, F.Puff, F.Nail, F.Gasket, F.Spark, F.Lean, F.Rich, M.Release, M.GearWhine, M.AirLeak, M.AirPump});
			SIMTEST_CHECK(Up >= 3.0, (std::string("at the ") + ListenName(L) + " its own noises come up close").c_str());
			SIMTEST_CHECK(M.Engine < 0.5 && M.Tone > 0 && M.Tone < 1500, (std::string("at the ") + ListenName(L) + " her engine goes quiet and dull, as down a steel rod").c_str());
		}
		SIMTEST_CHECK(ListenMix(EListen::Bottom).Faults.Knock >= 3 && ListenMix(EListen::Bottom).Faults.Tap < 1, "low on the block: the bearings' knock, not the valves' tap");
		SIMTEST_CHECK(ListenMix(EListen::Top).Faults.Tap >= 3 && ListenMix(EListen::Top).Faults.Knock < 1, "at the rocker cover: the tap, not the knock");
		SIMTEST_CHECK(ListenMix(EListen::Pump).Faults.Whine >= 3, "at the pump: its whine");
		SIMTEST_CHECK(ListenMix(EListen::Exhaust).Faults.Puff >= 3, "at the exhaust: a burnt valve's puff");
		SIMTEST_CHECK(ListenMix(EListen::Clutch).Release >= 3 && ListenMix(EListen::Clutch).LayersTone == 0, "at the clutch: the release bearing, its layers left open");
		SIMTEST_CHECK(ListenMix(EListen::Air).AirLeak >= 3 && ListenMix(EListen::Air).LayersTone == 0, "at the air line: the leak's hiss");
	}

	SIMTEST_SECTION("Heard");
	{
		FFaultNoise Knock;
		Knock.Knock = 0.6;
		const double Air = Heard(Knock, EListen::None), Low = Heard(Knock, EListen::Bottom), High = Heard(Knock, EListen::Top);
		std::printf("    worn big ends: %.4f in the air, %.4f low on the block, %.4f at the rocker cover\n", Air, Low, High);
		SIMTEST_CHECK(Air > 0 && Low > 3.0 * Air && High < Air, "worn big ends: loud low on the block, faint at the rocker cover");
		FFaultNoise Tap;
		Tap.Tap = 0.6;
		SIMTEST_CHECK(Heard(Tap, EListen::Top) > 3.0 * Heard(Tap, EListen::Bottom), "a sticking valve: loud at the rocker cover, not low on the block");
		FFaultNoise Whine;
		Whine.Whine = 0.6;
		SIMTEST_CHECK(Heard(Whine, EListen::Pump) > 3.0 * Heard(Whine, EListen::None), "a failing water pump: its whine up close at the pump");
		const FFaultNoise Sound;
		for (EListen L : {EListen::None, EListen::Bottom, EListen::Top, EListen::Pump, EListen::Exhaust})
			SIMTEST_CHECK(Heard(Sound, L) == 0.0, (std::string("a sound engine at the ") + ListenName(L) + ": no fault noise at all, only her own engine").c_str());
	}

	SIMTEST_SECTION("Her engine down the rod");
	{
		const double Low = SineThrough(100, 0.35, 700), Hiss = SineThrough(4000, 0.35, 700), Open = SineThrough(4000, 1.0, 0);
		std::printf("    100 Hz %.3f, 4 kHz %.4f through the rod; 4 kHz %.3f with nobody listening\n", Low, Hiss, Open);
		SIMTEST_CHECK(std::fabs(Low - 0.35) < 0.03, "her low thump comes through, at the rod's level");
		SIMTEST_CHECK(Hiss < 0.02, "her high hiss is gone");
		SIMTEST_CHECK(std::fabs(Open - 1.0) < 0.01, "with nobody listening she passes as she is");
	}

	SIMTEST_SECTION("Put on and taken off");
	{
		FListenMix M = ListenMix(EListen::None);
		const FListenMix On = ListenMix(EListen::Bottom);
		M = ListenToward(M, On, 0.05);
		SIMTEST_CHECK(M.Engine < 1 && M.Engine > On.Engine && M.Tone > On.Tone, "the rod on: it comes in, not at a jump");
		for (int i = 0; i < 60; ++i) M = ListenToward(M, On, 1.0 / 30);
		SIMTEST_CHECK(std::fabs(M.Engine - On.Engine) < 0.01 && std::fabs(M.Tone - On.Tone) < 15 && std::fabs(M.Faults.Knock - On.Faults.Knock) < 0.05, "within two seconds, the spot as it sounds");
		for (int i = 0; i < 120; ++i) M = ListenToward(M, ListenMix(EListen::None), 1.0 / 30);
		SIMTEST_CHECK(std::fabs(M.Engine - 1) < 0.001 && M.Tone == 0 && M.LayersTone == 0 && std::fabs(M.Faults.Knock - 1) < 0.01, "taken off: everything back as it was, filters open");
	}
	return SimTest::Finish("listen_test");
}
