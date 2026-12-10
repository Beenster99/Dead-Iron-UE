// CLOSING THE GAME LOOP, stage L3: restore or break (Docs/RestoreOrBreak.md). The stores of salvaged parts,
// plain C++17 with no Unreal types.
//
// The plan (approved by the person 9 Dec 2026): salvaged parts live in the yard, on the shed's shelving and
// floor, each with a tag showing its kind and condition. The parts book shows what you hold and what your
// current trucks still need. Bigger shelving and the store shed hold more (they are where the parts lie).
//
//   - A part IN STORES is a loose part (Workshop/ADILoosePart) lying in the yard, not new from the book: its
//     tag (Sim/Loop/History.h PartTag) says what it is for, its finish and record how good it is (graded as
//     the wreck survey grades, Sim/Wreck/Survey.h).
//   - A WANT is a place on one of the team's trucks that has nothing in it, or whose part the survey would
//     call past saving: "your Ranger needs a gearbox".
//   - Saved: every stored part, a line each (kind, place, where it lies, its finish and wear, its tag), so a
//     game loaded has the same stores.
#pragma once

#include <string>
#include <vector>

#include "Loop/History.h"
#include "Wreck/Survey.h"

namespace DeadIronLoop
{
// One part in the stores.
struct StoredPart
{
	PartTag Tag;                      // Tag.Kind, Tag.Place: what it is for
	std::string Label;                // "Gearbox"
	double Kg = 0;
	DeadIronSurvey::Grade G = DeadIronSurvey::Grade::DoNothing;
};

// One of the team's trucks and what it wants.
struct StoresTruck
{
	std::string Name;                 // its actor name
	std::string Kind, Title;          // "ranger", "Ranger"
	std::vector<std::string> Wants;   // places with nothing in them, or past saving
};

// How many of a kind's place are in stores, and the best grade among them (Count: none if 0).
struct Held
{
	int Count = 0;
	DeadIronSurvey::Grade Best = DeadIronSurvey::Grade::FullRestoration;
};
Held HeldOf(const std::vector<StoredPart>& Stores, const std::string& Kind, const std::string& Place);
// The team's trucks that want a kind's place: "your Ranger" each (two of a kind: "your Ranger (2)").
std::vector<std::string> WantedBy(const std::vector<StoresTruck>& Fleet, const std::string& Kind, const std::string& Place);
// "your Ranger and your Drover" ("" for none).
std::string WantedWords(const std::vector<std::string>& By);

// The parts book's lines for a kind's place (Label: value, as the book's other lines):
//   "In your stores: 2, the best Clean up"  /  "In your stores: none"
//   "Wanted by: your Ranger"                (left out when nobody wants it)
std::vector<std::string> BookLines(const std::vector<StoredPart>& Stores, const std::vector<StoresTruck>& Fleet, const std::string& Kind, const std::string& Place);

// The parts book's stores page: a line a kind and place held, wanted ones first:
//   "Ranger gearbox: 1 (Clean up), wanted by your Ranger"
std::vector<std::string> Summary(const std::vector<StoredPart>& Stores, const std::vector<StoresTruck>& Fleet, const std::vector<std::pair<std::string, std::string>>& KindNames);

// A stored part's tag for its label: "Ranger gearbox, Clean up, off a wreck".
std::string TagWords(const StoredPart& P, const std::string& KindTitle);

// A part lying in the yard, as saved: where (cm, degrees), its finish, its wear and its tag.
struct LyingPart
{
	std::string Kind, Place;
	double X = 0, Y = 0, Z = 0, Pitch = 0, Yaw = 0, Roll = 0;
	double Rust = 0, Grime = 0, Holes = 0, Bend = 0, Wear = 0;
	PartTag Tag;
	bool operator==(const LyingPart& O) const;
	// One line ("" can't happen); and read back (false: not one of these lines).
	std::string Save() const;
	bool Load(const std::string& Line);
};
} // namespace DeadIronLoop
