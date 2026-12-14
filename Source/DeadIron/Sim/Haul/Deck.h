// A lorry that carries a dead truck on her deck (Docs/Haul.md): Dead Iron's transporter
// (src/sim/deck.ts at 64766a9, its first form, change set 42), ported to plain C++ with Dead Iron UE's
// own additions for the vehicle upgrades' hauling kits (stage V5, Docs/VehicleUpgrades.md "Hauling and
// towing"): longer powered ramps, a tilt bed, deck extensions and lashing points.
//
// How it is modelled, and why (as Dead Iron's first form). The vehicle model is one rigid body on sprung
// wheels over the ground: it cannot stand one truck on another that is moving. So going up the ramps is
// not done with forces. The lorry has RAILS: a fixed line in her own frame from the ramps' foot on the
// ground, up the ramps and her sloping tail, along her deck to the headboard (`Rail`). Winding her winch
// in, with its hook on a truck's front (or rear) tow point, when that truck's leading axle is within
// `Catch` of the ramps' foot, within `Side` of the lorry's centre line, lined up to `AlignDeg` and on her
// wheels, the rails TAKE her: from then on each tick she is placed on the rails with her leading axle
// `S` m up them and her trailing axle her wheelbase behind (a six-wheeler's bogie bears at its middle),
// so she tips onto the ramps and levels onto the deck as her axles pass each break. The winch moves `S`
// at its drum's speed, as long as it can hold her weight on the slope (its pull against her weight down
// the slope: a heavy truck on steep ramps stalls a light winch). She is brought square to the lorry over
// her first `Settle` s. At the headboard she is home. Paid out to `Off` m clear of the foot she is set
// down on the ground and let go: a truck again.
//
// Carried, she is still stepped by her own sim (her engine runs, her switches work: Dead Iron's
// stepStrapped), but each tick her place is put back on the rails afterwards, so nothing else moves her.
// Her weight presses on the lorry where she stands (DeckLoads). Held on: by straps on rated lashing
// points (an upgrade), or by her own handbrake, which holds while the lorry leans less than `HoldDeg`
// (lashing points: any lean she can stand). Loose (neither), she is let go if the lorry goes faster than
// `Slide` m/s. Driven off (her driver in the gear that takes her away from the headboard, handbrake off,
// throttle open, ramps down) she runs back down the rails at a crawl and is let go at the foot.
//
// Refused: heavier than `Capacity` ("too heavy for her deck"), or longer than her deck and its
// `Overhang` past her tail ("too long for her deck"); the rails never take her.
//
// Frames: Dead Iron's design frame (m, x right, y up from her ground line, -z forward); the world's,
// metres, +Y up.
#pragma once

#include <string>
#include <vector>

#include "Vehicle/Truck.h"

