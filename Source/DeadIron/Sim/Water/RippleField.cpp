// The ripples on the water round the action. See RippleField.h.
#include "Water/RippleField.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
FRippleField::FRippleField(const FRippleConfig& InConfig) : C(InConfig)
{
	C.N = std::max(16, C.N);
	const size_t M = (size_t)C.N * (size_t)C.N;
	Height.assign(M, 0.f);
	Speed.assign(M, 0.f);
	Foam.assign(M, 0.f);
	Tmp.assign(M, 0.f);
	Tmp2.assign(M, 0.f);
	C2.assign(M, 0.f);
	Ux.assign(M, 0.f);
	Uz.assign(M, 0.f);
	Absorb.assign(M, 0.f);
	Mask.assign(M, 0);
	X0 = Z0 = -0.5 * Size();
}

void FRippleField::Clear()
{
	std::fill(Height.begin(), Height.end(), 0.f);
	std::fill(Speed.begin(), Speed.end(), 0.f);
	std::fill(Foam.begin(), Foam.end(), 0.f);
}

void FRippleField::Place(double CenterX, double CenterZ)
{
	const double Nx0 = std::round((CenterX - 0.5 * Size()) / C.Cell) * C.Cell;
	const double Nz0 = std::round((CenterZ - 0.5 * Size()) / C.Cell) * C.Cell;
	const int Di = (int)std::lround((Nx0 - X0) / C.Cell), Dj = (int)std::lround((Nz0 - Z0) / C.Cell);
	if (Di == 0 && Dj == 0) return;
	X0 = Nx0;
	Z0 = Nz0;
	const int Nn = C.N;
	if (std::abs(Di) >= Nn || std::abs(Dj) >= Nn)
	{
		Clear();
		Refresh(true);
		return;
	}
	// Each kept cell moves by (-Di, -Dj); the uncovered ones start still and are asked of the water.
	auto Shift = [&](auto& A, auto Zero) {
		auto Old = A;
		for (int J = 0; J < Nn; ++J)
			for (int I = 0; I < Nn; ++I)
			{
				const int Si = I + Di, Sj = J + Dj;
				A[Idx(I, J)] = Si >= 0 && Si < Nn && Sj >= 0 && Sj < Nn ? Old[Idx(Si, Sj)] : Zero;
			}
	};
	Shift(Height, 0.f);
	Shift(Speed, 0.f);
	Shift(Foam, 0.f);
	Shift(C2, 0.f);
	Shift(Ux, 0.f);
	Shift(Uz, 0.f);
	Shift(Mask, (uint8_t)0);
	if (!W) return;
	WaterHere H;
	for (int J = 0; J < Nn; ++J)
		for (int I = 0; I < Nn; ++I)
		{
			const int Si = I + Di, Sj = J + Dj;
			if (Si >= 0 && Si < Nn && Sj >= 0 && Sj < Nn) continue;
			const size_t K = Idx(I, J);
			const bool bWet = W->At(X0 + (I + 0.5) * C.Cell, Z0 + (J + 0.5) * C.Cell, H) && H.Depth >= C.MinDepth;
			const double Cel = bWet ? std::clamp(std::sqrt(9.81 * H.Depth), C.MinCelerity, C.MaxCelerity) : 0.0;
			Mask[K] = bWet;
			C2[K] = (float)(Cel * Cel);
			Ux[K] = bWet ? (float)H.CurrentX : 0.f;
			Uz[K] = bWet ? (float)H.CurrentZ : 0.f;
		}
}

void FRippleField::Refresh(bool bAll)
{
	const int Nn = C.N;
	const int Rows = bAll ? Nn : std::min(Nn, C.WaterRowsPerStep);
	WaterHere H;
	for (int R = 0; R < Rows; ++R)
	{
		const int J = bAll ? R : (RefreshRow + R) % Nn;
		for (int I = 0; I < Nn; ++I)
		{
			const size_t K = Idx(I, J);
			const bool bWet = W && W->At(X0 + (I + 0.5) * C.Cell, Z0 + (J + 0.5) * C.Cell, H) && H.Depth >= C.MinDepth;
			const double Cel = bWet ? std::clamp(std::sqrt(9.81 * H.Depth), C.MinCelerity, C.MaxCelerity) : 0.0;
			Mask[K] = bWet;
			C2[K] = (float)(Cel * Cel);
			Ux[K] = bWet ? (float)H.CurrentX : 0.f;
			Uz[K] = bWet ? (float)H.CurrentZ : 0.f;
			if (!bWet) Height[K] = Speed[K] = Foam[K] = 0.f;
		}
	}
	if (!bAll) RefreshRow = (RefreshRow + Rows) % Nn;
}

bool FRippleField::Inside(double X, double Z) const
{
	return X >= X0 && Z >= Z0 && X < X0 + Size() && Z < Z0 + Size();
}

