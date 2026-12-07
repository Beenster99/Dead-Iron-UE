// The shed's overhead hoist (Dead Iron UE's own; the person, 2026-11-28: "a remote control box which is
// mounted on a wall and can be picked up and used to control, left and right on the rail and up and down
// for the chain/hook ... an alternative way of lifting the engine out but could also be used to hook to
// bumper/frame units to lift the vehicle itself"). Plain C++17, no Unreal: the game (Source/DeadIron/Hoist)
// and SimTest/Hoist share it.
//
// An electric chain hoist on a motorised trolley, running on a travelling bridge across the shed (the
// person, 2026-12-01: "It would be nice if our ceiling hoist could move on 3 axes ... That way we could
// simply manipulate the crane into positions when we cant move a vehicle"):
//   the bridge (the beam the trolley runs on) travels along the shed on its wall rails, between its end
//   stops, soft-starting and stopping (a truck crane's or a fixed runway's has none: BridgeMin = BridgeMax);
//   the trolley travels along the beam between its end stops, soft-starting and stopping;
//   the hook goes up and down on two falls of load chain, between its top and bottom limits;
//   an overload limiter stops it lifting more than its rating (it will still lower);
//   the hook block swings along the beam when the trolley starts and stops, and across it when the bridge
//   does (a damped pendulum in both axes; the person, 3 Dec: "a nice momentum swing but only in one axis");
//   a rig hooked to a truck (a two-leg bridle to her front or back bumper, or a four-leg sling round her
//   frame) pulls on her as chains do: only when taut, stiff, a little damped, into the truck sim's
//   OutsideForce list, so she tips on her other axle or comes off the ground as her own physics says.
//
// Frames: the hoist's own is metres, x along the beam (0 at its west stop), y up, z across it (the way the
// bridge travels, 0 where it was set up), origin on the beam's underside. The truck sim's world frame (Sim/Vehicle/VecMath.h) is the rig's.
#pragma once

#include "Vehicle/Truck.h"

#include <string>
#include <vector>

