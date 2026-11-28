// A place as Dead Iron keeps one (src/world/region.ts read by src/sim/terrain.ts): heights on a
// square grid, each cell split on the diagonal from its (+x, -z) corner to its (-x, +z) corner;
// softness on a finer grid, blended; what the ground is made of at the nearest softness point; and
// the solid uprights in 8 m squares. The tests drive on Dead Iron's proving ground in this form
// (SimTest/Vehicle/data/proving.*), and a level can use it as a stand-in for line traces.
#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "Ground.h"

namespace DeadIronSim
{
class GridTerrain : public ITerrain
{
public:
	double SizeX = 0, SizeZ = 0, Cell = 1, SoftCell = 1;
	int Nx = 0, Nz = 0, SoftNx = 0, SoftNz = 0;
	std::vector<float> Heights;          // Nz rows of Nx, from (-SizeX/2, -SizeZ/2)
	std::vector<unsigned char> Soft;     // SoftNz rows of SoftNx, 0..255
	std::vector<unsigned char> Surf;     // ESurface, same grid as Soft
	std::vector<Obstacle> Obstacles;

	// Reads <Base>.json (sizes and obstacles) and <Base>.bin (heights as float32, softness, surface).
	bool Load(const std::string& Base, std::string* Error = nullptr);
	// After filling the arrays by hand: files the obstacles into their squares.
	void Index();

	double Height(double X, double Z) const override;
	double Softness(double X, double Z) const override;
	int Surface(double X, double Z) const override;
	void ObstaclesNear(double X, double Z, double R, std::vector<Obstacle>& Out) const override;

private:
	std::unordered_map<long long, std::vector<Obstacle>> Squares;
};
} // namespace DeadIronSim
