// THE FAULT-FINDING CHARTS AND A JOB CARD (Docs/Diagnosis.md "The fault-finding board").
//
// The charts are data: every *.json in Data/Diagnosis, one file per area (core.json is the board's own;
// leaks, engine, running and machines are the fault threads'), merged into one set of symptoms (where a
// card starts), checks (a question, usually a test done on the truck, with its answers) and suspects
// (one per fault: which answers it can give). The format is Docs/Diagnosis.md "Chart format".
//
// A card is one truck's fault-finding: the symptom picked and the answers given (by whom, by hand or by a
// test). Evaluate works out from those alone which suspects are still in, whether one is confirmed, and
// which check to ask next. It never reads the truck's faults: the board knows only what players found out.
//
// Plain C++17, no Unreal types: the board on the shed wall (Source/DeadIron/Diagnosis) and the solver
// (SimTest/Diagnosis) share it.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct VehicleSpec;
}

namespace DeadIronDiagnosis
{
struct Answer
{
	std::string Id, Say;
	std::string Short;  // a word or two for the flow chart's arrows (optional: else cut from Say)
	bool bOk = false;   // what a sound truck gives
};

struct Check
{
	std::string Id, Ask, Why, Tool, Where, File;
	std::string Short;  // the question in a few words, for the flow chart's diamonds (at most 26 letters)
	int Order = 0;
	std::vector<std::string> Needs;
	std::vector<Answer> Answers;
	const Answer* AnswerById(const std::string& Id) const;
	const Answer* Ok() const;
};

struct Symptom
{
	std::string Id, Title, Say, File;
	int Order = 0;
	std::vector<std::string> Needs;
};

struct Suspect
{
	std::string Fault, Name, Part, File;
	std::vector<std::string> Symptoms, Needs;
	// Check id (lower case) -> every answer it can give there; left out: the check's ok answer; {"*"}: any.
	std::map<std::string, std::vector<std::string>> Expect;
	bool bComesAndGoes = false;
	// Whether this fault can give `Answer` to `C`.
	bool CanGive(const Check& C, const std::string& Answer) const;
	// Whether C can show it: a sound truck's answer there would rule it out (so C confirms it), or, for a fault that
	// comes and goes, it can read otherwise there.
	bool ShowsAt(const Check& C) const;
};

// What a vehicle is made of, for "needs": built from her kind (VehicleSpec) and her fitted upgrades.
struct Vehicle
{
	std::string Kind;                   // "ranger"
	const DeadIronSim::VehicleSpec* Spec = nullptr;
	std::vector<std::string> Upgrades;  // vehicle upgrade ids fitted
	bool bAirBrakes = false;            // (V3 M7b) her brakes plumbed for air (TruckState::AirKit: the Surveyor III)
};
bool NeedsHold(const std::vector<std::string>& Needs, const Vehicle& V);

struct Charts
{
	std::vector<Symptom> Symptoms;   // by order
	std::vector<Check> Checks;       // by order
	std::vector<Suspect> Suspects;   // by file, then as written

	// Adds one file's text (its name for messages). False, with the reasons in Errors, on bad JSON or a
	// broken rule within the file. Call Finish after the last file.
	bool AddText(const std::string& FileName, const std::string& Text, std::vector<std::string>& Errors);
	// Sorts, and checks the rules that cross files (unknown ids, ids defined twice). False on any error.
	bool Finish(std::vector<std::string>& Errors);

	const Symptom* SymptomById(const std::string& Id) const;
	const Check* CheckById(const std::string& Id) const;
	const Suspect* SuspectOf(const std::string& Fault) const;

	bool SuspectApplies(const Suspect& S, const Vehicle& V) const;
	// The symptoms a card can start from on this vehicle (those with a suspect that applies to her).
	std::vector<const Symptom*> SymptomsFor(const Vehicle& V) const;
	// A symptom's suspects that apply to her.
	std::vector<const Suspect*> SuspectsFor(const std::string& Symptom, const Vehicle& V) const;
};

// One answer on a card.
struct Given
{
	std::string Check, Answer;
	std::string Who;       // the player's name
	bool bByTest = false;  // written by the test itself (D2), not typed
	double At = 0;         // game time it was given (s)
};

// A job card: one truck's fault-finding.
struct Card
{
	std::string Symptom;
	std::vector<Given> Answers;        // in the order given; a later answer to the same check replaces it
	std::vector<std::string> Fixed;    // suspects (faults) the team has put right on this card
	std::vector<std::string> Skipped;  // checks the team said "can't do this now" to (not asked again this round)
	int Round = 0;                     // "try her again" count: answers before it were cleared
	// The answer now on a check, or nullptr.
	const Given* AnswerTo(const std::string& Check) const;
	// Gives (or changes) an answer. Forgiving: any answer can be changed at any time.
	void Give(const Given& G);
	// Takes an answer back (and un-skips it).
	void Clear(const std::string& Check);
	// "Can't do this test now": the board asks something else.
	void Skip(const std::string& Check);
	// The suspect found was put right, she still shows the symptom: answers cleared, that suspect out, on we go.
	void FixedAndAgain(const std::string& Fault);
};

enum class ECardState
{
	NoSymptom,   // pick what she does
	Asking,      // a question to answer
	Found,       // one suspect left, confirmed by what was found
	Nothing,     // every suspect ruled out: nothing on this chart
	Several,     // more than one left and no check on the chart can tell them apart
};

struct CardView
{
	ECardState State = ECardState::NoSymptom;
	std::vector<const Suspect*> In;    // still suspected
	std::vector<const Suspect*> Out;   // ruled out (with Why: the check that did it)
	std::vector<std::string> OutBy;    // parallel to Out: the check id that ruled it out
	const Check* Next = nullptr;       // guided: the question to ask
	std::vector<const Check*> Useful;  // whole chart: every check that could still rule something out
	const Suspect* Found = nullptr;
	// Nothing fits every answer (more than one thing wrong with her, D6): the suspect that explains the most of
	// what was found wrong (answers a sound truck wouldn't give), fewest answers against it, then the chart's
	// order. Put it right and try her again: the card goes on with the rest. Null if nothing was found wrong.
	const Suspect* Likely = nullptr;
	int LikelyExplains = 0, LikelyAgainst = 0;
	// A suspect still in that comes and goes (D6): a sound reading doesn't clear it for good.
	bool bComesAndGoes = false;
};

// Works out a card on this vehicle. Guided picks the next question (the applicable, unanswered check
// whose worst answer leaves the fewest suspects in, ties to lower order then id); the whole-chart view
// is in Useful either way.
CardView Evaluate(const Charts& C, const Card& K, const Vehicle& V);

// The words for the flow chart: a check's short question (or its ask, cut), an answer's short (or its say,
// cut at its first ':' or ',', then to a few words).
std::string ShortAsk(const Check& C);
std::string ShortSay(const Answer& A);

// Lower case, for ids compared case-insensitively.
std::string Lower(const std::string& S);
} // namespace DeadIronDiagnosis
