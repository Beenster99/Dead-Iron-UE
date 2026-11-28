// The ground as the truck sim reads it in Unreal: the sim's ITerrain answered by line traces down onto
// the level (landscape, static meshes), instead of Dead Iron's heights grid.
//
// What counts as ground: anything of object type WorldStatic that blocks a trace (landscape, roads,
// ramps, the yard's slabs), except a component tagged "DINotGround" (the Ground thread's rut mesh is
// drawn ground: the sim adds the dig map's ruts itself, so it must not read them twice). Trucks,
// players and anything else that moves are not WorldStatic, so a wheel never stands on them.
//
// What the ground is made of, from tags on the hit component or its actor (else the defaults):
//   "DISoft=0.6"      its softness, 0 hard .. 1 bog (Dead Iron groundSoftness)
//   "DISurface=Hard"  Grass, Gravel, Hard (tarmac, concrete) or Earth (Dead Iron surfaceAt)
//
// Heights are traced on a 12.5 cm lattice (the dig map's) and read between its points, so a wheel's
// several reads a step share a few traces; the lattice is kept until it grows large or the world is
// changed (Invalidate). Host only: the sim is stepped nowhere else.
#pragma once

#include "CoreMinimal.h"
#include "Engine/World.h"
#include "Sim/Vehicle/Ground.h"

class FDITraceGround : public DeadIronSim::ITerrain
{
public:
	void SetWorld(UWorld* InWorld) { World = InWorld; Invalidate(); }
	// Traces start this far above, and end this far below, the height of the truck being stepped (m).
	void SetAround(double SimY) { AroundY = SimY; }
	// Forget the lattice: call when something that is ground moves or appears.
	void Invalidate() const { Cells.Reset(); }

	double DefaultSoftness = 0.1;
	int DefaultSurface = DeadIronSim::SurfaceGrass;

	virtual double Height(double X, double Z) const override;
	virtual double Softness(double X, double Z) const override;
	virtual int Surface(double X, double Z) const override;
	// (Posts and trees as the sim's circles are not read from the level yet: other trucks are passed to the step as posts.)

	static constexpr double Cell = 0.125;
	// Below this, nothing was hit: she falls (a hole in the level, or off its edge).
	static constexpr double NoGround = -10000.0;

private:
	struct FPoint
	{
		float H = 0;
		float Soft = 0;
		uint8 Surface = 0;
	};
	const FPoint& At(int32 I, int32 J) const;
	FPoint Trace(double X, double Z) const;

	TWeakObjectPtr<UWorld> World;
	double AroundY = 0;
	mutable TMap<uint64, FPoint> Cells;
};
