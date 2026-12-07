// The water's sounds (Sim/Water/WaterVoice, Docs/Water.md W3): a burn is silent when off, busier and
// louder the swifter, deeper in spate, its single bubbles lost from far off; the wash round a truck's
// wheels follows how hard she goes through the water; a plunge thumps and dies away; all cheap enough.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Water/WaterVoice.h"
#include "simtest.h"

using namespace DeadIronSim;

namespace
{
const int Rate = 44100;

struct FMeasure
{
	double Rms = 0, Peak = 0, Crossings = 0;   // crossings a second: how bright
};

FMeasure Measure(const std::vector<float>& S, size_t From = 0)
{
	FMeasure M;
	double Sum = 0;
	size_t N = 0, X = 0;
	for (size_t i = From; i < S.size(); ++i, ++N)
	{
		Sum += double(S[i]) * S[i];
		M.Peak = std::max(M.Peak, std::fabs(double(S[i])));
		if (i > From && (S[i] >= 0) != (S[i - 1] >= 0)) ++X;
	}
	M.Rms = N ? std::sqrt(Sum / N) : 0;
	M.Crossings = N ? X * double(Rate) / N : 0;
	return M;
}

std::vector<float> Burn(bool bOn, double Swift, double Spate, double Far, double Seconds = 2.0)
{
	FBurnVoice V(Rate);
	V.Set(bOn, Swift, Spate, Far);
	std::vector<float> S(size_t(Seconds * Rate));
	for (size_t i = 0; i < S.size(); i += 512) V.Render(S.data() + i, int(std::min<size_t>(512, S.size() - i)));
	return S;
}

// How much of a sound is its loudest moments (the single bubbles' pops), its peak over its rms.
double Crest(const FMeasure& M) { return M.Rms > 0 ? M.Peak / M.Rms : 0; }

// The low part's share of a sound: a one-pole low pass at 200 Hz's rms over the whole's.
double LowShare(const std::vector<float>& S)
{
	double Lp = 0, SumL = 0, Sum = 0;
	const double K = 1.0 - std::exp(-2.0 * 3.14159265 * 200.0 / Rate);
	for (float X : S)
	{
		Lp += (X - Lp) * K;
		SumL += Lp * Lp;
		Sum += double(X) * X;
	}
	return Sum > 0 ? std::sqrt(SumL / Sum) : 0;
}
} // namespace

