// The lifting bag, plain C++ (no Unreal types): Dead Iron's exhaust jack (src/sim/liftBag.ts, commit 64766a9),
// ported and widened. A rubberised bag laid flat by a truck lying over, blown up by a running engine's exhaust
// through its hose, or by the foot pump when no engine will run. It is every player's own tool (Data/Kit/items.json
// liftBag), and it is now the only way to stand a rolled truck back up (the person, 16 Dec 2026: the Backspace
// auto-right is gone).
//
// What is modelled (Docs/Recovery.md "The lifting bag"):
//   - The gas in it (Gas, m3 of air at the air's pressure). Its pressure is what that gas makes in the bag's volume
//     now; over Relief the valve lets the extra out.
//   - The bag's shape: a tube Diameter across, squashed to a height y by what is on it. Its section is a flat of
//     width w = (pi D - pi y) / 2 between two half-circles of diameter y: the volume is L (w y + pi y^2 / 4), and
//     the flat, L w, is the area that presses on her. Low and squashed it pushes very hard; nearly round, little.
//   - The truck's body over it, as the box round her body's points: the bag rises until it meets that box (or is
//     full round), and pushes up on her there with pressure x flat area, damped, and holds her sideways by its
//     rubber's grip.
//   - What fills it: an exhaust (her cylinders' swept volume, half of it each turn, falling off as the bag's
//     pressure nears what the engine can push), or the foot pump (PumpRate of air a second while it is worked,
//     falling off towards PumpMost). Fed by neither, its valve is open and it lets down (Vent a second).
// Nothing here decides that she rights: the push goes into her model (OutsideForce, as a rope's pull).
//
// Threads: StepBag changes the bag (once a tick, on the game thread); BagPush only reads a copy of it, so the
// host's physics thread may call it inside the solver's substeps (IDITruckPulls).
//
// Frame: Dead Iron's, metres, +Y up, -Z her forward.
#pragma once

#include <string>
#include <vector>

#include "Vehicle/Ground.h"
#include "Vehicle/Truck.h"

