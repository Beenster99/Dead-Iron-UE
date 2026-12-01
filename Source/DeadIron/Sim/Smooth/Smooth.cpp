#include "Smooth/Smooth.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSmooth
{
int TickClock::Advance(double FrameDt, double TickDt, int MostTicks, double Longest)
{
	if (TickDt <= 0.0) return 0;
	Accum += std::min(std::max(FrameDt, 0.0), Longest);
	int N = 0;
	while (Accum >= TickDt && N < MostTicks)
	{
		Accum -= TickDt;
		N++;
	}
	if (N == MostTicks) Accum = std::min(Accum, TickDt);
	return N;
}

double TickClock::Alpha(double TickDt) const
{
	return TickDt > 0.0 ? DeadIronSim::Clamp(Accum / TickDt, 0.0, 1.0) : 1.0;
}

V3 ChaseLag::Step(const V3& Now, double Dt, double Rate, double Snap)
{
	if (!bSet || (Now - At).Length() > Snap || Rate <= 0.0)
	{
		Reset(Now);
		return At;
	}
	if (Dt <= 0.0)
	{
		// (No time: the camera stays, the gap grows by her move.)
		Target = Now;
		return At;
	}
	// The gap e = target - camera obeys e' = U - Rate*e, U her steady velocity over the frame:
	// e(Dt) = U/Rate + (e0 - U/Rate) * exp(-Rate*Dt).
	const V3 U = (Now - Target) * (1.0 / Dt);
	const V3 Settled = U * (1.0 / Rate);
	const double A = std::exp(-Rate * Dt);
	const V3 Gap = Settled + ((Target - At) - Settled) * A;
	At = Now - Gap;
	Target = Now;
	return At;
}

V3 VInterpTo(const V3& Current, const V3& Target, double Dt, double Speed)
{
	if (Speed <= 0.0) return Target;
	const V3 Dist = Target - Current;
	if (Dist.LengthSq() < 1e-8) return Target;
	return Current + Dist * DeadIronSim::Clamp(Dt * Speed, 0.0, 1.0);
}

Judgement Judge(const std::vector<Frame>& Frames, const V3& Velocity)
{
	Judgement J;
	double Sq = 0.0, DtSum = 0.0;
	J.DtMin = 1e9;
	for (size_t i = 1; i < Frames.size(); i++)
	{
		const Frame& A = Frames[i - 1];
		const Frame& B = Frames[i];
		const double StepErr = ((B.Truck - A.Truck) - Velocity * B.Dt).Length();
		const double Jump = (B.InView - A.InView).Length();
		J.StepErrMax = std::max(J.StepErrMax, StepErr);
		J.ViewJumpMax = std::max(J.ViewJumpMax, Jump);
		Sq += Jump * Jump;
		DtSum += B.Dt;
		J.DtMin = std::min(J.DtMin, B.Dt);
		J.DtMax = std::max(J.DtMax, B.Dt);
		J.Frames++;
	}
	if (J.Frames > 0)
	{
		J.ViewJumpRms = std::sqrt(Sq / J.Frames);
		J.DtMean = DtSum / J.Frames;
	}
	else J.DtMin = 0.0;
	return J;
}
} // namespace DeadIronSmooth
