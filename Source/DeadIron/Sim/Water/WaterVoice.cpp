// The water's sounds (WaterVoice.h): Dead Iron's natureProcessor.js burn and truckAudio.ts water, in C++.
#include "Sim/Water/WaterVoice.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
namespace
{
constexpr double Pi = 3.14159265358979323846;

// A sine, looked up (the bubbles are many): 1024 steps a turn, as Dead Iron's.
struct FSineTable
{
	float V[1025];
	FSineTable()
	{
		for (int i = 0; i <= 1024; i++) V[i] = (float)std::sin(2.0 * Pi * i / 1024.0);
	}
};
const FSineTable& Sine()
{
	static const FSineTable T;
	return T;
}
} // namespace

double FVoiceNoise::Rnd()
{
	uint32_t X = Seed;
	X ^= X << 13;
	X ^= X >> 17;
	X ^= X << 5;
	Seed = X;
	return X / 4294967296.0;
}

double FVoiceNoise::Pink()
{
	const double W = White();
	P0 = 0.99765 * P0 + W * 0.099046;
	P1 = 0.963 * P1 + W * 0.2965164;
	P2 = 0.57 * P2 + W * 1.0526913;
	return (P0 + P1 + P2 + W * 0.1848) * 0.22;
}

void FBiquad::LowPass(double Hz, double Q, double Rate)
{
	const double W0 = 2.0 * Pi * std::clamp(Hz, 10.0, Rate * 0.45) / Rate, C = std::cos(W0), Al = std::sin(W0) / (2.0 * std::max(Q, 0.05));
	const double A0 = 1.0 + Al;
	B0 = (1.0 - C) / 2.0 / A0;
	B1 = (1.0 - C) / A0;
	B2 = B0;
	A1 = -2.0 * C / A0;
	A2 = (1.0 - Al) / A0;
}

void FBiquad::BandPass(double Hz, double Q, double Rate)
{
	const double W0 = 2.0 * Pi * std::clamp(Hz, 10.0, Rate * 0.45) / Rate, C = std::cos(W0), Al = std::sin(W0) / (2.0 * std::max(Q, 0.05));
	const double A0 = 1.0 + Al;
	B0 = Al / A0;
	B1 = 0.0;
	B2 = -Al / A0;
	A1 = -2.0 * C / A0;
	A2 = (1.0 - Al) / A0;
}

double FBiquad::Run(double X)
{
	const double Y = B0 * X + B1 * X1 + B2 * X2 - A1 * Y1 - A2 * Y2;
	X2 = X1;
	X1 = X;
	Y2 = Y1;
	Y1 = Y;
	return Y;
}

// ---------------------------------------------------------------- the burn

FBurnVoice::FBurnVoice(double InRate, uint32_t Seed) : Rate(InRate)
{
	Noise.Seed = Seed ? Seed : 1u;
	Sine();
}

void FBurnVoice::Set(bool bInOn, double InSwift, double InSpate, double InFar)
{
	bOn = bInOn;
	Swift = std::clamp(InSwift, 0.0, 1.0);
	Spate = std::clamp(InSpate, 0.0, 1.0);
	Far = std::clamp(InFar, 0.0, 1.0);
}

void FBurnVoice::NewBubble(double Lo, double Hi, double Amp)
{
	for (FBubble& B : Bubbles)
		if (B.A < 0.0015)
		{
			const double Hz = Lo * std::pow(Hi / Lo, (Noise.Rnd() + Noise.Rnd()) * 0.5);
			B.A = Amp * (0.15 + 0.85 * std::pow(Noise.Rnd(), 3.0)) * std::pow(600.0 / Hz, 0.3);
			B.Ph = 0;
			B.W = Hz * 1024.0 / Rate;
			const double Tau = 0.005 + 6.5 / Hz;
			// (A good third rise as they die, by a fifth to a whole octave: the bubble coming up.)
			B.Up = Noise.Rnd() < 0.38 ? std::pow(1.2 + 0.8 * Noise.Rnd(), 1.0 / (4.0 * Tau * Rate)) : 1.0;
			B.D = std::exp(-1.0 / (Tau * Rate));
			return;
		}
}

double FBurnVoice::Ring()
{
	const float* S = Sine().V;
	double Y = 0;
	for (FBubble& B : Bubbles)
	{
		if (B.A < 0.0004) continue;
		Y += B.A * S[(int)B.Ph & 1023];
		B.Ph += B.W;
		if (B.Ph >= 1024.0) B.Ph -= 1024.0;
		B.W *= B.Up;
		B.A *= B.D;
	}
	return Y;
}

