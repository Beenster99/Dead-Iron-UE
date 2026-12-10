// Snow under a wheel (Docs/Weather.md "Snow"), header only so the truck sim and the ground need nothing
// new to link: what lies at a place (FGroundSnow, set on the ground by the weather every game minute),
// the drifts (a noise the lying snow's look draws too: Tools/weather/snow_cover.hlsl DriftAt, the same
// integer hash bit for bit), and what it does to a tyre: less grip (fresh, packed, slush, ice) and drag
// in deep snow, both times the difficulty's severity (the person, 7 Dec 2026: "set by the difficulty").
#pragma once

#include <cmath>
#include <cstdint>

namespace DeadIronSim
{
struct SnowPatch
{
	double Depth = 0.0;     // m of lying snow here (drifts in)
	double Slush = 0.0;     // 0..1 thawing to slush
	double Ice = 0.0;       // 0..1 thaw refrozen: ice under it
	double Severity = 1.0;  // the difficulty's: 0.6 settled, 1 changeable, 1.35 wet
	double Packed = 0.0;    // 0..1 pressed by wheels and boots that went before (Sim/Weather/SnowField.h): thinner, slicker, carries
};

// The lying snow over the estate, by height: depth at 0, 120, 240, 360 and 480 m above Ordnance Datum.
struct FGroundSnow
{
	static constexpr int Bands = 5;
	static constexpr double Step = 120.0;
	double Depth[Bands] = {0, 0, 0, 0, 0};
	double Slush = 0.0, Ice = 0.0, Severity = 1.0;
	// Frost in the ground at the same heights (0..1, Sim/Weather/Snow.h): frozen ground carries a wheel over
	// soft ground (FEstateGround::Softness).
	double Frost[Bands] = {0, 0, 0, 0, 0};
	// The wind that drifts it (towards: x east, z south, as MPC_Weather WindX, WindY) and how hard, 0 still .. 1 a
	// gale (DIWeather sets them with the depths).
	double WindX = 0.71, WindZ = -0.71, Wind = 0.0;
	bool Any() const
	{
		for (double D : Depth)
			if (D > 0.001) return true;
		return Ice > 0.01;
	}
	bool AnyFrost() const
	{
		for (double F : Frost)
			if (F > 0.001) return true;
		return false;
	}
	// The frost (0..1) at a height, between the bands.
	double FrostAt(double HeightM) const
	{
		const double F = HeightM / Step;
		if (F <= 0.0) return Frost[0];
		if (F >= Bands - 1) return Frost[Bands - 1];
		const int I = (int)F;
		return Frost[I] + (Frost[I + 1] - Frost[I]) * (F - I);
	}
	// How much firmer frozen ground is: soft ground's softness times this (1 thawed .. 1 - Hold frozen hard).
	static double FrostFirm(double Frost, double Hold = 0.85)
	{
		const double F = Frost < 0.0 ? 0.0 : Frost > 1.0 ? 1.0 : Frost;
		return 1.0 - Hold * F * F * (3.0 - 2.0 * F);
	}
	// The depth (m) at a height (m above OD), between the bands.
	double At(double HeightM) const
	{
		const double F = HeightM / Step;
		if (F <= 0.0) return Depth[0];
		if (F >= Bands - 1) return Depth[Bands - 1];
		const int I = (int)F;
		return Depth[I] + (Depth[I + 1] - Depth[I]) * (F - I);
	}
};

// An integer hash of a cell (the same in the lying snow's shader), 0..1.
inline double SnowHash01(int32_t I, int32_t J)
{
	uint32_t H = (uint32_t)I * 73856093u ^ (uint32_t)J * 19349663u;
	H ^= H >> 13;
	H *= 1274126177u;
	H ^= H >> 16;
	return (double)(H & 0xFFFFu) / 65535.0;
}
inline double SnowNoise(double X, double Z, double Cell)
{
	const double Fx = X / Cell, Fz = Z / Cell;
	const double Ix = std::floor(Fx), Iz = std::floor(Fz);
	double Tx = Fx - Ix, Tz = Fz - Iz;
	Tx = Tx * Tx * (3.0 - 2.0 * Tx);
	Tz = Tz * Tz * (3.0 - 2.0 * Tz);
	const int32_t I = (int32_t)Ix, J = (int32_t)Iz;
	const double A = SnowHash01(I, J), B = SnowHash01(I + 1, J), C = SnowHash01(I, J + 1), D = SnowHash01(I + 1, J + 1);
	return (A + (B - A) * Tx) + ((C + (D - C) * Tx) - (A + (B - A) * Tx)) * Tz;
}
// How much deeper (or shallower) the snow lies here than the open average: blown off the rises into
// drifts, 0.35 .. about 2 (sim x, z in metres; the shader's world X / 100, Y / 100).
inline double DriftAt(double X, double Z)
{
	const double N = 0.65 * SnowNoise(X, Z, 12.0) + 0.35 * SnowNoise(X + 41.0, Z - 17.0, 4.0);
	return 0.35 + 1.3 * N + (N > 0.7 ? 0.5 * (N - 0.7) / 0.3 : 0.0);
}
// The drifts the wind lays (Docs/Weather.md "Lying snow"): DriftAt's noise drawn out along the wind into
// long ridges (cells 2.5 times as long down the wind as across it), and the ground's own lee: a face turned
// away from the wind (its normal's level part along the way the wind blows) gathers snow, a face into it is
// scoured. Still air leaves DriftAt's. The materials (Tools/weather/snow_surface.hlsl) work the same sums
// from MPC_Weather's WindX, WindY and Wind (the sway: (Wind - 0.3) / 1.5 here). Wind 0 .. 1; Nx, Nz the ground's unit normal's level part.
inline double WindDrift(double X, double Z, double Wx, double Wz, double Wind, double Nx, double Nz)
{
	const double Still = DriftAt(X, Z);
	if (Wind <= 0.0) return Still;
	const double U = (X * Wx + Z * Wz) * 0.4, V = -X * Wz + Z * Wx;
	const double N = 0.65 * SnowNoise(U, V, 12.0) + 0.35 * SnowNoise(U + 41.0, V - 17.0, 4.0);
	double Blown = 0.35 + 1.3 * N + (N > 0.7 ? 0.5 * (N - 0.7) / 0.3 : 0.0);
	double Lee = (Nx * Wx + Nz * Wz) * 4.0;
	Lee = Lee < -0.6 ? -0.6 : Lee > 0.8 ? 0.8 : Lee;
	Blown *= 1.0 + Lee;
	const double W = Wind > 1.0 ? 1.0 : Wind;
	const double D = Still + (Blown - Still) * W;
	return D < 0.2 ? 0.2 : D > 2.6 ? 2.6 : D;
}

inline double SnowSmooth(double A, double B, double X)
{
	double T = (X - A) / (B - A);
	T = T < 0.0 ? 0.0 : T > 1.0 ? 1.0 : T;
	return T * T * (3.0 - 2.0 * T);
}
// The tyre's grip on snow, times its grip on the ground beneath (1 none lost). Packed 0..1: pressed by
// wheels (ruts, a worked track) and slicker. Help: the tread's (a mud tread 0.8, tracks 0.5, 1 a road tyre).
inline double SnowMu(const SnowPatch& S, double Packed, double Help)
{
	const double Cover = SnowSmooth(0.005, 0.04, S.Depth);
	const double Snow = Cover * (0.35 + 0.15 * Packed);
	// Ice under thin snow, hidden again by a deep fresh fall.
	const double Ice = S.Ice * 0.55 * (1.0 - 0.6 * SnowSmooth(0.05, 0.2, S.Depth) * (1.0 - Packed));
	const double Slush = S.Slush * Cover * 0.1;
	double Loss = S.Severity * (Snow + Ice + Slush) * Help;
	Loss = Loss < 0.0 ? 0.0 : Loss > 0.85 ? 0.85 : Loss;
	return 1.0 - Loss;
}
// How much softer (draggier, a wheel sinks and ploughs: the sim's softness, 0 hard .. 1 bog) deep snow
// makes the ground; packed snow carries a wheel.
inline double SnowSoft(const SnowPatch& S, double Packed)
{
	double Soft = S.Severity * 0.65 * SnowSmooth(0.04, 0.45, S.Depth) * (1.0 - 0.7 * Packed) + S.Slush * 0.1 * SnowSmooth(0.005, 0.04, S.Depth);
	return Soft < 0.0 ? 0.0 : Soft > 0.9 ? 0.9 : Soft;
}
} // namespace DeadIronSim
