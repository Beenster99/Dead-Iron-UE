// CLOSING THE GAME LOOP, stage L1 (Docs/Loop.md "Stage L1"), plain C++17 with no Unreal types: restored
// trucks earn their keep.
//
//   - CAPABILITY JOBS: a job can ask for what a truck can do (Offer::Needs, Sim/Loop/Capability.h's Need
//     texts: "crane:1500", "tow:7000"). The job director deals harder forms of its jobs that ask for kit
//     (Data/Director/director.json "variants", Sim/Director), and a few jobs always do (a rule's "needs":
//     a low loader needs a deck). The board shows what a job needs and, when no truck of the team's can do
//     it, what is missing; the book refuses to let the team take it (Book::SetCanDo).
//   - THE TEAM'S FLEET: every truck the team owns with what it can do and whether it is the yard's own
//     restoration (History::OwnRestoration). A job is open to the fleet when one truck can do all its needs.
//   - THE OWN-RESTORATION BONUS: a job done with a truck the team recovered as a wreck and restored pays
//     more and earns more reputation (Data/Loop/loop.json "bonus"; IFacts::CreditFor, Book::Step).
//
// Standing work is Sim/Loop/Standing.h.
#pragma once

#include "Loop/Capability.h"

#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}
namespace DeadIronContracts
{
struct Offer;
}

namespace DeadIronLoop
{
// Data/Loop/loop.json "bonus".
struct BonusTuning
{
	double PayShare = 0.25;  // a job done with the yard's own restoration pays this much more
	int Rep = 1;             // and earns this much more reputation
	double Near = 60;        // m: the team's trucks this near the job's truck (or place) when it's done did it
	bool Load(const DeadIronSim::Json& J);
};

// One of the team's trucks, as the jobs see it.
struct FleetTruck
{
	std::string Name;        // its actor name (the save's and the history's)
	std::string Kind;        // "ranger"
	std::string Title;       // as a person says its kind: "Ranger"
	Capabilities Caps;
	bool bOwnRestoration = false;   // History::OwnRestoration
	std::string Lie;         // how it lay when the team found it (a wreck's lie), "" for none
};
using Fleet = std::vector<FleetTruck>;

// Need texts read ("crane:1500"); a text that doesn't read is left out (and named in Bad).
std::vector<Need> ParseNeeds(const std::vector<std::string>& Texts, std::vector<std::string>* Bad = nullptr);
// Whether one truck of the fleet can do every need (no needs: any fleet can, even none).
bool FleetCan(const Fleet& F, const std::vector<std::string>& Needs);
// "" when FleetCan; else what is missing in words, for the truck that comes nearest ("needs a crane (1.5 t)").
std::string FleetMissing(const Fleet& F, const std::vector<std::string>& Needs);
// The fleet's trucks that can do every need, by index.
std::vector<size_t> Able(const Fleet& F, const std::vector<std::string>& Needs);
// Who gets the credit for a job among the team's trucks near it: one that can do its needs first, the
// yard's own restoration before a bought one, then the first. -1 for none near.
int CreditPick(const Fleet& Near, const std::vector<std::string>& Needs);

// How the team came by a recovered truck, for a caller's words: "you pulled out of a barn".
std::string RecoveredWords(const std::string& Lie);
// A truck as a caller says it: "the Ranger", or for the yard's own restoration "the Ranger you pulled out
// of a barn" (the plan: "that Colossus you dragged out of the bog").
std::string TruckWords(const FleetTruck& T);

// A harder form of a job dealt on an offer: its needs added, its pay times PayBy (to the nearest £5), its
// words after the brief.
void ApplyVariant(DeadIronContracts::Offer& O, const std::vector<std::string>& Needs, double PayBy, const std::string& Words);
// What a card says of an offer's needs: "Needs a crane (1.5 t), needs 7 t towing." ("" for none).
std::string NeedsLine(const std::vector<std::string>& Needs);
} // namespace DeadIronLoop
