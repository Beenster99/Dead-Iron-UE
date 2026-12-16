#include "Upgrades/Upgrades.h"

#include "Vehicle/SimJson.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>

namespace DeadIronUpgrades
{
namespace
{
std::vector<std::string> Strings(const DeadIronSim::Json* J)
{
	std::vector<std::string> Out;
	if (J && J->IsArray())
		for (const DeadIronSim::Json& E : J->A)
			if (E.T == DeadIronSim::Json::Type::String) Out.push_back(E.S);
	return Out;
}

int StageIndex(const std::string& S)
{
	// "c0".."c5"; anything else after them.
	return (S.size() == 2 && S[0] == 'c' && S[1] >= '0' && S[1] <= '9') ? S[1] - '0' : 99;
}
} // namespace

bool FCatalogue::ReadText(const std::string& Text, std::string* Error)
{
	DeadIronSim::Json J;
	if (!DeadIronSim::Json::Parse(Text, J, Error)) return false;
	return Read(J, Error);
}

void FCatalogue::Reprice(double Prices)
{
	for (FUpgrade& U : List)
		if (U.ListPrice > 0) U.Price = std::max(1, static_cast<int>(std::lround(U.ListPrice * Prices)));
}

bool FCatalogue::Read(const DeadIronSim::Json& J, std::string* Error)
{
	auto Fail = [&](const std::string& Why) {
		if (Error) *Error = Why;
		List.clear();
		return false;
	};
	List.clear();
	Stages.clear();
	if (const DeadIronSim::Json* S = J.Get("stages"))
		for (const auto& KV : S->O) Stages.emplace_back(KV.first, KV.second.S);
	const DeadIronSim::Json* U = J.Get("upgrades");
	if (!U || !U->IsArray()) return Fail("no \"upgrades\" list");
	std::map<std::string, size_t> Seen;
	for (const DeadIronSim::Json& E : U->A)
	{
		FUpgrade Up;
		Up.Id = E.Str("id");
		Up.Name = E.Str("name");
		Up.Group = E.Str("group");
		Up.Gives = E.Str("gives");
		Up.Stage = E.Str("stage", "c0");
		Up.Price = int(E.Num("price"));
		Up.bBuilt = E.Bool("built");
		Up.bStandard = E.Bool("standard");
		Up.Needs = Strings(E.Get("needs"));
		Up.Taps = Strings(E.Get("taps"));
		Up.Use = E.Str("use");
		Up.bHolds = E.Bool("holds");
		Up.bFirm = E.Bool("firm");
		Up.Unlocks = E.Str("unlocks");
		Up.Stores = Strings(E.Get("stores"));
		Up.bTapBeside = E.Bool("tapBeside");
		if (const DeadIronSim::Json* B = E.Get("boost"))
		{
			Up.BoostWhat = B->Str("what");
			Up.BoostX = B->Num("x", 1.0);
			Up.BoostReach = B->Num("reach", 0.0);
			Up.bBoostAir = B->Bool("air", false);
		}
		if (const DeadIronSim::Json* L = E.Get("light"))
		{
			Up.bHasLight = true;
			Up.Light.On = L->Str("on");
			Up.Light.Lumens = L->Num("lumens");
			Up.Light.Cone = L->Num("cone", 60.0);
			Up.Light.Pitch = L->Num("pitch", -90.0);
			Up.Light.bSwitched = L->Bool("switched", true);
			Up.Light.Switch = L->Str("switch");
			Up.Light.bFlicker = L->Bool("flicker", false);
			if (const DeadIronSim::Json* O = L->Get("offset"))
				for (size_t i = 0; i < 3; i++) Up.Light.Offset[i] = O->At(i);
			if (const DeadIronSim::Json* C = L->Get("colour"))
				for (size_t i = 0; i < 3; i++) Up.Light.Colour[i] = C->At(i, 1.0);
		}
		if (Up.Id.empty() || Up.Name.empty()) return Fail("an upgrade with no id or name");
		if (Seen.count(Up.Id)) return Fail("two upgrades called " + Up.Id);
		if (Up.Price <= 0 && !Up.bStandard) return Fail(Up.Id + ": no price");
		if (Up.BoostWhat.size() && (Up.BoostX <= 1.0 || Up.BoostReach <= 0.0)) return Fail(Up.Id + ": a boost needs x over 1 and a reach");
		Seen[Up.Id] = List.size();
		Up.ListPrice = Up.Price;
		List.push_back(Up);
	}
	for (const FUpgrade& Up : List)
		for (const std::string& N : Up.Needs)
		{
			auto It = Seen.find(N);
			if (It == Seen.end()) return Fail(Up.Id + " needs " + N + ", which isn't an upgrade");
			const FUpgrade& Need = List[It->second];
			if (StageIndex(Need.Stage) > StageIndex(Up.Stage)) return Fail(Up.Id + " needs " + N + ", which comes at a later stage");
			if (Up.bBuilt && !Need.bBuilt) return Fail(Up.Id + " is on sale but needs " + N + ", which isn't");
		}
	// No cycles: every upgrade's needs come to an end.
	for (const FUpgrade& Up : List)
	{
		std::vector<std::string> Todo(Up.Needs);
		std::set<std::string> Walked;
		while (!Todo.empty())
		{
			const std::string N = Todo.back();
			Todo.pop_back();
			if (N == Up.Id) return Fail(Up.Id + " needs itself (its needs go round in a circle)");
			if (!Walked.insert(N).second) continue;
			for (const std::string& M : List[Seen[N]].Needs) Todo.push_back(M);
		}
	}
	return true;
}

const FUpgrade* FCatalogue::Find(const std::string& Id) const
{
	for (const FUpgrade& U : List)
		if (U.Id == Id) return &U;
	return nullptr;
}

std::string FCatalogue::StageWords(const std::string& Stage) const
{
	for (const auto& S : Stages)
		if (S.first == Stage) return S.second;
	return "later";
}

std::vector<std::string> FCatalogue::Groups() const
{
	std::vector<std::string> Out;
	for (const FUpgrade& U : List)
	{
		bool bHave = false;
		for (const std::string& G : Out) bHave = bHave || G == U.Group;
		if (!bHave) Out.push_back(U.Group);
	}
	return Out;
}

EWhy FOwned::CanBuy(const FCatalogue& C, const std::string& Id, int Purse, std::string* Say) const
{
	auto Out = [&](EWhy W, const std::string& S) {
		if (Say) *Say = S;
		return W;
	};
	const FUpgrade* U = C.Find(Id);
	if (!U) return Out(EWhy::Unknown, "There's no such upgrade.");
	if (Has(Id)) return Out(EWhy::Owned, "The shed has the " + U->Name + " already.");
	if (!U->bBuilt) return Out(EWhy::NotYet, "The " + U->Name + " comes " + C.StageWords(U->Stage) + ".");
	for (const std::string& N : U->Needs)
		if (!Has(N))
		{
			const FUpgrade* Need = C.Find(N);
			return Out(EWhy::Needs, "The " + U->Name + " needs the " + (Need ? Need->Name : N) + " first.");
		}
	if (Purse < U->Price) return Out(EWhy::Money, "Not enough money: the " + U->Name + " is " + Money(U->Price) + " and the team has " + Money(Purse) + ".");
	return Out(EWhy::Ok, "");
}

bool FOwned::Add(const FCatalogue& C, const std::string& Id)
{
	if (!C.Find(Id)) return false;
	return Set.insert(Id).second;
}

std::string FOwned::Save() const
{
	std::string Out;
	for (const std::string& Id : Set) Out += Id + "\n";
	return Out;
}

int FOwned::Load(const FCatalogue& C, const std::string& Text)
{
	Set.clear();
	std::istringstream In(Text);
	std::string Line;
	while (std::getline(In, Line))
	{
		while (!Line.empty() && (Line.back() == '\r' || Line.back() == ' ')) Line.pop_back();
		for (const auto& R : Renamed())
			if (Line == R.first) Line = R.second;
		if (!Line.empty() && C.Find(Line)) Set.insert(Line);
	}
	// (What the save held: a standard upgrade every shed has is given on top, not counted.)
	const int Loaded = int(Set.size());
	GrantStandard(C);
	return Loaded;
}

int FOwned::GrantStandard(const FCatalogue& C)
{
	int N = 0;
	for (const FUpgrade& U : C.All())
		if (U.bStandard && Set.insert(U.Id).second) N++;
	return N;
}

double FOwned::Boost(const FCatalogue& C, const std::string& What, double* Reach, std::string* By) const
{
	double Best = 1.0;
	for (const std::string& Id : Set)
	{
		const FUpgrade* U = C.Find(Id);
		if (!U || U->BoostWhat != What || U->BoostX <= Best) continue;
		Best = U->BoostX;
		if (Reach) *Reach = U->BoostReach;
		if (By) *By = U->Id;
	}
	return Best;
}

std::vector<FOwned::FBoost> FOwned::Boosts(const FCatalogue& C, const std::string& What) const
{
	std::vector<FBoost> Out;
	for (const std::string& Id : Set)
	{
		const FUpgrade* U = C.Find(Id);
		if (U && U->BoostWhat == What && U->BoostX > 1.0) Out.push_back({U->BoostX, U->BoostReach, U->Id, U->bBoostAir});
	}
	std::stable_sort(Out.begin(), Out.end(), [](const FBoost& A, const FBoost& B) { return A.X > B.X; });
	return Out;
}

std::vector<std::pair<std::string, std::string>> FOwned::Taps(const FCatalogue& C) const
{
	std::vector<std::pair<std::string, std::string>> Out;
	for (const FUpgrade& U : C.All())
		if (Has(U.Id))
			for (const std::string& K : U.Taps) Out.emplace_back(K, U.Id);
	return Out;
}

std::string FOwned::TapPlace(const FCatalogue& C, const std::string& Kind, const std::string& Upgrade) const
{
	for (const FUpgrade& U : C.All())
		if (Has(U.Id) && std::find(U.Stores.begin(), U.Stores.end(), Kind) != U.Stores.end()) return U.Id;
	return Upgrade;
}

const std::vector<std::pair<std::string, std::string>>& Renamed()
{
	static const std::vector<std::pair<std::string, std::string>> L = {
		{"weather_glass", "radio"}, {"parts_racking", "shelving_3"}};
	return L;
}

std::string Money(int Pounds)
{
	std::string N = std::to_string(Pounds < 0 ? -Pounds : Pounds);
	for (int i = int(N.size()) - 3; i > 0; i -= 3) N.insert(size_t(i), ",");
	return std::string(Pounds < 0 ? "-" : "") + "\xC2\xA3" + N;
}
} // namespace DeadIronUpgrades
