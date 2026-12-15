// The granular engine (engine plan E2/E3, 14 Dec 2026; Sim/TruckSound/Granular.h, Docs/EngineSound.md): a bank of one
// engine's own cycles, played cycle by cycle at the revs asked for; and the SWEEP TEST over every bank in
// Data/Sounds/Engines (*_grains.json): swept from idle to the top and back, the loudness never jumps and no cycle is
// stretched more than 10 % between the bank's idle and top (where it is, the recording has a gap to fill).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "simtest.h"
#include "TruckSound/Granular.h"
#include "Vehicle/SimJson.h"

using namespace DeadIronSim;

namespace
{
constexpr int Rate = 48000;

// A made-up four-cylinder: every cycle four sharp firing pulses (a decaying burst), at revs from 600 to 3200 in 2 % steps,
// a few cycles at each, louder with the revs.
GrainBank Made()
{
	GrainBank B;
	B.Rate = Rate, B.Cylinders = 4, B.Xfade = 96, B.IdleRpm = 600, B.TopRpm = 3200;
	std::vector<float> Pcm;
	auto Cycle = [&](double Rpm, bool Pull) {
		const uint32_t Len = uint32_t(std::lround(120.0 * Rate / Rpm));
		GrainBank::Grain G;
		G.Start = uint32_t(Pcm.size()), G.Len = Len, G.Rpm = float(Rpm);
		const double Amp = 0.2 * std::pow(Rpm / 600, 0.5) * (Pull ? 1.0 : 0.7);
		for (uint32_t i = 0; i < Len + B.Xfade; i++)
		{
			const double Ph = std::fmod(double(i) / Len * 4, 1.0) * Len / 4 / Rate;   // s since this firing
			Pcm.push_back(float(Amp * std::exp(-Ph * 300) * std::sin(Ph * 2 * 3.14159265 * 180)));
		}
		(Pull ? B.Pull : B.Coast).push_back(G);
	};
	for (double R = 600; R <= 3200; R *= 1.02)
		for (int k = 0; k < 3; k++) Cycle(R * (1 + 0.003 * k), true), Cycle(R * (1 + 0.003 * k), false);
	B.Pcm = Pcm;
	auto ByRpm = [](const GrainBank::Grain& a, const GrainBank::Grain& b) { return a.Rpm < b.Rpm; };
	std::sort(B.Pull.begin(), B.Pull.end(), ByRpm);
	std::sort(B.Coast.begin(), B.Coast.end(), ByRpm);
	return B;
}

double Rms(const float* X, int N)
{
	double S = 0;
	for (int i = 0; i < N; i++) S += double(X[i]) * X[i];
	return std::sqrt(S / std::max(1, N));
}

// The firing rate heard in a stretch (Hz): the envelope's autocorrelation peak between 15 and 250 Hz.
double FiringHz(const float* X, int N)
{
	const int K = 48;   // (1 kHz envelope)
	std::vector<double> E;
	for (int i = 0; i + K <= N; i += K)
	{
		double S = 0;
		for (int j = 0; j < K; j++) S += std::fabs(X[i + j]);
		E.push_back(S / K);
	}
	double M = 0;
	for (double v : E) M += v / E.size();
	for (double& v : E) v -= M;
	// (The shortest lag that is nearly as strong as the strongest: a periodic signal repeats at every multiple too.)
	std::vector<double> Ac;
	double Top = 0;
	for (int Lag = 0; Lag <= 66 && Lag < int(E.size()) / 2; Lag++)
	{
		double S = 0;
		for (size_t i = 0; i + Lag < E.size(); i++) S += E[i] * E[i + Lag];
		Ac.push_back(S / (E.size() - Lag));
		if (Lag >= 4) Top = std::max(Top, Ac.back());
	}
	for (int Lag = 4; Lag + 1 < int(Ac.size()); Lag++)
		if (Ac[size_t(Lag)] >= 0.6 * Top && Ac[size_t(Lag)] >= Ac[size_t(Lag - 1)] && Ac[size_t(Lag)] >= Ac[size_t(Lag + 1)])
		{
			// (Between the samples: the parabola through the peak.)
			const double a = Ac[size_t(Lag - 1)], b = Ac[size_t(Lag)], c = Ac[size_t(Lag + 1)];
			const double d = a - 2 * b + c != 0 ? 0.5 * (a - c) / (a - 2 * b + c) : 0;
			return 1000.0 / (Lag + d);
		}
	return 0;
}

struct Sweep
{
	double WorstJumpDb = 0, WorstStretch = 1, WorstAt = 0;
	double WorstPitchErr = 0, JumpAt = 0, PitchAt = 0;
};

// From Lo to Hi and back over Seconds, the load following (pulling up, coasting down). Loudness judged in 50 ms windows
// against the window before (allowing for the bank's own rise with the revs); stretch between Idle and Top.
Sweep Run(const GrainBank& B, double Lo, double Hi, double Seconds, double Idle, double Top, bool Pitch)
{
	GranularEngine G;
	G.SetBank(&B, 7);
	const int Win = Rate / 5;   // (a fifth of a second: a whole cycle even at 600 rpm, so the loudness is the cycle's, not where in it)
	std::vector<float> Buf(static_cast<size_t>(Win));
	Sweep Out;
	double Last = -1e9;
	const int Windows = int(Seconds * 5);
	for (int w = 0; w < Windows; w++)
	{
		const double U = double(w) / (Windows - 1);
		const double Up = U < 0.5 ? U * 2 : (1 - U) * 2;
		const double R = Lo * std::pow(Hi / Lo, Up);
		G.Set(R, U < 0.5 ? 1.0 : 0.0);
		// (In blocks of a 480th of a second, as an audio thread renders: the revs eased across the window.)
		for (int b = 0; b < 10; b++) G.Render(Buf.data() + b * Win / 10, Win / 10, Rate);
		const double L = 20 * std::log10(Rms(Buf.data(), Win) + 1e-9);
		if (Last > -200 && w != Windows / 2 && w != Windows / 2 + 1 && std::fabs(L - Last) > Out.WorstJumpDb)
			Out.WorstJumpDb = std::fabs(L - Last), Out.JumpAt = R;
		Last = L;
		if (R >= Idle * 0.999 && R <= Top * 1.001)
		{
			const double S = std::max(G.Stretch(), 1 / G.Stretch());
			if (S > Out.WorstStretch) Out.WorstStretch = S, Out.WorstAt = R;
		}
		if (Pitch && R * B.Cylinders / 120 >= 30)
		{
			const double Hz = FiringHz(Buf.data(), Win), Want = R * B.Cylinders / 120;
			if (std::fabs(Hz / Want - 1) > Out.WorstPitchErr) Out.WorstPitchErr = std::fabs(Hz / Want - 1), Out.PitchAt = R;
		}
	}
	return Out;
}
} // namespace

