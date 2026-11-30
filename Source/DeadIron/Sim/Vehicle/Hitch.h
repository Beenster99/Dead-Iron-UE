// Towing a trailer on a truck's or car's tow hook: Dead Iron's drawbar trailer (src/sim/vehicle.ts
// stepTruck's DRAWBAR, simulation.ts's TRAILERS loop and its `hitch` intent, at 64766a9), ported to
// plain C++ with one addition: a BALL COUPLING, for the car-sized box trailer.
//
// Two ways a trailer meets the hook (her kind's `trailer` in Data/Sim/Vehicles/<kind>.json):
//   - `ball: true` (the Kilbrannan box trailer): an A-frame drawbar fixed to her, its coupling head
//     dropped over the ball at the towing vehicle's tail (her `towPoints.rear`). The coupling is a stiff
//     spring and damper that holds the head on the ball in all three directions but lets it turn any
//     way: it carries her nose's weight, draws her on, pushes her back and holds her into a bend.
//   - `ball: false` (Dead Iron's Sixty): a drawbar `bar` m long pinned to her steering front axle, a
//     stiff rod between its pin and the hook that pushes as well as pulls; her front wheels steer to
//     where the bar points.
//
// Both trucks take their own end of the force, worked out from where both are now, as Dead Iron does
// (each in her own step). She couples herself, as Dead Iron's trailers do (the owner's choice: "the
// coupling should work based on proximity"), when a tow hook comes within `reach` of her coupling,
// with the truck going no faster than `coupleSpeed`; the head then slides home at `settle` m/s, so
// there is no jolt. Let go by hand (Toggle), she stands on her jockey wheel with her parking brake
// on, and won't couple again until the truck has drawn `clear` m off.
//
// Her brakes are the towing truck's (pedal, and its handbrake holds her too): Dead Iron's air line;
// for the box trailer, its overrun brakes. Standing alone she has her own parking brake. Her jockey
// wheel (`jockey`, design frame, at the ground) props her nose when she is let go, and is wound up
// out of the way while she is coupled. A trailer whose drawbar or coupling has been taken off in the
// workshop (her `Gone` has "drawbar" or "hitch") can't be coupled, and lets go if it was.
// Standing alone she can be pushed and pulled about by hand at her drawbar (HitchState.Hand): her
// handbrake off while held, back on when let go (0.5.0, the person: "i wanted to push the trailer").
#pragma once

#include <string>
#include <vector>

#include "Truck.h"

namespace DeadIronSim
{
struct Json;

// A kind's coupling: what she is to a trailer (a hook at her tail) and, if she is one, how she couples.
struct HitchSpec
{
	// Her tow hook at the tail (towPoints.rear, design frame): what a trailer couples to.
	bool HasHook = false;
	V3 Hook;
	// If she is a trailer (`trailer` in her JSON).
	bool IsTrailer = false;
	bool Ball = false;
	V3 Pivot;               // the coupling's head (ball) or the bar's pin on her turntable, design frame
	double Bar = 0;         // the rod's length (ball: 0)
	double Reach = 0.5;     // how near the hook must come to couple, m (across the ground)
	double Lift = 0.75;     // and how far above or below the head it may be, m (the head lifts or drops onto it)
	double Stiffness = 0, Damping = 0, Most = 3e6;
	double CoupleSpeed = 1, Settle = 0.4, Clear = 1;
	bool HasJockey = false;
	V3 Jockey;              // where the jockey wheel stands on the ground (design frame)
	double JockeyStiffness = 0, JockeyDamping = 0, JockeyDrag = 0, JockeyRaise = 0.15;
	// A person at her drawbar, pushing or pulling her about (not coupled): a soft spring and damper
	// drawing her head across the ground to where their hands are, no more than HandMost N (a strong
	// shove); and holding her nose up off the ground, up to HandLift N, if her jockey wheel is off.
	double HandStiffness = 4000, HandDamping = 1500, HandMost = 900, HandLift = 700;

	// (V5, the towing kits: Docs/Haul.md "Towing". All off as a kind comes.) As a tug: the heaviest
	// trailer or towed truck her drawbar is rated for (`tow.rating`, kg; 0: any), how hard her trailer's
	// brakes go on for her pedal (`tow.trailerBrake`: 1 as her own; an air line bites harder), an
	// underlift (`underlift`: its cradle behind her, design frame, raised `lift` m to carry a truck's
	// front, no heavier a front than `capacity` kg) and a winch bar (`winchBar`: a rigid A-frame `bar` m
	// long from her hook to a towed truck's front, steering her).
	double Rating = 0;
	double TrailerBrake = 1;
	bool HasUnderlift = false;
	V3 Underlift;
	double UnderliftLift = 0.35, UnderliftCapacity = 0;
	bool HasWinchBar = false;
	double WinchBar = 2.2;
	// As a truck on another's underlift or winch bar (TowSpecFor): her front tow point is her coupling.
	bool Towed = false, OnUnderlift = false;

