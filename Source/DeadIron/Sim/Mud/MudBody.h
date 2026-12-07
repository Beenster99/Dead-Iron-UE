// MUD ON A TRUCK'S BODY: where flung mud strikes her, and the coat it builds up there. Plain C++17, no
// Unreal headers (Docs/Mud.md).
//
// Her frame here is her design frame in the sim's axes, metres: x across her, y up from her ground line,
// z along her (Sim/Vehicle's frame; ADITruck::DesignFrame()).
//
//  - FMudShape: her solid parts as a grid of 8 cm cells, filled from her part meshes' boxes, with her
//    wheels' room carved out (a tyre and its bounce), so the mud a tyre slings meets the arch above it,
//    the mudguard behind it, her sills and her bed. A clod's path through it is marched: the first cell
//    it enters gives where it struck and which way the face it struck looks.
//  - FMudCoat: the mud stuck on her, box-projected: six faces of her bounds (left, right, front, back,
//    top, under), each a grid in one square tile of a shared texture. Each cell holds how thick the mud is
//    there (0 clean .. 1 caked, about 3 cm), how wet, and how lumpy (globs) rather than fine (spray).
//    A strike stamps a splat: a glob a lumpy blot with flecks thrown round it, streaked the way it was
//    going along the face; spray a fleck. The truck's materials read the tile by each pixel's place on
//    her and the way it faces (Tools/mud/coat.hlsl), so the coat stays put on her body as she moves.
//
// The coat is a look: every machine builds its own from the mud it sees flung (none of it is sent).
// The water washes it with the wetness system's own washing (Docs/Wet.md): wherever her replicated dirt
// bands drop (a ford, rain), the coat in that band drops with them.
#pragma once

#include "Vehicle/VecMath.h"

#include <array>
#include <cstdint>
#include <vector>

namespace DeadIronSim
{
// ---- Where her coat lies in a tile ----------------------------------------------------------------
// Faces: 0 her -x side, 1 her +x side, 2 her -z end, 3 her +z end, 4 her top (+y), 5 her underside.
// A face is split into layers by depth along its own axis, so mud on a surface deep inside her bounds
// (the inside of a wheel arch, the front of a rear mudguard) isn't drawn on her outer skin that faces the
// same way (her side, her front bumper): the sides two (her skin on that side: the outer eighth of her width; and deeper), the ends
// three (thirds of her length), top and underside two (below and above 0.55 of her height).
// Each (face, layer) has its own region of a 512-unit tile (Region); a, b (0..1) are the face's two axes
// across her bounds: sides (z, y), ends (x, y), top and underside (x, z), y from her ground line.
// Tools/mud/coat.hlsl does exactly the same sums (SimTest/Mud runs it as C++ against these).
namespace MudCoatLayout
{
/** Which face a normal (her frame) falls on: its largest axis, and that axis's sign. */
int FaceOf(const V3& N);
/** Which layer of that face a point (her frame, m) is in. */
int LayerOf(int Face, const V3& P, const V3& Lo, const V3& Hi);
/** A point in her frame (m) on a face, as that face's (a, b) across her bounds (Lo..Hi, y from 0). */
void FaceAB(int Face, const V3& P, const V3& Lo, const V3& Hi, double& A, double& B);
/** A (face, layer)'s region of the tile, in 512ths of it. */
void Region(int Face, int Layer, int& X0, int& Y0, int& W, int& H);
/** (a, b) on a face's layer to the tile's own 0..1 (u right, v down the tile). */
void TileUV(int Face, int Layer, double A, double B, double& U, double& V);
} // namespace MudCoatLayout

struct FMudShape
{
	double Cell = 0.08;
	V3 Lo, Hi;      // her solid bounds (m); the coat's box is these with y from 0
	int Nx = 0, Ny = 0, Nz = 0;
	std::vector<uint8_t> Solid;

	/** Starts again round these bounds (m, her frame). */
	void Reset(const V3& InLo, const V3& InHi, double InCell = 0.08);
	/** A part's box (m, her frame) made solid. */
	void AddBox(const V3& BoxLo, const V3& BoxHi);
	/**
	 * A wheel's room cut out: a tyre of `Radius` and `Width` on an axle across her (x) at `Hub`, and its
	 * bounce (`Up` m above, `Down` below) and `Margin` round it: the mud it throws starts in the clear.
	 */
	void CarveWheel(const V3& Hub, double Radius, double Width, double Up = 0.12, double Down = 0.08, double Margin = 0.03);
	bool IsSolid(const V3& P) const;
	bool Empty() const { return Nx == 0; }

	struct FStrike
	{
		V3 At;     // where it struck (m, her frame): the last clear point on its path
		V3 Normal; // the face it struck looks this way (a unit axis of her frame)
		// Struck on the front, back, top or underside of her outermost cells on a side (a sill's
		// leading edge, a mudguard's lip): that side's way (unit x), else 0. The mud wraps round onto her
		// side there, smeared along it the way it was going.
		V3 Wrap;
		V3 WrapAt; // on her side's surface
	};
	/** The path from A to B (her frame): true if it strikes her, and where. A path starting inside her goes until it is out. */
	bool Trace(const V3& A, const V3& B, FStrike& Out) const;

private:
	int Index(int I, int J, int K) const { return (K * Ny + J) * Nx + I; }
	bool CellOf(const V3& P, int& I, int& J, int& K) const;
};

struct FMudCoatConfig
{
	int Tile = 512;             // cells a side of her tile (a multiple of 512)
	double Thick = 0.03;        // m of mud at 1
	// (0.55 and 0.10 until 0.11: a minute in a bog caked her. Now it builds up over minutes, spray first.)
	double GlobAdd = 0.22;      // thickness a glob of 5 cm adds at its middle (more for bigger, by volume over area)
	double SpeckAdd = 0.15;     // and a fleck of spray (0.09 in 0.11: "hardly any splattering", 7 Dec 2026)
	double DryHalfLife = 900;   // s for the coat's wetness to halve (an ordinary day; DryRate scales it)
};

class FMudCoat
{
public:
	explicit FMudCoat(const FMudCoatConfig& InConfig = FMudCoatConfig(), uint32_t Seed = 3);

