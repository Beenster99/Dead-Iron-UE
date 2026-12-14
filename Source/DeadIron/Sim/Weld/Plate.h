// WELDING A STEEL PLATE OVER A RUST HOLE (Docs/Weld.md), plain C++17. The person (30 Nov 2026): "To make
// it work you need plates of steel. A plate of steel is a 3D object which needs to be added to the shop
// for purchase. The steel is a basic size, say 30cm by 30cm. When you have it in hand it changes its shape
// to suit the hole you are pointing towards (this makes it easier rather than having to measure). It
// sticks over the hole and you can then run the welder along its edges to fix it over the hole. This is
// an alternative way of fixing a hole." (The other way is body filler: Sim/Condition/Filler.h.)
//
// WHERE THE HOLES ARE. A part's rust-through is drawn by the paint material from Dead Iron's rust field
// (Sim/Condition/RustField.h): metal is gone wherever the field, at a point of the panel, is under the
// part's hole cut. The same field is worked out here at points a couple of centimetres apart over every
// triangle of the part's sheet metal (its .glb's corners: position, normal and rust box, blended across
// each triangle as the material blends them), so the holes found are the holes drawn (OpenSpots).
//
// THE PLATE IN HAND. Pointed at a panel, the open spots near where the look meets it (within Reach) on
// the face toward you are gathered into the hole they belong to (spots touching spots), and a plate is
// cut to it (Fit): turned to lie along the hole's longest way, as long and wide as the hole plus Overlap
// all round, never smaller than Smallest and never more steel than the 30 x 30 cm plate bought (a long
// hole, rot along a door's bottom lip, gets a strip up to LongestCm long); on a hole bigger than that the
// plate is slid over it toward where you point, and the rest wants another plate. It stands on the
// panel's face over the hole.
//
// One plate closes the hole it was cut to: welded, every spot of that hole counts closed, though a long one
// (cut a strip at a time) may show past it until the whole panel is sound.
//
// WELDING. Stuck on, a plate's four edges are each welded in EdgeSegs runs: with the welder's torch, hold
// the button with the look on an edge (within EdgeNear of it) and the run there is laid in SegmentSeconds.
// Walk it along the edge. Once every run of every edge is done, the plate is welded: the holes under it
// are closed. When every open spot of the part is under a welded plate, the part is sound (Holes 0).
//
// The rules: as filler, a plate only goes on clean metal (blast the panel first: a weld won't take on rust
// or old paint) and only over open holes. Primer and paint wait until every plate on it is welded all
// round (PartPlate.h PlatesBeforePrimer). Painted over afterwards, the plates take the paint with it.
// Pin holes (no more than PinCm across) don't want plates: the panel is sound with them left.
#pragma once

#include <string>
#include <vector>

#include "Vehicle/VecMath.h"
#include "Weld/PartPlate.h"

namespace DeadIronSim
{
struct Json;
}

namespace DeadIronWorkshop
{
struct GlbPrimitive;
struct PartFinish;
}

