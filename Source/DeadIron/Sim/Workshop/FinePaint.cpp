#include "Workshop/FinePaint.h"

#include <algorithm>
#include <utility>

namespace DeadIronWorkshop
{
namespace FinePaint
{
int ResFor(double AreaCm2)
{
	const double Side = std::sqrt(std::max(AreaCm2, 1.0) / 0.7) / TexelCm;
	int R = MinRes;
	while (R < Side && R < MaxRes) R *= 2;
	return R;
}

std::vector<Texel> UvRaster(const std::vector<V3>& Pos, const std::vector<V3>& Nrm, const std::vector<double>& U, const std::vector<double>& V,
	const std::vector<uint32_t>& Idx, int Res)
{
	std::vector<Texel> Out(size_t(Res) * Res);
	const size_t NV = Pos.size();
	if (Res <= 0 || Nrm.size() != NV || U.size() != NV || V.size() != NV) return Out;
	for (size_t T = 0; T + 2 < Idx.size(); T += 3)
	{
		const uint32_t A = Idx[T], B = Idx[T + 1], C = Idx[T + 2];
		if (A >= NV || B >= NV || C >= NV) continue;
		// The triangle in texels (texel centres at +0.5).
		const double Ax = U[A] * Res, Ay = V[A] * Res, Bx = U[B] * Res, By = V[B] * Res, Cx = U[C] * Res, Cy = V[C] * Res;
		const double Area = (Bx - Ax) * (Cy - Ay) - (Cx - Ax) * (By - Ay);
		if (std::fabs(Area) < 1e-12) continue;
		const int X0 = std::max(0, int(std::floor(std::min({Ax, Bx, Cx})))), X1 = std::min(Res - 1, int(std::ceil(std::max({Ax, Bx, Cx}))));
		const int Y0 = std::max(0, int(std::floor(std::min({Ay, By, Cy})))), Y1 = std::min(Res - 1, int(std::ceil(std::max({Ay, By, Cy}))));
		for (int Y = Y0; Y <= Y1; ++Y)
			for (int X = X0; X <= X1; ++X)
			{
				const double Px = X + 0.5, Py = Y + 0.5;
				const double W0 = ((Bx - Px) * (Cy - Py) - (Cx - Px) * (By - Py)) / Area;
				const double W1 = ((Cx - Px) * (Ay - Py) - (Ax - Px) * (Cy - Py)) / Area;
				const double W2 = 1.0 - W0 - W1;
				if (W0 < -1e-9 || W1 < -1e-9 || W2 < -1e-9) continue;
				Texel& O = Out[size_t(Y) * Res + X];
				O.P = Pos[A] * W0 + Pos[B] * W1 + Pos[C] * W2;
				O.N = (Nrm[A] * W0 + Nrm[B] * W1 + Nrm[C] * W2).Normalized();
				O.bOn = true;
			}
	}
	// Grown past the charts' edges, a texel at a time, from the nearest one on: so a texture filter
	// across an edge never reaches an empty texel (no seams).
	// (Only the texels that change are copied: the mask can be 2048 square.)
	std::vector<std::pair<size_t, size_t>> Take;
	for (int G = 0; G < Grow; ++G)
	{
		Take.clear();
		for (int Y = 0; Y < Res; ++Y)
			for (int X = 0; X < Res; ++X)
			{
				if (Out[size_t(Y) * Res + X].bOn) continue;
				for (int D = 0; D < 8; ++D)
				{
					static const int Dx[8] = {1, -1, 0, 0, 1, 1, -1, -1}, Dy[8] = {0, 0, 1, -1, 1, -1, 1, -1};
					const int Nx = X + Dx[D], Ny = Y + Dy[D];
					if (Nx < 0 || Ny < 0 || Nx >= Res || Ny >= Res) continue;
					if (Out[size_t(Ny) * Res + Nx].bOn)
					{
						Take.emplace_back(size_t(Y) * Res + X, size_t(Ny) * Res + Nx);
						break;
					}
				}
			}
		for (const auto& T : Take) Out[T.first] = Out[T.second];
	}
	return Out;
}

Jet Blaster(const V3& Nozzle, const V3& Dir)
{
	Jet J;
	J.Nozzle = Nozzle;
	J.Dir = Dir;
	J.Tan = BlastTan;
	J.Rate = BlastRate;
	return J;
}

Jet Gun(const V3& Nozzle, const V3& Dir)
{
	Jet J;
	J.Nozzle = Nozzle;
	J.Dir = Dir;
	J.Tan = GunTan;
	J.Rate = GunRate;
	return J;
}

Jet PrimerGun(const V3& Nozzle, const V3& Dir)
{
	Jet J = Gun(Nozzle, Dir);
	J.Rate = PrimeRate;
	return J;
}

double Amount(const Jet& J, const Texel& T, double Dt, double Grain)
{
	if (!T.bOn) return 0.0;
	const V3 D = T.P - J.Nozzle;
	const double Along = D.Dot(J.Dir);
	if (Along <= 1.0 || Along > J.Reach) return 0.0;
	// Only faces towards the nozzle (the far side of a panel is behind it).
	const double Facing = -T.N.Dot(J.Dir);
	if (Facing <= 0.05) return 0.0;
	const V3 Across = D - J.Dir * Along;
	const double Sigma = std::max(0.5, Along * J.Tan);   // cm
	const double R2 = Across.Dot(Across) / (Sigma * Sigma);
	if (R2 > 9.0) return 0.0;
	const double Spot = std::exp(-0.5 * R2);
	// (Grainy towards its edge: grit and droplets land one by one there, solid in the middle.)
	const double Edge = std::min(1.0, R2 / 4.0);
	const double Grains = 1.0 - Edge * 0.8 * (1.0 - Grain);
	return std::min(1.0, J.Rate * Dt * Spot * Grains * std::sqrt(Facing));
}

Layers Lay(Layers L, ELayer What, double K)
{
	K = std::clamp(K, 0.0, 1.0);
	switch (What)
	{
	case ELayer::Blast:
		// To steel: what was over it comes off first and faster, then the rust and old paint go.
		L.Primer = std::max(0.0, L.Primer - K * StripRate);
		L.Paint = std::max(0.0, L.Paint - K * StripRate);
		L.Bare = std::min(1.0, L.Bare + K);
		break;
	case ELayer::Prime: L.Primer = std::min(1.0, L.Primer + K); break;
	case ELayer::Paint: L.Paint = std::min(1.0, L.Paint + K); break;
	}
	return L;
}
} // namespace FinePaint
} // namespace DeadIronWorkshop
