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
//   IBoards   boards laid on the ground for the wheels to stand on: the recovery kit's planks (Dead
//             Iron src/sim/kit.ts plankLines/plankTop, read in vehicle.ts underWheel). Optional.
//
// Frame: Dead Iron's, metres, +Y up, x and z across the ground.
#pragma once

#include <vector>

#include "VecMath.h"
#include "SnowGround.h"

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
	// (Snow, Docs/Weather.md) What snow lies at (x, z): whether any, and its depth, slush, ice and the
	// difficulty's severity. A ground with no weather has none.
	virtual bool SnowAt(double X, double Z, SnowPatch& Out) const { (void)X, (void)Z, (void)Out; return false; }
	// (Snow, Docs/Weather.md "Lying snow") A wheel or a boot pressing the snow at (x, z): an oriented box, half its
	// length along Yaw (radians from +x toward +z) and half its width, Amount 0..1 of the depth pressed out;
	// bMud: a print in wet mud instead. The marks are the ground's to keep (SnowField.h); none by default.
	virtual void PressSnow(double X, double Z, double HalfLen, double HalfWid, double Yaw, double Amount, bool bMud) const
	{
		(void)X, (void)Z, (void)HalfLen, (void)HalfWid, (void)Yaw, (void)Amount, (void)bMud;
	}
	// (Ground types, Docs/GroundTypes.md) How well a tyre grips this kind of ground, times its own grip: wet pasture
	// and bracken greasy, heather and rock grippy. 1 where the ground has no types (Dead Iron's own).
	virtual double GripScale(double X, double Z) const { (void)X, (void)Z; return 1.0; }
	// (Ground types, Docs/GroundTypes.md) Which type of ground (x, z) is (0 made, 1 pasture .. 16 rocky path), or -1
	// where the ground has no types. A motorbike's knobbly tyres read it (Data/Bikes/dirt.json); the trucks don't.
	virtual int GroundType(double X, double Z) const { (void)X, (void)Z; return -1; }
	// (Ground types) The lumps a wheel rides over at (x, z), m above the ground: tussocks, stones hidden in heather,
	// stumps on the clear-fell, plantation furrows. Only the wheels feel them (they are what the plants and stones
	// drawn there are). `Hard` says whether the lump there is stone or stump (it does not give). 0 by default.
	virtual double Lumps(double X, double Z, bool* Hard = nullptr) const { (void)X, (void)Z; if (Hard) *Hard = false; return 0.0; }
	// (Rocks and dead wood, Docs/RocksAndDeadWood.md) The top (m above datum) of the fixed, hard things lying at
	// (x, z) that a wheel climbs: the map's rocks, stumps and logs (map data: the same for every co-op player).
	// False where there are none. Unlike Lumps these are drawn where they are felt, and never give.
	virtual bool ClutterTop(double X, double Z, double& Top) const { (void)X, (void)Z, (void)Top; return false; }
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
	// (Vehicle upgrades, V5) A dozer blade's pass: the ground within Radius m of (x, z) back to the survey's
	// (ruts filled, berms cut). Whether anything changed; a ground that remembers nothing does nothing.
	virtual bool Level(double X, double Z, double Radius) { (void)X, (void)Z, (void)Radius; return false; }
	// (Worked ground, Docs/Ground.md) How churned the ground at (x, z) is by wheels going over it, 0..1.
	// The sim softens the ground by it. A ground that remembers nothing is never worked.
	virtual double Worked(double X, double Z) const { (void)X, (void)Z; return 0; }
	// A wheel working the ground at (x, z) by `Amount` (added to Worked, which stops at 1).
	virtual void Work(double X, double Z, double Amount) { (void)X, (void)Z, (void)Amount; }
	// (Deep mud, Docs/Ground.md "Deep mud") Whether the ground keeps deep mud: wheels sink further in bog, the
	// mud they plough out is kept beside and ahead of them, and it slumps. Off: Dead Iron's ground exactly.
	virtual bool Deep() const { return false; }
	// A tyre ploughing the ground at (x, z) to `Depth` m along unit heading (Fx, Fz); footprint HalfWid across,
	// HalfLen along; Wet 0..1 (wet mud is pushed aside, dry is pressed firm). A ground without deep mud presses.
	virtual void Plough(double X, double Z, double Depth, double Fx, double Fz, double HalfWid, double HalfLen, double Wet)
	{
		(void)Fx, (void)Fz, (void)HalfWid, (void)HalfLen, (void)Wet;
		Press(X, Z, Depth);
	}
};

class IBoards
{
public:
	virtual ~IBoards() = default;
	// Whether a board lies over (x, z) with its top higher than `Floor` (the ground less the wheel's
	// sinkage). If so: the highest such board's top there, how far the ground is below its underside
	// (a span), and which board it is. (Dead Iron underWheel: the boards in turn, each taken only if
	// higher than the best so far.)
	virtual bool Above(double X, double Z, double Floor, double& Top, double& Gap, int& Which) const = 0;
	// A wheel standing on board `Which` this step, with this load (N), over this gap (m): Dead Iron
	// keeps the most any one wheel put on it this tick, and whether that wheel was over a span.
	virtual void Bear(int Which, double Load, double Gap) = 0;
	// What a board's top is to a tyre: its softness and its grip (Dead Iron CONFIG.kit.plank soft, mu).
	virtual double TopSoftness() const = 0;
	virtual double TopGrip() const = 0;
};
} // namespace DeadIronSim
