// THE ENGINE VOICE (15 Dec 2026, after the 0.17.0 playtest): every kind's whole engine sound made live from the engine
// model's numbers (Sim/TruckSound/EngineVoice, Data/Sounds/Engines/voice from Tools/sound/make_voice.py), from the
// person's recordings or from Engine Simulator's.
//
// The person's three complaints, each a check here:
//  1. "blended into the user input": the starter turns only while cranking (silent within 50 ms of letting go), nothing
//     sounds while she is off, and what she does follows the revs she is given.
//  2. "every start is the same": two trucks of a kind sound different, and two starts of one truck differ.
//  3. "match the rev counter ... rev very high ... not enough bass": the firing rhythm heard is rpm x cylinders / 120
//     (its line in the loudness's rhythm standing 12 dB clear of the rest) at idle and at twice idle; louder at the top than at idle (>= 6 dB, the standing rule); the bass
//     band (under 150 Hz) never more than 15 dB under the whole at idle.
//
//   engine_voice_test                 the checks
//   engine_voice_test --render DIR    also writes previews: DIR/<kind>_<recorded|simulated>.wav
#include "simtest.h"

#include "TruckSound/EngineVoice.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace DeadIronSim;

namespace
{
constexpr int Rate = 48000;
constexpr double Pi = 3.14159265358979323846;
const char* Kinds[] = {"scout", "gunner", "wayfarer", "ranger", "carrier", "surveyor", "drover", "colossus"};

struct Script
{
	EngineVoice& V;
	std::vector<float> Out;
	VoiceInput In;
	void Run(double Secs)
	{
		const int Block = 256;
		std::vector<float> B(Block);
		for (int N = int(Secs * Rate); N > 0; N -= Block)
		{
			V.Set(In);
			V.Render(B.data(), std::min(N, Block), Rate);
			Out.insert(Out.end(), B.begin(), B.begin() + std::min(N, Block));
		}
	}
	// Revs moved toward To over Secs (as a flywheel would), Throttle and Load held.
	void Ramp(double To, double Secs)
	{
		const double From = In.Rpm;
		for (int I = 1; I <= 20; ++I)
		{
			In.Rpm = From + (To - From) * I / 20.0;
			Run(Secs / 20);
		}
	}
};

double Rms(const std::vector<float>& X, size_t A, size_t B)
{
	double S = 0;
	B = std::min(B, X.size());
	for (size_t I = A; I < B; ++I) S += double(X[I]) * X[I];
	return std::sqrt(S / std::max<size_t>(1, B - A));
}
double Db(double X) { return 20 * std::log10(X + 1e-9); }

// How far the firing rate's line stands over the rest of the loudness's rhythm between half and twice it (dB): the
// firing heard is the revs' when its line stands well clear (a DFT of the loudness at each rate, 0.5 Hz apart).
double LineDb(const std::vector<float>& X, size_t A, size_t B, double Hz0)
{
	// (the loudness of what is over 150 Hz: the bass's own waves would ripple the loudness at twice their note)
	std::vector<double> E;
	double Lp = 0, H1 = 0, H2 = 0;
	const double K = 1 - std::exp(-2 * Pi * 300 / Rate), Kh = 1 - std::exp(-2 * Pi * 150 / Rate);
	for (size_t I = A; I < B; ++I)
	{
		H1 += (X[I] - H1) * Kh;
		const double Y1 = X[I] - H1;
		H2 += (Y1 - H2) * Kh;
		Lp += (std::fabs(Y1 - H2) - Lp) * K;
		if ((I - A) % 8 == 0) E.push_back(Lp);
	}
	double M = 0;
	for (double V : E) M += V;
	M /= std::max<size_t>(1, E.size());
	const double R = Rate / 8.0;
	auto At = [&](double Hz) {
		double Re = 0, Im = 0;
		for (size_t I = 0; I < E.size(); ++I)
		{
			const double W = 0.5 - 0.5 * std::cos(2 * Pi * double(I) / double(E.size()));
			Re += (E[I] - M) * W * std::cos(2 * Pi * Hz * double(I) / R), Im += (E[I] - M) * W * std::sin(2 * Pi * Hz * double(I) / R);
		}
		return std::sqrt(Re * Re + Im * Im);
	};
	double Line = 0;
	for (double D = -0.02; D <= 0.02; D += 0.005) Line = std::max(Line, At(Hz0 * (1 + D)));
	std::vector<double> Rest;
	for (double Hz = 0.5 * Hz0; Hz <= 2 * Hz0; Hz += 0.5)
		if (std::fabs(Hz - Hz0) > 0.06 * Hz0) Rest.push_back(At(Hz));
	std::sort(Rest.begin(), Rest.end());
	return 20 * std::log10((Line + 1e-12) / (Rest[Rest.size() / 2] + 1e-12));
}

double LowShare(const std::vector<float>& X, size_t A, size_t B)
{
	double Lp1 = 0, Lp2 = 0, SL = 0, SA = 0;
	const double K = 1 - std::exp(-2 * Pi * 150 / Rate);
	for (size_t I = A; I < B; ++I)
	{
		Lp1 += (X[I] - Lp1) * K;
		Lp2 += (Lp1 - Lp2) * K;
		SL += Lp2 * Lp2, SA += double(X[I]) * X[I];
	}
	return 10 * std::log10((SL + 1e-12) / (SA + 1e-12));
}

void WriteWav(const std::string& Path, const std::vector<float>& X)
{
	FILE* F = std::fopen(Path.c_str(), "wb");
	if (!F) return;
	const uint32_t Data = uint32_t(X.size() * 2), Riff = 36 + Data, Fmt = 16, ByteRate = Rate * 2;
	const uint16_t Pcm = 1, Ch = 1, Align = 2, Bits = 16;
	const uint32_t R = Rate;
	std::fwrite("RIFF", 1, 4, F), std::fwrite(&Riff, 4, 1, F), std::fwrite("WAVEfmt ", 1, 8, F), std::fwrite(&Fmt, 4, 1, F);
	std::fwrite(&Pcm, 2, 1, F), std::fwrite(&Ch, 2, 1, F), std::fwrite(&R, 4, 1, F), std::fwrite(&ByteRate, 4, 1, F);
	std::fwrite(&Align, 2, 1, F), std::fwrite(&Bits, 2, 1, F), std::fwrite("data", 1, 4, F), std::fwrite(&Data, 4, 1, F);
	for (float V : X)
	{
		const int16_t S = int16_t(std::clamp(V, -1.f, 1.f) * 32767);
		std::fwrite(&S, 2, 1, F);
	}
	std::fclose(F);
}

// A drive: off, a cold crank, catch, idle, a free rev to the top and back, a pull away under load, shut off.
std::vector<float> Drive(const VoiceLibrary& Lib, const VoiceKind& K, const char* Kind, uint32_t Seed, EVoiceSource Src)
{
	EngineVoice V;
	V.Setup(Lib, Kind, Seed, Src);
	Script S{V, {}, {}};
	S.In.CoolantC = 12;
	S.Run(0.3);
	S.In.Cranking = true, S.In.CrankRpm = 160, S.In.Rpm = 160;
	S.Run(1.4);
	S.In.Cranking = false, S.In.Running = true, S.In.CrankRpm = 0;
	S.Ramp(K.IdleRpm * 1.15, 0.4);
	S.Ramp(K.IdleRpm, 1.6);
	S.Run(1.0);
	S.In.Throttle = 1, S.In.Load = 0.2;
	S.Ramp(K.MaxRpm, 2.2);
	S.Run(0.8);
	S.In.Throttle = 0, S.In.Load = 0;
	S.Ramp(K.IdleRpm, 2.0);
	S.Run(0.8);
	S.In.Throttle = 0.8, S.In.Load = 0.9;
	S.Ramp(K.IdleRpm * 1.4, 0.8);
	S.Ramp(K.MaxRpm * 0.7, 3.0);
	S.In.Throttle = 0, S.In.Load = 0.1;
	S.Ramp(K.IdleRpm, 1.5);
	S.Run(0.6);
	S.In.Running = false;
	S.Ramp(0, 1.0);
	S.Run(0.4);
	return S.Out;
}
} // namespace

