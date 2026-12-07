// Mud on a truck's body (MudBody.h).
#include "Mud/MudBody.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
namespace
{
double Clamp01(double V) { return V < 0 ? 0 : (V > 1 ? 1 : V); }
double Span(double Lo, double Hi) { return std::max(1e-3, Hi - Lo); }
} // namespace

// ---- Layout ----------------------------------------------------------------------------------------

int MudCoatLayout::FaceOf(const V3& N)
{
	const double X = std::fabs(N.x), Y = std::fabs(N.y), Z = std::fabs(N.z);
	if (X >= Y && X >= Z) return N.x < 0 ? 0 : 1;
	if (Z >= Y) return N.z < 0 ? 2 : 3;
	return N.y > 0 ? 4 : 5;
}

void MudCoatLayout::FaceAB(int Face, const V3& P, const V3& Lo, const V3& Hi, double& A, double& B)
{
	const double Ax = (P.x - Lo.x) / Span(Lo.x, Hi.x);
	const double Az = (P.z - Lo.z) / Span(Lo.z, Hi.z);
	const double Ay = P.y / Span(0, Hi.y);
	if (Face <= 1)
		A = Az, B = Ay;
	else if (Face <= 3)
		A = Ax, B = Ay;
	else
		A = Ax, B = Az;
	A = Clamp01(A);
	B = Clamp01(B);
}

int MudCoatLayout::LayerOf(int Face, const V3& P, const V3& Lo, const V3& Hi)
{
	if (Face <= 1)
	{
		// Outer: her skin on that side (the outer eighth of her width); inner: everything deeper.
		const double A = (P.x - Lo.x) / Span(Lo.x, Hi.x);
		return (Face == 0 ? A < 0.125 : A > 0.875) ? 0 : 1;
	}
	if (Face <= 3) return std::min(2, std::max(0, int(std::floor(3 * (P.z - Lo.z) / Span(Lo.z, Hi.z)))));
	return P.y > 0.55 * Hi.y ? 1 : 0;
}

void MudCoatLayout::Region(int Face, int Layer, int& X0, int& Y0, int& W, int& H)
{
	if (Face <= 1)
		X0 = Face * 256, Y0 = Layer * 104, W = 256, H = 104;
	else if (Face <= 3)
		X0 = Layer * 170, Y0 = 208 + (Face - 2) * 104, W = 170, H = 104;
	else
		X0 = ((Face - 4) * 2 + Layer) * 128, Y0 = 416, W = 128, H = 96;
}

void MudCoatLayout::TileUV(int Face, int Layer, double A, double B, double& U, double& V)
{
	// (Kept half a cell inside the region, so a texel filtered at its edge never reads the next one's.)
	int X0, Y0, W, H;
	Region(Face, Layer, X0, Y0, W, H);
	A = std::min(1.0 - 0.5 / W, std::max(0.5 / W, A));
	B = std::min(1.0 - 0.5 / H, std::max(0.5 / H, B));
	U = (X0 + A * W) / 512.0;
	V = (Y0 + B * H) / 512.0;
}

// ---- Shape -----------------------------------------------------------------------------------------

void FMudShape::Reset(const V3& InLo, const V3& InHi, double InCell)
{
	Cell = InCell;
	Lo = InLo;
	Hi = InHi;
	auto Count = [this](double A, double B) { return std::max(1, std::min(200, int(std::ceil((B - A) / Cell)))); };
	Nx = Count(Lo.x, Hi.x);
	Ny = Count(Lo.y, Hi.y);
	Nz = Count(Lo.z, Hi.z);
	Hi = V3(Lo.x + Nx * Cell, Lo.y + Ny * Cell, Lo.z + Nz * Cell);
	Solid.assign(size_t(Nx) * Ny * Nz, 0);
}

bool FMudShape::CellOf(const V3& P, int& I, int& J, int& K) const
{
	I = int(std::floor((P.x - Lo.x) / Cell));
	J = int(std::floor((P.y - Lo.y) / Cell));
	K = int(std::floor((P.z - Lo.z) / Cell));
	return I >= 0 && J >= 0 && K >= 0 && I < Nx && J < Ny && K < Nz;
}

