// A wheel in the mud: everything the ground does to one wheel and the wheel does to the ground, in one place,
// so the truck sim of today (Sim/Vehicle/Truck.cpp) and the trucks on Unreal's physics (Chaos wheels, the
// "Move all trucks onto Unreal physics" stage) share it rather than each working it out. Docs/Ground.md
// "Deep mud" and "The wheel in the mud".
//
// Plain C++17, header only, no Unreal types, no allocation, nothing kept between calls: every wheel of every
// truck goes through it each substep. What a wheel carries from one step to the next is its FState.
//
// The order a step calls it in (Truck.cpp's):
//   1. Read      (contact found, load known)  how soft, the rut ahead, the rut's walls, the plough, the bow wave
//   2. Grip      the tyre's grip in that ground                     [snow and planks may change Soft/Mu here]
//   3. Peaks     the slip and angle at which grip peaks, and the hole spun out of grass
//   4. Churn / Drag / Hold                                          the mud's torque on the wheel, drag, rut walls
//   5. Sink      (after the body has moved) how far it sinks, digs in or climbs out, and the mark it leaves
//
// Off deep mud (IDig::Deep false, as Dead Iron's own map and the traces recorded from it) every number is
// Dead Iron's, bit for bit; the deep parts are each marked "Deep:".
//
// Frame: Dead Iron's sim frame, metres, x and z across the ground, y up.
#pragma once

#include <cmath>
#include <cstdint>

#include "Vehicle/Ground.h"
#include "Vehicle/VecMath.h"
#include "Vehicle/VehicleSpec.h"

