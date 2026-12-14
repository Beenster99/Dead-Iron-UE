// CLOSING THE GAME LOOP, stage L5 (Docs/Loop.md "Weather windows"), plain C++17 with no Unreal types.
//
// The season decides when a wreck is easy, hard or out of reach, from the weather the estate already runs
// (Sim/Weather: the burns' spate, the ground's wetness, the snow lying at each height, the frost in the
// ground), never from a timer:
//   - a wreck by the water (a ford, or one the burn has flooded) is in reach in a dry spell and shut while
//     the burn is up;
//   - one on high ground is cut off while deep snow lies there;
//   - one in a bog is shut while the ground is waterlogged, and best fetched in a hard frost, when the
//     frozen ground carries a truck (the ground itself firms: FEstateGround::Softness, FGroundSnow::Frost).
// Better kit widens a window (stage L0's capability list): a truck that wades deep gets through a burn
// that is up, one good in snow or on tracks gets up the hill, a long winch line reaches into a wet bog.
//
// The outlook steps a copy of the weather ahead (its spells are dealt ahead from the seed in its state, so
// the forecast is true) to say when the window next opens or shuts. A wreck left waiting ages: a little
// rust for each hour of wet ground, more under water, capped (Weathering).
#pragma once

#include "Loop/Capability.h"
#include "Weather/EstateWeather.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronLoop
{
// What a wreck's place has a window for.
enum class EWindow : uint8_t { None = 0, Flood, High, Bog };
const char* WindowKey(EWindow W);   // "none", "flood", "high", "bog"

// How it is to get in now: best (a bog frozen hard), open, hard going, shut.
enum class EReach : uint8_t { Best = 0, Open, Hard, Shut };
const char* ReachKey(EReach R);     // "best", "open", "hard", "shut"

struct WindowTuning
{
	double HighFrom = 180;    // m above OD: a wreck this high is on high ground
	// By the water: the spate (0..1) that makes it hard going and shuts it; with a truck that wades at least
	// WadeKit m, it shuts only at FloodShutKit. Open ground this wet is hard going too.
	double FloodHard = 0.2, FloodShut = 0.45, FloodShutKit = 0.75, WadeKit = 1.0, OpenHard = 0.75;
	// High ground: lying snow (m) that makes it hard going and shuts it; a truck good in snow (SnowKit) or on
	// tracks gets in until SnowShutKit. Ice this thick under it is hard going.
	double SnowHard = 0.06, SnowShut = 0.25, SnowShutKit = 0.6, IceHard = 0.4;
	int SnowKit = 2;
	// A bog: open ground's wetness that makes it hard going and shuts it; a winch with LineKit m of line
	// reaches it until BogShutKit; frost in the ground this deep makes it the best time.
	double BogHard = 0.6, BogShut = 0.82, BogShutKit = 0.95, LineKit = 60, FrostBest = 0.6;
	// The weather setting's difficulty (settled, changeable, wet): the thresholds times this.
	double Difficulty[3] = {1.2, 1.0, 0.85};
	// Waiting: open ground at least this wet counts as wet hours; rust a game hour wet and under water,
	// silt a game hour under water, each capped.
	double AgeWet = 0.6, RustWet = 0.0006, RustUnder = 0.004, GrimeUnder = 0.01, RustCap = 0.12, GrimeCap = 0.2;
	// The outlook: game hours looked ahead, in steps of.
	double Ahead = 48, Step = 0.25;
	// The callers' words (loop.json "window" "lines"): "<window>.<reach>" and "<window>.<reach>.<then>".
	std::map<std::string, std::vector<std::string>> Lines;

	void Read(const DeadIronSim::Json& J);
};

// A wreck's place: what its window is and how high it lies.
struct Place
{
	EWindow Kind = EWindow::None;
	double Height = 0;
};
// From the director's spot ("ford", "soft", ...), the wreck's lie ("flood", "buried", ...) and its height.
// By the water first, then high ground, then a bog.
Place PlaceOf(const std::string& Spot, const std::string& Lie, double HeightM, const WindowTuning& T);

// What the team's trucks can do between them, for the windows.
struct WindowFleet
{
	double WadeM = 0, WinchLine = 0;
	int Snow = 0;
	bool Tracked = false;
	void Add(const Capabilities& C);
};

struct Reach
{
	EReach At = EReach::Open;
	bool bKit = false;      // shut to most, open to the fleet's kit
	std::string Why;        // "the burn is over it", "" when open
};
Reach ReachOf(const Place& P, const DeadIronSim::FWeatherState& W, const WindowFleet& F, const WindowTuning& T);

// The frost in the ground (0..1) and the snow lying (m) at a height now.
double FrostAt(const DeadIronSim::FWeatherState& W, double HeightM);

// When it next changes: shut to not, or not to shut, or a bog to its best (or out of it).
struct Outlook
{
	Reach Now, Then;
	double ChangeIn = -1;   // game hours, -1 not within Ahead
};
Outlook OutlookOf(const Place& P, const DeadIronSim::FWeatherState& W, const DeadIronSim::FEstateCalendar& C, const WindowFleet& F, const WindowTuning& T);
// Which of shut, best and the rest a reach is in (the outlook's change is between these).
int ReachGroup(EReach R);

// The job card's line: "Shut: the burn is over it. Likely open again about 06:00 tomorrow." (Clock: the
// clock's hour now.) "" for a place with no window.
std::string OutlookLine(const Place& P, const Outlook& O, double Clock);
// What the caller says of it on the radio (loop.json's lines; Luck picks among them). "" none.
std::string CallerLine(const Place& P, const Outlook& O, const WindowTuning& T, uint32_t Luck);
// For the despatcher's sheet: "getting in": the card's line in plain words.
std::string SheetLine(const Place& P, const Outlook& O, double Clock);

// A wreck left waiting: wet hours and hours under water, and the rust and silt they give (capped).
struct Weathering
{
	double WetHours = 0, UnderHours = 0;
	void Step(const Place& P, const DeadIronSim::FWeatherState& W, double Dh, const WindowTuning& T);
	double Rust(const WindowTuning& T) const;
	double Grime(const WindowTuning& T) const;
	std::string Save() const;
	bool Load(const std::string& Text);
};
} // namespace DeadIronLoop