// Her level held steady at some revs (pulling): dB RMS over 2 s, after 0.5 s to settle.
double HeldDb(const GrainBank& B, double Rpm)
{
	GranularEngine G;
	G.SetBank(&B, 3);
	G.Set(Rpm, 1);
	std::vector<float> Buf(48000 / 2);
	G.Render(Buf.data(), int(Buf.size()), 48000);
	double Sum = 0;
	size_t N = 0;
	for (int k = 0; k < 4; k++)
	{
		G.Render(Buf.data(), int(Buf.size()), 48000);
		for (float V : Buf) Sum += double(V) * V, N++;
	}
	return 10 * std::log10(Sum / std::max<size_t>(1, N) + 1e-12);
}

// (14 Dec 2026, the person on the first banks: "complexly incoherent, has different rates, tones and amplitude".) How fast
// a sound changes: in 50 ms windows, the 95th percentile of the step in level (dB) and in brightness (its zero-crossing
// rate, in octaves) from one window to the next. A take bank's sweep is held to its own recording's.
struct Change
{
	double LevelDb = 0, ToneOct = 0;
};
Change Steps(const float* X, size_t N)
{
	const size_t W = Rate / 20;
	std::vector<double> L, Z;
	for (size_t a = 0; a + W <= N; a += W)
	{
		double E = 0;
		int Zc = 0;
		for (size_t i = a; i < a + W; i++)
		{
			E += double(X[i]) * X[i];
			if (i > a && (X[i] >= 0) != (X[i - 1] >= 0)) Zc++;
		}
		L.push_back(10 * std::log10(E / W + 1e-12));
		Z.push_back(std::log2(Zc + 1.0));
	}
	const double Top = L.empty() ? 0 : *std::max_element(L.begin(), L.end());
	std::vector<double> DL, DZ;
	for (size_t i = 1; i < L.size(); i++)
		if (L[i] > Top - 40 && L[i - 1] > Top - 40) DL.push_back(std::fabs(L[i] - L[i - 1])), DZ.push_back(std::fabs(Z[i] - Z[i - 1]));
	auto P95 = [](std::vector<double> V) {
		if (V.empty()) return 0.0;
		std::sort(V.begin(), V.end());
		return V[size_t(0.95 * (V.size() - 1))];
	};
	return {P95(DL), P95(DZ)};
}