namespace DeadIronSim
{
namespace MudContact
{
/** What a wheel carries from step to step. */
struct FState
{
	double Sink = 0; // how far it is down in the ground (m)
	double Dug = 0;  // how far the ground ahead of it has been pressed already (m): the floor of the rut it is in
	double Soft = 0; // the ground's softness under it as the weather and the wheels have left it, 0..1
};

/** The wheel this step: where it touches and how it moves. */
struct FWheel
{
	V3 Point;            // where it touches the ground (m)
	V3 F, S;             // its heading and its side, unit, in the ground's plane
	double Vx = 0;       // ground speed along F (m/s)
	double Vy = 0;       // and across (along S)
	double Load = 0;     // what it carries (N)
	double Radius = 0;   // as it stands now (let down, on its rim or a drum) (m)
	double Omega = 0;    // its spin (rad/s)
	double Slip = 0;     // tread speed less ground speed (m/s), as of the last step
	double Spread = 1;   // how far its footprint spreads its load (tracks, a tyre let down, twins): 1 a plain tyre
	double Bearing = 1;  // the load at which it settles fully into soft ground (N): the truck's bearing (less for a bare road wheel)
	double HalfWidth = 0; // half its tread's width (m); 0: the dig map's own tread
	bool Tracked = false; // a road wheel of a tracked machine
	bool Bare = false;    // one whose track is off (stands on the ground itself)
	bool Grass = false;   // the ground under it is grass (Ground.Surface == SurfaceGrass)
};

/** What the ground does to the wheel this step. */
struct FContact
{
	double Soft = 0;    // softness under the tyre, firmer where already pressed (not bog)
	double Rut = 0;     // the slope across the wheel toward its deeper side (+: deeper toward S)
	double Plough = 0;  // how far it is having to press fresh ground (and, deep, push the bow wave) (m)
	double Pit = 0;     // how far it is down in a hole spun out of grass (m)
	double SlipPeak = 0, AnglePeak = 0;
	bool Deep = false;  // the dig map keeps deep mud (IDig::Deep): the game's ground, not Dead Iron's traces
	double Bow = 0;     // Deep: the loose mud heaped in front of it (m)
	double Kept = 1;    // how much of a rut's floor holds the wheel up (1; bog only stirred, to 0)
	V3 N;               // Deep: the ground's normal at the tyre with the rut's walls in it (else the terrain's)
};

inline double Clamp01(double V) { return Clamp(V, 0, 1); }

/** How wet the mud is for ploughing and slumping, 0..1, from softness: firm 0.25 to bog 0.85 (DigMap.cpp Slump's). */
inline double WetOf(double Soft) { return Clamp01((Soft - 0.25) / 0.6); }

/**
 * Deep: how far a wheel can sink here, past Dead Iron's `maxSink`: in bog (softness from `deepFrom` up) by up to
 * `deepSink` more, but never past `deepHub` of its radius (down to its hub). Off deep mud: `maxSink`.
 */
inline double MaxSinkAt(const SimWorld& W, bool bDeep, double Soft, double Radius)
{
	const auto& M = W.Mud;
	if (!bDeep || M.DeepSink <= 0) return M.MaxSink;
	const double Bog = Clamp01((Soft - M.DeepFrom) / (1 - M.DeepFrom));
	return std::fmin(M.MaxSink + M.DeepSink * Bog, std::fmax(M.MaxSink, M.DeepHub * Radius));
}

/**
 * Deep: how firm the soil is here against the average, about 0.7 .. 1.3 (1 the map's own softness says it all):
 * stones, roots, a wetter pocket, a firmer pan, so a rut's floor is never one even depth (the person, 0.13.0:
 * "the ruts on the ground are too even at their base"). A fixed pattern of the place (the same on every machine
 * and every pass), coarse (about 2.5 m) for how far a wheel settles and fine (about 0.6 m) for the mark it leaves.
 */
inline double SoilNoise(double X, double Z, double Cell, uint32_t Salt)
{
	auto Hash = [Salt](int64_t I, int64_t J) {
		uint32_t H = uint32_t(I) * 0x8da6b343u ^ uint32_t(J) * 0xd8163841u ^ Salt * 0xcb1ab31fu;
		H ^= H >> 13;
		H *= 0x5bd1e995u;
		H ^= H >> 15;
		return double(H & 0xffffu) / 65535.0 * 2.0 - 1.0;
	};
	const double Fx = X / Cell, Fz = Z / Cell;
	const double Ix = std::floor(Fx), Iz = std::floor(Fz);
	double U = Fx - Ix, V = Fz - Iz;
	U = U * U * (3 - 2 * U);
	V = V * V * (3 - 2 * V);
	const int64_t I = int64_t(Ix), J = int64_t(Iz);
	const double A = Hash(I, J) + (Hash(I + 1, J) - Hash(I, J)) * U;
	const double B = Hash(I, J + 1) + (Hash(I + 1, J + 1) - Hash(I, J + 1)) * U;
	return A + (B - A) * V;
}
inline double SettleVariation(double X, double Z) { return 1.0 + 0.22 * SoilNoise(X, Z, 2.5, 11u) + 0.08 * SoilNoise(X, Z, 1.1, 12u); }
inline double MarkVariation(double X, double Z) { return 1.0 + 0.16 * SoilNoise(X, Z, 0.6, 13u) + 0.06 * SoilNoise(X, Z, 0.27, 14u); }

/**
 * Deep: the dug ground a wheel stands on at (x, z), m above the survey (negative in a rut, positive on a berm or a
 * bow wave), as a round tyre meets it: along its heading, the highest of the ground under its round (a wheel
 * rolling into a rut drops in as its round clears the edge, and climbs a berm's face before its foot is on top);
 * across its tread, a shoulder up on a rut's wall carries it part way. Before this a wheel stood on the survey
 * less its own sinkage, and never felt another truck's ruts or berms (the person, 0.13.0: "when someone drives
 * over those ruts it doesn't affect their suspension at all, it's like the ground is made of custard").
 * (F, S: its heading and its side, unit, in the ground's plane.)
 */
inline double SurfaceUnder(const IDig& Dig, double X, double Z, const V3& F, const V3& S, double Radius, double HalfWidth)
{
	const double R = std::fmax(0.1, Radius);
	const double Reach = std::fmin(0.6 * R, 0.45);
	double Along = -1e9;
	for (int K = -2; K <= 2; ++K)
	{
		const double O = Reach * K * 0.5;
		const double Drop = R - std::sqrt(std::fmax(0.0, R * R - O * O));
		Along = std::fmax(Along, Dig.HeightAt(X + F.x * O, Z + F.z * O) - Drop);
	}
	const double B = std::fmax(0.05, HalfWidth * 0.8);
	const double Side = std::fmax(Dig.HeightAt(X + S.x * B, Z + S.z * B), Dig.HeightAt(X - S.x * B, Z - S.z * B));
	return std::fmax(Along, 0.5 * (Along + Side));
}

/**
 * Deep: how far below the survey a wheel stands at (x, z): on the dug ground (SurfaceUnder), less what it has sunk
 * past the ground already pressed there. A wheel in a rut at least as deep as it sinks stands on the rut's floor;
 * on fresh ground, on the survey less its sinkage, as before; on a berm, on the berm less its sinkage.
 */
inline double StandsAt(const IDig& Dig, double X, double Z, const V3& F, const V3& S, double Radius, double HalfWidth, double Sink)
{
	const double Pressed = std::fmax(0.0, -Dig.HeightAt(X, Z));
	return SurfaceUnder(Dig, X, Z, F, S, Radius, HalfWidth) - std::fmax(0.0, Sink - Pressed);
}

/**
 * 1. The ground under a wheel that has just found it: how soft (worked ground softer), the rut it is in (just
 * ahead of it, the way it rolls), the rut's walls either side, and how much fresh ground it must plough.
 * Sets St.Soft and St.Dug. `Terrain` is the surveyed ground; `Dig` may be null (no ruts).
 */
inline void Read(const SimWorld& W, const ITerrain& Terrain, const IDig* Dig, const FWheel& In, FState& St, FContact& Out)
{
	const auto& DG = W.Dig;
	const V3& P = In.Point;
	// (As the weather has left it.)
	St.Soft = Terrain.Softness(P.x, P.z);
	// (Worked ground, Docs/Ground.md: churned by wheels going over and over it, softer still; the
	// wetter it already is, the more. Nothing where the dig map keeps no work: Dead Iron's own.)
	if (Dig && DG.WorkSoften > 0)
	{
		const double Wk = Dig->Worked(P.x, P.z);
		if (Wk > 0) St.Soft += (1 - St.Soft) * DG.WorkSoften * Wk * Clamp(St.Soft / DG.WorkWet, 0, 1);
	}
	// What the ground remembers (the dig map). Just AHEAD of the wheel, the way it is rolling:
	// ground this wheel has not yet pressed itself. (Standing still it keeps what it last read.)
	Out.Rut = 0;
	Out.Bow = 0;
	Out.N = Terrain.Normal(P.x, P.z);
	const bool bDeep = Out.Deep = Dig && Dig->Deep();
	if (Dig)
	{
		if (std::fabs(In.Vx) > 0.05)
		{
			const double a = (In.Vx > 0 ? 1.0 : -1.0) * DG.Ahead;
			// (The deepest of three places across the tread: a wheel a hand's breadth off the line of a rut is still in it.)
			const double ax = P.x + In.F.x * a;
			const double az = P.z + In.F.z * a;
			const double b = DG.Tread * 0.7;
			St.Dug = std::fmax(std::fmax(Dig->DepthAt(ax, az), Dig->DepthAt(ax + In.S.x * b, az + In.S.z * b)), Dig->DepthAt(ax - In.S.x * b, az - In.S.z * b));
			// Deep: loose mud heaped in front of it (a bow wave it pushed, a berm it is crossing) is more to plough.
			if (bDeep)
			{
				const double f = (In.Vx > 0 ? 1.0 : -1.0) * (In.Radius * 0.5 + 0.1);
				Out.Bow = std::fmax(0.0, Dig->HeightAt(P.x + In.F.x * f, P.z + In.F.z * f));
			}
		}
		// And either side of it: the rut's walls. Positive: deeper toward the wheel's `s` side.
		const double e = 0.25;
		if (bDeep)
		{
			// Deep: the walls as they stand, the mud pushed up beside the rut counted (it is what holds a wheel in).
			const double Hs = Dig->HeightAt(P.x + In.S.x * e, P.z + In.S.z * e), Hn = Dig->HeightAt(P.x - In.S.x * e, P.z - In.S.z * e);
			Out.Rut = (Hn - Hs) / (2 * e);
			// (The ground's normal with the walls in it: for physics that stands the tyre on the rut's side.)
			const V3 Tilt = In.S * Out.Rut;
			Out.N = V3(Out.N.x + Tilt.x, Out.N.y + Tilt.y, Out.N.z + Tilt.z).Normalized();
		}
		else
			Out.Rut = (Dig->DepthAt(P.x + In.S.x * e, P.z + In.S.z * e) - Dig->DepthAt(P.x - In.S.x * e, P.z - In.S.z * e)) / (2 * e);
	}
	else St.Dug = 0;
	// Pressed ground carries a wheel at the rut's floor without being ploughed again, unless it is
	// bog, which is only stirred. `plough` is how far this wheel is having to press fresh ground.
	const double Kept = Out.Kept = 1 - Clamp((St.Soft - DG.ChurnFrom) / (DG.ChurnFull - DG.ChurnFrom), 0, 1);
	Out.Plough = std::fmax(0.0, St.Sink - St.Dug * Kept);
	// Deep: and the bow wave in front, which it has to push on or climb: in bog (from `deepFrom`) only. Firmer ground
	// heaped up holds no wheel back that way (a wheel spinning on a soft field built its own mound and stuck in it).
	if (Out.Bow > 0) Out.Plough += Out.Bow * W.Mud.BowPlough * Clamp01((St.Soft - W.Mud.DeepFrom) / (1 - W.Mud.DeepFrom));
	// Pressed ground is also FIRMER under the tyre (again, not bog).
	Out.Soft = St.Soft * (1 - DG.Compact * Kept * Clamp(St.Dug / DG.CompactDepth, 0, 1));
	Out.Pit = 0;
}

/**
 * 2. The tyre's grip in that ground: `BaseMu` its grip on firm ground (the hard-surface factor in), `SoftLoss`
 * how much of it a soft ground takes (1 for a plain tread; mud treads less) and `Worn` its tread's wear's factor on
 * that, `OnRim` what is left of it let down. Softer ground, less grip; a footprint spread wider loses less.
 */
inline double Grip(const SimWorld& W, double BaseMu, double SoftLoss, double Worn, double Spread, double OnRim, double Soft)
{
	return std::fmax(0.05, BaseMu - (W.Mud.MuLoss * SoftLoss * Worn * Soft) / Spread) * OnRim;
}

/**
 * 2b. Deep: a tyre sunk in bog bites the mud round it (terramechanics' cohesion: grip from the area sheared, which grows
 * as it sinks), so a truck that has dug in still claws forward, slowly. The grip added (to its friction): DeepBite at its
 * hub in full bog, none on firmer ground or off deep mud (Dead Iron's own traces). 19 Dec 2026, the person: the bogs
 * were "a little too treacherous - even a 6 wheel drive vehicle should be able to make some progress".
 */
inline double Bite(const SimWorld& W, bool bDeep, double Soft, double Sink, double Radius)
{
	const auto& M = W.Mud;
	if (!bDeep || M.DeepBite <= 0 || Radius <= 0) return 0.0;
	const double Bog = Clamp01((Soft - M.DeepFrom) / (1 - M.DeepFrom));
	return M.DeepBite * Bog * Clamp01(Sink / (M.DeepHub * Radius));
}

/**
 * 3. Grip that needs more slip to build in soft ground, and the hole a tyre spun out of grass: how far it is down
 * in it below the rut ahead and below what the turf and the mud alone would let it sink (so rolling on grass is
 * never a hole to climb). Call after anything that changes Out.Soft (snow).
 */
inline void Peaks(const SimWorld& W, const IDig* Dig, const FWheel& In, double TyreSlipPeak, double TyreAnglePeak, const FState& St, FContact& Out)
{
	const auto& M = W.Mud;
	Out.SlipPeak = Lerp(TyreSlipPeak, M.SlipPeakSoft, Out.Soft);
	Out.AnglePeak = Lerp(TyreAnglePeak, M.AnglePeakSoft, Out.Soft);
	Out.Pit = 0;
	if (!In.Tracked && In.Grass)
	{
		const double Kept = Out.Kept;
		const double Digs = Clamp((Out.Soft - M.DigFrom) / (1 - M.DigFrom), 0, 1);
		const double MaxSink = MaxSinkAt(W, Dig && Dig->Deep(), St.Soft, In.Radius);
		const double Base = std::fmax(std::fmax(St.Dug * Kept, M.Turf.Tear), std::fmax((MaxSink * Digs) / std::sqrt(In.Spread), M.StaticSink * St.Soft * 1.5));
		Out.Pit = std::fmax(0.0, std::fmin(In.Radius * 0.98, St.Sink - Base));
	}
}

/**
 * 4a. The torque it takes to turn the wheel: rolling, and the work of turning it in mud (N m, against its
 * spin). `Rolling` is the tyre's own rolling coefficient (let-down drag and a bare road wheel's in it).
 * (A track presses the ground far less hard than a tyre, so soft ground costs it less: by the root of its spread.)
 */
/**
 * How much the ground gives, 0..1: none on packed earth and gravel (a laden truck presses ruts a few cm into it
 * and rolls on as on a firm road), all from GiveFull softness up (mud that heaps and drags). 0.17.0, the person:
 * "the friction might be too strong on the ground ... the Carrier grinds to a halt" in a gear change on a road,
 * whose packed soil (0.2, EstateGround::WaySoil) dragged at 1.4 m/s2, like loose sand.
 */
inline double Give(const SimWorld& W, double Soft)
{
	const auto& M = W.Mud;
	if (M.GiveFull <= M.GiveFrom) return 1.0;
	const double X = Clamp((Soft - M.GiveFrom) / (M.GiveFull - M.GiveFrom), 0, 1);
	return X * X * (3 - 2 * X);
}

inline double Churn(const SimWorld& W, const FWheel& In, double Rolling, double TrackSpread, const FContact& C)
{
	const auto& M = W.Mud;
	const double Lighter = In.Tracked ? 1 / std::sqrt(TrackSpread) : 1;
	return In.Load * In.Radius * (Rolling + Give(W, C.Soft) * (M.ChurnSoft * C.Soft * Lighter + (M.ChurnSink * C.Plough) / M.MaxSink));
}

/**
 * 4b. The mud piled against a sunk wheel resists it moving: the most drag it can give, along (and half as much
 * across) (N). Down in a hole of its own, the wheel has the hole's wall to climb: a wheel of radius R against a
 * step h high is held back by its load times sqrt(h(2R - h)) / (R - h).
 */
inline double Drag(const SimWorld& W, const FWheel& In, double TrackSpread, const FContact& C)
{
	const auto& M = W.Mud;
	const double R = In.Radius;
	// Deep: past MaxSink in bog the mud is wet and flows round the wheel: that depth drags DeepDrag as hard.
	const double Plough = C.Deep && C.Plough > M.MaxSink ? M.MaxSink + (C.Plough - M.MaxSink) * M.DeepDrag : C.Plough;
	double D = Give(W, C.Soft) * In.Load * ((M.DragSoft * C.Soft) / (In.Tracked ? std::sqrt(TrackSpread) : 1) + (M.DragSink * Plough) / M.MaxSink) * (1 + M.DragSpeed * std::fabs(In.Vx));
	if (C.Pit > 0)
	{
		const auto& SO = M.Turf;
		const double h = C.Pit;
		D += In.Load * std::fmin(SO.WallMost, (SO.Wall * std::sqrt(h * (2 * R - h))) / std::fmax(0.02 * R, R - h));
	}
	return D;
}

/** 4c. The rut's walls push the wheel toward the deeper side: the force along S (N). */
inline double Hold(const SimWorld& W, const FWheel& In, const FContact& C)
{
	return C.Rut ? In.Load * Clamp(W.Dig.Hold * C.Rut, -W.Dig.HoldMax, W.Dig.HoldMax) : 0.0;
}

/** The machine's track (for a tracked wheel's plates: their width, how many presses across, tear and scrub). */
using FTrack = decltype(VehicleSpec::Track);

/**
 * 5. After the body has moved: how far the wheel sinks (it settles by its load, spinning digs it in, rolling
 * brings it back to the rut's floor), the ground it works up, and the mark it leaves (pressed; deep, ploughed with
 * its mud pushed aside and ahead). Not for a wheel in the air or on a plank (Truck.cpp handles those). `Dig` may
 * be null.
 */
inline void Sink(const SimWorld& W, const FTrack& Track, IDig* Dig, const FWheel& In, const FContact& C, double dt, FState& St)
{
	const auto& M = W.Mud;
	const auto& DG = W.Dig;
	const auto& TF = M.Turf;
	const double R = In.Radius;
	const bool bDeep = Dig && Dig->Deep();
	const double Digs = Clamp((C.Soft - M.DigFrom) / (1 - M.DigFrom), 0, 1);
	// How far it simply settles: by how hard the tyre presses the ground (its load over its
	// footprint), against the Ranger's standing. A light vehicle on small tyres settles less.
	// (Deep: by how firm the soil is just here, SettleVariation: a rut's floor rises and falls as the soil under it does.)
	const double Settled = M.StaticSink * St.Soft * Clamp(In.Load / (In.Bearing * In.Spread), 0, 1.5) * (bDeep ? SettleVariation(In.Point.x, In.Point.z) : 1.0);
	// On grass a spinning (or dragged) tyre tears the turf even where the ground is too firm to dig.
	// (Deep: in bog it can go on down past Dead Iron's 42 cm, toward its hub.)
	const double MaxSink = MaxSinkAt(W, bDeep, St.Soft, R);
	const double Deepest = std::fmax(std::fmax(Settled, (MaxSink * Digs) / std::sqrt(In.Spread)), In.Grass ? (In.Tracked ? Track.Tear : TF.Tear) : 0);
	// Spinning (or dragged locked) digs. (A track turning scrubs sideways over the ground at its ends:
	// that tears it as wheelspin does, whatever she weighs on it: not eased by her spread.)
	const double Tearing = std::fabs(In.Slip) / In.Spread + (In.Tracked ? Track.Scrub * std::fabs(In.Vy) : 0);
	if (St.Sink < Deepest) St.Sink = std::fmin(Deepest, St.Sink + (M.DigRate * Digs + (In.Grass ? TF.Rate : 0)) * Tearing * dt);
	// And under the turf, a tyre SPINNING (its tread outrunning the ground: not a locked skid)
	// throws the soil out from under itself, faster and deeper the wetter it is.
	// (Not a track: its own scrubbing, above.)
	if (In.Grass && !In.Tracked)
	{
		const double Tread = In.Omega * R;
		const double Spin = std::fabs(Tread) > std::fabs(In.Vx) ? std::fmin(TF.SpinMost, std::fabs(Tread - In.Vx)) : 0;
		const double Wet = Clamp(St.Soft / TF.Wet, 0, 1);
		const double SoilDeep = (Lerp(TF.Deep0, TF.Deep1, Wet) * R) / std::sqrt(In.Spread);
		const double Grassy = 1 - Clamp((St.Soft - TF.Mud0) / (TF.Mud1 - TF.Mud0), 0, 1);
		if (Spin > TF.SpinFrom && Grassy > 0 && St.Sink < SoilDeep) St.Sink = std::fmin(SoilDeep, St.Sink + (Lerp(TF.SoilRate0, TF.SoilRate1, Wet) * Grassy * Spin * dt) / In.Spread);
	}
	// Rolling on brings it back toward where it would simply settle, or to the floor of the rut already there.
	const double Floor = std::fmax(Settled, St.Dug);
	St.Sink += (Floor - St.Sink) * std::fmin(1.0, (std::fabs(In.Vx) * dt) / M.RecoverLength);
	// Standing still it settles in over about a second.
	if (St.Sink < Settled) St.Sink += (Settled - St.Sink) * std::fmin(1.0, dt / 0.8);
	// And the ground keeps the mark. Bog slumps back into the hole behind the wheel.
	// (On grass a rolling tyre flattens a track into it, however firm.)
	const double Mark = std::fmax(St.Sink, In.Grass && In.Load > 0 ? TF.Press : 0);
	if (!Dig || Mark < DG.From) return;
	// Worked ground: the more it carries, the further it rolls over it and the faster it spins on it, the
	// more churned it gets; soft (wet) ground works up fastest, firm hardly at all.
	if (DG.WorkPerM > 0 || DG.WorkSpin > 0)
	{
		const double Bear = Clamp(In.Load / (In.Bearing * In.Spread), 0, 1.5);
		const double Spun = std::fmin(3.0, std::fabs(In.Omega * R - In.Vx));
		const double Give = Clamp(St.Soft / DG.WorkWet, 0, 1);
		const double Amount = (DG.WorkPerM * std::fabs(In.Vx) * Bear + DG.WorkSpin * Spun) * Give * Give * dt;
		if (Amount > 0) Dig->Work(In.Point.x, In.Point.z, Amount);
	}
	const double Churned = Clamp((St.Soft - DG.ChurnFrom) / (DG.ChurnFull - DG.ChurnFrom), 0, 1);
	const double Deep = Mark * (1 - DG.Slump * Churned) * (bDeep ? MarkVariation(In.Point.x, In.Point.z) : 1.0);
	if (bDeep)
	{
		// Deep: ploughed. Its footprint: the tread's half width, and half the chord of a wheel sunk this far.
		const double HalfWid = In.HalfWidth > 0 ? In.HalfWidth : DG.Tread;
		const double HalfLen = Clamp(std::sqrt(std::fmax(0.0, 2 * R * Deep - Deep * Deep)), 0.08, 0.6 * R);
		const double Wet = WetOf(St.Soft);
		const double Fx = In.Vx < 0 ? -In.F.x : In.F.x, Fz = In.Vx < 0 ? -In.F.z : In.F.z; // (the way it rolls: its bow wave goes there)
		if (In.Tracked)
		{
			// (A track's plates press its whole width: one plough as wide as the plates.)
			Dig->Plough(In.Point.x, In.Point.z, Deep, Fx, Fz, Track.Width * 0.5, HalfLen, Wet);
		}
		else Dig->Plough(In.Point.x, In.Point.z, Deep, Fx, Fz, HalfWid, HalfLen, Wet);
		return;
	}
	if (In.Tracked)
	{
		// (A track's mark is as wide as its plates: pressed at `Press` places across them.)
		for (int k = 0; k < Track.Press; k++)
		{
			const double o = ((k + 0.5) / Track.Press - 0.5) * (Track.Width - DG.Tread);
			Dig->Press(In.Point.x + In.S.x * o, In.Point.z + In.S.z * o, Deep);
		}
	}
	else Dig->Press(In.Point.x, In.Point.z, Deep);
}
} // namespace MudContact
} // namespace DeadIronSim
