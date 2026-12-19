// THE RUT PICTURE'S WINDOW AND THE PATCH'S PLACE. Plain C++17, no Unreal headers: the bookkeeping the
// Unreal drawing (Source/DeadIron/Ground) does each frame, kept here so SimTest can check it.
//
// FRutWindow: a square texture of `Size` x `Size` texels on the dig map's own grid, covering the
// ground round the viewer. It never shifts: grid point (i, j) is always texel (i mod Size, j mod Size),
// so as the viewer moves only the rows and columns coming into the window are filled (Dead Iron's
// view/ruts.ts RutMap). `Follow` says which grid regions to copy from the map, each already split
// where it wraps round the texture's edge, so each is one UpdateTextureRegions rectangle.
//
// FPatchPlace: where the rut patch (the real rut geometry round the viewer) stands. It moves in whole
// base-ground cells, is a whole number of them wide, and its cells divide the base cell, so its rim
// lies on the base ground's own vertices (no seam, no overlap: Docs/Ground.md, "No z-fighting"). The
// base ground's vertices inside `HoleBox` are dropped out of the way by its material.
#pragma once

#include "Ground/DigMap.h"

#include <vector>

namespace DeadIronSim
{
/** A rectangle of grid points: map indices (I0, J0), texture texel (Tx, Ty), W x H points. */
struct FRutRegion
{
	int I0 = 0, J0 = 0;
	int Tx = 0, Ty = 0;
	int W = 0, H = 0;
};

class FRutWindow
{
public:
	/** `InSize` texels a side (a power of two is best), on the map's grid. */
	explicit FRutWindow(int InSize = 1024) : Size(InSize) {}

	int TexSize() const { return Size; }

	/**
	 * Keeps the window round (x, z) (m) and returns the grid regions to copy into the texture this
	 * frame: whole window on the first call, after a jump or if the map was wiped; otherwise the rows
	 * and columns that came in, and round every point the map says it touched. Reads the map's
	 * `Touched`, `Redraw` and `bWiped`; empties them. The map's `Redraw` (whole tiles changed at once: the
	 * wear level moving with the weather, a tile forgotten) is queued and drawn at most `Budget` points a
	 * frame, so it never redraws the whole picture in one frame (19 Dec: 467 ms in a storm).
	 */
	std::vector<FRutRegion> Follow(double X, double Z, FDigMap& Map, int Budget = DefaultBudget);

	/** Points a frame for the queued redraws: 16384 (8 rows of the 2048 picture, about 2 ms on Si-Beast). */
	static constexpr int DefaultBudget = 16384;
	/** Points still queued to redraw (within the window or not yet looked at). */
	long long Queued() const;

	/** The window's corner (grid indices). */
	int OriginI() const { return Oi; }
	int OriginJ() const { return Oj; }

	/** Splits a grid rectangle (clipped to the window) at the texture's wrap; appends to Out. */
	void AddRegion(int I0, int J0, int I1, int J1, std::vector<FRutRegion>& Out) const;

private:
	int Size;
	int Oi = 0, Oj = 0;
	bool bStarted = false;
	/** Grid rectangles waiting to be redrawn (i0, j0, i1, j1 each), oldest first. */
	std::vector<int> Later;
};

/** The patch's footprint (m) and the hole cut for it in the base ground. */
struct FPatchPlace
{
	double CentreX = 0, CentreZ = 0;
	double Half = 0;      // half its width (m)
	double HoleHalf = 0;  // half the width of the base ground's dropped square (m)
	bool bMoved = false;  // whether it moved this frame
};

class FPatchPlacer
{
public:
	/**
	 * `Span` m wide (rounded up to whole base cells, and to an even number of them), stepping in
	 * `Step` m (rounded to whole base cells, at least one) to keep the viewer near its middle.
	 */
	FPatchPlacer(double InBaseCell, double InSpan = 48.0, double InStep = 4.0);

	/** Moves the patch if the viewer at (x, z) has gone more than a step from its middle. */
	const FPatchPlace& Follow(double X, double Z);

	const FPatchPlace& Place() const { return Now; }
	double BaseCell() const { return Base; }
	int CellsAcross() const { return Cells; }

private:
	double Base;
	int Cells;     // base cells across the patch (even)
	int StepCells; // base cells a step
	bool bPlaced = false;
	FPatchPlace Now;
};
} // namespace DeadIronSim
