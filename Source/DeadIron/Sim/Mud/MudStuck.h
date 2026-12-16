// MUD THAT STICKS WHERE IT STRIKES, AND ITS STREAK. Plain C++17, no Unreal headers (Docs/Mud.md).
//
// The person's rules (14 Dec 2026): mud hits and sticks to whatever it meets (another truck, a building's
// wall, a post), and mud has velocity, so a blob striking a face at a slant leaves a streak, not a round
// patch. Two parts here:
//
//  - MudStreak: the streak a bit of flung mud leaves where it strikes a face, from its velocity relative to
//    that face (the face's own movement taken off: a truck's own mud strikes her at its speed less hers).
//    The part of the velocity into the face flattens it (a wider blot the harder it hits); the part along
//    the face slides it on, a thin tail that thickens to the blob where it stops (head at the far end, the
//    way it was going, as in the person's reference picture mud/side_track.png). The Niagara system lays the
//    same streak on the trucks' coats (Tools/mud/niagara_mud.hlsl, "Its streak"): keep the two the same.
//
//  - FMudStuck: the splats on everything that is not a truck or the ground (walls, posts, the shed, fences,
//    a parked trailer without a coat), as the game draws them (deferred decals, ADIFlungMud). A strike close
//    to one already there thickens it rather than adding another; they dry over time and the rain washes
//    those open to the sky; the oldest go first past the most kept.
//
// Units: cm and cm/s (Unreal's), any right-handed or left-handed frame (only dots and lengths are used).
#pragma once

#include "Vehicle/VecMath.h"

#include <cstdint>
#include <vector>

namespace DeadIronSim
{
// What kind of bit it was (niagara_mud.hlsl's DIState.y): 0 a clod, 1 a glob, 2 spray.
enum class EMudBit : int
{
	Clod = 0,
	Glob = 1,
	Spray = 2,
};

struct FMudStreak
{
	V3 Along;            // the way it slid along the face (unit, in the face); (0,0,0) for a plain blot
	double BlotCm = 1;   // the blob's radius where it stops (cm)
	double LengthCm = 0; // how far it slid from where it struck to the middle of that blob (cm)
	double TailCm = 0.5; // the tail's half width where it struck (cm): it thickens to the blob
};

namespace MudStreakConfig
{
// Slide: LengthCm = Slide x (speed along the face, m/s)^2 x the kind's share, at most MostCm. Wet mud on
// painted steel slows at about 3.5 g as it slides (v^2 / 2a: 1.4 cm per (m/s)^2): at 3 m/s a glob slides ~10 cm,
// at 6 m/s ~40 cm, past 8 m/s the longest. (0.35 until 0.17.0, whose streaks were dabs a few cm long: "they do
// not streak given the velocity and direction in which they hit the body".)
constexpr double Slide = 1.4;
constexpr double MostCm = 80.0;
constexpr double ClodShare = 0.5;  // heavy clods mostly stop where they land
constexpr double GlobShare = 0.8;
constexpr double SprayShare = 1.0;
constexpr double FromMs = 0.5;     // under this along the face it is a plain blot
} // namespace MudStreakConfig

/**
 * The streak a bit of mud SizeCm across (its diameter) leaves striking a face whose outward normal is Normal,
 * at velocity VelRel (cm/s) relative to that face.
 */
FMudStreak MudStreak(const V3& VelRel, const V3& Normal, double SizeCm, EMudBit Kind);

struct FMudStuckConfig
{
	int Most = 4000;             // splats kept at most, everything (the oldest go first)
	int MostOffTrucks = 768;     // of them on walls, posts and the rest (the oldest of those go first)
	int MostOnATruck = 900;      // not fans, on any one truck (past it, her smallest, thinnest splat goes: the new ones show)
	int MostFansAWheel = 240;    // streaks fanned from any one of her wheels (past it, that wheel's oldest fan goes: each
	                             // arch keeps its own, not only the one that threw last)
	double FanGapCm = 5.0;       // a fan whose blob falls this close to one already there from the same wheel
	                             // isn't laid (separate lines radiating from the wheel, not one smeared band)
	double TruckMergeCm = 2.0;   // on a truck: closer than this (+ half its blob) thickens it (her panels are close
	                             // to her wheels and struck over and over: 6 cm merged them into blotches)
	double MergeCm = 6.0;        // a strike's blob this close to a splat's on the same surface thickens it
	double DrySeconds = 900.0;   // wet to dry in about 15 minutes in the open (drying 1)
	double RainWashSeconds = 480.0; // a full coat washed off a face open to the sky in about 8 minutes of heavy rain
	double GoneThick = 0.03;     // thinner than this and it's gone
	double Resend = 0.03;        // a change in thick or wet bigger than this is drawn again
};

/** One strike on something that is not a truck or the ground. */
struct FMudStrike
{
	V3 At;                       // where it struck (cm, world)
	V3 Normal{0, 0, 1};          // the face, looking out at the bit
	V3 VelRel;                   // its velocity relative to the face (cm/s)
	double SizeCm = 1;           // the bit's own size (diameter, cm)
	EMudBit Kind = EMudBit::Spray;
	uint64_t Surface = 0;        // what it struck (the game's component), so splats merge only on the same thing
	bool bOpen = true;           // open to the sky (rain washes it)
	double Wet = 1;              // how wet the mud was (0..1)
	uint64_t Truck = 0;          // on a truck (the game's id for her), else 0: At, Normal and VelRel are then in the
	                             // struck part's own frame, which moves with her
	double HeightM = 0;          // on a truck: how high up her it struck (m above her ground line), for her washing bands
	double DepthCm = 0;          // how far its decal reaches either side of the face (0: the game's own default)
	bool bFan = false;           // a streak fanned from a wheel: never merged, its own share of her most
	int Wheel = 0;               // a fan: which of her wheels threw it (its share is that wheel's)
	bool bBlobFirst = false;     // drawn with its blob where it struck and its tail running on (else blob at its end)
	double BlotCm = 0;           // when set, its blob's radius (cm), not the bit's own splat's
};

/** One splat kept on a surface. */
struct FMudSplat
{
	int Id = 0;
	V3 At;                       // where it struck (cm, world): the streak's start
	V3 Normal{0, 0, 1};
	V3 Along;                    // the streak's way (unit, in the face), or any direction in the face for a blot
	double LengthCm = 0;         // the streak, from At to its blob's middle
	double BlotCm = 1;           // the blob's radius
	double TailCm = 0.5;
	double Thick = 0;            // 0..1
	double Wet = 1;              // 0 dry crust .. 1 wet slick
	double Seed = 0;             // 0..1, its own ragged edge
	double Age = 0;              // s
	uint64_t Surface = 0;
	uint64_t Truck = 0;          // on a truck: hers (At etc. in the struck part's own frame)
	double HeightM = 0;
	double DepthCm = 0;
	bool bFan = false;
	int Wheel = 0;
	bool bBlobFirst = false;
	bool bOpen = true;
	bool bDirty = true;          // changed since the game last drew it
	double SentThick = -1, SentWet = -1;
	V3 Head() const { return At + Along * LengthCm; }
};

class FMudStuck
{
public:
	explicit FMudStuck(const FMudStuckConfig& InConfig = FMudStuckConfig());