int main()
{
	SIMTEST_SECTION("A burn");
	{
		const FMeasure Off = Measure(Burn(false, 0.5, 0, 0));
		const FMeasure Slow = Measure(Burn(true, 0.1, 0, 0)), Swift = Measure(Burn(true, 1.0, 0, 0));
		const std::vector<float> CalmS = Burn(true, 0.5, 0, 0), SpateS = Burn(true, 0.5, 1, 0);
		const FMeasure Calm = Measure(CalmS), Spate = Measure(SpateS);
		const FMeasure Near = Measure(Burn(true, 0.5, 0, 0)), Far = Measure(Burn(true, 0.5, 0, 1));
		std::printf("  rms: off %.4f, slow %.3f, swift %.3f, in spate %.3f; low share calm %.2f, spate %.2f; crest near %.1f, far %.1f; peak %.2f\n",
			Off.Rms, Slow.Rms, Swift.Rms, Spate.Rms, LowShare(CalmS), LowShare(SpateS), Crest(Near), Crest(Far), Spate.Peak);
		SIMTEST_CHECK(Off.Rms == 0.0, "off: silent (and no work)");
		SIMTEST_CHECK(Slow.Rms > 0.01, "a slow burn is heard");
		SIMTEST_CHECK(Swift.Rms > 1.2 * Slow.Rms, "a swift one louder (more bubbles, more wash)");
		SIMTEST_CHECK(Spate.Rms > 1.3 * Calm.Rms, "in spate louder still");
		SIMTEST_CHECK(LowShare(SpateS) > 1.3 * LowShare(CalmS), "in spate deeper: the bed's roar and bigger bubbles");
		SIMTEST_CHECK(Crest(Near) > Crest(Far) * 1.15, "near, each bubble's pop stands out; far off, only the wash");
		SIMTEST_CHECK(Spate.Peak < 2.0, "never clips at the burn's own level (0.5 of this, Dead Iron's gain)");
	}

	SIMTEST_SECTION("The wash round her wheels");
	{
		auto Wash = [](double Swash) {
			FWashVoice V(Rate);
			V.Set(Swash);
			std::vector<float> S(Rate);
			for (size_t i = 0; i < S.size(); i += 512) V.Render(S.data() + i, int(std::min<size_t>(512, S.size() - i)));
			return Measure(S, Rate / 2);   // after it has eased in
		};
		const FMeasure None = Wash(0), Gentle = Wash(0.2), Hard = Wash(0.8);
		std::printf("  rms: none %.5f, swash 0.2 %.3f, 0.8 %.3f; brightness %.0f, %.0f crossings/s\n", None.Rms, Gentle.Rms, Hard.Rms, Gentle.Crossings, Hard.Crossings);
		SIMTEST_CHECK(None.Rms < 1e-4, "out of the water: silent");
		SIMTEST_CHECK(Hard.Rms > 2.5 * Gentle.Rms, "harder through the water, louder");
		SIMTEST_CHECK(Hard.Crossings > 1.15 * Gentle.Crossings, "and brighter");
		FWashVoice V(Rate);
		SIMTEST_CHECK(!V.Sounding(), "a new voice has nothing to say");
		V.Set(0.5);
		SIMTEST_CHECK(V.Sounding(), "set going, it sounds");
	}

	SIMTEST_SECTION("A plunge");
	{
		FWashVoice V(Rate);
		V.Plunge(1.0);
		std::vector<float> S(Rate);
		V.Render(S.data(), Rate);
		const FMeasure First = Measure(std::vector<float>(S.begin(), S.begin() + Rate / 10));
		const FMeasure Later = Measure(std::vector<float>(S.begin() + Rate * 6 / 10, S.end()));
		FWashVoice Soft(Rate);
		Soft.Plunge(0.25);
		std::vector<float> S2(Rate / 10);
		Soft.Render(S2.data(), Rate / 10);
		const FMeasure SoftFirst = Measure(S2);
		std::printf("  rms: first 0.1 s %.3f (a soft one %.3f), after 0.6 s %.6f; peak %.2f\n", First.Rms, SoftFirst.Rms, Later.Rms, First.Peak);
		SIMTEST_CHECK(First.Rms > 0.05, "a thump you hear");
		SIMTEST_CHECK(SoftFirst.Rms < First.Rms * 0.4, "a gentle one quieter");
		SIMTEST_CHECK(Later.Rms < 1e-6 && !V.Sounding(), "gone in 0.6 s");
		SIMTEST_CHECK(First.Peak < 1.5, "no runaway filter");
	}

	SIMTEST_SECTION("Recorded water (Data/Sounds/Water): the soundscape's recordings in place of the computed voices");
	{
		FRecordedWater Rec;
		std::string Why;
		SIMTEST_CHECK(LoadRecordedWater("Data/Sounds/Water", Rec, &Why), (std::string("every recording is read") + (Why.empty() ? std::string() : ": " + Why)).c_str());
		auto BurnRms = [](const FRecordedWater* R, double Swift, double Spate, double Far) {
			FBurnVoice V(Rate);
			V.SetRecorded(R);
			V.Set(true, Swift, Spate, Far);
			std::vector<float> S(size_t(Rate) * 3);
			for (size_t i = 0; i < S.size(); i += 512) V.Render(S.data() + i, int(std::min<size_t>(512, S.size() - i)));
			return Measure(S, Rate / 2).Rms;
		};
		auto WashRms = [](const FRecordedWater* R, double Swash) {
			FWashVoice V(Rate);
			V.SetRecorded(R);
			V.Set(Swash);
			std::vector<float> S(size_t(Rate) * 3);
			for (size_t i = 0; i < S.size(); i += 512) V.Render(S.data() + i, int(std::min<size_t>(512, S.size() - i)));
			return Measure(S, Rate / 2).Rms;
		};
		auto PlungeEnergy = [](const FRecordedWater* R, double Mag, bool& bEnds) {
			FWashVoice V(Rate);
			V.SetRecorded(R);
			V.Plunge(Mag);
			std::vector<float> S(size_t(Rate) * 3);
			V.Render(S.data(), int(S.size()));
			bEnds = !V.Sounding();
			double E = 0;
			for (float X : S) E += double(X) * X;
			return E;
		};
		struct FCase { const char* Name; double Now, Was; };
		bool bEnds = false, bEndsC = false;
		const double PNow = PlungeEnergy(&Rec, 1.0, bEnds), PWas = PlungeEnergy(nullptr, 1.0, bEndsC);
		const FCase Cases[] = {
			{"a burn", BurnRms(&Rec, 0.5, 0, 0), BurnRms(nullptr, 0.5, 0, 0)},
			{"a burn in spate", BurnRms(&Rec, 1, 1, 0), BurnRms(nullptr, 1, 1, 0)},
			{"a burn far off", BurnRms(&Rec, 0.5, 0, 1), BurnRms(nullptr, 0.5, 0, 1)},
			{"a wash", WashRms(&Rec, 0.5), WashRms(nullptr, 0.5)},
			{"a plunge (its energy)", std::sqrt(PNow), std::sqrt(PWas)},
		};
		for (const FCase& C : Cases)
		{
			const double Db = 20 * std::log10(std::max(C.Now, 1e-12) / std::max(C.Was, 1e-12));
			std::printf("  %s: %+.1f dB against the computed\n", C.Name, Db);
			SIMTEST_CHECK(std::fabs(Db) < 3.5, (std::string(C.Name) + ": as loud as the computed voice, within 3.5 dB").c_str());
		}
		SIMTEST_CHECK(WashRms(&Rec, 0) < 1e-4, "out of the water, the recorded wash is silent");
		SIMTEST_CHECK(bEnds, "a recorded plunge ends");
	}

	SIMTEST_SECTION("Cheap enough");
	{
		FBurnVoice B(Rate);
		B.Set(true, 1.0, 1.0, 0.0);
		FWashVoice W[4] = {FWashVoice(Rate, 1), FWashVoice(Rate, 2), FWashVoice(Rate, 3), FWashVoice(Rate, 4)};
		for (FWashVoice& V : W)
		{
			V.Set(0.8);
			V.Plunge(1.0);
		}
		std::vector<float> Buf(512);
		const auto T0 = std::chrono::steady_clock::now();
		for (int k = 0; k < Rate / 512; ++k)
		{
			B.Render(Buf.data(), 512);
			for (FWashVoice& V : W) V.Render(Buf.data(), 512);
		}
		const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
		std::printf("  1 s of a burn in spate and four trucks' wash: %.1f ms\n", Ms);
		SIMTEST_CHECK(Ms < 60.0, "under 60 ms of the audio thread a second (a burn and four trucks)");
	}
	return SimTest::Finish("water_voice_test");
}
