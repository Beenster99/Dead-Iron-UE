// See Precip.h.
#include "Weather/Precip.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
namespace
{
double Clamp01(double V) { return V < 0.0 ? 0.0 : V > 1.0 ? 1.0 : V; }
double Smooth(double A, double B, double X)
{
	const double T = Clamp01((X - A) / (B - A));
	return T * T * (3.0 - 2.0 * T);
}
double Lerp(double A, double B, double T) { return A + (B - A) * T; }
} // namespace

// --- FCoverGrid ---------------------------------------------------------------------------------------------

FCoverGrid::FCoverGrid(int InN, double InCell)
	: N(std::max(8, InN)), Cell(std::max(1.0, InCell))
{
	Z.assign((size_t)N * N, Open);
	HeldX.assign((size_t)N * N, 0);
	HeldY.assign((size_t)N * N, 0);
	Have.assign((size_t)N * N, 0);
	Wat.assign((size_t)N * N, 0);
}

int FCoverGrid::CellOf(double V, double InCell) { return (int)std::floor(V / InCell); }

bool FCoverGrid::InWindow(int Cx, int Cy) const
{
	// The window: N cells across, the camera's cell at N/2 (so [C - N/2, C + N/2 - 1]).
	const int H = N / 2;
	return bCentred && Cx >= Cx0 - H && Cx < Cx0 - H + N && Cy >= Cy0 - H && Cy < Cy0 - H + N;
}

void FCoverGrid::Centre(int Cx, int Cy)
{
	if (bCentred && Cx == Cx0 && Cy == Cy0) return;
	Cx0 = Cx;
	Cy0 = Cy;
	bCentred = true;
	for (int S = 0; S < N * N; ++S)
		if (Have[S] && !InWindow(HeldX[S], HeldY[S]))
		{
			Have[S] = 0;
			Z[S] = Open;
			Wat[S] = 0;
			bDirty = true;
		}
}

void FCoverGrid::Set(int Cx, int Cy, float InZ, bool bWater)
{
	if (!InWindow(Cx, Cy)) return;
	const int S = Slot(Cx, Cy);
	const uint8_t W = bWater ? 1 : 0;
	if (!Have[S] || HeldX[S] != Cx || HeldY[S] != Cy || std::fabs(Z[S] - InZ) > 1.0f || Wat[S] != W) bDirty = true;
	Have[S] = 1;
	HeldX[S] = Cx;
	HeldY[S] = Cy;
	Z[S] = InZ;
	Wat[S] = W;
}

bool FCoverGrid::WaterAt(double X, double Y) const
{
	const int Cx = CellOf(X, Cell), Cy = CellOf(Y, Cell);
	return Known(Cx, Cy) && Wat[Slot(Cx, Cy)] != 0;
}

bool FCoverGrid::Known(int Cx, int Cy) const
{
	if (!InWindow(Cx, Cy)) return false;
	const int S = Slot(Cx, Cy);
	return Have[S] && HeldX[S] == Cx && HeldY[S] == Cy;
}

float FCoverGrid::StopZ(double X, double Y) const
{
	const int Cx = CellOf(X, Cell), Cy = CellOf(Y, Cell);
	return Known(Cx, Cy) ? Z[Slot(Cx, Cy)] : Open;
}

void FCoverGrid::Next(int Budget, int Near, std::vector<std::pair<int, int>>& Out)
{
	Out.clear();
	if (!bCentred || Budget <= 0) return;
	const int H = N / 2;
	// 1. Cells in the window never looked at, ring by ring out from the camera.
	for (int R = 0; R <= H && (int)Out.size() < Budget; ++R)
	{
		for (int Dy = -R; Dy <= R && (int)Out.size() < Budget; ++Dy)
		{
			const bool Edge = Dy == -R || Dy == R;
			for (int Dx = -R; Dx <= R && (int)Out.size() < Budget; Dx += Edge ? 1 : 2 * R)
			{
				const int Cx = Cx0 + Dx, Cy = Cy0 + Dy;
				if (InWindow(Cx, Cy) && !Known(Cx, Cy)) Out.emplace_back(Cx, Cy);
				if (R == 0) break;
			}
		}
	}
	// 2. Again, what is near (half of what is left), then the rest of the window (the other half).
	int Left = Budget - (int)Out.size();
	if (Left <= 0) return;
	const int NearSide = std::min(N, 2 * std::max(0, Near) + 1);
	const int NearAll = NearSide * NearSide;
	const int NearTake = std::min(NearAll, (Left + 1) / 2);
	for (int K = 0; K < NearTake; ++K)
	{
		const int I = (NearCursor + K) % NearAll;
		Out.emplace_back(Cx0 - NearSide / 2 + I % NearSide, Cy0 - NearSide / 2 + I / NearSide);
	}
	NearCursor = (NearCursor + NearTake) % NearAll;
	Left = Budget - (int)Out.size();
	const int All = N * N;
	for (int K = 0; K < Left; ++K)
	{
		const int I = (FarCursor + K) % All;
		Out.emplace_back(Cx0 - H + I % N, Cy0 - H + I / N);
	}
	FarCursor = (FarCursor + std::max(0, Left)) % All;
}