namespace DeadIronHoist
{
using DeadIronSim::V3;

struct Spec
{
	double RailMin = 0.0, RailMax = 9.0;   // the trolley's end stops along the runway (m)
	double ChainMin = 0.15, ChainMax = 4.1; // chain paid out below the body: top and bottom limits (m)
	double BodyDrop = 0.62;                 // from the beam's underside to where the chain leaves the body (m)
	double HookBelow = 0.47;                // from the chain's end (the hook block's top) to the hook's bowl (m)
	double LiftSpeed = 0.12;                // m/s, empty or loaded (a real one: 4 m/min, here faster)
	double LiftAccel = 0.6;                 // m/s^2, its soft start and stop
	double TravelSpeed = 0.35;              // m/s along the beam
	double TravelAccel = 0.7;               // m/s^2
	double BridgeMin = 0.0, BridgeMax = 0.0; // the bridge's end stops across the beam (m, z); equal: none
	double BridgeSpeed = 0.3;               // m/s along the shed
	double BridgeAccel = 0.5;               // m/s^2
	double RatingKg = 10000.0;              // its safe working load (10 t, on the yellow plate)
	double Overload = 1.1;                  // the limiter stops lifting above this share of the rating
	double TearOff = 2.5;                   // a rig comes off a truck pulled harder than this share of it
	double Stretch = 0.025;                 // m a pair of legs gives holding her whole weight
	double Damping = 0.6;                   // the legs' damping ratio
	double HangDrag = 0.8;                  // 1/s: drag across the taut legs on a hung load, per kg of her
	double SwingDamping = 0.25;             // the hook's swing's damping ratio
};

// What the remote's buttons ask, this step: -1, 0 or +1.
struct Input
{
	int Travel = 0;   // + along the runway (east), - back
	int Lift = 0;     // + hook up, - hook down
	int Bridge = 0;   // + the bridge toward +z, - back
};

struct State
{
	double X = 0.0, Vx = 0.0;          // trolley along the runway (m), its speed (m/s)
	double Z = 0.0, Vz = 0.0;          // the bridge across it (m), its speed (m/s)
	double Chain = 1.0, Vc = 0.0;      // chain paid out (m), its rate (m/s, + down)
	double Swing = 0.0, SwingV = 0.0;  // the hook's swing along the runway (rad, + toward +x), its rate
	double SwingZ = 0.0, SwingZV = 0.0; // its swing across the beam, the way the bridge runs (rad, + toward +z)
	double LoadN = 0.0;                // what the hook carries now (N), for the limiter
	bool Overloaded = false;           // the limiter tripped this step (lift asked, refused)
	bool AtTop = false, AtBottom = false, AtEnd = false;
};

// One step of Dt s: the trolley and chain toward what Input asks, inside their limits; the limiter
// (State.LoadN, set by the caller from the rig or the part on the hook) refuses lifting over the rating.
// bFree: nothing rigged to a truck, so the hook swings.
void Step(const Spec& S, State& St, const Input& In, double Dt, bool bFree = true);

// Where the hook's bowl hangs (the hoist's frame), with its swing.
V3 HookLocal(const Spec& S, const State& St);
// Where the chain's end (the hook block's top) is, straight under the body.
V3 ChainEndLocal(const Spec& S, const State& St);
// How fast the hook moves (the hoist's frame, m/s), its swing left out.
V3 HookVelLocal(const State& St);

// ---- Reach: where the hook can take hold ----
// The hook takes a point by a short sling from its bowl, so it needn't be dead on it: it may hang a little
// to one side of it and anything up to a sling's length over it (0.5.2: the person "couldn't get chains
// to meet up with front bumper, rear bumper or engine eye" with the hook to be within 35-60 cm of each,
// the runway fixed across her and nothing to say how far off it was). Any frame with y up (m).
struct Reach
{
	double Across = 0.6;   // the hook's bowl this far from the point across the floor
	double Below = 0.25;   // from this far under the point
	double Above = 1.2;    // to this far over it (the sling takes up the rest)
};
Reach EyeReach();      // an engine's or gearbox's lifting eye: 0.6 across, 0.25 under, 1.2 over
Reach BumperReach();   // the middle of a bumper, for a two-leg bridle: 1.0 across, 0.3 under, 1.8 over
bool InReach(const V3& Point, const V3& Hook, const Reach& R);
// How far the hook is from reaching it (m; 0 within): for which point is nearest.
double ReachMiss(const V3& Point, const V3& Hook, const Reach& R);
// What would bring the hook to it, with the runway along RailDir (unit, across the floor): Along, how far
// to run the trolley (+ along RailDir); Up, how far to take the hook up (+) or down (-); Side, how far the
// point is off the hook's line across the beam (+ the way the hoist's own +z runs: RailDir (x, z) turned to
// (-z, x), which is Unreal's right of the beam); Across, how far beyond the hook's reach across that is.
struct Miss
{
	double Along = 0, Up = 0, Across = 0, Side = 0;
};
Miss MissFor(const V3& Point, const V3& Hook, const Reach& R, const V3& RailDir);

// ---- Rigs: the hook to a truck ----
enum class ERig : unsigned char
{
	None,
	Front,   // a two-leg bridle to her front bumper's eyes: her front comes up, she pivots on her back wheels
	Rear,    // the same at her back
	Whole,   // a four-leg sling to her frame over both axles: hook over her middle, she comes up whole
};
const char* RigName(ERig R);   // "her front bumper"

struct Rig
{
	ERig Kind = ERig::None;
	std::vector<V3> Points;   // where each leg hooks on, her design frame (x right, y up, -z forward)
	std::vector<double> Legs; // each leg's length (m): set as rigged (a sling's legs have shortening clutches)
};

// The bumper and frame eyes a rig hooks to, her design frame.
std::vector<V3> RigPoints(const DeadIronSim::VehicleSpec& T, ERig R);

// Her bumpers' middles (design frame), where a bridle is offered.
V3 BumperMiddle(const DeadIronSim::VehicleSpec& T, bool bFront);
// Which rig the hook can take on her where it is (world, m): her front or back bumper when the hook is in
// BumperReach() of its middle (the nearer), her whole frame when it hangs over her middle, above her,
// within WholeAbove of her roof. None if none. bNoFront: her front bumper is off her.
ERig RigNear(const DeadIronSim::TruckSim& Sim, const DeadIronSim::TruckState& S, const V3& Hook, double WholeAbove = 2.6, bool bNoFront = false);
// Whether her bumper gives way to one of her lifting eyes, with the hook in reach of the bumper (0.7.1: over
// a Wayfarer's open bonnet, right above her engine's eye, the hook offered her front bumper): it does when
// the hook, across the floor, is EyeFirst or more of the way from the bumper's middle back to the eye, so
// nearer the eye. (Not merely when the eye is in reach as well: 0.8.0's gate had the hook 80 cm back from
// a Ranger's long nose, 55 cm off her engine's eye, offering her engine.) Any frame with y up (m).
constexpr double EyeFirst = 0.5;
bool EyeBeforeBumper(const V3& Eye, const V3& Bumper, const V3& Hook);

// A rig hooked on with its legs just taken up from where the hook is now, each a hand's breadth slack:
// rigged with the hook over her middle she comes up as she stood.
Rig MakeRig(const DeadIronSim::TruckSim& Sim, const DeadIronSim::TruckState& S, ERig R, const V3& Hook);

// The legs' pulls on her from the hook at Hook (world), moving at HookVel: appended to Out. Returns the
// tension the hook carries (N). Taut legs only; each a stiff spring with a little damping.
double RigForces(const Spec& Sp, const DeadIronSim::TruckSim& Sim, const DeadIronSim::TruckState& S, const Rig& R, const V3& Hook, const V3& HookVel,
				 std::vector<DeadIronSim::OutsideForce>& Out);

// Each leg's hook-on point in the world, now.
void RigWorld(const DeadIronSim::TruckSim& Sim, const DeadIronSim::TruckState& S, const Rig& R, std::vector<V3>& Out);

// Whether the rig is pulled hard enough to come away (Spec.TearOff of the rating).
bool TearsOff(const Spec& S, double TensionN);
} // namespace DeadIronHoist