void FMudShape::AddBox(const V3& BoxLo, const V3& BoxHi)
{
	if (Empty()) return;
	auto Range = [this](double A, double B, double O, int N, int& From, int& To) {
		From = std::max(0, int(std::floor((A - O) / Cell)));
		To = std::min(N - 1, int(std::floor((B - O) / Cell)));
	};
	int I0, I1, J0, J1, K0, K1;
	Range(BoxLo.x, BoxHi.x, Lo.x, Nx, I0, I1);
	Range(BoxLo.y, BoxHi.y, Lo.y, Ny, J0, J1);
	Range(BoxLo.z, BoxHi.z, Lo.z, Nz, K0, K1);
	for (int K = K0; K <= K1; ++K)
		for (int J = J0; J <= J1; ++J)
			for (int I = I0; I <= I1; ++I) Solid[size_t(Index(I, J, K))] = 1;
}

void FMudShape::CarveWheel(const V3& Hub, double Radius, double Width, double Up, double Down, double Margin)
{
	if (Empty()) return;
	const double R = Radius + Margin, Half = Width * 0.5 + Margin;
	for (int K = 0; K < Nz; ++K)
		for (int J = 0; J < Ny; ++J)
			for (int I = 0; I < Nx; ++I)
			{
				const V3 C(Lo.x + (I + 0.5) * Cell, Lo.y + (J + 0.5) * Cell, Lo.z + (K + 0.5) * Cell);
				if (std::fabs(C.x - Hub.x) > Half + Cell * 0.5) continue;
				// Distance in her (y, z) from the hub's line of travel (Down below to Up above).
				const double Dy = C.y < Hub.y - Down ? C.y - (Hub.y - Down) : (C.y > Hub.y + Up ? C.y - (Hub.y + Up) : 0.0);
				const double Dz = C.z - Hub.z;
				if (Dy * Dy + Dz * Dz <= R * R) Solid[size_t(Index(I, J, K))] = 0;
			}
}

bool FMudShape::IsSolid(const V3& P) const
{
	int I, J, K;
	return CellOf(P, I, J, K) && Solid[size_t(Index(I, J, K))] != 0;
}

bool FMudShape::Trace(const V3& A, const V3& B, FStrike& Out) const
{
	if (Empty()) return false;
	// Both ends beyond the same side of her bounds: it can't touch her.
	if ((A.x < Lo.x && B.x < Lo.x) || (A.x > Hi.x && B.x > Hi.x) || (A.y < Lo.y && B.y < Lo.y) || (A.y > Hi.y && B.y > Hi.y) ||
		(A.z < Lo.z && B.z < Lo.z) || (A.z > Hi.z && B.z > Hi.z))
		return false;
	const V3 D = B - A;
	const int N = std::max(1, int(std::ceil(D.Length() / (Cell * 0.5))));
	V3 Prev = A;
	bool bPrevClear = !IsSolid(A);
	for (int S = 1; S <= N; ++S)
	{
		const V3 P = A + D * (double(S) / N);
		const bool bSolid = IsSolid(P);
		if (bSolid && bPrevClear)
		{
			int I0, J0, K0, I1, J1, K1;
			CellOf(Prev, I0, J0, K0);
			CellOf(P, I1, J1, K1);
			// The face crossed: the axis whose cell changed (of several, the one it moved along most).
			const double Mx = I1 != I0 ? std::fabs(D.x) : -1, My = J1 != J0 ? std::fabs(D.y) : -1, Mz = K1 != K0 ? std::fabs(D.z) : -1;
			V3 Nrm;
			if (Mx >= My && Mx >= Mz && Mx >= 0)
				Nrm = V3(D.x > 0 ? -1 : 1, 0, 0);
			else if (Mz >= My && Mz >= 0)
				Nrm = V3(0, 0, D.z > 0 ? -1 : 1);
			else if (My >= 0)
				Nrm = V3(0, D.y > 0 ? -1 : 1, 0);
			else // (entered from outside her bounds: the axis it came in by)
			{
				const double Ex = std::fabs(D.x), Ey = std::fabs(D.y), Ez = std::fabs(D.z);
				Nrm = Ex >= Ey && Ex >= Ez ? V3(D.x > 0 ? -1 : 1, 0, 0) : (Ez >= Ey ? V3(0, 0, D.z > 0 ? -1 : 1) : V3(0, D.y > 0 ? -1 : 1, 0));
			}
			Out.At = Prev;
			Out.Normal = Nrm;
			Out.Wrap = V3();
			if (Nrm.x == 0)
			{
				auto Clear = [this](int I, int J, int K) { return I < 0 || I >= Nx || Solid[size_t(Index(I, J, K))] == 0; };
				const bool bPlus = Clear(I1 + 1, J1, K1), bMinus = Clear(I1 - 1, J1, K1);
				if (bPlus != bMinus)
				{
					Out.Wrap = V3(bPlus ? 1 : -1, 0, 0);
					Out.WrapAt = V3(Lo.x + (I1 + (bPlus ? 1 : 0)) * Cell + Out.Wrap.x * 0.005, Prev.y, Prev.z);
				}
			}
			return true;
		}
		bPrevClear = !bSolid;
		Prev = P;
	}
	return false;
}

