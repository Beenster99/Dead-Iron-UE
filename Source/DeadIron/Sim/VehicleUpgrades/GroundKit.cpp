#include "VehicleUpgrades/GroundKit.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/Ground.h"
#include "Vehicle/SimJson.h"

namespace DeadIronVehicleUpgrades
{
using DeadIronSim::OutsideForce;
using DeadIronSim::TruckState;

namespace
{
// The spade's hold builds up over this much give (m), and is damped over this speed (m/s).
constexpr double SpadeGive = 0.12;
constexpr double SpadeEase = 0.4;
// The blade levels a stroke each time its edge has gone this far (m), in round patches this wide
// across it, only going forward faster than Creep (m/s); it drags fully from Full (m/s).
constexpr double Stroke = 0.25;
constexpr double Patch = 0.32;
constexpr double Creep = 0.05;
constexpr double Full = 0.6;

V3 Level(const V3& V) { return V3(V.x, 0, V.z); }

V3 PointVel(const TruckState& T, const V3& At) { return -((At - T.Pos).Cross(T.AngVel)) + T.Vel; }
} // namespace

bool GroundKit::Read(const Json& J)
{
	*this = GroundKit();
	if (const Json* C = J.Get("com"); C && C->IsArray()) Com = V3(C->At(0), C->At(1), C->At(2));
	if (const Json* B = J.Get("body"))
		if (const Json* R = B->Get("rub"))
		{
			if (const Json* E = R->Get("ends"); E && E->IsArray())
			{
				FrontZ = E->At(0, FrontZ);
				RearZ = E->At(1, RearZ);
			}
			BladeHalf = R->Num("half", BladeHalf);
		}
	if (const Json* B = J.Get("blade"); B && B->IsObject() && B->Num("on") > 0)
	{
		Blade = true;
		BladeDrag = B->Num("drag", BladeDrag);
		BladeAhead = B->Num("ahead", BladeAhead);
		BladeDrop = B->Num("drop", BladeDrop);
	}
	if (const Json* S = J.Get("spade"); S && S->IsObject() && S->Num("on") > 0)
	{
		Spade = true;
		SpadeHold = S->Num("hold", SpadeHold);
		SpadeBehind = S->Num("behind", SpadeBehind);
		SpadeDrop = S->Num("drop", SpadeDrop);
	}
	return Any();
}

V3 BladeEdge(const GroundKit& K, const TruckState& T, V3* Forward)
{
	if (Forward) *Forward = Level(V3(0, 0, -1).Rotated(T.Rot)).Normalized();
	return (V3(0, 0, K.FrontZ - K.BladeAhead) - K.Com).Rotated(T.Rot) + T.Pos;
}

V3 SpadeTeeth(const GroundKit& K, const TruckState& T)
{
	return (V3(0, 0, K.RearZ + K.SpadeBehind) - K.Com).Rotated(T.Rot) + T.Pos;
}

void StepGroundKit(const GroundKit& K, GroundKitState& S, const TruckState& T, bool bBlade, bool bSpade, double Dt,
	DeadIronSim::IDig* Dig, std::vector<OutsideForce>& Out)
{
	(void)Dt;
	// The spade: dug in where it went down, held back to there.
	S.Held = 0;
	if (K.Spade && bSpade)
	{
		const V3 At = SpadeTeeth(K, T);
		if (!S.Dug)
		{
			S.Dug = true;
			S.DugAt = At;
		}
		const V3 Off = Level(At - S.DugAt);
		const V3 Vel = Level(PointVel(T, At));
		V3 F = -(Off * (K.SpadeHold / SpadeGive) + Vel * (K.SpadeHold / SpadeEase));
		const double Mag = F.Length();
		if (Mag > K.SpadeHold && Mag > 0)
		{
			// Past what it holds: it ploughs, the spot dragged along to where it would just hold her.
			F = F * (K.SpadeHold / Mag);
			const double Give = Off.Length();
			if (Give > SpadeGive) S.DugAt = S.DugAt + Off * (1 - SpadeGive / Give);
		}
		S.Held = F.Length();
		if (S.Held > 0) Out.push_back({F, At});
	}
	else S.Dug = false;

	// The blade: down, going forward, it levels as it goes and drags.
	if (K.Blade && bBlade)
	{
		V3 Fwd;
		const V3 Edge = BladeEdge(K, T, &Fwd);
		const V3 Vel = Level(PointVel(T, Edge));
		const double Ahead = Vel.Dot(Fwd);
		if (Ahead > Creep)
		{
			if (Dig && (!S.Levelled || Level(Edge - S.LastLevel).Length() >= Stroke))
			{
				const V3 Across = V3(-Fwd.z, 0, Fwd.x);
				const int N = std::max(1, int(std::ceil(2 * K.BladeHalf / Patch)));
				for (int I = 0; I <= N; ++I)
				{
					const double A = -K.BladeHalf + 2 * K.BladeHalf * I / N;
					const V3 P = Edge + Across * A;
					Dig->Level(P.x, P.z, Patch * 0.75);
					// (And the stretch back to the last stroke, so a fast pass leaves no stripes.)
					if (S.Levelled)
					{
						const V3 Q = (P + S.LastLevel + Across * A) * 0.5;
						Dig->Level(Q.x, Q.z, Patch * 0.75);
					}
				}
				S.LastLevel = Edge;
				S.Levelled = true;
				++S.Passes;
			}
			const double Share = std::clamp(Ahead / Full, 0.0, 1.0);
			Out.push_back({Fwd * (-K.BladeDrag * Share), Edge});
		}
	}
	else S.Levelled = false;
}
} // namespace DeadIronVehicleUpgrades
