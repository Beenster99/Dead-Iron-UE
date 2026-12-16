// MUD THAT GATHERS AS LUMPS: in a truck's wheel arches and packed in her tyres' treads. Plain C++17, no Unreal
// headers (Docs/Mud.md, "Mud that gathers").
//
// The person (15 Dec 2026): "loading up the tyre treads with mud and also a build up of mud on the inside of the
// wheel arches. These are not marks painted on they are physical objects of mud which gather." So the game draws
// them as lumps of mud (the flung mud's own glob meshes, ADIFlungMud's), not as colour on her coat:
//
//  - FMudClumps: the lumps in her arches. Each bit of a wheel's mud that strikes the inside of its arch (a face
//    looking down, or back toward the wheel, within 1.8 of its radii of its hub: NS_DIMudFling tells the game
//    where and which way the face looks) sticks there: on a lump already close by it adds its own mud to it (the
//    lump grows, by volume), else it starts a new one. So the arch fills from where the tread throws most, lumps
//    growing and joining over time. Washed by height as her coat's bands are (a ford takes those it reaches), by
//    the pressure washer where its jet strikes; the smallest go first past the most a wheel keeps.
//
//  - MudTreadPack: the lumps packed in a tread's grooves, from how full its grooves are (FMudFling's Packed load):
//    each of a tread's slots (round it and across it) holds a lump once the grooves are fuller than its own
//    threshold, a bigger lump the fuller they are. Patchy, never painted on; thrown out again as the load falls.
//
// Units: cm. A lump's place is kept in her own frame (whatever frame the game hands in: only lengths are used).
#pragma once

#include "Vehicle/VecMath.h"

#include <cstdint>
#include <vector>

namespace DeadIronSim
{
struct FMudClumpsConfig
{
	int MostAWheel = 260;        // lumps in any one wheel's arch (past it, the smallest goes)
	double JoinCm = 5.0;         // a strike this close to a lump's skin (+ the lump's own radius) adds to it
	double LeastCm = 3.0;        // a new lump at least this across
	double MostCm = 30.0;        // a lump grows no bigger than this across (16 Dec: 16 cm, a bog left her arches looking barely mudded)
	double Stick = 0.8;          // the share of a strike's own mud that stays (the rest falls back off)
	double Carried = 120.0;       // the globs one told strike stands for (the fling tells only a sample of its hits; Si-Beast
	                             // round 20: one glob's own mud a strike, no lump grew past 3 cm in a bog drive; 16 Dec, the person: a bog makes
	                             // the arches, flaps and treads "VERY muddy": 30 was too few; round 31 at 60 and 6 cm, no arch lump grew past 11 cm)
	double GoneCm = 1.0;         // washed smaller than this across, it's gone
};

/** One lump of mud stuck in an arch. */
struct FMudClump
{
	int Id = 0;
	uint64_t Truck = 0;
	int Wheel = 0;               // which of her wheels' arch (1 on)
	V3 At;                       // where it sits (cm, her frame)
	V3 Normal{0, 0, -1};         // the face it sits on, looking out at the wheel
	double SizeCm = 2;           // across
	double HeightM = 0;          // how high up her (m above her ground line), for her washing bands
	double Seed = 0;             // 0..1: its shape and turn
	bool bDirty = true;
};

class FMudClumps
{
public:
	explicit FMudClumps(const FMudClumpsConfig& InConfig = FMudClumpsConfig());

	/**
	 * A bit of a wheel's mud struck the inside of its arch: At, Normal in her frame (cm), its size across (cm).
	 * Added to a lump close by, or a new lump. Returns that lump's Id.
	 */
	int Add(uint64_t Truck, int Wheel, const V3& At, const V3& Normal, double SizeCm, double HeightM);
	/** Her lumps from LoM to HiM up her keep Keep of their mud (by volume): a ford, a wash. */
	void WashTruck(uint64_t Truck, double LoM, double HiM, double Keep);
	/** Her lumps within RadiusCm of At (her frame) keep Keep of their mud: the pressure washer's jet. */
	void WashNear(uint64_t Truck, const V3& At, double RadiusCm, double Keep);
	/** All of hers gone (her sent away, a new game). */
	void Forget(uint64_t Truck);

	const std::vector<FMudClump>& Clumps() const { return Kept; }
	std::vector<int> TakeDirty();
	std::vector<int> TakeRemoved();
	const FMudClump* Find(int Id) const;
	int Added() const { return AddedCount; }
	int Grown() const { return GrownCount; }

private:
	void Shrink(FMudClump& K, double Keep);
	void DropAt(size_t I);

	FMudClumpsConfig Cfg;
	std::vector<FMudClump> Kept;
	std::vector<int> Removed;
	int NextId = 1;
	int AddedCount = 0, GrownCount = 0;
	uint32_t SeedState = 0x2545F491u;
};

/**
 * The lumps packed in a tread's grooves: slot I of a tread's Slots (round it, then across it) holds a lump this big
 * (a share of its slot's full size, 0 none) when its grooves are Packed full (0..1). Patchy (each slot its own
 * threshold), filling from about a fifth full; a full tread is lumps all round with a few gaps.
 */
double MudTreadPack(int I, double Packed);
} // namespace DeadIronSim
