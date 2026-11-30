// Drips (Docs/Leaks.md), plain C++17: how fast each fluid leaves a truck (read off the truck sim, the
// very rates her levels fall by) and the drops that fall from her: a bead swells where it leaks, lets go
// and falls to the ground; faster leaks drip faster, and past MaxDrops a second the drops come bigger
// (a run). The host lands what falls as puddles (Sim/Leak/Puddles.h); every machine draws the drops.
#pragma once

#include <cstdint>
#include <vector>

#include "Leak/Puddles.h"

namespace DeadIronSim
{
struct VehicleSpec;
struct TruckState;
} // namespace DeadIronSim

namespace DeadIronLeak
{
// Litres a second leaving her, by fluid.
struct LeakRates
{
	double Of[FluidCount] = {0, 0, 0, 0};
	double operator[](EFluid F) const { return Of[int(F)]; }
	bool Any() const { return Of[0] > 0 || Of[1] > 0 || Of[2] > 0 || Of[3] > 0; }
};

// Her leaks now, from the truck sim (Sim/Vehicle OilLeakShare, CoolantLeakShare: the rates her levels
// fall by) and her fuel filter's drain tap (open: the bowl's water runs out first, then fuel). SumpLitres
// and RadiatorLitres are her sump's and radiator's full litres (Sim/Fix ToolSpec).
LeakRates RatesOf(const DeadIronSim::VehicleSpec& K, const DeadIronSim::TruckState& T, double SumpLitres, double RadiatorLitres, double BowlLitres);

// Drops a second at this many litres a second (no more than MaxDrops), and how big each is across
// (times a drop's own: 1 at a drip, more in a run).
double DropsPerSecond(const LeakSpec& S, EFluid F, double Rate);
double DropScale(const LeakSpec& S, EFluid F, double Rate);

// A drop's size across (m) at scale 1: a sphere of DropMl.
double DropDiameter(const LeakSpec& S, EFluid F);

struct Drop
{
	double X = 0, Y = 0, Z = 0;
	double Vx = 0, Vy = 0, Vz = 0;
	double Scale = 1;
};

// One place she leaks from: its bead and its falling drops (metres, Z up).
class DripSource
{
public:
	// The most drops in the air from one place.
	static constexpr int MostFalling = 12;

	// Time passes: the bead at From swells at this rate, lets go, and its drops fall (with her Velocity
	// as they leave her) until they reach GroundZ. Rate 0: the bead dries back and nothing falls.
	void Step(const LeakSpec& S, EFluid F, double Rate, double FromX, double FromY, double FromZ, double Vx, double Vy, double GroundZ, double Dt);
	// The bead hanging where it leaks, 0..1 of a drop.
	double Bead() const { return BeadNow; }
	double BeadScale() const { return Scale; }
	const std::vector<Drop>& Falling() const { return Drops; }
	// Drops that reached the ground in all.
	uint32_t Landed() const { return LandedCount; }
	uint32_t Released() const { return ReleasedCount; }

private:
	double BeadNow = 0, Scale = 1;
	std::vector<Drop> Drops;
	uint32_t LandedCount = 0, ReleasedCount = 0;
};
} // namespace DeadIronLeak