namespace DeadIronSim
{
struct Json;
class RecoveryWorld;

// A lorry's deck (her tuning's "deck" block, Data/Sim/Vehicles/<kind>.json; none: Has false).
struct DeckSpec
{
	bool Has = false;
	// The rails: the ramps' hinge at her tail (z, height), the crest where her sloping tail meets the
	// flat deck, and the ramps' length from the hinge to the foot on the ground (the foot is worked out).
	double HingeZ = 7.3, HingeH = 0.95;
	double CrestZ = 6.0, CrestH = 1.35;
	double RampLength = 2.58;
	double Stop = 2.15;        // how far forward her leading axle goes (the headboard)
	double TailZ = 7.3;        // her deck's rear edge
	double Capacity = 8000;    // kg: the heaviest truck her deck takes
	double Overhang = 0.4;     // m a carried truck may hang past TailZ
	double Catch = 1.6, Side = 0.9, AlignDeg = 35; // the rails take a truck this near and square
	double Settle = 0.8;       // s brought square
	double Off = 0.5;          // m clear of the foot she is let go at
	double Rolling = 0.03;     // her wheels' rolling resistance on steel, as a share of her weight
	double RampTime = 12;      // s to let the ramps down or fold them up (by hand: wound with the crank)
	bool Powered = false;      // hydraulic ramps: worked from her cab or her tail at a touch
	bool Tilt = false;         // a tilt bed: let down, her whole deck is one straight slope to the foot
	double HoldDeg = 12;       // her own handbrake holds a carried truck while the lorry leans less than this
	bool Lashed = false;       // rated lashing points: a carried truck is strapped down whatever she leans
	double Slide = 2.5;        // m/s: a loose truck is let go above this
	double DriveOff = 1.0;     // m/s: a truck driven off runs back down the rails at this
	// (Drawn only) her two ramps: each one's middle this far either side of her centre line, this wide.
	double RampX = 0.8, RampWidth = 0.6;
	// (Drawn and worked) her ramps' control box, on her right side ahead of her tail (deck "control",
	// [x, y, z] in her frame: the person, 1 Dec 2026, "the buttons to put these up and down needs to be more
	// obvious and mounted on the side"). Not given: just outboard of her right ramp, a little ahead of the hinge.
	bool HasControl = false;
	V3 Control;
	V3 ControlAt() const { return HasControl ? Control : V3(RampX + RampWidth / 2 + 0.2, 1.0, HingeZ - 0.25); }
	// (The Carradale car transporter, Docs/CarTrailer.md) A tilt bed on a pivot (`tiltPivot`, z): let down, the
	// whole bed turns about it as one straight plate, its tail down toward the foot and its front up; without
	// one (the Carrier's tilt bed kit) it hinges at the headboard and stays level ahead of it.
	bool HasTiltPivot = false;
	double TiltPivotZ = 0;
	// Where her bed's front edge is (z; not given: the headboard's stop): her bed's solid plate runs from it to
	// her tail.
	bool HasBedFront = false;
	double BedFrontZ = 0;
	double BedFront() const { return HasBedFront ? BedFrontZ : Stop; }
	// How far her tilt bed turns let down (degrees; 0: no tilt pivot), and at `Open` (0..1) of the way.
	double TiltDeg(double Open = 1) const;
	// (Drawn) her ramps are short skids that slide out of her bed's tail (`skids`), not fold up behind it; her
	// bed and her control are modelled in her own mesh (`bedModelled`, `controlModelled`: the tilt bed's plate
	// and the yellow control box aren't drawn over them).
	bool Skids = false;
	bool BedModelled = false;
	bool ControlModelled = false;
	// (Worked) a truck driven up onto her bed under her own power and stood there (her handbrake on or her
	// engine stopped, still, square and wholly on the bed) is taken onto the rails where she stands (`driveOn`).
	bool DriveOn = false;
	double DriveOnSpeed = 0.3; // m/s: stood still enough
	// (Worked) her lashing rings (`lashRings`: how many); a carried truck with a ratchet strap over each of
	// `strapsToLash` of her wheels (all of them, if she has fewer) is lashed down whatever the deck leans.
	int LashRings = 0;
	int StrapsToLash = 4;

