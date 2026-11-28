// Thrown mud (MudThrow.h).
#include "Ground/MudThrow.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
FMudThrow::FMudThrow(const FMudThrowConfig& InConfig, uint32_t Seed) : Cfg(InConfig), State(Seed ? Seed : 1)
{
	Pool.resize(static_cast<size_t>(std::max(1, Cfg.Count)));
}

double FMudThrow::Random()
{
	// xorshift32: the same clods on every run (tests), cheap, and nothing hangs on its quality.
	State ^= State << 13;
	State ^= State >> 17;
	State ^= State << 5;
	return (State >> 8) * (1.0 / 16777216.0);
}

void FMudThrow::Emit(const V3& At, const V3& Back, const V3& Side, double Slip, double Soft, double Dt)
{
	const double S = std::fabs(Slip);
	if (S <= Cfg.SlipFrom) return;
	const double Strength = std::min(6.0, S) * std::max(0.0, Soft - 0.1);
	Owed += Strength * Cfg.Rate * Dt;
	const int N = static_cast<int>(Pool.size());
	while (Owed >= 1)
	{
		Owed -= 1;
		FMudClod& C = Pool[static_cast<size_t>(Next)];
		Next = (Next + 1) % N;
		if (C.Life <= 0) ++Live;
		// Mostly specks, some lumps, a few clods: the square of a random number between the two sizes.
		const double U = Random();
		C.Size = Cfg.SizeMin + (Cfg.SizeMax - Cfg.SizeMin) * U * U;
		// A big clod leaves slower and lower than the fine stuff, which flies.
		const double Speed = (1.2 + std::min(5.0, S) * (0.4 + 0.6 * Random())) * (1.15 - 0.5 * U);
		const double Spread = (Random() - 0.5) * 1.6;
		C.Pos = V3(At.x + Side.x * Spread * 0.14, At.y + 0.05, At.z + Side.z * Spread * 0.14);
		C.Vel = V3(Back.x * Speed + Side.x * Spread, 1.2 + Random() * Speed * 0.9, Back.z * Speed + Side.z * Spread);
		C.Life = Cfg.Life;
	}
}

void FMudThrow::Step(double Dt, const std::function<double(double, double)>& Ground)
{
	if (Live == 0) return;
	int Still = 0;
	for (FMudClod& C : Pool)
	{
		if (C.Life <= 0) continue;
		C.Life -= Dt;
		const double Drag = std::exp(-Cfg.Drag * Dt * Cfg.SizeMin / C.Size);
		C.Vel.x *= Drag;
		C.Vel.z *= Drag;
		C.Vel.y = C.Vel.y * Drag - 9.81 * Dt;
		C.Pos = C.Pos + C.Vel * Dt;
		bool bGone = C.Life <= 0;
		if (!bGone && C.Vel.y < 0 && C.Pos.y <= Ground(C.Pos.x, C.Pos.z)) bGone = true;
		if (bGone)
			C.Life = 0;
		else
			++Still;
	}
	Live = Still;
}
} // namespace DeadIronSim
