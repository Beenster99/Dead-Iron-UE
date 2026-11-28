// The driveline as a small network of spinning things joined by "grippy" couplings, solved all at
// once each step (Dead Iron src/sim/driveline.ts, which explains it at length).
//
// The spinning things are the engine's crank and each wheel. A coupling tries to bring a sum of
// speeds, sum(a[i] * w[i]) + b, to zero with torque k per unit of slip, up to `Limit`: the clutch,
// the transfer box, the diff lock, each tyre against the ground, each brake, rolling and mud drag,
// the engine's friction. The step is implicit Euler, so it is steady however stiff the couplings
// are; a coupling that would need more than its limit is held at its limit (it slips) and the
// equations are solved again, up to 8 rounds.
//
// Fixed sizes and no allocation in a step: at most `MaxSpin` spinning things and `MaxCouplings`.
#pragma once

#include <array>

namespace DeadIronSim
{
constexpr int MaxSpin = 8;
constexpr int MaxCouplings = 40;

struct Coupling
{
	std::array<double, MaxSpin> A{};
	double B = 0, K = 0, Limit = 0;
	// Out: what it carried this step (signed), and whether it slipped.
	double Out = 0;
	bool Slipping = false;
};

struct DrivelineProblem
{
	int N = 0;
	std::array<double, MaxSpin> Inertia{}, Omega{}, Torque{};
	std::array<Coupling, MaxCouplings> C;
	int NC = 0;

	// A new coupling (A cleared), or nullptr if full.
	Coupling* Add(double B, double K, double Limit)
	{
		if (NC >= MaxCouplings) return nullptr;
		Coupling& X = C[NC++];
		X.A.fill(0.0);
		X.B = B;
		X.K = K;
		X.Limit = Limit;
		X.Out = 0;
		X.Slipping = false;
		return &X;
	}
	// Solves the step; writes the speeds at its end into Next and each coupling's Out.
	void Solve(double Dt, std::array<double, MaxSpin>& Next);
};
} // namespace DeadIronSim
