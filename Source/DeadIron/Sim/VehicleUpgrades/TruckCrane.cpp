// Vehicle upgrades stage V5, cranes and lifting: see TruckCrane.h.
#include "TruckCrane.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace DeadIronVehicleUpgrades
{
CraneRig RigOf(const Book& B, const Fitted& On)
{
	CraneRig R;
	for (const auto& E : On)
	{
		const Upgrade* U = B.Find(E.first);
		if (!U || E.second <= 0) continue;
		if (U->bCrane && E.second > R.Effect) R.Crane = U, R.Effect = E.second;
		if (U->bLegs && E.second > R.LegsEffect) R.Legs = U, R.LegsEffect = E.second;
		if (U->CraneMoment > 0) R.Moment *= 1 + (U->CraneMoment - 1) * E.second;
	}
	return R;
}

double ClampReach(const CraneSpec& C, double Reach)
{
	return std::min(C.ReachMax, std::max(C.ReachMin, Reach));
}

double ClampSlew(const CraneSpec& C, double Deg)
{
	return std::min(C.Slew, std::max(-C.Slew, Deg));
}

double LegsShareOf(const CraneRig& R, bool bLegsDown)
{
	if (!R.Crane) return 0;
	const double No = R.Crane->Crane.NoLegs;
	if (!bLegsDown || !R.Legs) return No;
	return No + (std::max(No, R.Legs->Legs.Share) - No) * R.LegsEffect;
}

double Rated(const CraneRig& R, double Reach, bool bLegsDown)
{
	if (!R) return 0;
	const CraneSpec& C = R.Crane->Crane;
	const double At = std::max(C.ReachMin, Reach);
	const double Moment = C.MomentKgm * R.Moment * LegsShareOf(R, bLegsDown) * R.Effect;
	return std::min(C.MaxKg * R.Effect, Moment / At);
}

std::string Refuse(const CraneRig& R, double LoadKg, double Reach, bool bLegsDown)
{
	if (!R) return "she has no crane on her";
	const double Most = Rated(R, Reach, bLegsDown);
	if (LoadKg <= Most + 1e-6) return std::string();
	// (its name as in a sentence: "her loading crane")
	std::string Name = R.Crane->Label;
	if (!Name.empty() && Name[0] >= 'A' && Name[0] <= 'Z') Name[0] = char(Name[0] - 'A' + 'a');
	char Buf[240];
	const bool bNoLegs = !bLegsDown && R.Crane->Crane.NoLegs < 1;
	std::snprintf(Buf, sizeof(Buf), "too heavy for her %s at %.1f m: %.0f kg, it takes %.0f kg there%s", Name.c_str(),
		std::max(R.Crane->Crane.ReachMin, Reach), LoadKg, Most, bNoLegs ? (R.Legs ? " without its legs down" : " without legs under her") : "");
	return Buf;
}

V3 HookAt(const V3& Pivot, double PinHeight, double SlewDeg, double Reach, double Chain)
{
	// Straight back is -z (her tail); +slew turns toward her right (-x in this frame).
	const double A = SlewDeg * 3.14159265358979323846 / 180.0;
	return V3(Pivot.x - std::sin(A) * Reach, Pivot.y + PinHeight - Chain, Pivot.z - std::cos(A) * Reach);
}

V3 FootOut(const V3& Stowed, const LegsSpec& L, double Extend)
{
	const double E = std::min(1.0, std::max(0.0, Extend));
	return V3(Stowed.x + (Stowed.x >= 0 ? 1 : -1) * L.Out * E, Stowed.y, Stowed.z);
}

double LegForces(const DeadIronSim::VehicleSpec& Spec, const DeadIronSim::TruckState& S, const std::vector<V3>& Feet, const std::vector<double>& Heads,
	std::vector<DeadIronSim::OutsideForce>& Out)
{
	constexpr double G = 9.81;
	// (Each sinks a centimetre under its share of her weight; damped a little under critical.)
	const size_t N = std::min(Feet.size(), Heads.size());
	if (!N) return 0;
	const double Share = Spec.Mass / double(N);
	const double K = Share * G / 0.01;
	const double C = 2.0 * 0.6 * std::sqrt(K * Share);
	double Total = 0;
	for (size_t i = 0; i < N; i++)
	{
		const V3 R = Feet[i].Rotated(S.Rot);
		const V3 P = R + S.Pos;
		const double D = Heads[i] - P.y;
		if (D <= 0) continue;
		const V3 V = S.Vel + S.AngVel.Cross(R);
		const double Up = std::min(Spec.Mass * G, std::max(0.0, K * D - C * V.y));
		if (Up <= 0) continue;
		DeadIronSim::OutsideForce F;
		F.At = P;
		F.F = V3(0, Up, 0);
		Out.push_back(F);
		// (its pad's grip: no sliding off it)
		V3 Grip = V3(-V.x, 0, -V.z) * (C * 0.5);
		const double Most = 0.8 * Up;
		if (Grip.Length() > Most) Grip = Grip.Normalized() * Most;
		DeadIronSim::OutsideForce Gr;
		Gr.At = P;
		Gr.F = Grip;
		Out.push_back(Gr);
		Total += Up;
	}
	return Total;
}

void HookLoad(double LoadKg, double Tension, const V3& HookWorld, std::vector<DeadIronSim::OutsideForce>& Out)
{
	const double Down = LoadKg * 9.81 + std::max(0.0, Tension);
	if (Down <= 0) return;
	DeadIronSim::OutsideForce F;
	F.At = HookWorld;
	F.F = V3(0, -Down, 0);
	Out.push_back(F);
}
} // namespace DeadIronVehicleUpgrades
