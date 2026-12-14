#include "Loop/Scarcity.h"

#include <algorithm>

#include "Shop/Catalogue.h"
#include "Vehicle/SimJson.h"

namespace DeadIronLoop
{
namespace
{
const char* const kWords[] = {"common", "uncommon", "rare", "findOnly"};

std::vector<std::string> Strings(const DeadIronSim::Json* J, const std::vector<std::string>& Fallback)
{
	if (!J || !J->IsArray()) return Fallback;
	std::vector<std::string> Out;
	for (const DeadIronSim::Json& E : J->A)
		if (E.T == DeadIronSim::Json::Type::String && !E.S.empty()) Out.push_back(E.S);
	return Out;
}

bool AnyMatch(const std::vector<std::string>& Patterns, const std::string& Place)
{
	for (const std::string& P : Patterns)
		if (DeadIronShop::Matches(P, Place)) return true;
	return false;
}
} // namespace

const char* RarityWord(ERarity R) { return int(R) < int(ERarity::Count) ? kWords[int(R)] : "common"; }

bool RarityOf(const std::string& Word, ERarity& Out)
{
	for (int I = 0; I < int(ERarity::Count); ++I)
		if (Word == kWords[I])
		{
			Out = ERarity(I);
			return true;
		}
	return false;
}

ScarcityTuning::ScarcityTuning()
{
	Rules[int(ERarity::Common)] = {0.94, 1.0, 1.0, 1, 1.0, "easy to come by"};
	Rules[int(ERarity::Uncommon)] = {0.5, 0.6, 0.7, 3, 1.15, "not always to be had"};
	Rules[int(ERarity::Rare)] = {0.12, 0.25, 0.35, 8, 1.4, "hard to come by"};
	Rules[int(ERarity::FindOnly)] = {0.0, 0.1, 0.2, 12, 1.8, "never made new now: found, or made to order"};
	Kinds = {{"scout", ERarity::Common}, {"wayfarer", ERarity::Common}, {"ranger", ERarity::Common}, {"boxtrailer", ERarity::Common},
		{"carrier", ERarity::Uncommon}, {"drover", ERarity::Uncommon}, {"surveyor", ERarity::Uncommon},
		{"colossus", ERarity::Rare}, {"sixty", ERarity::Rare}, {"thane", ERarity::Rare}};
}

void ScarcityTuning::Read(const DeadIronSim::Json& J)
{
	if (const DeadIronSim::Json* B = J.Get("big"))
	{
		BigPlaces = Strings(B->Get("places"), BigPlaces);
		BigGroups = Strings(B->Get("groups"), BigGroups);
		Never = Strings(B->Get("never"), Never);
		GroupMinKg = B->Num("groupMinKg", GroupMinKg);
	}
	if (const DeadIronSim::Json* R = J.Get("rarities"))
		for (int I = 0; I < int(ERarity::Count); ++I)
			if (const DeadIronSim::Json* E = R->Get(kWords[I]))
			{
				RarityRule& Ru = Rules[I];
				Ru.NewIn = std::clamp(E->Num("newIn", Ru.NewIn), 0.0, 1.0);
				Ru.ReconBy = std::max(0.0, E->Num("reconBy", Ru.ReconBy));
				Ru.UsedBy = std::max(0.0, E->Num("usedBy", Ru.UsedBy));
				Ru.OrderDays = std::max(1, int(E->Num("orderDays", Ru.OrderDays)));
				Ru.Premium = std::max(1.0, E->Num("premium", Ru.Premium));
				Ru.Words = E->Str("words", Ru.Words);
			}
	if (const DeadIronSim::Json* K = J.Get("kinds"); K && K->IsObject())
		for (const auto& KV : K->O)
		{
			ERarity R;
			if (RarityOf(KV.second.S, R) && R != ERarity::FindOnly) Kinds[KV.first] = R;
		}
	ERarity U;
	if (RarityOf(J.Str("unknownKind"), U)) Unknown = U;
}

void ScarcityTuning::ReadKinds(const DeadIronSim::Json& KindsFile)
{
	const DeadIronSim::Json* K = KindsFile.Get("kinds");
	if (!K || !K->IsObject()) return;
	for (const auto& KV : K->O)
	{
		ERarity R;
		if (RarityOf(KV.second.Str("rarity"), R) && R != ERarity::FindOnly) Kinds[KV.first] = R;
		if (const DeadIronSim::Json* F = KV.second.Get("findOnly")) FindOnly[KV.first] = F->B || F->N != 0.0;
	}
}

ERarity ScarcityTuning::RarityOfKind(const std::string& Kind) const
{
	const auto F = FindOnly.find(Kind);
	if (F != FindOnly.end() && F->second) return ERarity::FindOnly;
	const auto It = Kinds.find(Kind);
	return It == Kinds.end() ? Unknown : It->second;
}

bool ScarcityTuning::IsBig(const std::string& Place, const std::string& Group, double Kg) const
{
	if (Place.empty() || AnyMatch(Never, Place)) return false;
	if (AnyMatch(BigPlaces, Place)) return true;
	return Kg >= GroupMinKg && std::find(BigGroups.begin(), BigGroups.end(), Group) != BigGroups.end();
}

const RarityRule* ScarcityTuning::ScarceRule(const std::string& Kind, const std::string& Place, const std::string& Group, double Kg) const
{
	if (!IsBig(Place, Group, Kg)) return nullptr;
	const ERarity R = RarityOfKind(Kind);
	return R == ERarity::Common ? nullptr : &Rule(R);
}

std::string DaysWords(int Days) { return Days <= 1 ? std::string("a day") : "about " + std::to_string(Days) + " days"; }

std::string SupplyLine(const RarityRule& R, bool bBig)
{
	if (!bBig) return std::string();
	return "Supply: " + R.Words + " (an order takes " + DaysWords(R.OrderDays) + ")";
}
} // namespace DeadIronLoop
