// WHERE RUST IS DEEPEST, AND WHERE IT STARTS: Dead Iron's rust field (reference/dead-iron-64766a9
// src/sim/rustField.ts, change sets 271 and 297), in plain C++17.
//
// One smooth field over a truck's design frame (m), lowest where the rust has eaten deepest: a coarse
// value noise (patches a hand or two across, where the wet has sat) with a finer one over it (their
// ragged edges and the pin holes beside them). It is LOWERED where rust starts (`Prone`):
//   - every EDGE of a panel and where two panels meet (paint pulls thin over an edge, a seam holds water);
//   - the BOTTOM of an upright panel (a door's lower lip, a tailgate's base, a wing's hem): water runs
//     down and sits there;
//   - LOW on her (sills, round the wheels): spray, mud and road salt;
//   - and (Dead Iron UE, the person's ask, 28 Nov 2026) the FLOORS water lies on: a lying panel facing
//     up (a footwell, her bed, a step) holds puddles, worst along where it meets the walls round it.
// A part's metal is surface rust (bloom) where the field is under BloomCut, thick scale under ThickCut,
// rusted THROUGH (a hole) under HoleCut. Each cut is chosen so its share of the surface is what the
// part's condition says (CutFor), so an old wreck has more and bigger holes than a tired one in the
// same places: as rust grows the holes open out from the deepest patches, edges and lips first.
//
// The paint material works out the SAME field from the same integer hash (Tools/vehicle_look/rust.hlsl,
// checked against this file by SimTest/Condition), so what you see is what the rules find. Nothing in it
// is random at run time.
//
// Where rust starts is read from each point's RUST BOX (Dead Iron view/geometry.ts rustBoxes): its
// distances to its piece's edges along the piece's two largest ways, [lo A, hi A, lo B, hi B] m; all 0
// unknown. A lying piece (its thinnest way up) has its lo B written as -1 - lo B (Dead Iron adds 100,
// but a mesh's UVs are 16-bit floats in Unreal: 100.05 can't be told from 100). The vehicle exporter writes it into every part's .glb as
// TEXCOORD_1 (lo A, hi A) and TEXCOORD_2 (lo B, hi B).
#pragma once

#include "Vehicle/VecMath.h"

namespace DeadIronCondition
{
using DeadIronSim::V3;

struct RustTuning
{
	// Dead Iron CONFIG.restore.field: the coarse noise's share and both noises' scales (1/m).
	double Coarse = 0.62, CoarseScale = 3.2, FineScale = 11;
	double Ragged = 0.03;   // drawn only: the fine edge broken up this much more
	double Rim = 0.05;      // drawn only: how far up the field round a hole the metal is eaten thin
	// CONFIG.restore.prone.
	double Strength = 0.3, Mean = 0.42, Edge = 0.07, EdgeWeight = 0.75, Bottom = 0.16, BottomWeight = 1;
	double LowFrom = 0.45, LowTo = 1.3, Low = 0.35;
	double BloomFrom = 0.08, BloomMost = 0.62;
	double Chips = 0.3;     // drawn only: bloom's freckling of chips
	// Dead Iron UE: a floor facing up holds water (footwells, the bed): this much more along where it
	// meets its walls (within PoolEdge m of its edge), and PoolFloor over all of it.
	double PoolEdge = 0.14, PoolWeight = 0.35, PoolFloor = 0.15, PoolUp = 0.7;
	// CONFIG.restore.thick and holeShare.
	double ThickFrom = 0.35, ThickShare = 0.5, ThickMost = 0.85;
	double HoleShare = 0.3;
	// CONFIG.decay.holesFrom: from this age her sheet metal begins to rust through.
	double HolesFrom = 0.45;
};
const RustTuning& Tuning();

// A whole-number hash of a lattice point, 0..1 (the shader's RustHash).
double Hash(int I, int J, int K);
// Value noise: a number at each whole point, blended smoothly between them.
double Noise(double X, double Y, double Z);
// The field at a point of her design frame (m).
double Field(const V3& P);
// How much of "rust starts here" is true at a point: from its rust box (B0..B3), its height in her
// design frame (Y, m) and how far its face looks up (Up: the normal's y, -1..1).
double Prone(double B0, double B1, double B2, double B3, double Y, double Up = 0);
// The field where rust has started, at a point with its Prone.
double At(const V3& P, double ProneHere);
// The field's value under which `Share` (0..1) of a surface lies (-1 for none).
double CutFor(double Share);
// The cuts from a part's rust (0..1) and rust-through (Holes, 0..1); -1: none.
double BloomCut(double Rust);
double HoleCut(double Holes);
double ThickCut(double Rust, double Holes);
// How far a part of this age (0 sound .. 1 a wreck) is rusted through (Dead Iron restore.ts conditionOf).
double HolesOfAge(double Age);
} // namespace DeadIronCondition
