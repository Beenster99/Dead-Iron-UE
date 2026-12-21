// THE JOB SHEET (motorbikes plan M6, "recce by bike"; Docs/Wreck.md "The job sheet"), plain C++17 with no Unreal
// types. Surveyed on site, a wreck's job sheet says what its recovery will need, worked out from the wreck and the
// ground round it, so the crew can load the right truck with the right kit first time:
//   - which truck carries it home (a deck that takes its weight and length), or whether it tows on its own wheels;
//   - which winch is up to pulling it out (its drag over the ground it sits on, sunk, up the bank to the track),
//     and when a snatch block (doubling the pull) or a second line is needed;
//   - the kit: tree strap and block (anchors round it), planks (bog on the way in), a shovel (sunk), the lifting bag
//     (on its side), the winch on a fallen tree first;
//   - the way in: how far off the track, how far below it, the steepest pitch, bog, burns and water, rock;
//   - its lie (in a barn: out of the front only; in sections: pieces round about; burnt: no tyres; flooded).
// Nothing here is a reward (the person, 18 Dec 2026: no recce bonus): the sheet is only a better start.
//
// The fleet's figures are read from each kind's tuning (Data/Sim/Vehicles/<kind>.json: mass, axles, body ends,
// deck, winch, trailer), so a new kind is on the sheet without more data; the sheet's own numbers from
// Data/Wreck/jobsheet.json.
//
// Frames: the truck sim's (m, x and z across the ground, y up).
#pragma once

#include <string>
#include <vector>

#include "Wreck/Wreck.h"

namespace DeadIronSim
{
class ITerrain;
struct Json;
} // namespace DeadIronSim

namespace DeadIronWreck
{
// A kind of truck, as the job sheet needs it (from its tuning).
struct Hauler
{
	std::string Kind, Name;
	double Mass = 0;             // kg
	double WinchPull = 0;        // N (0: no winch)
	bool bDeck = false;          // carries a truck on a deck
	double DeckCapacity = 0, DeckStop = 0, DeckTail = 0, DeckOverhang = 0;
	bool bTrailer = false;       // has no engine: towed behind another
	bool bTracked = false;
	double Behind = 0;           // m of it behind its leading axle, the shorter way round (as Deck.cpp DeckWhyNot)
};
// One kind's figures from its tuning file (false: not read).
bool ReadHauler(const std::string& Path, const std::string& Kind, Hauler& Out, std::string* Error = nullptr);
// Whether a deck takes a truck (Why: why not, in the deck's words), as Sim/Haul/Deck.cpp DeckWhyNot.
bool DeckTakes(const Hauler& Lorry, const Hauler& Truck, double MassNow, std::string* Why = nullptr);

struct JobTuning
{
	double Step = 2.0;              // m between samples on the way in
	double RollK = 0.05;            // rolling drag share of weight, wheels that turn
	double SlideK = 0.55;           // dragged on locked or missing wheels
	double SoftK = 0.35;            // extra share in soft ground, by its softness (0..1)
	double SinkK = 1.5;             // extra share for each m it is sunk (buried, axle deep: about doubles it)
	double Spare = 1.3;             // a winch is up to a pull this much over the need
	double Block = 2.0;             // a snatch block doubles a winch's pull
	double PlanksFrom = 6.0;        // m of bog on the way in that wants planks
	double PlankLength = 2.4;       // m a plank covers (a pair under each side)
	double BogSoft = 0.6;           // softness counted as bog on the way in
	double SteepDeg = 18.0;         // pitch worth a note
	double TooSteepDeg = 28.0;      // pitch a truck won't climb: winch it up
	double BankM = 4.0;             // m below the track that is "down a bank"
	double AnchorWithin = 25.0;     // m round it a tree or rock is an anchor
	double OnSideDeg = 55.0;        // roll past which it lies on its side
	double MostWay = 1500.0;        // m the way in is walked at most
	void Read(const DeadIronSim::Json& J);
	bool LoadFile(const std::string& Path, std::string* Error = nullptr);
};

// The wreck and its place, as the game knows them.
struct JobSite
{
	std::string Kind;               // the wreck's kind
	double MassNow = 0;             // kg as it stands (parts off are lighter); 0: its kind's
	Lie L = Lie::None;
	std::string Job;                // the recovery job, if one ("bogged", "edge", "hill")
	bool bLog = false;              // a fallen tree lies across it
	bool bWheelsTurn = true;        // its wheels turn (not seized, burnt off or missing)
	int WheelsOff = 0;
	double SinkM = 0;               // how far its wheels are sunk
	double RollDeg = 0, PitchDeg = 0;
	int PartsApart = 0;             // pieces of it lying round about
	double X = 0, Z = 0;            // where it is
	bool bWay = false;              // the nearest track's point is known
	double WayX = 0, WayZ = 0;
};

struct JobSheet
{
	std::string CarryOn;            // "the Lomond Carrier's deck", "tows on its own wheels", ...
	std::vector<std::string> CarryKinds; // kinds whose deck takes it (best first)
	std::string WinchWith;          // the lightest kind whose winch is up to it, and how
	std::vector<std::string> WinchKinds;
	double PullN = 0;               // the pull it takes (N)
	std::vector<std::string> Kit;
	std::vector<std::string> WayIn;
	std::vector<std::string> Notes;
	// The way in, measured.
	double OffTrackM = 0, BelowTrackM = 0, SteepestDeg = 0, BogM = 0;
	bool bBurn = false, bWater = false, bRock = false;
	int Anchors = 0;
	int Planks = 0;
};

// The sheet for a wreck, over Ground (null: its place unknown, nothing on the way in), with the fleet.
JobSheet MakeJobSheet(const JobSite& Site, const std::vector<Hauler>& Fleet, const DeadIronSim::ITerrain* Ground, const JobTuning& T);
// As the clipboard and the noticeboard print it, one line each, headed "Job sheet".
std::vector<std::string> JobSheetLines(const JobSheet& S);
} // namespace DeadIronWreck
