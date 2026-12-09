// The Shed Shop's trade in second-hand parts (stage S4, Docs/Shop.md), plain C++17 with no Unreal types.
//
// Original Dead Iron sold a part three ways (CONFIG.shop at 64766a9): new from the makers, whose stock
// runs short by the day; reconditioned; and used from Mr Hughes's yard, cheap, with a note on what is
// wrong. Here:
//
//   - A DAY is the contract book's clock in days (Dead Iron's 30 minute day), so it is saved with the
//     game and the same on every machine.
//   - STOCK: what there is of a part in a grade on a day, worked out from the part and the day alone,
//     so every player reads the same list. New is nearly always there (the makers are out of the odd
//     part for a day, never two days running). Reconditioned and used come and go.
//   - CONDITION: a reconditioned part is sound and a little aged. A used one is rusty and grimy, and a
//     panel may be rusted through or bent. The note says which, and each can be put right in the shed:
//     blast and paint (tins of primer and paint from this shop; grit is endless), body filler, the press or the ram (Docs/Repair.md).
//   - SELLING: a part you don't need goes to Mr Hughes for scrap-yard money: a small share of new for a
//     good one (15 %: the economy plan, 9 Dec 2026), less for rust, holes, dents and bends
//     (DeadIronRepair::Worth), never under its scrap weight. All of a vehicle's parts sold come to less
//     than she costs, so stripping one never pays. A whole truck sells by TruckSale.h.
#pragma once

#include <string>
#include <vector>

#include "Shop/Catalogue.h"
#include "Workshop/Finish.h"

namespace DeadIronShop
{
// The condition a vehicle is ordered in (the person, 2026-11-30: every condition is offered when the
// vehicle is ordered, not in Settings): what the order sheet calls it, her share of the list price, how
// old her body comes (0 sound .. 1 a wreck: the workshop's age) and the state her engine and systems are
// found in (a condition of Sim/Fix/Faults.h; "random" is one of the yard's faults to find).
struct VehicleCondition
{
	std::string Id, Name, About, Fix;
	double Share = 1.0, Age = 0.0;
};
// The four as they stand without prices.json: new, rough (a rough runner), dead (won't run), wreck.
std::vector<VehicleCondition> StockConditions();

struct TradeTuning
{
	double DaySeconds = 1800;   // the contract book's seconds in a shop day
	double NewShort = 0.06;     // the chance the makers are out of a part on a day
	double ReconIn = 0.5;       // the chance there is a reconditioned one on a day
	double UsedIn = 0.65;       // and a used one
	int Most = 3;               // the most second-hand ones of a part on a day
	double Sell = 0.15;         // what a good part sells for, as a share of new
	double ScrapPerKg = 0.01;   // pounds a kilo for one past saving
	double RustLoss = 0.75;     // a wholly rusty part loses this share of its value
	double HoleLoss = 0.9;      // and one rusted right through this
	// A second-hand vehicle on the noticeboard (stage S5): its share of what the board charges, the age
	// she comes at (0 sound .. 1 a wreck), and how long an order made by CB radio takes to reach the shed
	// (seconds of the contract book's clock).
	double VehicleUsed = 0.25, VehicleUsedAge = 0.85, RadioWait = 600;
	// The conditions a truck can be ordered in, in the order sheet's order (prices.json "vehicles"
	// "conditions"). "dead" is the old second-hand one: VehicleUsed and VehicleUsedAge follow it.
	std::vector<VehicleCondition> Conditions = StockConditions();
	// From prices.json's "trade" and "vehicles" (missing values keep the defaults above).
	void Read(const DeadIronSim::Json& Prices);
};

// The trade on an Economy level (Contracts/Economy.h): what Mr Hughes gives for a part times PartSale, and
// how often a reconditioned or used part is in times Stock (never above 95%).
TradeTuning WithEconomy(TradeTuning T, double PartSale, double Stock);

// What a second-hand one costs when the board charges BoardPrice for her now. 0: none offered (she is
// the free first truck, or the board charges nothing).
int SecondHandVehicle(int BoardPrice, const TradeTuning& T = TradeTuning());
// The condition of that id, whatever its case (an Unreal name does not keep it); null if there is none.
const VehicleCondition* ConditionOf(const TradeTuning& T, const std::string& Id);
// What she costs in a condition when the list charges BoardPrice for her now: 0 for the free first
// truck whatever the condition, otherwise her share, never under a pound.
int VehiclePriceIn(int BoardPrice, const VehicleCondition& In);

constexpr int Plenty = 99;      // new from the makers, in stock

// The shop's day for the contract book's clock (seconds).
int DayOf(double BookSeconds, const TradeTuning& T = TradeTuning());
// How many of it there are in a grade on a day (Plenty for new in stock; 0 for none). Only parts come
// reconditioned or used.
int Stock(const Item& I, EGrade G, int Day, const TradeTuning& T = TradeTuning());
// The finish it arrives in. New: as the makers send it. The same part, grade and day: the same finish.
DeadIronWorkshop::PartFinish Condition(const Item& I, EGrade G, int Day);
// What is wrong with a part in that finish, a few words each ("rusty", "rusted through in places",
// "bent"); empty for a sound one. And, for each, what puts it right.
std::vector<std::string> Wrong(const DeadIronWorkshop::PartFinish& F);
std::string Mends(const std::string& WrongNote);
// "sound, a little aged" / "rusty, rusted through in places": the note on the page.
std::string Note(const DeadIronWorkshop::PartFinish& F);

// What Mr Hughes gives for a part in that finish, whole pounds: always under what a used one costs,
// and nothing for a part worth only a pound or two new.
int SellPrice(const Catalogue& C, const Item& I, const DeadIronWorkshop::PartFinish& F, const TradeTuning& T = TradeTuning());
} // namespace DeadIronShop