// ---- Coat ------------------------------------------------------------------------------------------

FMudCoat::FMudCoat(const FMudCoatConfig& InConfig, uint32_t Seed) : Cfg(InConfig), State(Seed ? Seed : 3)
{
	Cfg.Tile = std::max(512, (Cfg.Tile / 512) * 512);
	const size_t N = size_t(Cfg.Tile) * Cfg.Tile;
	Thick.assign(N, 0.f);
	Washed.assign(N, 0.f);
	WetV.assign(N, 0.f);
	Lump.assign(N, 0.f);
	Lo = V3(-1, 0, -2.5);
	Hi = V3(1, 2.5, 2.5);
}

double FMudCoat::Random()
{
	State ^= State << 13;
	State ^= State >> 17;
	State ^= State << 5;
	return (State >> 8) * (1.0 / 16777216.0);
}

void FMudCoat::SetBox(const V3& InLo, const V3& InHi)
{
	Lo = InLo;
	Hi = InHi;
	Clear();
}

void FMudCoat::Clear()
{
	std::fill(Thick.begin(), Thick.end(), 0.f);
	std::fill(WetV.begin(), WetV.end(), 0.f);
	std::fill(Lump.begin(), Lump.end(), 0.f);
	std::fill(Washed.begin(), Washed.end(), 0.f);
	DX0 = DY0 = 0;
	DX1 = DY1 = Cfg.Tile - 1;
}

FMudCoat::FCellRect FMudCoat::Rect(int Face, int Layer) const
{
	const int K = Cfg.Tile / 512;
	FCellRect R;
	MudCoatLayout::Region(Face, Layer, R.X0, R.Y0, R.W, R.H);
	R.X0 *= K, R.Y0 *= K, R.W *= K, R.H *= K;
	double SpanA, SpanB;
	if (Face <= 1)
		SpanA = Span(Lo.z, Hi.z), SpanB = Span(0, Hi.y);
	else if (Face <= 3)
		SpanA = Span(Lo.x, Hi.x), SpanB = Span(0, Hi.y);
	else
		SpanA = Span(Lo.x, Hi.x), SpanB = Span(Lo.z, Hi.z);
	R.MetresU = SpanA / R.W;
	R.MetresV = SpanB / R.H;
	return R;
}

int FMudCoat::CellOf(int Face, const V3& P) const
{
	double A, B, U, V;
	MudCoatLayout::FaceAB(Face, P, Lo, Hi, A, B);
	MudCoatLayout::TileUV(Face, MudCoatLayout::LayerOf(Face, P, Lo, Hi), A, B, U, V);
	const int T = Cfg.Tile;
	const int X = std::min(T - 1, int(U * T)), Y = std::min(T - 1, int(V * T));
	return Y * T + X;
}

