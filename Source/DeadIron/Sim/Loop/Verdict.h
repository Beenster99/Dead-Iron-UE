// CLOSING THE GAME LOOP, stage L3: restore or break (Docs/RestoreOrBreak.md). The survey's three-way verdict,
// plain C++17 with no Unreal types.
//
// The plan (approved by the person 9 Dec 2026): not every wreck should be saved. When good parts for a kind are
// hard to come by, a rotten wreck with a sound gearbox is worth more as a donor. Once enough of a wreck is
// surveyed (Sim/Wreck/Survey.h), the clipboard ends with a plain comparison:
//
//   - RESTORE IT: what putting every part right would cost (each surveyed part by its grade, the rest at a
//     guess, a missing one at its price new; scarce parts at their scarce price), what it would sell for
//     restored, and which of the parts it needs are hard to get.
//   - BREAK IT: which parts are worth keeping (big parts in a good enough grade) and for which of the team's
//     trucks; a kept part one of them needs is worth what a reconditioned one would cost, a spare what another
//     yard would pay; the stripped shell goes for scrap by weight.
//   - SELL AS FOUND: what a buyer offers for it now (Shop/TruckSale.h).
//
// It advises the best; you choose. The advice is a guide, not a lock: nothing stops any of the three.
// Numbers: Data/Loop/scarcity.json "verdict". SimTest/Loop checks it.
#pragma once

#include <string>
#include <vector>

#include "Wreck/Survey.h"

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronLoop
{
struct VerdictTuning
{
	double Work[5] = {0.0, 0.06, 0.18, 0.45, 1.0};   // putting a part right in each grade, a share of its price new
	double UnknownWork = 0.3;                         // a part not yet surveyed
	int Keep = 2;                                     // the worst grade worth keeping off a donor (Repair)
	double KeepNeeded = 0.45;                         // a kept part one of the team's trucks needs
	double KeepSpare = 0.3;                           // a kept part nobody needs yet
	double ScrapPerKg = 0.01;                         // the shell
	double RestoredBy = 0.8;                          // a restored truck sells for its list price times this
	double Margin = 0.1;                              // an option must beat the next by this share to be advised over it
	void Read(const DeadIronSim::Json& ScarcityJson);
};

// One part as the verdict sees it.
struct VerdictPart
{
	DeadIronSurvey::PartLook Look;   // Look.New: its price new, with its scarcity's premium
	bool bSurveyed = false;
	DeadIronSurvey::Grade G = DeadIronSurvey::Grade::DoNothing;
	bool bMissing = false;           // gone from it (its Look is the part as the parts book has it)
	bool bBig = false;               // a big part (Scarcity.h)
	bool bScarce = false;            // and of a kind that isn't common
	std::string Supply;              // "hard to come by"
	int OrderDays = 0;
	std::string NeededBy;            // one of the team's trucks that wants this part ("" for none): "your Ranger"
};

struct VerdictInput
{
	std::vector<VerdictPart> Parts;  // every part the survey counts, on it or missing from it
	int Restored = 0;                // what it would sell for restored (its list price; RestoredBy is applied here)
	int AsFound = 0;                 // what a buyer offers for it now
	double Kg = 0;                   // what the whole truck weighs as it stands
};

enum class EChoice : unsigned char
{
	Restore,
	Break,
	Sell
};
const char* ChoiceWord(EChoice C);   // "restore it", "break it for parts", "sell it as found"

struct KeptPart
{
	std::string Label;
	DeadIronSurvey::Grade G = DeadIronSurvey::Grade::DoNothing;
	int Worth = 0;
	std::string For;   // "your Ranger", or "" (a spare)
};

struct Verdict
{
	// Restore.
	int Work = 0;                       // parts and supplies to put it right, pounds
	int RestoredWorth = 0;              // what it sells for restored
	std::vector<std::string> HardToGet; // its parts to renew that are scarce: "engine (hard to come by, an order takes about 8 days)"
	// Break.
	std::vector<KeptPart> Kept;         // best first
	int KeptWorth = 0, Shell = 0;
	// Sell.
	int AsFound = 0;
	// What each leaves the team, and the advice.
	int RestoreNet = 0, BreakNet = 0, SellNet = 0;
	EChoice Advice = EChoice::Restore;
};

Verdict Judge(const VerdictInput& In, const VerdictTuning& T = VerdictTuning());

// The clipboard's lines, one an option, then the advice:
//   "Restore it: about 2,100 pounds of parts and work, and it sells for about 4,000 restored. Hard to get: the engine (...)."
//   "Break it for parts: keep the gearbox (Clean up, for your Ranger) and ..., about 900 pounds, and 60 for the shell as scrap."
//   "Sell it as found: a buyer offers 400 pounds."
//   "Advice: break it for parts. You choose."
std::vector<std::string> Lines(const Verdict& V);
// One line for the CB's job list: "best: break it for parts".
std::string ShortWords(const Verdict& V);
} // namespace DeadIronLoop
