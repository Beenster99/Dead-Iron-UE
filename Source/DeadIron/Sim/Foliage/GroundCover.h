// THE ESTATE'S GROUND PLANTS: what grows where (Data/Maps/Estate/Foliage, Tools/map/make_foliage.py,
// Docs/Foliage.md), and the plants themselves, scattered on demand for any square of the field. Plain C++17.
//
// The map stores no plant: for each point of the 2 m grid it stores a plant community (pasture, purple
// moor grass, heath, bog, rushes, bracken, forest floor, felled ground, ...) and a density. The game
// asks for the plants of one square at a time near the camera (Map/DIFoliageCover); each LAYER (mats,
// clumps, rushes, heather, ferns, ...) is a hexagonal lattice over the whole field, `Spacing` m apart,
// jittered by a hash of its lattice point, kept by the community's share for the layer and given a
// species by its weights, all from stable hashes. So a square scattered twice, on any machine, gives
// the same plants, and squares meet without seams. Frame: sim metres, x east, z south, y up.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct FCoverLayer
{
	std::string Name;
	double Spacing = 1.0;   // m between lattice points
	double Reach = 50.0;    // m from the camera the game scatters it out to
	double MinDraw = 0.0;   // m: nearer than this the game doesn't draw it (the far mats)
};

struct FCoverSpecies
{
	std::string Name;       // the mesh's name
	std::string Mesh;       // its glb, from the project (Data/...)
	double Cull = 50.0;     // m
	double CullSpread = 1.0;
	bool bShadow = false;
	double ScaleLo = 0.8, ScaleHi = 1.2;
	double Sink = 0.03;     // m below the ground
	bool bAlign = false;    // lies tilted to the slope
	double GroundBlend = 1.0;
};

struct FCoverCommunity
{
	std::string Name;
	// Per layer: the share of lattice points kept (0 = the layer grows nothing here) and the species
	// as (index, cumulative weight 0..1).
	std::vector<float> Share;
	std::vector<std::vector<std::pair<uint16_t, float>>> Pick;
};

struct FPlant
{
	uint16_t Species = 0;
	uint16_t Layer = 0;
	float X = 0, Y = 0, Z = 0;   // the base, sim metres
	float Yaw = 0;               // degrees about up
	float Scale = 1;
	float Nx = 0, Nz = 0;        // the ground's normal (x, z; y follows) for a plant laid to the slope, else 0
	float Band = 0;              // 0..1, stable: which of a species' distance bands draws it (CullSpread)
};

class FGroundCover
{
public:
	// Reads <Dir>/foliage.json and every <Dir>/c_<i>_<j>.bin (Dir is Data/Maps/Estate/Foliage); the field's
	// frame from <Dir>/../estate_ground.json.
	bool Load(const std::string& Dir, std::string* Error = nullptr);
	bool IsLoaded() const { return Nx > 0; }

	std::vector<FCoverLayer> Layers;
	std::vector<FCoverSpecies> Species;
	std::vector<FCoverCommunity> Communities;

	// The community and density (0..1) at the nearest grid point; community 0 (none) off the field.
	int CommunityAt(double X, double Z) const;
	double DensityAt(double X, double Z) const;

	// The ground's height (m) at (x, z): the terrain as drawn (FEstateGround::SurveyHeight).
	using FHeightFn = std::function<double(double X, double Z)>;
	// Every plant of `Layer` whose lattice point lies in the square [X0, X0 + Size) x [Z0, Z0 + Size),
	// appended to Out. Density (0..1) keeps that share (a stable subset: lowering it only takes plants away).
	// With no Height function the plants are left unsettled (Y 0): Settle them later (the game scatters
	// on worker threads and settles on the game thread, where the ground lives).
	void Scatter(int Layer, double SqX0, double SqZ0, double Size, const FHeightFn& Height, double Density,
	             std::vector<FPlant>& Out) const;
	// Stands the plant on the ground: its foot's height (sunk by its species' Sink, more on a slope if
	// upright) and, for a plant laid to the slope, the ground's normal.
	void Settle(FPlant& P, const FHeightFn& Height) const;
	// Every layer's plants in the square.
	void ScatterAll(double SqX0, double SqZ0, double Size, const FHeightFn& Height, double Density, std::vector<FPlant>& Out) const;

	// The field: points Nx by Nz from (X0, Z0), Cell apart.
	int Nx = 0, Nz = 0;
	double X0 = -5000.0, Z0 = -5000.0, Cell = 2.0;

	// A stable 0..1 from integers (exposed for the tests and the actor).
	static double Hash01(uint32_t A, uint32_t B, uint32_t C);

private:
	// Per grid point: the community (index into Communities) and the density (0..255).
	std::vector<uint8_t> Com;
	std::vector<uint8_t> Dens;
	size_t Index(int I, int J) const;
};
} // namespace DeadIronSim