void FMudCoat::Touch(int X, int Y)
{
	if (DX1 < DX0)
	{
		DX0 = DX1 = X;
		DY0 = DY1 = Y;
		return;
	}
	DX0 = std::min(DX0, X);
	DX1 = std::max(DX1, X);
	DY0 = std::min(DY0, Y);
	DY1 = std::max(DY1, Y);
}

void FMudCoat::Blot(int Face, int Layer, double A, double B, double RadiusM, double StretchU, double StretchV, double Add, double Lumpy, double Wet)
{
	const FCellRect R = Rect(Face, Layer);
	const double Cx = R.X0 + A * R.W, Cy = R.Y0 + B * R.H;
	// A round blot of RadiusM, drawn out along the stretch (m along the face's u and v): a smear, thinning
	// toward its far end.
	const double SL = std::sqrt(StretchU * StretchU + StretchV * StretchV);
	const double Eu = SL > 1e-6 ? StretchU / SL : 1, Ev = SL > 1e-6 ? StretchV / SL : 0;
	const double Rm = std::max(RadiusM, 0.6 * std::min(R.MetresU, R.MetresV));
	const double ReachU = (Rm + SL) / R.MetresU, ReachV = (Rm + SL) / R.MetresV;
	const int X0 = std::max(R.X0, int(std::floor(Cx - ReachU))), X1 = std::min(R.X0 + R.W - 1, int(std::ceil(Cx + ReachU)));
	const int Y0 = std::max(R.Y0, int(std::floor(Cy - ReachV))), Y1 = std::min(R.Y0 + R.H - 1, int(std::ceil(Cy + ReachV)));
	const int T = Cfg.Tile;
	for (int Y = Y0; Y <= Y1; ++Y)
		for (int X = X0; X <= X1; ++X)
		{
			const double Mu = (X + 0.5 - Cx) * R.MetresU, Mv = (Y + 0.5 - Cy) * R.MetresV;
			const double Along = Mu * Eu + Mv * Ev;
			const double Cu = Mu - Along * Eu, Cv = Mv - Along * Ev;
			const double Sq = Along > 0 ? std::max(0.0, Along - SL) : Along;
			const double D2 = (Cu * Cu + Cv * Cv + Sq * Sq) / (Rm * Rm);
			if (D2 >= 1) continue;
			const double F = (1 - D2) * (1 - D2);
			const double Tail = Along > 0 && SL > 0 ? 1 - 0.5 * std::min(1.0, Along / SL) : 1;
			const double Put = Add * F * Tail;
			if (Put <= 1e-4) continue;
			const size_t I = size_t(Y) * T + X;
			const double T0 = Thick[I];
			const double T1 = std::min(1.0, T0 + Put);
			const double Got = T1 - T0;
			if (Got <= 0) continue;
			WetV[I] = float((WetV[I] * T0 + Wet * Got) / T1);
			Lump[I] = float((Lump[I] * T0 + Lumpy * Got) / T1);
			Thick[I] = float(T1);
			Touch(X, Y);
		}
}

