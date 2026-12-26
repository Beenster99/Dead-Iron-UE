// THE ESTATE'S GROUND as the trucks, the ruts and the weather read it: Data/Maps/Estate, made by
// Tools/map/build_ground.py from Scotland's LiDAR and OpenStreetMap (Docs/Map.md). Plain C++17.
//
// It answers both of the ground's questions:
//   - FEstateGround is the truck sim's ITerrain (Sim/Vehicle/Ground.h): height (the bridges' decks
//     included), softness with the weather, surface, the solid uprights near a point;
//   - FEstateSurvey (below) is the rut patch's IGroundSurvey (Sim/Ground/GroundSurvey.h): the base
//     ground's height exactly as the terrain mesh draws it, no decks. THE CONTRACT: 2 m grid, each
//     cell split from its (+x, -z) corner to its (-x, +z) corner, linear on each triangle.
// Off the field (more than a metre past its edge) the height is NoGround: the truck sim's "nothing here".
//
// Sim frame: metres, x east and z south of the field's middle, y up (metres above Ordnance Datum).
// The whole field is held in memory: 5001 x 5001 points at 4 bytes, about 100 MB.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "Ground/GroundSurvey.h"
#include "Map/WornWays.h"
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

// A bridge's deck (features.json "bridges"): a rectangle `Span` m along `Dir` by `Width` m across,
// rising straight from `Top0` at its -Dir end to `Top1` at its +Dir end (where its ramps meet it).
struct FBridgeDeck
{
	double X = 0, Z = 0, DirX = 0, DirZ = -1, Span = 0, Width = 0, Top0 = 0, Top1 = 0;
	double TopAt(double Px, double Pz) const
	{
		const double A = (Px - X) * DirX + (Pz - Z) * DirZ;
		const double T = Span > 0 ? std::clamp(A / (Span + 1.0) + 0.5, 0.0, 1.0) : 0.5;
		return Top0 + (Top1 - Top0) * T;
	}
	bool Covers(double Px, double Pz) const
	{
		const double Dx = Px - X, Dz = Pz - Z;
		const double A = Dx * DirX + Dz * DirZ, C = -Dx * DirZ + Dz * DirX;
		return A * A <= 0.25 * Span * Span && C * C <= 0.25 * Width * Width;
	}
};

// More solid things the ground hands the trucks, kept by another part of the map (the trees:
// Sim/Foliage's FEstateTrees). ObstaclesNear APPENDS the circles within R of (X, Z) to Out.
class IObstacleSource
{
public:
	virtual ~IObstacleSource() = default;
	virtual void ObstaclesNear(double X, double Z, double R, std::vector<Obstacle>& Out) const = 0;
};

// (Rocks and dead wood) What a wheel climbs at (x, z): FEstateTrees for the Rocks and DeadWood sets.
class IClutterSource
{
public:
	virtual ~IClutterSource() = default;
	virtual bool ClutterTop(double X, double Z, double& Top) const = 0;
};

class FEstateGround final : public ITerrain
{
public:
	// Reads <Dir>/estate_ground.json and <Dir>/Ground/g_<i>_<j>.bin (and <Dir>/obstacles.json if it is there).
	bool Load(const std::string& Dir, std::string* Error = nullptr);
	bool IsLoaded() const { return Nx > 0; }

	// ---- ITerrain ----
	// What a wheel stands on: the survey, or a bridge's deck over it.
	double Height(double X, double Z) const override;
	double Softness(double X, double Z) const override;
	int Surface(double X, double Z) const override;
	// (Snow, Docs/Weather.md) The lying snow by height (ADIWeather sets it every game minute), drifted, a
	// little less under the trees, none on the bridges' decks.
	bool SnowAt(double X, double Z, SnowPatch& Out) const override;
	void PressSnow(double X, double Z, double HalfLen, double HalfWid, double Yaw, double Amount, bool bMud) const override;
	void SetSnow(const FGroundSnow& S) { Snow = S; }
	const FGroundSnow& GetSnow() const { return Snow; }
	void ObstaclesNear(double X, double Z, double R, std::vector<Obstacle>& Out) const override;
	bool ClutterTop(double X, double Z, double& Top) const override;
	// (Ground types, Docs/GroundTypes.md: <Dir>/Types, Tools/map/ground_types.py.) Without them, 1 and 0.
	double GripScale(double X, double Z) const override;
	int GroundType(double X, double Z) const override { return Type.empty() ? -1 : TypeAt(X, Z); }
	double Lumps(double X, double Z, bool* Hard = nullptr) const override;

	// ---- Ground types (environment plan E1, Docs/GroundTypes.md) ----
	// What each type does to a tyre (Types/ground_types.json): added to the dry softness, the share of the
	// rain's softening it takes, its grip, its lumps' height and spacing, and how many of them are stone or stump.
	struct FTypeFeel
	{
		double Soft = 0, Wet = 1, Grip = 1, Bump = 0, Pitch = 1, Hidden = 0;
	};
	static constexpr int MaxTypes = 32;
	FTypeFeel TypeFeel[MaxTypes];
	int TypeCount = 0;
	// The type at every point (empty: the map has no types), as Class.
	std::vector<uint8_t> Type;
	bool HasTypes() const { return !Type.empty(); }
	int TypeAt(double X, double Z) const;
	int TypeAtPoint(int I, int J) const;
	const FTypeFeel& FeelAt(double X, double Z) const;