	/** Her coat box (m, her frame): Lo..Hi with y from 0 (her ground line). Clears the coat. */
	void SetBox(const V3& Lo, const V3& Hi);
	const V3& BoxLo() const { return Lo; }
	const V3& BoxHi() const { return Hi; }

	/**
	 * A strike: a clod of `Size` m struck her at `At` (her frame) on the face looking `Normal`, going `Vel`
	 * (m/s, her frame, relative to her). A glob (`bGlob`) leaves a lumpy blot, flecks round it if fast,
	 * smeared along the face the way it was going; a fleck of spray a speck. `Wet` 0..1.
	 */
	void Strike(const V3& At, const V3& Normal, const V3& Vel, double Size, bool bGlob, double Wet);

	/** Washing: the coat between heights Lo and Hi (m above her ground line) keeps `Keep` (0..1) of itself. */
	void Wash(double FromY, double ToY, double Keep);
	/**
	 * A pressure washer's jet (Docs/Washer.md) on the face looking `Normal` at `At` (her frame): the coat within
	 * `RadiusM` keeps `Keep` (0..1) of itself, all of that at the middle and less toward the edge, and
	 * what stays is soaked. Returns the mud it took off: full coat x m² (Volume() / Thick); WashedM2, the area of
	 * her band mud it washed off there (m²).
	 */
	double Scrub(const V3& At, const V3& Normal, double RadiusM, double Keep, double* WashedM2 = nullptr);
	/**
	 * Her band mud (her dirt bands, drawn everywhere at a height) washed off at each cell the jet has scrubbed:
	 * 0 not at all .. 1 all. Sent to her material in the coat's A, which takes the band mud off there, so the jet
	 * cleans where it hits and nowhere else (0.8.0 / 0.9.0: lowering her bands cleaned her wheels instead).
	 * Unwash: mud thrown up her again between those heights (m above her ground line) covers the washed cells.
	 */
	void Unwash(double FromY, double ToY);
	double WashedAt(int Face, const V3& P) const;
	/** Drying over Dt seconds at `Rate` (1 ordinary, more in sun and wind). */
	void Dry(double Dt, double Rate = 1);
	/** Her coat all off (a new truck, a full wash in the workshop). */
	void Clear();

	/** How thick (0..1) the coat is at a point on a face (her frame), and how wet; as her material reads it. */
	double ThickAt(int Face, const V3& P) const;
	double WetAt(int Face, const V3& P) const;
	/** Of the cells of a face's layer whose b (0..1 up the face) lies in [B0, B1): the share at least `Over` thick. */
	double Cover(int Face, int Layer, double B0, double B1, double Over = 0.15) const;
	/** The mud on her (sum of thickness x cell area, m³ at Thick m a unit). */
	double Volume() const;

	// ---- Upload --------------------------------------------------------------------------------------
	/** True if any cell changed since the last TakeDirty; the rectangle of cells (tile's own) that did. */
	bool TakeDirty(int& X0, int& Y0, int& W, int& H);
	/** Cells [X0, X0+W) x [Y0, Y0+H) as 8-bit B, G, R, A: B lumpy, G wet, R thick, A how much band mud is washed off. */
	void PackBGRA(int X0, int Y0, int W, int H, std::vector<uint8_t>& Out) const;

	int Tile() const { return Cfg.Tile; }
	const FMudCoatConfig& Config() const { return Cfg; }

private:
	struct FCellRect { int X0, Y0, W, H; double MetresU, MetresV; };
	FCellRect Rect(int Face, int Layer) const;
	int CellOf(int Face, const V3& P) const;
	void Blot(int Face, int Layer, double A, double B, double RadiusM, double StretchU, double StretchV, double Add, double Lumpy, double Wet);
	void Touch(int X, int Y);
	double Random();

	FMudCoatConfig Cfg;
	V3 Lo, Hi;
	std::vector<float> Thick, WetV, Lump, Washed;
	int DX0 = 0, DY0 = 0, DX1 = -1, DY1 = -1; // dirty rectangle (inclusive), empty when DX1 < DX0
	uint32_t State;
	double DryClock = 0;
};

// A truck as the flung mud sees her: her frame in the world (the sim's world frame, m, y up), her
// velocity, her shape and her coat.
struct FMudBody
{
	V3 Origin;                         // her ground line, world
	V3 Ax{1, 0, 0}, Ay{0, 1, 0}, Az{0, 0, 1}; // her x, y, z in the world (unit)
	V3 Vel;                            // m/s, world
	FMudShape Shape;
	FMudCoat Coat;
	double Radius = 0;                 // round her middle: a clod further than this can't touch her
	V3 Middle;                         // world

	V3 ToLocal(const V3& W) const { const V3 D = W - Origin; return V3(D.Dot(Ax), D.Dot(Ay), D.Dot(Az)); }
	V3 DirToLocal(const V3& D) const { return V3(D.Dot(Ax), D.Dot(Ay), D.Dot(Az)); }
	/** After the shape is built (or her frame moves): her middle and reach, for the quick test. */
	void UpdateReach();
	/** Builds the coat's box from the shape (y from her ground line) and clears it. */
	void FitCoat();
};
} // namespace DeadIronSim
