// Spray and splash. See Spray.h.
#include "Water/Spray.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
FWaterSpray::FWaterSpray(const FWaterSprayConfig& InConfig, uint32_t Seed) : C(InConfig), State(Seed ? Seed : 1)
{
	Pool.resize(std::max(1, C.Count));
	MistPool.resize(std::max(1, C.MistCount));
}

double FWaterSpray::Rand()
{
	State ^= State << 13;
	State ^= State >> 17;
	State ^= State << 5;
	return (State >> 8) * (1.0 / 16777216.0);
}

void FWaterSpray::Owe(double& Owed, double N, const std::function<void()>& One)
{
	Owed += std::max(0.0, N);
	// (Never more in one go than the pool holds.)
	Owed = std::min(Owed, (double)Pool.size());
	while (Owed >= 1.0)
	{
		Owed -= 1.0;
		One();
	}
}

void FWaterSpray::Throw(const V3& At, const V3& Vel, double Jitter, double Scatter, double Size, double Life)
{
	FWaterDrop& D = Pool[Next];
	Next = (Next + 1) % (int)Pool.size();
	if (D.Life <= 0) ++Live;
	D.Pos = V3(At.x + Signed() * Scatter, At.y + Rand() * 0.06, At.z + Signed() * Scatter);
	D.Vel = V3(Vel.x + Signed() * Jitter, Vel.y * (0.6 + 0.6 * Rand()), Vel.z + Signed() * Jitter);
	D.Size = Size;
	D.Life = Life;
	// Mist with the drops, the more there are the thicker.
	OwedMist += C.MistShare;
	if (OwedMist >= 1.0)
	{
		OwedMist -= 1.0;
		Puff(At, Vel, Scatter, 0.6 + 0.4 * Rand());
	}
}

void FWaterSpray::Puff(const V3& At, const V3& Vel, double Scatter, double Strength)
{
	FMistPuff& M = MistPool[NextMist];
	NextMist = (NextMist + 1) % (int)MistPool.size();
	M.Pos = V3(At.x + Signed() * Scatter, At.y + 0.1 + Rand() * 0.2, At.z + Signed() * Scatter);
	M.Vel = V3(Vel.x * 0.5 + Signed() * 0.3, Vel.y * 0.35 + C.MistRise, Vel.z * 0.5 + Signed() * 0.3);
	M.Age = 0;
	M.Life = C.MistLife * (0.7 + 0.6 * Rand());
	M.Strength = Strength;
}

void FWaterSpray::Wheel(const V3& At, const V3& Forward, const V3& Vel, double Depth, double Slip, double Dt)
{
	if (Depth <= 0.02 || Dt <= 0) return;
	const double U = std::sqrt(Vel.x * Vel.x + Vel.z * Vel.z);
	const double D = std::min(1.0, Depth / 0.3);
	const double Spin = std::fabs(Slip);
	const double N = (C.WheelRate * U * D + C.SpinRate * Spin * D) * Dt;
	const V3 Side(-Forward.z, 0, Forward.x);
	Owe(OwedWheel, N, [&]() {
		// Off the tread: up and back over the tyre, fanned out to the sides, faster with her speed.
		const double Big = std::pow(Rand(), 3.0);
		const double Sp = 1.15 - 0.4 * Big;
		const double Up = (1.2 + 0.55 * U + 0.4 * Spin) * Sp;
		const double Back = (0.25 * U + 0.6 * Spin) * Sp;
		const double Out = Signed() * (0.4 + 0.35 * U) * Sp;
		const V3 V(Vel.x * 0.6 - Forward.x * Back + Side.x * Out, Up, Vel.z * 0.6 - Forward.z * Back + Side.z * Out);
		Throw(At, V, 0.35, 0.15, C.SizeMin + (C.SizeMax - C.SizeMin) * Big, C.Life * (0.7 + 0.6 * Rand()));
	});
}

void FWaterSpray::Plunge(const V3& At, const V3& Vel, double Radius)
{
	const double U = std::sqrt(Vel.x * Vel.x + Vel.y * Vel.y + Vel.z * Vel.z);
	if (U < C.PlungeFrom) return;
	const int N = (int)std::min((double)Pool.size() / 4, C.PlungeDrops * U / 1.4 * std::max(0.5, Radius / 0.4));
	for (int I = 0; I < N; ++I)
	{
		// A crown: out all round, up, carried on a little the way she came.
		const double A = Rand() * 6.2831853;
		const double Out = (0.6 + 0.8 * Rand()) * (0.5 + 0.35 * U);
		const double Big = std::pow(Rand(), 3.0);
		const V3 V(std::cos(A) * Out + Vel.x * 0.3, (1.6 + 0.7 * U) * (0.6 + 0.6 * Rand()), std::sin(A) * Out + Vel.z * 0.3);
		Throw(At, V, 0.2, Radius * 0.6, C.SizeMin + (C.SizeMax - C.SizeMin) * Big, C.Life * (0.7 + 0.6 * Rand()));
	}
	for (int I = 0; I < 3 + (int)U; ++I) Puff(At, V3(Vel.x * 0.3, 1.0, Vel.z * 0.3), Radius, 0.8 + 0.2 * Rand());
}

