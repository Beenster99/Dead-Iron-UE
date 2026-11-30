// Vehicle upgrades stage V5, cranes and lifting (Docs/VehicleUpgrades.md "Cranes and lifting"), plain C++17.
//
// A crane or boom is an upgrade like any other (its row's "crane" block, CraneSpec): it bolts to her
// bed or her tail, and its column turns, its boom runs out in stages and its hook goes up and down on its
// chain. What it lifts falls off with reach: its moment (kg x m) over the hook's reach from its slewing
// pivot, never more than its most. With no legs down she tips before it bends, so it lifts only its
// NoLegs share; legs down give her their own share (stabiliser legs all of it, a heavy truck's
// outriggers a quarter more), and a counterweight on her nose holds her down against it (CraneMoment).
// A worn crane, legs or counterweight gives its share in its Effect steps, as every upgrade does.
//
// The game's hook is the shed's hoist (Hoist/DIOverheadHoist) run along the boom; the load's weight
// pulls down on her at the hook (an OutsideForce on her own sim), so she leans, and her legs push up on
// her at their feet from the ground they were let down to (LegForces), so she leans much less.
#pragma once

#include <string>
#include <vector>

#include "Vehicle/Truck.h"
#include "VehicleUpgrades.h"

namespace DeadIronVehicleUpgrades
{
// What lifts on a truck: her crane, her legs and counterweight, each with the share of its effect it
// still gives.
struct CraneRig
{
	const Upgrade* Crane = nullptr;
	double Effect = 0;
	const Upgrade* Legs = nullptr;
	double LegsEffect = 0;
	double Moment = 1;   // her counterweights' CraneMoment, worn in by their effect
	explicit operator bool() const { return Crane != nullptr && Effect > 0; }
};
CraneRig RigOf(const Book& B, const Fitted& On);

// The hook's reach and the crane's turn kept to what it does (m from her slewing pivot; degrees from
// straight back, + toward her right).
double ClampReach(const CraneSpec& C, double Reach);
double ClampSlew(const CraneSpec& C, double Deg);

// The share of its moment she gives it: NoLegs with none down, her legs' share with them down.
double LegsShareOf(const CraneRig& R, bool bLegsDown);
// What it lifts (kg) with the hook at Reach (m out from her slewing pivot).
double Rated(const CraneRig& R, double Reach, bool bLegsDown);
// Why it won't lift LoadKg there, for the hands' words ("too heavy for her crane at 3.0 m: 560 kg, it
// takes 367 kg there without its legs down"), or "" if it lifts it.
std::string Refuse(const CraneRig& R, double LoadKg, double Reach, bool bLegsDown);

// Where the hook hangs (vehicle.json's frame: x her left, y up, z forward, m) from its pivot (the
// slewing ring's middle), its pin's height over that, its slew and reach, and its chain let out (m below
// the boom's head).
V3 HookAt(const V3& Pivot, double PinHeight, double SlewDeg, double Reach, double Chain);

// A leg's foot run out by Extend (0 stowed .. 1 all out) from where it is stowed (same frame): out to
// her side by Legs.Out.
V3 FootOut(const V3& Stowed, const LegsSpec& L, double Extend);

// Her legs' feet on the ground: each foot (her design frame about her centre of mass) a stiff prop that
// only pushes, holding the foot up at Heads (world y, m: where the foot stood when its jack was let down
// onto the ground, a little over),
// a little damped, its pad gripping so she doesn't slide off it; the most it carries is her whole weight.
// Appended to Out, as the truck sim takes pulls from outside. Returns what they carry (N).
double LegForces(const DeadIronSim::VehicleSpec& Spec, const DeadIronSim::TruckState& S, const std::vector<V3>& Feet, const std::vector<double>& Heads,
	std::vector<DeadIronSim::OutsideForce>& Out);

// The load on her hook pulling her down where it hangs (world, m), and a truck she has rigged pulling on
// it (Tension, N, straight down): her own truck's share of the lift. Appended to Out.
void HookLoad(double LoadKg, double Tension, const V3& HookWorld, std::vector<DeadIronSim::OutsideForce>& Out);
} // namespace DeadIronVehicleUpgrades
