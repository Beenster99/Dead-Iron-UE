// How a spray (or a blast) lands on a part as you work it: the maths of Torque Shed's spray mini game
// (torque-shed-ue Shed/TorqueSprayJob, itself spray_job.gd and spray_marks.gd), lifted out of Unreal
// into plain C++17 so the same rules drive the spray can, the spray gun and the new sandblaster, and
// can be tested here.
//
// The part's surface is covered in points (its own triangles, sampled about Cell apart). The space round
// it is split into little cubes, each holding how many coats have landed there for each of the six ways
// a surface in it can face, and how much of that landed dry. The fan widens and thins with distance: in
// the sweet spot (Near to Far) a steady pass lays an even coat; too close and it piles on and runs; too
// far and it lands dry and rough; past Out it doesn't reach. Only surfaces facing the jet take it.
//
// For blasting the same model reads differently: a "coat" is a pass of grit, a full film is the old
// paint and rust off, and "runs" is grit held too long in one spot (pitting, a thin panel warped).
// Dry is grit arriving with too little force to cut (held too far off).
//
// Everything is in the part's own frame, centimetres. The Unreal side (Workshop/DISprayJob) samples the
// mesh, draws the cubes as a texture overlay on the part (M_SprayCoat), and sends the score to the host.
#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <vector>

#include "Vehicle/VecMath.h"

namespace DeadIronWorkshop
{
using DeadIronSim::V3;

namespace Spray
{
// spray_job.gd, in cm and seconds.
constexpr double Cell = 2.0;       // (finer than Torque Shed's 3 cm: crisper strokes, 1 Dec 2026)
constexpr int MaxPoints = 9000;    // (as many as a work map has: every one of its points is worked)
constexpr float Full = 0.8f;
constexpr float Done = 0.9f;
constexpr float AutoDone = 0.995f;
constexpr double Flow = 0.9;
constexpr double DRef = 80.0;
constexpr double Near = 50.0;
constexpr double Far = 130.0;
constexpr double DrySpan = 55.0;
constexpr double OutPast = 110.0;
constexpr double Slow = 15.0;
constexpr double Fast = 220.0;
constexpr double Voxel = 1.5;
constexpr int MaxDim = 64;
constexpr float CoatMax = 8.0f;
constexpr double Skim = 0.08;
constexpr double FaceOn = 0.55;
constexpr double WayOut = 60.0;
}

enum class EZone : uint8_t { Close, Good, Far, Out };
enum class EPace : uint8_t { Slow, Good, Fast };

// A tool: the fan's radius and flow at DRef, its falloff to the edge, coats before it runs, and how much
// wider its sweet spot is (Band) and nearer (NearScale, FarScale: the blaster works closer in).
struct Tool
{
	double Radius = 10, Rate = 10, Falloff = 0.35, RunLevel = 4.0, Band = 1.0;
	double NearScale = 1.0, FarScale = 1.0;
	// No distance game (the sandblaster, the person, 0.5.2: "remove mini game for sandblasting (I dont
	// want a proximity readout)"): from close in to the edge of its reach it cuts the same, never lands dry
	// and never pits; past its reach it doesn't get there.
	bool bEven = false;
	// walker.gd's tools: the can's round cone and the gun's wider, even fan.
	static Tool Can() { return {10.0, 10.0, 0.35, 4.0, 1.0, 1.0, 1.0}; }
	static Tool Gun() { return {13.0, 7.0, 0.15, 5.5, 1.0, 1.0, 1.0}; }
	// The sandblaster's nozzle: a hard cone that cuts fast (a powerful hand blaster: paint and rust off in
	// a pass or two) anywhere within its reach, about 1.8 m (the person, 1 Dec 2026: "sandblaster should
	// work from further away"; it was about a metre): no sweet spot, no pitting (bEven). FarScale 1.2 since
	// 0.11.0 (parts held up to 2.4 m off): it reaches about 2.8 m.
	// (0.13.0, the person: "the spray needs to be quicker": it cuts half as fast again, 9 to 13.5.)
	static Tool Blaster() { return {11.0, 13.5, 0.4, 1.0e6, 1.0, 0.4, 1.2, true}; }
	// The primer and spray guns since the clip-style rework (the person, 1 Dec 2026: "create this sort of
	// experience for sandblasting, priming and painting"): one stroke system for all three. A soft-edged
	// fan, a little wider and slower than the blaster's, laid wherever it lands within its reach: no
	// sweet spot, no runs, no dry spray (bEven). Each pass builds the coat up.
	static Tool Sprayer() { return {13.0, 7.5, 0.45, 1.0e6, 1.0, 0.4, 1.2, true}; }
	// The primer gun: the sprayer's fan, laying at under half its rate (0.13.0, the person: "The primer seemed to go
	// on far too quickly"), so a coat of primer takes two or three steady passes as the fine mask shows it.
	static Tool Primer() { return {13.0, 3.4, 0.45, 1.0e6, 1.0, 0.4, 1.2, true}; }
};

struct Fan
{
	EZone Zone = EZone::Out;
	double Radius = 0, Flow = 0, Dry = 0;
};

struct Stats
{
	float Covered = 0, Thin = 0, Runs = 0, Dry = 0, Even = 1, Coats = 0;
	int Seen = 0;
};

class Coverage
{
public:
	Tool T;
	// Optional: whether nothing else in the world (the floor, a stand, the rest of the truck) is in the
	// way of a spray coming in at a point P from direction D (both part frame). Torque Shed's line trace.
	std::function<bool(const V3& P, const V3& D)> WorldClear;