void FRippleField::Sample(const std::vector<float>& Src, double Fi, double Fj, float& Out) const
{
	const int Nn = C.N;
	Fi = std::clamp(Fi, 0.0, Nn - 1.001);
	Fj = std::clamp(Fj, 0.0, Nn - 1.001);
	const int I = (int)Fi, J = (int)Fj;
	const float A = (float)(Fi - I), B = (float)(Fj - J);
	const float V00 = Src[Idx(I, J)], V10 = Src[Idx(I + 1, J)], V01 = Src[Idx(I, J + 1)], V11 = Src[Idx(I + 1, J + 1)];
	Out = (V00 * (1 - A) + V10 * A) * (1 - B) + (V01 * (1 - A) + V11 * A) * B;
}

double FRippleField::HeightAt(double X, double Z) const
{
	if (!Inside(X, Z)) return 0.0;
	float O;
	Sample(Height, (X - X0) / C.Cell - 0.5, (Z - Z0) / C.Cell - 0.5, O);
	return O;
}

double FRippleField::FoamAt(double X, double Z) const
{
	if (!Inside(X, Z)) return 0.0;
	float O;
	Sample(Foam, (X - X0) / C.Cell - 0.5, (Z - Z0) / C.Cell - 0.5, O);
	return O;
}

void FRippleField::Mover(double X, double Z, double Vx, double Vz, double Radius, double Depth, double Dt)
{
	const double U = std::sqrt(Vx * Vx + Vz * Vz);
	if (U < 0.05 || Depth <= 0.0 || Radius <= 0.0) return;
	const double R = std::max(Radius, 1.5 * C.Cell);
	const double Ex = Vx / U, Ez = Vz / U;
	// How much of the body is in the water (a wheel half in pushes as hard as one all in: it is the
	// water's own depth that limits the wave); and the bow wave's strength, about U^2 / 2g at its crest.
	const double Under = std::min(1.0, Depth / R);
	const double Rate = C.MoverGain * U * Under / R;   // m of height per second per unit of dipole, over U
	const double Reach = 2.2 * R;
	const int I0 = std::max(0, (int)std::floor((X - Reach - X0) / C.Cell)), I1 = std::min(C.N - 1, (int)std::ceil((X + Reach - X0) / C.Cell));
	const int J0 = std::max(0, (int)std::floor((Z - Reach - Z0) / C.Cell)), J1 = std::min(C.N - 1, (int)std::ceil((Z + Reach - Z0) / C.Cell));
	for (int J = J0; J <= J1; ++J)
		for (int I = I0; I <= I1; ++I)
		{
			const size_t K = Idx(I, J);
			if (!Mask[K]) continue;
			const double Dx = X0 + (I + 0.5) * C.Cell - X, Dz = Z0 + (J + 0.5) * C.Cell - Z;
			const double Q2 = (Dx * Dx + Dz * Dz) / (R * R);
			if (Q2 > 4.84) continue;
			const double G = std::exp(-Q2);
			const double Along = (Dx * Ex + Dz * Ez) / R;   // + ahead, - behind
			// Up ahead, down behind (the dipole), and the water it stands in pressed down a little.
			const double Dh = Rate * (Along * G - 0.15 * G) * U * Dt;
			Height[K] = (float)std::clamp(Height[K] + Dh, -C.MaxHeight, C.MaxHeight);
			if (Along > -0.3) Foam[K] = (float)std::min(1.0, Foam[K] + C.FoamFromMover * U * G * Dt);
		}
}

void FRippleField::Drop(double X, double Z, double Radius, double Amount)
{
	const double R = std::max(Radius, C.Cell);
	const double Reach = 2.5 * R;
	const int I0 = std::max(0, (int)std::floor((X - Reach - X0) / C.Cell)), I1 = std::min(C.N - 1, (int)std::ceil((X + Reach - X0) / C.Cell));
	const int J0 = std::max(0, (int)std::floor((Z - Reach - Z0) / C.Cell)), J1 = std::min(C.N - 1, (int)std::ceil((Z + Reach - Z0) / C.Cell));
	for (int J = J0; J <= J1; ++J)
		for (int I = I0; I <= I1; ++I)
		{
			const size_t K = Idx(I, J);
			if (!Mask[K]) continue;
			const double Dx = X0 + (I + 0.5) * C.Cell - X, Dz = Z0 + (J + 0.5) * C.Cell - Z;
			const double Q2 = (Dx * Dx + Dz * Dz) / (R * R);
			Height[K] = (float)std::clamp(Height[K] + Amount * std::exp(-Q2), -C.MaxHeight, C.MaxHeight);
			if (Amount < 0) Foam[K] = (float)std::min(1.0, Foam[K] + std::min(1.0, -Amount * 8.0) * std::exp(-Q2));
		}
}