namespace DeadIronWeld
{
using DeadIronSim::V3;

// Data/Weld/weld.json (hand-edited; its "about" says what each is).
struct WeldTuning
{
	double PlateCm = 30;          // a plate as bought, square
	double LongestCm = 90;        // the longest strip one plate's steel is cut to (for rot along a lip)
	double ThickMm = 1.5;         // its gauge
	double OverlapCm = 2.5;       // past the hole's edge all round
	double SmallestCm = 6;        // never cut smaller than this
	double ReachCm = 25;          // how near where you point a hole must be for the plate to go to it
	double SampleCm = 2;          // how finely a panel is looked over for its holes
	double SegmentSeconds = 0.35; // a run of weld laid
	double EdgeNearCm = 4;        // the look within this of an edge welds it
	double TorchLeadCm = 400;     // the torch's lead from the welder
	double ArcW = 3500;           // the welder's draw while its arc is struck
	double IdleW = 40;            // plugged in and idle (its fan)
	int MostPlates = 16;          // plates one part will take
	double PinCm = 4;             // a hole no bigger across than this is a pin hole: the panel is sound with a few left
	// The plate in hand moved, sized and turned freely (the person, 14 Dec 2026: "this needs to be freeform for the
	// user to move, resize and rotate into position"): each wheel step grows or shrinks it this much, or turns it this far.
	double SizeStepCm = 1;
	double TurnStepDeg = 5;
	// Welded this share of its runs, the rest finish themselves (the person, 14 Dec 2026: "When we start welding it can
	// autocomplete at 90%", as blasting, priming and painting do).
	double AutoDoneShare = 0.9;
	// The bead laid (Sim/Weld/Drape.h BeadOf): its width and crown, the ripples' pitch, and how long it glows: white-
	// orange while laid, dull red by GlowSeconds, its natural colour (grey steel, straw to blue heat tint either
	// side) once CoolSeconds have passed.
	double BeadWidthMm = 7;
	double BeadHeightMm = 1.8;
	double RipplePitchMm = 3.5;
	double GlowSeconds = 6;
	double CoolSeconds = 30;
};
bool ReadWeld(const DeadIronSim::Json& Root, WeldTuning& Out, std::string* Why = nullptr);
const WeldTuning& DefaultTune();

// A point of a part where the metal is rusted through (its own frame, glTF axes, m), and its face's normal.
struct Spot
{
	V3 P, N;
};

// The rust field's cut under which the part's holes are open now: its hole cut, lowered by any filler in
// them (Filler.h OpenCut); -1 when none are open.
double OpenCutOf(const DeadIronWorkshop::PartFinish& F);
// The open spots of a part, StepM apart over its sheet metal (DeadIronCondition::Holey surfaces), where
// the rust field is under Cut. Pivot: the part's pivot on her (glTF frame), for the field.
std::vector<Spot> OpenSpots(const std::vector<DeadIronWorkshop::GlbPrimitive>& Prims, const std::string& Part, const V3& Pivot, double Cut,
	double StepM);

// Whether a plate covers a point of its panel: within its edges, and within Depth of its face (a plate laid over a
// curved panel lies on it, not flat: a big one reaches further from its middle's plane, DepthOf).
bool Covers(const PartPlate& P, const V3& At, double Depth = 0.04);
double DepthOf(const PartPlate& P, double Least = 0.04);
// Which spots are under a plate (bWeldedOnly: only welded plates count): under it, or in the hole it was cut
// for (the patch shaped to the hole closes the whole of it once welded; a long one is cut a strip at a
// time, so its ends may show past the plate until the panel is sound). LinkM: spots this near are joined.
std::vector<bool> UnderPlates(const std::vector<Spot>& Open, const std::vector<PartPlate>& Plates, bool bWeldedOnly, double LinkM);
// How many spots aren't.
size_t Uncovered(const std::vector<Spot>& Open, const std::vector<PartPlate>& Plates, bool bWeldedOnly, double LinkM);

// "" if a plate can be stuck on this part now, else why not.
std::string StickCheck(const std::string& Part, const DeadIronWorkshop::PartFinish& F, const WeldTuning& T = DefaultTune());
// The plate cut to the open hole nearest At (part frame) on the face looking along Toward (unit, from the
// panel toward the eye), not already under a plate (stuck or welded). False, and why, if there is none
// within Reach. (Under: UnderPlates of Already, not welded only, if the caller keeps it; else worked out here.)
bool Fit(const std::vector<Spot>& Open, const std::vector<PartPlate>& Already, const V3& At, const V3& Toward, const WeldTuning& T, PartPlate& Out,
	std::string* Why = nullptr, const std::vector<bool>* Under = nullptr);
// A plate's size kept to what one bought plate's steel will cut to: no more steel than PlateCm square, no longer than
// LongestCm, no smaller than SmallestCm either way (halves, m).
void ClampSize(double& HalfU, double& HalfV, const WeldTuning& T);
// The way across a panel's face a plate turned by Turn (radians) lies along: Turn 0 is the face's own fixed way (from
// its normal alone, so the plate keeps its turn as it slides over a curve).
V3 AcrossAt(const V3& N, double Turn);
// The turn of a plate lying along U on a face looking along N (the inverse of AcrossAt).
double TurnOf(const V3& N, const V3& U);
// The plate in hand placed freely: its middle where the look meets the panel (At, part frame), lying on the face
// there (Toward: its way out, toward the eye), turned Turn, HalfU by HalfV (ClampSize'd). It must lie over an open
// hole not plated already (Seed: the one nearest its middle). False, and why, if not.
bool PlaceFree(const std::vector<Spot>& Open, const std::vector<PartPlate>& Already, const V3& At, const V3& Toward, double Turn, double HalfU,
	double HalfV, const WeldTuning& T, PartPlate& Out, std::string* Why = nullptr, const std::vector<bool>* Under = nullptr);
// The panel's coat as a number (primer, colour, finish, lacquer): a plate keeps the one it was stuck under.
int CoatSig(const DeadIronWorkshop::PartFinish& F);
// Whether a plate wears the panel's paint (sprayed since it was stuck) or is bare steel.
bool PaintedOver(const PartPlate& P, const DeadIronWorkshop::PartFinish& F);

// Corner K (0..3, round the plate: -U-V, +U-V, +U+V, -U+V) of its face toward you.
V3 Corner(const PartPlate& P, int K);
// Run Seg's middle (Seg = edge * EdgeSegs + i; edge E from corner E to corner E + 1).
V3 SegmentMid(const PartPlate& P, int Seg);
// The run of weld nearest At (part frame) within NearM of an edge, or -1. Measured across the plate's face (where the
// look meets the panel beside an edge, or the plate on it), so an edge laid over a curve is found all along it.
int SegmentNear(const PartPlate& P, const V3& At, double NearM);
// How many runs are welded.
int RunsWelded(const PartPlate& P);
// A run laid; true if it wasn't before.
bool WeldRun(PartPlate& P, int Seg);
// Once AutoDoneShare of its runs are laid, the rest are laid too (true if it finished it now).
bool AutoFinish(PartPlate& P, const WeldTuning& T = DefaultTune());
// The holes still open (bWeldedOnly: only welded plates close them), pin holes left out, biggest first:
// one of each hole's spots, how many it has, and how far it is across (m).
struct OpenHole
{
	size_t Spot = 0;
	size_t Spots = 0;
	double AcrossM = 0;
};
std::vector<OpenHole> HolesLeft(const std::vector<Spot>& Open, const std::vector<PartPlate>& Plates, bool bWeldedOnly, const WeldTuning& T = DefaultTune());
// After a plate is welded: once no hole but pin holes is left open, the part is sound: Holes 0 (and no
// filler left half done). True if it is now.
bool Settle(DeadIronWorkshop::PartFinish& F, const std::vector<Spot>& Open, const WeldTuning& T = DefaultTune());
} // namespace DeadIronWeld