void FMudCoat::Strike(const V3& At, const V3& Normal, const V3& Vel, double Size, bool bGlob, double Wet)
{
	const int Face = MudCoatLayout::FaceOf(Normal);
	const int Layer = MudCoatLayout::LayerOf(Face, At, Lo, Hi);
	double A, B;
	MudCoatLayout::FaceAB(Face, At, Lo, Hi, A, B);
	const double Vn = std::fabs(Vel.Dot(Normal));
	const V3 Vt = Vel - Normal * Vel.Dot(Normal);
	// The face's own axes (u along a, v along b).
	double Tu, Tv;
	if (Face <= 1)
		Tu = Vt.z, Tv = Vt.y;
	else if (Face <= 3)
		Tu = Vt.x, Tv = Vt.y;
	else
		Tu = Vt.x, Tv = Vt.z;
	const double Ts = std::sqrt(Tu * Tu + Tv * Tv);
	if (!bGlob)
	{
		const double R = std::max(0.004, Size * 1.6);
		const double Smear = std::min(2.5 * R, Ts * 0.004);
		const double K = Ts > 1e-6 ? Smear / Ts : 0;
		Blot(Face, Layer, A, B, R, Tu * K, Tv * K, Cfg.SpeckAdd, 0.0, Wet);
		return;
	}
	// A glob flattens as it lands, the harder the wider; mud goes on along the face the way it was going.
	// (Up to 3.5 times its size until 0.11: big blots. Now a glob lands as a splat not much wider than itself.)
	const double R = std::min(1.8 * Size, Size * (0.7 + 0.05 * Vn));
	const double Add = Cfg.GlobAdd * std::min(2.0, std::max(0.3, Size / 0.05));
	const double Smear = std::min(3.0 * R, Ts * 0.015);
	const double K = Ts > 1e-6 ? Smear / Ts : 0;
	Blot(Face, Layer, A, B, R, Tu * K, Tv * K, Add, 1.0, Wet);
	// Lumps in it: a few smaller blots round its middle, so its edge is never a circle.
	const FCellRect Rc = Rect(Face, Layer);
	const double PerA = Rc.MetresU * Rc.W, PerB = Rc.MetresV * Rc.H; // m across the face
	for (int L = 0; L < 3; ++L)
	{
		const double Ang = Random() * 6.2831853, Off = R * (0.35 + 0.4 * Random());
		Blot(Face, Layer, A + std::cos(Ang) * Off / PerA, B + std::sin(Ang) * Off / PerB, R * (0.4 + 0.3 * Random()), 0, 0, Add * 0.6, 1.0, Wet);
	}
	// Flecks thrown out round it when it lands hard.
	const int Flecks = std::min(7, int((Vn - 3.0) * 0.9));
	for (int F = 0; F < Flecks; ++F)
	{
		const double Ang = Random() * 6.2831853, Off = R * (1.3 + 1.8 * Random());
		Blot(Face, Layer, A + (std::cos(Ang) * Off + Tu * K * 1.5) / PerA, B + (std::sin(Ang) * Off + Tv * K * 1.5) / PerB, R * (0.12 + 0.18 * Random()), 0, 0,
			Add * 0.5, 0.5, Wet);
	}
}

void FMudCoat::Wash(double FromY, double ToY, double Keep)
{
	Keep = Clamp01(Keep);
	if (Keep >= 1) return;
	const int T = Cfg.Tile;
	for (int Face = 0; Face < 6; ++Face)
		for (int Layer = 0; Layer < (Face == 2 || Face == 3 ? 3 : 2); ++Layer)
		{
			const FCellRect R = Rect(Face, Layer);
			for (int Y = R.Y0; Y < R.Y0 + R.H; ++Y)
			{
				// The height of this row of cells: up the face for the sides and ends; for the top and the
				// underside, about where their layer's surfaces are.
				double H;
				if (Face <= 3)
					H = (Y + 0.5 - R.Y0) / R.H * Span(0, Hi.y);
				else if (Face == 4)
					H = Layer == 0 ? 0.4 * Hi.y : Hi.y;
				else
					H = Layer == 0 ? Lo.y : 0.7 * Hi.y;
				if (H < FromY || H >= ToY) continue;
				bool bAny = false;
				for (int X = R.X0; X < R.X0 + R.W; ++X)
				{
					float& Th = Thick[size_t(Y) * T + X];
					if (Th <= 0) continue;
					Th = Th * float(Keep) < 0.004f ? 0.f : Th * float(Keep);
					bAny = true;
				}
				if (bAny)
				{
					Touch(R.X0, Y);
					Touch(R.X0 + R.W - 1, Y);
				}
			}
		}
}

