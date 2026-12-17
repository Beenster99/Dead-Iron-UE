// Recovery, plain C++ (no Unreal types): Dead Iron's winch (src/sim/winch.ts), one truck's winch on
// another (vehicle.ts towPointWorld, TruckState.pulled), the kinetic rope (rope.ts), and the recovery
// kit (kit.ts: planks under the wheels, the shovel, the tree strap and its snatch block), ported from
// commit 64766a9. The truck sim (Sim/Vehicle) moves the trucks; this is what pulls on them and what
// lies under their wheels.
//
// One RecoveryWorld per level, on the host, beside the trucks: it holds each truck's winch, the kit
// pieces, and the posts and trees a hook or a strap goes round. The host's tick (Dead Iron
// Simulation.step's truck part) is:
//
//   World.BeginTick(Dt, Dig);                      // the ropes' pulls, the planks as the wheels see them
//   for each truck i, in the trucks' order:
//     for each of the 4 small steps:
//       World.BeforeStep(i);                     // her Pulls: another truck's cable, a rope
//       Sim.Step(S, dt, Ground, Dig, Others, World.Boards(), World.WinchOf(i));
//   World.EndTick(Dt);                           // planks settle and crack, a strap's block is weighed
//
// What players do with their hands (take the hook, carry it, put it on; lay a plank; a stroke of the
// shovel) are the methods under "Hands", called on the host between ticks. Each says whether it was
// done. Nothing here decides that a truck comes free: a cable or a rope only pulls, a plank only
// changes what is under a wheel, the shovel only changes the ground, and the truck model does the rest.
//
// Frame: Dead Iron's, metres, +Y up, -Z her forward.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Recovery/RecoveryTuning.h"
#include "Vehicle/Ground.h"
#include "Vehicle/Truck.h"

