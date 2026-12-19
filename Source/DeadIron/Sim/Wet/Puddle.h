// PUDDLES IN RUTS: how much rain the ruts players dig hold. Plain C++17, header only (Docs/Wet.md).
//
// The rut picture (Source/DeadIron/Ground/RutPatch.cpp, Docs/Ground.md "The mud look") carries, for
// each point, the ground's change R (m, below 0 in a rut) and now:
//   - A, the hollow: the deepest the ground is pressed within `Reach` cells (m). Water in a rut lies at
//     one level across the hollow, so the puddle's surface is flat, not the rut's own shape.
//   - G, 1 + Holding where the ground is drawn (0 where not): how much of the hollow the ground can
//     keep full (peat and bog hold it all; a firm, stony track lets most drain away).
// The weather fills them: Fill (0..1) from the open ground's wetness and the rain now. The water
// stands at -Hollow x (1 - 0.75 x Fill x Holding) from the untouched ground (Level), and a point is under it by that
// less its own R. The ground's materials do the same sum (Tools/ue_build_ground.py, MF_GroundRuts and
// M_GroundPatch): the patch lifts its vertices under the water to the water's level, so the puddle is
// a flat face of the same mesh (no second surface to fight it), and the base ground shades it.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace DeadIronSim
{
namespace Puddle
{
/** Cells (12.5 cm) either side a hollow reaches. */
constexpr int Reach = 2;

inline double Clamp01(double V) { return std::min(1.0, std::max(0.0, V)); }
inline double Smooth(double A, double B, double X)
{
	const double T = Clamp01((X - A) / (B - A));
	return T * T * (3 - 2 * T);
}

/** How much of a hollow ground of this softness keeps full (0.2 firm .. 1 bog). */
inline double Holding(double Soft) { return 0.2 + 0.8 * Smooth(0.1, 0.7, Soft); }

/**
 * How full the ruts are (0..1) from the open ground's wetness (EstateWeather's Open: 0.35 as the map was made,
 * 1 waterlogged) and the rain now (0..1): next to nothing at the usual wetness, filling as the ground wets through
 * in a long rain (an hour or two of it, Open about 0.6: over half full), brim full waterlogged, empty in a dry
 * spell. (Until 19 Dec a third full at the usual wetness and topped up at once by a downpour; the person: puddles
 * should come after it has rained a while.) Near the viewer the water is worked properly (PuddleWater.h); this is
 * what stands further out, and what a tile starts with when it comes near.
 */
/** How soaked through the ground is (0..1) from the weather's wetness in the open: soaked, what falls beside a rut
 *  runs into it (PuddleWater's Runoff); still taking water, only the rain in the rut itself. */
inline double Soaked(double WetOpen) { return Clamp01((WetOpen - 0.4) / 0.45); }

inline double Fill(double WetOpen, double Rain) { return Clamp01((WetOpen - 0.3) / 0.5 + 0.1 * Clamp01(Rain)); }

/** The most of a hollow water ever fills: it runs off over the rim's low places before it is brim full. */
constexpr double MostFull = 0.75;

/**
 * The water's level (m from the untouched ground; 0 or below) over a hollow. A press shallower than 2 cm
 * holds none (a tyre's print on a track is not a puddle); from 2 to 5 cm it comes in. (Build 9: with every
 * pressed point brim full in heavy rain, whole rutted areas showed as mirror water, white with the sky.)
 */
inline double Level(double Hollow, double Holding_, double Fill_)
{
	const double H = std::max(0.0, Hollow);
	return -H * (1.0 - MostFull * Clamp01(Fill_) * Clamp01(Holding_) * Smooth(0.02, 0.05, H));
}

/** How deep the water is (m) over a point whose ground has changed by Change m. */
inline double Depth(double Change, double Hollow, double Holding_, double Fill_)
{
	if (Hollow <= 0.0) return 0.0;
	return std::max(0.0, Level(Hollow, Holding_, Fill_) - Change);
}

/**
 * The hollow at each point of a W x H block, from the ground's change over the block padded by Reach
 * points each side ((W + 2 Reach) x (H + 2 Reach), rows of x): the deepest press within Reach points.
 */
inline void Hollows(const float* Padded, int W, int H, float* Out)
{
	// Separable: the deepest along each padded row, then down each column (10 reads a point, not 25).
	const int Pw = W + 2 * Reach, Ph = H + 2 * Reach;
	std::vector<float> Rows(size_t(W) * Ph);
	for (int J = 0; J < Ph; ++J)
		for (int I = 0; I < W; ++I)
		{
			float Deep = 0.0f;
			for (int D = 0; D <= 2 * Reach; ++D) Deep = std::max(Deep, -Padded[size_t(J) * Pw + I + D]);
			Rows[size_t(J) * W + I] = Deep;
		}
	for (int J = 0; J < H; ++J)
		for (int I = 0; I < W; ++I)
		{
			float Deep = 0.0f;
			for (int D = 0; D <= 2 * Reach; ++D) Deep = std::max(Deep, Rows[size_t(J + D) * W + I]);
			Out[size_t(J) * W + I] = Deep;
		}
}

/** How much a point shows as standing water (0..1): under 3 mm reads as wet mud, full water from 12 mm. */
inline double Look(double Depth_) { return Smooth(0.003, 0.012, Depth_); }
} // namespace Puddle
} // namespace DeadIronSim
