// The marks in the snow and the mud round the camera, and the wind's drifts round what stands in it
// (Docs/Weather.md "Lying snow"). Header only, like SnowGround.h, so the truck sim and the ground need
// nothing new to link.
//
//  - Tracks: a 64 m square round the camera in 6.25 cm cells, fixed to the world and wrapping (cell =
//    floor(x / 6.25 cm) mod 1024), two bytes a cell: how far the snow there has been pressed (0 none ..
//    255 packed down to the ground) and how deep a print is in wet mud (0 .. 255). Wheels and boots press
//    them (FEstateGround::PressSnow, ADICharacter); fresh snow and the wind fill the snow's back in, rain
//    washes the mud's out (Refill). The snow's depth under a wheel (FEstateGround::SnowAt) is what's left
//    of it, packed: the grip reads it. ADIWeatherFx sends the cells to the graphics card (RT_DISnowTracks)
//    for the ground's, roofs' and trucks' materials: the same marks the sim drives in.
//  - Drifts: the wind's, round what stands in it, in the cover picture's 50 cm cells (FCoverGrid: 128 across,
//    the same 64 m): deep in the lee of a wall, a truck, the shed, a little in front of it, scoured where it
//    is exposed. ADIWeatherFx works them from the cover picture and the wind; FEstateGround::SnowAt and the
//    materials (RT_DISnowCover's second channel) read them. Where none is known (far off, a server with no
//    view), WindDrift (SnowGround.h) alone: the same on both.
//
// Coordinates are the sim's: x and z in metres (the world's X / 100 and Y / 100).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace DeadIronSim
{
struct FSnowRect
{
	int X0 = 0, Y0 = 0, X1 = -1, Y1 = -1;   // slots, inclusive
};

class FSnowField
{
public:
	static constexpr int N = 1024;                 // track cells across
	static constexpr double Cell = 0.0625;         // m
	static constexpr double Span = N * Cell;       // 64 m
	static constexpr int DN = 128;                 // drift cells across (the cover picture's)
	static constexpr double DCell = 0.5;           // m
	static constexpr int Block = 64;               // the window moves in blocks of 4 m

	FSnowField() : Cells((size_t)N * N * 2, 0), DriftCells((size_t)DN * DN, 1.0f), DriftSet((size_t)DN * DN, 0) {}

	static int Slot(int I, int Size) { return ((I % Size) + Size) % Size; }
	static int CellOf(double M, double Size) { return (int)std::floor(M / Size); }

	// Where the camera is: the 64 m round it is kept; marks that fall out of it are forgotten.
	void SetFocus(double X, double Z)
	{
		const int Bx = CellOf(X, Cell * Block), Bz = CellOf(Z, Cell * Block);
		if (bFocus && Bx == FocusBx && Bz == FocusBz) return;
		if (bFocus && std::abs(Bx - FocusBx) < N / Block && std::abs(Bz - FocusBz) < N / Block)
		{
			// The blocks that come into the window on the far side start clean (they held marks 64 m off).
			for (int B = FocusBx; B != Bx; B += (Bx > FocusBx ? 1 : -1))
				ClearColumns((Bx > FocusBx ? B + N / Block / 2 : B - 1 - N / Block / 2) * Block);
			for (int B = FocusBz; B != Bz; B += (Bz > FocusBz ? 1 : -1))
				ClearRows((Bz > FocusBz ? B + N / Block / 2 : B - 1 - N / Block / 2) * Block);
		}
		else if (bFocus)
		{
			std::memset(Cells.data(), 0, Cells.size());
			Dirty(0, 0, N - 1, N - 1);
		}
		FocusBx = Bx;
		FocusBz = Bz;
		bFocus = true;
	}
	bool HasFocus() const { return bFocus; }

	// Whether a cell (absolute) is within the window round the focus.
	bool InWindow(int I, int J) const
	{
		if (!bFocus) return false;
		const int Ci = FocusBx * Block + Block / 2, Cj = FocusBz * Block + Block / 2;
		return std::abs(I - Ci) < N / 2 - Block && std::abs(J - Cj) < N / 2 - Block;
	}

	// Presses an oriented box (a tyre's patch, a boot's sole) into the snow (Channel 0) or the mud (1):
	// centre (x, z), half its length along Yaw (radians from +x toward +z) and half its width, Amount 0..1
	// at its middle, soft at the edges. Each cell keeps the deepest press.
	void Press(double X, double Z, double HalfLen, double HalfWid, double Yaw, double Amount, int Channel)
	{
		if (!bFocus || Amount <= 0.0) return;
		const double C = std::cos(Yaw), S = std::sin(Yaw);
		const double R = std::sqrt(HalfLen * HalfLen + HalfWid * HalfWid) + Cell;
		const int I0 = CellOf(X - R, Cell), I1 = CellOf(X + R, Cell), J0 = CellOf(Z - R, Cell), J1 = CellOf(Z + R, Cell);
		if (!InWindow(I0, J0) || !InWindow(I1, J1)) return;
		const double Edge = std::fmin(HalfWid, HalfLen) * 0.35 + 1e-4;
		bool bAny = false;
		for (int J = J0; J <= J1; ++J)
			for (int I = I0; I <= I1; ++I)
			{
				const double Dx = (I + 0.5) * Cell - X, Dz = (J + 0.5) * Cell - Z;
				const double U = std::fabs(Dx * C + Dz * S), V = std::fabs(-Dx * S + Dz * C);
				const double In = std::fmin(HalfLen - U, HalfWid - V) / Edge;
				if (In <= 0.0) continue;
				const double A = Amount * (In >= 1.0 ? 1.0 : In * In * (3.0 - 2.0 * In));
				uint8_t& Cv = Cells[((size_t)Slot(J, N) * N + Slot(I, N)) * 2 + Channel];
				const uint8_t Nv = (uint8_t)std::fmin(255.0, std::round(A * 255.0));
				if (Nv > Cv)
				{
					Cv = Nv;
					bAny = true;
				}
			}
		if (bAny) DirtyAbs(I0, J0, I1, J1);
	}

	// How far the snow at (x, z) is pressed (0 .. 1), and a print's depth in the mud (0 .. 1).
	double PressAt(double X, double Z) const { return At(X, Z, 0); }
	double PrintAt(double X, double Z) const { return At(X, Z, 1); }

	// Fills the marks back in: the snow's at SnowPerSecond (of a full press, a second: fresh snow, the
	// wind), the mud's at MudPerSecond (rain). A few rows a call; each row is visited every N / Rows calls.
	void Refill(double Dt, double SnowPerSecond, double MudPerSecond, int Rows = 32)
	{
		if (!bFocus) return;
		const double Visit = Dt * (double)N / Rows;
		SnowCarry += SnowPerSecond * Visit * 255.0;
		MudCarry += MudPerSecond * Visit * 255.0;
		const int Ds = (int)std::floor(SnowCarry), Dm = (int)std::floor(MudCarry);
		SnowCarry -= Ds;
		MudCarry -= Dm;
		for (int K = 0; K < Rows; ++K, RefillRow = (RefillRow + 1) % N)
		{
			if (Ds <= 0 && Dm <= 0) continue;
			uint8_t* Row = &Cells[(size_t)RefillRow * N * 2];
			bool bAny = false;
			for (int I = 0; I < N; ++I)
			{
				uint8_t& A = Row[I * 2];
				uint8_t& B = Row[I * 2 + 1];
				if (A && Ds > 0) { A = (uint8_t)(A > Ds ? A - Ds : 0); bAny = true; }
				if (B && Dm > 0) { B = (uint8_t)(B > Dm ? B - Dm : 0); bAny = true; }
			}
			if (bAny) Dirty(0, RefillRow, N - 1, RefillRow);
		}
	}

	// The drift (0.35 .. about 2.2 times the open depth) in a cover cell (absolute 50 cm cells), as
	// ADIWeatherFx works it from the cover picture; Known false clears it.
	void SetDrift(int Ci, int Cj, float Value, bool bKnown)
	{
		const size_t K = (size_t)Slot(Cj, DN) * DN + Slot(Ci, DN);
		DriftCells[K] = Value;
		DriftSet[K] = bKnown ? 1 : 0;
		DriftKey[K] = bKnown ? Key(Ci, Cj) : 0;
	}
	bool DriftAt(double X, double Z, double& Out) const
	{
		const int Ci = CellOf(X, DCell), Cj = CellOf(Z, DCell);
		const size_t K = (size_t)Slot(Cj, DN) * DN + Slot(Ci, DN);
		if (!DriftSet[K] || DriftKey[K] != Key(Ci, Cj)) return false;
		Out = DriftCells[K];
		return true;
	}
	const float* DriftData() const { return DriftCells.data(); }

	// The cells, two bytes each (snow, mud), N x N, and the slots changed since the last TakeDirty.
	const uint8_t* Data() const { return Cells.data(); }
	std::vector<FSnowRect> TakeDirty()
	{
		std::vector<FSnowRect> Out;
		Out.swap(DirtyRects);
		return Out;
	}

private:
	std::vector<uint8_t> Cells;
	std::vector<float> DriftCells;
	std::vector<uint8_t> DriftSet;
	uint32_t DriftKey[DN * DN] = {};
	std::vector<FSnowRect> DirtyRects;
	int FocusBx = 0, FocusBz = 0, RefillRow = 0;
	bool bFocus = false;
	double SnowCarry = 0.0, MudCarry = 0.0;

	static int Div(int I) { return I >= 0 ? I / DN : (I - DN + 1) / DN; }
	// (Which 64 m square a slot holds, so a drift worked out 64 m off isn't read here.)
	static uint32_t Key(int Ci, int Cj) { return ((uint32_t)(Div(Ci) + 32768) << 16 | (uint32_t)(Div(Cj) + 32768)) | 1u; }

	double At(double X, double Z, int Channel) const
	{
		const int I = CellOf(X, Cell), J = CellOf(Z, Cell);
		if (!InWindow(I, J)) return 0.0;
		return Cells[((size_t)Slot(J, N) * N + Slot(I, N)) * 2 + Channel] / 255.0;
	}
	void ClearColumns(int I0)
	{
		const int S = Slot(I0, N);
		for (int J = 0; J < N; ++J) std::memset(&Cells[((size_t)J * N + S) * 2], 0, (size_t)Block * 2);
		Dirty(S, 0, S + Block - 1, N - 1);
	}
	void ClearRows(int J0)
	{
		const int S = Slot(J0, N);
		std::memset(&Cells[(size_t)S * N * 2], 0, (size_t)Block * N * 2);
		Dirty(0, S, N - 1, S + Block - 1);
	}
	// A rectangle of absolute cells, split where it wraps.
	void DirtyAbs(int I0, int J0, int I1, int J1)
	{
		const int Si = Slot(I0, N), Sj = Slot(J0, N);
		const int Ei = Si + (I1 - I0), Ej = Sj + (J1 - J0);
		for (int Wj = 0; Wj < 2; ++Wj)
			for (int Wi = 0; Wi < 2; ++Wi)
			{
				const int A0 = Wi ? 0 : Si, A1 = Wi ? Ei - N : std::min(Ei, N - 1);
				const int B0 = Wj ? 0 : Sj, B1 = Wj ? Ej - N : std::min(Ej, N - 1);
				if (A1 >= A0 && B1 >= B0) Dirty(A0, B0, A1, B1);
			}
	}
	void Dirty(int X0, int Y0, int X1, int Y1)
	{
		// (Many small ones are merged: the upload is by rectangle.)
		if (DirtyRects.size() >= 24)
		{
			FSnowRect& R = DirtyRects.back();
			R.X0 = std::min(R.X0, X0); R.Y0 = std::min(R.Y0, Y0);
			R.X1 = std::max(R.X1, X1); R.Y1 = std::max(R.Y1, Y1);
			return;
		}
		DirtyRects.push_back(FSnowRect{X0, Y0, X1, Y1});
	}
};

// The one round this machine's camera (the game's; a test makes its own).
inline FSnowField& SnowField()
{
	static FSnowField* Field = new FSnowField();
	return *Field;
}
} // namespace DeadIronSim