namespace DeadIronSim
{
class FDigMap;

// A post or a tree that takes a hook or a strap (Dead Iron Anchor). `At` is where the hook goes.
struct Anchor
{
	std::string Id;
	bool Tree = false;
	double X = 0, Z = 0;
	V3 At;
};

// What a hook, a rope's end or a strap is on: a post or tree, or a truck's tow point.
struct HookRef
{
	int Anchor = -1;       // index into RecoveryWorld::Anchors
	int Truck = -1, Point = -1; // a truck's slot, and the index of her tow point (RecoverySpec::TowPoints)
	bool IsAnchor() const { return Anchor >= 0; }
	bool IsTruck() const { return Truck >= 0 && Point >= 0; }
	bool IsSet() const { return IsAnchor() || IsTruck(); }
	bool operator==(const HookRef& o) const { return Anchor == o.Anchor && Truck == o.Truck && Point == o.Point; }
};

enum class EHook : uint8_t
{
	Home,     // on its rest on her bumper
	Held,     // in someone's hand (the drum runs free)
	Ground,   // lying loose: winding in drags it along
	Anchored, // on something: the cable pulls once taut
};

// Her winch (Dead Iron WinchState and TruckState.winchLever).
struct WinchState
{
	EHook Hook = EHook::Home;
	bool HasPos = false;
	V3 HookPos;          // world, while not home
	double Cable = 0.8;  // paid out, m
	std::string Holder;  // the player holding it
	HookRef On;          // what it is on, anchored
	// Through a snatch block on a rigged strap: fairlead - block - hook at one tension.
	int Via = -1;        // the strap's kit index, or -1
	V3 ViaAt;
	double ViaLoad = 0;  // what the block carries this tick (the most of any small step)
	double Tension = 0;  // N
	bool Slipping = false;
	int Lever = 0;       // the control box: +1 wind in, -1 pay out, 0 hold
	// (Dead Iron UE, Sim/Haul/Deck.h) The truck the hook is on is on this lorry's deck rails: the deck moves
	// her by the drum's speed, and the cable only follows her (no pull either way). Set each tick by DeckTick.
	bool Slack = false;
};

enum class EKit : uint8_t
{
	Plank,
	Shovel,
	Strap,
	Rope,
	// The hand winch (Dead Iron's `puller`): a player's own tool, never a truck's kit (SlingPuller and below).
	Puller,
};
enum class EKitPlace : uint8_t
{
	Stowed,
	Held,
	Laid,
	Rigged,
};

// A piece of the recovery kit (Dead Iron KitPiece), carried on a truck (`On`) until taken.
struct KitPiece
{
	std::string Id; // Dead Iron's: <kind>-<n>@<truck id>
	EKit Kind = EKit::Plank;
	EKitPlace Place = EKitPlace::Stowed;
	int On = -1;          // the truck slot it belongs to (and rides home on)
	std::string Holder;
	int Hand = 1;
	double X = 0, Z = 0, Yaw = 0; // laid: its middle and the way it points (yaw 0 along -z, as a truck's heading)
	double Health = 1;
	double Sink = 0;      // a plank pressed into the ground, m
	double Load = 0;      // the most one wheel put on it this tick (N); a block's load is on the winch
	bool Full = false;    // a plank: that wheel was over a span. The shovel: a spadeful on the blade.
	double Last = -9;     // the shovel's last stroke (s)
	int Anchor = -1;      // a strap: the anchor it is round
	HookRef Ends[2];      // a rope: its ends on tow points; the hand winch: its hook (Ends[0])
	// The hand winch: wire out between its body and its hook, m (rigged), and the pull on it this tick (Load, N).
	// Held = slung round Anchor with its hook in the holder's hand; Rigged = its hook on a tow point; Laid = its
	// shear pin gone, lying by its tree; Stowed = back in its owner's pack.
	double Cable = 0;
	int Strokes = 0;      // swings of its lever so far (+ in, - out), for the lever drawn
};

// What a swing of the hand winch's lever did (HaulPuller).
enum class EPullerStroke : uint8_t
{
	None,  // too soon after the last, or not rigged
	In,
	Out,
	Snap,  // its shear pin broke: the winch lies by its tree, out of action until its owner takes it back
};

enum class ERecoveryEvent : uint8_t
{
	HookOn,
	HookOff,
	Crack,   // a rope, a strap or a plank breaks
	Dig,     // a stroke of the shovel
	// (4 is the winch clutch's slip, sent by the game.) The hand winch's lever: a swing in, a swing out, its shear pin.
	PullerIn = 5,
	PullerOut = 6,
	ShearPin = 7,
};
struct RecoveryEvent
{
	ERecoveryEvent Kind;
	V3 At;
	double Strength = 1;
};

class RecoveryWorld
{
public:
	RecoveryWorld(const KitTuning& InKit, const ITerrain& InGround);
	~RecoveryWorld();
	RecoveryWorld(const RecoveryWorld&) = delete;
	RecoveryWorld& operator=(const RecoveryWorld&) = delete;

	const KitTuning& Tuning() const { return K; }
	const ITerrain& Ground() const { return G; }

	// ---- the place ----
	// A post or a tree; `At` worked out from the ground (its foot plus the kind's height). Returns its index.
	int AddAnchor(const std::string& Id, bool Tree, double X, double Z);
	int FindAnchor(const std::string& Id) const;
	std::vector<Anchor> Anchors;

