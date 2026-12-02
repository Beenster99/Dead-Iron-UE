// Vehicle upgrades stage V5, ground kits (Docs/VehicleUpgrades.md "V5: ground, crew and workshop kits"),
// plain C++17 with no Unreal types: the dozer blade and the recovery spade.
//
// Both are upgrades whose edits make a block in her tuning ("blade", "spade": made by `set` edits, so
// a truck without one has none), worked from a switch in her cab (TruckState::Blade, ::Spade). The host
// adds what they do to her outside forces before each of her small steps (UDIVehicleUpgradeSubsystem,
// an IDITruckPulls source), so the truck sim itself is unchanged:
//
//  - The blade, down: as she drives forward its cutting edge levels the ground it passes over (the dig
//    map's ruts filled and the mud pushed up beside them cut: IDig::Level, sent to every machine as an
//    op), across her width; it drags (Drag N at walking pace and over, against her way) while it cuts.
//  - The spade, down: its teeth dig in where it is let down, and hold her there like a ground anchor: a
//    stiff pull back to that spot, up to Hold N; past that it ploughs (the spot follows her). Up, she is
//    free again.
//
// Her design frame: metres, x right, y up, -z forward; her truck state's Pos is her centre of mass.
#pragma once

#include <vector>

#include "Vehicle/Truck.h"
#include "Vehicle/VecMath.h"

namespace DeadIronSim
{
struct Json;
class IDig;
}

namespace DeadIronVehicleUpgrades
{
using DeadIronSim::Json;
using DeadIronSim::V3;

struct GroundKit
{
	// The blade: on her or not; its drag cutting (N); how far ahead of her front (m) its edge is, and how
	// far it is let down (m, drawn); how wide (her width at her rub line).
	bool Blade = false;
	double BladeDrag = 0, BladeAhead = 0.6, BladeDrop = 0.28, BladeHalf = 1.2;
	// The spade: on her or not; the most it holds (N); how far behind her tail; how far it drops (drawn).
	bool Spade = false;
	double SpadeHold = 0, SpadeBehind = 0.6, SpadeDrop = 0.35;
	// Her ends (design z: front negative) and her centre of mass (design frame: y up from the ground).
	double FrontZ = -3, RearZ = 3;
	V3 Com;
	// From her own tuning (with her upgrades' edits): the "blade" and "spade" blocks, her "body.rub" ends
	// and half width, her "com". False if she has neither.
	bool Read(const Json& Tuning);
	bool Any() const { return Blade || Spade; }
};

// What the blade and spade remember between steps on one truck (the host's).
struct GroundKitState
{
	bool Dug = false;          // the spade's teeth are in
	V3 DugAt;                  // where (world, sim frame)
	bool Levelled = false;     // the blade has levelled somewhere yet
	V3 LastLevel;              // where it last levelled (its edge's middle, world)
	int Passes = 0;            // levelling strokes made (the tests)
	double Held = 0;           // the spade's pull on her last step (N, the tests)
};

// Where the blade's cutting edge's middle is now (world), and which way is her forward (unit, level).
V3 BladeEdge(const GroundKit& K, const DeadIronSim::TruckState& T, V3* Forward = nullptr);
// Where the spade's teeth are now (world).
V3 SpadeTeeth(const GroundKit& K, const DeadIronSim::TruckState& T);

// One small step of both, the host's: their forces on her appended to Out (her OutsideForce list), the
// blade's levelling made on Dig (null: none). Blade, Spade: their switches (down).
void StepGroundKit(const GroundKit& K, GroundKitState& S, const DeadIronSim::TruckState& T, bool bBlade, bool bSpade, double Dt,
	DeadIronSim::IDig* Dig, std::vector<DeadIronSim::OutsideForce>& Out);
} // namespace DeadIronVehicleUpgrades
