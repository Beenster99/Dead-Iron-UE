// The notes pinned to the shed's noticeboard (Docs/Contracts.md "The pinned notes"): one note for each
// contract on offer or taken, and nothing else, so what hangs on the cork is what the team can do now.
// A note keeps its place on the cork for as long as its contract lives. Plain C++: the game draws what
// this says (Contracts/DIContractPinboard), and SimTest/Contracts checks it.
#pragma once

#include "Sim/Contracts/Contracts.h"

#include <map>
#include <string>
#include <vector>

namespace DeadIronContracts
{
// What a note is written from.
struct PinIn
{
	int Id = 0;
	Source From = Source::Board;
	Stage At = Stage::Offered;
	int Tier = 1, Pay = 0;
	int Parts = 0; // the parts at book price on top of Pay (0: none)
	std::string Title, Brief, Caller, Where, TakenBy;
	// Seconds: left on the board (0 or less: until taken), allowed for the work (0: no clock), and left
	// of the work once taken (below 0: late).
	double BoardLeft = 0.0, WorkSeconds = 0.0, WorkLeft = 0.0;
};

// One note. Metres on the cork, from its bottom left corner as you face it; X and Y are the note's middle.
struct PinNote
{
	int Id = 0, Slot = 0;
	double X = 0.0, Y = 0.0, W = 0.0, H = 0.0;
	double Tilt = 0.0; // degrees, clockwise as you face it
	bool bSlip = false; // a message slip (taken down over the CB, or come upon), not a printed sheet
	bool bTaken = false, bLate = false;
	std::vector<std::string> Title, Body; // lines, already wrapped to the note
	std::string Stamp;                    // across a taken note: "TAKEN" and who by
};

struct PinTuning
{
	double CorkW = 1.10, CorkH = 0.80;
	int Cols = 5, Rows = 3;
	double SheetW = 0.19, SheetH = 0.24, SlipW = 0.19, SlipH = 0.21;
	int TitleChars = 17, TitleLines = 2, BodyChars = 29, BriefLines = 4, WhereLines = 2;
};

class Pinboard
{
public:
	explicit Pinboard(const PinTuning& T = PinTuning()) : Tune(T) {}
	// The notes for these contracts (those on offer or taken; the rest are taken down). Taken ones and
	// then the oldest get a place first if the cork is full.
	const std::vector<PinNote>& Pin(const std::vector<PinIn>& In);
	const std::vector<PinNote>& Notes() const { return Out; }
	// Contracts that found no room on the cork last time.
	int LeftOff() const { return Off; }
	int Slots() const { return Tune.Cols * Tune.Rows; }
	const PinTuning& Tuning() const { return Tune; }

private:
	PinTuning Tune;
	std::map<int, int> SlotOf;
	std::vector<PinNote> Out;
	int Off = 0;
};

// Words wrapped to lines of at most Chars; past MaxLines the last line ends "...".
std::vector<std::string> PinWrap(const std::string& Text, int Chars, int MaxLines);
} // namespace DeadIronContracts