int main(int Argc, char** Argv)
{
	std::string RenderDir;
	for (int I = 1; I + 1 < Argc; ++I)
		if (!std::strcmp(Argv[I], "--render")) RenderDir = Argv[I + 1];

	VoiceLibrary Lib;
	std::string Err;
	SIMTEST_SECTION("The voice's sounds are all there");
	SIMTEST_CHECK(Lib.Load("Data/Sounds/Engines/voice", &Err), ("voice.json reads: " + Err).c_str());

	for (const char* Kind : Kinds)
	{
		const VoiceKind* K = Lib.Kind(Kind);
		SIMTEST_CHECK(K != nullptr, (std::string(Kind) + ": in voice.json").c_str());
		if (!K) continue;
		for (EVoiceSource Src : {EVoiceSource::Recorded, EVoiceSource::Simulated})
		{
			const std::string Name = std::string(Kind) + (Src == EVoiceSource::Recorded ? " (recorded)" : " (simulated)");
			SIMTEST_SECTION(Name.c_str());
			EngineVoice V;
			SIMTEST_CHECK(V.Setup(Lib, Kind, 7, Src), (Name + ": sets up").c_str());
			SIMTEST_CHECK(Lib.Set(Src == EVoiceSource::Recorded ? K->Recorded : K->Simulated) != nullptr, (Name + ": its set loads").c_str());

			// 1. Off is silent; the starter only while cranking.
			Script S{V, {}, {}};
			S.Run(0.5);
			SIMTEST_CHECK(Rms(S.Out, 0, S.Out.size()) < 1e-6, (Name + ": silent while she is off").c_str());
			S.In.Cranking = true, S.In.CrankRpm = 165, S.In.Rpm = 165;
			const size_t C0 = S.Out.size();
			S.Run(0.8);
			SIMTEST_CHECK(Db(Rms(S.Out, C0 + Rate / 5, S.Out.size())) > -45, (Name + ": the starter is heard while cranking").c_str());
			S.In.Cranking = false, S.In.CrankRpm = 0, S.In.Rpm = 0;
			const size_t L0 = S.Out.size();
			S.Run(0.4);
			SIMTEST_CHECK(Db(Rms(S.Out, L0 + Rate / 20, S.Out.size())) < -70, (Name + ": the key let go, the starter stops at once (no recording plays on)").c_str());
			SIMTEST_CHECK(std::string(V.Phase()) == "off", (Name + ": and she is off").c_str());

			// The catch into the idle: no hole and no jump (the person, 15 Dec: "after the start sequence and the catch the
			// amplitude drops a lot for the idle, this shouldn't be so distinct"): every tenth of a second from the catch on
			// within 7 dB of the idle it settles to.
			S.In.Cranking = true, S.In.CrankRpm = 165, S.In.Rpm = 165;
			S.Run(0.6);
			S.In.Cranking = false, S.In.Running = true, S.In.CoolantC = 80;
			S.In.Rpm = K->IdleRpm;
			const size_t K0 = S.Out.size();
			S.Run(2.5);
			{
				const double Settled = Db(Rms(S.Out, K0 + 2 * Rate, S.Out.size()));
				double Worst = 0;
				for (size_t A = K0; A + Rate / 10 <= K0 + 2 * Rate; A += Rate / 10) Worst = std::max(Worst, std::fabs(Db(Rms(S.Out, A, A + Rate / 10)) - Settled));
				if (Worst >= 7)
					for (size_t A = K0; A + Rate / 10 <= K0 + 2 * Rate; A += Rate / 10) std::printf("%+.0f ", Db(Rms(S.Out, A, A + Rate / 10)) - Settled);
				SIMTEST_CHECK(Worst < 7, (Name + ": from the catch into the idle the level is even (" + std::to_string(Worst) + " dB at most)").c_str());
			}
			const size_t I0 = S.Out.size();
			S.Run(2.0);
			const double IdleDb = Db(Rms(S.Out, I0, S.Out.size()));
			if (Src == EVoiceSource::Recorded)
			{
				const double F0 = K->IdleRpm * K->Cylinders / 120.0;
				const double L = LineDb(S.Out, I0, S.Out.size(), F0);
				SIMTEST_CHECK(L > 12, (Name + ": at idle the firing heard is on the rev counter (its line " + std::to_string(int(L)) + " dB clear at " + std::to_string(int(F0)) + " Hz)").c_str());
				SIMTEST_CHECK(LowShare(S.Out, I0, S.Out.size()) > -15, (Name + ": the bass is there at idle").c_str());
				S.In.Rpm = K->IdleRpm * 2;
				S.Run(1.0);
				const size_t T0 = S.Out.size();
				S.Run(1.5);
				const double L1 = LineDb(S.Out, T0, S.Out.size(), 2 * F0);
				if (std::getenv("DI_VOICE_DUMP")) WriteWav(std::string(std::getenv("DI_VOICE_DUMP")) + "/" + Kind + "_2x.wav", std::vector<float>(S.Out.begin() + long(T0), S.Out.end()));
				SIMTEST_CHECK(L1 > 12, (Name + ": at twice idle too (its line " + std::to_string(int(L1)) + " dB clear at " + std::to_string(int(2 * F0)) + " Hz)").c_str());
			}
			S.In.Throttle = 1, S.In.Load = 1, S.In.Rpm = K->MaxRpm;
			S.Run(1.0);
			const size_t M0 = S.Out.size();
			S.Run(1.0);
			const double TopDb = Db(Rms(S.Out, M0, S.Out.size()));
			SIMTEST_CHECK(TopDb - IdleDb >= 6, (Name + ": louder at the top than at idle (" + std::to_string(TopDb - IdleDb) + " dB)").c_str());
			float Peak = 0;
			for (float X : S.Out) Peak = std::max(Peak, std::fabs(X));
			SIMTEST_CHECK(Peak < 0.999f, (Name + ": never clipped").c_str());
		}

		// 2. Every truck its own, every start its own.
		{
			const std::vector<float> A = Drive(Lib, *K, Kind, 11, EVoiceSource::Recorded);
			const std::vector<float> B = Drive(Lib, *K, Kind, 12, EVoiceSource::Recorded);
			double D = 0, N0 = 0;
			for (size_t I = 0; I < std::min(A.size(), B.size()); ++I) D += (A[I] - B[I]) * (A[I] - B[I]), N0 += A[I] * A[I];
			SIMTEST_CHECK(D / (N0 + 1e-12) > 0.3, (std::string(Kind) + ": two trucks of a kind sound different").c_str());
			EngineVoice V;
			V.Setup(Lib, Kind, 11, EVoiceSource::Recorded);
			Script S{V, {}, {}};
			std::vector<std::vector<float>> Starts;
			for (int Go = 0; Go < 2; ++Go)
			{
				S.Out.clear();
				S.In = {};
				S.In.CoolantC = 15;
				S.Run(0.2);
				S.In.Cranking = true, S.In.CrankRpm = 165, S.In.Rpm = 165;
				S.Run(0.6);
				S.In.Cranking = false, S.In.Running = true, S.In.Rpm = K->IdleRpm;
				S.Run(1.5);
				Starts.push_back(S.Out);
				S.In.Running = false;
				S.Ramp(0, 0.8);
				S.Run(0.3);
			}
			D = 0, N0 = 0;
			for (size_t I = Rate; I < std::min(Starts[0].size(), Starts[1].size()); ++I)
				D += (Starts[0][I] - Starts[1][I]) * (Starts[0][I] - Starts[1][I]), N0 += Starts[0][I] * Starts[0][I];
			SIMTEST_CHECK(D / (N0 + 1e-12) > 0.3, (std::string(Kind) + ": two starts of one truck differ").c_str());
		}

		if (!RenderDir.empty())
			for (EVoiceSource Src : {EVoiceSource::Recorded, EVoiceSource::Simulated})
			{
				// Six trucks of the kind one after another (the person, 15 Dec: variations per engine type): each a cold
				// start, its idle, two blips of the throttle, a short pull and back to idle, with a second's gap.
				std::vector<float> All;
				for (uint32_t Seed = 101; Seed <= 106; ++Seed)
				{
					EngineVoice V;
					V.Setup(Lib, Kind, Seed, Src);
					Script S{V, {}, {}};
					S.In.CoolantC = 15;
					S.Run(0.2);
					S.In.Cranking = true, S.In.CrankRpm = 160, S.In.Rpm = 160;
					S.Run(1.0);
					S.In.Cranking = false, S.In.Running = true;
					S.Ramp(K->IdleRpm * 1.1, 0.3);
					S.Ramp(K->IdleRpm, 1.0);
					S.Run(1.0);
					for (int B = 0; B < 2; ++B)
					{
						S.In.Throttle = 1, S.In.Load = 0.1;
						S.Ramp(K->IdleRpm + 0.45 * (K->MaxRpm - K->IdleRpm), 0.5);
						S.In.Throttle = 0, S.In.Load = 0;
						S.Ramp(K->IdleRpm, 0.9);
					}
					S.In.Throttle = 0.8, S.In.Load = 0.9;
					S.Ramp(K->MaxRpm * 0.6, 1.6);
					S.In.Throttle = 0, S.In.Load = 0.1;
					S.Ramp(K->IdleRpm, 1.0);
					S.Run(0.5);
					All.insert(All.end(), S.Out.begin(), S.Out.end());
					All.insert(All.end(), size_t(Rate), 0.f);
				}
				WriteWav(RenderDir + "/" + Kind + (Src == EVoiceSource::Recorded ? "_recorded_6.wav" : "_simulated_6.wav"), All);
			}
		if (!RenderDir.empty())
			for (EVoiceSource Src : {EVoiceSource::Recorded, EVoiceSource::Simulated})
				WriteWav(RenderDir + "/" + Kind + (Src == EVoiceSource::Recorded ? "_recorded.wav" : "_simulated.wav"),
					Drive(Lib, *K, Kind, 3, Src));
	}

	// Motorbikes: simulated only until the person's own recordings come in, so the recordings setting plays the same
	// simulated voice (not silence). A single's revs reach 12,000.
	for (const char* Kind : {"corvano_mx"})
	{
		const VoiceKind* K = Lib.Kind(Kind);
		SIMTEST_CHECK(K != nullptr, (std::string(Kind) + ": in voice.json").c_str());
		if (!K) continue;
		SIMTEST_CHECK(Lib.Set(K->Simulated) != nullptr, (std::string(Kind) + ": its simulated set loads").c_str());
		for (EVoiceSource Src : {EVoiceSource::Recorded, EVoiceSource::Simulated})
		{
			const std::string Name = std::string(Kind) + (Src == EVoiceSource::Recorded ? " (recordings setting)" : " (simulated)");
			SIMTEST_SECTION(Name.c_str());
			EngineVoice V;
			SIMTEST_CHECK(V.Setup(Lib, Kind, 7, Src), (Name + ": sets up").c_str());
			Script S{V, {}, {}};
			S.Run(0.5);
			SIMTEST_CHECK(Rms(S.Out, 0, S.Out.size()) < 1e-6, (Name + ": silent while it is off").c_str());
			S.In.Cranking = true, S.In.CrankRpm = 900, S.In.Rpm = 900;
			const size_t C0 = S.Out.size();
			S.Run(0.6);
			SIMTEST_CHECK(Db(Rms(S.Out, C0 + Rate / 5, S.Out.size())) > -45, (Name + ": the starter is heard while cranking").c_str());
			S.In.Cranking = false, S.In.Running = true, S.In.CrankRpm = 0, S.In.CoolantC = 60, S.In.Rpm = K->IdleRpm;
			S.Run(2.0);
			const size_t I0 = S.Out.size();
			S.Run(1.5);
			const double IdleDb = Db(Rms(S.Out, I0, S.Out.size()));
			SIMTEST_CHECK(IdleDb > -40, (Name + ": heard at idle (" + std::to_string(IdleDb) + " dB)").c_str());
			S.In.Throttle = 1, S.In.Load = 1;
			S.Ramp(K->MaxRpm, 1.0);
			const size_t M0 = S.Out.size();
			S.Run(1.0);
			const double TopDb = Db(Rms(S.Out, M0, S.Out.size()));
			SIMTEST_CHECK(TopDb - IdleDb >= 6, (Name + ": louder at the top than at idle (" + std::to_string(TopDb - IdleDb) + " dB)").c_str());
			float Peak = 0;
			for (float X : S.Out) Peak = std::max(Peak, std::fabs(X));
			SIMTEST_CHECK(Peak < 0.999f, (Name + ": never clipped").c_str());
		}
		const std::vector<float> A = Drive(Lib, *K, Kind, 11, EVoiceSource::Simulated);
		const std::vector<float> B = Drive(Lib, *K, Kind, 12, EVoiceSource::Simulated);
		double D = 0, N0 = 0;
		for (size_t I = 0; I < std::min(A.size(), B.size()); ++I) D += (A[I] - B[I]) * (A[I] - B[I]), N0 += A[I] * A[I];
		SIMTEST_CHECK(D / (N0 + 1e-12) > 0.3, (std::string(Kind) + ": two bikes of a kind sound different").c_str());
		if (!RenderDir.empty()) WriteWav(RenderDir + "/" + Kind + "_simulated.wav", Drive(Lib, *K, Kind, 3, EVoiceSource::Simulated));
	}
	return SimTest::Finish("engine_voice_test");
}
