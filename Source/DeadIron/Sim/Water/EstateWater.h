// THE ESTATE'S WATER as everything asks it (the water contract, Water.h): a port of Dead Iron's
// waterAt (reference/dead-iron-64766a9/src/sim/water.ts) over the estate's baked burns, lochs and sea
// (Data/Maps/Estate/features.json, written by Tools/map/build_ground.py). Plain C++17.
//
// - Burns and rivers: each a ribbon either side of its line (Half = width / 2 + 0.8 m, the same as the
//   drawn ribbon in Tools/map/make_terrain.py), its surface the baked water line, interpolated along
//   each stretch. Beyond the channel (width / 2) only where that surface stands over the ground. The
//   nearest stretch decides (at a bend or where burns meet, the water is the nearest one's).
// - The current: downstream along the stretch, fastest at the middle line, slack at the edges. Its
//   speed at the middle is Manning's from the stretch's slope and depth (so steep shallow runs and
//   narrows race and the flat river pools drift), clamped to [MinCurrent, MaxCurrent], and a spate
//   quickens it by up to Spate times (Dead Iron's CONFIG.made.water.spate).
// - Lochs: flat, at their level, wherever the ground is under it within their reach.
// - The sea: wherever the ground is under sea level.
// - Floods: each burn has its own flood 0..1 (SetStreamFlood, by its index in features.json "streams";
//   SetFlood sets them all). In flood a burn stands Rise x flood metres higher and spreads up to Widen m
//   beyond its ribbon where its banks are low (Dead Iron CONFIG.weather.flood). Lochs rise with the
//   mean flood. Every machine sets the same floods, so every machine answers the same.
//
// Kept in 25 m squares, each listing the stretches and lochs that reach into it: a few short sums per question.
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "Vehicle/Ground.h"
#include "Water/Water.h"

namespace DeadIronSim
{
struct FWaterConfig
{
	double Rise = 0.5;        // m a burn stands higher at full flood (weather FloodRise)
	double Widen = 2.5;       // m a flooded burn spreads beyond its ribbon (weather FloodWiden)
	double Spate = 2.5;       // the current's quickening at full flood
	double Manning = 0.07;    // Manning's n of a shallow, bouldery upland channel
	double MinCurrent = 0.12, MaxCurrent = 1.6;   // m/s at the middle line, as designed
	double MaxSpateCurrent = 3.2;   // m/s at the middle line at full flood
	double MinSlope = 0.0005;   // the flattest a stretch is taken to be (pools still drift)
	double Bucket = 25.0;     // m, the squares
};

// One burn or river as baked (features.json "streams").
struct FWaterStream
{
	std::string Id, Name, Kind;   // Kind: "stream", "river", ...
	double Width = 0;             // m, the channel
	std::vector<double> X, Z, Water, Bed;   // per line point
};

// A ford (features.json "fords"): where a track crosses a burn.
struct FWaterFord
{
	double X = 0, Z = 0, Yaw = 0, Water = 0, Bed = 0, Width = 0;
	std::string Stream, StreamKind, Way;
	int StreamIndex = -1;   // the nearest stream's index, -1 if none within 10 m
};

struct FWaterLoch
{
	double X = 0, Z = 0, Level = 0, R = 0;
};

class FEstateWater final : public IWater
{
public:
	// Reads <Dir>/features.json. Ground: what the depth is measured to (the estate's FEstateGround);
	// it must outlive this.
	bool Load(const std::string& Dir, const ITerrain& Ground, std::string* Error = nullptr);
	bool IsLoaded() const { return Ground != nullptr; }

	// ---- IWater ----
	bool At(double X, double Z, WaterHere& Out) const override;

	// ---- Floods ----
	void SetFlood(double Flood01);
	// MostRise: m this burn stands higher at full flood (< 0: Config.Rise). A hill burn might top out at
	// 0.6 m and Saddell Water at 1.2 m; its widening and current follow the same 0..1.
	void SetStreamFlood(int Stream, double Flood01, double MostRise = -1.0);
	// m the burn stands above its designed level now.
	double StreamRise(int Stream) const { return Stream >= 0 && Stream < (int)Flood.size() ? Flood[Stream] * Rise[Stream] : 0.0; }
	double StreamFlood(int Stream) const { return Stream >= 0 && Stream < (int)Flood.size() ? Flood[Stream] : 0.0; }
	// Bumped whenever a flood changes (readers that cache, such as the drawn water, redraw).
	uint32_t FloodVersion() const { return Version; }

	// ---- What else the water knows ----
	// The index of the stream whose water is at (X, Z), or -1 (sea, loch, dry).
	int StreamAt(double X, double Z) const;
	// The current at a stream point's middle line as designed (no flood), m/s.
	double DesignCurrent(int Stream, int Point) const;

	std::vector<FWaterStream> Streams;
	std::vector<FWaterFord> Fords;
	std::vector<FWaterLoch> Lochs;
	double SeaLevel = -1000.0;
	bool bHasSea = false;
	FWaterConfig Config;

private:
	struct FReach
	{
		double Ax, Az, Bx, Bz, Half, Channel, Ay, By, Current;
		int Stream;
	};
	struct FSquare
	{
		std::vector<int> Reaches, Lochs;
	};
	bool Best(double X, double Z, WaterHere& Out, int* StreamOut) const;
	long long Key(int I, int J) const { return (long long)I * 1000003LL + J; }
	const ITerrain* Ground = nullptr;
	std::vector<FReach> Reaches;
	std::unordered_map<long long, FSquare> Squares;
	std::vector<double> Flood, Rise;
	double MeanFlood = 0, MaxFlood = 0;
	uint32_t Version = 0;
};
} // namespace DeadIronSim
