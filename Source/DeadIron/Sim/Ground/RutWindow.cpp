// The rut picture's window and the patch's place (RutWindow.h).
#include "Ground/RutWindow.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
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
			// Several wheel contacts can dirty the same texels before a frame.
			// Join only exact rectangular unions in the same wrapped tile.
			// Bound the search even on a large map redraw.
			bool Merged = false;
			for (size_t K = Out.size(), Left = 16; K && Left; --Left)
			{
				FRutRegion& A = Out[--K];
				if (A.I0 - A.Tx != R.I0 - R.Tx || A.J0 - A.Ty != R.J0 - R.Ty) continue;
				const int X = std::min(A.Tx, R.Tx), Y = std::min(A.Ty, R.Ty);
				const int Right = std::max(A.Tx + A.W, R.Tx + R.W);
				const int Bottom = std::max(A.Ty + A.H, R.Ty + R.H);
				const int DX = std::min(A.Tx + A.W, R.Tx + R.W) - std::max(A.Tx, R.Tx);
				const int DY = std::min(A.Ty + A.H, R.Ty + R.H) - std::max(A.Ty, R.Ty);
				if (DX < 0 || DY < 0 || (Right - X) * (Bottom - Y) != A.W * A.H + R.W * R.H - DX * DY) continue;
				A = {A.I0 - A.Tx + X, A.J0 - A.Ty + Y, X, Y, Right - X, Bottom - Y};
				Merged = true;
				break;
			}
			if (!Merged) Out.push_back(R);
			I = Iend + 1;
		}
		J = Jend + 1;
	}
}

long long FRutWindow::Queued() const
{
	long long N = 0;
	for (size_t K = 0; K + 3 < Later.size(); K += 4) N += (long long)(Later[K + 2] - Later[K] + 1) * (Later[K + 3] - Later[K + 1] + 1);
	return N;
}

std::vector<FRutRegion> FRutWindow::Follow(double X, double Z, FDigMap& Map, int Budget)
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
		// A new game, a new survey, or a jump: the whole window again (nothing queued is wanted now).
		AddRegion(Oi, Oj, Oi + Size - 1, Oj + Size - 1, Out);
		Later.clear();
		Map.Redraw.clear();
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
	// Whole tiles changed at once: queued, and drawn a budget's worth a frame.
	for (size_t K = 0; K + 3 < Map.Redraw.size(); K += 4)
	{
		const int A[4] = {Map.GridOf(Map.Redraw[K]), Map.GridOf(Map.Redraw[K + 1]), Map.GridOf(Map.Redraw[K + 2]), Map.GridOf(Map.Redraw[K + 3])};
		Later.insert(Later.end(), A, A + 4);
	}
	Map.Redraw.clear();
	size_t Done = 0;
	long long Left = Budget;
	while (Done + 3 < Later.size() && Left > 0)
	{
		int* L = &Later[Done];
		// Clipped to where the window is now (what has gone out of it is read afresh when it comes back in).
		const int I0 = std::max(L[0], Oi), J0 = std::max(L[1], Oj);
		const int I1 = std::min(L[2], Oi + Size - 1), J1 = std::min(L[3], Oj + Size - 1);
		if (I1 < I0 || J1 < J0)
		{
			Done += 4;
			continue;
		}
		// As many whole rows as the budget allows (always one), the rest left for the next frame.
		const int W = I1 - I0 + 1;
		const int Rows = static_cast<int>(std::max<long long>(1, std::min<long long>(J1 - J0 + 1, Left / W)));
		AddRegion(I0, J0, I1, J0 + Rows - 1, Out);
		Left -= (long long)Rows * W;
		if (J0 + Rows > J1) Done += 4;
		else
		{
			L[0] = I0;
			L[1] = J0 + Rows;
			L[2] = I1;
			L[3] = J1;
		}
	}
	Later.erase(Later.begin(), Later.begin() + static_cast<std::ptrdiff_t>(Done));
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
