// THE ESTATE'S TREES as the game knows them: Data/Maps/Estate/Trees (Tools/map/make_trees.py, Docs/Foliage.md).
// Plain C++17, no Unreal types: the trucks' trunks and the winch's anchors (FEstateGround's
// IObstacleSource), the tests, and the Unreal actor that draws them (Map/DIFoliage) all read this.
//
// About two million trees, in 1 km chunks t_<i>_<j>.bin (DIT1, 10 bytes a tree), and trees.json for
// the models (their size, trunk). Sim frame: metres, x east and z south of the field's middle, y up.
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "Map/EstateGround.h"

namespace DeadIronSim
{
// One model (trees.json "models"): a tree's model byte indexes these.
struct FTreeModel
{
	std::string Name;      // SM_Tree_<species>_<n>: the near mesh; SM_TreeFar_<species>_<n> its far one
	std::string Species;
	double Height = 10.0;  // m, at scale 1
	double Radius = 3.0;   // the crown's, m
	double Trunk = 0.2;    // the trunk's radius at its foot, m
	bool bConifer = false;
	bool bEvergreen = false;
	// (Rocks and dead wood, Docs/RocksAndDeadWood.md: rocks.json / deadwood.json "shape") How it lies and what a
	// wheel meets: Upright (a tree: its trunk); Dome (a rock: Low its mesh's lowest point, Height its span);
	// Stump (stands, cut flat, Trunk the top's radius); Log (lies along its yaw, Length long, Trunk its radius);
	// Windblow (a log whose root plate, Plate in radius, stands at its -x end, the trunk lifted toward it).
	enum class EShape : uint8_t { Upright, Dome, Stump, Log, Windblow };
	EShape Shape = EShape::Upright;
	double Low = 0.0;
	double Length = 0.0;
	double Plate = 0.0;
};

struct FTree
{
	float X = 0, Y = 0, Z = 0;   // the foot (sunk a little below the ground), sim metres
	uint8_t Model = 0;
	uint8_t Yaw = 0;             // x 360/256 degrees about up
	uint8_t Scale = 128;         // x 1/128
	uint8_t Flags = 0;           // bit 0: solid (an obstacle and an anchor); bit 1: a wheel climbs it (rocks, dead wood); bit 2: the forest's own windblow (Docs/Forest.md)
	double YawDegrees() const { return Yaw * (360.0 / 256.0); }
	double ScaleFactor() const { return Scale / 128.0; }
	bool IsSolid() const { return (Flags & 1) != 0; }
	bool IsRide() const { return (Flags & 2) != 0; }
};

class FEstateTrees final : public IObstacleSource, public IClutterSource
{
public:
	// Reads <Dir>/trees.json and every <Dir>/t_<i>_<j>.bin (Dir is Data/Maps/Estate/Trees).
	bool Load(const std::string& Dir, std::string* Error = nullptr);
	bool IsLoaded() const { return !Models.empty(); }

	std::vector<FTreeModel> Models;
	// Every tree, chunk by chunk (Chunk(i, j) gives the range), each chunk sorted by model.
	std::vector<FTree> Trees;
	int ChunksX = 0, ChunksZ = 0;
	double ChunkSize = 1000.0;
	double X0 = -5000.0, Z0 = -5000.0;
	struct FRange { size_t Begin = 0, End = 0; };
	FRange Chunk(int I, int J) const;
	// The chunk (i, j) a point is in (clamped to the field).
	void ChunkOf(double X, double Z, int& I, int& J) const;

	// A tree's trunk radius (m) and height (m).
	double TrunkRadius(const FTree& T) const;
	double TreeHeight(const FTree& T) const;

	// ---- IObstacleSource: the solid trunks within about R of (x, z), APPENDED to Out ----
	void ObstaclesNear(double X, double Z, double R, std::vector<Obstacle>& Out) const override;

	// The solid trees within R of (x, z) (indices into Trees): the winch's anchors.
	void AnchorsNear(double X, double Z, double R, std::vector<size_t>& Out) const;
	// The nearest solid tree within R, or -1.
	long long NearestAnchor(double X, double Z, double R) const;

	size_t NumSolid() const { return NumSolidTrees; }

	// ---- IClutterSource (rocks and dead wood): the highest top of what a wheel climbs at (x, z) ----
	bool ClutterTop(double X, double Z, double& Top) const override;
	size_t NumRide() const { return NumRideItems; }
	// The top of one piece at (x, z) (its shape's profile), or false off it.
	bool TopOf(const FTree& T, double X, double Z, double& Top) const;
	// A lying piece's long axis (unit, sim x and z) and half its length; a windblow's root plate's middle.
	void Axis(const FTree& T, double& Dx, double& Dz, double& Half) const;
	void PlateAt(const FTree& T, double& Px, double& Pz, double& R) const;

private:
	std::vector<FRange> Chunks;
	// The solid trees by 8 m square (Dead Iron's GRID), as indices into Trees.
	std::unordered_map<long long, std::vector<uint32_t>> Squares;
	size_t NumSolidTrees = 0;
	// (Rocks and dead wood) The pieces a wheel climbs, by 2 m square (a lying one in every square it crosses).
	std::unordered_map<long long, std::vector<uint32_t>> RideSquares;
	size_t NumRideItems = 0;
};
} // namespace DeadIronSim