void FRippleField::Step(double Dt)
{
	if (Dt <= 0) return;
	if (W) Refresh(false);
	const int Nn = C.N;
	const double MaxC = C.MaxCelerity;
	const int Sub = std::max(1, (int)std::ceil(Dt / (0.5 * C.Cell / MaxC)));
	const double H = Dt / Sub;
	const float InvCell2 = (float)(1.0 / (C.Cell * C.Cell));

	// The losses: open water, the sponge round the edge, the banks.
	for (int J = 0; J < Nn; ++J)
		for (int I = 0; I < Nn; ++I)
		{
			const size_t K = Idx(I, J);
			if (!Mask[K]) { Absorb[K] = 0.f; continue; }
			const int Edge = std::min(std::min(I, Nn - 1 - I), std::min(J, Nn - 1 - J));
			double A = C.Damping;
			if (Edge < C.Sponge)
			{
				const double T = 1.0 - (double)Edge / C.Sponge;
				A += 14.0 * T * T;
			}
			const bool bBank = (I > 0 && !Mask[K - 1]) || (I + 1 < Nn && !Mask[K + 1]) || (J > 0 && !Mask[K - Nn]) || (J + 1 < Nn && !Mask[K + Nn]);
			if (bBank) A += C.BankLoss * std::sqrt(C2[K]) / C.Cell;
			Absorb[K] = (float)A;
		}

	for (int S = 0; S < Sub; ++S)
	{
		// The waves: the speed from the height's curvature (a bank mirrors the cell beside it, so waves
		// reflect from it upright), then the height from the speed.
		for (int J = 0; J < Nn; ++J)
			for (int I = 0; I < Nn; ++I)
			{
				const size_t K = Idx(I, J);
				if (!Mask[K]) continue;
				const float Hk = Height[K];
				const float L = (I > 0 && Mask[K - 1]) ? Height[K - 1] : (I > 0 ? Hk : 0.f);
				const float R = (I + 1 < Nn && Mask[K + 1]) ? Height[K + 1] : (I + 1 < Nn ? Hk : 0.f);
				const float U = (J > 0 && Mask[K - Nn]) ? Height[K - Nn] : (J > 0 ? Hk : 0.f);
				const float D = (J + 1 < Nn && Mask[K + Nn]) ? Height[K + Nn] : (J + 1 < Nn ? Hk : 0.f);
				const float Lap = (L + R + U + D - 4.f * Hk) * InvCell2;
				Speed[K] = (Speed[K] + (float)H * C2[K] * Lap) / (1.f + (float)H * Absorb[K]);
			}
		// (The water also settles back to its level: what a drop or a bow wave piles up drains away.)
		const float Settle = 1.f / (1.f + (float)(H * C.Settle));
		for (size_t K = 0; K < Height.size(); ++K)
			if (Mask[K]) Height[K] = std::clamp((Height[K] + (float)H * Speed[K]) * Settle, (float)-C.MaxHeight, (float)C.MaxHeight);
	}

	// The current carries it all downstream (back along the current, bilinear).
	bool bFlow = false;
	for (size_t K = 0; K < Ux.size() && !bFlow; ++K) bFlow = Ux[K] != 0.f || Uz[K] != 0.f;
	if (bFlow)
	{
		auto Carry = [&](std::vector<float>& A) {
			for (int J = 0; J < Nn; ++J)
				for (int I = 0; I < Nn; ++I)
				{
					const size_t K = Idx(I, J);
					if (!Mask[K]) { Tmp[K] = 0.f; continue; }
					Sample(A, I - Ux[K] * Dt / C.Cell, J - Uz[K] * Dt / C.Cell, Tmp[K]);
				}
			A.swap(Tmp);
		};
		Carry(Height);
		Carry(Speed);
		Carry(Foam);
	}

	// Foam: churned up where the water moves fast, fading.
	const float Fade = (float)std::exp(-C.FoamDecay * Dt);
	for (size_t K = 0; K < Foam.size(); ++K)
		if (Mask[K]) Foam[K] = std::min(1.f, (Foam[K] + (float)(C.FoamFromSpeed * std::fabs(Speed[K]) * Dt)) * Fade);
}

double FRippleField::Energy() const
{
	double E = 0;
	for (size_t K = 0; K < Height.size(); ++K)
		if (Mask[K]) E += (double)Height[K] * Height[K] + (C2[K] > 0 ? (double)Speed[K] * Speed[K] / C2[K] : 0.0);
	return E;
}

void FRippleField::Pack(std::vector<float>& Out) const
{
	const int Nn = C.N;
	Out.resize((size_t)Nn * Nn * 4);
	const float Inv2 = (float)(0.5 / C.Cell);
	for (int J = 0; J < Nn; ++J)
		for (int I = 0; I < Nn; ++I)
		{
			const size_t K = Idx(I, J);
			float* P = &Out[K * 4];
			P[0] = Height[K];
			P[1] = (Height[Idx(std::min(I + 1, Nn - 1), J)] - Height[Idx(std::max(I - 1, 0), J)]) * Inv2;
			P[2] = (Height[Idx(I, std::min(J + 1, Nn - 1))] - Height[Idx(I, std::max(J - 1, 0))]) * Inv2;
			P[3] = Foam[K];
		}
}
} // namespace DeadIronSim
