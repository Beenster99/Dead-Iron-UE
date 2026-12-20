#include "LiftBag.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "Vehicle/SimJson.h"

namespace DeadIronSim
{
namespace LiftBagDetail
{
constexpr double P0 = 101325;
} // namespace LiftBagDetail
using namespace LiftBagDetail;

bool LiftBagTuning::FromJson(const Json& J, std::string* Error)
{
	if (!J.IsObject())
	{
		if (Error) *Error = "not an object";
		return false;
	}
	Mass = J.Num("mass", Mass), Length = J.Num("length", Length), Diameter = J.Num("diameter", Diameter), Flat = J.Num("flat", Flat);
	Hose = J.Num("hose", Hose), Cylinder = J.Num("cylinder", Cylinder), EngineMost = J.Num("engineMost", EngineMost);
	Relief = J.Num("relief", Relief), PumpRate = J.Num("pumpRate", PumpRate), PumpMost = J.Num("pumpMost", PumpMost);
	Damping = J.Num("damping", Damping), Grip = J.Num("grip", Grip), Vent = J.Num("vent", Vent);
	LayNear = J.Num("layNear", LayNear), LayReach = J.Num("layReach", LayReach), SpotPastMiddle = J.Num("spotPastMiddle", SpotPastMiddle);
	UnderMost = J.Num("underMost", UnderMost), UnderIn = J.Num("underIn", UnderIn);
	if (!(Length > 0 && Diameter > Flat && Flat > 0))
	{
		if (Error) *Error = "length, diameter and flat must be positive, the diameter more than the flat";
		return false;
	}
	return true;
}

bool LiftBagTuning::LoadFile(const std::string& Path, LiftBagTuning& Out, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	return Out.FromJson(J, Error);
}

BagSectionOf BagSection(const LiftBagTuning& T, double Y)
{
	const double D = T.Diameter;
	const double H = std::max(T.Flat, std::min(D, Y));
	BagSectionOf S;
	S.Flat = std::max(0.0, (Pi * D - Pi * H) / 2);
	S.Area = S.Flat * H + Pi * H * H / 4;
	return S;
}

double BagPressure(const LiftBagTuning& T, double Gas, double Y)
{
	const double V = T.Length * BagSection(T, Y).Area;
	return std::max(0.0, P0 * Gas / V - P0);
}

BagBody BodyBoxOf(const TruckSim& Sim)
{
	const TruckKit& K = Sim.Kit();
	BagBody B{V3(1e9, 1e9, 1e9), V3(-1e9, -1e9, -1e9)};
	// (Her body points are kept from her centre of mass: back into her design frame, as BodyAbove reads the box.)
	for (const V3& Pc : K.BodyPoints)
	{
		const V3 P = Pc + K.Com;
		B.Lo = V3(std::min(B.Lo.x, P.x), std::min(B.Lo.y, P.y), std::min(B.Lo.z, P.z));
		B.Hi = V3(std::max(B.Hi.x, P.x), std::max(B.Hi.y, P.y), std::max(B.Hi.z, P.z));
	}
	if (K.BodyPoints.empty()) B = BagBody{K.Com, K.Com};
	B.Belly = K.BodyPoints.empty() ? 0.3 : std::max(0.05, B.Lo.y);
	return B;
}

BagBody BoxFor(const BagBody& Box, const LiftBag& Bag)
{
	if (!Bag.Under) return Box;
	BagBody B = Box;
	B.Lo.y = std::max(B.Lo.y, Box.Belly);
	return B;
}

bool BagSpotUnder(const LiftBagTuning& T, const BagBody& Box, const TruckSim& Sim, const TruckState& S, double Fx, double Fz, double& X, double& Z, double& Yaw)
{
	const TruckKit& K = Sim.Kit();
	const V3 Up = V3(0, 1, 0).Rotated(S.Rot);
	if (Up.y <= 0.8) return false;
	// Her own right and forward across the ground, and where the player stands from her middle in those.
	V3 R = V3(1, 0, 0).Rotated(S.Rot), F = V3(0, 0, -1).Rotated(S.Rot);
	R = V3(R.x, 0, R.z).Normalized();
	F = V3(F.x, 0, F.z).Normalized();
	// Her box's middle and half sizes along those (design frame: x right, -z forward).
	const V3 Mid = (Box.Lo + Box.Hi) * 0.5;
	const double HalfW = std::max(0.3, (Box.Hi.x - Box.Lo.x) * 0.5), HalfL = std::max(0.5, (Box.Hi.z - Box.Lo.z) * 0.5);
	const V3 C = S.Pos + (Mid - K.Com).Rotated(S.Rot);
	const V3 To(Fx - C.x, 0, Fz - C.z);
	const double Across = To.Dot(R), Along = To.Dot(F);
	if (std::fabs(Along) / HalfL > std::fabs(Across) / HalfW)
	{
		// An end: across her, under the chassis UnderIn in from it.
		const double At = (Along > 0 ? 1 : -1) * std::max(0.0, HalfL - T.UnderIn);
		X = C.x + F.x * At;
		Z = C.z + F.z * At;
		Yaw = std::atan2(R.x, R.z);
	}
	else
	{
		// A side: along her, under the chassis UnderIn in from it.
		const double At = (Across > 0 ? 1 : -1) * std::max(0.0, HalfW - T.UnderIn);
		X = C.x + R.x * At;
		Z = C.z + R.z * At;
		Yaw = std::atan2(F.x, F.z);
	}
	return true;
}

bool BodyAbove(const BagBody& Box, const TruckSim& Sim, const TruckState& S, double X, double Z, double Ground, double& H)
{
	const TruckKit& K = Sim.Kit();
	const V3 Lo = Box.Lo, Hi = Box.Hi;
	// Into her design frame: p_design = q^-1 (p - pos) + COM. A ray up from a metre under the ground, through her box's slabs.
	const Quat Qi = S.Rot.Conjugate();
	const double From = Ground - 1;
	const V3 O = V3(X - S.Pos.x, From - S.Pos.y, Z - S.Pos.z).Rotated(Qi) + K.Com;
	const V3 D = V3(0, 1, 0).Rotated(Qi);
	const double o[3] = {O.x, O.y, O.z}, d[3] = {D.x, D.y, D.z}, lo[3] = {Lo.x, Lo.y, Lo.z}, hi[3] = {Hi.x, Hi.y, Hi.z};
	double In = -std::numeric_limits<double>::infinity(), Out = std::numeric_limits<double>::infinity();
	for (int i = 0; i < 3; i++)
	{
		if (std::fabs(d[i]) < 1e-9)
		{
			if (o[i] < lo[i] || o[i] > hi[i]) return false;
			continue;
		}
		const double a = (lo[i] - o[i]) / d[i], b = (hi[i] - o[i]) / d[i];
		In = std::max(In, std::min(a, b));
		Out = std::min(Out, std::max(a, b));
	}
	if (In > Out || Out < 0) return false;
	H = In - 1;
	return true;
}

bool BagSpot(const LiftBagTuning& T, const BagBody& Box, const TruckSim& Sim, const TruckState& S, double Fx, double Fz, double& X, double& Z, double& Yaw)
{
	const TruckKit& K = Sim.Kit();
	const V3 Up = V3(0, 1, 0).Rotated(S.Rot);
	if (Up.y > 0.8) return false;
	// The way across the ground the bag lifts towards: her roof's, or on her roof the side nearer the player.
	V3 D(Up.x, 0, Up.z);
	if (Up.y < -0.6 || D.Length() < 0.3)
	{
		const V3 R = V3(1, 0, 0).Rotated(S.Rot);
		D = V3(R.x, 0, R.z);
		if (D.Length() < 1e-3) return false;
		if (D.Dot(V3(Fx - S.Pos.x, 0, Fz - S.Pos.z)) < 0) D = -D;
	}
	D = D.Normalized();
	// Her body's edge that way (the box round her, as BodyAbove).
	const V3 Lo = Box.Lo, Hi = Box.Hi;
	// Just past her middle that way: lifted there she pivots on her far edge (her wheels lying over) and comes up most for
	// the bag's height (under her far edge a bag no taller than it is tips her only part way); on her middle's other side
	// she would pivot the other way, onto her roof. Never past her edge that way.
	double Edge = -1e9, Pivot = 1e9;
	for (int c = 0; c < 8; c++)
	{
		const V3 P((c & 1) ? Hi.x : Lo.x, (c & 2) ? Hi.y : Lo.y, (c & 4) ? Hi.z : Lo.z);
		const double A = (P - K.Com).Rotated(S.Rot).Dot(D);
		Edge = std::max(Edge, A);
		Pivot = std::min(Pivot, A);
	}
	const double At = std::max(0.0, std::min(T.SpotPastMiddle, Edge - 0.25));
	X = S.Pos.x + D.x * At;
	Z = S.Pos.z + D.z * At;
	// Along her length.
	const V3 F = V3(0, 0, -1).Rotated(S.Rot);
	Yaw = std::atan2(F.x, F.z);
	return true;
}

double ExhaustFlow(const LiftBagTuning& T, const TruckState& S, double P)
{
	if (!S.Engine.Running || S.Engine.Rpm <= 0) return 0;
	const int Cyl = S.Spec ? S.Spec->Engine.Cylinders : 6;
	// (A four-stroke: half its turns blow out.)
	const double Swept = Cyl * T.Cylinder * (S.Engine.Rpm / 60) * 0.5;
	return Swept * std::max(0.0, 1 - P / T.EngineMost);
}

double PumpFlow(const LiftBagTuning& T, double P) { return T.PumpRate * std::max(0.0, 1 - P / T.PumpMost); }

void StepBag(const LiftBagTuning& T, LiftBag& Bag, double Dt, double Inflow, const ITerrain& Ground, const std::vector<BagTruck>& Trucks)
{
	double Gas = Bag.Gas;
	if (Inflow > 0) Gas += Inflow * Dt;
	// Nothing on its hose: its valve is open, its gas goes, and what it held comes down.
	else if (Bag.Feed == EBagFeed::None) Gas *= std::max(0.0, 1 - T.Vent * Dt);
	Gas = std::max(0.0, Gas);
	// Where a body is over it, the bag rises to meet it; free, it is a round tube.
	const double Ux = std::sin(Bag.Yaw), Uz = std::cos(Bag.Yaw);
	for (int i = 0; i < 3; i++) Bag.Ground[i] = Ground.Height(Bag.X + Ux * BagAlong[i] * T.Length, Bag.Z + Uz * BagAlong[i] * T.Length);
	double Y = T.Diameter;
	for (const BagTruck& Tr : Trucks)
	{
		if (!Tr.S || !Tr.Sim || std::fabs(Tr.S->Pos.x - Bag.X) > 12 || std::fabs(Tr.S->Pos.z - Bag.Z) > 12) continue;
		for (int i = 0; i < 3; i++)
		{
			const double X = Bag.X + Ux * BagAlong[i] * T.Length, Z = Bag.Z + Uz * BagAlong[i] * T.Length;
			double H = 0;
			if (!BodyAbove(BoxFor(Tr.Box, Bag), *Tr.Sim, *Tr.S, X, Z, Bag.Ground[i], H) || H > T.Diameter) continue;
			Y = std::min(Y, H);
		}
	}
	// Slack, the bag only rises as far as its gas fills it (no pressure); with more, round and pressed.
	const double Full = T.Length * BagSection(T, T.Diameter).Area;
	double Free = T.Diameter;
	if (Gas < Full)
	{
		double Lo = T.Flat, Hi = T.Diameter;
		for (int i = 0; i < 24; i++)
		{
			const double Mid = (Lo + Hi) / 2;
			if (T.Length * BagSection(T, Mid).Area < Gas) Lo = Mid;
			else Hi = Mid;
		}
		Free = Lo;
	}
	Y = std::max(T.Flat, std::min(Y, Free));
	// (Under her on her wheels, it lifts her chassis no more than UnderMost: its sides, not round, hold it there.)
	if (Bag.Under) Y = std::min(Y, std::max(T.Flat, T.UnderMost));
	// The relief valve: no more than Relief over the air in what it holds now.
	const double V = T.Length * BagSection(T, Y).Area;
	Gas = std::min(Gas, V * (P0 + T.Relief) / P0);
	Bag.Gas = Gas;
	Bag.Lift = Y;
	// (The readout: what it would push with on whatever is down on it.)
	const bool bOn = Y < Free - 1e-3 || Y < (Bag.Under ? T.UnderMost : T.Diameter) - 1e-3;
	Bag.Load = bOn ? BagPressure(T, Gas, Y) * T.Length * BagSection(T, Y).Flat : 0;
}

void BagPush(const LiftBagTuning& T, const LiftBag& Bag, const BagBody& Box, const TruckSim& Sim, const TruckState& S, std::vector<OutsideForce>& Out)
{
	if (Bag.Gas <= 0 || std::fabs(S.Pos.x - Bag.X) > 12 || std::fabs(S.Pos.z - Bag.Z) > 12) return;
	const double Ux = std::sin(Bag.Yaw), Uz = std::cos(Bag.Yaw);
	struct Hit
	{
		double X, Z, G, H;
	};
	Hit Hits[3];
	int N = 0;
	double Y = T.Diameter;
	for (int i = 0; i < 3; i++)
	{
		const double X = Bag.X + Ux * BagAlong[i] * T.Length, Z = Bag.Z + Uz * BagAlong[i] * T.Length;
		const double G = Bag.Ground[i];
		double H = 0;
		if (!BodyAbove(BoxFor(Box, Bag), Sim, S, X, Z, G, H) || H > T.Diameter) continue;
		Hits[N++] = {X, Z, G, H};
		Y = std::min(Y, H);
	}
	if (N == 0) return;
	// (Her as she stands this small step against the gas the bag held at the tick: it may not rise past what its gas fills.)
	Y = std::max(T.Flat, std::min(Y, Bag.Lift + 0.05));
	const double P = BagPressure(T, Bag.Gas, Y);
	const double Force = P * T.Length * BagSection(T, Y).Flat;
	if (Force <= 0) return;
	int On = 0;
	for (int i = 0; i < N; i++)
		if (Hits[i].H <= Y + 0.03) On++;
	if (On == 0) return;
	for (int i = 0; i < N; i++)
	{
		const Hit& O = Hits[i];
		if (O.H > Y + 0.03) continue;
		const V3 At(O.X, O.G + std::max(T.Flat, O.H), O.Z);
		const V3 Vel = -((At - S.Pos).Cross(S.AngVel)) + S.Vel;
		double Share = Force / On;
		// (Under her on her wheels: its sides come taut as it nears UnderMost high, so it holds her up there, steady,
		// however hard it is blown, rather than throwing her off it.)
		if (Bag.Under) Share *= Clamp((T.UnderMost - O.H) / 0.12, 0.0, 1.0);
		const double Up = std::max(0.0, Share - T.Damping * Vel.y);
		// (Its rubber holds her against sliding off it.)
		const double Most = T.Grip * Up;
		const double Fx = Clamp(-4000 * Vel.x, -Most, Most), Fz = Clamp(-4000 * Vel.z, -Most, Most);
		Out.push_back({V3(Fx, Up, Fz), At});
	}
}
} // namespace DeadIronSim
