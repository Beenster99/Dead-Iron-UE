// The CB radio's call-ins, plain C++ (Docs/Director.md "On the CB"). Ported from Dead Iron's radio tips
// (src/sim/rumours.ts at 64766a9: tipFor, compass, roughly): a person on the radio says what's wrong and
// roughly where they are, a little off both ways as people's words are, and the map draws it as a wedge
// (a bearing range and a distance range from where it was heard), not a point. Working out where she is
// is part of the job.
//
//   First:    the call-in itself, heard at the shed's set or in a cab: the trouble, a bearing and distance
//             from the yard, and one thing the caller can see.
//   Back:     calling them back for another clue (a landmark, the lie of the ground): the wedge from the
//             yard narrows each time, and the pay drops a little (PayAfter).
//   Bearing:  from a cab's set out on the estate, a bearing on the caller's signal from where the cab is:
//             a narrow wedge of bearing only. Where two wedges cross is where she is.
//
// Every word and every skew comes from the deal's own luck, so every machine and a saved game hear the
// same thing. Bearings are degrees from north (-z), clockwise; places are sim metres.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "Director/Director.h"
#include "Director/Sites.h"

namespace DeadIronRadio
{
using DeadIronDirector::Point;

struct Wedge
{
	double FromX = 0, FromZ = 0;
	double BearingMin = 0, BearingMax = 0;   // degrees; BearingMax may pass 360 (it wraps)
	double DistMin = 0, DistMax = 0;
};

// Whether (X, Z) lies in the wedge.
bool InWedge(const Wedge& W, double X, double Z);
// The wedge's outline (sim m), for the map: the near arc, the far arc back, closed. Steps along each arc.
std::vector<Point> Outline(const Wedge& W, int Steps = 16);
// Its area (m^2), for the tests: a call back makes it smaller.
double Area(const Wedge& W);
// The wall map's plot (the shed upgrade, Docs/Upgrades.md): where every wedge and bearing given for a job
// agrees, as a ring: its middle and radius (sim m). Sampled over the first (the latest call-in's wedge).
// False if they don't meet anywhere.
bool Plot(const std::vector<Wedge>& All, Point& At, double& Radius, int Grid = 48);

// A bearing as a person says it ("north-west"), and a distance ("maybe 600 yards", "a mile and a half").
std::string Compass(double Deg);
std::string Roughly(double Metres);

struct Tuning
{
	double Skew = 12;        // degrees the caller's bearing is off, at most (Dead Iron skew)
	double Spread = 20;      // the wedge's half width, degrees (Dead Iron spread)
	double Far = 0.15;       // how far off their distance is, a fraction (Dead Iron far)
	double Depth = 0.35;     // the wedge's depth, a fraction of the distance (Dead Iron depth)
	double Narrow = 0.6;     // each call back: spread, depth, skew and far times this
	double MinSpread = 4;
	double MinDepth = 0.06;
	int MostCallBacks = 3;
	double PayCut = 0.1;     // each call back takes this fraction of the pay
	double CallBackWait = 20;    // seconds of play between call backs to one caller
	double BearingSpread = 8;    // a cab's bearing: half width, degrees
	double BearingSkew = 5;
	double BearingReach = 5000;  // ... and how far it reaches
	double BearingApart = 250;   // a new bearing must be taken this far from the last ones
	double LandmarkReach = 900;  // what a caller can see
	double FromYardNear = 300;   // a set within this of the yard hears from the yard

	void Read(const DeadIronSim::Json& J);
};

struct Caller
{
	std::string Name;   // "Donald"
	std::string From;   // "from the forestry"
};

// What can be said (Data/Radio/lines.json).
struct Lines
{
	std::vector<Caller> Callers;
	std::map<std::string, std::vector<std::string>> Trouble;   // by contract type
	std::map<std::string, std::vector<std::string>> Setting;   // trees, open
	std::map<std::string, std::vector<std::string>> Spot;      // by spot (track, soft, edge, slope, ford)
	std::vector<std::string> Opening;   // "Shed, shed, are you there?"
	std::vector<std::string> Again;     // a call back's opening
	std::vector<std::string> Relay;     // Despatch calling a cab with a job near it ("Despatch to the truck, come in.")
};

// One thing heard on the radio.
struct Call
{
	std::string Caller;   // "Donald from the forestry"
	std::string Text;     // what they said
	std::string Title;    // a line for the list: "Won't start: north-west, about a mile"
	Wedge W;
	int Clue = 0;         // 0 the call-in, 1.. call backs; -1 a cab's bearing
	bool bDespatch = false;   // Despatch passing a job on to a cab out on the estate (spoken in her voice)
};

class Radio
{
public:
	bool Read(const DeadIronSim::Json& Tune, const DeadIronSim::Json& LinesJson, std::string* Error = nullptr);
	bool Load(const std::string& TuningPath, const std::string& LinesPath, std::string* Error = nullptr);
	const Tuning& Tune() const { return T; }
	// The shed's radio upgrades (Docs/Upgrades.md): the call-ins' wedges (spread, depth and the caller's
	// words) and the cabs' bearings this many times as wide; 1 as director.json has them.
	void SetClear(double Wedges, double Bearings) { WedgeTimes = Wedges; BearingTimes = Bearings; }
	double WedgeClear() const { return WedgeTimes; }
	const Lines& Said() const { return L; }

	// Who is calling for a deal (the same every time for the deal).
	std::string CallerOf(const DeadIronDirector::Deal& D) const;
	// The call-in. Yard: where the wedge is from (the yard, or bAway: the cab it was taken in out on the
	// estate, Director::FromOf). Y: the ground's height there. The title gives the bearing in degrees and
	// the distance ("Bearing 315 (north-west), about a mile from the yard"). A cab's call-in (Source::Chance)
	// is Despatch passing it on to the cab, in her words, with the caller's quoted.
	Call First(const DeadIronDirector::Deal& D, const DeadIronDirector::Site& S, const DeadIronDirector::Features& F, Point Yard, double YardY, bool bAway = false) const;
	// The N-th call back (1 ..): another clue, and a narrower wedge from the same place.
	Call Back(const DeadIronDirector::Deal& D, const DeadIronDirector::Site& S, const DeadIronDirector::Features& F, Point Yard, int N, bool bAway = false) const;
	// A bearing on her signal taken from a cab at At (the K-th bearing taken on this deal: its own skew).
	// (Sharp: the cab's set; a wireless set upgrade's direction-finding aerial narrows the wedge and its
	// skew, VehicleSpec::RadioBearing. 1 as Dead Iron's. Range: a long-range wireless's, VehicleSpec::RadioRange:
	// her signal's strength says how far off she is within that share either way, so the wedge is cut to a
	// stretch of it that holds her; 0 as Dead Iron's, out to the bearing's reach.)
	Call Bearing(const DeadIronDirector::Deal& D, const DeadIronDirector::Site& S, Point At, int K, double Sharp = 1.0, double Range = 0.0) const;
	// The pay after N call backs.
	int PayAfter(int Pay, int CallBacks) const;

	// The things the caller can see from where she is, nearest first (the clues, in the order given).
	std::vector<std::string> Clues(const DeadIronDirector::Deal& D, const DeadIronDirector::Site& S, const DeadIronDirector::Features& F) const;

private:
	Tuning T;
	Lines L;
	double WedgeTimes = 1, BearingTimes = 1;
	Wedge Around(const DeadIronDirector::Deal& D, double TrueX, double TrueZ, Point From, int N, double& SaidBearing, double& SaidDist) const;
};
} // namespace DeadIronRadio
