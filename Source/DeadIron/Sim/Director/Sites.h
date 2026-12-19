// The job director's places, plain C++ (Docs/Director.md "Where work is dealt"). Ported from Dead Iron's
// wreck sites (src/sim/rumours.ts at 64766a9: wreckSites, dealSites): a pool of places worked out from the
// ground itself, the same on every machine and every game, that the director deals contracts to from the
// game's seed, so the same kind of job lands somewhere new each time.
//
// Dead Iron scanned a grid for level ground clear of trees and tracks. A contract here needs a truck a
// team can drive to and a goal that makes sense for the job, so the pool is found along the tracks a
// truck can reach from the yard (the estate's ways joined to the yard's, Reachable), and each place is
// one of five spots:
//   Track: level, firm ground just off a track (a truck that won't start, a dry tank, a tow home);
//   Soft:  soft ground just off a track, with the firm track beside as the goal (pull her out);
//   Edge:  the ground falling away below a track (a truck over the edge, on her side);
//   Slope: a steep slope with a top above it (a dead truck to winch up onto the top);
//   Ford:  in a ford, with the far bank as the goal (stalled in the water).
//
// Sim metres, x east, z south, y up; bearings are degrees from north (-z), clockwise (east +x).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronDirector
{
// What the director needs of the ground (the Unreal side answers from FEstateGround and FEstateTrees;
// the tests from the real estate too, or a made-up ground).
class IGround
{
public:
	virtual ~IGround() = default;
	virtual double Height(double X, double Z) const = 0;
	// The ground's class (Sim/Map/EstateGround.h EGroundClass: 2 peat, 3 forest, 5 track, 6 road, 9 bed...).
	virtual int Class(double X, double Z) const = 0;
	// How soft (0 firm .. 1 a bog), at the ground's normal wetness.
	virtual double Softness(double X, double Z) const = 0;
	// How many solid trees stand within R m.
	virtual int TreesWithin(double X, double Z, double R) const = 0;
};

struct Point
{
	double X = 0, Z = 0;
};

// A way (track or road) or a burn, as Data/Maps/Estate/features.json has them.
struct Line
{
	std::string Id, Kind, Name;
	double Width = 0;
	std::vector<Point> Pts;
	// (Trails only, Docs/Trails.md) How rocky the ground is at each point, 0..1.
	std::vector<float> Rocky;
};

// Something a caller can see and name (Docs/Director.md "Landmarks").
struct Landmark
{
	std::string Kind;   // yard, shieling, quarry, ford, bridge, burn, loch, road, summit, wood, farm
	std::string Name;   // "the ford on the Saddell Water", "the quarry"
	double X = 0, Z = 0;
	double Height = 0;  // filled in by FillHeights from the ground
};

// (E5) A wild site from the map's episodes.json (Tools/map/make_episodes.py).
struct WildSite
{
	double X = 0, Z = 0, WayX = 0, WayZ = 0;
	int Difficulty = 1;
	std::string Type;    // the ground type it stands on
};

// The estate's features the director reads: features.json (ways, streams, fords, bridges, lochs, sites)
// and Data/Director/landmarks.json (the names a map has none for: hills, farms).
struct Features
{
	std::vector<Line> Ways, Streams;
	// (Motorbikes M5, Docs/Trails.md) The map's trails, from Trails/trails.json beside features.json if the map has
	// one: Kind "sheep" (made by the rules) or OpenStreetMap's path, footway, bridleway, cycleway, steps.
	std::vector<Line> Trails;
	std::vector<Landmark> Fords, Bridges, Landmarks;
	Point Yard;
	double YardR = 34;
	double SeaLevel = 0;
	// (E5) Wild sites, from episodes.json beside features.json if the map has one.
	std::vector<WildSite> Wild;

	bool Read(const DeadIronSim::Json& FeaturesJson, std::string* Error = nullptr);
	// The landmarks file ({"landmarks": [{"kind", "name", "x", "z"}]}). Adds to Landmarks.
	void ReadLandmarks(const DeadIronSim::Json& LandmarksJson);
	bool Load(const std::string& FeaturesPath, const std::string& LandmarksPath, std::string* Error = nullptr);
};

enum class Spot : uint8_t
{
	Track,
	Soft,
	Edge,
	Slope,
	Ford,
	// (Environment plan E5, Docs/Episodes.md) Open country off the tracks, anywhere a truck can get to: episodes.json.
	Wild,
	Count
};
const char* SpotName(Spot S);
bool SpotByName(const std::string& Name, Spot& Out);

// One place a job can be dealt to.
struct Site
{
	int Id = 0;          // its index in the pool
	Spot Kind = Spot::Track;
	double X = 0, Z = 0; // where her truck stands
	double Yaw = 0;      // her heading (radians, 0 faces north -z, clockwise): along the track
	double GoalX = 0, GoalZ = 0, GoalR = 0;  // where she counts as recovered (Soft, Slope, Ford: elsewhere)
	double Y = 0;        // the ground's height there
	std::string Setting; // trees or open (Dead Iron's Setting): what the caller sees round her
	int Way = -1;        // the way she is by
	double FromYard = 0; // straight-line metres from the yard
	int Difficulty = 0;  // (Wild) 1 easy going in, 2 an off-road episode with a way round, 3 a long way round
	double WayX = 0, WayZ = 0; // (Wild) where to leave the track for it
};

// How the pool is found (Data/Director/director.json "sites").
struct SiteTuning
{
	double Along = 60;        // m between places looked at along a way
	double FromYard = 350;    // none nearer the yard than this (Dead Iron fromBarn)
	double Margin = 120;      // none nearer the map's edge
	double MapHalf = 5000;    // the map's half size (the estate is 10 km square)
	double AboveSea = 2;
	double Slope = 0.14;      // Track: the rise over the run across 6 m, at most (Dead Iron slope)
	double Clear = 4.5;       // no tree trunk within this (Dead Iron clear)
	double Wood = 6;          // trees within 20 m that make it "in the trees"
	double TrackOff[2] = {7, 13};   // Track: how far off the way's middle
	double SoftOff[2] = {7, 16};
	double SoftMin = 0.5;     // Soft: softness at least
	double EdgeOff[2] = {10, 20};
	double EdgeDrop = 4;      // Edge: lower than the track by at least
	double EdgeSlopeMost = 0.9;
	double SlopeOff[2] = {25, 60};
	double SlopeRange[2] = {0.2, 0.45};
	double TopGain = 8;       // Slope: the top is at least this much higher
	double TopReach = 90;     // ... and at most this far up the slope
	double TopFlat = 0.1;     // ... and flat to this
	double JoinWays = 10;     // ways within this of each other join
	double Apart = 40;        // two places of one spot at least this far apart
	struct Avoid { double X, Z, R; };
	std::vector<Avoid> Avoids;    // places to keep clear (the fixed estate jobs)

	void Read(const DeadIronSim::Json& J);
};

// Which ways a truck can reach from the yard: each way's index, true if it joins (through others) a
// way within YardR + 40 m of the yard.
std::vector<bool> Reachable(const Features& F, double JoinWays);

// The pool, in a fixed order (the same ground, the same pool).
std::vector<Site> FindSites(const IGround& G, const Features& F, const SiteTuning& T);
// Each landmark's height from the ground (a caller says "well up the hill from the quarry").
void FillHeights(const IGround& G, Features& F);

// Bearing (degrees from north, clockwise, 0..360) and distance from (Fx, Fz) to (X, Z).
double BearingTo(double Fx, double Fz, double X, double Z);
double DistanceTo(double Fx, double Fz, double X, double Z);
} // namespace DeadIronDirector
