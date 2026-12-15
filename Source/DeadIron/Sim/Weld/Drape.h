// A steel plate laid ON its panel, and the weld beads round it (Docs/Weld.md), plain C++17.
//
// The person (14 Dec 2026, 0.16.0): "The plate needs to be flush to the surface to weld onto (not like in the pic
// where I cannot weld the hidden edges)". Until 0.16.0 a plate was a flat box on the plane of its hole's middle: over
// a door's curve or a lip its edges stood off the panel or sank into it. Now the plate is drawn draped over the panel's
// own triangles (its .glb, the shape the paint is drawn on): a grid over the plate, each point dropped onto the face
// under it, so the plate follows every curve and fold, and its edges, and the welds along them, lie on the metal.
//
// The welds: "The welds should appear as a weld does in 'ripples' ... and continue to glow red with heat and then cool
// through to a natural colour." BeadOf lays each welded run as a real bead: a crown about BeadWidthMm wide and
// BeadHeightMm high bridging the plate's edge to the panel, its surface stacked with ripples RipplePitchMm apart that
// curve back from the travel (the chevrons of a MIG run), and a narrow skirt either side for the heat tint. Each
// corner carries the run it belongs to, so the game can stamp when that run was laid and let it glow and cool
// (Weld/M_DIWeldBead: white-orange, then dull red by GlowSeconds, grey steel with straw-to-blue tint by CoolSeconds).
#pragma once

#include <cstdint>
#include <vector>

#include "Vehicle/VecMath.h"
#include "Weld/PartPlate.h"

namespace DeadIronWorkshop
{
struct GlbPrimitive;
}

namespace DeadIronWeld
{
using DeadIronSim::V3;
struct WeldTuning;

// The plate over its panel: a grid Nu by Nv over its face (U across, V up), each point where the face under it is.
struct Drape
{
	int Nu = 0, Nv = 0;
	std::vector<V3> P;         // on the panel's face (part frame, m)
	std::vector<V3> N;         // the face's way out there (toward the plate)
	std::vector<char> Hit;     // whether the panel is under it (false: hanging off its edge, filled from its neighbours)
	double HalfU = 0, HalfV = 0;
	double Missed = 0;         // the share of points with no panel under them
	double Gap = 0;            // the most any point lies off the plate's middle plane (m): how far it bends
	bool Valid() const { return Nu >= 2 && Nv >= 2 && int(P.size()) == Nu * Nv; }
	// The face under a point of the plate (u, v: from its middle along U and V, m), between the grid's points.
	V3 At(double U, double V) const;
	V3 NormalAt(double U, double V) const;
};

// The panel's triangles a plate can lie on (every primitive of the part: its sheet metal and the rest).
struct Panel
{
	std::vector<V3> A, B, C;
	void From(const std::vector<DeadIronWorkshop::GlbPrimitive>& Prims);
	bool Empty() const { return A.empty(); }
};

// The plate draped over the panel, a point every StepM (at least 3 along each side).
Drape DrapeOn(const Panel& Pn, const PartPlate& P, double StepM = 0.01);
// The plate brought down onto the face: its middle onto the panel under it, its face's way the draped face's mean
// (its turn kept). Moving it, the plate follows the curve without tipping off it.
void LieOn(PartPlate& P, const Drape& D, double ThickM);
// The plate cut back to the metal there is under it (D: it draped): rows of it mostly over nothing taken off its sides,
// down to LeastHalfM. A hole along a window frame or a door's rim, narrower than the cut with its overlap. True if cut.
bool TrimToPanel(PartPlate& P, const Drape& D, double LeastHalfM);

// A mesh in the part's own frame (glTF axes, m): every three Idx a triangle, facing along Nrm.
struct WeldMesh
{
	std::vector<V3> Pos, Nrm;
	std::vector<float> Uv;      // two a corner
	std::vector<int> Run;       // a corner's run of weld (BeadOf: Edge * EdgeSegs + i), -1 for the plate
	std::vector<uint32_t> Idx;
	void Clear() { Pos.clear(); Nrm.clear(); Uv.clear(); Run.clear(); Idx.clear(); }
	size_t Corners() const { return Pos.size(); }
};

// The plate as drawn: its top lying ThickM over the draped face, its four sides down to the panel. Uv: metres along
// U and V (the steel's texture at its true size).
void PlateOf(const Drape& D, const PartPlate& P, double ThickM, WeldMesh& Out);
// Its welded runs (Welded: PartPlate's bits) as beads along its edges. Uv: x metres along the edge (for the ripples'
// phase: Uv.x / pitch), y across the bead (-1 the plate's side of its crown .. +1 the panel's; out to +-2.4 the
// skirt). Run: each corner's run, for when it was laid.
void BeadOf(const Drape& D, const PartPlate& P, uint32_t Welded, double ThickM, const WeldTuning& T, WeldMesh& Out);
// A bead's crown height across it (t: -1..1) and along it (s, m), as BeadOf lays it (m): the ripples' profile.
double BeadCrown(double S, double T, const WeldTuning& Tn);
// Where a run of weld lies on the draped plate's edge (its middle), and the edge's point at a share A (0..1) along it.
V3 RunOn(const Drape& D, const PartPlate& P, int Seg, double ThickM);
} // namespace DeadIronWeld
