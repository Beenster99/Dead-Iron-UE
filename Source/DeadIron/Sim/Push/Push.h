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
//     tyres roll easily over firm ground: the shed's floor and the flat yard outside it alike (the person,
//     2026-12-01: "pushing vehicles should work on the flat area outside the shed and a little on soft
//     ground"). On soft ground they dig their boots in and lean harder (the shove grows with the ground's
//     softness, Dig), but her tyres' drag on grass, earth and mud still eats most of it (the truck sim's
//     ground does that, not this): she goes, slowly, a light one more than a heavy one.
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

// Where she stands, for the prompt (the shove itself goes by the ground's softness).
enum class EPlace : int
{
	Shed = 0,   // the shed's floor
	Yard = 1,   // firm ground outside: the yard, hard standing, a track
	Soft = 2,   // soft ground: grass, earth, mud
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
constexpr double Dig = 4.0;          // on soft ground the shove grows by this times her ground's softness (0..1)
constexpr double SoftFrom = 0.25;    // ground at least this soft is Soft (the prompt says heavy going)

// What she weighs as she stands (kg): her kind's, less her parts off, her load on.
double MassOf(const TruckState& S);
// How many of them she wants pushing: 1, 2, or 0 for never.
int Needed(const VehicleSpec& Spec, double MassKg);
// Where she stands, for the prompt: in the shed, else by her ground's softness.
EPlace PlaceAt(bool bInShed, double Soft);
// Her ground's softness under her: her wheels' on the ground, averaged (0 when none touch).
double SoftUnder(const TruckState& S);
// How much harder they shove on ground this soft (1 on firm ground, up to 1 + Dig in a bog).
double DigIn(double Soft);
// Whether these many pushing move her, and why not.
EWhy Check(const TruckState& S, int Pushing);
// One of them's shove (N, before their Effort and her pace): her weight's share split between as many as she
// wants, on ground this soft (her ground's softness under her, 0 hard .. 1 bog; the shed's floor is 0).
double ShoveN(const TruckState& S, double Soft);
// The shoves on her this step, added to Out (her OutsideForce list). Returns why she doesn't move (Ok when she
// is pushed). Each pusher's Dir is flattened and made a unit; one with no Effort pushes nothing but still counts.
EWhy Forces(const TruckState& S, const std::vector<Pusher>& Ps, double Soft, std::vector<OutsideForce>& Out);
} // namespace DeadIronPush
