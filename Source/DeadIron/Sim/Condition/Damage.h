// DENTS: where a fall, a roll, a tree or a rock has dented her, and the dents an old wreck has from
// years of knocks. Dead Iron's dynamic damage (reference/dead-iron-64766a9 src/sim/damage.ts, docs
// DAMAGE_PLAN.md DD1 and DD2) and its wreckage (src/view/truck/wreckage.ts: dealDents, knockDents,
// pressDents and refine), in plain C++17.
//
// What is modelled: her DAMAGE SKIN (her outline as stations along her, measured from her drawing:
// Dead Iron CONFIG.damage.skins) is spread with points, each with the way out of her there. Each tick
// (on the host, after her steps, with her speed from BEFORE the tick: her contact springs all but stop
// her within it), a point that has just gone into the ground, or a tree or rock, closing on it faster
// than Threshold, is a HIT. The hits of one tick near each other are one place; each place takes its
// share of her energy along the hit, less the threshold's (the panel springs back from less), and less
// again on soft ground, which gives way:
//
//   E = 1/2 m share (v^2 - v_t^2) (1 - soft softness),   depth = E / (crush * m in tonnes)
//
// The skin only FINDS hits: it pushes nothing, so her handling is exactly as before.
//
// A knock is then put onto the parts it reaches, in each part's own frame (Condition.h PartDent), found
// on the part's drawn surface along the way in (Dead Iron's view did that with a ray), so a door keeps
// its dents when it comes off. Drawn, each is crumpled (a few smaller hollows and bulges round it, a
// wide one crushed flat-floored) and pressed into the part's triangles, cut finer where it reaches
// (Press below), so even a big flat panel can dent.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Vehicle/Ground.h"
#include "Vehicle/VecMath.h"

