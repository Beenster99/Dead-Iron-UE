// MUD FLUNG OFF THE TYRES: how much a turning tyre's tread lets go each step, globs and fine spray. Plain
// C++17, no Unreal headers (Docs/Mud.md). What happens to it after (where on the tread it leaves, its
// flight, what it strikes, the splat on a truck's coat) is the Niagara system's: Tools/mud/niagara_mud.hlsl.
//
// Frame: the sim's world frame, metres, y up.
//
// Each wheel carries mud on its tread (Load, 0 clean .. 1 caked in the tread and on the rubber): it picks
// mud up rolling through soft ground (more on softer, more again spinning), and lets it go when the turn
// slings it harder than mud sticks: the tread's pull outward (w² r) against the mud's hold (about two to
// three g, less when watery). So a tyre rolling slowly through a bog comes out caked, and flings it all
// off as she speeds up on the track; a tyre spinning in a bog throws a stream of it, and tears more
// straight up from the ground under it. Drawing only: every machine counts its own from what it draws.
#pragma once

#include "Vehicle/VecMath.h"

#include <cstdint>
#include <unordered_map>

namespace DeadIronSim
{
struct FMudFlingConfig
{
	double PickUp = 0.35;       // load a metre of tread rolled through bog picks up (less on firmer)
	double PickSlip = 0.6;      // and a metre of tread spun over it (slip)
	double SoftFrom = 0.12;     // no mud on ground firmer than this (softness, 0 hard .. 1 bog)
	double SoftFull = 0.75;     // and the most from this
	double HoldG = 2.6;         // g that sticky mud holds against (w² r); watery mud
	double HoldWetG = 1.2;      //   holds this
	double LetGo = 2.5;         // load let go a second per unit of (pull over hold - 1)
	double MostLetGo = 6.0;     //   at most, or MostLetGoSpin x its spin (rad/s), whichever is more: well over the hold,
	double MostLetGoSpin = 1.0; //   mud is gone within a turn or so, so a faster wheel clears its tread as often as it
	                            //   turns and the mud thrown goes up with its speed (the person's rule 1, 14 Dec 2026:
	                            //   "mud sprays are proportional to wheel speeds"); until then it was capped at 6 a second
	double Tear = 0.10;         // load torn straight from the ground a second per m/s of slip (spinning in the bog)
	double GlobsPerLoad = 90;   // globs in a whole load of mud
	double SpecksPerLoad = 1100; // and flecks of spray (700 in 0.11)
	double WashDepth = 0.15;    // m of water over the foot that washes the tread (and throws only spray)
	double WearOff = 0.08;      // load a metre of tread rolled on firm ground rubs off (packed grooves clear)
	// The mud pressed down into the grooves (Packed, 0..1): the 0.17.0 playtest (the person, 15 Dec 2026: "it doesn't
	// collect in the treads") found the treads clean, as a fast wheel slings its loose load clean within a turn. Mud
	// pressed into the bottom of the grooves isn't slung: it is held by the groove's walls, not by sticking to the
	// rubber, and stays until water washes it out or firm ground slowly wears it out. So the grooves fill rolling
	// through soft ground and stay filled, at any speed; the loose load on top is what flies (rule 1).
	double PackIn = 0.12;       // packed a metre of tread rolled through bog (about 12 m of bog to fill the grooves: 16 Dec, the person
	                            // wants "VERY muddy" treads after a bog; at 0.06 a 38 m drive left them 0.6 full)
	double PackSpin = 0.1;      //   and a metre spun over it
	double PackWear = 0.004;    // worn out a metre rolled on firm ground (about half gone in 170 m of hard track)
	// Past full grooves, wet mud keeps building over the lugs' tops (Caked, 0..1, a lug's depth more of mud): the
	// person, 16 Dec 2026, "it can get real bad when wet" (their picture: a tyre wrapped in a thick smooth layer of wet
	// mud, no tread left to see). It builds only on full grooves, in wet soft ground; sticky stuff, so only a wheel
	// turning well past the mud's hold slings it, water washes it and firm ground wears it off faster than the packing.
	double CakeIn = 0.05;       // caked a metre of tread rolled through a wet bog over full grooves (about 20-30 m)
	double CakeWetFrom = 0.6;   //   none drier than this (FMudThrown's Wet), all from CakeWetFull
	double CakeWetFull = 0.85;
	double CakeWear = 0.02;     // worn off a metre rolled on firm ground (about half gone in 35 m)
	double CakeSling = 0.4;     // slung off a second per unit of (pull over twice the hold - 1)
};

// What a wheel's tread let go in a step, for the GPU to throw (Count): globs and flecks of spray, how wet the
// mud is (0..1) and the share of it torn straight from the ground (it leaves at the ground).
struct FMudThrown
{
	int Globs = 0, Specks = 0;
	double Wet = 0, Early = 0;
};

struct FMudWheelIn
{
	int64_t Id = 0;        // the same wheel every frame (her index and the wheel's)
	V3 Hub;                // m, world
	V3 Up{0, 1, 0};        // the wheel's up (square to its axle: her up)
	V3 Forward{0, 0, -1};  // the way it rolls forward (square to its axle, along the ground)
	V3 HubVel;             // m/s, world
	double Radius = 0.4;   // m
	double Width = 0.25;   // m
	double Spin = 0;       // rad/s, + rolling forward
	bool bContact = false;
	double Soft = 0;       // the ground's softness at its foot
	double Water = 0;      // m of water over its foot
};

// A wheel turning through a ford (the person: "cleaning of mud through the fords"): every part of it that dips
// under the water line on its way round is washed, so its coat (niagara_mud.hlsl's wheel tile) is washed from its
// tread in, as far in from its round as the water stands at its foot (Under, a share of its radius: its rim's dish,
// inside about half of it, only in deep water). Turning, the water scrubs it off in a couple of seconds; standing in
// it, only soaks it off slowly. Wash: the share of its coat there taken off this step.
struct FMudFordWash
{
	double Under = 0; // 0..1 of its radius, from its round in
	double Wash = 0;  // 0..1 this step
};
FMudFordWash MudFordWash(double WaterDepth, double Radius, double Spin, double Dt);

struct FMudFlingStats
{
	int Thrown = 0, Globs = 0; // since the last TakeStats
};

class FMudFling
{
public:
	explicit FMudFling(const FMudFlingConfig& InConfig = FMudFlingConfig());

