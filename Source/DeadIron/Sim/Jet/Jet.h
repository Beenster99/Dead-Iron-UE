// The jet out of a sandblaster's nozzle or a spray gun's cap, as particles, plain C++17 (drawn by
// Source/DeadIron/Jet/DIJetFx; Docs/Workshop.md). Cosmetic: what a job covers is the workshop's
// Coverage, this is what you see and what makes it feel like a jet.
//
//   Grit: a tight, fast cone of streaks; where it meets the surface it ricochets off weakly and turns
//         to dust: slow puffs that spread, drift down and fade, and a fine haze that hangs.
//   Paint: a wider fan of fast droplets that stick where they land (gone), with a little bounce-back
//         mist in the paint's colour that drifts off.
//   Oil:   the penetrating oil can's spray out of its thin straw (the person, 1 Dec 2026): a narrow, wet
//         jet of amber droplets that droops as it goes, sticks where it lands, a fine mist off it.
//   Water: the pressure washer's pointed nozzle (Docs/Washer.md; Dead Iron's washJet: a fast narrow jet):
//         a very tight, very fast stream of droplets that shatters where it meets the surface into a
//         spray thrown back off it and a cloud of mist that billows, hangs and drifts; a little mist
//         comes off the stream along its way too.
//
// Units: cm, seconds, any frame with +z up (the world's). Deterministic for a seed, so it's tested.
#pragma once

#include <cstdint>
#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronJet
{
using DeadIronSim::V3;

enum class EJet : uint8_t { Grit, Paint, Oil, Water };
// Haze: the blaster's cloud (the person, 0.11.0: "there is no dust or air pushing dust (as per the movie)"):
// fine dust the air blast drives out along the surface from where the grit lands, that billows, hangs and
// drifts, and is pushed again by the air wherever the stream passes through it.
enum class EBit : uint8_t { Streak, Dust, Mist, Haze };

struct JetTuning
{
	double Rate = 0;          // streaks a second while firing
	double Speed = 0;         // cm/s out of the nozzle
	double Cone = 0;          // half angle, radians
	double Reach = 0;         // cm a streak flies if it meets nothing
	double Size = 0;          // a streak's width, cm
	double Restitution = 0;   // grit: how much speed it keeps off the surface
	double PuffChance = 0;    // a hit turning to a dust or mist puff
	double PuffSize = 0;      // cm at birth; puffs grow
	double PuffGrow = 0;      // cm/s
	double PuffLife = 0;      // s
	double PuffDrag = 0;      // 1/s
	double PuffFall = 0;      // cm/s^2 (negative: it rises)
	int MaxStreaks = 0, MaxPuffs = 0;
	double Gravity = 49;      // cm/s^2 on a streak in flight (grit and paint: barely, they're fast)
	double TrailMist = 0;     // water: mist puffs shed along the stream, per streak per second
	// Grit's haze (EBit::Haze): a hit's chance of a cloud, blown out along the surface at HazeSpeed, its size
	// at birth and growth, how long it hangs; and the air in the stream pushing dust and haze it passes (cm/s^2).
	double HazeChance = 0, HazeSpeed = 0, HazeSize = 0, HazeGrow = 0, HazeLife = 0, HazeDrag = 1.0;
	double AirPush = 0;
	static JetTuning Grit();
	static JetTuning Paint();
	static JetTuning Oil();
	static JetTuning Water();
	static JetTuning Of(EJet Kind);
};

struct Bit
{
	EBit Kind = EBit::Streak;
	V3 P, V;
	double Age = 0, Life = 1, Size = 1;
	double Alpha() const;
};

// The surface the jet meets this frame: a plane through At facing N, which a streak crosses when it
// gets there (within Radius of At). bHit false: nothing there, streaks fly out to their reach.
struct JetSurface
{
	bool bHit = false;
	V3 At, N = V3(0, 0, 1);
	double Radius = 30;
};

class Jet
{
public:
	explicit Jet(EJet Kind = EJet::Grit, uint32_t Seed = 1);
	EJet Kind() const { return Type; }
	JetTuning T;
	// The floor's height (dust and drips settle on it).
	double FloorZ = -1e9;

	// One frame: the nozzle's place and way, whether it's firing, what's in front of it, then
	// everything in the air moved on Dt.
	void Step(double Dt, const V3& Nozzle, const V3& Dir, bool bFiring, const JetSurface& S);
	const std::vector<Bit>& Bits() const { return All; }
	int Streaks() const { return NStreaks; }
	int Puffs() const { return int(All.size()) - NStreaks; }
	bool Idle() const { return All.empty(); }

	// For the tests: how many streaks met the surface, and how many came off it as puffs.
	long Hits = 0, Puffed = 0;

private:
	EJet Type;
	uint32_t Rng;
	double Owed = 0;
	int NStreaks = 0;
	std::vector<Bit> All;
	double Rand();          // 0 .. 1
	V3 InCone(const V3& Dir, double Half);
	void Puff(std::vector<Bit>& Into, const V3& At, const V3& N, const V3& In);
};
} // namespace DeadIronJet
