// WATER THAT GATHERS IN RUTS (Docs/Wet.md "Puddles that gather"). Plain C++17.
//
// Rain falls into the ruts and worn tracks round the viewer (with what runs in off the ground beside them), runs
// downhill along them, gathers in their low places and stands there flat. When a hollow is full it spills over its
// lowest lip into the next one, or out onto turf, which soaks it away. Firm stony ground drains its water away in
// hours; bog keeps it. In a dry spell it slowly dries. Puddles build up while it rains and stay a while after.
//
// The water is worked on the dig map's 12.5 cm grid, in 8 m tiles, wherever the ground has been changed (ruts,
// berms, worn ways). A point whose ground is untouched is turf: water that reaches it is gone. Each pass moves part
// of each drop in the water's surface to the lower neighbours (a pull toward one level), so water moves about a
// cell a pass and pools level. Only wet points cost anything.
//
// Further out than `Radius` the old reckoning stands (Sim/Wet/Puddle.h: each hollow a share full by the weather's
// wetness). A tile that comes into range starts from that, so nothing jumps.
//
// Each machine works its own (it is how things look, and how wet a wheel gets): it follows the same ground and
// weather on all of them.
#pragma once

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Ground/DigMap.h"
#include "Ground/GroundSurvey.h"

namespace DeadIronSim
{
struct FPuddleConfig
{
	double Radius = 48.0;     // m round the viewer worked (further out: Puddle.h's share-full hollows)
	double RainMmH = 8.0;     // rain at Rain 1 (heavy), mm an hour
	double Runoff = 2.5;      // what a rut gathers over the rain falling in it once the ground beside is soaked
	                          // through (it drains in); on ground still taking water, only the rain in the rut
	double Head = 0.1;        // m of standing water that doubles its soaking away (the weight of it pushes it in)
	double DrainMmH = 4.0;    // how fast firm ground (Puddle::Holding 0.2) soaks it away, mm an hour (a pressed rut floor is tight); bog none
	double DryMmH = 0.4;      // drying, mm an hour
	double Touched = 0.003;   // m: ground changed by this much holds water; less, it is turf that soaks it up
	double Share = 0.2;       // of each drop in the water's surface to a lower neighbour, moved a pass
	double Shown = 0.001;     // m: water changed by this much at a point redraws its tile
};

class FPuddleWater
{
public:
	explicit FPuddleWater(const FPuddleConfig& InConfig = FPuddleConfig()) : Cfg(InConfig) {}

	const FPuddleConfig& Config() const { return Cfg; }

	/**
	 * Keeps the tiles within `Radius` of (X, Z) that have ruts or a worn way in them: new ones read the ground and
	 * start with Puddle.h's water for `Fill` (Puddle::Fill, the weather's), changed ones (the map's revision, the
	 * worn ways' wetness) read it again and keep their water. Cheap when nothing moved or changed.
	 */
	void Follow(double X, double Z, const FDigMap& Map, const IGroundSurvey& Survey, double Fill);

	/**
	 * How fast each tile soaks its water away, asked of the ground again (its softness follows the weather: soaked
	 * through in a long rain it drains slower). Call now and then (every few seconds); not while a step runs.
	 */
	void Soak(const IGroundSurvey& Survey);

	/** `Dt` seconds of the weather's time: rain (0..1) falling in, soaking away and drying. Then `Passes` passes of flow.
	 *  `Soaked` (0..1, Puddle::Soaked of the weather's wetness): how much of the ground beside runs in. */
	void Step(double Dt, double Rain, int Passes, double Soaked = 1.0);

	/** Whether grid point (I, J) is in a tile worked here (else ask Puddle.h). */
	bool Has(int I, int J) const;
	/** The water standing at grid point (I, J), m (0 outside the tiles worked). */
	double DepthAt(int I, int J) const;
	/** The same at (X, Z) m, blended between points as the dig map blends its own. */
	double DepthAtXZ(double X, double Z) const;

	/** The water at (I, J) as last given out by TakeChanged (what is drawn; untouched by Step, so it can be read
	 *  while a step runs elsewhere). */
	double ShownAt(int I, int J) const;
	double ShownAtXZ(double X, double Z) const;

	/** The tiles whose water changed by `Shown` anywhere since they were last given out (to redraw). */
	void TakeChanged(std::vector<std::pair<int, int>>& Out);

	/** All the water worked here, m^3 (tests). */
	double Volume() const;
	int TileCount() const { return static_cast<int>(Tiles.size()); }
	void Clear();

private:
	struct FTile
	{
		int Ti = 0, Tj = 0;
		float H[DigTilePoints];      // the ground's height (survey and change), m
		float Drain[DigTilePoints];  // m/s it soaks away; below 0: untouched turf (takes what reaches it)
		float W[DigTilePoints];      // water, m
		float Shown[DigTilePoints];  // water when last given out
		float Delta[DigTilePoints];  // a pass's change
		FTile* Next[4] = {nullptr, nullptr, nullptr, nullptr}; // -x, +x, -z, +z
		int Wet = 0;                 // points with water
		bool bChanged = false;
	};

	FPuddleConfig Cfg;
	std::unordered_map<int64_t, std::unique_ptr<FTile>> Tiles;
	double LastX = 1e30, LastZ = 1e30;
	uint64_t LastRev = 0, LastWipe = 0;
	int LastWorn = -1;
	double CellM = 0.125;

	FTile* Find(int Ti, int Tj) const;
	void Read(FTile& T, const FDigMap& Map, const IGroundSurvey& Survey, bool bSeed, double Fill);
	void Link();
};
} // namespace DeadIronSim