	/** A strike: a new splat, or one close by on the same surface thickened. Returns that splat's Id. */
	int Add(const FMudStrike& S);
	/**
	 * Time passing: drying (Drying 0 none, e.g. in heavy rain, .. 1 a dry day, more in sun and wind), Rain
	 * (0..1, the weather's) wetting and washing the splats open to the sky. Splats washed thin are dropped.
	 */
	void Step(double Dt, double Rain, double Drying);
	/**
	 * A truck washed by height (a ford, the rain on her: her wet bands, 25 cm each from her ground line): every
	 * splat on her from LoM to HiM up her keeps Keep of its mud (0 all gone .. 1 none washed), and is soaked.
	 */
	void WashTruck(uint64_t Truck, double LoM, double HiM, double Keep);
	/** One splat washed (the pressure washer's jet on it): keeps Keep of its mud, soaked. */
	void WashSplat(int Id, double Keep);
	/** Every splat on one surface gone (it was taken away or washed by hand). */
	void ClearSurface(uint64_t Surface);
	void Clear();

	const std::vector<FMudSplat>& Splats() const { return Kept; }
	/** The splats whose look changed by more than Resend since last marked sent; marks them sent. */
	std::vector<int> TakeDirty();
	/** Ids dropped since the last call (washed off, or the oldest past Most). */
	std::vector<int> TakeRemoved();
	const FMudSplat* Find(int Id) const;
	int Added() const { return AddedCount; }
	int Merged() const { return MergedCount; }
	int Crowded() const { return CrowdedCount; }
	const FMudStuckConfig& Config() const { return Cfg; }

private:
	FMudStuckConfig Cfg;
	std::vector<FMudSplat> Kept; // oldest first
	std::vector<int> Removed;
	int NextId = 1;
	int AddedCount = 0, MergedCount = 0, CrowdedCount = 0;
	uint32_t SeedState = 12345u;
};
} // namespace DeadIronSim
