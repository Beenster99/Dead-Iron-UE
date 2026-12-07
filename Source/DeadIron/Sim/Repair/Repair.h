// DENT AND BEND REPAIR (Docs/Repair.md), in plain C++17: tapping dents out with the body hammer and
// pulling bent parts straight, with one rule throughout (the person, 28 Nov 2026: "gamify this a little
// and not make it too hard or possible to screw up"): WORK ONLY EVER MAKES THE PART BETTER. A tap
// never deepens a dent, a pull never goes past straight, nothing cracks, stretches or springs back.
//
//   - DENTS (Sim/Condition PartDent, the rust and dents work's): each tap of the hammer on a dent takes
//     a share of what is left of it, and at least TakeLeast, so every dent comes out in a handful of
//     taps. A dent shallower than Done is out (the ding): its depth goes to 0, and it stays in the
//     list for its chips until a coat covers them (Tidy). Tapping in time (a click Beat after the last
//     tap, give or take BeatSlack) takes more, and more again for each in-time tap in a row; holding
//     the button taps steadily at HoldEvery (never in time, never punished). A panel with less than
//     FinishLeft left in all its dents finishes itself. The paint chipped off round a dent stays
//     chipped (the person: a tapped-out panel still needs priming and spraying).
//   - BENDS (PartFinish::Bend, 0 straight .. 1 badly bent): bumpers and doors most, sometimes the
//     grille, bonnet, wings, bed sides and tailgate. Straighten takes some off and stops dead at 0 with
//     the clunk. On her: the winch's pull (Winch) or the jack set against it (Jack); loose: the bench
//     press in the shed (a pump of its handle) or, out on a job, the portable ram (a pump).
//   - THE TRACK ROD (her truck sim's slot "trackRod", fault "bent"): bent by a hard knock low at her
//     front or an old wreck's years; it pulls her steering (SteerPull) until the jack or the ram has
//     it straight.
//   - WORTH: a straight part is worth more (Worth).
#pragma once

#include <string>
#include <vector>

#include "Condition/Condition.h"
#include "Condition/Damage.h"

namespace DeadIronWorkshop
{
struct PartFinish;
}

