// THE WATER CONTRACT (water stage W0, Docs/Water.md): the one question everything that wades, floats,
// splashes or ripples asks of the world. Plain C++17, no Unreal types.
//
//   IWater::At(x, z, out)   is there water at (x, z), and if so: its surface's height, how deep it stands
//                           over the ground, and which way and how fast it runs. Asked many times a step
//                           (every wheel, the body, each player's legs, the ripples' banks), so it never
//                           allocates. Any flood is already folded in: the sim stays weather-blind.
//
// Frame: the sim's (Dead Iron's): metres, x east, z SOUTH, y up (metres above Ordnance Datum).
// Unreal = (100 x, 100 z, 100 y) cm.
//
// Readers: the truck sim's wading (Sim/Vehicle, "Make trucks feel the water"), the reactive surface and
// spray (Source/DeadIron/Water), wet lines and washing ("Add wetness, washing and floods").
// The estate's water is FEstateWater (EstateWater.h).
#pragma once

namespace DeadIronSim
{
// What the water is at a point (Dead Iron src/sim/water.ts WaterHere).
struct WaterHere
{
	double Surface = 0;               // the surface's height, m
	double Depth = 0;                 // surface minus the ground under it, m (>= 0)
	double CurrentX = 0, CurrentZ = 0;   // m/s, east and south
};

class IWater
{
public:
	virtual ~IWater() = default;
	// The water at (X, Z): fills Out and returns true, or returns false where there is none (Out untouched).
	virtual bool At(double X, double Z, WaterHere& Out) const = 0;
};
} // namespace DeadIronSim