void FCoverGrid::Edges(float Drop, int Near, std::vector<FEdge>& Out) const
{
	Out.clear();
	if (!bCentred) return;
	static const int Dx[4] = {1, -1, 0, 0}, Dy[4] = {0, 0, 1, -1};
	for (int Y = Cy0 - Near; Y <= Cy0 + Near; ++Y)
		for (int X = Cx0 - Near; X <= Cx0 + Near; ++X)
		{
			if (!Known(X, Y)) continue;
			const float Top = Z[Slot(X, Y)];
			for (int D = 0; D < 4; ++D)
			{
				if (!Known(X + Dx[D], Y + Dy[D])) continue;
				const float Fall = Top - Z[Slot(X + Dx[D], Y + Dy[D])];
				if (Fall >= Drop) Out.push_back({X, Y, D, Fall, Top});
			}
		}
}

// --- How it looks ---------------------------------------------------------------------------------------------

double SnowShare(double Air)
{
	return 1.0 - Smooth(0.5, 2.5, Air);
}

FPrecipLook PrecipLook(double RainMmH, double SnowCmH, double Air)
{
	(void)Air;
	FPrecipLook L;
	const double R = std::max(0.0, RainMmH), S = std::max(0.0, SnowCmH);
	if (R + S <= 0.01) return L;
	// Snow's share of what falls (a centimetre of snow is about a millimetre of water).
	const double Sn = S / (R + S);
	L.Snow = Sn;
	// Rain: drizzle (0.3 mm/h) a fine scatter of short, slow, faint drops; steady (1.5) a fair fall;
	// a downpour (6 to 9) dense and long, with the far sheets and the mist.
	const double RainNear = R > 0.01 ? Clamp01(0.15 + 0.85 * std::sqrt(R / 9.0)) : 0.0;
	const double RainFar = Smooth(0.6, 6.0, R);
	const double RainFall = 400.0 + 500.0 * Clamp01(R / 4.0);
	const double RainAlpha = 0.3 + 0.25 * Clamp01(R / 6.0);
	// Snow: light (0.5 cm/h) a few drifting flakes, heavy (3+) a thick fall closing the view in.
	const double SnowNear = S > 0.01 ? Clamp01(0.2 + 0.8 * std::sqrt(S / 3.0)) : 0.0;
	const double SnowFar = Smooth(0.3, 3.0, S);
	L.Near = Lerp(RainNear, SnowNear, Sn);
	L.Far = Lerp(RainFar, SnowFar, Sn);
	// (Snow about 0.85 m/s, its flakes from 0.6 to 1.15: dry snow drifts down, it never streaks as rain does.)
	L.Fall = Lerp(RainFall, 85.0, Sn);
	L.Alpha = Lerp(RainAlpha, 0.75, Sn);
	// (As solid as the near ones: they are drawn no wider than they are, so fainter for that alone.)
	L.FarAlpha = Lerp(0.25 + 0.25 * RainFar, 0.25 + 0.2 * SnowFar, Sn);
	// (A sixtieth of a second's fall: a drop at 8 m/s streaks 13 cm.)
	L.Stretch = Lerp(0.0167, 0.004, Sn);
	// (A middling drop's own width: 1 mm in drizzle, 1.8 in a downpour. Each is 0.6 to 2 times it.)
	L.Width = Lerp(0.1 + 0.08 * Clamp01(R / 6.0), 0.7 + 0.5 * Clamp01(S / 3.0), Sn);
	L.WidthPerCm = Lerp(0.0006, 0.0016, Sn);
	L.Swirl = 30.0 * Sn;
	L.Splash = 600.0 * Clamp01(R / 6.0) * (1.0 - Sn);
	L.Mist = std::max(Smooth(3.0, 9.0, R) * (1.0 - Sn), Smooth(1.5, 4.0, S) * Sn * 0.8);
	return L;
}

// --- Gusts --------------------------------------------------------------------------------------------------

double GustAt(double T, double Wind, double Gust)
{
	// Three swells of incommensurate periods (23 s, 9.3 s, 4.1 s), sharpened so a gust is a burst
	// rather than a sway; how far above the mean it goes is the gusts' share of the wind.
	const double TwoPi = 6.283185307179586;
	const double W = 0.5 + 0.5 * (0.5 * std::sin(T * TwoPi / 23.0) + 0.3 * std::sin(T * TwoPi / 9.3 + 1.7) + 0.2 * std::sin(T * TwoPi / 4.1 + 0.6));
	const double Share = Gust > 0.1 ? Clamp01((Gust - Wind) / Gust) : 0.0;
	return Clamp01(W * W * Share * 1.6);
}
} // namespace DeadIronSim
