// The world's own sound (Sim/Ambience/Nature.h, Docs/Sound.md). The packaged 0.2.0 was silent standing in
// the yard or on the estate in the rain, because nothing in the world made a sound: these checks keep the
// wind, the rain and the birds there, following the weather as Dead Iron's do.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Ambience/Nature.h"
#include "simtest.h"

using namespace DeadIronSim;

namespace
{
const int Rate = 48000;

double Rms(const std::vector<float>& S, size_t From = 0)
{
	double Sum = 0;
	for (size_t i = From; i < S.size(); ++i) Sum += double(S[i]) * S[i];
	return S.size() > From ? std::sqrt(Sum / double(S.size() - From)) : 0.0;
}
double Peak(const std::vector<float>& S)
{
	double P = 0;
	for (float V : S) P = std::max(P, std::fabs(double(V)));
	return P;
}
bool Finite(const std::vector<float>& S)
{
	for (float V : S)
		if (!std::isfinite(V)) return false;
	return true;
}
// Crossings a second (how bright).
double Brightness(const std::vector<float>& S, int Stride = 1)
{
	size_t X = 0, N = 0;
	for (size_t i = Stride; i < S.size(); i += Stride, ++N)
		if ((S[i] >= 0) != (S[i - Stride] >= 0)) ++X;
	return N ? X * double(Rate) / N : 0;
}

std::vector<float> Wind(double W, double Cover, double Needles, double Seconds = 4.0, uint32_t Seed = 7u, const FRecordedNature* Rec = nullptr)
{
	FWindVoice V(Rate, Seed);
	V.SetRecorded(Rec);
	V.Set(W, Cover, Needles);
	std::vector<float> S(size_t(Seconds * Rate) * 2);
	for (size_t f = 0; f < S.size() / 2; f += 480) V.Render(S.data() + 2 * f, int(std::min<size_t>(480, S.size() / 2 - f)));
	return S;
}

std::vector<float> Rain(double R, bool bCab, double Seconds = 3.0, const FRecordedNature* Rec = nullptr)
{
	FRainVoice V(Rate);
	V.SetRecorded(Rec);
	V.Set(R, bCab);
	std::vector<float> S(size_t(Seconds * Rate) * 2, 0.f);
	for (size_t f = 0; f < S.size() / 2; f += 480) V.Render(S.data() + 2 * f, int(std::min<size_t>(480, S.size() / 2 - f)));
	return S;
}

std::vector<float> Bird(EBird B, uint32_t Seed, double& Length, const FRecordedNature* Rec = nullptr)
{
	FBirdSong S(Rate);
	S.SetRecorded(Rec);
	Length = S.Start(B, Seed, 0.09 * 2.5);
	std::vector<float> Out(size_t((Length + 0.5) * Rate), 0.f);
	for (size_t i = 0; i < Out.size(); i += 480) S.Render(Out.data() + i, int(std::min<size_t>(480, Out.size() - i)));
	return Out;
}
} // namespace