namespace DeadIronSim
{
struct Json;

struct LiftBagTuning
{
	// Data/Sim/Recovery/liftbag.json (each number is explained there).
	double Mass = 16, Length = 2.0, Diameter = 1.8, Flat = 0.03, Hose = 6;
	double Cylinder = 0.0008, EngineMost = 80000, Relief = 70000;
	double PumpRate = 0.035, PumpMost = 45000;
	double Damping = 80000, Grip = 0.6, Vent = 0.25;
	// How far from a truck's middle a bag may be laid (m), and its reach from the hand.
	double LayNear = 6, LayReach = 3.5;
	// How far past her middle BagSpot lays it (m).
	double SpotPastMiddle = 0.4;
	// (19 Dec 2026, the person: "the blow up bag should be deployable even if your vehicle is not on its side") Under a
	// truck on her wheels, as a real exhaust jack: the most it lifts her chassis (m), and how far in from her side or end
	// BagSpotUnder lays it (m).
	double UnderMost = 0.9, UnderIn = 0.7;
	bool FromJson(const Json& J, std::string* Error = nullptr);
	static bool LoadFile(const std::string& Path, LiftBagTuning& Out, std::string* Error = nullptr);
};

enum class EBagFeed : unsigned char
{
	None,    // nothing on its hose: it lets down
	Exhaust, // its hose on a tailpipe: filled while that engine runs
	Pump,    // the foot pump on its hose: filled while it is worked
};

struct LiftBag
{
	double X = 0, Z = 0, Yaw = 0; // where it lies (world), and its length's heading (rad, Dead Iron's: along (sin, cos))
	double Gas = 0;               // m3 at the air's pressure
	double Lift = 0.03;           // its height now (m)
	double Load = 0;              // what it pushes with now (N, for the readout)
	EBagFeed Feed = EBagFeed::None;
	// Laid under a truck on her wheels (BagSpotUnder): it presses on her chassis's underside (BagBody::Belly), not her
	// whole shape's, and rises no more than UnderMost.
	bool Under = false;
	// The ground's height under its three sample points (StepBag keeps them, so BagPush needs no ground of its own).
	double Ground[3] = {0, 0, 0};
};
// Where along the bag its push is sampled (shares of its length from its middle), as Ground's.
constexpr double BagAlong[3] = {-0.4, 0.0, 0.4};

// The box round her body the bag presses on (her design frame, m). The game gives her whole shape's bounds (her cab
// and roof, not only the rubbing points the sim's body touches the ground with); BodyBoxOf is the sim's own.
struct BagBody
{
	V3 Lo, Hi;
	// Her chassis's underside (design frame, m up): the lowest of the sim's body points. Under her on her wheels the bag
	// meets this, not her wheels' bottoms.
	double Belly = 0.3;
};
// The box a bag presses on: her chassis's underside for one laid under her standing (LiftBag::Under).
BagBody BoxFor(const BagBody& Box, const LiftBag& Bag);
BagBody BodyBoxOf(const TruckSim& Sim);

// The flat's width and the section's area for a bag squashed to height y (per metre of its length).
struct BagSectionOf
{
	double Flat = 0, Area = 0;
};
BagSectionOf BagSection(const LiftBagTuning& T, double Y);
// Its pressure over the air's (Pa) with `Gas` in it, squashed to height y.
double BagPressure(const LiftBagTuning& T, double Gas, double Y);
// How far up from the ground `Ground` at (x, z) her body's box is (m; under the ground, negative). False if the
// upright through there misses her.
bool BodyAbove(const BagBody& Box, const TruckSim& Sim, const TruckState& S, double X, double Z, double Ground, double& H);
// What her exhaust blows into a bag at pressure P (m3 of air a second): nothing unless her engine runs.
double ExhaustFlow(const LiftBagTuning& T, const TruckState& S, double P);
// What the foot pump puts in, worked, against pressure P (m3 a second).
double PumpFlow(const LiftBagTuning& T, double P);

// Where a bag goes to stand her up (the hands lay it there: Dead Iron's bag was "not intuitive", the owner said, 23 Nov
// 2026). Lying on her side: along her, under her body's edge on her roof's side, so it lifts her roof and she pivots up
// on her wheels. On her roof: along her, under the edge of the side nearer (Fx, Fz), the player, so it rolls her onto
// her other side first (then again, from her roof's side). False if she stands.
bool BagSpot(const LiftBagTuning& T, const BagBody& Box, const TruckSim& Sim, const TruckState& S, double Fx, double Fz, double& X, double& Z, double& Yaw);
// On her wheels (bogged, or a wheel to change, or planks to get under her): under her chassis at the side or end nearer
// (Fx, Fz), the player, UnderIn in from it: along her under a side, across her under an end. It lifts that side or end out
// of the ruts, as an exhaust jack does. False if she is lying over (BagSpot is for that).
bool BagSpotUnder(const LiftBagTuning& T, const BagBody& Box, const TruckSim& Sim, const TruckState& S, double Fx, double Fz, double& X, double& Z, double& Yaw);

// A truck the bag may be under, with her sim (both must outlive the call).
struct BagTruck
{
	const TruckState* S = nullptr;
	const TruckSim* Sim = nullptr;
	BagBody Box;
};

// Once a tick: what goes in (Inflow, m3 a second: ExhaustFlow or PumpFlow, worked out by the caller from Feed), or
// let down with nothing on its hose; then its height under whatever is over it, and the relief valve.
void StepBag(const LiftBagTuning& T, LiftBag& Bag, double Dt, double Inflow, const ITerrain& Ground, const std::vector<BagTruck>& Trucks);
// Each of her small steps: the bag's push on her (none if her body is not down on it), added to Out. Reads only the bag
// and her: the host's physics thread may call it.
void BagPush(const LiftBagTuning& T, const LiftBag& Bag, const BagBody& Box, const TruckSim& Sim, const TruckState& S, std::vector<OutsideForce>& Out);
} // namespace DeadIronSim
