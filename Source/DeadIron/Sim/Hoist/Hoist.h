// The shed's overhead hoist (Dead Iron UE's own; the person, 2026-11-28: "a remote control box which is
// mounted on a wall and can be picked up and used to control, left and right on the rail and up and down
// for the chain/hook ... an alternative way of lifting the engine out but could also be used to hook to
// bumper/frame units to lift the vehicle itself"). Plain C++17, no Unreal: the game (Source/DeadIron/Hoist)
// and SimTest/Hoist share it.
//
// An electric chain hoist on a motorised trolley, running on the runway beam over the truck bay:
//   the trolley travels along the beam between its end stops, soft-starting and stopping;
//   the hook goes up and down on two falls of load chain, between its top and bottom limits;
//   an overload limiter stops it lifting more than its rating (it will still lower);
//   the hook block swings along the beam when the trolley starts and stops (a damped pendulum);
//   a rig hooked to a truck (a two-leg bridle to her front or back bumper, or a four-leg sling round her
//   frame) pulls on her as chains do: only when taut, stiff, a little damped, into the truck sim's
//   OutsideForce list, so she tips on her other axle or comes off the ground as her own physics says.
//
// Frames: the hoist's own is metres, x along the runway (0 at its west stop), y up, origin on the
// beam's underside. The truck sim's world frame (Sim/Vehicle/VecMath.h) is the rig's.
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
};

struct State
{
	double X = 0.0, Vx = 0.0;          // trolley along the runway (m), its speed (m/s)
	double Chain = 1.0, Vc = 0.0;      // chain paid out (m), its rate (m/s, + down)
	double Swing = 0.0, SwingV = 0.0;  // the hook's swing along the runway (rad, + toward +x), its rate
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

// Which rig the hook can take on her where it is (world, m): her front or back bumper when the hook is
// within Reach of its middle, her whole frame when it hangs over her middle, above her, within
// WholeAbove of her roof. None if none.
ERig RigNear(const DeadIronSim::TruckSim& Sim, const DeadIronSim::TruckState& S, const V3& Hook, double Reach = 0.6, double WholeAbove = 2.6);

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
