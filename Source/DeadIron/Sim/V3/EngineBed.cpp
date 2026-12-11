#include "V3/EngineBed.h"

#include "Vehicle/SimJson.h"

#include <algorithm>
#include <cmath>

namespace DeadIronV3
{
Bed ReadBed(const DeadIronSim::Json& J, std::vector<std::string>* Errors)
{
	Bed B;
	auto Bad = [&](const std::string& Why) {
		if (Errors) Errors->push_back(Why);
		return Bed();
	};
	const DeadIronSim::Json* Loops = J.Get("loops");
	if (!Loops || !Loops->IsArray() || Loops->A.empty()) return Bad("audio.json: no loops");
	for (const DeadIronSim::Json& E : Loops->A)
	{
		BedLoop L;
		L.Name = E.Str("name", "");
		L.Rpm = E.Num("rpm", 0);
		L.Gain = E.Num("gain", 1);
		L.Seconds = E.Num("seconds", 0);
		L.bTwoHeads = E.Bool("two_heads", false);
		if (L.Name.empty()) return Bad("audio.json: a loop has no name");
		if (L.Rpm <= 0) return Bad("audio.json: " + L.Name + " has no rpm");
		if (!B.Loops.empty() && L.Rpm <= B.Loops.back().Rpm) return Bad("audio.json: " + L.Name + " is not faster than the loop before it");
		if (L.bTwoHeads && L.Seconds <= 0) return Bad("audio.json: " + L.Name + " has two heads but no length");
		B.Loops.push_back(L);
	}
	if (const DeadIronSim::Json* Shots = J.Get("shots"))
	{
		B.Catch = Shots->Str("catch", "");
		B.Stop = Shots->Str("stop", "");
		B.Stall = Shots->Str("stall", "");
		B.CatchSeconds = Shots->Num("catch_seconds", 0);
		if (!B.Catch.empty() && B.CatchSeconds <= 0) return Bad("audio.json: the catch has no length");
	}
	B.WanderFrom = J.Num("wander_from", B.WanderFrom);
	B.WanderDepth = std::clamp(J.Num("wander_depth", B.WanderDepth), 0.0, 0.03);
	return B;
}

void Weights(const Bed& B, double Rpm, std::vector<double>& Out)
{
	const size_t N = B.Loops.size();
	Out.assign(N, 0.0);
	if (N == 0) return;
	if (Rpm <= B.Loops[0].Rpm)
	{
		Out[0] = 1;
		return;
	}
	if (Rpm >= B.Loops[N - 1].Rpm)
	{
		Out[N - 1] = 1;
		return;
	}
	size_t I = 0;
	while (Rpm > B.Loops[I + 1].Rpm) ++I;
	const double U = std::log(Rpm / B.Loops[I].Rpm) / std::log(B.Loops[I + 1].Rpm / B.Loops[I].Rpm);
	const double HalfPi = 1.5707963267948966;
	Out[I] = std::cos(U * HalfPi);
	Out[I + 1] = std::sin(U * HalfPi);
}

double CatchShare(const Bed& B, double Elapsed)
{
	if (B.Catch.empty()) return 1;
	return CatchShareOver(B.CatchSeconds, Elapsed);
}

double CatchShareOver(double Seconds, double Elapsed)
{
	if (Seconds <= 0) return 1;
	// Silent through its first half (her first firings are the recording's), then up to full by its end.
	const double From = 0.5 * Seconds;
	const double U = std::clamp((Elapsed - From) / (Seconds - From), 0.0, 1.0);
	return U * U * (3 - 2 * U);
}

double RateOf(const BedLoop& L, double Rpm, double Lo, double Hi)
{
	return L.Rpm > 0 ? std::clamp(Rpm / L.Rpm, Lo, Hi) : 1.0;
}

double Rand::Next()
{
	S ^= S << 13;
	S ^= S >> 17;
	S ^= S << 5;
	return double(S) / 4294967296.0;
}

void HeadMix::Step(const Bed& B, double Dt, Rand& R)
{
	Hold -= Dt;
	if (Hold <= 0)
	{
		// Never all the way to one head: both stay a little in, so neither's seam is ever heard bare.
		Target = 0.15 + 0.7 * R.Next();
		Hold = B.HeadMinS + (B.HeadMaxS - B.HeadMinS) * R.Next();
	}
	X = Target + (X - Target) * std::exp(-Dt / std::max(B.HeadTau, 1e-3));
}

double HeadMix::GainA() const { return std::cos(X * 1.5707963267948966); }
double HeadMix::GainB() const { return std::sin(X * 1.5707963267948966); }

void Wander::Step(const Bed& B, double Rpm, double Dt, Rand& R)
{
	(void)B;
	(void)Rpm;
	Hold -= Dt;
	if (Hold <= 0)
	{
		Target = 2.0 * R.Next() - 1.0;
		Hold = 0.6 + 1.4 * R.Next();
	}
	Now = Target + (Now - Target) * std::exp(-Dt / 0.5);
}

double Wander::Factor(const Bed& B, double Rpm) const
{
	const double In = std::clamp((Rpm - B.WanderFrom) / 200.0, 0.0, 1.0);
	return 1.0 + B.WanderDepth * In * Now;
}
} // namespace DeadIronV3
