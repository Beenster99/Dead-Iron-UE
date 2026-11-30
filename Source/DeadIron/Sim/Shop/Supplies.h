// The shed's shelf of what the blast and paint tools use up (Shed Shop stage S3, Docs/Shop.md), plain
// C++17 with no Unreal types.
//
// Primer, each spray colour and each top coat are bought in the parts book (Data/Shop/shop.json: a
// consumable with "shelf": true) and go on one shelf the whole team shares. A coat on a part takes what
// that part's size needs off the shelf. Blasting uses nothing: grit is endless and is never bought (the
// person, 2026-11-30: "blast grit ... deleted as a concept. It's an infinite resource"). With too little left for the part the
// tool won't start, and says what to order. The paint rooms keep no amounts of their own (agreed with
// "Build blasting and paint rooms", 2026-11-29): the shelf is the only store.
//
// How much a part needs: its area (both faces of its largest side, from its mesh's box) times a rate for
// the job (shop.json "supplies"). A tin of a colour does any finish of that colour.
#pragma once

#include <map>
#include <string>

#include "Workshop/Finish.h"

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronShop
{
struct SupplyTuning
{
	double PrimerL = 0.25;      // litres a square metre
	double PaintL = 0.3;
	double CoatL = 0.15;
	double MinArea = 0.05;      // m2: the least any part counts as
	std::map<std::string, double> Start;   // what is on the shelf in a new game
	// From shop.json's "supplies" (missing values keep the defaults above).
	void Read(const DeadIronSim::Json& Shop);
};

// The shelf's name for what a job uses: "primer", "paint7", "coat_clear"; "" for a blast (uses nothing).
// It is the id of the consumable in shop.json that fills it.
std::string SupplyFor(const DeadIronWorkshop::Job& J);
// A part's area for this (m2) from the three sides of its box (m).
double SupplyArea(double X, double Y, double Z, const SupplyTuning& T = SupplyTuning());
// How much of its supply a job on that much area takes (litres; none for a blast).
double SupplyNeed(const DeadIronWorkshop::Job& J, double AreaM2, const SupplyTuning& T = SupplyTuning());
// "litre".
const char* SupplyUnit(const std::string& Key);
// "primer", "red paint", "clear lacquer".
std::string SupplyName(const std::string& Key);
// "12.5 kg", "0.8 litres".
std::string SupplyAmount(const std::string& Key, double Amount);

class Shelf
{
public:
	double Have(const std::string& Key) const;
	// All there is of a class of supplies: every name that starts with Class ("paint": all sixteen colours;
	// "coat": the four top coats; "primer"). What the stock on the shed's supplies shelves shows.
	double HaveOf(const std::string& Class) const;
	void Add(const std::string& Key, double Amount);
	void Set(const std::string& Key, double Amount);
	// "" if there is enough for the job on that much area, else what to say ("Not enough red paint on
	// the shelf for that: it needs 0.6 litres and there's 0.2. Order a tin in the parts book.").
	std::string Check(const DeadIronWorkshop::Job& J, double AreaM2, const SupplyTuning& T = SupplyTuning()) const;
	// Takes what the job needs (never below nothing: the last of a tin still goes on). What was taken.
	double Take(const DeadIronWorkshop::Job& J, double AreaM2, const SupplyTuning& T = SupplyTuning());
	const std::map<std::string, double>& All() const { return Amounts; }
	void Clear() { Amounts.clear(); }
	bool operator==(const Shelf& O) const { return Amounts == O.Amounts; }

private:
	std::map<std::string, double> Amounts;
};
} // namespace DeadIronShop
