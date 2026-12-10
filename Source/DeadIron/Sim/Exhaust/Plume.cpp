#include "Exhaust/Plume.h"

#include <algorithm>
#include <cmath>

namespace DeadIronExhaust
{
namespace PlumeDetail
{
// How fast the air takes a puff's own speed off it (1/s); how hard a hot puff rises (m/s at heat 1) and
// how fast it cools (1/s); how strong the turbulence is (m/s) and its size (m).
constexpr double Drag = 1.7, Rise = 1.1, Cool = 0.6, Stir = 0.35, StirSize = 0.9;

// A smooth, cheap, divergence-ish swirl: three sines at different scales, shifted in time.
inline P3 Swirl(const P3& P, double T, double Seed)
{
	const double s = 1.0 / StirSize;
	const double a = std::sin(P.Y * s * 1.3 + T * 0.9 + Seed) + 0.5 * std::sin(P.Z * s * 2.1 - T * 1.3);
	const double b = std::sin(P.Z * s * 1.1 - T * 0.7 + Seed * 1.7) + 0.5 * std::sin(P.X * s * 2.3 + T * 1.1);
	const double c = std::sin(P.X * s * 0.9 + T * 0.8 + Seed * 0.6) + 0.5 * std::sin(P.Y * s * 1.9 - T * 1.5);
	return {a * Stir, b * Stir, c * Stir * 0.6};
}
} // namespace PlumeDetail

double Puff::OpacityNow() const
{
	const double U = std::clamp(Age / std::max(0.05, Life), 0.0, 1.0);
	return Thick * std::min(1.0, U * 10) * (1 - U) * (1 - U);
}

double Plume::Rand()
{
	// xorshift32: small, quick and the same everywhere.
	Rng ^= Rng << 13;
	Rng ^= Rng >> 17;
	Rng ^= Rng << 5;
	return double(Rng) / 4294967296.0;
}

bool Plume::Cough(const LookSpec& L)
{
	const LookSpec::CoughSpec& C = L.Cough;
	if (bCoughDue || Time - LastCough < C.Every) return false;
	CoughNow = C;
	CoughPale = L.Grey;
	GapLeft = std::max(0.0, C.Gap);
	bCoughDue = true;
	LastCough = Time;
	return true;
}

void Plume::Step(double Dt, const P3& At, const P3& Vel, const P3& Out, const ExhaustLook& L, const P3& Wind, double Scale)
{
	using namespace PlumeDetail;
	if (Dt <= 0) return;
	Dt = std::min(Dt, 0.1);
	Time += Dt;
	// New puffs, as many as are owed (spread along the way the gas came this frame, so they don't bunch).
	const double Rate = L.Rate * std::clamp(Scale, 0.0, 1.0);
	// A missed beat: nothing comes out for the gap, then the next firing coughs out what the last one didn't burn.
	const bool bGap = GapLeft > 0;
	if (bGap) GapLeft = std::max(0.0, GapLeft - Dt);
	if (bCoughDue && !bGap)
	{
		bCoughDue = false;
		const LookSpec::CoughSpec& C = CoughNow;
		const int N = std::max(1, int(std::lround(C.Puffs * std::clamp(Scale, 0.25, 1.0))));
		// (Paler with the unburnt fuel, and never thinner than a light haze: a clean engine's cough still shows.)
		const double G = std::clamp(C.Grey, 0.0, 1.0);
		const Rgb& Grey = CoughPale;
		const Rgb Col{L.Colour.R + (Grey.R - L.Colour.R) * G, L.Colour.G + (Grey.G - L.Colour.G) * G, L.Colour.B + (Grey.B - L.Colour.B) * G};
		const double Thick = std::min(1.0, std::max(L.Opacity, 0.12) * C.Thick);
		for (int k = 0; k < N && int(Puffs.size()) < Max; k++)
		{
			Puff P;
			const P3 Jit{Rand() - 0.5, Rand() - 0.5, Rand() - 0.5};
			P.Vel = Vel + Out * (L.Push * C.Push * (0.8 + 0.4 * Rand())) + Jit * 0.35;
			P.At = At + Jit * (L.Radius * 0.8) + Out * (L.Radius * k * 0.6);
			P.Age = 0;
			P.Life = L.Life * (0.9 + 0.3 * Rand());
			P.Radius = L.Radius * C.Size * (0.8 + 0.4 * Rand());
			P.Grow = L.Grow * (0.9 + 0.4 * Rand());
			P.Heat = L.Heat;
			P.Thick = Thick * (0.85 + 0.3 * Rand());
			P.Seed = Rand() * 100;
			P.Colour = Col;
			Puffs.push_back(P);
		}
		CoughCount++;
	}
	if (bGap) Owed = 0;
	else if (Rate > 0 && L.Opacity > 0.005)
	{
		Owed += Rate * Dt;
		while (Owed >= 1 && int(Puffs.size()) < Max)
		{
			Owed -= 1;
			Puff P;
			const double Back = Rand() * Dt;
			const P3 Jit{Rand() - 0.5, Rand() - 0.5, Rand() - 0.5};
			P.Vel = Vel + Out * (L.Push * (0.85 + 0.3 * Rand())) + Jit * 0.25;
			P.At = At + Jit * (L.Radius * 0.6) + P.Vel * Back;
			P.Age = Back;
			P.Life = L.Life * (0.8 + 0.4 * Rand());
			P.Radius = L.Radius * (0.8 + 0.4 * Rand());
			P.Grow = L.Grow * (0.8 + 0.4 * Rand());
			P.Heat = L.Heat;
			P.Thick = L.Opacity * (0.85 + 0.3 * Rand());
			P.Seed = Rand() * 100;
			P.Colour = L.Colour;
			Puffs.push_back(P);
		}
		Owed = std::min(Owed, 1.0);
	}
	else Owed = 0;
	// Every puff on: the air slows it toward the wind, heat lifts it (less as it cools), the swirl stirs it.
	const double Slow = std::exp(-Drag * Dt), Cooled = std::exp(-Cool * Dt);
	for (size_t i = Puffs.size(); i-- > 0;)
	{
		Puff& P = Puffs[i];
		P.Age += Dt;
		if (P.Age >= P.Life)
		{
			Puffs[i] = Puffs.back();
			Puffs.pop_back();
			continue;
		}
		P.Heat *= Cooled;
		const P3 Air = Wind + P3(0, 0, Rise * P.Heat) + Swirl(P.At, Time, P.Seed) * std::min(1.0, P.Age * 2);
		P.Vel = Air + (P.Vel - Air) * Slow;
		P.At = P.At + P.Vel * Dt;
		// Under a roof: it stops at the roof and rolls out along it (a hot puff spreads, slowly).
		const double Top = Ceiling - P.RadiusNow() * 0.6;
		if (P.At.Z > Top)
		{
			P.At.Z = Top;
			if (P.Vel.Z > 0)
			{
				const double Up = P.Vel.Z;
				P.Vel.Z = 0;
				const double H = std::sqrt(P.Vel.X * P.Vel.X + P.Vel.Y * P.Vel.Y);
				const double A = P.Seed * 6.2831853;
				// (Its rise turned outward: along its own drift, else a way of its own.)
				const P3 Away = H > 1e-3 ? P3(P.Vel.X / H, P.Vel.Y / H, 0) : P3(std::cos(A), std::sin(A), 0);
				P.Vel = P.Vel + Away * (Up * 0.25);
			}
		}
	}
}

std::vector<FogBlob> Plume::Gather(int N, double MinAge) const
{
	std::vector<FogBlob> Out;
	if (N <= 0 || Puffs.empty()) return Out;
	// Bands by age, from MinAge to the oldest puff's age.
	double Oldest = 0;
	for (const Puff& P : Puffs) Oldest = std::max(Oldest, P.Age);
	if (Oldest <= MinAge) return Out;
	const double Band = (Oldest - MinAge) / N;
	struct Acc
	{
		P3 Sum;
		double W = 0, R2 = 0, Rad = 0, Vol = 0;
		Rgb C;
	};
	std::vector<Acc> A(static_cast<size_t>(N));
	for (const Puff& P : Puffs)
	{
		if (P.Age < MinAge) continue;
		const int b = std::clamp(int((P.Age - MinAge) / std::max(1e-6, Band)), 0, N - 1);
		const double r = P.RadiusNow();
		const double w = P.OpacityNow() * r * r * r;
		if (w <= 0) continue;
		Acc& a = A[size_t(b)];
		a.Sum = a.Sum + P.At * w;
		a.W += w;
		a.Rad += r * w;
		a.Vol += P.OpacityNow() * r * r * r;
		a.C.R += P.Colour.R * w;
		a.C.G += P.Colour.G * w;
		a.C.B += P.Colour.B * w;
	}
	// Spread of each band about its centre.
	std::vector<P3> Centre(static_cast<size_t>(N));
	for (int b = 0; b < N; b++)
		if (A[size_t(b)].W > 0) Centre[size_t(b)] = A[size_t(b)].Sum * (1 / A[size_t(b)].W);
	for (const Puff& P : Puffs)
	{
		if (P.Age < MinAge) continue;
		const int b = std::clamp(int((P.Age - MinAge) / std::max(1e-6, Band)), 0, N - 1);
		const double r = P.RadiusNow();
		const double w = P.OpacityNow() * r * r * r;
		if (w <= 0) continue;
		const P3 d = P.At - Centre[size_t(b)];
		A[size_t(b)].R2 += (d.X * d.X + d.Y * d.Y + d.Z * d.Z) * w;
	}
	for (int b = 0; b < N; b++)
	{
		const Acc& a = A[size_t(b)];
		if (a.W <= 0) continue;
		FogBlob F;
		F.At = Centre[size_t(b)];
		const double MeanR = a.Rad / a.W;
		F.Radius = std::sqrt(a.R2 / a.W) + MeanR;
		// The puffs' smoke spread through the blob's sphere: as thick as the puffs' share of it, and a
		// soot puff of opacity 1 and radius r is about 2/r extinction through its middle.
		const double Fill = std::min(1.0, a.Vol / std::max(1e-6, F.Radius * F.Radius * F.Radius));
		F.Extinction = std::min(6.0, 2.0 / std::max(0.05, MeanR) * Fill);
		F.Weight = a.W;
		F.Colour = {a.C.R / a.W, a.C.G / a.W, a.C.B / a.W};
		Out.push_back(F);
	}
	return Out;
}
} // namespace DeadIronExhaust
