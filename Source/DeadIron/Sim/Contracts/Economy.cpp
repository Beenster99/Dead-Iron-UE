#include "Contracts/Economy.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronContracts
{
Economy Economy::Read(const DeadIronSim::Json& J)
{
	Economy E;
	E.Default = J.Str("default", E.Default);
	if (const DeadIronSim::Json* K = J.Get("basicKit"); K && K->IsArray())
		for (const DeadIronSim::Json& Id : K->A) E.BasicKit.push_back(Id.S);
	if (const DeadIronSim::Json* A = J.Get("levels"); A && A->IsArray())
		for (const DeadIronSim::Json& R : A->A)
		{
			EconomyLevel L;
			L.Id = R.Str("id");
			if (L.Id.empty()) continue;
			L.Name = R.Str("name", L.Id);
			L.About = R.Str("about");
			L.StartMoney = std::max(0, static_cast<int>(std::lround(R.Num("startMoney", L.StartMoney))));
			L.StartCondition = R.Str("startCondition", L.StartCondition);
			L.StartFix = R.Str("startFix", L.StartFix);
			L.Pay = std::max(0.1, R.Num("pay", L.Pay));
			L.Prices = std::max(0.1, R.Num("prices", L.Prices));
			L.Fuel = std::max(0.1, R.Num("fuel", L.Fuel));
			L.PartSale = std::max(0.0, R.Num("partSale", L.PartSale));
			L.TruckSale = std::max(0.0, R.Num("truckSale", L.TruckSale));
			L.Stock = std::max(0.0, R.Num("stock", L.Stock));
			L.LateFloor = std::clamp(R.Num("lateFloor", L.LateFloor), 0.0, 1.0);
			L.Rent = std::max(0, static_cast<int>(std::lround(R.Num("rent", L.Rent))));
			L.RentHours = std::max(0.5, R.Num("rentHours", L.RentHours));
			L.bBooksNeedDiscovery = R.Bool("booksNeedDiscovery", R.Bool("manualsNeedSurvey", false));
			E.Levels.push_back(L);
		}
	return E;
}

const EconomyLevel& Economy::Find(const std::string& Id) const
{
	for (const EconomyLevel& L : Levels)
		if (L.Id == Id) return L;
	for (const EconomyLevel& L : Levels)
		if (L.Id == Default) return L;
	static const EconomyLevel Plain = [] {
		EconomyLevel L;
		L.Id = "fair";
		L.Name = "Fair";
		return L;
	}();
	return Levels.empty() ? Plain : Levels.front();
}

int Dear(int Base, const EconomyLevel& L, bool bFuel)
{
	if (Base <= 0) return Base;
	const double F = L.Prices * (bFuel ? L.Fuel : 1.0);
	return std::max(1, static_cast<int>(std::lround(Base * F)));
}

Tuning OnLevel(Tuning T, const EconomyLevel& L)
{
	T.StartPurse = L.StartMoney;
	T.PayShare = L.Pay;
	T.PartsShare = L.Prices;
	T.LateFloor = L.LateFloor;
	T.Rent = L.Rent;
	T.RentSeconds = L.RentHours * 3600.0;
	return T;
}

std::string EconomyAward(const std::string& Id) { return "economy:" + Id; }

std::string EconomyOf(const Book& B)
{
	for (const std::string& Id : B.Awards())
		if (Id.rfind("economy:", 0) == 0) return Id.substr(8);
	return std::string();
}

std::string SurveyedAward(const std::string& Kind) { return "surveyed:" + Kind; }
} // namespace DeadIronContracts