	// ---- the trucks ----
	// A truck joins (her state, her kind's sim and recovery numbers must outlive her here). Her kit, if
	// `WithKit`, is laid out on her (Dead Iron newKit: her kind's loadout). Returns her slot.
	int AddTruck(TruckState* S, const TruckSim* Sim, const RecoverySpec* Spec, bool WithKit);
	// She goes: anything hooked on her falls to the ground, ropes on her come off, her kit goes with her.
	void RemoveTruck(int Slot);
	// Her sim or her recovery numbers are now others (a vehicle upgrade on or off: her own tuning). Both
	// must outlive her here, as AddTruck's. What she has hooked and carries stays as it is; kit her
	// numbers give her over her kind's loadout (RecoverySpec::ExtraKit) is put on her, or goes with the
	// mount if it is stowed on her (one out in use stays out until put back, then goes).
	void Retarget(int Slot, const TruckSim* Sim, const RecoverySpec* Spec);
	int Slots() const { return int(Trucks.size()); }
	// (V5) Her rear winch (RecoverySpec::HasRear) is a slot of its own, made and dropped with her by
	// AddTruck, Retarget and RemoveTruck: its own WinchState and hook, worked with the same hands (TakeHook,
	// AttachHook, ...) by that slot, sharing her state and sim. It is never a truck to hook on: SlotOf and
	// Find give her main slot, and her WinchOf steps both winches. MainOf gives the truck's slot of either
	// (-1 for none), RearOf her rear winch's slot (-1 for none).
	int MainOf(int Slot) const;
	int RearOf(int Slot) const;
	bool Has(int Slot) const;
	TruckState* State(int Slot) const;
	const RecoverySpec* SpecOf(int Slot) const;
	const TruckSim* SimOf(int Slot) const;
	WinchState* Winch(int Slot);
	const WinchState* Winch(int Slot) const;
	int SlotOf(const TruckState* S) const;
	// "truck-2/rear" (Dead Iron's ref) or an anchor's id.
	HookRef Find(const std::string& Ref) const;
	std::string Name(const HookRef& R) const;

	// A tow point now (Dead Iron towPointWorld): where it is (world) and how fast it moves. False if
	// there is no such point (a roof rail with the roof off) or it is `Self`'s own.
	bool TowPoint(const HookRef& R, V3& At, V3& Vel, int Self = -1) const;
	// Where a hook on this goes (world): an anchor's point or a tow point. False if gone.
	bool PointOf(const HookRef& R, V3& At) const;
	// Her fairlead and her hook's rest, now (world).
	V3 Fairlead(int Slot) const;
	V3 HookHome(int Slot) const;
	// The cable's run from her fairlead to `P`: straight, or by way of the block it runs through.
	double Run(int Slot, const V3& P) const;
	// (Dead Iron UE, Sim/Haul/Deck.h) How fast her drum winds now (m/s: nothing with her engine stopped,
	// an electric one on her battery), and the pull it holds before its clutch slips (N).
	double DrumSpeed(int Slot) const;
	double DrumPull(int Slot) const;
	// (V5) The truck towing her now (null: none), whose engine drives her winch if it is tug-driven (a
	// trailer's: WinchSpec::Tug). Set before each tick; the state must outlive the tick.
	void SetDrive(int Slot, const TruckState* Tug);
	// (The car transporter) Whether someone stands at her hand winch's handle this tick: a hand winch
	// (WinchSpec::Hand) winds only then. Set before each tick.
	void SetHand(int Slot, bool bOn);

	// ---- the tick ----
	void BeginTick(double Dt, IDig* Dig);
	void BeforeStep(int Slot);
	IBoards* Boards();
	IWinch* WinchOf(int Slot);
	void EndTick(double Dt);
	double Time = 0; // s, advanced by EndTick

	// ---- hands (host, between ticks) ----
	bool TakeHook(int Slot, const std::string& Player, const V3* At = nullptr);
	bool CarryHook(int Slot, const std::string& Player, const V3& At);
	bool AttachHook(int Slot, const std::string& Player, const HookRef& To);
	bool DropHook(int Slot, const std::string& Player);
	// Put the held hook back on its rest on her bumper, wherever the hand is (the hands have checked the player
	// stands by it and looks at it: 0.19.0, the person: "click spot for winch return is always hit or miss").
	bool HomeHook(int Slot, const std::string& Player);
	bool Reeve(int Slot, const std::string& Player, int Strap);
	bool TakeKit(int Piece, const std::string& Player, int Hand = 1, int End = 0);
	// A piece that came from outside the trucks' loadouts (bought from the shop, off a shelf, out of a
	// saved game) taken into a player's hand: it joins the kit, held by them, belonging to no truck, so the
	// shovel digs and the plank, strap and rope work as any other. Returns its index (-1 if not taken).
	int AdoptKit(EKit Kind, const std::string& Player, int Hand = 1);
	bool LayKit(int Piece, const std::string& Player, double X, double Z, double Yaw);
	bool StowKit(int Piece, const std::string& Player, int Slot);
	bool RigStrap(int Piece, const std::string& Player, int AnchorIndex);
	bool HookRope(int Piece, const std::string& Player, const HookRef& Point);
	bool Shovel(int Piece, const std::string& Player, double X, double Z, FDigMap* Dig);
	// Whatever a player holds (the hook, kit) let go where it is: they left, or were put back in the yard.
	// Their hand winch, wherever it is, goes back in their pack.
	void LetGo(const std::string& Player);

