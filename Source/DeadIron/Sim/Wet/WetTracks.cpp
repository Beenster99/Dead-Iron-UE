#include "Wet/WetTracks.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
const FWetTracksConfig& WetTracksConfig()
{
	static const FWetTracksConfig C;
	return C;
}

double WetFade(double Age, double DryRate, const FWetTracksConfig& C)
{
	return std::exp(-std::max(0.0, Age) * std::max(0.05, DryRate) / C.FadeHours);
}

double ClockAge(double Laid, double Now)
{
	double A = std::fmod(Now - Laid, 24.0);
	if (A < 0) A += 24.0;
	return A;
}

FWetTracks::FWetTracks(const FWetTracksConfig& C) : Cfg(C)
{
	Amount.assign(size_t(Cfg.Size) * Cfg.Size, 0.0f);
	Laid.assign(size_t(Cfg.Size) * Cfg.Size, 0.0f);
	Prints.assign(2 * size_t(Cfg.Size) * Cfg.Size, 0.0f);
}

float FWetTracks::PrintCode(double Hx, double Hz, double OffM, double HalfM, int Pattern, int Deep)
{
	const double Step = 3.14159265358979323846 / 36.0;
	int Dir = int(std::lround(std::atan2(Hz, Hx) / Step)) % 72;
	if (Dir < 0) Dir += 72;
	const int Pat = std::clamp(Pattern, 0, 7);
	const int Off = std::clamp(int(std::lround(OffM / 0.02)) + 31, 0, 63);
	const int Half = HalfM <= 0 ? 0 : std::clamp(int(std::lround(HalfM * 100.0)), 1, 63);
	const int Dp = std::clamp(Deep, 0, 3);
	return float(1 + ((((Dir * 8 + Pat) * 64 + Off) * 64 + Half) * 4 + Dp));
}

bool FWetTracks::DecodePrint(float Code, FPrintBits& Out)
{
	if (!(Code >= 1.0f)) return false;
	int64_t C = int64_t(Code) - 1;
	Out.Deep = int(C % 4), C /= 4;
	Out.Half = int(C % 64), C /= 64;
	Out.Off = int(C % 64), C /= 64;
	Out.Pattern = int(C % 8), C /= 8;
	Out.Dir = int(C);
	return Out.Dir < 72;
}

void FWetTracks::Dirty(int Tx, int Ty)
{
	if (Dx0 > Dx1)
	{
		Dx0 = Dx1 = Tx;
		Dy0 = Dy1 = Ty;
		return;
	}
	Dx0 = std::min(Dx0, Tx);
	Dx1 = std::max(Dx1, Tx);
	Dy0 = std::min(Dy0, Ty);
	Dy1 = std::max(Dy1, Ty);
}

void FWetTracks::Fill(int I, int J, size_t K)
{
	// The ways' old prints (WornGround.h PrintsAt): the two over this cell, the latest on top.
	if (!Worn) return;
	IWornGround::FTreadPrint P[2];
	const int N = Worn->PrintsAt((I + 0.5) * Cfg.Cell, (J + 0.5) * Cfg.Cell, 0.7072 * Cfg.Cell, P, 2);
	for (int S = 0; S < N; ++S) Prints[2 * K + size_t(S)] = PrintCode(P[S].Hx, P[S].Hz, P[S].Off, std::max(0.01, P[S].Half), P[S].Pattern, P[S].Deep);
}

void FWetTracks::SetWorn(const IWornGround* InWorn)
{
	Worn = InWorn;
	if (!bPlaced) return;
	const int N = Cfg.Size;
	for (int J = Oj; J < Oj + N; ++J)
		for (int I = Oi; I < Oi + N; ++I)
		{
			const size_t K = size_t(Tex(J)) * N + Tex(I);
			FPrintBits B;
			if (DecodePrint(Prints[2 * K], B) && IsLive(B)) continue;   // (a live tyre's print stays)
			Prints[2 * K] = Prints[2 * K + 1] = 0.0f;
			Fill(I, J, K);
		}
	Dx0 = 0, Dy0 = 0, Dx1 = N - 1, Dy1 = N - 1;
}