	// Starts on a part's surface: points and the way each faces (either way: Setup works out which way
	// is out by looking along the normal through the part's own cubes). False if nothing is left.
	// Fine: the surface sampled finer than the cubes (which cubes it passes through, so a line of sight
	// can't slip through the shell); if empty, Points are used.
	bool Setup(const std::vector<V3>& Points, const std::vector<V3>& Normals, const std::vector<V3>& Fine = {});
	// [near, far] for this tool.
	double SweetNear() const { return Spray::Near * T.NearScale / T.Band; }
	double SweetFar() const { return Spray::Far * T.FarScale * T.Band; }
	Fan FanAt(double Dist) const;
	// The first point along a line from Eye along Dir (part frame) within Width of it: false if none.
	bool SurfaceHit(const V3& Eye, const V3& Dir, double Width, V3& OutAt, V3& OutNormal, double& OutT) const;
	double HitWidth() const { return std::fmax(3.5, PointSpacing * 0.8); }
	// One frame of spraying from Eye along Dir onto the surface at At (part frame). Not firing, it only
	// works out the zone and pace. Returns the cubes it coated.
	int Step(double Dt, const V3& Eye, const V3& Dir, bool bHit, const V3& At, bool bFiring);
	Stats Measure() const;
	static float Quality(const Stats& S);
	bool Ready() const { return Last.Seen > 0 && Last.Covered >= Spray::Done; }
	bool Complete() const { return Last.Seen > 0 && Last.Covered >= Spray::AutoDone; }

	// For drawing: the mask's place and size, its cubes, and two BGRA atlases of their z slices side by
	// side (A: r +x, g -x, b +y, a -y; B: r +z, g -z, b how much landed dry, a 255), coats / 8 to 255.
	V3 Origin;
	int Dims[3] = {1, 1, 1};
	double Vx = Spray::Voxel;
	int Grid = 1;
	int AtlasW = 1, AtlasH = 1;
	std::vector<uint8_t> BytesA, BytesB;
	int DirtyLo = 1 << 30, DirtyHi = -1;   // the atlas tile rows changed since ClearDirty
	void ClearDirty() { DirtyLo = 1 << 30; DirtyHi = -1; }

	EZone Zone = EZone::Out;
	EPace Pace = EPace::Good;
	double Speed = 0;
	Stats Last;
	const std::vector<V3>& SurfacePoints() const { return Points; }
	// Which of Setup's points each surface point came from (a sheet open both sides is two of them).
	const std::vector<int>& SourceOf() const { return Source; }
	// How fully covered surface point I is now, 0 .. 1 (a full film at 1).
	float CoverAt(size_t I) const { return I < Points.size() ? std::min(1.0f, CoatsFacing(Vox[I], Normals[I]) / Spray::Full) : 0.0f; }

private:
	std::vector<V3> Points, Normals;
	std::vector<int> Source;
	std::vector<int> Vox;
	double PointSpacing = Spray::Cell;
	std::vector<float> Coats, DryAmt, Landed;
	std::vector<uint8_t> Occupied;
	V3 LastAt;
	bool bHasLast = false;

	int IndexOf(const V3& P) const;
	bool ClearWay(const V3& P, const V3& D) const;
	bool OpenSide(const V3& P, const V3& N) const;
	int Paint(const V3& At, const V3& Along, double Reach, double Amount, double Dryness);
	float CoatsFacing(int I, const V3& N) const;
	float DryOf(int I) const;
	void Store(int I);
};

// Points about Spacing apart over triangles (Pos, every three Idx a triangle), each with its face's
// normal: Torque Shed's low-discrepancy spread (the R2 sequence), so they don't clump.
void SampleTriangles(const std::vector<V3>& Pos, const std::vector<uint32_t>& Idx, double Spacing, std::vector<V3>& OutP, std::vector<V3>* OutN);
} // namespace DeadIronWorkshop