	// ---- the hand winch (Dead Iron sim/handWinch.ts): every player's own ----
	// The player's hand winch's piece (-1: they have not used it yet). Its id is "puller@<player>".
	int PullerOf(const std::string& Player) const;
	// The hand winch from their pack slung round a tree or post (one thing to an anchor: no strap or other winch
	// round it): its hook in their hand. A winch that broke its pin is mended (a spare pin from its handle).
	// Returns its piece, or -1.
	int SlingPuller(const std::string& Player, int AnchorIndex);
	// The slung winch's hook, in its holder's hand, on a truck's tow point within its wire: rigged, hand-tight.
	bool HookPuller(int Piece, const std::string& Player, const HookRef& To);
	// Its hook taken off the truck, back in this player's hand (the winch stays slung round its tree).
	bool UnhookPuller(int Piece, const std::string& Player);
	// Unslung (its hook in their hand) or picked up where it lies broken: back in their pack, mended.
	bool PackPuller(int Piece, const std::string& Player);
	// A swing of a lever: Dir 1 the one that draws wire in, -1 the one that lets it out.
	EPullerStroke HaulPuller(int Piece, int Dir);
	// Where a slung or rigged winch's anchor and hook are (world); the hook false while it is in a hand.
	bool PullerEnds(int Piece, V3& Anchor, V3& Hook, bool& bHooked) const;

	// A rigged strap's block (world), or false.
	bool BlockAt(int Strap, V3& At) const;
	int FindKit(const std::string& Id) const;
	std::vector<KitPiece> Kit;

	// What happened since the caller last cleared it (sounds).
	std::vector<RecoveryEvent> Events;

private:
	struct Truck;
	class Boards_;
	class Winch_;
	void StepRopes(double Dt);
	void StepPullers();
	void SyncExtraKit(int Slot);
	void SyncRear(int Slot);
	int FreeSlot();
	double Surface(double X, double Z) const;

	const KitTuning& K;
	const ITerrain& G;
	IDig* Dig = nullptr;
	std::vector<std::unique_ptr<Truck>> Trucks;
	std::unique_ptr<Boards_> BoardsImpl;
};

// ---- the three recovery jobs (Dead Iron's estate jobs, world/generate.ts stage 5b and newTruck) ----
enum class EJob : uint8_t
{
	Bogged,      // Dead Iron `stuck`: nothing wrong with her but where she is, left in a bog
	OverTheEdge, // `rolled`: on her side below the track; lying over let air into her fuel line, and some oil out
	DeadOnHill,  // `abandoned`: on the hill, her stop lever rusted solid and air in her fuel line
};
// Makes a new truck (TruckSim::NewTruck) into a job's truck: her systems as Dead Iron deals them, and
// for OverTheEdge, laid on her side (`Roll` rad about her own length, + onto her right side).
void SetUpJob(TruckState& S, const TruckSim& Sim, EJob Job, double Roll = 1.5707963267948966);
// How upright she is: 1 on her wheels, 0 on her side, -1 on her roof (Dead Iron tests' upright()).
double Upright(const TruckState& S);
// Whether a job's truck is recovered: on her wheels (every wheel down), stopped, within `R` m of (x, z).
bool Recovered(const TruckState& S, double X, double Z, double R);
} // namespace DeadIronSim