// The preview's sweep (Tools/sound/granular_preview): idle, up pulling, top, down coasting, idle.
std::vector<float> SweepSound(const GrainBank& B, double Idle, double Top)
{
	GranularEngine G;
	G.SetBank(&B, 7);
	struct Leg { double S, To, Load; } Legs[] = {{3, Idle, 0.1}, {6, Top, 1.0}, {2, Top, 0.9}, {5, Idle, 0.0}, {3, Idle, 0.1}};
	std::vector<float> Out, Buf(480);
	double R = Idle;
	for (const Leg& L : Legs)
	{
		const int N = int(L.S * Rate / 480);
		const double From = R;
		for (int k = 0; k < N; k++)
		{
			R = From * std::pow(L.To / From, (k + 1.0) / N);
			G.Set(R, L.Load);
			G.Render(Buf.data(), 480, Rate);
			Out.insert(Out.end(), Buf.begin(), Buf.end());
		}
	}
	return Out;
}

int main()
{
	SIMTEST_SECTION("A bank of real cycles played at any revs: the firing heard follows the revs asked");
	{
		const GrainBank B = Made();
		SIMTEST_CHECK(B.Valid() && B.Lowest() < 601 && B.Highest() > 3100, "the made bank covers 600 to 3,200 rpm");
		GranularEngine G;
		G.SetBank(&B, 3);
		std::vector<float> Buf(Rate);
		for (double R : {650.0, 1200.0, 2400.0, 3100.0})
		{
			G.Set(R, 1);
			G.Render(Buf.data(), Rate, Rate);
			const double Hz = FiringHz(Buf.data() + Rate / 4, Rate / 2), Want = R * 4 / 120;
			std::printf("    %.0f rpm: firing heard %.1f Hz (want %.1f), stretch %.3f\n", R, Hz, Want, G.Stretch());
			SIMTEST_CHECK(std::fabs(Hz / Want - 1) < 0.06, "the firing heard is the revs asked");
			SIMTEST_CHECK(std::fabs(G.Stretch() - 1) < 0.03, "and each cycle is played within 3 % of its own speed");
		}
		const uint64_t Before = G.GrainsPlayed();
		G.Set(1200, 1);
		G.Render(Buf.data(), Rate, Rate);
		SIMTEST_CHECK(G.GrainsPlayed() - Before >= 9, "a second at 1,200 rpm is ten real cycles (two turns each), not one looped");
		G.Set(1200, 0);
		G.Render(Buf.data(), Rate / 2, Rate);
		const double Coast = Rms(Buf.data() + Rate / 8, Rate / 4);
		G.Set(1200, 1);
		G.Render(Buf.data(), Rate / 2, Rate);
		SIMTEST_CHECK(Rms(Buf.data() + Rate / 8, Rate / 4) > Coast * 1.2, "pulling sounds harder than coasting");
	}

	SIMTEST_SECTION("The sweep test on the made bank: no jumps, no stretching, the pitch right all the way");
	{
		const GrainBank B = Made();
		const Sweep S = Run(B, 600, 3200, 20, 600, 3200, true);
		std::printf("    worst loudness step %.2f dB at %.0f rpm, worst stretch %.3f at %.0f rpm, worst firing error %.1f %% at %.0f rpm\n", S.WorstJumpDb, S.JumpAt, S.WorstStretch, S.WorstAt,
					S.WorstPitchErr * 100, S.PitchAt);
		SIMTEST_CHECK(S.WorstJumpDb < 3.0, "no loudness jump over 3 dB from one fifth of a second to the next");
		SIMTEST_CHECK(S.WorstStretch < 1.10, "no cycle stretched more than 10 %");
		SIMTEST_CHECK(S.WorstPitchErr < 0.08, "the firing follows the revs within 8 %");
		const Sweep Over = Run(B, 600, 6000, 6, 600, 6000, false);
		SIMTEST_CHECK(Over.WorstStretch > 1.10, "past the bank's top the test sees the stretch (a gap to record)");
	}

	SIMTEST_SECTION("Every bank in Data/Sounds/Engines: reads, and passes the sweep between its idle and top");
	{
		int N = 0;
		const std::filesystem::path Dir("Data/Sounds/Engines");
		if (std::filesystem::exists(Dir))
			for (const auto& E : std::filesystem::directory_iterator(Dir))
			{
				const std::string P = E.path().string();
				if (P.size() < 12 || P.substr(P.size() - 12) != "_grains.json") continue;
				const std::string Wav = P.substr(0, P.size() - 5) + ".wav";
				GrainBank B;
				std::string Err;
				const bool Ok = LoadGrainBank(P, Wav, B, &Err);
				SIMTEST_CHECK(Ok, (P + " loads " + Err).c_str());
				if (!Ok) continue;
				N++;
				const double Idle = B.IdleRpm > 0 ? B.IdleRpm : B.Lowest(), Top = B.TopRpm > 0 ? B.TopRpm : B.Highest();
				const Sweep S = Run(B, std::min(Idle, B.Lowest()), std::max(Top, B.Highest()), 24, Idle, Top, false);
				std::printf("    %s: %zu pulling + %zu coasting cycles, %.0f-%.0f rpm (plays %.0f-%.0f): worst step %.2f dB, worst stretch %.3f at %.0f rpm\n",
							B.Name.c_str(), B.Pull.size(), B.Coast.size(), B.Lowest(), B.Highest(), Idle, Top, S.WorstJumpDb, S.WorstStretch, S.WorstAt);
				if (B.Take)
				{
					// A take: one recording played forward, so the test is that the sweep never changes faster than the
					// recording itself does (its own gear changes and throttle included), with a little allowance for the
					// rev ramp and the moves within it; stretched at most 30 % to meet the revs.
					const std::vector<float> Sw = SweepSound(B, Idle, Top);
					const Change Own = Steps(B.Pcm.data(), B.Pcm.size()), Heard = Steps(Sw.data(), Sw.size());
					std::printf("      take: changes as heard %.2f dB / %.3f oct a 50 ms step, its recording's own %.2f dB / %.3f oct\n", Heard.LevelDb, Heard.ToneOct, Own.LevelDb, Own.ToneOct);
					SIMTEST_CHECK(Heard.LevelDb <= Own.LevelDb * 1.25 + 0.5, (B.Name + ": its level never jumps more than its own recording's does").c_str());
					SIMTEST_CHECK(Heard.ToneOct <= Own.ToneOct * 1.25 + 0.02, (B.Name + ": its tone never jumps more than its own recording's does").c_str());
					SIMTEST_CHECK(S.WorstStretch < 1.31, (B.Name + ": no cycle stretched more than 30 % between its idle and top").c_str());
				}
				else
				{
					SIMTEST_CHECK(S.WorstJumpDb < 4.5, (B.Name + ": no loudness jump over 4.5 dB (a real recording's own unevenness allowed for)").c_str());
					SIMTEST_CHECK(S.WorstStretch < 1.10, (B.Name + ": no cycle stretched more than 10 % between its idle and top").c_str());
				}
				// (The person's rule, 11 Dec 2026: higher revs are louder. 14 Dec: the first banks came out level, unheard
				// by this test.)
				const double Rise = HeldDb(B, Top) - HeldDb(B, Idle);
				std::printf("      held at its top %.1f dB louder than at idle\n", Rise);
				SIMTEST_CHECK(Rise >= 6, (B.Name + ": louder at the top of the revs than at idle (6 dB or more)").c_str());
			}
		std::printf("    %d bank(s)\n", N);
	}
	return SimTest::Finish("granular_test");
}