namespace
{
// The recordings' levels: each loop (levelled to -14 dBFS rms) or plunge (-20 dBFS while it sounds) times its
// level here is as loud as the computed voice was (SimTest water_voice_test, "Recorded water").
namespace RecW
{
constexpr double Burn = 1.2, Wash = 1.93, Plunge = 0.272;
}
double LoopAt(const std::vector<float>& S, double& Pos, double Step)
{
	const size_t N = S.size();
	if (N < 2) return 0;
	const size_t I = size_t(Pos);
	const double A = Pos - double(I);
	const double Y = S[I % N] * (1 - A) + S[(I + 1) % N] * A;
	Pos += Step;
	if (Pos >= double(N)) Pos -= double(N);
	return Y;
}
} // namespace

void FBurnVoice::Render(float* Out, int N)
{
	if (!bOn)
	{
		std::fill(Out, Out + N, 0.f);
		return;
	}
	if (Rec && Rec->AnyBurn())
	{
		// The recordings: babbling and in spate crossfaded (the swifter and the bigger, the more of the spate),
		// duller and quieter from far off.
		const double Big = std::clamp(0.75 * Spate + 0.25 * Swift, 0.0, 1.0);
		const double Amp = RecW::Burn * (0.7 + 0.3 * Swift + 0.6 * Spate) * (1.0 - 0.1 * Far);
		const double K = 1.0 - std::exp(-2.0 * Pi * (9000.0 / (1.0 + 2.0 * Far)) / Rate);
		const double Step = Rec->Rate / Rate;
		const size_t Len = std::min(Rec->BurnCalm.size(), Rec->BurnSpate.size());
		for (int i = 0; i < N; i++)
		{
			double P = RPos;
			const double A = LoopAt(Rec->BurnCalm, P, Step);
			P = RPos;
			const double B = LoopAt(Rec->BurnSpate, P, Step);
			RPos = P >= double(Len) ? P - double(Len) : P;
			const double X = Amp * (A * std::sqrt(1 - Big) + B * std::sqrt(Big));
			RLp += (X - RLp) * K;
			RLp2 += (RLp - RLp2) * K;
			Out[i] = (float)RLp2;
		}
		return;
	}
	const double Near = 1.0 - 0.75 * Far;
	const double PerS = (26.0 + 150.0 * Swift + 110.0 * Spate) / Rate;
	const double Lo = 430.0 / (1.0 + 1.3 * Spate), Hi = 4300.0 / (1.0 + 0.7 * Spate);
	const double BAmp = 0.12 * Near * (1.0 + 0.6 * Spate);
	const double Wash = 0.05 + 0.1 * Swift + 0.1 * Far + 0.12 * Spate;
	const double Wf = 2.0 * std::sin(Pi * (1250.0 / (1.0 + 0.8 * Spate) / (1.0 + 0.6 * Far)) / Rate);
	const double RoarK = 1.0 - std::exp(-2.0 * Pi * 190.0 / Rate);
	for (int i = 0; i < N; i++)
	{
		if (Noise.Rnd() < PerS) NewBubble(Lo, Hi, BAmp);
		double Y = Ring();
		const double P = Noise.Pink();
		// The wash of them all: the bed's noise through a band (a state variable filter, as Dead Iron's).
		BedL += Wf * BedB;
		const double Hp = P * Wash - BedL - 1.6 * BedB;
		BedB += Wf * Hp;
		Y += BedB;
		Roar += (P * Spate * 0.3 - Roar) * RoarK;
		Y += Roar;
		Out[i] = (float)(Y * 3.0);
	}
}

// ---------------------------------------------------------------- the wash and the plunge

FWashVoice::FWashVoice(double InRate, uint32_t Seed) : Rate(InRate)
{
	Noise.Seed = Seed ? Seed : 1u;
	Band.BandPass(Hz, 0.6, Rate);
}

void FWashVoice::Set(double Swash, double Level)
{
	const double W = std::min(1.0, std::max(0.0, Swash) * 1.2);
	WantGain = Level * W;
	WantHz = 600.0 + 900.0 * W;
}

