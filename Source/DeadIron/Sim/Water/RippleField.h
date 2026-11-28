// THE WATER FEELS THE TRUCK (water stage W2, Docs/Water.md): a small height field of ripples on the
// water round the action, drawn on each machine from what every machine already knows (the trucks'
// replicated wheels and hull, the players' legs), so ripples cost the network nothing. Plain C++17.
//
// A square of N x N cells, Cell m a side, laid on the sim's ground (x east, z south). Each wet cell
// carries the ripple's height over the still surface and its vertical speed: the shallow-water wave
// equation (celerity sqrt(g depth), capped, so rings run slower in the shallows and bend round them),
// stepped in its velocity form with substeps for stability. On top:
//   - the banks: dry cells hold still, so waves reflect off them (a little lost each time);
//   - the current carries the ripples downstream (semi-Lagrangian), so a wake trails down the burn;
//   - a sponge round the square's edge soaks up what leaves, so nothing bounces off thin air;
//   - foam: churned up by fast-moving water and by what moves through it, carried by the current,
//     fading away.
// What disturbs it:
//   - Mover: a wheel, a hull, a pair of legs going through the water: it shoves water up ahead of
//     itself and leaves a hollow behind (a moving dipole), so a bow wave and a V wake come of themselves;
//   - Drop: something falling in (a splash, a rain drop, a clod): a ring.
// The field follows the action (Place) in whole cells, keeping what it has where it is in the world.
#pragma once

#include <cstdint>
#include <vector>

#include "Water/Water.h"

namespace DeadIronSim
{
struct FRippleConfig
{
	int N = 256;                 // cells a side (256 x 12.5 cm = 32 m)
	double Cell = 0.125;         // m
	double MaxCelerity = 1.6;    // m/s: short ripples on shallow water never run as fast as sqrt(g h) says
	double MinCelerity = 0.35;   // m/s, in the shallowest water
	double Damping = 0.35;       // 1/s, the ripples dying away on open water
	double Settle = 0.3;         // 1/s, the water's level coming back after something piled it up
	double MoverGain = 0.09;     // a wheel's push (its bow wave about 7 cm at 2 m/s in half a metre of water)
	double BankLoss = 0.1;       // the share a wave loses each time it meets a bank
	int Sponge = 12;             // cells of soaking edge
	double FoamDecay = 0.45;     // 1/s
	double FoamFromSpeed = 0.9;  // foam per (m/s of the water's vertical speed) per second
	double FoamFromMover = 0.8;  // foam per (m/s of a mover through the water) per second, at its bow
	double MaxHeight = 0.35;     // m, a ripple never stands higher or lower (a breaking wave)
	double MinDepth = 0.02;      // m, shallower is dry ground
	int WaterRowsPerStep = 32;   // rows of the water's depth and current refreshed each step
};

class FRippleField
{
public:
	explicit FRippleField(const FRippleConfig& InConfig = FRippleConfig());
	const FRippleConfig& Config() const { return C; }
	int N() const { return C.N; }

	// The square's middle in the sim's frame, to the nearest cell. Moving it keeps the ripples where
	// they are in the world; the newly uncovered cells start still. Whole cells only (snapped).
	void Place(double CenterX, double CenterZ);
	double OriginX() const { return X0; }   // the square's (-x, -z) corner
	double OriginZ() const { return Z0; }
	double Size() const { return C.N * C.Cell; }

	// The water under the square: depth (wet or dry), current. All of it now (after Place or a flood),
	// or a few rows each Step (Refresh(false)) to spread the cost.
	void SetWater(const IWater* Water) { W = Water; Refresh(true); }
	void Refresh(bool bAll);

	// --- What disturbs it (call between steps) ---
	// A body through the water: at (X, Z) moving (Vx, Vz) m/s, Radius m round, Depth m of it under water.
	void Mover(double X, double Z, double Vx, double Vz, double Radius, double Depth, double Dt);
	// Something dropped in: a ring of Height m (+ up, - a hollow) over Radius.
	void Drop(double X, double Z, double Radius, double Height);

	void Step(double Dt);
	void Clear();

	// --- What it is ---
	bool Inside(double X, double Z) const;
	// The ripple's height over the still surface at (X, Z), m (bilinear; 0 outside).
	double HeightAt(double X, double Z) const;
	double FoamAt(double X, double Z) const;
	float H(int I, int J) const { return Height[Idx(I, J)]; }
	float V(int I, int J) const { return Speed[Idx(I, J)]; }
	float F(int I, int J) const { return Foam[Idx(I, J)]; }
	bool Wet(int I, int J) const { return Mask[Idx(I, J)] != 0; }
	double Energy() const;   // the sum of heights squared and speeds squared over c squared, for the tests

	// For the drawing: per cell, 4 floats: height (m), the slope's x and z (dh/dx, dh/dz), foam 0..1;
	// row by row from (-x, -z), x fastest. Out is resized to N * N * 4.
	void Pack(std::vector<float>& Out) const;

private:
	int Idx(int I, int J) const { return J * C.N + I; }
	void Sample(const std::vector<float>& Src, double Fi, double Fj, float& Out) const;
	FRippleConfig C;
	const IWater* W = nullptr;
	double X0 = 0, Z0 = 0;
	int RefreshRow = 0;
	std::vector<float> Height, Speed, Foam, Tmp, Tmp2;
	std::vector<float> C2;          // celerity squared per cell, 0 where dry
	std::vector<float> Ux, Uz;      // the current, m/s
	std::vector<float> Absorb;      // damping per cell (open water, sponge, banks)
	std::vector<uint8_t> Mask;      // wet
};
} // namespace DeadIronSim