double FMudCoat::Scrub(const V3& At, const V3& Normal, double RadiusM, double Keep, double* WashedM2)
{
	if (WashedM2) *WashedM2 = 0.0;
	Keep = Clamp01(Keep);
	if (Keep >= 1 || RadiusM <= 0) return 0.0;
	const int Face = MudCoatLayout::FaceOf(Normal);
	const int Layer = MudCoatLayout::LayerOf(Face, At, Lo, Hi);
	double A, B;
	MudCoatLayout::FaceAB(Face, At, Lo, Hi, A, B);
	const FCellRect R = Rect(Face, Layer);
	const double Cx = R.X0 + A * R.W, Cy = R.Y0 + B * R.H;
	const double ReachU = RadiusM / R.MetresU, ReachV = RadiusM / R.MetresV;
	const int X0 = std::max(R.X0, int(std::floor(Cx - ReachU))), X1 = std::min(R.X0 + R.W - 1, int(std::ceil(Cx + ReachU)));
	const int Y0 = std::max(R.Y0, int(std::floor(Cy - ReachV))), Y1 = std::min(R.Y0 + R.H - 1, int(std::ceil(Cy + ReachV)));
	const int T = Cfg.Tile;
	double Took = 0.0;
	for (int Y = Y0; Y <= Y1; ++Y)
		for (int X = X0; X <= X1; ++X)
		{
			const double Mu = (X + 0.5 - Cx) * R.MetresU, Mv = (Y + 0.5 - Cy) * R.MetresV;
			const double D2 = (Mu * Mu + Mv * Mv) / (RadiusM * RadiusM);
			if (D2 >= 1) continue;
			const size_t I = size_t(Y) * T + X;
			// (All of Keep at the middle, nothing at the edge: the jet's ring of spray.)
			const double K = 1.0 - (1.0 - Keep) * (1.0 - D2);
			// Her band mud (drawn from her dirt bands, Tools/mud/mud_look.hlsl) washed off here too, as the coat is.
			const float WasW = Washed[I];
			Washed[I] = float(1.0 - (1.0 - WasW) * K);
			if (Washed[I] > 0.996f) Washed[I] = 1.f;
			if (WashedM2) *WashedM2 += (Washed[I] - WasW) * R.MetresU * R.MetresV;
			if (Thick[I] <= 0)
			{
				if (Washed[I] != WasW)
				{
					WetV[I] = 1.f;
					Touch(X, Y);
				}
				continue;
			}
			const double Was = Thick[I];
			const double Now = Was * K < 0.004 ? 0.0 : Was * K;
			Thick[I] = float(Now);
			WetV[I] = 1.f;
			Took += (Was - Now) * R.MetresU * R.MetresV;
			Touch(X, Y);
		}
	return Took;
}

void FMudCoat::Dry(double Dt, double Rate)
{
	// Worked in steps of 5 s: the wet changes slowly, and each step re-sends what changed.
	DryClock += Dt * std::max(0.0, Rate);
	if (DryClock < 5.0) return;
	const float K = float(std::pow(0.5, DryClock / std::max(1.0, Cfg.DryHalfLife)));
	DryClock = 0;
	const int T = Cfg.Tile;
	for (int Y = 0; Y < T; ++Y)
		for (int X = 0; X < T; ++X)
		{
			const size_t I = size_t(Y) * T + X;
			if (WetV[I] <= 0) continue;
			const int Was = int(WetV[I] * 255.f);
			WetV[I] *= K;
			if (WetV[I] < 0.01f) WetV[I] = 0;
			if (int(WetV[I] * 255.f) != Was) Touch(X, Y);
		}
}

void FMudCoat::Unwash(double FromY, double ToY)
{
	const int T = Cfg.Tile;
	for (int Face = 0; Face < 6; ++Face)
		for (int Layer = 0; Layer < (Face == 2 || Face == 3 ? 3 : 2); ++Layer)
		{
			const FCellRect R = Rect(Face, Layer);
			for (int Y = R.Y0; Y < R.Y0 + R.H; ++Y)
			{
				double H;
				if (Face <= 3)
					H = (Y + 0.5 - R.Y0) / R.H * Span(0, Hi.y);
				else if (Face == 4)
					H = Layer == 0 ? 0.4 * Hi.y : Hi.y;
				else
					H = Layer == 0 ? Lo.y : 0.7 * Hi.y;
				if (H < FromY || H >= ToY) continue;
				bool bAny = false;
				for (int X = R.X0; X < R.X0 + R.W; ++X)
				{
					float& W = Washed[size_t(Y) * T + X];
					if (W <= 0) continue;
					W = 0.f;
					bAny = true;
				}
				if (bAny)
				{
					Touch(R.X0, Y);
					Touch(R.X0 + R.W - 1, Y);
				}
			}
		}
}

