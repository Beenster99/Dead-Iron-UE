// THE RUT SHADE: how a rut colours the ground. Plain C++17, no Unreal headers.
// Ported from Dead Iron's view/ruts.ts (`markShade`, `RutMap.shade`) and the rut part of its ground
// shader (view/terrainView.ts), commit 64766a9; numbers from its CONFIG.ruts and CONFIG.dig.
//
// Worked out on the CPU for each point of the dig map's grid as it changes (ARutPatch), so the
// ground's materials only read two numbers per point (Docs/Ground.md, "The mud look"):
//   - Shade (0..1): how dark the mark is. Mostly how deep; on soft (wet) ground a wheel's passing
//     shows more. Torn turf (deeper than `TornLo`) shows bare earth.
//   - Puddle (0..1): water standing in a bog's deep ruts. (No longer drawn: puddles now fill with the
//     weather, Sim/Wet/Puddle.h. Kept, with its tests, as Dead Iron's rule.)
#pragma once

#include <algorithm>

namespace DeadIronSim
{
struct FRutShadeConfig
{
	/** Softness from which wet ground shows a wheel's passing more. */
	double From = 0.12;
	/** How much darker the deepest rut is (the material's multiplier is 1 - Darkest x Shade). */
	double Darkest = 0.6;
	/** The least shade any mark has once `MarkDepth` deep, however firm the ground. */
	double Mark = 0.32;
	double MarkDepth = 0.012;
	/** Torn turf, from `TornLo` m deep to `TornHi`: darker by half what is left, and bare earth. */
	double TornLo = 0.025;
	double TornHi = 0.06;
	/** The deepest a tyre sinks (m): CONFIG.truck.mud.maxSink. */
	double MaxSink = 0.42;
	/** Standing water: from a shade of `WaterFrom` to `WaterFull`, on ground softer than `ChurnFrom`..`ChurnFull`. */
	double WaterFrom = 0.5;
	double WaterFull = 0.8;
	double ChurnFrom = 0.6;
	double ChurnFull = 0.85;
};

namespace RutShade
{
inline double Clamp01(double V) { return std::min(1.0, std::max(0.0, V)); }

inline double SmoothStep(double A, double B, double X)
{
	const double T = Clamp01((X - A) / (B - A));
	return T * T * (3 - 2 * T);
}

/** The least shade a mark `Depth` m deep has, however firm the ground (Dead Iron's markShade). */
inline double MarkShade(double Depth, const FRutShadeConfig& C = FRutShadeConfig())
{
	const double Torn = Clamp01((Depth - C.TornLo) / (C.TornHi - C.TornLo));
	return C.Mark * std::min(1.0, Depth / C.MarkDepth) + (1 - C.Mark) * 0.5 * Torn;
}

/**
 * How dark the point is (0..1) for a depth pressed `Depth` m into ground of softness `Soft`. Dead
 * Iron's RutMap.shade, without its rounding to a byte.
 */
inline double Shade(double Depth, double Soft, const FRutShadeConfig& C = FRutShadeConfig())
{
	if (Depth <= 0) return 0;
	const double Wet = Clamp01((Soft - C.From) / (1 - C.From)) * std::min(1.0, Depth / 0.03);
	return Clamp01(std::max(MarkShade(Depth, C), Wet * 0.55 + (Depth / C.MaxSink) * 0.45));
}

/** How much the point is standing water (0..1), from its shade and softness. */
inline double Puddle(double ShadeV, double Soft, const FRutShadeConfig& C = FRutShadeConfig())
{
	return SmoothStep(C.WaterFrom, C.WaterFull, ShadeV) * SmoothStep(C.ChurnFrom, C.ChurnFull, Soft);
}

/** Where torn turf shows bare earth: the shader mixes toward earth by 0.75 x this. */
inline double Earth(double ShadeV, const FRutShadeConfig& C = FRutShadeConfig())
{
	return SmoothStep(MarkShade(C.TornLo, C) + 0.02, MarkShade(C.TornHi, C), ShadeV);
}
} // namespace RutShade
} // namespace DeadIronSim