void FWetTracks::Wipe(int I0, int J0, int I1, int J1)
{
	for (int J = J0; J < J1; ++J)
		for (int I = I0; I < I1; ++I)
		{
			const int Tx = Tex(I), Ty = Tex(J);
			const size_t K = size_t(Ty) * Cfg.Size + Tx;
			const float P0 = Prints[2 * K], P1 = Prints[2 * K + 1];
			const float Am = Amount[K];
			Amount[K] = 0.0f;
			Prints[2 * K] = Prints[2 * K + 1] = 0.0f;
			Fill(I, J, K);
			if (P0 != Prints[2 * K] || P1 != Prints[2 * K + 1] || Am != 0.0f) Dirty(Tx, Ty);
		}
}

void FWetTracks::Follow(double X, double Z)
{
	const int N = Cfg.Size;
	// Bound a normal crossing to 16 columns (4 m at 25 cm per cell). The old
	// 128-column batch regenerated 131072 tread cells in one game tick.
	// Keep the small-window rule and handle large moves in full below.
	const int Step = std::clamp(N / 8, 1, 16);
	const int Ci = int(std::floor(X / Cfg.Cell)), Cj = int(std::floor(Z / Cfg.Cell));
	int Ni = Ci - N / 2, Nj = Cj - N / 2;
	Ni -= ((Ni % Step) + Step) % Step;
	Nj -= ((Nj % Step) + Step) % Step;
	if (!bPlaced)
	{
		Oi = Ni;
		Oj = Nj;
		bPlaced = true;
		if (Worn) Wipe(Oi, Oj, Oi + N, Oj + N);
		return;
	}
	if (Ni == Oi && Nj == Oj) return;
	if (std::abs(Ni - Oi) >= N || std::abs(Nj - Oj) >= N)
	{
		std::fill(Amount.begin(), Amount.end(), 0.0f);
		std::fill(Prints.begin(), Prints.end(), 0.0f);
		Oi = Ni;
		Oj = Nj;
		if (Worn)
			for (int J = Oj; J < Oj + N; ++J)
				for (int I = Oi; I < Oi + N; ++I) Fill(I, J, size_t(Tex(J)) * N + Tex(I));
		Dx0 = 0, Dy0 = 0, Dx1 = N - 1, Dy1 = N - 1;
	}
	else
	{
		// The columns coming in (over the old rows), then the rows coming in (over the new columns).
		if (Ni > Oi) Wipe(Oi + N, Oj, Ni + N, Oj + N);
		if (Ni < Oi) Wipe(Ni, Oj, Oi, Oj + N);
		if (Nj > Oj) Wipe(Ni, Oj + N, Ni + N, Nj + N);
		if (Nj < Oj) Wipe(Ni, Nj, Ni + N, Oj);
	}
	Oi = Ni;
	Oj = Nj;
}

double FWetTracks::At(int I, int J, double Now, double DryRate) const
{
	if (!Inside(I, J)) return 0.0;
	const size_t K = size_t(Tex(J)) * Cfg.Size + Tex(I);
	return Amount[K] * WetFade(ClockAge(Laid[K], Now), DryRate, Cfg);
}

void FWetTracks::Lay(double X, double Z, double Half, double Amount_, double Now, double DryRate)
{
	if (Amount_ < Cfg.Least) return;
	const int I0 = int(std::floor((X - Half) / Cfg.Cell)), I1 = int(std::floor((X + Half) / Cfg.Cell));
	const int J0 = int(std::floor((Z - Half) / Cfg.Cell)), J1 = int(std::floor((Z + Half) / Cfg.Cell));
	const float Clock = float(std::fmod(std::fmod(Now, 24.0) + 24.0, 24.0));
	for (int J = J0; J <= J1; ++J)
		for (int I = I0; I <= I1; ++I)
		{
			if (!Inside(I, J)) continue;
			if (At(I, J, Now, DryRate) >= Amount_) continue;
			const int Tx = Tex(I), Ty = Tex(J);
			const size_t K = size_t(Ty) * Cfg.Size + Tx;
			Amount[K] = float(Amount_);
			Laid[K] = Clock;
			Dirty(Tx, Ty);
		}
}

