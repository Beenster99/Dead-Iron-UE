// PUDDLES IN RUTS: how much rain the ruts players dig hold. Plain C++17, header only (Docs/Wet.md).
//
// The rut picture (Source/DeadIron/Ground/RutPatch.cpp, Docs/Ground.md "The mud look") carries, for
// each point, the ground's change R (m, below 0 in a rut) and now:
//   - A, the hollow: the deepest the ground is pressed within `Reach` cells (m). Water in a rut lies at
//     one level across the hollow, so the puddle's surface is flat, not the rut's own shape.
//   - G, 1 + HoldingOn where the ground is drawn (0 where not): how much of the hollow the ground can
//     keep full (peat and bog hold it all; a firm, stony track lets most drain away). It is the place's
//     own, the same whatever the weather.
// The weather fills them: Fill (0..1) from the open ground's wetness and the rain now; and hours of rain
// soak the ground, so firm ground, the roads' ruts above all, holds it too (Soaked, Held). The water
// stands at -Hollow x (1 - 0.75 x Fill x Held) from the untouched ground (Level), and a point is under it by that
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
 * The same for a place: ground of this softness as the map was made (the weather's part comes by Held, below, so
 * the rut picture needn't be drawn again as it rains), on this slope (rise over run). Firm ground on a slope
 * holds less: its ruts run like gutters. Soft ground holds its water where it lies.
 */
inline double HoldingOn(double DrySoft, double Grade)
{
	const double Runs = Smooth(0.03, 0.09, Grade) * (1.0 - Smooth(0.3, 0.7, DrySoft));
	return Holding(DrySoft) * (1.0 - Runs);
}

/**
 * How soaked the ground is (0..1) after hours of rain, from its wet look (EstateWeather's WetLookOf: 0.35 as the
 * map was made, 1 soaked): 0 until an hour or so of heavy rain, 1 after about two (steady rain takes most of a
 * day's work), and back to 0 some hours after it stops.
 */
inline double Soaked(double WetLook) { return Smooth(0.48, 0.80, WetLook); }

/**
 * What a place holds with the ground this soaked (the person, 19 Dec 2026: "After it has rained for a while
 * puddles should develop in the ruts on the roads"). Packed earth lets a shower drain away, but once it is full of
 * water the rain has nowhere to go and stands in its ruts and potholes, first where the soil is softest. The
 * stoniest stretches (Holding 0.2) and slopes still drain.
 */
inline double Held(double Holding_, double Soaked_)
{
	const double Wet = std::max(Holding_, 0.9 * Smooth(0.2, 0.3, Holding_));
	return Holding_ + (Wet - Holding_) * Clamp01(Soaked_);
}

/**
 * How full the ruts are (0..1) from the open ground's wetness (EstateWeather's Open: 0.35 as the map
 * was made, 1 waterlogged) and the rain now (0..1): a third full on ordinary ground (bog's ruts held
 * water in Dead Iron at its usual wetness), brim full when waterlogged or in a downpour, empty in a
 * dry spell.
 */
inline double Fill(double WetOpen, double Rain) { return Clamp01((WetOpen - 0.15) / 0.6 + 0.3 * Clamp01(Rain)); }

/** The most of a hollow water ever fills: it runs off over the rim's low places before it is brim full. */
constexpr double MostFull = 0.75;

/** A hollow shallower than this (m) holds no water at all (Level). */
constexpr double Least = 0.02;

/**
 * The water's level (m from the untouched ground; 0 or below) over a hollow. A press shallower than 2 cm
 * holds none (a tyre's print on a track is not a puddle); from 2 to 5 cm it comes in. (Build 9: with every
 * pressed point brim full in heavy rain, whole rutted areas showed as mirror water, white with the sky.)
 */
inline double Level(double Hollow, double Holding_, double Fill_)
{
	const double H = std::max(0.0, Hollow);
	return -H * (1.0 - MostFull * Clamp01(Fill_) * Clamp01(Holding_) * Smooth(Least, 0.05, H));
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
