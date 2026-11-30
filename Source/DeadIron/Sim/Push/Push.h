// Pushing a vehicle by hand (Docs/Push.md; the person, 2026-11-30: "I should be able to push a vehicle
// (although this shouldn't really work in the local area it can work in the garage) 1 person can push a
// small vehicle, 2 can push the big ones. It needs a specific key and a lean animation for the avatar
// (only works with handbrake off)"). Plain C++ (no Unreal types), so SimTest/Push checks it with the
// truck sim itself.
//
// The rules:
//   - Her handbrake must be off. Nothing else is checked: in gear with the engine stopped she is hard
//     to push, as a real one is (the truck sim's driveline decides), and a driver can brake her.
//   - A small vehicle (SmallKg or less, as she stands: her parts off and her load on) wants one person,
//     a bigger one two, and none at all past MostKg (the Thane). Fewer than she wants: nobody's shove
//     moves her (each pushes, the prompt says she wants another pair of hands).
//   - Each shoves along the way they face, level, at their hands, with a share of her weight that her
//     tyres roll easily over a shed's floor: in the shed (Shed) at full strength; outside on hard standing
//     (Hard) at half; anywhere else (Field) a quarter, which her tyres' drag on grass, earth and mud mostly
//     eats (the truck sim's ground does that, not this).
//   - Only while they walk into her (Effort, 0..1), and less as she goes: nothing at a walking pace.
#pragma once

#include <vector>

#include "Vehicle/Truck.h"
#include "Vehicle/VecMath.h"
#include "Vehicle/VehicleSpec.h"

namespace DeadIronPush
{
using DeadIronSim::OutsideForce;
using DeadIronSim::TruckState;
using DeadIronSim::V3;
using DeadIronSim::VehicleSpec;

enum class EPlace : int
{
	Shed = 0,
	Hard = 1,
	Field = 2,
};

// Why she doesn't move for them (said on their prompt), or Ok.
enum class EWhy : int
{
	Ok = 0,
	Handbrake = 1,   // her handbrake is on
	TooHeavy = 2,    // she wants more of them than are pushing
	Never = 3,       // nobody pushes her (a tracked kind, a trailer: those go by their drawbar)
};

// One person pushing: their hands on her (world, sim metres), the way they push (level), how hard they
// walk into her (0..1).
struct Pusher
{
	V3 At;
	V3 Dir;
	double Effort = 0.0;
};

constexpr double G = 9.81;
constexpr double SmallKg = 3000.0;   // the Scout (1600) and the Wayfarer (1950) take one; the Ranger (7000) two
constexpr double MostKg = 25000.0;   // the Colossus (20000) still goes with two; the Thane (55000) never
constexpr double Share = 0.05;       // of her weight, the whole team's shove on a shed's floor
constexpr double Pace = 1.3;         // m/s along their push: no shove left at a brisk walk

// What she weighs as she stands (kg): her kind's, less her parts off, her load on.
double MassOf(const TruckState& S);
// How many of them she wants pushing: 1, 2, or 0 for never.
int Needed(const VehicleSpec& Spec, double MassKg);
// The place's share of the shove (Shed 1, Hard 0.5, Field 0.25).
double PlaceShare(EPlace Place);
// Whether these many pushing move her, and why not.
EWhy Check(const TruckState& S, int Pushing);
// One of them's shove (N, before their Effort and her pace): her weight's share split between as many as she wants.
double ShoveN(const TruckState& S, EPlace Place);
// The shoves on her this step, added to Out (her OutsideForce list). Returns why she doesn't move (Ok when she
// is pushed). Each pusher's Dir is flattened and made a unit; one with no Effort pushes nothing but still counts.
EWhy Forces(const TruckState& S, const std::vector<Pusher>& Ps, EPlace Place, std::vector<OutsideForce>& Out);
} // namespace DeadIronPush