void FWetTracks::Roll(FTyreWet& T, double X, double Z, double Width, double WaterDepth, double Now, double DryRate)
{
	if (WaterDepth > Cfg.SoakDepth)
	{
		// In the water: soaked, and no print (the water's own surface is drawn there).
		T.Wet = 1.0;
		T.bHas = true;
		T.X = X;
		T.Z = Z;
		return;
	}
	if (!T.bHas)
	{
		T.bHas = true;
		T.X = X;
		T.Z = Z;
		return;
	}
	const double Dx = X - T.X, Dz = Z - T.Z;
	const double Dist = std::sqrt(Dx * Dx + Dz * Dz);
	if (Dist > 20.0)
	{
		// A jump (a respawn, a teleport): no print across it.
		T.X = X;
		T.Z = Z;
		return;
	}
	if (Dist < 0.5 * Cfg.Cell) return;
	{
		// Tread marks (Docs/Ground.md): wet or dry, the way this tyre rolled over each cell it crossed.
		const int Steps = std::max(1, int(std::ceil(Dist / (0.5 * Cfg.Cell))));
		const double Half = std::max(0.5 * Cfg.Cell, 0.5 * Width);
		for (int S = 1; S <= Steps; ++S)
		{
			const double F = double(S) / Steps;
			Head(T.X + Dx * F, T.Z + Dz * F, Half, std::max(0.05, 0.5 * Width), Dx / Dist, Dz / Dist);
		}
	}
	if (T.Wet > 0.0)
	{
		const int Steps = std::max(1, int(std::ceil(Dist / (0.5 * Cfg.Cell))));
		const double Half = std::max(0.5 * Cfg.Cell, 0.5 * Width);
		for (int S = 1; S <= Steps; ++S)
		{
			const double F = double(S) / Steps;
			const double Wet = T.Wet * std::exp(-Dist * F / Cfg.TyreDryM);
			Lay(T.X + Dx * F, T.Z + Dz * F, Half, Cfg.Print * Wet, Now, DryRate);
		}
		T.Wet *= std::exp(-Dist / Cfg.TyreDryM);
		if (T.Wet * Cfg.Print < Cfg.Least) T.Wet = 0.0;
	}
	T.X = X;
	T.Z = Z;
}

void FWetTracks::Head(double X, double Z, double Half, double TreadHalf, double Hx, double Hz)
{
	const int I0 = int(std::floor((X - Half) / Cfg.Cell)), I1 = int(std::floor((X + Half) / Cfg.Cell));
	const int J0 = int(std::floor((Z - Half) / Cfg.Cell)), J1 = int(std::floor((Z + Half) / Cfg.Cell));
	// The tyre's line, along the heading's left (-Hz, Hx), as the ways' prints (WornGround.h FTreadPrint).
	const double Lx = -Hz, Lz = Hx;
	for (int J = J0; J <= J1; ++J)
		for (int I = I0; I <= I1; ++I)
		{
			if (!Inside(I, J)) continue;
			// Where the tyre's middle runs from this cell's middle: a cell its tread doesn't reach is left as it is.
			const double Off = (X - (I + 0.5) * Cfg.Cell) * Lx + (Z - (J + 0.5) * Cfg.Cell) * Lz;
			if (std::fabs(Off) > TreadHalf + 0.7072 * Cfg.Cell) continue;
			const int Tx = Tex(I), Ty = Tex(J);
			const size_t K = size_t(Ty) * Cfg.Size + Tx;
			// (In 5 degree steps, so a truck crawling along doesn't re-upload its cells every frame.)
			const float Code = PrintCode(Hx, Hz, Off, TreadHalf, LivePattern, 1);
			if (Prints[2 * K] == Code) continue;
			// The print it covers goes under it (the cell's other half may still show it: tracks over tracks),
			// unless it is this tyre's own a step back along the same line (its middle rounded to the next 2 cm).
			FPrintBits Was, Now;
			const bool bOwn = DecodePrint(Prints[2 * K], Was) && DecodePrint(Code, Now) && IsLive(Was) && Was.Half > 0 &&
				Was.Dir == Now.Dir && Was.Half == Now.Half && std::abs(Was.Off - Now.Off) <= 1;
			if (!bOwn && Prints[2 * K] != 0.0f) Prints[2 * K + 1] = Prints[2 * K];
			Prints[2 * K] = Code;
			Dirty(Tx, Ty);
		}
}

bool FWetTracks::TakeDirty(int& X0, int& Y0, int& X1, int& Y1)
{
	if (Dx0 > Dx1) return false;
	X0 = Dx0, Y0 = Dy0, X1 = Dx1, Y1 = Dy1;
	Dx0 = Dy0 = 1;
	Dx1 = Dy1 = 0;
	return true;
}
} // namespace DeadIronSim
