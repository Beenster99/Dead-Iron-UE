#include "RecoveryTuning.h"

#include "Vehicle/SimJson.h"

#include <algorithm>

namespace DeadIronSim
{
namespace RecoveryTuningDetail
{
V3 Vec(const Json* J)
{
	return J && J->IsArray() ? V3(J->At(0), J->At(1), J->At(2)) : V3();
}
} // namespace RecoveryTuningDetail
using namespace RecoveryTuningDetail;

int RecoverySpec::Point(const std::string& Name) const
{
	for (size_t i = 0; i < TowPoints.size(); i++)
		if (TowPoints[i].Name == Name) return int(i);
	return -1;
}

bool RecoverySpec::FromJson(const Json& J, std::string* Error)
{
	if (!J.IsObject())
	{
		if (Error) *Error = "not an object";
		return false;
	}
	Kind = J.Str("id");
	Winch = WinchSpec();
	const Json* W = J.Get("winch");
	// (A kind with no winch: Dead Iron's `noWinch`, the tank.)
	Winch.Has = W && W->IsObject() && !J.Bool("noWinch");
	if (Winch.Has)
	{
		Winch.Fairlead = Vec(W->Get("fairlead"));
		Winch.HookRest = Vec(W->Get("hookRest"));
		Winch.MaxCable = W->Num("maxCable", Winch.MaxCable);
		Winch.MinCable = W->Num("minCable", Winch.MinCable);
		Winch.Speed = W->Num("speed", Winch.Speed);
		Winch.SpeedRpm = W->Num("speedRpm", Winch.SpeedRpm);
		Winch.Pull = W->Num("pull", Winch.Pull);
		Winch.Stiffness = W->Num("stiffness", Winch.Stiffness);
		Winch.Damping = W->Num("damping", Winch.Damping);
		Winch.HookReach = W->Num("hookReach", Winch.HookReach);
		Winch.Efficiency = W->Num("efficiency", Winch.Efficiency);
		Winch.Electric = W->Num("electric", 0) > 0.5;
		Winch.ElectricSpeed = W->Num("electricSpeed", Winch.ElectricSpeed);
		Winch.Drain = W->Num("drain", Winch.Drain);
		Winch.Tug = W->Str("drive") == "tug";
		Winch.PonySpeed = W->Num("pony", 0);
		Winch.HandSpeed = W->Num("hand", 0);
	}
	HasRear = false;
	SecondAtFront = false;
	RearWinch = WinchSpec();
	const Json* R = J.Get("rearWinch");
	if (R && R->IsObject() && R->Num("on", 0) > 0.5 && !J.Bool("noWinch"))
	{
		HasRear = true;
		SecondAtFront = R->Num("front", 0) > 0.5;
		RearWinch.Has = true;
		RearWinch.Fairlead = Vec(R->Get("fairlead"));
		RearWinch.HookRest = Vec(R->Get("hookRest"));
		RearWinch.MaxCable = R->Num("maxCable", 30);
		RearWinch.Speed = R->Num("speed", RearWinch.Speed);
		RearWinch.SpeedRpm = R->Num("speedRpm", RearWinch.SpeedRpm);
		RearWinch.Pull = R->Num("pull", RearWinch.Pull);
	}
	TowPoints.clear();
	// (Dead Iron's object keeps its keys in the order written; the JSON reader sorts them. Order matters only to which is offered first.)
	if (const Json* T = J.Get("towPoints"))
		for (const auto& KV : T->O) TowPoints.push_back({KV.first, Vec(&KV.second)});
	return true;
}

bool RecoverySpec::LoadFile(const std::string& Path, RecoverySpec& Out, std::string* Error)
{
	Json J;
	return Json::ParseFile(Path, J, Error) && Out.FromJson(J, Error);
}

const std::map<std::string, int>& KitTuning::KitOf(const std::string& Kind) const
{
	const auto It = Loadout.find(Kind);
	return It != Loadout.end() ? It->second : PerTruck;
}

bool KitTuning::Given(const std::string& Piece) const
{
	if (!DropNotGiven) return true;
	for (const std::string& N : NotGiven)
		if (N == Piece) return false;
	return true;
}

int KitTuning::StartWith(const std::string& Kind, const std::string& Piece) const
{
	const auto& Counts = KitOf(Kind);
	const auto It = Counts.find(Piece);
	int N = It == Counts.end() || !Given(Piece) ? 0 : It->second;
	if (DropNotGiven)
		if (const auto E = EveryTruck.find(Piece); E != EveryTruck.end()) N = std::max(N, E->second);
	return N;
}

bool KitTuning::FromJson(const Json& J, std::string* Error)
{
	if (!J.IsObject())
	{
		if (Error) *Error = "not an object";
		return false;
	}
	if (const Json* P = J.Get("plank"))
	{
		auto& p = Plank;
		p.Mass = P->Num("mass", p.Mass), p.Length = P->Num("length", p.Length), p.Width = P->Num("width", p.Width), p.Thick = P->Num("thick", p.Thick);
		p.Mu = P->Num("mu", p.Mu), p.Soft = P->Num("soft", p.Soft), p.Spread = P->Num("spread", p.Spread), p.Creep = P->Num("creep", p.Creep);
		p.MaxSink = P->Num("maxSink", p.MaxSink), p.GroundLoad = P->Num("groundLoad", p.GroundLoad), p.BridgeLoad = P->Num("bridgeLoad", p.BridgeLoad);
		p.Gap = P->Num("gap", p.Gap), p.CrackRate = P->Num("crackRate", p.CrackRate), p.FatigueFrom = P->Num("fatigueFrom", p.FatigueFrom), p.Fatigue = P->Num("fatigue", p.Fatigue);
	}
	if (const Json* S = J.Get("strap"))
	{
		auto& s = Strap;
		s.Mass = S->Num("mass", s.Mass), s.Rating = S->Num("rating", s.Rating), s.Worn = S->Num("worn", s.Worn), s.FatigueFrom = S->Num("fatigueFrom", s.FatigueFrom);
		s.Fray = S->Num("fray", s.Fray), s.ReeveReach = S->Num("reeveReach", s.ReeveReach), s.RigReach = S->Num("rigReach", s.RigReach);
	}
	if (const Json* R = J.Get("rope"))
	{
		auto& r = Rope;
		r.Mass = R->Num("mass", r.Mass), r.Length = R->Num("length", r.Length), r.Stiffness = R->Num("stiffness", r.Stiffness), r.Damping = R->Num("damping", r.Damping);
		r.Strength = R->Num("strength", r.Strength), r.Worn = R->Num("worn", r.Worn), r.FrayFrom = R->Num("frayFrom", r.FrayFrom), r.Fray = R->Num("fray", r.Fray), r.HookReach = R->Num("hookReach", r.HookReach);
	}
	if (const Json* S = J.Get("shovel"))
	{
		auto& s = Shovel;
		s.Mass = S->Num("mass", s.Mass), s.Depth = S->Num("depth", s.Depth), s.Radius = S->Num("radius", s.Radius), s.Stroke = S->Num("stroke", s.Stroke);
		s.DigReach = S->Num("digReach", s.DigReach), s.ThrowReach = S->Num("throwReach", s.ThrowReach);
	}
	if (const Json* P = J.Get("puller"))
	{
		auto& w = Puller;
		w.Mass = P->Num("mass", w.Mass), w.Rated = P->Num("rated", w.Rated), w.Shear = P->Num("shear", w.Shear), w.Stroke = P->Num("stroke", w.Stroke);
		w.StrokeTime = P->Num("strokeTime", w.StrokeTime), w.Cable = P->Num("cable", w.Cable), w.MinCable = P->Num("minCable", w.MinCable);
		w.Stiffness = P->Num("stiffness", w.Stiffness), w.Damping = P->Num("damping", w.Damping), w.Strength = P->Num("strength", w.Strength);
		w.DeskStroke = P->Num("deskStroke", w.DeskStroke);
	}
	PerTruck.clear();
	if (const Json* P = J.Get("perTruck"))
		for (const auto& KV : P->O) PerTruck[KV.first] = int(KV.second.N);
	NotGiven.clear();
	if (const Json* N = J.Get("notGiven"); N && N->IsArray())
		for (const Json& V : N->A)
			if (V.T == Json::Type::String) NotGiven.push_back(V.S);
	EveryTruck.clear();
	if (const Json* E = J.Get("everyTruck"))
		for (const auto& KV : E->O) EveryTruck[KV.first] = int(KV.second.N);
	Loadout.clear();
	if (const Json* L = J.Get("loadout"))
		for (const auto& Kind : L->O)
			for (const auto& KV : Kind.second.O) Loadout[Kind.first][KV.first] = int(KV.second.N);
	if (const Json* A = J.Get("anchorHeight"))
	{
		PostHeight = A->Num("post", PostHeight);
		TreeHeight = A->Num("tree", TreeHeight);
	}
	StaticSink = J.Num("staticSink", StaticSink);
	return true;
}

bool KitTuning::LoadFile(const std::string& Path, KitTuning& Out, std::string* Error)
{
	Json J;
	return Json::ParseFile(Path, J, Error) && Out.FromJson(J, Error);
}
} // namespace DeadIronSim
