#include "Physics/Float.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"
#include "Water/Water.h"

namespace DeadIronPhysics
{
namespace
{
bool Fail(std::string* Why, const std::string& S)
{
	if (Why) *Why = S;
	return false;
}
} // namespace

double FloatTable::DensityOf(const std::string& Mat) const
{
	for (const auto& KV : Densities)
		if (KV.first == Mat) return KV.second;
	for (const auto& KV : Densities)
		if (KV.first == "steel") return KV.second;
	return 7850;
}

double FloatTable::DensityFor(const std::string& Kit, const std::string& Mat) const
{
	for (const auto& KV : KitDensities)
		if (!Kit.empty() && KV.first == Kit) return KV.second;
	return DensityOf(Mat);
}

double FloatTable::HollowOf(const std::string& Part) const
{
	// (By the place's name less its digits and side, as breakage.json matches: "wheel2", "spareWheel".)
	size_t N = Part.size();
	while (N > 0 && Part[N - 1] >= '0' && Part[N - 1] <= '9') --N;
	const std::string Base = Part.substr(0, N);
	for (const auto& KV : HollowParts)
		if (KV.first == Base) return KV.second;
	return 0;
}

bool ReadFloating(const DeadIronSim::Json& J, FloatTable& Out, std::string* Why)
{
	FloatTable T;
	T.WaterDensity = J.Num("waterDensity", T.WaterDensity);
	T.Gravity = J.Num("gravity", T.Gravity);
	T.Drag = J.Num("drag", T.Drag);
	T.LinearDrag = J.Num("linearDrag", T.LinearDrag);
	T.TurnDamping = J.Num("turnDamping", T.TurnDamping);
	T.Margin = J.Num("margin", T.Margin);
	T.Heave = J.Num("heave", T.Heave);
	if (T.Heave < 0 || T.Heave > 1.5) return Fail(Why, "floating.json: heave 0..1.5");
	if (T.WaterDensity < 900 || T.WaterDensity > 1100) return Fail(Why, "floating.json: waterDensity 900..1100 kg/m^3");
	if (T.Gravity <= 0 || T.Drag < 0 || T.LinearDrag < 0 || T.TurnDamping < 0 || T.Margin < 0) return Fail(Why, "floating.json: gravity above 0, the drags 0 or more");
	const DeadIronSim::Json* D = J.Get("densities");
	if (!D || !D->IsObject() || D->O.empty()) return Fail(Why, "floating.json: no densities");
	for (const auto& KV : D->O)
	{
		if (!(KV.second.N > 10 && KV.second.N < 25000)) return Fail(Why, "floating.json: " + KV.first + "'s density out of 10..25000 kg/m^3");
		T.Densities.push_back({KV.first, KV.second.N});
	}
	if (const DeadIronSim::Json* K = J.Get("kitDensities"); K && K->IsObject())
		for (const auto& KV : K->O)
		{
			if (!(KV.second.N > 10 && KV.second.N < 25000)) return Fail(Why, "floating.json: kitDensities " + KV.first + " out of 10..25000 kg/m^3");
			T.KitDensities.push_back({KV.first, KV.second.N});
		}
	if (const DeadIronSim::Json* H = J.Get("hollowParts"); H && H->IsObject())
		for (const auto& KV : H->O)
		{
			if (!(KV.second.N > 0 && KV.second.N <= 1)) return Fail(Why, "floating.json: hollowParts " + KV.first + " 0..1 of its box");
			T.HollowParts.push_back({KV.first, KV.second.N});
		}
	Out = T;
	return true;
}

double DisplacedVolume(double Kg, double Density, const V3& Box, double Hollow, double Litres)
{
	const double Solid = std::max(1e-6, Kg) / std::max(10.0, Density);
	double V = Solid;
	if (Hollow > 0) V = std::max(V, Box.x * Box.y * Box.z * Hollow);
	// (A can's room is air or what is in it: what is in it is already in its weight, MassOf.)
	if (Litres > 0) V = std::max(V, Litres * (1.0 + CanRoom) / 1000.0 + Solid * 0.3);
	return V;
}

FloatPush Forces(const FloatTable& T, const FloatBody& B, const DeadIronSim::IWater& W, const V3& Pos, const Quat& Rot, const V3& Vel, const V3& AngVel)
{
	FloatPush P;
	const double Least = std::max(0.05, 2.0 * std::min({B.Half.x, B.Half.y, B.Half.z}));
	const double Share = B.Volume / 8.0;
	// (The area that meets the water: a cube of its volume's face, shared between the points.)
	const double Area = std::pow(std::max(1e-6, B.Volume), 2.0 / 3.0) * 1.5 / 8.0;
	// (Bobbing: the lift's stiffness, its weight of water per metre of its least size, damped at Heave of critical.)
	const double Stiff = T.WaterDensity * T.Gravity * B.Volume / Least;
	const double HeaveC = 2.0 * T.Heave * std::sqrt(Stiff * std::max(0.05, B.Kg));
	double Wet = 0;
	for (int I = 0; I < 8; ++I)
	{
		const V3 Local((I & 1 ? 0.5 : -0.5) * B.Half.x, (I & 2 ? 0.5 : -0.5) * B.Half.y, (I & 4 ? 0.5 : -0.5) * B.Half.z);
		const V3 R = Local.Rotated(Rot);
		const V3 At = Pos + R;
		DeadIronSim::WaterHere H;
		if (!W.At(At.x, At.z, H)) continue;
		const double Under = std::clamp((H.Surface - At.y) / Least + 0.5, 0.0, 1.0);
		if (Under <= 0) continue;
		Wet += Under / 8.0;
		V3 F(0, T.WaterDensity * T.Gravity * Share * Under, 0);
		// (Drag toward the water's own speed: a thing drifts with the current, and bobbing dies away.)
		const V3 PointVel = Vel + AngVel.Cross(R);
		const V3 Rel = PointVel - V3(H.CurrentX, 0, H.CurrentZ);
		const double Speed = Rel.Length();
		const double A = Area * Under;
		F += Rel * -(T.LinearDrag * A + 0.5 * T.WaterDensity * T.Drag * A * Speed);
		F.y -= HeaveC / 8.0 * Under * Rel.y;
		P.Force += F;
		P.Torque += R.Cross(F);
	}
	// (Water stops it spinning: more for a bigger thing, and only the share of it that is under.)
	P.Torque += AngVel * -(T.TurnDamping * B.Volume * T.WaterDensity * Wet * std::max(1e-3, B.Half.LengthSq()));
	P.Wet = Wet;
	return P;
}

FloatRun RunFor(const FloatTable& T, const FloatBody& B, const DeadIronSim::IWater& W, V3 Pos, double Seconds, double Dt)
{
	V3 Vel;
	const Quat Still;
	for (double t = 0; t < Seconds; t += Dt)
	{
		const FloatPush F = Forces(T, B, W, Pos, Still, Vel, V3());
		V3 A = F.Force * (1.0 / B.Kg);
		A.y -= T.Gravity;
		Vel.AddScaled(A, Dt);
		Pos.AddScaled(Vel, Dt);
		// (The bed: it lies on the ground under the water.)
		DeadIronSim::WaterHere H;
		if (W.At(Pos.x, Pos.z, H))
		{
			const double Bed = H.Surface - H.Depth + B.Half.y;
			if (Pos.y < Bed)
			{
				Pos.y = Bed;
				if (Vel.y < 0) Vel.y = 0;
				// (Lying on the bed: friction holds a heavy thing against the current.)
				Vel.x *= 0.9;
				Vel.z *= 0.9;
			}
		}
	}
	FloatRun R;
	R.Pos = Pos;
	R.Vel = Vel;
	DeadIronSim::WaterHere H;
	if (W.At(Pos.x, Pos.z, H)) R.CentreUnder = H.Surface - Pos.y;
	return R;
}
} // namespace DeadIronPhysics
