// The winch's hook as a real forged hook (the person, 0.5.0: "Make the hooks on the trucks into actual
// hooks"; it was a red box): a swivel eye on top where the cable's thimble goes, a round shank, the bight
// tapering to a tip turned up, and a spring latch across the throat. Made as triangles here so SimTest can
// check it (SimTest/Recovery/hook_shape_test.cpp: closed, faces out, the throat open wide enough for a
// tow eye's bar); the game draws it as a procedural mesh (Recovery/DIRecoveryState). Docs/Recovery.md.
//
// Its own frame, metres: z up, the eye's top at the origin and the hook hanging down -z; the hook lies in
// the x-z plane, opening toward +x; y is its thickness. The eye's ring stands across it (its hole along x),
// as a swivel's does. Triangles wind anticlockwise seen from outside (right-handed).
#pragma once

#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronSim
{
struct HookMesh
{
	std::vector<V3> Pos, Nrm;
	std::vector<int> Tri; // three to a face, into Pos
	void Add(const HookMesh& O);
};

struct HookSize
{
	double EyeR = 0.022, EyeBar = 0.008; // the swivel eye: ring radius to its bar's middle, the bar's
	double Shank = 0.015;                 // the shank's radius
	double BightR = 0.038;                // the bight's radius to the bar's middle
	double Bar = 0.017, Tip = 0.007;      // the bar at the bight's bottom, and at its point
	double Sweep = 220;                   // degrees of the bight from the shank round to the point
	double ShankTo = -0.1;                // where the shank ends and the bight begins (z)
	double LoopR = 0.025, LoopBar = 0.0055; // the cable's loop through the eye (the 11 mm wire's own)
};

struct HookParts
{
	HookMesh Body;  // eye, shank and bight (forged steel)
	HookMesh Latch; // the spring latch across the throat (bright steel)
	// The cable's spliced loop (the winch wire's own end, wire coloured), linked through the swivel eye as a
	// chain's links are: it stands square to the eye (its hole along y) and its bottom runs through the
	// eye's hole, clear of the eye's bar all round (the person, 2026-11-30: "they intersect but don't link").
	HookMesh Loop;
	V3 LoopC;            // the loop's middle
	double LoopR = 0, LoopBar = 0; // its radius to the wire's middle, and the wire's
	V3 LineAt;           // where the cable comes into the loop's top: the end of the line
	V3 EyeC;             // the swivel eye's middle (its hole along x)
	double EyeR = 0, EyeBar = 0;
	V3 Seat;        // where a ring, eye or strap rests in the bight (its inside bottom)
	V3 TipAt;       // the point's end
	double Throat = 0; // the gap between the point and the shank, bar to bar (m)
};

// The winch hook at Size (the Ranger's by default: 16 cm from the eye's top to the bight's bottom).
HookParts WinchHook(const HookSize& Size = HookSize());

// A tube along Path with a radius at each point, both ends closed (capped with their own flat faces).
HookMesh TaperedTube(const std::vector<V3>& Path, const std::vector<double>& Radii, int Sides);
// A ring: its middle at C, its axis A (unit), radius R to its bar's middle, the bar's radius r.
HookMesh Ring(const V3& C, const V3& A, double R, double r, int Around, int Sides);
// A box from Lo to Hi (axis-aligned).
HookMesh Box(const V3& Lo, const V3& Hi);
} // namespace DeadIronSim
