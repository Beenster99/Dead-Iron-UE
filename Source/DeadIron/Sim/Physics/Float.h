// Loose things in water (Docs/Physics.md "Floating"), plain C++.
//
// A loose thing (a part, a piece of kit, a plank) that ends up in a burn, the ford or a loch floats, drifts or
// sinks by its real weight and size: Archimedes on the water it pushes aside, and the water's drag pulling it
// toward the way the water runs. The water is the game's own (Sim/Water/Water.h IWater: surface, depth and
// current, floods folded in), the same water the trucks wade in, so a thing floats on the surface the trucks
// feel. The Unreal side (Physics/DILooseFate) adds Forces' sum to the Chaos body before every substep.
//
// The body is sampled at points over its box (8: its corners pulled halfway in), each carrying an equal share
// of the water it pushes aside when it is wholly under. How far under a point is decides its share of lift,
// over a slab as tall as the box is in that direction's least extent, so it bobs and tips instead of popping.
//
// Frame: the sim's (Sim/Vehicle): metres, x east, z south, y up.
#pragma once

#include <algorithm>
#include <string>
#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronSim
{
struct Json;
class IWater;
}

namespace DeadIronPhysics
{
using DeadIronSim::Quat;
using DeadIronSim::V3;

struct FloatTable
{
	double WaterDensity = 1000;   // kg/m^3 (burns are fresh water)
	double Gravity = 9.81;
	double Drag = 1.0;            // the drag coefficient across a thing (a blunt body)
	double LinearDrag = 20.0;     // N per (m/s) per m^2 under, a slow thing's (viscous) drag, so a small thing settles
	double TurnDamping = 0.5;     // water stops it spinning: times its weight of water and its box's half size squared
	double Heave = 0.35;          // bobbing's damping ratio (waves carry a bobbing thing's energy away): 1 stops it dead
	double Margin = 0.5;          // m: a thing this far above water is not looked at
	std::vector<std::pair<std::string, double>> Densities;   // material -> kg/m^3 (solid)
	// Things with air in them: kit with a capacity (cans, bottles: their capacity's litres plus their shell),
	// and workshop parts by place (a wheel's tyre): the share of their box that pushes water aside.
	std::vector<std::pair<std::string, double>> HollowParts;
	// Kit whose material isn't what it is mostly made of (a battery: a plastic case full of lead plates).
	std::vector<std::pair<std::string, double>> KitDensities;
	double DensityOf(const std::string& Mat) const;
	// A thing's density: a kit id's own if it has one, else its material's.
	double DensityFor(const std::string& Kit, const std::string& Mat) const;
	double HollowOf(const std::string& Part) const;   // 0: not hollow
};

// Reads Data/Physics/floating.json. False (and why) on anything missing or out of its range.
bool ReadFloating(const DeadIronSim::Json& J, FloatTable& Out, std::string* Why = nullptr);

// A thing as the water sees it: its weight, the water it pushes aside wholly under (m^3), and its box (m, its
// own frame, about its centre of mass).
struct FloatBody
{
	double Kg = 1;
	double Volume = 0.001;
	V3 Half = V3(0.1, 0.1, 0.1);
	// Does it float (pushes aside more than its weight in water)?
	bool Floats(const FloatTable& T) const { return Volume * T.WaterDensity > Kg; }
	// How much of it rides under when floating still (0..1; 1 when it sinks).
	double Under(const FloatTable& T) const { return Volume > 0 ? std::min(1.0, Kg / (Volume * T.WaterDensity)) : 1.0; }
};

// The water a thing pushes aside wholly under: a solid one's weight over its Density; a hollow one (Hollow, a
// share of its box) the larger of that and its box's share; a can with Litres of room, those litres and its head
// room (CanRoom of them) plus its shell. Box: its full size (m).
constexpr double CanRoom = 0.15;
double DisplacedVolume(double Kg, double Density, const V3& Box, double Hollow, double Litres = 0);

// The water's push on a body at Pos (its centre of mass), turned Rot, moving at Vel and turning at AngVel: a force
// (N) and a torque about its centre (N m), and how much of it is under (0..1). Zero where there is no water.
struct FloatPush
{
	V3 Force, Torque;
	double Wet = 0;
};
FloatPush Forces(const FloatTable& T, const FloatBody& B, const DeadIronSim::IWater& W, const V3& Pos, const Quat& Rot, const V3& Vel,
	const V3& AngVel);

// (Tests) a body left alone in still or running water for Seconds, stepped at Dt with no other forces than
// gravity: where it ends and how deep it rides (its centre under the surface, m; above is negative).
struct FloatRun
{
	V3 Pos, Vel;
	double CentreUnder = 0;
};
FloatRun RunFor(const FloatTable& T, const FloatBody& B, const DeadIronSim::IWater& W, V3 Pos, double Seconds, double Dt = 1.0 / 120.0);
} // namespace DeadIronPhysics
