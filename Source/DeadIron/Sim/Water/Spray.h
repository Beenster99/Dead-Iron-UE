// SPRAY AND SPLASH (water stage W3, Docs/Water.md): the water a truck or a player throws about, as drops
// that fly and fall and puffs of mist. Plain C++17. After Dead Iron's view/waterSpray.ts (the PC's look,
// CONFIG.splash.pc) at 64766a9, built the way thrown mud is (Sim/Ground/MudThrow): drawing only, every
// machine throws its own from what it draws of each wheel (replicated already), nothing is felt.
//
// What throws it:
//   Wheel  a tyre turning through water: drops off its tread up and back, more and higher the faster it
//          goes and the deeper it runs, more again when it spins; a fan of mist with them.
//   Plunge a wheel or a body arriving in water fast: one burst, a crown of drops and a cloud of mist.
//   Bow    a bow wave breaking against her front: sheets of drops thrown forward and out to each side.
//   Drip   water running off her after she has come out: drops falling straight down from under her.
// A drop that falls back onto water is gone with a small splash (OnLand: the ripples' Drop); onto the
// ground it is just gone.
//
// Frame: the sim's, metres, y up.
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronSim
{
struct FWaterSprayConfig
{
	int Count = 2400;               // drops at most (a pool, used again)
	int MistCount = 220;            // mist puffs at most
	double WheelRate = 140.0;       // drops a second per (m/s through the water) at a tyre running 30 cm deep
	double SpinRate = 90.0;         // drops a second more per (m/s of spin) in water
	double PlungeDrops = 60.0;      // drops in a plunge at 1.4 m/s (Dead Iron's plunge)
	double PlungeFrom = 1.0;        // m/s into the water before it plunges
	double BowRate = 220.0;         // drops a second per (m of bow wave over 12 cm) per (m/s)
	double BowFrom = 0.12;          // m: a bow wave higher than this breaks white (Dead Iron's foamFrom)
	double DripRate = 70.0;         // drops a second from under a truck just out of the water
	double MistShare = 0.07;        // mist puffs a drop (Dead Iron's)
	double Life = 1.1;              // s a drop flies at most
	double MistLife = 1.1;          // s a puff lives
	double SizeMin = 0.02, SizeMax = 0.075;   // m (Dead Iron's PC drops)
	double MistSizeMin = 0.2, MistSizeMax = 1.2;
	double Drag = 0.25;             // 1/s air drag on a drop
	double MistDrag = 2.2;          // 1/s on mist
	double MistRise = 0.25;         // m/s mist rises
};

struct FWaterDrop
{
	V3 Pos, Vel;
	double Size = 0;
	double Life = 0;   // s left; 0: not flying
};

struct FMistPuff
{
	V3 Pos, Vel;
	double Age = 0, Life = 0, Strength = 0;
	bool Live() const { return Age < Life; }
	double Size(const FWaterSprayConfig& C) const { return C.MistSizeMin + (C.MistSizeMax - C.MistSizeMin) * (Life > 0 ? Age / Life : 1.0); }
};

class FWaterSpray
{
public:
	explicit FWaterSpray(const FWaterSprayConfig& InConfig = FWaterSprayConfig(), uint32_t Seed = 1);

	// A tyre in water this frame: where its tread leaves the water (At, on the surface), her forward (unit,
	// level), the wheel's velocity over the ground (m/s), how deep the water is over its foot, how fast it spins.
	void Wheel(const V3& At, const V3& Forward, const V3& Vel, double Depth, double Slip, double Dt);
	// Something arriving in water at Speed m/s (down and along): a burst at At, Radius m across.
	void Plunge(const V3& At, const V3& Vel, double Radius);
	// Her bow wave breaking: its crest at At (on the surface), across her front Width m, along Forward, Height m.
	void Bow(const V3& At, const V3& Forward, double Width, double Height, double Speed, double Dt);
	// Water running off: under her at At over a Width x Length patch (her design's level axes Forward/Side), Wet 0..1.
	void Drip(const V3& At, const V3& Forward, double Width, double Length, double Wet, double Dt);

	// Moves everything on. Surface(x, z, out): the water's surface there (false: no water); Ground(x, z): the
	// ground. OnLand(x, y, z, size): a drop fallen back onto water (for the ripples), may be empty.
	void Step(double Dt, const std::function<bool(double, double, double&)>& Surface, const std::function<double(double, double)>& Ground,
		const std::function<void(double, double, double, double)>& OnLand = nullptr);

	const std::vector<FWaterDrop>& Drops() const { return Pool; }
	const std::vector<FMistPuff>& Mist() const { return MistPool; }
	int Flying() const { return Live; }
	int MistLive() const;
	const FWaterSprayConfig& Config() const { return C; }

private:
	double Rand();   // 0..1
	double Signed() { return Rand() * 2.0 - 1.0; }
	void Throw(const V3& At, const V3& Vel, double Jitter, double Scatter, double Size, double Life);
	void Puff(const V3& At, const V3& Vel, double Scatter, double Strength);
	void Owe(double& Owed, double N, const std::function<void()>& One);
	FWaterSprayConfig C;
	std::vector<FWaterDrop> Pool;
	std::vector<FMistPuff> MistPool;
	int Next = 0, NextMist = 0, Live = 0;
	double OwedWheel = 0, OwedBow = 0, OwedDrip = 0, OwedMist = 0;
	uint32_t State;
};
} // namespace DeadIronSim
