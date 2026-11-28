#include "Workshop/CraneRig.h"

#include <algorithm>
#include <cmath>

namespace DeadIronWorkshop
{
namespace
{
constexpr double Pi = 3.14159265358979323846;
double Rad(double D) { return D * Pi / 180.0; }
double Deg(double R) { return R * 180.0 / Pi; }
CraneV2 Turn(const CraneV2& P, double DegUp)
{
	const double C = std::cos(Rad(DegUp)), S = std::sin(Rad(DegUp));
	return {P.X * C - P.Z * S, P.X * S + P.Z * C};
}
} // namespace

CraneRig::CraneRig(const CraneGeometry& InG, const CraneTuning& InT) : G(InG), Tune(InT) { SetBoom(0.0); }

CraneV2 CraneRig::RamTopAt(double D) const
{
	const CraneV2 R = Turn(G.RamTopOnBoom, D);
	return {G.BoomPivot.X + R.X, G.BoomPivot.Z + R.Z};
}

double CraneRig::RamAt(double D) const
{
	const CraneV2 T = RamTopAt(D);
	return std::hypot(T.X - G.RamBase.X, T.Z - G.RamBase.Z);
}

double CraneRig::BoomAt(double Ram) const
{
	// The ram lengthens as the boom rises over the whole travel (SimTest checks), so halve.
	double Lo = G.MinDeg, Hi = G.MaxDeg;
	if (Ram <= RamAt(Lo)) return Lo;
	if (Ram >= RamAt(Hi)) return Hi;
	for (int I = 0; I < 60; ++I)
	{
		const double Mid = 0.5 * (Lo + Hi);
		if (RamAt(Mid) < Ram) Lo = Mid;
		else Hi = Mid;
	}
	return 0.5 * (Lo + Hi);
}

CraneV2 CraneRig::TipAt(double D) const
{
	const CraneV2 R = Turn(G.TipOnBoom, D);
	return {G.BoomPivot.X + R.X, G.BoomPivot.Z + R.Z};
}

CraneV2 CraneRig::HookAt(double D) const
{
	CraneV2 T = TipAt(D);
	T.Z -= G.HookBelowTip;
	return T;
}

void CraneRig::SetBoom(double D)
{
	BoomDeg = std::clamp(D, G.MinDeg, G.MaxDeg);
	RamLen = RamAt(BoomDeg);
}

void CraneRig::SetRam(double M)
{
	RamLen = std::clamp(M, RamMin(), RamMax());
	BoomDeg = BoomAt(RamLen);
}

double CraneRig::RamTurnDeg() const
{
	const CraneV2 Rest = RamTopAt(0.0), Now = RamTopAt(BoomDeg);
	const double A0 = std::atan2(Rest.Z - G.RamBase.Z, Rest.X - G.RamBase.X);
	const double A1 = std::atan2(Now.Z - G.RamBase.Z, Now.X - G.RamBase.X);
	return Deg(A1 - A0);
}

double CraneRig::PumpDeg() const
{
	// Down over the first half of the stroke, back up over the second, eased at the ends.
	const double P = StrokePhase < 0.5 ? StrokePhase * 2.0 : (1.0 - StrokePhase) * 2.0;
	return G.PumpStrokeDeg * (0.5 - 0.5 * std::cos(P * Pi));
}

double CraneRig::LowerRate(double LoadKg) const
{
	return std::min(Tune.LowerMost, Tune.LowerEmpty + Tune.LowerPerTonne * std::max(0.0, LoadKg) / 1000.0);
}

bool CraneRig::Step(double Dt, bool bPump, bool bRelease, double LoadKg)
{
	if (Dt <= 0) return false;
	bool bStroke = false;
	if (bRelease)
	{
		// The button: oil back to the reservoir, the boom lets down under its own weight and the load's.
		SetRam(RamLen - LowerRate(LoadKg) * Dt);
		bPump = false;
	}
	const double DPhase = Dt / Tune.StrokeSeconds;
	if (bPump || StrokePhase > 0)
	{
		double P = StrokePhase;
		if (!bPump && P > 0 && P < 0.5) P = 1.0 - P;   // let go part way down: it springs back up
		const double Was = P;
		P += DPhase;
		// Oil goes in on the way down.
		if (Was < 0.5)
		{
			const double Down = std::min(P, 0.5) - Was;
			if (!Overloaded(LoadKg)) SetRam(RamLen + Tune.StrokeMetres * Down * 2.0);
			if (P >= 0.5)
			{
				bStroke = true;
				++StrokeCount;
			}
		}
		if (P >= 1.0) P = bPump ? P - 1.0 : 0.0;
		StrokePhase = P;
	}
	return bStroke;
}
} // namespace DeadIronWorkshop
