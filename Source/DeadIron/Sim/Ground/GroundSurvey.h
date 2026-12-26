// THE SURVEY: the ground's height before any wheel has touched it. Plain C++17, no Unreal headers.
//
// The rut patch (Docs/Ground.md) draws the survey's height plus the dig map's change, and its rim must
// meet the base ground's drawn mesh exactly so the two never overlap. So the base ground, whoever
// builds it, must draw exactly what `IGroundSurvey::Height` says: THE CONTRACT is
//
//   - heights at the vertices of a square grid, `Cell` m apart (2 m by default), vertex (i, j) at
//     (Origin.x + i * Cell, Origin.z + j * Cell);
//   - each cell split into two triangles along the diagonal from its (+x, -z) corner to its (-x, +z)
//     corner (Dead Iron's split), height linear on each triangle;
//   - no smoothing, no LOD morphing within 30 m of the view (the patch is 48 m across).
//
// `FGridSurvey` is that, as the reference the base ground's mesh builder and its tests use.
// Sim frame: metres, x and z across the ground, y up.
#pragma once

#include <cmath>
#include <utility>
#include <vector>

namespace DeadIronSim
{
class IGroundSurvey
{
public:
	virtual ~IGroundSurvey() = default;
	/** The surveyed ground's height at (x, z) (m), exactly as the base ground draws it. */
	virtual double Height(double X, double Z) const = 0;
	/** The base ground's grid spacing (m): the patch snaps in whole cells of it. */
	virtual double Cell() const = 0;
	/**
	 * Whether the base ground is drawn at (x, z): false where its mesh leaves a gap for something else
	 * to draw (a bridge's deck). The rut patch draws nothing there and shows no ruts there. Asked at the
	 * patch's 12.5 cm points, so a gap should follow whole base cells.
	 */
	virtual bool Drawn(double /*X*/, double /*Z*/) const { return true; }
	/**
	 * How soft the ground is at (x, z), 0 hard to 1 bog: how much a rut shows there, and where water
	 * stands in it (Sim/Ground/RutShade.h). The same name and meaning as ITerrain::Softness, so a ground
	 * that is both overrides both at once. Asked only where a wheel has pressed.
	 */
	virtual double Softness(double /*X*/, double /*Z*/) const { return 0.0; }
	/** How soft it is as the map was made, whatever the weather: how well its ruts hold water (Sim/Wet/Puddle.h). */
	virtual double DrySoftness(double X, double Z) const { return Softness(X, Z); }
	/** How steep it is at (x, z), rise over run, over a cell either side. */
	double Grade(double X, double Z) const
	{
		const double D = Cell();
		return std::hypot(Height(X + D, Z) - Height(X - D, Z), Height(X, Z + D) - Height(X, Z - D)) / (2.0 * D);
	}
};

/** Level ground (the grey-box yard until the map's terrain arrives). */
class FFlatSurvey final : public IGroundSurvey
{
public:
	explicit FFlatSurvey(double InTop = 0.0, double InCell = 2.0) : Top(InTop), CellSize(InCell) {}
	double Height(double, double) const override { return Top; }
	double Cell() const override { return CellSize; }

private:
	double Top;
	double CellSize;
};

/** Heights on a grid, `Cols` x `Rows` vertices, row by row (z outer). Outside it, the nearest edge. */
class FGridSurvey final : public IGroundSurvey
{
public:
	FGridSurvey(std::vector<double> InHeights, int InCols, int InRows, double InCell = 2.0, double InX0 = 0.0, double InZ0 = 0.0)
		: Heights(std::move(InHeights)), Cols(InCols), Rows(InRows), CellSize(InCell), X0(InX0), Z0(InZ0)
	{
	}

	double Cell() const override { return CellSize; }

	double At(int I, int J) const
	{
		I = I < 0 ? 0 : (I >= Cols ? Cols - 1 : I);
		J = J < 0 ? 0 : (J >= Rows ? Rows - 1 : J);
		return Heights[static_cast<size_t>(J) * static_cast<size_t>(Cols) + static_cast<size_t>(I)];
	}

	double Height(double X, double Z) const override
	{
		const double Fx = (X - X0) / CellSize;
		const double Fz = (Z - Z0) / CellSize;
		const int I = static_cast<int>(std::floor(Fx));
		const int J = static_cast<int>(std::floor(Fz));
		const double U = Fx - I;
		const double V = Fz - J;
		const double H00 = At(I, J), H10 = At(I + 1, J), H01 = At(I, J + 1), H11 = At(I + 1, J + 1);
		// The diagonal runs from (1, 0) to (0, 1): below it the (0, 0) triangle, above it the (1, 1) one.
		if (U + V <= 1.0) return H00 + U * (H10 - H00) + V * (H01 - H00);
		return H11 + (1.0 - U) * (H01 - H11) + (1.0 - V) * (H10 - H11);
	}

private:
	std::vector<double> Heights;
	int Cols;
	int Rows;
	double CellSize;
	double X0;
	double Z0;
};
} // namespace DeadIronSim
