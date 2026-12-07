// MUD FLUNG OFF THE TYRES: globs and fine spray that a turning tyre picks up in soft ground and slings
// off its tread, along the tread's own way at the moment it lets go. Plain C++17, no Unreal headers
// (Docs/Mud.md). Takes over from Sim/Ground/MudThrow (Dead Iron's clods thrown straight back).
//
// Frame: the sim's world frame, metres, y up.
//
// Each wheel carries mud on its tread (Load, 0 clean .. 1 caked in the tread and on the rubber): it picks
// mud up rolling through soft ground (more on softer, more again spinning), and lets it go when the turn
// slings it harder than mud sticks: the tread's pull outward (w² r) against the mud's hold (about two to
// three g, less when watery). So a tyre rolling slowly through a bog comes out caked, and flings it all
// off as she speeds up on the track; a tyre spinning in a bog throws a stream of it.
//
// Mud lets go round the tread, soonest where it has just left the ground, and each bit leaves with the
// tread's own velocity there (her hub's, plus the turn's w x r: up and back behind a forward-rolling tyre,
// forward over its top), a little outward and to the sides. Two kinds:
//  - globs (1.5 to 7 cm): heavy, little slowed by the air, the most of it in a bog; they splat and stay;
//  - spray (3 to 12 mm): fine and many, slowed quickly, more of it in wetter, looser mud and water.
// Each flies under gravity and air drag until it strikes a truck (FMudBody: her coat gets a splat) or the
// ground (landing hard on mud it splashes a few flecks back up, which spatter her sides low down).
// Drawing only: every machine flings its own from what it draws of each wheel.
#pragma once

#include "Mud/MudBody.h"
#include "Vehicle/VecMath.h"

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace DeadIronSim
{
struct FMudFlingConfig
{
	int Globs = 700;            // globs flying at most (a pool, used again)
	int Specks = 3000;          // and spray
	double Life = 3.0;          // s the longest a bit flies
	double PickUp = 0.35;       // load a metre of tread rolled through bog picks up (less on firmer)
	double PickSlip = 0.6;      // and a metre of tread spun over it (slip)
	double SoftFrom = 0.12;     // no mud on ground firmer than this (softness, 0 hard .. 1 bog)
	double SoftFull = 0.75;     // and the most from this
	double HoldG = 2.6;         // g that sticky mud holds against (w² r); watery mud
	double HoldWetG = 1.2;      //   holds this
	double LetGo = 2.5;         // load let go a second per unit of (pull over hold - 1)
	double MostLetGo = 6.0;     //   at most
	double Tear = 0.10;         // load torn straight from the ground a second per m/s of slip (spinning in the bog)
	double GlobsPerLoad = 90;   // globs in a whole load of mud
	double SpecksPerLoad = 1100; // and flecks of spray (700 in 0.11)
	double GlobMin = 0.01, GlobMax = 0.045;   // m (0.015 to 0.07 until 0.11: "large globs, not fine spray")
	double SpeckMin = 0.003, SpeckMax = 0.012; // m
	double Drag = 0.0022;       // quadratic air drag: dv/dt = -Drag |v| v / size
	double WashDepth = 0.15;    // m of water over the foot that washes the tread (and throws only spray)
	double Shoulder = 0.35;     // the outward fan off a tyre's shoulders, a share of the tread's speed at its edge
	double WrapShare = 0.8;     // of a clod striking the edge of her side, the size that wraps round onto the side
	double SplashFrom = 3.0;    // m/s: mud landing harder than this on mud splashes back up
	double SplashGlob = 2.0;    //   flecks a glob throws up (on average)
	double SplashSpeck = 0.3;   //   and the chance a fleck of spray throws one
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

struct FMudBit
{
	V3 Pos, Vel;
	double Size = 0;
	double Life = 0;   // s left; 0: not flying
	float Wet = 0.5f;
	int Body = -1;     // the body it came off (-1 none; -2 a splash off the ground; -3 washed off: sticks to nothing)
};

struct FMudFlingStats
{
	int Thrown = 0, Struck = 0, Landed = 0; // since the last TakeStats
};

class FMudFling
{
public:
	explicit FMudFling(const FMudFlingConfig& InConfig = FMudFlingConfig(), uint32_t Seed = 1);

	/** One wheel for one frame: picks mud up, lets it go. `Body` is the index of her FMudBody in Step's list (-1 none). */
	void Wheel(const FMudWheelIn& W, double Dt, int Body = -1);

	/**
	 * Moves every bit on by Dt. One whose path strikes a body (its shape, in her frame) leaves its splat on
	 * her coat and is gone; one that meets the ground (`Ground(x, z)`, m) is gone.
	 */
	void Step(double Dt, const std::function<double(double, double)>& Ground, const std::vector<FMudBody*>& Bodies);

	/**
	 * Mud knocked off a truck by the pressure washer's jet (Docs/Washer.md): a bit at Pos (world) going Vel,
	 * a glob or a speck. It falls and is gone where it lands: it sticks to nothing (not back on her) and
	 * doesn't splash.
	 */
	void Shed(const V3& Pos, const V3& Vel, bool bGlob, double Wet = 1.0);

	/** Mud on a wheel's tread (0..1). */
	double Load(int64_t Id) const;
	/** Forgets wheels not seen by Wheel() since the last call (a truck gone). */
	void ForgetUnseen();

	const std::vector<FMudBit>& Globs() const { return GlobPool; }
	const std::vector<FMudBit>& Specks() const { return SpeckPool; }
	int GlobsFlying() const { return GlobLive; }
	int SpecksFlying() const { return SpeckLive; }
	FMudFlingStats TakeStats() { FMudFlingStats S = Stats; Stats = FMudFlingStats(); return S; }
	const FMudFlingConfig& Config() const { return Cfg; }

private:
	struct FTread
	{
		double Load = 0;
		double OwedGlobs = 0, OwedSpecks = 0;
		double Angle = 0; // where on the tread the next lot leaves (spreads the bits round)
		bool bSeen = false;
	};
	double Random();
	void Throw(const FMudWheelIn& W, FTread& T, bool bGlob, double Wet, double Early, int Body);
	void StepPool(std::vector<FMudBit>& Pool, int& Live, bool bGlob, double Dt, const std::function<double(double, double)>& Ground,
		const std::vector<FMudBody*>& Bodies);

	FMudFlingConfig Cfg;
	std::vector<FMudBit> GlobPool, SpeckPool;
	int NextGlob = 0, NextSpeck = 0, GlobLive = 0, SpeckLive = 0;
	std::unordered_map<int64_t, FTread> Treads;
	struct FSplash
	{
		V3 Pos, Vel;
		float Wet;
	};
	std::vector<FSplash> Splashes;
	FMudFlingStats Stats;
	uint32_t State;
};
} // namespace DeadIronSim
