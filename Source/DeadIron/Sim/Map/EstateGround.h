// THE ESTATE'S GROUND as the trucks, the ruts and the weather read it: Data/Maps/Estate, made by
// Tools/map/build_ground.py from Scotland's LiDAR and OpenStreetMap (Docs/Map.md). Plain C++17.
//
// One object answers both of the ground's questions:
//   - the truck sim's ITerrain (Sim/Vehicle/Ground.h): height, softness with the weather, surface,
//     the solid uprights (winch trees, posts, bridge parapets) near a point;
//   - the rut patch's IGroundSurvey (Sim/Ground/GroundSurvey.h): the base ground's height exactly as
//     the terrain mesh draws it. THE CONTRACT: 2 m grid, each cell split from its (+x, -z) corner to
//     its (-x, +z) corner, linear on each triangle. Height() here is that, and nothing else.
//
// Sim frame: metres, x east and z south of the field's middle, y up (metres above Ordnance Datum).
// The whole field is held in memory: 5001 x 5001 points at 4 bytes, about 100 MB.
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "Ground/GroundSurvey.h"
#include "Vehicle/Ground.h"

namespace DeadIronSim
{
// The ground's classes (Data/Maps/Estate/estate_ground.json "classes"; the builder's CLASSES).
enum EGroundClass : uint8_t
{
	ClassGrass = 0,
	ClassMoor = 1,
	ClassPeat = 2,
	ClassForest = 3,
	ClassWood = 4,
	ClassTrack = 5,
	ClassRoad = 6,
	ClassYard = 7,
	ClassRock = 8,
	ClassBed = 9,
	ClassShore = 10,
	ClassSeabed = 11,
	ClassRush = 12,
	ClassMud = 13,
	ClassBridge = 14,
	ClassRuin = 15,
	ClassCount = 16,
};

// How wet the ground is (Dead Iron's weather.ts): open ground's and the forest floor's wetness,
// `Normal` being the ground as the map was made. Wetter softens it, drier firms it.
struct FGroundWetness
{
	double Open = 0.35;
	double Forest = 0.35;
};

class FEstateGround final : public ITerrain, public IGroundSurvey
{
public:
	// Reads <Dir>/estate_ground.json and <Dir>/Ground/g_<i>_<j>.bin (and <Dir>/obstacles.json if it is there).
	bool Load(const std::string& Dir, std::string* Error = nullptr);
	bool IsLoaded() const { return Nx > 0; }

	// ---- IGroundSurvey and ITerrain ----
	double Height(double X, double Z) const override;
	double Cell() const override { return CellSize; }
	double Softness(double X, double Z) const override;
	int Surface(double X, double Z) const override;
	void ObstaclesNear(double X, double Z, double R, std::vector<Obstacle>& Out) const override;

	// ---- The rest of what the map knows ----
	// The ground's softness as the map was made (no weather), bilinear between the points.
	double DrySoftness(double X, double Z) const;
	// The class at the nearest point.
	EGroundClass ClassAt(double X, double Z) const;
	// Whether the nearest point is under trees (forest or wood).
	bool IsForest(double X, double Z) const;
	// The height at grid point (I, J), clamped to the field.
	double At(int I, int J) const;
	EGroundClass ClassAtPoint(int I, int J) const;

	// The weather's hold on the ground (Dead Iron weather.ts wetSoftness, CONFIG.weather.soften).
	void SetWetness(const FGroundWetness& W) { Wet = W; }
	const FGroundWetness& Wetness() const { return Wet; }
	static double WetSoftness(double S0, double Wet, int Surface);
	static constexpr double NormalWet = 0.35;

	// Solid uprights (winch trees, posts) as circles; filed into 8 m squares (Dead Iron's GRID).
	void AddObstacle(const Obstacle& O);

	// The field: points Nx by Nz, from (X0, Z0), CellSize apart.
	int Nx = 0, Nz = 0;
	double X0 = 0, Z0 = 0, CellSize = 2.0;
	double BaseHeight = 0, Quantum = 0.01;
	double SeaLevel = -1000.0;   // no sea: far below
	bool bHasSea = false;

	// The surface each class gives the sim (ESurface), from the json (the builder's table).
	int ClassSurface[ClassCount] = {0};
	bool ClassForest[ClassCount] = {false};

	// Raw grids, row by row from the north-west (z outer). Public for the mesh builders and tests.
	std::vector<uint16_t> Heights;
	std::vector<uint8_t> Soft;
	std::vector<uint8_t> Class;

private:
	size_t Index(int I, int J) const;
	FGroundWetness Wet;
	std::unordered_map<long long, std::vector<Obstacle>> Squares;
};
} // namespace DeadIronSim
