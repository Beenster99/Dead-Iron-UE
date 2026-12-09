// CLOSING THE GAME LOOP, stage L0 (Docs/Loop.md): a truck's history and every part's identity, plain C++17
// with no Unreal types.
//
// The plan (approved by the person 9 Dec 2026, Claude Doc "Dead Iron UE: closing the game loop plan"): the
// later stages need to know what "a truck you restored" means (L1 pays more for one, L4 counts how original
// it is), and need parts that can be counted, stored, wanted and moved between trucks of a kind (L3).
//
//   - A TRUCK'S HISTORY: where it came from (the start's truck, bought off the order board, or recovered as
//     a wreck, with its lie), how it was when the team got it, who has worked on it, and for each place on
//     it what is there now: its own part left alone, its own part taken off and put back (reused), a new
//     part from the parts book (renewed), or a used part off another truck (salvaged, and whether that
//     came off a wreck). Places left alone are not written down: a history with no places is a truck as
//     it came.
//   - A PART'S TAG: what a part off a truck carries with it (Workshop/ADILoosePart): the kind and place it
//     is for, the truck it came off, what it was on that truck, whether it was a wreck's own part, and
//     whether it was bought new. Its wear and faults are already its own record (Sim's FittedPart).
//
// Saved in the trucks section of a saved game (Vehicle/DITruckSaves, one "history" text per truck) and
// replicated on the truck as the same text, so a friend reads the same history as the host.
// SimTest/Loop checks the rules and that every field comes back.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}
namespace DeadIronWorkshop
{
class Register;
}

namespace DeadIronLoop
{
// Where a truck came from.
enum class EOrigin : uint8_t
{
	Unknown,   // not the team's (a job's truck, a wreck still lying where it was found), or from before L0
	Start,     // the truck a new game starts with
	Bought,    // ordered off the shed's order board
	Wreck,     // a wreck the team recovered and kept
};
const char* OriginWord(EOrigin O);
EOrigin OriginOf(const std::string& Word);

// What is in a place on a truck now.
enum class EFate : uint8_t
{
	Original,  // its own part, never off it
	Reused,    // its own part, taken off and put back
	Renewed,   // a new part from the parts book
	Salvaged,  // a used part off another truck
};
const char* FateWord(EFate F);
EFate FateOf(const std::string& Word);

// What a part off a truck carries (ADILoosePart). A part new from the parts book: From "", bNew.
struct PartTag
{
	std::string Kind;        // the kind it is for
	std::string Place;       // its place on that kind
	std::string From;        // the truck it came off (its actor name); "" for none
	std::string FromKind;    // that truck's kind (a shared part, a wheel, can come off another kind)
	EFate Fate = EFate::Original;   // what it was on that truck
	bool bFromWreck = false; // a wreck's own part, or a part that came off one before
	bool bNew = false;       // bought new: renewed wherever it goes
	bool bWorked = false;    // blasted, painted or repaired by the team (on a truck or off it)
	bool operator==(const PartTag& O) const;
	// A new part from the parts book.
	static PartTag New(const std::string& Kind, const std::string& Place);
	// As one line of words for a saved game or the network ("" for a part with no tag).
	std::string Save() const;
	bool Load(const std::string& Text);
	// For a part's label: "off a wreck", "new", "off the Ranger" ... "" for nothing to say.
	std::string Words() const;
};

// One place on a truck that is not as it came.
struct PlaceRecord
{
	EFate Fate = EFate::Original;
	std::string From;          // salvaged: the truck it came off
	std::string FromKind;
	bool bFromWreck = false;   // salvaged: it came off a wreck
	bool bWorked = false;      // worked on where it is or off her: blasted, painted, repaired
	bool operator==(const PlaceRecord& O) const;
};

// How far a truck has been restored: its counted places (a part of hers the survey counts: not an
// upgrade, not left off for show, at least Tuning::MinKg), by what is in each.
struct Counts
{
	int Places = 0;
	int Original = 0, Reused = 0, Renewed = 0, Salvaged = 0;
	int Missing = 0;   // off her now
	int Worked = 0;    // blasted, painted or repaired, whatever is in it
	int FromWreck = 0; // salvaged off a wreck
	int Hand = 0;      // the team's hand is in it: anything but its own part left alone, or worked on
	// The share of her counted places the team has had a hand in: renewed, reused, salvaged or worked.
	double Restored() const;
};

// The rules' numbers (Data/Loop/loop.json "history").
struct HistoryTuning
{
	double MinKg = 5;          // a place counts from this many kg (the survey's own floor)
	double RestoredShare = 0.3;// a recovered truck is the team's own restoration from this share of its places
	double WreckAge = 0.95;    // a truck whose teardown age is at least this is a wreck (Docs/Wreck.md)
	bool Load(const DeadIronSim::Json& J);
};

class History
{
public:
	EOrigin Origin = EOrigin::Unknown;
	std::string Lie;          // a wreck's lie when found (barn, trees, buried, sections, fire, flood)
	std::string Condition;    // how it came: an order's condition (new, rough, nonrunner, wreck), or "wreck"
	double Age = 0;           // its teardown age when it became the team's (0 sound .. 1 a wreck)
	double Hour = 0;          // the hour of play it became the team's
	std::vector<std::string> Restorers;   // everyone who has worked on it, in the order they first did
	std::map<std::string, PlaceRecord> Places;   // by place id; places left alone are not here

