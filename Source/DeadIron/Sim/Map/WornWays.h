// THE WAYS AS YEARS OF TRAFFIC LEFT THEM (the person, 15 Dec 2026: "the roads in the maps need to be pre-baked
// with tyre tracks already in them to show that they are already used for traffic. Not just two tracks but a
// number of them which have created their own troughs and gulleys - this makes driving across them a bit more
// bumpy (unless its really wet)"). Plain C++17. Docs/Ground.md "Worn ways".
//
// Every track and road in a map's features.json ("ways": line, width, kind, y) gets, across it:
//   - ten vehicles' passes (0.18.0 playtest, the person: "assume 10 vehicles have passed through on the road
//     and that the line they chose was not all the same and that they often have different tread patterns"):
//     cars and Land Rovers, vans, lorries on twin tyres, tractors, the estate's trucks, timber wagons, each with
//     its own track width, tyre width, weight, line across the way and wander along it, and its tyres' tread
//     (laid in the ground's tread marks, WornGround.h PrintsAt), so the grooves cross and part and the deepest
//     trough is where most of them ran;
//   - where a way joins another (the person, 16 Dec: "ours should run along the road (this pic shows a joining
//     road)"), its traffic's turns: each pass swings round the corner on its own curve, onto the other way
//     either way along it, so the prints fan out and cross there;
//   - a grass crown between them on a track (a low camber on a road) and a low berm outside them;
//   - along it: deeper on soft stretches (FEstateGround::WaySoil), shallower on stony ones, its line
//     drifting across the way; on slopes the water has scoured the wheel troughs into gulleys and cut
//     runnels across the way; potholes, most often in the wheel lines;
//   - a fine roughness all over (what makes the ride bumpy).
// It fades out at the way's edges, into the yard, onto bridges' decks and into fords.
//
// It is a fixed function of the place, the same on every machine (no randomness but hashes of the way's
// id), handed to the dig map as its IWornGround (Sim/Ground/WornGround.h): the ruts, the trucks' ground,
// the drawing and the puddles all read the ways as worn through it. Wetter (the wear level), the ridges
// slump and the troughs silt up and fill: less bumpy, more of a slither.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Ground/WornGround.h"

namespace DeadIronSim
{
class FEstateGround;
struct Json;

class FWornWays final : public IWornGround
{
public:
	/** Builds the ways from a map's features.json, `Ground` (loaded) saying where the yard, decks and fords are. */
	void Build(const Json& Features, const FEstateGround& Ground);
	/** Builds from a features.json file. False (and no ways) if it doesn't read. */
	bool Load(const std::string& FeaturesPath, const FEstateGround& Ground, std::string* Error = nullptr);
	void Reset();
	bool Empty() const { return Segs.empty(); }
	int WayCount() const { return static_cast<int>(Ways.size()); }
	/** How many turns were worn in where ways join. */
	int TurnCount() const { return static_cast<int>(Arcs.size()); }

	// ---- IWornGround ----
	double Change(double X, double Z, int Wet) const override;
	bool AnyIn(double X0, double Z0, double X1, double Z1) const override;
	int PrintsAt(double X, double Z, double Reach, FTreadPrint* Out, int Max) const override;

	/** How many vehicles' passes each way was worn by. */
	static constexpr int PassesPerWay = 10;

	/** Where (x, z) lies on the nearest way: its distance along it (m), across it from its middle (m, + to its left), its half width. False if on none. */
	bool Locate(double X, double Z, double& Along, double& Across, double& Half) const;

	/** The wear level's share of the ridges kept (1 at level 0, as worn; less wetter). */
	static double RidgeKept(int Wet);

private:
	// One vehicle's pass along a way: half its track width, half its tyre's (or twin tyres') width, how deep it
	// pressed, its line (from the traffic's middle, m) and how far and how long that line wanders, which way it
	// went (+1 along the way's line, -1 back), and its tyres' tread pattern (WornGround.h).
	struct FPass
	{
		double Half = 0.7, Tyre = 0.1, Depth = 0.03, Base = 0, Wander = 0.2, WanderLen = 40;
		double Dir = 1, Rank = 0;
		int Pattern = 0, Deep = 0;
	};
	struct FWay
	{
		double Half = 2.1;
		bool bTrack = true;
		uint32_t Seed = 0;
		std::vector<FPass> Passes;
	};
	// One pass's turn where its way joins another: round a circle (centre, radius, from angle A0 through Sweep,
	// + anticlockwise in x, z) then straight on along the other way (T, for Lead m, fading out), its tyres R +- the
	// pass's half track.
	struct FArc
	{
		double Cx = 0, Cz = 0, R = 8, A0 = 0, Sweep = 1.57, Tx = 1, Tz = 0, Lead = 8;
		FPass P;
		double Weight = 1;
	};
	struct FSeg
	{
		double Ax = 0, Az = 0, Dx = 1, Dz = 0, Len = 0, S0 = 0, Grade = 0, Wa = 1, Wb = 1;
		int Way = 0;
	};
	// (The nearest segment to (x, z) within its way's reach, or -1; with where on it.)
	int Nearest(double X, double Z, double& T, double& C) const;
	double Profile(const FWay& W, const FSeg& S, double Along, double Across, double X, double Z, int Wet, double ArcSum = 0) const;
	// A pass's line across its way at S (m from the way's middle) and the way it leans (d line / d s).
	double PassLine(const FWay& W, int V, double S, double* Slope = nullptr) const;
	// How much deeper the traffic sank at S: 1 on firm ground, to 2.4 on the way's soft stretches.
	static double SoftPatch(const FWay& W, double S);
	// How deep a pass pressed along at S (its own depth, varying, and the soft stretches').
	double PassDepth(const FWay& W, int V, double S) const;
	// The turns' pressing at (x, z): their prints' sum (as FPass depths) and the mud they pushed up beside them.
	void ArcPress(double X, double Z, double& Sum, double& Lip) const;
	void AddArcs(const std::vector<double>& Px, const std::vector<double>& Pz, int Wi, double AllowedEnd0, double AllowedEnd1);

	std::vector<FWay> Ways;
	std::vector<FSeg> Segs;
	std::vector<FArc> Arcs;
	// Segments filed into `Bucket` m squares (CSR: Start[k]..Start[k + 1] in Index).
	static constexpr double Bucket = 16.0;
	double Bx0 = 0, Bz0 = 0;
	int Bnx = 0, Bnz = 0;
	std::vector<uint32_t> Start;
	std::vector<uint32_t> Index;
	std::vector<uint32_t> ArcStart, ArcIndex;
};
} // namespace DeadIronSim
