#include "Physics/PhysicsData.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronPhysics
{
const Material* Table::FindMaterial(const std::string& Name) const
{
	for (const Material& M : Materials)
		if (M.Name == Name) return &M;
	return nullptr;
}

const Rope* Table::FindRope(const std::string& Name) const
{
	for (const Rope& R : Ropes)
		if (R.Name == Name) return &R;
	return nullptr;
}

namespace
{
bool In(double V, double Lo, double Hi) { return V >= Lo && V <= Hi; }
bool Fail(std::string* Why, const std::string& S)
{
	if (Why) *Why = S;
	return false;
}
} // namespace

bool ReadMaterials(const DeadIronSim::Json& J, Table& Out, std::string* Why)
{
	Out.Materials.clear();
	const DeadIronSim::Json* Ms = J.Get("materials");
	if (!Ms || !Ms->IsObject() || Ms->Size() == 0) return Fail(Why, "no \"materials\"");
	for (const auto& It : Ms->O)
	{
		Material M;
		M.Name = It.first;
		M.Friction = It.second.Num("friction", -1);
		M.Static = It.second.Num("static", M.Friction);
		M.Bounce = It.second.Num("bounce", -1);
		if (!In(M.Friction, 0.0, 2.0)) return Fail(Why, M.Name + ": friction must be 0..2");
		if (!In(M.Static, M.Friction, 2.0)) return Fail(Why, M.Name + ": static friction must be at least its sliding friction, at most 2");
		if (!In(M.Bounce, 0.0, 1.0)) return Fail(Why, M.Name + ": bounce must be 0..1");
		Out.Materials.push_back(M);
	}
	return true;
}

bool ReadRopes(const DeadIronSim::Json& J, Table& Out, std::string* Why)
{
	Out.Ropes.clear();
	const DeadIronSim::Json* Rs = J.Get("ropes");
	if (!Rs || !Rs->IsObject() || Rs->Size() == 0) return Fail(Why, "no \"ropes\"");
	for (const auto& It : Rs->O)
	{
		const DeadIronSim::Json& V = It.second;
		Rope R;
		R.Name = It.first;
		R.DiaCm = V.Num("diaCm", -1);
		R.KgPerM = V.Num("kgPerM", -1);
		R.BeadCm = V.Num("beadCm", -1);
		R.MaxBeads = int(V.Num("maxBeads", -1));
		R.Stretch = V.Num("stretch", -1);
		R.BreakKn = V.Num("breakKn", -1);
		R.bFlat = V.Bool("flat", false);
		R.Model = V.Str("model");
		R.Material = V.Str("material");
		if (const DeadIronSim::Json* C = V.Get("colour"))
			for (size_t i = 0; i < 3; i++) R.Colour[i] = C->At(i, 0.2);
		if (!In(R.DiaCm, 0.2, 15.0)) return Fail(Why, R.Name + ": diaCm must be 0.2..15");
		if (!In(R.KgPerM, 0.01, 20.0)) return Fail(Why, R.Name + ": kgPerM must be 0.01..20");
		if (!In(R.BeadCm, 5.0, 200.0)) return Fail(Why, R.Name + ": beadCm must be 5..200");
		if (R.MaxBeads < MinBeads || R.MaxBeads > 128) return Fail(Why, R.Name + ": maxBeads must be 3..128");
		if (!In(R.Stretch, 0.001, 0.5)) return Fail(Why, R.Name + ": stretch must be 0.001..0.5");
		if (!In(R.BreakKn, 0.1, 2000.0)) return Fail(Why, R.Name + ": breakKn must be 0.1..2000");
		if (R.Model.empty()) return Fail(Why, R.Name + ": no model");
		if (R.Material.rfind("/Game/", 0) != 0) return Fail(Why, R.Name + ": material must be a /Game path");
		Out.Ropes.push_back(R);
	}
	return true;
}

int BeadsFor(const Rope& R, double LengthM)
{
	const double N = std::ceil(std::max(0.0, LengthM) * 100.0 / std::max(1.0, R.BeadCm)) + 1.0;
	return int(std::clamp(N, double(MinBeads), double(std::max(MinBeads, R.MaxBeads))));
}

double LinkCm(double LengthM, int Beads)
{
	return std::max(0.5, LengthM * 100.0 / double(std::max(1, Beads - 1)));
}

double BeadKg(const Rope& R, double LengthM, int Beads)
{
	return std::max(0.1, R.KgPerM * std::max(0.0, LengthM) / double(std::max(1, Beads)));
}

double Stiffness(const Rope& R, double LengthM)
{
	return R.BreakKn * 1000.0 / (R.Stretch * std::max(0.1, LengthM));
}

double StretchUnder(const Rope& R, double LengthM, double PullN)
{
	if (PullN <= 0.0) return 0.0;
	return std::min(PullN / Stiffness(R, LengthM), R.Stretch * std::max(0.1, LengthM));
}

bool Breaks(const Rope& R, double PullN, double Wear)
{
	const double W = std::clamp(Wear, 0.0, 1.0);
	return PullN >= R.BreakKn * 1000.0 * (1.0 - 0.5 * W);
}

double CollideRadiusCm(const Rope& R)
{
	return std::max(1.0, R.DiaCm * (R.bFlat ? 0.25 : 0.5));
}
} // namespace DeadIronPhysics