	double FootZ() const;
	// The rails' height at design z along her (m above her ground line), with her ramps `Open` (0 folded
	// up .. 1 down): a tilt bed's straight slope blends back to level as it is raised.
	double Rail(double Z, double Open = 1) const;
	// How far up the rails a leading axle goes, foot to headboard.
	double End() const { return FootZ() - Stop; }
	bool FromJson(const Json& J); // her "deck" block (or none)
};

// What else a kind is for hauling (more in later V5 parts: the underlift, her drawbar's rating).
struct HaulSpec
{
	DeckSpec Deck;
	bool FromJson(const Json& Tuning);
	static bool LoadFile(const std::string& Path, HaulSpec& Out, std::string* Error = nullptr);
};

// A lorry's ramps.
struct DeckState
{
	bool Want = false; // let down (true) or folded up
	double Open = 0;   // 0 folded up .. 1 down on the ground
	std::string Said;  // (the last refusal told, so it is told once)
};

// A truck on another's rails (kept by whoever keeps her TruckState).
struct CarriedState
{
	const TruckState* Lorry = nullptr; // null: not carried
	double S = 0;        // her leading axle, m up the rails from the foot
	bool Front = true;   // her front leads (she went up nose first)
	bool Home = false;   // at the headboard
	bool Lashed = false; // held on (straps or her handbrake) this tick
	double Settle = 1;   // 0..1 brought square
	V3 FromPos;
	Quat FromRot;
	bool DrivingOff = false;
	bool RollingBack = false; // nothing held her as the lorry drove away: rolling back along the rails
	double LeanFor = 0;       // s the lorry has leant past what holds her (she tips off after LeanTips)
	// (A deck with lashing rings) her wheels with a ratchet strap over them to a ring, a bit each (her wheel's
	// index in her spec): DeckStrap.
	unsigned Straps = 0;
	int StrapCount() const;
};

// One truck as the decks see her.
struct DeckMember
{
	TruckState* S = nullptr;
	const TruckSim* Sim = nullptr;
	const HaulSpec* Haul = nullptr; // her own numbers (an upgrade on her: her own tuning's)
	DeckState* Deck = nullptr;      // a lorry's ramps (null: no deck)
	CarriedState* C = nullptr;      // every truck's
	int Slot = -1;                  // her slot in the recovery world (-1: none)
};

// What happened this tick (sounds, the hands' line, the tests).
enum class EDeckEvent : uint8_t
{
	Taken,      // the rails took her at the foot
	Home,       // at the headboard
	LetGo,      // set down at the foot, a truck again
	SlidOff,    // loose, the lorry leant too far: she tipped off over its low side
	RolledBack, // loose, the lorry went too fast: she rolls back along the rails to its raised ramps
	Stalled,    // the winch can't hold her weight up the slope
	Refused,    // at the foot, but too heavy or too long: Why says
	RampsMoved, // the ramps reached down or up
};
struct DeckEvent
{
	EDeckEvent Kind;
	int Lorry = -1, Truck = -1;
	std::string Why;
};

// Her ramps let down or folded up by hand (Want), or why not: not with a truck on her ramps (one home on
// the flat deck is fine). Returns "" when done.
std::string DeckToggleRamps(std::vector<DeckMember>& M, size_t Lorry);
// A ratchet strap put over (On) or taken off carried truck `Truck`'s wheel `Wheel`, to her lorry's nearest
// lashing ring. Returns "" when done, or why not ("She isn't on a deck.", "Her deck has no lashing rings.",
// "That wheel is strapped already.").
std::string DeckStrap(std::vector<DeckMember>& M, size_t Truck, int Wheel, bool On);
// Whether truck i, carried, has enough of her wheels strapped to be lashed down on her lorry's deck.
bool DeckStrappedDown(const std::vector<DeckMember>& M, size_t I);

// Why the rails won't take truck T onto lorry L's deck ("too heavy for her deck (9.8 t; she takes 8 t)"),
// or "".
std::string DeckWhyNot(const DeckMember& L, const DeckMember& T);
// Why lorry Lorry's rails don't take the truck her winch's hook is on this tick (for the tests' logs),
// checked as DeckTick checks it; "nothing: she would be taken" when they would.
std::string DeckTakeWhy(const std::vector<DeckMember>& M, size_t Lorry, const RecoveryWorld* W);

// Once a tick, host, AFTER every truck's steps: ramps move; carried trucks go up and down, are let go,
// and are placed on the rails; a truck at a foot is taken. The recovery world gives each lorry's winch
// (lever, drum speed, pull, what its hook is on) and has its cable made slack on a carried truck.
std::vector<DeckEvent> DeckTick(std::vector<DeckMember>& M, RecoveryWorld* W, double Dt);

// Before each of lorry i's small steps: the weight of what her deck carries, where it stands.
void DeckLoads(const std::vector<DeckMember>& M, size_t I, std::vector<OutsideForce>& Out);

// Whether truck i is on a deck's rails (the host doesn't let her meet her lorry as a post).
inline bool DeckCarried(const DeckMember& T) { return T.C && T.C->Lorry; }
int DeckLorryOf(const std::vector<DeckMember>& M, size_t I);

// Where her leading axle sits on the lorry (design frame of the lorry), for placing.
void DeckPlace(const DeckMember& L, DeckMember& T, double Roll = 0);
} // namespace DeadIronSim