	bool FromJson(const Json& J);
	static bool LoadFile(const std::string& Path, HitchSpec& Out, std::string* Error = nullptr);
};

// What a trailer remembers of her coupling between ticks (kept by whoever keeps her TruckState).
struct HitchState
{
	const TruckState* Tug = nullptr; // the truck that tows her (null: none)
	V3 Slide;                        // the head still sliding home on the ball: where it is, less where it will be (world m)
	bool Unhitched = false;          // let go by hand: waits for the truck to draw clear
	double Jockey = 0;               // how far her jockey wheel is wound up, m (0: down)
	bool Hand = false;               // someone has her by the drawbar (not coupled): her handbrake is off
	V3 HandAt;                       // where their hands draw her coupling head to (world m; its height is ignored)
	bool WasHand = false;            // (held last tick: let go, her handbrake goes back on)
	// (V5) A truck on another's underlift or winch bar: her coupling for it (Spec is this while IsTowed).
	bool IsTowed = false;
	HitchSpec Towed;
};

// One truck as the hitches see her.
struct HitchMember
{
	TruckState* S = nullptr;
	const TruckSim* Sim = nullptr;
	const HitchSpec* Spec = nullptr;
	HitchState* H = nullptr; // a trailer's (null for a truck)
};

// Once a tick, host, before any truck steps (Dead Iron Simulation.step's TRAILERS loop): drops
// couplings to trucks that are gone, couples by nearness, slides heads home, hands each trailer her
// truck's brakes. Sets EvClunk on a trailer that couples.
void HitchTick(std::vector<HitchMember>& M, double Dt);

// Before each of truck i's small steps: appends to Out the coupling's force on her (and her jockey
// wheel's on the ground, for a trailer let go). For a trailer on a bar, sets her steering.
void HitchForces(const std::vector<HitchMember>& M, size_t I, const ITerrain& Ground, std::vector<OutsideForce>& Out);

// By hand at her coupling (Dead Iron's `hitch` intent): lets her go if coupled (handbrake on, jockey
// down), else couples her to the nearest hook within reach (at any speed it allows, the truck
// standing). Returns whether anything happened.
bool HitchToggle(std::vector<HitchMember>& M, size_t Trailer);

// The order the host steps them in: each truck alone, in M's order, except that a tug and the
// trailer she tows make one group (tug first), placed where the first of the two comes. Within a
// group, each small step, both have their forces worked out (HitchForces) from where both are, and
// then both step. A coupling's force must be the same pair of forces on both at one instant: worked
// out by each in her own turn, the second sees the first a step further on (at 20 m/s, 8 cm a small
// step), the gap reads as a pull, and the pair speed each other up without end.
std::vector<std::vector<size_t>> HitchStepOrder(const std::vector<HitchMember>& M);

// The truck that tows trailer i, or the trailer truck i tows (index into M, or -1).
int HitchTugOf(const std::vector<HitchMember>& M, size_t I);
int HitchTrailerOf(const std::vector<HitchMember>& M, size_t I);

// Where her coupling head is now (world), and the hook it is on or would go on.
V3 HitchHeadWorld(const HitchMember& T);
V3 HitchHookWorld(const HitchMember& T);

// ---- (V5) towing a truck: Docs/Haul.md "Towing" ----
// A truck's coupling for a tug's underlift (lifted by her front) or winch bar (on all her wheels,
// steered by it), from her own tuning (her front tow points' middle) and the tug's kit.
HitchSpec TowSpecFor(const Json& Tuning, const HitchSpec& Tug, bool Underlift);
// Her mass with what is on her (kg), and the share of it on her front axle (kg).
double HitchMass(const HitchMember& T);
double HitchFrontLoad(const HitchMember& T);
// Why tug j can't tow member i ("too heavy for her drawbar (25.0 t; it's rated for 20.0 t)"), or "".
std::string HitchWhyNot(const std::vector<HitchMember>& M, size_t I, size_t J);
// By hand at a truck's front: lets her go off a tug's underlift or winch bar (set down, handbrake on),
// or puts her on the nearest one within reach (Tuning: hers, for her tow points). "" when done, else why
// not. Done, she is a member with her own HitchState::Towed as Spec from the next HitchMembers on.
std::string TowToggle(std::vector<HitchMember>& M, size_t I, const Json& Tuning);
} // namespace DeadIronSim
