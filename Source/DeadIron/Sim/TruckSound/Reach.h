// HOW FAR EACH KIND OF SOUND CARRIES (Docs/Sound.md "How far sounds carry"): every sound placed in the world plays
// through one of these, full within Inner, falling away (Unreal's NaturalSound, -60 dB at the edge) to silence at
// Inner + Falloff and beyond. Before these, the recorded one-offs (the gear lever, the tools, a knock) were played with
// no distance at all and were heard all over the estate (0.5.2: "a gear change from 200 yards").
// Plain C++: SimTest/TruckSound checks the ranges; Game/DISoundReach makes them Unreal's.
#pragma once

#include <cstdint>

namespace DeadIronSim
{
enum class EReach : uint8_t
{
	Cab,      // her cab's controls: the gear lever, switches, levers
	Hand,     // what a hand does: a clink, a ratchet's click, a part put down, a primer's stroke, a probe
	Tool,     // the louder tools: the sandblaster and spray gun, the jack, a hammer on a dent
	Machine,  // a small engine: the work lights' generator
	Ground,   // her tyres, springs and body on the ground
	Loud,     // a bang: a knock, a hook going on, a crack, the hoist and the winch
	Engine,   // her running engine, its pipes and her starter
	Count,
};

struct FReach
{
	double Inner = 1;     // m: full volume within
	double Falloff = 10;  // m beyond Inner over which it dies away
	double Silent() const { return Inner + Falloff; }
};

const FReach& ReachOf(EReach R);
const char* ReachName(EReach R);
// How loud it is at a distance, 0..1 (1 within Inner; Unreal's NaturalSound: -60 dB at the edge; 0 beyond).
double HeardAt(EReach R, double Metres);
} // namespace DeadIronSim