void FWashVoice::Plunge(double Mag, double Level)
{
	Mag = std::clamp(Mag, 0.0, 1.0);
	if (Mag <= 0.0) return;
	if (Rec && !Rec->Plunges.empty())
	{
		// A recorded plunge: one of the takes, at the computed thump's level; the quieter (or finished) slot.
		FTake* Slot = &Takes[0];
		for (FTake& Tk : Takes)
			if (!Tk.S || Tk.Level < Slot->Level) Slot = &Tk;
		Slot->S = &Rec->Plunges[size_t(Noise.Rnd() * Rec->Plunges.size()) % Rec->Plunges.size()];
		Slot->Pos = 0;
		Slot->Level = RecW::Plunge * Level * Mag;
		return;
	}
	struct FPart
	{
		bool bLow;
		double Hz, Level, Dur;
	};
	const FPart Parts[2] = {{true, 240.0, Level * Mag, 0.3}, {false, 1500.0, Level * 0.7 * Mag, 0.55}};
	for (const FPart& P : Parts)
	{
		if (P.Level <= 0.001) continue;
		// The quietest (or the oldest) slot.
		FBurst* Slot = &Bursts[0];
		for (FBurst& B : Bursts)
			if (B.Left <= 0 || B.Level < Slot->Level) Slot = &B;
		Slot->F = FBiquad();
		if (P.bLow) Slot->F.LowPass(P.Hz, 0.75, Rate);
		else Slot->F.BandPass(P.Hz, 1.0, Rate);
		Slot->Level = P.Level;
		Slot->Left = (int)(P.Dur * Rate);
		// (Web Audio's exponentialRampToValueAtTime: to 0.001 over its length.)
		Slot->Fall = std::exp(std::log(0.001 / P.Level) / std::max(1, Slot->Left));
	}
}

bool FWashVoice::Sounding() const
{
	if (Gain > 1e-4 || WantGain > 1e-4) return true;
	for (const FBurst& B : Bursts)
		if (B.Left > 0) return true;
	for (const FTake& Tk : Takes)
		if (Tk.S) return true;
	return false;
}

void FWashVoice::Render(float* Out, int N)
{
	// (The level eases as setTargetAtTime does: 0.06 s; the band's middle 0.1 s.)
	const double EaseGain = 1.0 - std::exp(-1.0 / (0.06 * Rate));
	const double EaseHz = 1.0 - std::exp(-1.0 / (0.1 * Rate));
	for (int i = 0; i < N; i++)
	{
		Gain += (WantGain - Gain) * EaseGain;
		Hz += (WantHz - Hz) * EaseHz;
		if (--Retune <= 0)
		{
			// (Retuned every 64 samples, keeping the filter's state: the slosh moves smoothly.)
			const double X1 = Band.X1, X2 = Band.X2, Y1 = Band.Y1, Y2 = Band.Y2;
			Band.BandPass(Hz, 0.6, Rate);
			Band.X1 = X1, Band.X2 = X2, Band.Y1 = Y1, Band.Y2 = Y2;
			Retune = 64;
		}
		T += 1.0 / Rate;
		const double Slosh = 0.75 + 0.25 * std::sin(T * 9.1) * std::sin(T * 3.7);
		double Y = 0.0;
		const double W = Noise.White();
		if (Rec && !Rec->Wash.empty())
		{
			// The recorded wash, a little faster the harder she goes, sloshing as the computed one.
			if (Gain > 1e-5) Y += LoopAt(Rec->Wash, WPos, Rec->Rate / Rate * (0.85 + 0.3 * std::min(1.0, (Hz - 600.0) / 900.0))) * Gain * Slosh * RecW::Wash;
		}
		else if (Gain > 1e-5) Y += Band.Run(W) * Gain * Slosh;
		else Band.Run(W);
		for (FTake& Tk : Takes)
		{
			if (!Tk.S) continue;
			const size_t I = size_t(Tk.Pos);
			if (I + 1 >= Tk.S->size())
			{
				Tk.S = nullptr;
				Tk.Level = 0;
				continue;
			}
			const double F = Tk.Pos - double(I);
			Y += Tk.Level * ((*Tk.S)[I] * (1 - F) + (*Tk.S)[I + 1] * F);
			Tk.Pos += (Rec ? Rec->Rate : Rate) / Rate;
		}
		for (FBurst& B : Bursts)
		{
			if (B.Left <= 0) continue;
			Y += B.F.Run(Noise.White()) * B.Level;
			B.Level *= B.Fall;
			--B.Left;
		}
		Out[i] = (float)Y;
	}
	if (T > 3600.0) T -= 3600.0 * std::floor(T / 3600.0);
}
} // namespace DeadIronSim