double FMudCoat::WashedAt(int Face, const V3& P) const { return Washed[size_t(CellOf(Face, P))]; }

double FMudCoat::ThickAt(int Face, const V3& P) const { return Thick[size_t(CellOf(Face, P))]; }

double FMudCoat::WetAt(int Face, const V3& P) const { return WetV[size_t(CellOf(Face, P))]; }

double FMudCoat::Cover(int Face, int Layer, double B0, double B1, double Over) const
{
	const FCellRect R = Rect(Face, Layer);
	const int T = Cfg.Tile;
	int All = 0, Got = 0;
	for (int Y = R.Y0; Y < R.Y0 + R.H; ++Y)
	{
		const double B = (Y + 0.5 - R.Y0) / R.H;
		if (B < B0 || B >= B1) continue;
		for (int X = R.X0; X < R.X0 + R.W; ++X)
		{
			++All;
			if (Thick[size_t(Y) * T + X] >= Over) ++Got;
		}
	}
	return All ? double(Got) / All : 0.0;
}

double FMudCoat::Volume() const
{
	double V = 0;
	const int T = Cfg.Tile;
	for (int Face = 0; Face < 6; ++Face)
		for (int Layer = 0; Layer < (Face == 2 || Face == 3 ? 3 : 2); ++Layer)
		{
			const FCellRect R = Rect(Face, Layer);
			double Sum = 0;
			for (int Y = R.Y0; Y < R.Y0 + R.H; ++Y)
				for (int X = R.X0; X < R.X0 + R.W; ++X) Sum += Thick[size_t(Y) * T + X];
			V += Sum * R.MetresU * R.MetresV * Cfg.Thick;
		}
	return V;
}

bool FMudCoat::TakeDirty(int& X0, int& Y0, int& W, int& H)
{
	if (DX1 < DX0) return false;
	X0 = DX0;
	Y0 = DY0;
	W = DX1 - DX0 + 1;
	H = DY1 - DY0 + 1;
	DX0 = DY0 = 0;
	DX1 = DY1 = -1;
	return true;
}

void FMudCoat::PackBGRA(int X0, int Y0, int W, int H, std::vector<uint8_t>& Out) const
{
	Out.resize(size_t(W) * H * 4);
	const int T = Cfg.Tile;
	auto Byte = [](float V) { return uint8_t(std::lround(std::min(1.f, std::max(0.f, V)) * 255.f)); };
	size_t O = 0;
	for (int Y = Y0; Y < Y0 + H; ++Y)
		for (int X = X0; X < X0 + W; ++X)
		{
			const size_t I = size_t(Y) * T + X;
			Out[O++] = Byte(Lump[I]);
			Out[O++] = Byte(WetV[I]);
			Out[O++] = Byte(Thick[I]);
			Out[O++] = Byte(Washed[I]);
		}
}

// ---- Body ------------------------------------------------------------------------------------------

void FMudBody::UpdateReach()
{
	const V3 Mid = (Shape.Lo + Shape.Hi) * 0.5;
	Middle = Origin + Ax * Mid.x + Ay * Mid.y + Az * Mid.z;
	Radius = (Shape.Hi - Shape.Lo).Length() * 0.5 + 0.2;
}

void FMudBody::FitCoat()
{
	Coat.SetBox(Shape.Lo, V3(Shape.Hi.x, std::max(0.5, Shape.Hi.y), Shape.Hi.z));
}
} // namespace DeadIronSim