namespace DeadIronRepair
{
using DeadIronSim::V3;

struct RepairTuning
{
	// The hammer.
	double HoldEvery = 0.45;     // s between taps while the button is held
	double Beat = 0.32;          // in time: a click this long after the last tap ...
	double BeatSlack = 0.09;     // ... give or take this
	double Fastest = 0.12;       // clicks closer than this are not taps
	double TakeShare = 0.16;     // a tap takes this share of what is left of the dent
	double TakeLeast = 0.004;    // and at least this (m)
	// The hammer on its own takes this share of a tap's work (the person, 2026-12-03: "slow down panel beating
	// with the hammer in order to make the panel beating kit worth the upgrade"); the kit's dollies multiply it
	// back up (its boost "dent", x3: a little quicker than the hammer used to be).
	double HammerAlone = 0.4;
	double InTime = 1.5;         // an in-time tap takes this many times as much
	double StreakAdd = 0.15;     // and this much more again for each in-time tap in a row before it
	int StreakMost = 4;
	double Done = 0.006;         // a dent shallower than this (m) is out
	double FinishLeft = 0.02;    // a panel with less than this (m) left in all its dents finishes itself
	double Reach = 0.15;         // a tap meets a dent within its radius and this (m)
	double Thud = 0.10;          // a dent this deep (m) or more thuds; the ring rises as it comes out
	// Bends.
	double PressTake = 0.26;     // a pump of the bench press's handle
	double RamTake = 0.18;       // a pump of the portable ram
	double JackRate = 0.35;      // a second, the jack held against it
	double WinchRate = 0.3;      // a second, at WinchFull of pull ...
	double WinchLeast = 2500;    // ... nothing below this (N, a slack cable)
	double WinchFull = 12000;
	double SmallKg = 45;         // a loose part this light or lighter goes in the press or under the ram
	double BendLeast = 0.02;     // less bent than this is straight
	// Bends dealt: an old wreck's (each bendable part's chance at age 1, by its weight) and a knock's.
	double WreckChance = 0.35;
	double WreckFrom = 0.6;      // a truck younger than this (Age 0..1) comes with nothing bent
	double KnockBendFrom = 0.06; // a dent deeper than this (m) on a bendable part bends it ...
	double KnockBendFull = 0.10; // ... by this much more for a full bend
	double BendBow = 0.09;       // a full bend drawn this far (m) at its worst end
	// The track rod.
	double PullAt1 = 0.12;       // a fully bent rod pulls her steering this share of full lock (to her left)
	double RodKnock = 0.07;      // a knock this deep (m) low at her front bends it fully
	double RodWreck = 0.5;       // an old wreck's chance at age 1
	// Worth: a part's share of its value lost to dents (all of them, DentsFull m deep in all) and bends.
	double DentWorth = 0.3, DentsFull = 0.3, BendWorth = 0.4;
};
const RepairTuning& Tune();

// ---- the hammer ----

// One player's hammer: when they last tapped and their streak in time (the owner's machine).
struct Hammer
{
	double Last = -1e9;    // s
	int Streak = 0;
	bool bHeld = false;
	double HeldSince = 0;
};
// The button this frame (Now in s): a tap or none. A click: a tap unless too soon after the last; in
// time if Beat after it. Held: a steady tap every HoldEvery (the first on the click). Returns the tap's
// strength (1 a plain tap, more in time), or 0 for no tap this frame. bInTime says which.
double Swing(Hammer& H, double Now, bool bClicked, bool bHeld, bool* bInTime = nullptr);

// What a tap did.
struct TapResult
{
	bool bHit = false;       // it met a dent
	int Dent = -1;           // which (before any was taken out)
	double Took = 0;         // m
	double Tone = 1;         // 0 a dull thud (deep) .. 1 a clean ring (flat metal)
	bool bDentOut = false;   // that dent is out (the ding)
	bool bPanelDone = false; // the panel finished (every dent out)
};
// A tap of strength Strength at At (the part's own frame, m) on a finish. Never deepens anything,
// never touches the chips.
// Kit: what the tools at hand make of it (Tune().HammerAlone times the panel beating kit's boost; 1 the
// plain sums).
TapResult Tap(DeadIronWorkshop::PartFinish& F, const V3& At, double Strength, double Kit = 1.0);
// The dent nearest At that a tap there meets (-1 none).
int DentAt(const DeadIronWorkshop::PartFinish& F, const V3& At);
// What is left in all its dents (m), and how many are still in.
double DentLeft(const DeadIronWorkshop::PartFinish& F);
int Dented(const DeadIronWorkshop::PartFinish& F);
// A dent tapped out stays in the list (at Depth 0) while the paint chipped off round it is off, so the
// chips stay; this drops the ones out and covered.
void Tidy(DeadIronWorkshop::PartFinish& F);
// The tone of a dent this deep: 0 a thud .. 1 a ring.
double ToneOf(double Depth);
// For the hammer's marks: how much of a dent is left as a share of a deep one (0..1).
double DentShare(double Depth);

// ---- bends ----

// Whether a part bends (bumpers, doors, the grille, bonnet, wings, bed sides, tailgate).
bool Bendable(const std::string& Part);
// How likely an old wreck's bend falls on it (bumpers and doors most).
double BendWeight(const std::string& Part);
// What straightened it: each is forgiving, and stops at straight.
enum class EPull : uint8_t { Winch, Jack, Press, Ram };
struct PullResult
{
	double Took = 0;
	bool bStraight = false;   // it reached straight this time (the clunk)
};
// Takes Amount of bend off (clamped: never past straight). Bend less than BendLeast is straight.
PullResult Straighten(DeadIronWorkshop::PartFinish& F, double Amount);
// How much a pull takes: Winch: over Dt at Tension (N); Jack: over Dt held; Press, Ram: one pump.
double PullAmount(EPull How, double Dt = 0, double Tension = 0);
// Whether a loose part this heavy goes in the bench press or under the portable ram.
bool SmallEnough(double Kg);
// An old wreck's bends: for each part, a bend (0 none). Age 0..1.
std::vector<double> DealBends(const std::vector<std::string>& Parts, double Age, int Seed);
// How bent a knock this deep leaves a part (0 none: not bendable, or too light a knock).
double BendFromKnock(const std::string& Part, double Depth);
// A bend drawn: a wide, flat-floored push in at one end of the part (its own frame), pressed with its
// dents (Sim/Condition Press). Empty if straight.
std::vector<DeadIronCondition::Dent> BendDents(const DeadIronCondition::PartGeom& G, double Bend, int Seed);

// ---- the track rod ----

inline const char* TrackRodSlot() { return "trackRod"; }
inline const char* TrackRodFault() { return "bent"; }
// Her steering pulled by a rod this bent (a share of full lock; negative: to her left).
double SteerPull(double Bent);
// How bent a knock leaves her track rod: one low (below 0.8 m) at her front (her design frame:
// forward -z; Front her front axle's z), into her from ahead or below.
double RodFromKnock(const DeadIronCondition::Knock& K, double Front);
// An old wreck's track rod (0 straight).
double DealRod(double Age, int Seed);

// ---- worth ----

// A part's worth as a share of a good one's, for its dents and bends (1 straight and flat).
double Worth(const DeadIronWorkshop::PartFinish& F);
} // namespace DeadIronRepair
