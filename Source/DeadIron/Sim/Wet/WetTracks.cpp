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
	Heading.assign(2 * size_t(Cfg.Size) * Cfg.Size, 0.0f);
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
	// The ways' old prints (WornGround.h): its heading scaled by 10 + its pattern, told apart from a live tyre's.
	double Hx = 0, Hz = 0;
	int Pattern = 0;
	if (!Worn || !Worn->TreadAt((I + 0.5) * Cfg.Cell, (J + 0.5) * Cfg.Cell, Hx, Hz, Pattern)) return;
	const double M = WornTreadBase + std::clamp(Pattern, 0, IWornGround::TreadPatterns - 1);
	Heading[2 * K] = float(Hx * M);
	Heading[2 * K + 1] = float(Hz * M);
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
			if (std::fabs(Heading[2 * K]) + std::fabs(Heading[2 * K + 1]) > 0) continue;   // (a live tyre's print stays)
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
			const float Hx = Heading[2 * K], Hz = Heading[2 * K + 1];
			Amount[K] = 0.0f;
			Heading[2 * K] = Heading[2 * K + 1] = 0.0f;
			Fill(I, J, K);
			if (Hx != Heading[2 * K] || Hz != Heading[2 * K + 1] || Amount[K] != 0.0f) Dirty(Tx, Ty);
		}
}

void FWetTracks::Follow(double X, double Z)
{
	const int N = Cfg.Size;
	// Moves in steps of an eighth of the window, so it isn't wiping a row every frame.
	const int Step = std::max(1, N / 8);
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
		std::fill(Heading.begin(), Heading.end(), 0.0f);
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
			Head(T.X + Dx * F, T.Z + Dz * F, Half, Dx / Dist, Dz / Dist);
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

void FWetTracks::Head(double X, double Z, double Half, double Hx, double Hz)
{
	const int I0 = int(std::floor((X - Half) / Cfg.Cell)), I1 = int(std::floor((X + Half) / Cfg.Cell));
	const int J0 = int(std::floor((Z - Half) / Cfg.Cell)), J1 = int(std::floor((Z + Half) / Cfg.Cell));
	for (int J = J0; J <= J1; ++J)
		for (int I = I0; I <= I1; ++I)
		{
			if (!Inside(I, J)) continue;
			const int Tx = Tex(I), Ty = Tex(J);
			const size_t K = size_t(Ty) * Cfg.Size + Tx;
			// (Kept to a few bits' change, so a truck crawling along doesn't re-upload its cells every frame.)
			if (std::fabs(Heading[2 * K] - Hx) < 0.02 && std::fabs(Heading[2 * K + 1] - Hz) < 0.02) continue;
			Heading[2 * K] = float(Hx);
			Heading[2 * K + 1] = float(Hz);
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