void FWaterSpray::Bow(const V3& At, const V3& Forward, double Width, double Height, double Speed, double Dt)
{
	if (Height <= C.BowFrom || Dt <= 0) return;
	const V3 Side(-Forward.z, 0, Forward.x);
	const double N = C.BowRate * (Height - C.BowFrom) * std::max(0.0, Speed) * Dt;
	Owe(OwedBow, N, [&]() {
		// A sheet off the crest: forward and out to whichever side it leaves.
		const double T = Signed();
		const V3 P = At + Side * (T * 0.5 * Width);
		const double S = T >= 0 ? 1.0 : -1.0;
		const double Big = std::pow(Rand(), 3.0);
		const V3 V = Forward * (Speed * (0.6 + 0.4 * Rand())) + Side * (S * (0.6 + 0.8 * Rand()) * (0.4 + 0.3 * Speed)) + V3(0, 0.8 + 2.5 * Height + Rand(), 0);
		Throw(P + V3(0, Height * 0.5, 0), V, 0.25, 0.1, C.SizeMin + (C.SizeMax - C.SizeMin) * Big, C.Life * (0.7 + 0.6 * Rand()));
	});
}

void FWaterSpray::Drip(const V3& At, const V3& Forward, double Width, double Length, double Wet, double Dt)
{
	if (Wet <= 0.01 || Dt <= 0) return;
	const V3 Side(-Forward.z, 0, Forward.x);
	Owe(OwedDrip, C.DripRate * Wet * Dt, [&]() {
		FWaterDrop& D = Pool[Next];
		Next = (Next + 1) % (int)Pool.size();
		if (D.Life <= 0) ++Live;
		D.Pos = At + Forward * (Signed() * 0.5 * Length) + Side * (Signed() * 0.5 * Width);
		D.Vel = V3(0, -0.2 * Rand(), 0);
		D.Size = C.SizeMin + (C.SizeMax - C.SizeMin) * 0.5 * Rand();
		D.Life = C.Life * 1.5;
	});
}

void FWaterSpray::Step(double Dt, const std::function<bool(double, double, double&)>& Surface, const std::function<double(double, double)>& Ground,
	const std::function<void(double, double, double, double)>& OnLand)
{
	if (Dt <= 0) return;
	const double Drag = std::exp(-C.Drag * Dt);
	for (FWaterDrop& D : Pool)
	{
		if (D.Life <= 0) continue;
		D.Life -= Dt;
		if (D.Life <= 0)
		{
			D.Life = 0;
			--Live;
			continue;
		}
		D.Vel.x *= Drag;
		D.Vel.z *= Drag;
		D.Vel.y -= 9.81 * Dt;
		D.Pos.AddScaled(D.Vel, Dt);
		if (D.Vel.y >= 0) continue;
		// Falling back: onto water, a splash; onto the ground, gone.
		double S = 0;
		if (Surface && Surface(D.Pos.x, D.Pos.z, S))
		{
			if (D.Pos.y < S)
			{
				if (OnLand) OnLand(D.Pos.x, S, D.Pos.z, D.Size);
				D.Life = 0;
				--Live;
			}
			continue;
		}
		if (Ground && D.Pos.y < Ground(D.Pos.x, D.Pos.z))
		{
			D.Life = 0;
			--Live;
		}
	}
	const double MDrag = std::exp(-C.MistDrag * Dt);
	for (FMistPuff& M : MistPool)
	{
		if (!M.Live()) continue;
		M.Age += Dt;
		M.Vel.x *= MDrag;
		M.Vel.z *= MDrag;
		M.Vel.y = (M.Vel.y - C.MistRise) * MDrag + C.MistRise;
		M.Pos.AddScaled(M.Vel, Dt);
	}
}

int FWaterSpray::MistLive() const
{
	int N = 0;
	for (const FMistPuff& M : MistPool) N += M.Live();
	return N;
}
} // namespace DeadIronSim
