// The rut picture's window and the patch's place (RutWindow.h).
#include "Ground/RutWindow.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace DeadIronSim
{
namespace
{
inline int WrapTo(int A, int N)
{
	const int M = A % N;
	return M < 0 ? M + N : M;
}
} // namespace

void FRutWindow::AddRegion(int I0, int J0, int I1, int J1, std::vector<FRutRegion>& Out) const
{
	I0 = std::max(I0, Oi);
	J0 = std::max(J0, Oj);
	I1 = std::min(I1, Oi + Size - 1);
	J1 = std::min(J1, Oj + Size - 1);
	if (I1 < I0 || J1 < J0) return;
	// Within the window a rectangle wraps at most once each way: up to four pieces.
	for (int J = J0; J <= J1;)
	{
		const int Ty = WrapTo(J, Size);
		const int Jend = std::min(J1, J + (Size - Ty) - 1);
		for (int I = I0; I <= I1;)
		{
			const int Tx = WrapTo(I, Size);
			const int Iend = std::min(I1, I + (Size - Tx) - 1);
			FRutRegion R;
			R.I0 = I;
			R.J0 = J;
			R.Tx = Tx;
			R.Ty = Ty;
			R.W = Iend - I + 1;
			R.H = Jend - J + 1;
			Out.push_back(R);
			I = Iend + 1;
		}
		J = Jend + 1;
	}
}

std::vector<FRutRegion> FRutWindow::Follow(double X, double Z, FDigMap& Map)
{
	std::vector<FRutRegion> Out;
	const int Ni = Map.GridOf(X) - Size / 2;
	const int Nj = Map.GridOf(Z) - Size / 2;
	const int Di = bStarted ? Ni - Oi : Size;
	const int Dj = bStarted ? Nj - Oj : Size;
	const int WasI = Oi, WasJ = Oj;
	bStarted = true;
	Oi = Ni;
	Oj = Nj;
	if (Map.bWiped || std::abs(Di) >= Size || std::abs(Dj) >= Size)
	{
		// A new game, a tile forgotten, or a jump: the whole window again.
		AddRegion(Oi, Oj, Oi + Size - 1, Oj + Size - 1, Out);
	}
	else
	{
		// The columns and rows that have just come into the window.
		if (Di > 0) AddRegion(WasI + Size, Oj, Oi + Size - 1, Oj + Size - 1, Out);
		if (Di < 0) AddRegion(Oi, Oj, WasI - 1, Oj + Size - 1, Out);
		if (Dj > 0) AddRegion(Oi, WasJ + Size, Oi + Size - 1, Oj + Size - 1, Out);
		if (Dj < 0) AddRegion(Oi, Oj, Oi + Size - 1, WasJ - 1, Out);
		// And round wherever the map changed (a tread's width plus the berm, as Dead Iron's).
		const FDigConfig& C = Map.Config();
		const int R = static_cast<int>(std::ceil((C.Tread + C.BermWidth + C.ShovelRadius) / C.Cell)) + 2;
		for (size_t K = 0; K + 1 < Map.Touched.size(); K += 2)
		{
			const int I = Map.GridOf(Map.Touched[K]);
			const int J = Map.GridOf(Map.Touched[K + 1]);
			AddRegion(I - R, J - R, I + R, J + R, Out);
		}
	}
	Map.Touched.clear();
	Map.bWiped = false;
	return Out;
}

FPatchPlacer::FPatchPlacer(double InBaseCell, double InSpan, double InStep) : Base(InBaseCell)
{
	Cells = static_cast<int>(std::ceil(InSpan / Base - 1e-9));
	if (Cells % 2) ++Cells;
	Cells = std::max(Cells, 4);
	StepCells = std::max(1, static_cast<int>(std::lround(InStep / Base)));
}

const FPatchPlace& FPatchPlacer::Follow(double X, double Z)
{
	Now.bMoved = false;
	const double StepM = StepCells * Base;
	if (bPlaced && std::fabs(X - Now.CentreX) <= StepM && std::fabs(Z - Now.CentreZ) <= StepM) return Now;
	// The middle on a whole base vertex, so with an even number of cells across the rim is too.
	Now.CentreX = std::round(X / Base) * Base;
	Now.CentreZ = std::round(Z / Base) * Base;
	Now.Half = Cells / 2 * Base;
	// The base's vertices strictly inside the rim drop; those on it stay and meet the patch's rim.
	Now.HoleHalf = Now.Half - 0.5 * Base;
	Now.bMoved = true;
	bPlaced = true;
	return Now;
}
} // namespace DeadIronSim
