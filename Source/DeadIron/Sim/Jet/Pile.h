// What comes off a part being worked and lands under it (the person's clip, 1 Dec 2026: grit and rust
// falling off the part and piling up on the mat under it). Plain C++17, drawn by Workshop/DISprayFx as
// low mounds on the floor; tested in SimTest/Jet.
//
//   Grit:      spent grit and the rust and old paint it took off: a sandy brown, darker where more rust
//              came off, heaped up under where the blast hits.
//   Overspray: a fine dusting of the paint or primer's colour, far less of it, spread wider.
//
// The floor is gridded in Cell-sized squares; each square holds one heap (how much, what colour). A heap
// stops growing up past MaxHeight and spills into its neighbours, so a long blast spreads rather than
// piling in one spot. It is drawn flat, as a fine speckle (the person, 0.9.0: "super fine spray, not
// great globs"): specks Speck cm across, as many of them as Cover() says, thinning out to its rim and
// overlapping its neighbours' so no grid shows. Heaps left alone settle and fade (swept away by feet and air) after a few
// minutes. Never more than MaxHeaps: the oldest, smallest go first. Cosmetic only: never saved, never
// replicated (every machine heaps its own from the jets it draws). Units: cm, seconds, +z up.
#pragma once

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronJet
{
using DeadIronSim::V3;

enum class EPile : uint8_t { Grit, Overspray };

struct Heap
{
	V3 At;                 // the middle of its square, on the floor
	double Amount = 0;     // cm^3
	double R = 0, G = 0, B = 0;   // colour, linear 0..1
	double Idle = 0;       // seconds since anything landed on it
	double Height() const;
	double Radius() const;
	// How much of the floor under it its specks cover, 0..1 (a thin mist of them to a dense layer).
	double Cover() const;
};

class Pile
{
public:
	static constexpr double Cell = 6.0;          // cm, a square of floor
	static constexpr double MaxHeight = 4.0;     // cm, a heap spills over past this
	static constexpr int MaxHeaps = 700;
	static constexpr double GritPerHit = 0.06;   // cm^3 a grit streak leaves (about 36 cm^3 a second's blast)
	static constexpr double SprayPerHit = 0.004; // overspray: a dusting
	static constexpr double SettleAfter = 180.0; // s left alone before a heap starts to go
	static constexpr double GoneIn = 240.0;      // s from then to gone
	// The drawing (Workshop/DISprayFx, /Game/Rooms/M_JetPile): one flat disc a heap, specks in it.
	static constexpr double Speck = 0.2;          // cm across a speck of dust or overspray (2 mm)
	static constexpr double DenseAt = 2.0;        // cm^3 in a square for about two thirds of it covered
	static constexpr double MostCover = 0.85;     // never a solid sheet: some floor shows between specks
	static constexpr double DrawLift = 0.08;      // cm the disc lies over the floor

	explicit Pile(uint32_t Seed = 1) : Rng(Seed ? Seed : 1) {}

	// Hits streaks met the part at At this frame; what came off falls to the floor at FloorZ under it,
	// scattered over Spread cm. Colour: the grit's, or the paint's (overspray). Rust 0..1: how much
	// rust came off with the grit (darker, redder).
	void Drop(EPile Kind, const V3& At, double FloorZ, int Hits, double R, double G, double B, double Rust = 0.0);
	// The ground's height at a point (x, y, cm), if the drawing side knows it: each landing then lies on
	// the ground where it fell, not at the height of the ground under the hit (0.10.0: grit scattered
	// under a bench beside the work; a heap past a step or the pit's edge would hang in the air). Not
	// set, or no ground there: the floor under the hit.
	std::function<bool(double X, double Y, double& Z)> GroundAt;
	// Time passes: idle heaps settle and go.
	void Step(double Dt);

	const std::vector<Heap>& Heaps() const { return All; }
	double Total() const;
	// Changed since the last Taken() (the drawing only updates then).
	bool Changed() const { return bChanged; }
	void Taken() { bChanged = false; }
	void Clear();

private:
	uint32_t Rng;
	std::vector<Heap> All;
	std::unordered_map<int64_t, int> Index;   // square -> heap
	bool bChanged = false;
	double Rand();
	static int64_t Key(int X, int Y) { return (int64_t(X) << 32) ^ int64_t(uint32_t(Y)); }
	void AddTo(int X, int Y, double Z, double Amount, double R, double G, double B, int Depth);
	void Reindex();
};
} // namespace DeadIronJet