int main()
{
	SIMTEST_SECTION("How much of each (Dead Iron's ambienceModel.ts)");
	{
		FAmbientEnv Calm;
		FAmbientEnv Storm = Calm;
		Storm.Rain = 1.0;
		Storm.Cloud = 1.0;
		SIMTEST_CHECK(WindLevel(Calm) >= 0.03, "there is always some wind");
		SIMTEST_NEAR(WindLevel(Calm), 0.3, 1e-9, "a still dry day in the open: Dead Iron's 0.3 breeze");
		SIMTEST_CHECK(WindLevel(Storm) > WindLevel(Calm) * 2.0, "it blows much harder in a storm");
		FAmbientEnv Wood = Calm;
		Wood.Cover = 1.0;
		SIMTEST_CHECK(WindLevel(Wood) < WindLevel(Calm) * 0.5, "the trees shelter you from it");
		FAmbientEnv Crest = Calm;
		Crest.Crest = 40;
		SIMTEST_CHECK(WindLevel(Crest) > WindLevel(Calm), "more on a crest");
		SIMTEST_CHECK(TreeHiss(Wood, WindLevel(Storm)) > TreeHiss(Wood, WindLevel(Calm)), "the trees say more the harder it blows");

		FAmbientEnv Day = Calm;
		Day.Cover = 0.5;
		FAmbientEnv Dawn = Day;
		Dawn.Hour = 6.0;
		FAmbientEnv Night = Day;
		Night.Daylight = 0.0;
		Night.Hour = 1.0;
		FAmbientEnv Wet = Day;
		Wet.Rain = 0.8;
		SIMTEST_CHECK(BirdRate(Day) > 1.0, "birds call more than once a minute on a dry day");
		SIMTEST_CHECK(BirdRate(Dawn) > BirdRate(Day) * 1.5, "the dawn chorus");
		SIMTEST_NEAR(BirdRate(Night), 0.0, 1e-9, "no birds at night");
		SIMTEST_NEAR(BirdRate(Wet), 0.0, 1e-9, "none in heavy rain");
		SIMTEST_CHECK(OwlRate(Night) > 0.1, "an owl at night");
		SIMTEST_NEAR(OwlRate(Day), 0.0, 1e-9, "no owl by day");
		FAmbientEnv Moor = Calm;
		Moor.Biome = "moor";
		int Curlews = 0;
		for (int i = 0; i < 100; i++) Curlews += PickBird(Moor, (i + 0.5) / 100.0) == EBird::Curlew;
		SIMTEST_CHECK(Curlews > 40, "on the open moor it is mostly curlews");
		int Finches = 0;
		for (int i = 0; i < 100; i++) Finches += PickBird(Wood, (i + 0.5) / 100.0) == EBird::Chaffinch;
		SIMTEST_CHECK(Finches > 20, "in the wood, chaffinches");
		SIMTEST_CHECK(NextCallIn(3.5, 0.5, 1.5) > 1.5 && NextCallIn(3.5, 0.5, 1.5) < 30.0, "the next call comes within half a minute at 3.5 a minute");
	}

	SIMTEST_SECTION("The wind is always heard, and follows how hard it blows");
	{
		const auto Breeze = Wind(0.3, 0.0, 0.5);
		const auto Gale = Wind(1.4, 0.0, 0.5);
		const double B = Rms(Breeze, Rate), G = Rms(Gale, Rate);
		std::printf("  wind rms: breeze %.4f, gale %.4f; peak %.3f\n", B, G, Peak(Gale));
		SIMTEST_CHECK(Finite(Breeze) && Finite(Gale), "no NaN or inf");
		SIMTEST_CHECK(B > 0.003, "a breeze is heard (never silent)");
		SIMTEST_CHECK(G > B * 3.0, "a gale is much louder");
		SIMTEST_CHECK(Peak(Gale) < 1.5, "a gale doesn't clip far past full scale");
		// The two ears aren't the same: it is round you.
		double Diff = 0, Sum = 0;
		for (size_t i = 0; i + 1 < Breeze.size(); i += 2)
		{
			Diff += std::fabs(Breeze[i] - Breeze[i + 1]);
			Sum += std::fabs(Breeze[i]) + std::fabs(Breeze[i + 1]);
		}
		SIMTEST_CHECK(Diff > 0.1 * Sum, "each ear has its own buffets");
		const auto Woods = Wind(0.8, 1.0, 0.0);
		const auto Open = Wind(0.8, 0.0, 0.0);
		std::printf("  brightness: open %.0f, under broadleaves %.0f crossings/s\n", Brightness(Open, 2), Brightness(Woods, 2));
		SIMTEST_CHECK(Brightness(Woods, 2) > Brightness(Open, 2), "the leaves add their ticks (brighter under trees)");
	}

	SIMTEST_SECTION("The rain");
	{
		const auto Dry = Rain(0.0, false);
		const auto Steady = Rain(0.6, false);
		const auto Heavy = Rain(1.0, false);
		const auto Cab = Rain(0.6, true);
		std::printf("  rain rms: steady %.4f, heavy %.4f, steady in a cab %.4f\n", Rms(Steady, Rate * 2), Rms(Heavy, Rate * 2), Rms(Cab, Rate * 2));
		SIMTEST_NEAR(Rms(Dry), 0.0, 1e-9, "silent when dry");
		SIMTEST_CHECK(Finite(Heavy), "no NaN");
		SIMTEST_CHECK(Rms(Steady, Rate * 2) > 0.01, "steady rain is heard");
		SIMTEST_CHECK(Rms(Heavy, Rate * 2) > Rms(Steady, Rate * 2), "heavier rain is louder");
		SIMTEST_CHECK(Brightness(Cab, 2) < Brightness(Steady, 2) * 0.7, "on a cab's roof it is duller");
		SIMTEST_NEAR(FRainVoice::LevelFor(1.0, false), 0.16, 1e-9, "Dead Iron's level");
	}

	SIMTEST_SECTION("The birds");
	{
		for (EBird B : {EBird::Chaffinch, EBird::Blackbird, EBird::Pigeon, EBird::Cuckoo, EBird::Curlew, EBird::Oystercatcher, EBird::Owl})
		{
			double Len = 0;
			const auto S = Bird(B, 99u, Len);
			char What[96];
			std::snprintf(What, sizeof What, "a %s sings (%.1f s, rms %.4f, peak %.3f)", BirdName(B), Len, Rms(S), Peak(S));
			SIMTEST_CHECK(Finite(S) && Rms(S) > 0.002 && Peak(S) < 1.2 && Len > 1.0 && Len < 15.0, What);
		}
		FBirdSong S(Rate);
		S.Start(EBird::Chaffinch, 5u);
		std::vector<float> Tail(size_t(Rate * 8), 0.f);
		S.Render(Tail.data(), int(Tail.size()));
		SIMTEST_CHECK(!S.Sounding(), "a call ends (its echo dies)");
		const size_t Last = Tail.size() - Rate;
		SIMTEST_CHECK(Rms(Tail, Last) < 1e-4, "and is silent after");
	}

	SIMTEST_SECTION("The recorded outdoors (Data/Sounds/Nature): the soundscape's recordings in place of the computed voices");
	{
		FRecordedNature Rec;
		std::string Why;
		SIMTEST_CHECK(LoadRecordedNature("Data/Sounds/Nature", Rec, &Why), (std::string("every recording is read") + (Why.empty() ? std::string() : ": " + Why)).c_str());
		auto Db = [](double Now, double Was) { return 20 * std::log10(std::max(Now, 1e-12) / std::max(Was, 1e-12)); };
		auto Pow = [](const std::vector<float>& S) { const double R = Rms(S); return R * R; };
		// As loud as the computed voices were (each within 3 dB), so the mix is unchanged.
		struct FCase { const char* Name; double Now, Was; };
		const auto WOpen = Wind(0.6, 0, 0.5, 6.0, 7u, &Rec), WOpenC = Wind(0.6, 0, 0.5, 6.0);
		const auto WGale = Wind(1.3, 0, 0.5, 6.0, 7u, &Rec), WGaleC = Wind(1.3, 0, 0.5, 6.0);
		const auto WWood = Wind(0.8, 1, 0.3, 6.0, 7u, &Rec), WWoodC = Wind(0.8, 1, 0.3, 6.0);
		const FCase Cases[] = {
			{"a breeze", Rms(WOpen, Rate), Rms(WOpenC, Rate)},
			{"a gale", Rms(WGale, Rate), Rms(WGaleC, Rate)},
			{"in a wood", Rms(WWood, Rate), Rms(WWoodC, Rate)},
			{"steady rain", Rms(Rain(0.6, false, 3.0, &Rec), Rate * 2), Rms(Rain(0.6, false), Rate * 2)},
			{"heavy rain", Rms(Rain(1.0, false, 3.0, &Rec), Rate * 2), Rms(Rain(1.0, false), Rate * 2)},
			{"rain on the cab", Rms(Rain(0.6, true, 3.0, &Rec), Rate * 2), Rms(Rain(0.6, true), Rate * 2)},
		};
		for (const FCase& C : Cases)
		{
			const double D = Db(C.Now, C.Was);
			std::printf("  %s: recorded %.4f, computed %.4f (%+.1f dB)\n", C.Name, C.Now, C.Was, D);
			SIMTEST_CHECK(std::fabs(D) < 3.0, (std::string(C.Name) + ": as loud as the computed voice, within 3 dB").c_str());
		}
		SIMTEST_NEAR(Rms(Rain(0.0, false, 3.0, &Rec)), 0.0, 1e-9, "the recorded rain is silent when dry");
		for (EBird B : {EBird::Chaffinch, EBird::Blackbird, EBird::Pigeon, EBird::Cuckoo, EBird::Curlew, EBird::Oystercatcher, EBird::Owl})
		{
			double Now = 0, Was = 0;
			for (uint32_t Seed : {3u, 11u, 29u, 41u, 57u, 73u})
			{
				double LenR = 0, LenC = 0;
				const auto R = Bird(B, Seed, LenR, &Rec), C = Bird(B, Seed, LenC);
				// Energy a call (its loudness heard as a whole), so a long take isn't made quieter than a short one.
				Now += Pow(R) * double(R.size());
				Was += Pow(C) * double(C.size());
			}
			const double D = 10 * std::log10(std::max(Now, 1e-20) / std::max(Was, 1e-20));
			std::printf("  %s: %+.1f dB\n", BirdName(B), D);
			double Len = 0;
			const auto One = Bird(B, 5u, Len, &Rec);
			SIMTEST_CHECK(std::fabs(D) < 3.0 && Finite(One) && Peak(One) < 1.2 && Len > 1.0 && Len < 15.0,
				(std::string("a recorded ") + BirdName(B) + " call as loud as the computed one, within 3 dB").c_str());
		}
	}

	SIMTEST_SECTION("Cheap enough to run all the time");
	{
		FWindVoice W(Rate);
		W.Set(1.0, 1.0, 0.5);
		FRainVoice R(Rate);
		R.Set(1.0, false);
		std::vector<float> Buf(1024 * 2);
		const auto T0 = std::chrono::steady_clock::now();
		const int Blocks = int(10.0 * Rate / 1024);
		for (int b = 0; b < Blocks; b++)
		{
			W.Render(Buf.data(), 1024);
			R.Render(Buf.data(), 1024);
		}
		const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
		std::printf("  10 s of wind, trees and rain in %.1f ms\n", Ms);
		SIMTEST_CHECK(Ms < 1500.0, "well under real time (10 s in under 1.5 s, worst case)");
	}
	return SimTest::Finish("nature_sound_test");
}
