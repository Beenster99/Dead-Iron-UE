// One plume of smoke or steam (Docs/Exhaust.md), plain C++17: the puffs leaving a stack (or a boiling
// radiator) with her exhaust's push, rising while they are hot, spreading, drifting on the wind, stirred
// by a little turbulence and thinning away. The game draws the puffs (lit, soft, one instanced mesh) and
// gathers the older ones into a few volumes of fog (Gather) that the engine's volumetric fog lights and
// shadows, so the plume has real body when you stand in it or the sun shines through it.
//
// World frame here: metres, +Z up (the caller converts from Unreal's centimetres). Deterministic for a
// seed, so the tests can check it.
#pragma once

#include <cstdint>
#include <vector>

#include "Exhaust/Exhaust.h"

namespace DeadIronExhaust
{
struct P3
{
	double X = 0, Y = 0, Z = 0;
	P3() = default;
	P3(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
	P3 operator+(const P3& O) const { return {X + O.X, Y + O.Y, Z + O.Z}; }
	P3 operator-(const P3& O) const { return {X - O.X, Y - O.Y, Z - O.Z}; }
	P3 operator*(double S) const { return {X * S, Y * S, Z * S}; }
};

struct Puff
{
	P3 At, Vel;
	double Age = 0, Life = 2.5, Radius = 0.07, Grow = 0.5, Heat = 0.5, Thick = 1, Seed = 0;
	Rgb Colour;

	// Its radius and opacity now (thickest just after it leaves, gone by the end of its life).
	double RadiusNow() const { return Radius + Grow * Age; }
	double OpacityNow() const;
};

// A volume of fog standing in for a group of puffs: centre, radius (m), extinction at its centre (1/m), colour.
struct FogBlob
{
	P3 At;
	double Radius = 0, Extinction = 0, Weight = 0;
	Rgb Colour;
};

class Plume
{
public:
	explicit Plume(int MaxPuffs = 80, uint32_t Seed = 1) : Max(MaxPuffs), Rng(Seed ? Seed : 1) { Puffs.reserve(size_t(MaxPuffs)); }

	// Steps it on by Dt (s): new puffs at the mouth At (moving with the truck's Vel, pushed along Out, a
	// unit vector), as the look says, then every puff on, in the wind (m/s). Scale (0..1) thins the rate
	// for distance (the game's level of detail).
	void Step(double Dt, const P3& At, const P3& Vel, const P3& Out, const ExhaustLook& L, const P3& Wind, double Scale = 1);
	void Clear() { Puffs.clear(); Owed = 0; GapLeft = 0; bCoughDue = false; }
	// A missed beat (Exhaust.h CoughSpec): the smoke stops for the gap, then the next Step kicks out a cough
	// of thicker, bigger puffs. Ignored while one is under way or too soon after the last. True if it took.
	bool Cough(const LookSpec& L);
	int Coughs() const { return CoughCount; }
	// A roof over the mouth (a shed's, metres up in the same frame as At): puffs rise to it and spread out
	// under it instead of going through. NoCeiling: open sky.
	static constexpr double NoCeiling = 1e9;
	void SetCeiling(double Z) { Ceiling = Z; }
	double CeilingNow() const { return Ceiling; }

	const std::vector<Puff>& All() const { return Puffs; }
	int MaxPuffs() const { return Max; }

	// Up to N volumes of fog for the plume's body (oldest puffs first, they are the spread-out part),
	// skipping puffs younger than MinAge (they are drawn crisp by the puffs themselves).
	std::vector<FogBlob> Gather(int N, double MinAge = 0.35) const;

private:
	int Max;
	uint32_t Rng;
	double Owed = 0, Time = 0, Ceiling = NoCeiling;
	LookSpec::CoughSpec CoughNow;
	Rgb CoughPale;
	double GapLeft = 0, LastCough = -1e9;
	bool bCoughDue = false;
	int CoughCount = 0;
	std::vector<Puff> Puffs;
	double Rand();
};
} // namespace DeadIronExhaust
