#include "Shop/Trade.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>

#include "Repair/Repair.h"
#include "Vehicle/SimJson.h"

namespace DeadIronShop
{
namespace
{
// A number 0 .. 1 from a part, a grade, a day and which question is asked: the same answer every time.
double Roll(const std::string& Sku, int Grade, int Day, int Ask)
{
	uint64_t H = 1469598103934665603ull;
	auto Mix = [&H](uint64_t V) {
		for (int K = 0; K < 8; ++K)
		{
			H ^= (V >> (K * 8)) & 0xff;
			H *= 1099511628211ull;
		}
	};
	for (const char Ch : Sku)
	{
		H ^= static_cast<unsigned char>(Ch);
		H *= 1099511628211ull;
	}
	Mix(static_cast<uint64_t>(static_cast<int64_t>(Grade)));
	Mix(static_cast<uint64_t>(static_cast<int64_t>(Day)));
	Mix(static_cast<uint64_t>(static_cast<int64_t>(Ask)));
	// (Its top bits: the low ones of this hash follow the last byte too closely.)
	H ^= H >> 29;
	H *= 0xbf58476d1ce4e5b9ull;
	H ^= H >> 32;
	return static_cast<double>(H >> 11) / static_cast<double>(1ull << 53);
}

double Lerp(double A, double B, double T) { return A + (B - A) * T; }
} // namespace

std::vector<VehicleCondition> StockConditions()
{
	return {
		{"new", "Refurbished", "Through a dealer's workshop: sound, painted, nothing wrong. Start it and drive", "healthy", 1.0, 0.0},
		{"rough", "Runner", "Worn and going rusty, low on oil and water, but it starts and drives", "neglected", 0.5, 0.6},
		{"dead", "Won't run", "Old and rusty, and it won't start: something is wrong, for you to find", "random", 0.25, 0.85},
		{"wreck", "Wreck", "A fixer-upper: rusted through in places, stood for years and seized up", "abandoned", 0.08, 0.97},
	};
}

TradeTuning WithEconomy(TradeTuning T, double PartSale, double Stock)
{
	T.Sell = std::max(0.0, T.Sell * PartSale);
	T.ReconIn = std::clamp(T.ReconIn * Stock, 0.0, 0.95);
	T.UsedIn = std::clamp(T.UsedIn * Stock, 0.0, 0.95);
	return T;
}

void TradeTuning::Read(const DeadIronSim::Json& Prices)
{
	if (const DeadIronSim::Json* V = Prices.Get("vehicles"))
	{
		VehicleUsed = V->Num("used", VehicleUsed);
		VehicleUsedAge = V->Num("usedAge", VehicleUsedAge);
		RadioWait = V->Num("radioWait", RadioWait);
		const DeadIronSim::Json* L = V->Get("conditions");
		if (L && L->IsArray() && L->Size() > 0)
		{
			Conditions.clear();
			for (const DeadIronSim::Json& J : L->A)
			{
				VehicleCondition C;
				C.Id = J.Str("id");
				C.Name = J.Str("name", C.Id);
				C.About = J.Str("about");
				C.Fix = J.Str("fix", "healthy");
				C.Share = std::min(1.0, std::max(0.05, J.Num("share", 1.0)));
				C.Age = std::min(1.0, std::max(0.0, J.Num("age", 0.0)));
				if (!C.Id.empty()) Conditions.push_back(C);
			}
			if (Conditions.empty()) Conditions = StockConditions();
		}
		// (The old second-hand truck is the one that won't run.)
		if (const VehicleCondition* Dead = ConditionOf(*this, "dead"))
		{
			VehicleUsed = Dead->Share;
			VehicleUsedAge = Dead->Age;
		}
	}
	const DeadIronSim::Json* J = Prices.Get("trade");
	if (!J) return;
	DaySeconds = std::max(60.0, J->Num("daySeconds", DaySeconds));
	NewShort = J->Num("newShort", NewShort);
	ReconIn = J->Num("reconIn", ReconIn);
	UsedIn = J->Num("usedIn", UsedIn);
	Most = std::max(1, static_cast<int>(J->Num("most", Most)));
	Sell = J->Num("sell", Sell);
	ScrapPerKg = J->Num("scrapPerKg", ScrapPerKg);
	RustLoss = J->Num("rustLoss", RustLoss);
	HoleLoss = J->Num("holeLoss", HoleLoss);
}

int SecondHandVehicle(int BoardPrice, const TradeTuning& T)
{
	if (BoardPrice <= 0) return 0;
	return std::max(1, static_cast<int>(std::lround(BoardPrice * T.VehicleUsed)));
}

const VehicleCondition* ConditionOf(const TradeTuning& T, const std::string& Id)
{
	// Whatever the case: the game carries the id as an Unreal name, which keeps the case of the first
	// name like it that the engine ever made ("new" came back "New" in 0.5.0, and no truck could be ordered).
	auto Lower = [](std::string S) {
		for (char& Ch : S) Ch = static_cast<char>(std::tolower(static_cast<unsigned char>(Ch)));
		return S;
	};
	const std::string Want = Lower(Id);
	for (const VehicleCondition& C : T.Conditions)
		if (Lower(C.Id) == Want) return &C;
	return nullptr;
}

int VehiclePriceIn(int BoardPrice, const VehicleCondition& In)
{
	if (BoardPrice <= 0) return 0;
	return std::max(1, static_cast<int>(std::lround(BoardPrice * In.Share)));
}

int DayOf(double BookSeconds, const TradeTuning& T) { return static_cast<int>(std::floor(std::max(0.0, BookSeconds) / T.DaySeconds)); }

int Stock(const Item& I, EGrade G, int Day, const TradeTuning& T)
{
	if (!I.bSold) return 0;
	if (I.Aisle != EAisle::Parts) return G == EGrade::New ? Plenty : 0;
	if (G == EGrade::New)
	{
		// (Game loop L3) A scarce part: the makers have one on a share of days only (none, for a find-only
		// kind's), and an order is the way to it then (Item::OrderDays).
		if (I.bScarce) return Roll(I.Sku, 0, Day, 8) < I.NewIn ? Plenty : 0;
		// Out today only if they were not out yesterday: never two days running.
		const bool bOut = Roll(I.Sku, 0, Day, 0) < T.NewShort && !(Roll(I.Sku, 0, Day - 1, 0) < T.NewShort);
		return bOut ? 0 : Plenty;
	}
	const int Gr = G == EGrade::Recon ? 1 : 2;
	const double Chance = G == EGrade::Recon ? T.ReconIn * (I.bScarce ? I.ReconBy : 1.0) : T.UsedIn * (I.bScarce ? I.UsedBy : 1.0);
	if (Roll(I.Sku, Gr, Day, 0) >= Chance) return 0;
	return 1 + std::min(T.Most - 1, static_cast<int>(Roll(I.Sku, Gr, Day, 1) * T.Most));
}

DeadIronWorkshop::PartFinish Condition(const Item& I, EGrade G, int Day)
{
	DeadIronWorkshop::PartFinish F;
	if (G == EGrade::New || I.Aisle != EAisle::Parts) return F;
	if (G == EGrade::Recon)
	{
		// Sound: under the rust that stops paint (FinishTuning::MaxPaintRust), no holes, straight.
		F.Rust = Lerp(0.04, 0.12, Roll(I.Sku, 1, Day, 2));
		F.Grime = Lerp(0.05, 0.2, Roll(I.Sku, 1, Day, 3));
		return F;
	}
	F.Rust = Lerp(0.3, 0.7, Roll(I.Sku, 2, Day, 2));
	F.Grime = Lerp(0.3, 0.7, Roll(I.Sku, 2, Day, 3));
	// A panel (something with paint on it) may be rusted through, or bent.
	if (!I.Paints.empty())
	{
		if (Roll(I.Sku, 2, Day, 4) < 0.35) F.Holes = Lerp(0.1, 0.35, Roll(I.Sku, 2, Day, 5));
		if (Roll(I.Sku, 2, Day, 6) < 0.25) F.Bend = Lerp(0.2, 0.5, Roll(I.Sku, 2, Day, 7));
	}
	return F;
}

std::vector<std::string> Wrong(const DeadIronWorkshop::PartFinish& F)
{
	std::vector<std::string> W;
	if (F.Rust > DeadIronWorkshop::FinishTuning().MaxPaintRust) W.push_back("rusty");
	if (F.Holes - F.Filled > 0.02) W.push_back("rusted through in places");
	if (F.Bend > 0.05) W.push_back("bent");
	if (!F.Dents.empty()) W.push_back("dented");
	return W;
}

std::string Mends(const std::string& W)
{
	if (W == "rusty") return "blast it back to bare metal, then prime and paint it";
	if (W == "rusted through in places") return "fill the holes with body filler, sand it, then prime and paint";
	if (W == "bent") return "straighten it in the bench press or with the ram";
	if (W == "dented") return "knock the dents out with the hammer";
	return std::string();
}

std::string Note(const DeadIronWorkshop::PartFinish& F)
{
	const std::vector<std::string> W = Wrong(F);
	if (W.empty()) return F.Rust > 0.02 || F.Grime > 0.02 ? "sound, a little aged" : "as new";
	std::string S;
	for (const std::string& One : W) S += (S.empty() ? "" : ", ") + One;
	return S;
}

int SellPrice(const Catalogue& C, const Item& I, const DeadIronWorkshop::PartFinish& F, const TradeTuning& T)
{
	if (I.Aisle != EAisle::Parts) return 0;
	const double Rust = std::min(1.0, std::max(0.0, F.Rust));
	const double Holes = std::min(1.0, std::max(0.0, F.Holes - F.Filled * F.Sanded));
	const double Cond = (1 - T.RustLoss * Rust) * (1 - T.HoleLoss * Holes) * DeadIronRepair::Worth(F);
	// (On the list price: a scarce part's premium is what the team pays, not what Mr Hughes gives.)
	const double Good = Catalogue::ListOf(I) * T.Sell * Cond;
	const double Scrap = I.Kg * T.ScrapPerKg;
	// (Always under what a used one costs, so nothing bought can be sold at a gain; a part worth a pound
	// or two new goes for nothing.)
	return std::max(0, std::min(C.Price(I, EGrade::Used) - 1, static_cast<int>(std::floor(std::max(Good, Scrap)))));
}
} // namespace DeadIronShop
