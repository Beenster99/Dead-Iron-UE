#include "Shop/Supplies.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "Vehicle/SimJson.h"

namespace DeadIronShop
{
using DeadIronSim::Json;
using DeadIronWorkshop::EAct;

void SupplyTuning::Read(const Json& Shop)
{
	const Json* S = Shop.Get("supplies");
	if (!S) return;
	PrimerL = S->Num("primerLitresPerM2", PrimerL);
	PaintL = S->Num("paintLitresPerM2", PaintL);
	CoatL = S->Num("coatLitresPerM2", CoatL);
	MinArea = S->Num("leastM2", MinArea);
	Start.clear();
	if (const Json* St = S->Get("start"))
		for (const auto& KV : St->O) Start[KV.first] = KV.second.N;
}

std::string SupplyFor(const DeadIronWorkshop::Job& J)
{
	switch (J.Act)
	{
	case EAct::Blast: return std::string();   // (grit is endless: nothing to take)
	case EAct::Prime: return std::string();   // (primer is endless too: the person, 2026-12-16)
	case EAct::Paint: return "paint" + std::to_string(J.Colour);
	default: return "coat_" + J.Finish;
	}
}

double SupplyArea(double X, double Y, double Z, const SupplyTuning& T)
{
	X = std::fabs(X); Y = std::fabs(Y); Z = std::fabs(Z);
	const double Face = std::max({X * Y, Y * Z, X * Z});
	return std::max(T.MinArea, 2.0 * Face);
}

double SupplyNeed(const DeadIronWorkshop::Job& J, double AreaM2, const SupplyTuning& T)
{
	const double A = std::max(T.MinArea, AreaM2);
	switch (J.Act)
	{
	case EAct::Blast: return 0.0;
	case EAct::Prime: return 0.0;   // (endless, as grit is)
	case EAct::Paint: return A * T.PaintL;
	default: return A * T.CoatL;
	}
}

const char* SupplyUnit(const std::string&) { return "litre"; }

std::string SupplyName(const std::string& Key)
{
	if (Key == "primer") return "primer";
	if (Key.rfind("paint", 0) == 0)
	{
		const int N = std::atoi(Key.c_str() + 5);
		std::string Name = DeadIronWorkshop::Palette::Name(N);
		for (char& Ch : Name) Ch = static_cast<char>(std::tolower(static_cast<unsigned char>(Ch)));
		return Name + " paint";
	}
	if (Key.rfind("coat_", 0) == 0)
	{
		std::string Name = DeadIronWorkshop::Palette::CoatName(Key.substr(5));
		for (char& Ch : Name) Ch = static_cast<char>(std::tolower(static_cast<unsigned char>(Ch)));
		return Name;
	}
	return Key;
}

std::string SupplyAmount(const std::string&, double Amount)
{
	char B[48];
	std::snprintf(B, sizeof B, "%.1f", std::max(0.0, Amount));
	std::string S = B;
	return S + (S == "1.0" ? " litre" : " litres");
}

double Shelf::Have(const std::string& Key) const
{
	const auto It = Amounts.find(Key);
	return It == Amounts.end() ? 0.0 : It->second;
}

double Shelf::HaveOf(const std::string& Class) const
{
	double Sum = 0.0;
	for (const auto& KV : Amounts)
		if (KV.first.compare(0, Class.size(), Class) == 0) Sum += KV.second;
	return Sum;
}

void Shelf::Add(const std::string& Key, double Amount) { Set(Key, Have(Key) + Amount); }
void Shelf::Set(const std::string& Key, double Amount) { Amounts[Key] = std::max(0.0, Amount); }

std::string Shelf::Check(const DeadIronWorkshop::Job& J, double AreaM2, const SupplyTuning& T) const
{
	const std::string Key = SupplyFor(J);
	if (Key.empty()) return std::string();   // (a blast or a prime: nothing off the shelf)
	const double Need = SupplyNeed(J, AreaM2, T), Has = Have(Key);
	// (A hair's leeway, so the last of a tin that is exactly enough goes on.)
	if (Has + 1e-6 >= Need) return std::string();
	const char* Pack = "a tin";
	if (Has < 0.05) return "No " + SupplyName(Key) + " on the shelf: order " + Pack + " in the parts book.";
	return "Not enough " + SupplyName(Key) + " on the shelf for that: it needs " + SupplyAmount(Key, Need) + " and there's " + SupplyAmount(Key, Has) +
		". Order " + Pack + " in the parts book.";
}

double Shelf::Take(const DeadIronWorkshop::Job& J, double AreaM2, const SupplyTuning& T)
{
	const std::string Key = SupplyFor(J);
	if (Key.empty()) return 0.0;
	const double Took = std::min(Have(Key), SupplyNeed(J, AreaM2, T));
	if (Took > 0) Set(Key, Have(Key) - Took);
	return Took;
}
} // namespace DeadIronShop