namespace DeadIronCondition
{
using DeadIronSim::Quat;
using DeadIronSim::V3;

struct DamageTuning
{
	// Dead Iron CONFIG.damage.
	double Threshold = 4.0, Share = 0.5, Soft = 0.6, Crush = 20000, Least = 0.012, Deepest = 0.16;
	double RadiusLo = 0.22, RadiusHi = 0.6, Merge = 0.3, Deepen = 0.6;
	int Most = 40, PerTick = 3;
	double Spacing = 0.35, TreeHeight = 2.2;
	// CONFIG.damage.look: how a dent is drawn.
	double EdgeLo = 0.05, EdgeHi = 0.1;
	int CrumpleLo = 4, CrumpleHi = 9;
	double SubLo = 0.25, SubHi = 0.45, SubDepthLo = 0.3, SubDepthHi = 0.6, Bulge = 0.3, CrushFrom = 0.42, CrushFlat = 0.45;
	// Its crease (CreaseOf): a sharp fold through it, two straight runs with a kink, its half length
	// LenLo..LenHi of the radius, as wide as Wide of the radius (WideLo..WideHi m), as deep as Deep of the
	// dent's depth; cut as fine as Edge of its width (at least EdgeFine m) where it runs.
	double CreaseLenLo = 0.6, CreaseLenHi = 0.8, CreaseWide = 0.08, CreaseWideLo = 0.012, CreaseWideHi = 0.04, CreaseDeep = 0.5;
	double CreaseEdge = 0.5, CreaseEdgeFine = 0.006;
	// CONFIG.decay.wreck: an old wreck's dents, how many from age 0 to 1, how wide and deep.
	int WreckLo = 1, WreckHi = 9;
	double WreckRadiusLo = 0.28, WreckRadiusHi = 0.7, WreckDepthLo = 0.05, WreckDepthHi = 0.17;
};
const DamageTuning& Damage();

// A dent in her (Dead Iron Knock): where (design frame, m), the way into her there (unit), how far
// across and how deep (m), and a seed for its crumple.
struct Knock
{
	V3 At, Into;
	double R = 0, Depth = 0;
	int Seed = 0;
};

struct SkinPoint
{
	V3 P, N;
};
// Her damage skin, made once per kind (design frame); empty for a kind with none (the tank, a trailer
// with no outline yet).
const std::vector<SkinPoint>& SkinOf(const std::string& Kind);
bool HasSkin(const std::string& Kind);

// What each skin point was last tick: how far into the ground or a tree (m; 0 or less, clear). The host's.
struct SkinMemory
{
	std::vector<float> Last;
};

// Where she is and how she is moving, as the sim has her (Dead Iron's world frame: m, y up).
struct Pose
{
	V3 Pos;     // her centre of mass
	Quat Rot;
	V3 Vel, AngVel;   // as the tick began
};

// Her knocks this tick: new dents put into Knocks, and how hard each place was hit (m/s over the
// threshold), for the crunch heard. Com: her centre of mass in her design frame. Mass: what she weighs
// now (kg, less the parts gone).
std::vector<double> StepDamage(const std::string& Kind, const Pose& P, const V3& Com, double Mass, const DeadIronSim::ITerrain& Ground,
	std::vector<Knock>& Knocks, SkinMemory& Memory);

// A dent put into a list: deepening one close by, or a new one (at most Most).
void AddKnock(std::vector<Knock>& List, const V3& At, const V3& Into, double Depth, int Seed);

// A dent as pressed (Dead Iron wreckage.ts Dent): where, the way in (unit), across and deep (m), and a
// crushed floor (full depth over Flat of its radius squared; 0 a smooth hollow). Negative depth bulges.
// A run of a crease (Wide > 0): a sharp V fold Wide across either side of the line CrA..CrB (m), Depth
// deep where its taper is 1, fading from TaperA at CrA to TaperB at CrB; At and R then only bound it.
// The runs of one crease share a Group (above 0): where two reach the same place, the deeper counts.
struct Dent
{
	Dent() = default;
	Dent(const V3& At0, const V3& Into0, double R0, double Depth0, double Flat0 = 0) : At(At0), Into(Into0), R(R0), Depth(Depth0), Flat(Flat0) {}
	V3 At, Into;
	double R = 0, Depth = 0, Flat = 0;
	V3 CrA, CrB;
	double Wide = 0, TaperA = 1, TaperB = 1;
	int Group = 0;
};
// A dent's crease (the paint cracks open along it, Tools/vehicle_look/rust.hlsl CreaseAt): a fold from
// A through a kink K to B, on the panel's plane through the dent's middle (m, its frame), Wide either side
// of the line, Depth deep at the kink. The same from the same dent; its line does not move as it is
// tapped out (only Depth, from the dent's depth, goes), so the cracked paint stays where it was.
struct Crease
{
	V3 A, K, B;
	double Wide = 0, Depth = 0;
};
Crease CreaseOf(const V3& At, const V3& Into, double R, double Depth, int Seed);
// How far P is from the run From..To, and where along it (0..1, into At if given).
double ToRun(const V3& P, const V3& From, const V3& To, double* At);
// A knock drawn crumpled (Dead Iron knockDents): itself, smaller hollows and bulges round it, and its
// crease (a dent pushed in, not a bulge).
void Crumple(const V3& At, const V3& Into, double R, double Depth, int Seed, std::vector<Dent>& Out);

// A small repeatable random stream (Dead Iron's: the same numbers from the same seed).
struct Stream
{
	int64_t S = 1;
	explicit Stream(double Seed);
	double operator()();
};

// A mesh to dent: triangles (every three corners one), each corner Stride floats, its position at Pos
// (three floats) and its normal at Nrm (three floats, or -1 for none). Everything else is carried along
// and shared out between the pieces when a triangle is cut.
struct Mesh
{
	std::vector<float> V;
	int Stride = 3, Pos = 0, Nrm = -1;
	size_t Corners() const { return V.size() / size_t(Stride); }
};
// Presses Dents (in the mesh's own frame and units: Scale m to a unit, e.g. 100 for cm) into M, cutting
// its triangles finer first where they reach (Dead Iron refine: across the longest edge while a dent
// still reaches it and the edge is longer than a third of the dent's width, kept between EdgeLo and
// EdgeHi). Normals are tilted by the hollow's slope. Returns how many corners moved. MostCorners caps
// the cutting (a part is never cut past it; the dents are still pressed).
int Press(Mesh& M, const std::vector<Dent>& Dents, double Scale = 1.0, size_t MostCorners = 400000);
} // namespace DeadIronCondition
