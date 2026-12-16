#include "Chart/Grid.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Map/MapPicker.h"

namespace DeadIronChart
{
namespace
{
double Mod100k(double V)
{
	const double M = std::fmod(V, 100000.0);
	return M < 0 ? M + 100000.0 : M;
}
} // namespace

std::string Grid::Square(double X, double Z) const
{
	if (!bReal) return std::string();
	double E, N;
	ToGrid(X, Z, E, N);
	const std::string R = DeadIronSim::MapPicker::GridRef(E, N);
	return R.size() >= 2 ? R.substr(0, 2) : std::string();
}

std::string Grid::Ref(double X, double Z, int Digits) const
{
	const int K = std::clamp(Digits / 2, 2, 5);
	double E, N;
	ToGrid(X, Z, E, N);
	const double Unit = std::pow(10.0, 5 - K);
	const long long Ef = (long long)std::floor(Mod100k(E) / Unit + 1e-9), Nf = (long long)std::floor(Mod100k(N) / Unit + 1e-9);
	char Buf[48];
	std::snprintf(Buf, sizeof Buf, "%0*lld %0*lld", K, Ef, K, Nf);
	const std::string Sq = Square(X, Z);
	return Sq.empty() ? std::string(Buf) : Sq + " " + Buf;
}

int Grid::KmLabel(double Metres)
{
	return int(std::floor(Mod100k(Metres) / 1000.0 + 1e-9)) % 100;
}

double LineStep(double Metres, double Pixels, double MinPx)
{
	if (Pixels <= 0) return 10000.0;
	for (const double S : {100.0, 1000.0, 10000.0})
		if (S / Metres * Pixels >= MinPx) return S;
	return 10000.0;
}

double BearingTo(double X0, double Z0, double X1, double Z1)
{
	const double Dx = X1 - X0, Dn = Z0 - Z1;   // east, north
	if (Dx == 0 && Dn == 0) return 0.0;
	double B = std::atan2(Dx, Dn) * 180.0 / 3.14159265358979323846;
	if (B < 0) B += 360.0;
	return B >= 360.0 ? B - 360.0 : B;
}

std::string DistanceWords(double Metres)
{
	char Buf[64];
	if (Metres < 1000.0)
		std::snprintf(Buf, sizeof Buf, "%d m", int(std::lround(Metres)));
	else
		std::snprintf(Buf, sizeof Buf, "%.2f km", Metres / 1000.0);
	std::string S = Buf;
	if (Metres >= 400.0)
	{
		std::snprintf(Buf, sizeof Buf, " (%.2f mi)", Metres / 1609.344);
		S += Buf;
	}
	return S;
}

double Ruler::Leg(size_t I) const
{
	if (I + 1 >= Points.size()) return 0.0;
	return std::hypot(Points[I + 1].X - Points[I].X, Points[I + 1].Z - Points[I].Z);
}

double Ruler::Length() const
{
	double L = 0;
	for (size_t I = 0; I + 1 < Points.size(); ++I) L += Leg(I);
	return L;
}

double Ruler::LengthTo(double X, double Z) const
{
	if (Points.empty()) return 0.0;
	return Length() + std::hypot(X - Points.back().X, Z - Points.back().Z);
}
} // namespace DeadIronChart
