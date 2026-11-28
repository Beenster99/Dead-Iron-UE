// THROWN MUD: what a spinning wheel throws, as clods that fly and fall. Plain C++17, no Unreal headers.
// Ported from Dead Iron's view/mudClods.ts (the PC's look, CONFIG.spray.pc), commit 64766a9.
//
// Drawing only: nothing here is felt by a wheel, and every machine throws its own (no replication),
// from what it draws of each wheel: where its tread leaves the ground, which way, how fast it slips,
// how soft the ground is there. Mostly fine specks, some lumps, a few big clods; each falls under
// gravity with a little air drag (fine ones slowed more) and is gone where it meets the ground.
// Dead Iron also left splats on the ground; here the ruts' own shading stands for them (a flat
// blot on the ground would be a second surface on the same plane: z-fighting).
//
// Frame: Dead Iron's sim frame, metres, y up.
#pragma once

#include "Vehicle/VecMath.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace DeadIronSim
{
struct FMudThrowConfig
{
	/** Clods at most (a pool, used again as they fall). */
	int Count = 900;
	/** Clods a second for each unit of strength (slip m/s, at most 6, times softness over 0.1). */
	double Rate = 70;
	/** The longest a clod flies (s). */
	double Life = 3;
	/** Sizes (m): the square of a random number between them, so mostly specks. */
	double SizeMin = 0.02, SizeMax = 0.11;
	/** Air drag (1/s on the finest; less on bigger ones by their size). */
	double Drag = 1.4;
	/** A wheel throws only when it slips faster than this (m/s): Dead Iron's App.markGround. */
	double SlipFrom = 0.4;
};

struct FMudClod
{
	V3 Pos;
	V3 Vel;
	double Size = 0;
	double Life = 0; // s left; 0: not flying
};

class FMudThrow
{
public:
	explicit FMudThrow(const FMudThrowConfig& InConfig = FMudThrowConfig(), uint32_t Seed = 1);

	/**
	 * One wheel for one frame: its tread leaves the ground at `At`, the mud goes along `Back` (unit,
	 * level), `Side` across (unit); it slips `Slip` m/s on ground of softness `Soft`. Below
	 * `SlipFrom`, or on ground no softer than 0.1, nothing is thrown.
	 */
	void Emit(const V3& At, const V3& Back, const V3& Side, double Slip, double Soft, double Dt);

	/** Moves every clod on by `Dt`; one that meets the ground (`Ground(x, z)`, m) is gone. */
	void Step(double Dt, const std::function<double(double, double)>& Ground);

	const std::vector<FMudClod>& Clods() const { return Pool; }
	int Flying() const { return Live; }
	const FMudThrowConfig& Config() const { return Cfg; }

private:
	double Random(); // 0..1
	FMudThrowConfig Cfg;
	std::vector<FMudClod> Pool;
	int Next = 0;
	int Live = 0;
	double Owed = 0;
	uint32_t State;
};
} // namespace DeadIronSim