	/**
	 * One wheel for one step: picks mud up, lets it go. Returns how many globs and flecks of spray its tread
	 * let go this step, for the Niagara system to throw, fly and splat (Docs/Mud.md: the flung mud is the GPU's).
	 */
	FMudThrown Wheel(const FMudWheelIn& W, double Dt);

	/** Mud on a wheel's tread (0..1): the loose load (what flies) or the grooves' packing, whichever is more. */
	double Load(int64_t Id) const;
	/** The loose load alone, and the grooves' packing alone (0..1). */
	double Loose(int64_t Id) const;
	double Packed(int64_t Id) const;
	/** Wet mud built over its lugs' tops past full grooves (0..1, a lug's depth of it). */
	double Caked(int64_t Id) const;
	/** Forgets wheels not seen by Wheel() since the last call (a truck gone). */
	void ForgetUnseen();

	FMudFlingStats TakeStats() { FMudFlingStats S = Stats; Stats = FMudFlingStats(); return S; }
	const FMudFlingConfig& Config() const { return Cfg; }

private:
	struct FTread
	{
		double Load = 0;
		double Packed = 0;
		double Caked = 0;
		double OwedGlobs = 0, OwedSpecks = 0;
		bool bSeen = false;
	};
	FMudFlingConfig Cfg;
	std::unordered_map<int64_t, FTread> Treads;
	FMudFlingStats Stats;
};
} // namespace DeadIronSim
