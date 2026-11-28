// What the truck sim asks of the world under her: two small interfaces, so the sim has no idea
// whether it is being run on a test grid (SimTest), Dead Iron's proving ground, or Unreal's
// landscape read by line traces (the truck actor's own ITerrain).
//
//   ITerrain  the surveyed ground: its height and slope, its softness (0 hard .. 1 bog), what it is
//             made of, and the solid uprights (posts, trees) near a point. Dead Iron's
//             src/sim/terrain.ts and weather.ts groundSoftness.
//   IDig      what the ground remembers of the wheels: Dead Iron's dig map (src/sim/dig.ts), ported
//             by the Ground thread as DeadIronSim::DigMap (Source/DeadIron/Sim/Ground/). Optional:
//             the sim runs without one (no ruts), exactly as Dead Iron's stepTruck with dig null.
//
// Frame: Dead Iron's, metres, +Y up, x and z across the ground.
#pragma once

#include <vector>

#include "VecMath.h"

namespace DeadIronSim
{
// What a point of ground is made of (Dead Iron surfaceAt): 0 grass, 1 gravel, 2 tarmac/concrete, 3 a track's bare earth.
enum ESurface : int
{
	SurfaceGrass = 0,
	SurfaceGravel = 1,
	SurfaceHard = 2,
	SurfaceEarth = 3,
};

// A solid upright (post, tree trunk, wall post, another truck's body): a circle on the ground.
struct Obstacle
{
	double X = 0, Z = 0, R = 0;
};

class ITerrain
{
public:
	virtual ~ITerrain() = default;
	// The ground's height at (x, z), m (Dead Iron groundHeight).
	virtual double Height(double X, double Z) const = 0;
	// The ground's unit normal at (x, z). The default is Dead Iron's: central differences of Height 0.4 m either side.
	virtual V3 Normal(double X, double Z) const
	{
		const double e = 0.4;
		const double dx = (Height(X + e, Z) - Height(X - e, Z)) / (2 * e);
		const double dz = (Height(X, Z + e) - Height(X, Z - e)) / (2 * e);
		const double l = Len3(dx, 1, dz);
		return {-dx / l, 1 / l, -dz / l};
	}
	// How soft the ground is at (x, z) now, weather included: 0 hard, 1 bog (Dead Iron groundSoftness).
	virtual double Softness(double X, double Z) const = 0;
	// What it is made of (ESurface).
	virtual int Surface(double X, double Z) const = 0;
	// The solid uprights within about R of (x, z), appended to Out (which is cleared first). Order matters
	// only to the last bit of the sums; Dead Iron's is by 8 m grid square, south to north, west to east.
	virtual void ObstaclesNear(double X, double Z, double R, std::vector<Obstacle>& Out) const { (void)X, (void)Z, (void)R, Out.clear(); }
};

class IDig
{
public:
	virtual ~IDig() = default;
	// How far the ground has been pressed below the survey at (x, z), m (Dead Iron dig.depthAt): what a wheel reads ahead of itself.
	virtual double DepthAt(double X, double Z) const = 0;
	// The ground's height change at (x, z): mud pushed up beside a rut less the depth pressed (dig.heightAt): what her body meets.
	virtual double HeightAt(double X, double Z) const = 0;
	// A wheel pressing the ground `Depth` m down at (x, z) (dig.press).
	virtual void Press(double X, double Z, double Depth) = 0;
};
} // namespace DeadIronSim