	// ---- The rest of what the map knows ----
	// The terrain alone, exactly as its mesh draws it (the ground contract).
	double SurveyHeight(double X, double Z) const;
	double Cell() const { return CellSize; }
	// Where the ground has a hole in it (sim metres {MinX, MinZ, MaxX, MaxZ}): the shed's inspection pit
	// (Docs/Shed.md "Painted bays and the pit"). Its drawn ground leaves out every whole cell touching one
	// (make_terrain.py's tiles, a baked map's chunks), and so does the rut patch (FEstateSurvey::Drawn).
	// The trucks' ground is whole: a wheel never drops into it.
	void SetHoles(std::vector<std::array<double, 4>> In) { Holes = std::move(In); }
	const std::vector<std::array<double, 4>>& HoleList() const { return Holes; }
	// Where the ground is made firm (sim metres {MinX, MinZ, MaxX, MaxZ}): a hardstanding bought for the
	// yard (Docs/Upgrades.md). No softness there, in any weather: no ruts, no bogging.
	void SetFirm(std::vector<std::array<double, 4>> In) { Firm = std::move(In); }
	bool InFirm(double X, double Z) const
	{
		for (const std::array<double, 4>& F : Firm)
			if (X >= F[0] && X <= F[2] && Z >= F[1] && Z <= F[3]) return true;
		return false;
	}
	// Whether the ground cell (x, z) lies in touches a hole.
	bool InHole(double X, double Z) const
	{
		if (Holes.empty()) return false;
		const double Cx = X0 + std::floor((X - X0) / CellSize) * CellSize, Cz = Z0 + std::floor((Z - Z0) / CellSize) * CellSize;
		for (const std::array<double, 4>& H : Holes)
			if (Cx <= H[2] && Cx + CellSize >= H[0] && Cz <= H[3] && Cz + CellSize >= H[1]) return true;
		return false;
	}
	// The deck at (x, z), or null.
	const FBridgeDeck* DeckAt(double X, double Z) const;
	std::vector<FBridgeDeck> Decks;
	static constexpr double NoGround = -10001.0;   // (the truck actor's FDITraceGround::NoGround is -10000)
	// The ground's softness as the map was made (no weather), bilinear between the points.
	double DrySoftness(double X, double Z) const;
	// The tracks' and roads' own softness, dry, at (x, z): earth and gravel, firmer and softer in stretches.
	static double WaySoil(double X, double Z);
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

	// Solid uprights (walls, posts) as circles; filed into 8 m squares (Dead Iron's GRID). Load reads
	// every obstacles.json and obstacles_<what>.json in the map's folder.
	void AddObstacle(const Obstacle& O);
	// Another source of obstacles, asked after the ground's own (it must outlive its use here; null to take it away).
	void AddObstacleSource(const IObstacleSource* S) { if (S) ObstacleSources.push_back(S); }
	void RemoveObstacleSource(const IObstacleSource* S) { ObstacleSources.erase(std::remove(ObstacleSources.begin(), ObstacleSources.end(), S), ObstacleSources.end()); }
	void AddClutterSource(const IClutterSource* S) { if (S) ClutterSources.push_back(S); }
	void RemoveClutterSource(const IClutterSource* S) { ClutterSources.erase(std::remove(ClutterSources.begin(), ClutterSources.end(), S), ClutterSources.end()); }

	// The field: points Nx by Nz, from (X0, Z0), CellSize apart.
	int Nx = 0, Nz = 0;
	double X0 = 0, Z0 = 0, CellSize = 2.0;
	std::vector<std::array<double, 4>> Holes;
	std::vector<std::array<double, 4>> Firm;
	double BaseHeight = 0, Quantum = 0.01;
	double SeaLevel = -1000.0;   // no sea: far below
	bool bHasSea = false;

	// The surface each class gives the sim (ESurface), from the json (the builder's table).
	int ClassSurface[ClassCount] = {0};
	bool ClassForest[ClassCount] = {false};

	// The ways as years of traffic wore them (Map/WornWays.h): built by Load from features.json; the dig map
	// reads it (UDIGroundMemorySubsystem::SetWorn), so ruts, trucks and the drawing all see it.
	FWornWays Worn;

	// Raw grids, row by row from the north-west (z outer). Public for the mesh builders and tests.
	std::vector<uint16_t> Heights;
	std::vector<uint8_t> Soft;
	std::vector<uint8_t> Class;

private:
	size_t Index(int I, int J) const;
	FGroundWetness Wet;
	FGroundSnow Snow;
	std::unordered_map<long long, std::vector<Obstacle>> Squares;
	std::vector<const IObstacleSource*> ObstacleSources;
	std::vector<const IClutterSource*> ClutterSources;
};
/** The estate's terrain as the rut patch's survey: FEstateGround::SurveyHeight. The ground must outlive it. */
class FEstateSurvey final : public IGroundSurvey
{
public:
	explicit FEstateSurvey(const FEstateGround& InGround) : Ground(InGround) {}
	double Height(double X, double Z) const override { return Ground.SurveyHeight(X, Z); }
	double Cell() const override { return Ground.Cell(); }
	// The terrain is drawn everywhere (bridges are drawn over it) but the shed pit's hole: the patch draws
	// nothing there, or it would fill the pit to the floor (0.5.0).
	bool Drawn(double X, double Z) const override { return !Ground.InHole(X, Z); }
	// Softness as the trucks feel it (weather included), off the bridges' decks: the ruts' look follows it.
	double Softness(double X, double Z) const override { return Ground.Softness(X, Z); }
	double DrySoftness(double X, double Z) const override { return Ground.DeckAt(X, Z) || Ground.InFirm(X, Z) ? 0.0 : Ground.DrySoftness(X, Z); }

private:
	const FEstateGround& Ground;
};
} // namespace DeadIronSim
