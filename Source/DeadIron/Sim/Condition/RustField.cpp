// Dead Iron src/sim/rustField.ts at 64766a9, line for line (see RustField.h).
#include "Condition/RustField.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace DeadIronCondition
{
const RustTuning& Tuning()
{
	static const RustTuning T;
	return T;
}

double Hash(int I, int J, int K)
{
	// (Math.imul and >>> on 32-bit whole numbers, as the shader's uint arithmetic.)
	uint32_t h = (uint32_t(I + 4096) * 0x8da6b343u) ^ (uint32_t(J + 4096) * 0xd8163841u) ^ (uint32_t(K + 4096) * 0xcb1ab31fu);
	h = (h ^ (h >> 13)) * 0x2c1b3c6du;
	h ^= h >> 16;
	return double(h) / 4294967296.0;
}

double Noise(double X, double Y, double Z)
{
	const double Fi = std::floor(X), Fj = std::floor(Y), Fk = std::floor(Z);
	const int i = int(Fi), j = int(Fj), k = int(Fk);
	double u = X - Fi, v = Y - Fj, w = Z - Fk;
	u = u * u * (3 - 2 * u);
	v = v * v * (3 - 2 * v);
	w = w * w * (3 - 2 * w);
	const double a = Hash(i, j, k) + (Hash(i + 1, j, k) - Hash(i, j, k)) * u;
	const double b = Hash(i, j + 1, k) + (Hash(i + 1, j + 1, k) - Hash(i, j + 1, k)) * u;
	const double c = Hash(i, j, k + 1) + (Hash(i + 1, j, k + 1) - Hash(i, j, k + 1)) * u;
	const double d = Hash(i, j + 1, k + 1) + (Hash(i + 1, j + 1, k + 1) - Hash(i, j + 1, k + 1)) * u;
	const double ab = a + (b - a) * v;
	const double cd = c + (d - c) * v;
	return ab + (cd - ab) * w;
}

double Field(const V3& P)
{
	const RustTuning& F = Tuning();
	// (The fine noise is moved off the coarse one's lattice, so their whole points never line up into squares.)
	return F.Coarse * Noise(P.x * F.CoarseScale, P.y * F.CoarseScale, P.z * F.CoarseScale) +
		   (1 - F.Coarse) * Noise(P.x * F.FineScale + 17.3, P.y * F.FineScale + 5.1, P.z * F.FineScale + 11.7);
}

static double Smooth(double A, double B, double X)
{
	const double t = std::min(1.0, std::max(0.0, (X - A) / (B - A)));
	return t * t * (3 - 2 * t);
}

double Prone(double B0, double B1, double B2, double B3, double Y, double Up)
{
	const RustTuning& E = Tuning();
	const double LowHere = 1 - Smooth(E.LowFrom, E.LowTo, Y);
	double p = LowHere * E.Low;
	if (B0 + B1 > 1e-4)
	{
		// (A lying piece's lo B is written as -1 - lo B: Dead Iron adds 100, which a 16-bit UV can't hold.)
		const bool bLying = B2 < -0.5;
		const double LoB = bLying ? -1 - B2 : B2;
		const double e = std::min(std::min(B0, B1), std::min(LoB, B3));
		const double EdgeHere = (1 - Smooth(0, E.Edge, e)) * E.EdgeWeight;
		const double BottomHere = bLying ? 0 : (1 - Smooth(0, E.Bottom, B0)) * E.BottomWeight;
		// (Dead Iron UE: a floor facing up holds water, worst where it meets its walls.)
		const double Pool = bLying && Up > E.PoolUp ? E.PoolFloor + (1 - Smooth(0, E.PoolEdge, e)) * E.PoolWeight : 0;
		p += std::max(std::max(EdgeHere, BottomHere), Pool);
	}
	return std::min(1.0, p);
}

double At(const V3& P, double ProneHere)
{
	return Field(P) + Tuning().Strength * (Tuning().Mean - ProneHere);
}

double CutFor(double Share)
{
	if (!(Share > 0)) return -1;
	static const std::vector<double> Table = [] {
		// Many points of the field, the same on every machine: a fixed stream of points (Dead Iron's LCG).
		const int n = 40000;
		std::vector<double> Vals(n);
		uint32_t s = 12345;
		auto r = [&s]() {
			s = s * 1103515245u + 12345u;
			return (double(s) / 4294967296.0) * 6 - 3;
		};
		for (int i = 0; i < n; i++)
		{
			// (Arguments in the order JavaScript evaluates them: x, y, z.)
			const double x = r(), y = r(), z = r();
			Vals[size_t(i)] = Field(V3(x, y, z));
		}
		std::sort(Vals.begin(), Vals.end());
		std::vector<double> T(101);
		for (int i = 0; i <= 100; i++) T[size_t(i)] = Vals[size_t(std::min(n - 1, int(std::floor((i / 100.0) * (n - 1)))))];
		return T;
	}();
	const double x = std::min(1.0, Share) * 100;
	const int i = std::min(99, int(std::floor(x)));
	return Table[size_t(i)] + (Table[size_t(i + 1)] - Table[size_t(i)]) * (x - i);
}

double BloomCut(double Rust)
{
	const RustTuning& B = Tuning();
	const double Share = B.BloomMost * std::max(0.0, std::min(1.0, (Rust - B.BloomFrom) / (1 - B.BloomFrom)));
	return Share > 0 ? CutFor(Share) : -1;
}

double HoleCut(double Holes)
{
	return Holes > 0 ? CutFor(Holes * Tuning().HoleShare) : -1;
}

double ThickCut(double Rust, double Holes)
{
	const RustTuning& T = Tuning();
	const double Share = Holes * T.HoleShare + T.ThickShare * std::max(0.0, (Rust - T.ThickFrom) / (1 - T.ThickFrom));
	return Share > 0 ? CutFor(std::min(T.ThickMost, Share)) : -1;
}

double HolesOfAge(double Age)
{
	return std::max(0.0, (Age - Tuning().HolesFrom) / (1 - Tuning().HolesFrom));
}
} // namespace DeadIronCondition