	bool operator==(const History& O) const;
	bool IsTeams() const { return Origin != EOrigin::Unknown; }

	// Becomes the team's (the first time only: a truck's origin never changes once set).
	void Became(EOrigin O, const std::string& InCondition, double InAge, double InHour, const std::string& InLie = std::string());
	// Someone worked on it (fitting, turning bolts, blasting, painting, repairing): Who added once.
	void WorkedBy(const std::string& Who);
	// A part of place Id taken off it: the tag the loose part carries. bWreck: it is a wreck now (its
	// origin, or its teardown age at least WreckAge) so its own parts come off as a wreck's.
	PartTag TakeOff(const std::string& Self, const std::string& Kind, const std::string& Id, bool bWreck);
	// A part with Tag put on it in place Id (Self: its own actor name). Its own part back in its own place
	// keeps what it was (an original one becomes reused); a new one is renewed; anything else salvaged.
	void Fit(const std::string& Self, const std::string& Kind, const std::string& Id, const PartTag& Tag);
	// A place worked on where it is (blasted, primed, painted, a dent beaten out, a hole plated).
	void Worked(const std::string& Id);
	const PlaceRecord* Find(const std::string& Id) const;
	EFate FateAt(const std::string& Id) const;

	// Her counted places by what is in each (Gone: the places with nothing in them now).
	Counts Count(const DeadIronWorkshop::Register& R, const std::vector<std::string>& Gone, const HistoryTuning& T) const;
	// The team recovered it and has restored enough of it to call it theirs (L1's bonus, the despatcher's
	// "that Colossus you dragged out of the bog").
	bool OwnRestoration(const DeadIronWorkshop::Register& R, const std::vector<std::string>& Gone, const HistoryTuning& T) const;

	// As text (lines of "key value ..."): a saved game's and the network's. Load reads what it knows and
	// leaves the rest as it was; false if the text held no line of it.
	std::string Save() const;
	bool Load(const std::string& Text);
	// For the truck's sheet: "Recovered as a wreck from a barn at hour 12. Restored 40%: 6 parts new, 3
	// reused, 2 from other trucks (1 off a wreck). Worked on by Simon."
	std::string Words(const DeadIronWorkshop::Register& R, const std::vector<std::string>& Gone, const HistoryTuning& T, const std::string& KindName) const;
};
} // namespace DeadIronLoop
