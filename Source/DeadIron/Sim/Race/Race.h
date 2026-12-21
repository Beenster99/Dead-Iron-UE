// POINT TO POINT RACES (motorbikes plan M7; Docs/Race.md), plain C++17 with no Unreal types.
//
// Set up on the paper map: a start, a finish and any points between that everyone must pass, in order (each a
// circle on the ground). There is no course: any route from one to the next. The map shows the straight-line
// distance and the height gained on the way (the climb of the straight legs). Every player adds to the design
// and agrees with a click; then everyone is put at the start on a bike, a countdown, and go.
//
// Each rider's place is kept a few times a second (SampleEvery: a small track, kept for the replay and shared
// between co-op players), with marks where they crashed or were stuck. Through the points in order, then the
// finish: their time. First to the finish wins. Shown after: times, top speed, biggest jump (the longest time
// with both wheels off the ground), longest wheelie (front wheel up, rear down, moving) and crashes, and an award
// for each. The replay draws every route growing from start to finish (TrackTo), scrubbed back and forth.
// Alone: each start and finish pair keeps its best time and route (Bests), raced as a ghost (GhostAt) next time.
//
// Frames: the truck sim's (m, x and z across the ground, y up); times in seconds from the start (go).
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace DeadIronSim
{
class ITerrain;
}

namespace DeadIronRace
{
struct Point
{
	double X = 0, Z = 0;
	double R = 25.0;   // m: within this of it counts as there
};

struct Design
{
	bool bStart = false, bFinish = false;
	Point Start, Finish;
	std::vector<Point> Via;   // passed in order between them
	bool Ready() const { return bStart && bFinish; }
	// The start and finish pair's key (both rounded to 20 m), for the best times.
	std::string Key() const;
	// The straight-line length through the points in order (m).
	double StraightM() const;
	// The height gained along those straight legs (m, rises only), sampled every Step m over Ground.
	double ClimbM(const DeadIronSim::ITerrain& Ground, double Step = 10.0) const;
};

enum class Phase : uint8_t
{
	Design,
	Countdown,
	Running,
	Done
};

struct Sample
{
	float T = 0, X = 0, Z = 0, Y = 0;
	uint8_t Flags = 0;   // FlagCrash, FlagStuck
};
constexpr uint8_t FlagCrash = 1, FlagStuck = 2;

// What the game reads off a rider's bike each tick.
struct Feel
{
	double X = 0, Y = 0, Z = 0;
	double Speed = 0;              // m/s
	bool bFront = true, bRear = true;   // tyres on the ground
	bool bCrashed = false;         // off it (thrown, or the bike down)
};

struct Rider
{
	std::string Name;
	int Colour = 0;                // the player's colour's index (the game's)
	std::vector<Sample> Track;
	int NextVia = 0;               // the next point to pass (Via.size(): the finish)
	bool bFinished = false, bOut = false;
	double FinishT = 0;
	double TopSpeed = 0, BestAir = 0, BestWheelie = 0;
	double AirFor = 0, WheelieFor = 0, StuckFor = 0, LastT = 0;
	int Crashes = 0;
	bool bWasCrashed = false;
	double NextSample = 0;
};

struct Tuning
{
	double Countdown = 5.0;      // s from the agreement to go
	double SampleEvery = 0.5;    // s between a track's samples
	double StuckSpeed = 0.5;     // m/s under which, for StuckAfter s, a rider is stuck
	double StuckAfter = 6.0;
	double WheelieFrom = 3.0;    // m/s a wheelie must be moving at to count
	double MostSeconds = 1800.0; // the race ends after this (the rest are out)
};

struct Result
{
	int Rider = 0;
	int Place = 0;               // 1 first; 0 not finished
	double Time = 0;             // s, finished
	int Points = 0;              // points passed (not finished: how far they got)
	double Left = 0;             // m from them to their next point (not finished)
};

struct Award
{
	std::string Title;           // "Fastest", "Top speed", "Biggest jump", "Longest wheelie", "Most crashes"
	int Rider = -1;
	std::string What;            // "12:04", "87 km/h", "1.8 s in the air", "4.2 s", "3"
};

class Race
{
public:
	Tuning T;
	Design D;
	Phase At = Phase::Design;
	double Clock = 0;            // s since go (negative during the countdown)
	std::vector<Rider> Riders;

	// The design agreed: riders as named; the countdown starts.
	bool Begin(const std::vector<std::string>& Names, const std::vector<int>& Colours);
	// Each tick: the clock moves on Dt; during the race each rider's feel (by index) is taken in.
	void Step(double Dt, const std::vector<Feel>& Feels);
	// A rider gives up (or leaves the game).
	void Out(int Rider);
	bool Over() const { return At == Phase::Done; }
	std::vector<Result> Results() const;
	std::vector<Award> Awards() const;
	// One line for the screen: "1st Simon 12:04.3" ...
	static std::string TimeText(double Seconds);

private:
	void Take(Rider& R, const Feel& F, double Dt);
};

// A track's place at time T (between its samples), and its samples up to T (the replay's growing line).
bool PlaceAt(const std::vector<Sample>& Track, double T, double& X, double& Z);
std::vector<Sample> TrackTo(const std::vector<Sample>& Track, double T);

// Best times, by design key: the time, who, and the route (the ghost). Kept as text in the host's save.
struct Best
{
	double Time = 0;
	std::string Name;
	std::vector<Sample> Track;
};
class Bests
{
public:
	std::map<std::string, Best> ByKey;
	// A finished race's best run: kept if it beats the one held (true: a new best).
	bool Offer(const Race& R);
	const Best* Of(const std::string& Key) const;
	std::string Write() const;
	bool Read(const std::string& Text);
};
} // namespace DeadIronRace
