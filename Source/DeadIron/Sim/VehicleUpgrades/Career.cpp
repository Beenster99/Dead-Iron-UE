#include "VehicleUpgrades/Career.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronVehicleUpgrades
{
namespace
{
std::vector<std::string> StringsOf(const Json* L)
{
	std::vector<std::string> Out;
	if (L && L->IsArray())
		for (const Json& E : L->A) Out.push_back(E.S);
	return Out;
}

bool Split(const std::string& Term, std::string& Kind, std::string& Value)
{
	const size_t C = Term.find(':');
	if (C == std::string::npos) return false;
	Kind = Term.substr(0, C);
	Value = Term.substr(C + 1);
	return true;
}

int TierAtRep(const DeadIronContracts::Tuning& T, double Rep)
{
	int Tier = 1;
	for (size_t i = 0; i < T.TierAt.size(); i++)
		if (Rep >= T.TierAt[i]) Tier = int(i) + 1;
	return Tier;
}
} // namespace

bool CareerSpec::Load(const Json& J, std::string* Error)
{
	WorkShare = J.Num("workShare", WorkShare);
	TravelHours = J.Num("travelHours", TravelHours);
	Caps.clear();
	Needs.clear();
	if (const Json* C = J.Get("caps"); C && C->IsObject())
		for (const auto& KV : C->O) Caps[KV.first] = StringsOf(&KV.second);
	if (const Json* N = J.Get("needs"); N && N->IsObject())
		for (const auto& KV : N->O)
			if (KV.second.IsArray())
				for (const Json& Alt : KV.second.A) Needs[KV.first].push_back(StringsOf(&Alt));
	Fleet = StringsOf(J.Get("fleet"));
	Start = StringsOf(J.Get("start"));
	if (const Json* L = J.Get("limits"))
	{
		MostHours = L->Num("hours");
		MostWait = L->Num("waitHours");
		LevelHours.clear();
		if (const Json* H = L->Get("levels"); H && H->IsObject())
			for (const auto& KV : H->O) LevelHours[KV.first] = KV.second.N;
	}
	if (const Json* R = J.Get("restore"))
	{
		PartsShare = R->Num("partsShare", PartsShare);
		HoursBase = R->Num("hoursBase", HoursBase);
		HoursPer1000 = R->Num("hoursPer1000", HoursPer1000);
	}
	if (Fleet.empty())
	{
		if (Error) *Error = "career.json: no fleet";
		return false;
	}
	return true;
}

bool CanDo(const CareerSpec& Spec, const Have& H, const std::string& Type)
{
	const auto It = Spec.Needs.find(Type);
	if (It == Spec.Needs.end()) return H.Trucks > 0;
	for (const std::vector<std::string>& Alt : It->second)
	{
		bool bAll = true;
		for (const std::string& Term : Alt)
		{
			std::string K, V;
			if (!Split(Term, K, V)) bAll = false;
			else if (K == "kind") bAll = bAll && H.Kinds.count(V) > 0;
			else if (K == "upg") bAll = bAll && H.Ups.count(V) > 0;
			else if (K == "trucks") bAll = bAll && H.Trucks >= std::atoi(V.c_str());
			else if (K == "cap")
			{
				const auto C = Spec.Caps.find(V);
				bool bAny = false;
				if (C != Spec.Caps.end())
					for (const std::string& U : C->second) bAny = bAny || H.Ups.count(U) > 0;
				bAll = bAll && bAny;
			}
			else bAll = false;
		}
		if (bAll) return true;
	}
	return false;
}

int TierToDo(const CareerSpec& Spec, const Book& Upgrades, const std::string& Type)
{
	const auto It = Spec.Needs.find(Type);
	if (It == Spec.Needs.end()) return 1;
	int Best = 0;
	for (const std::vector<std::string>& Alt : It->second)
	{
		int Tier = 1;
		for (const std::string& Term : Alt)
		{
			std::string K, V;
			if (!Split(Term, K, V)) { Tier = 0; break; }
			if (K == "upg")
			{
				const Upgrade* U = Upgrades.Find(V);
				if (!U) { Tier = 0; break; }
				Tier = std::max(Tier, U->Tier);
			}
			else if (K == "cap")
			{
				const auto C = Spec.Caps.find(V);
				int Low = 0;
				if (C != Spec.Caps.end())
					for (const std::string& Id : C->second)
						if (const Upgrade* U = Upgrades.Find(Id)) Low = Low == 0 ? U->Tier : std::min(Low, U->Tier);
				if (Low == 0) { Tier = 0; break; }
				Tier = std::max(Tier, Low);
			}
		}
		if (Tier > 0) Best = Best == 0 ? Tier : std::min(Best, Tier);
	}
	return Best;
}

const char* StyleName(Style S)
{
	switch (S)
	{
	case Style::Buy: return "buys refurbished";
	case Style::Restore: return "finds and restores";
	case Style::Mix: return "buys runners";
	}
	return "?";
}

CareerResult RunCareer(const CareerSpec& Spec, const Book& Upgrades, const std::vector<DeadIronContracts::TypeDef>& Types,
	const DeadIronContracts::Tuning& Contracts, const std::map<std::string, int>& TruckPrice, double GiveUpHours)
{
	DeadIronContracts::EconomyLevel Plain;
	Plain.StartMoney = Contracts.StartPurse;
	Plain.LateFloor = Contracts.LateFloor;
	return RunCareer(Spec, Upgrades, Types, Contracts, TruckPrice, {}, Plain, Style::Buy, 0.5, 0.08, GiveUpHours);
}

CareerResult RunCareer(const CareerSpec& Spec, const Book& Upgrades, const std::vector<DeadIronContracts::TypeDef>& Types,
	const DeadIronContracts::Tuning& Contracts, const std::map<std::string, int>& TruckPrice, const std::map<std::string, int>& Other,
	const DeadIronContracts::EconomyLevel& Level, Style How, double RunnerShare, double WreckShare, double GiveUpHours)
{
	CareerResult R;
	Have H;
	for (const std::string& K : Spec.Start)
	{
		H.Kinds.insert(K);
		H.Trucks++;
	}
	double Purse = Level.StartMoney, Rep = 0, Hour = 0, Since = 0, NextRent = Level.Rent > 0 ? Level.RentHours : 1e18;
	size_t Next = 0;
	// Time passes: the rent comes due as it does.
	auto Pass = [&](double Hours) {
		Hour += Hours;
		while (Hour >= NextRent)
		{
			Purse -= std::min(std::max(Purse, 0.0), double(Level.Rent));
			NextRent += Level.RentHours;
		}
	};
	while (Next < Spec.Fleet.size())
	{
		std::string K, V;
		if (!Split(Spec.Fleet[Next], K, V)) { R.Stuck = "a fleet line that is not kind:, upg:, shed: or kit:<id>: " + Spec.Fleet[Next]; break; }
		int Price = 0, Tier = 1;
		double Work = 0;   // hours in the shed once it is bought
		if (K == "kind")
		{
			const auto P = TruckPrice.find(V);
			if (P == TruckPrice.end()) { R.Stuck = "no board price for " + V; break; }
			const int List = DeadIronContracts::Dear(P->second, Level);
			// (A trailer only comes new: there is nothing to restore.)
			const bool bTrailer = V == "boxtrailer" || V == "cartrailer" || V == "sixty";
			if (How == Style::Buy || bTrailer) Price = List;
			else if (How == Style::Restore)
			{
				Price = int(std::lround(List * (WreckShare + Spec.PartsShare)));
				Work = Spec.HoursBase + P->second / 1000.0 * Spec.HoursPer1000;
			}
			else
			{
				Price = int(std::lround(List * (RunnerShare + Spec.PartsShare * 0.5)));
				Work = (Spec.HoursBase + P->second / 1000.0 * Spec.HoursPer1000) * 0.5;
			}
		}
		else if (K == "upg")
		{
			const Upgrade* U = Upgrades.Find(V);
			if (!U) { R.Stuck = "no upgrade " + V; break; }
			Price = DeadIronContracts::Dear(U->Price, Level);
			Tier = U->Tier;
		}
		else
		{
			const auto P = Other.find(Spec.Fleet[Next]);
			if (P == Other.end()) { R.Stuck = "no price for " + Spec.Fleet[Next]; break; }
			Price = DeadIronContracts::Dear(P->second, Level);
		}
		const int Open = TierAtRep(Contracts, Rep);
		if (Tier <= Open && Purse >= Price)
		{
			Purse -= Price;
			const double Wait = Hour - Since;
			if (Wait > R.LongestWait) R.LongestWait = Wait, R.LongestFor = Spec.Fleet[Next];
			if (Work > 0) Pass(Work);
			if (K == "kind")
			{
				H.Kinds.insert(V);
				H.Trucks++;
			}
			else if (K == "upg") H.Ups.insert(V);
			Since = Hour;
			R.Bought.push_back({Hour, Spec.Fleet[Next], Price, int(Purse), Open});
			Next++;
			continue;
		}
		if (Hour > GiveUpHours) { R.Stuck = "still waiting for " + Spec.Fleet[Next] + " after " + std::to_string(int(GiveUpHours)) + " hours"; break; }
		// A stretch of work: the average of what the team can do at its top two open tiers.
		double Pay = 0, Hours = 0, Gain = 0;
		int N = 0;
		for (int Round = 0; Round < 2 && N == 0; Round++)
			for (const DeadIronContracts::TypeDef& T : Types)
			{
				if (T.Tier > Open || (Round == 0 && T.Tier < Open - 1) || !CanDo(Spec, H, T.Id)) continue;
				Pay += T.Pay * Level.Pay;
				Hours += T.WorkMinutes / 60.0 * Spec.WorkShare + Spec.TravelHours;
				Gain += T.Tier >= 1 && T.Tier <= int(Contracts.RepPerTier.size()) ? Contracts.RepPerTier[size_t(T.Tier - 1)] : 0;
				N++;
			}
		if (N == 0) { R.Stuck = "no contract the team can do, waiting for " + Spec.Fleet[Next]; break; }
		Pass(Hours / N);
		Purse += Pay / N;
		Rep += Gain / N;
	}
	R.Hours = Hour;
	R.bDone = Next >= Spec.Fleet.size();
	return R;
}
} // namespace DeadIronVehicleUpgrades
