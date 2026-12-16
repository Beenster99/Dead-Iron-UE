#include "Leak/OilSpots.h"

#include <algorithm>
#include <cmath>

namespace DeadIronLeak
{
namespace
{
constexpr double Pi = 3.14159265358979323846;
double SegDist(const OilSpot& P, double X, double Y, double Z)
{
	const double Ux = P.Bx - P.Ax, Uy = P.By - P.Ay, Uz = P.Bz - P.Az;
	const double L2 = Ux * Ux + Uy * Uy + Uz * Uz;
	double T = L2 > 1e-9 ? ((X - P.Ax) * Ux + (Y - P.Ay) * Uy + (Z - P.Az) * Uz) / L2 : 0.0;
	T = std::clamp(T, 0.0, 1.0);
	const double Dx = X - (P.Ax + Ux * T), Dy = Y - (P.Ay + Uy * T), Dz = Z - (P.Az + Uz * T);
	return std::sqrt(Dx * Dx + Dy * Dy + Dz * Dz);
}
} // namespace

int OilSpotSet::Count() const
{
	int N = 0;
	for (const OilSpot& P : S) N += P.Used() ? 1 : 0;
	return N;
}

void OilSpotSet::Shape(OilSpot& P, double DownX, double DownY, double DownZ, double Nx, double Ny, double Nz) const
{
	using T = OilSpotTuning;
	// All its oil as a disc first; what a disc can't hold (past MaxRadius) runs down the face.
	const double Area = P.Ml * T::SpreadCm2PerMl;
	const double Disc = std::sqrt(Area / Pi);
	// How steep the face is: the down along the face (down minus its part into the normal).
	const double Dn = DownX * Nx + DownY * Ny + DownZ * Nz;
	double Fx = DownX - Dn * Nx, Fy = DownY - Dn * Ny, Fz = DownZ - Dn * Nz;
	const double Steep = std::sqrt(Fx * Fx + Fy * Fy + Fz * Fz);   // 0 flat top or underside, 1 a wall
	if (Steep > 1e-6) { Fx /= Steep; Fy /= Steep; Fz /= Steep; }
	// On a wall a film runs once it's more than about a third of the most a spot spreads to.
	const double RunFrom = T::MaxRadiusCm * (0.35 + 0.65 * (1.0 - Steep));
	P.Radius = std::min(Disc, RunFrom);
	double Run = 0;
	if (Disc > RunFrom && Steep > 0.25)
	{
		// The rest of its area as a strip its width wide, down the face.
		const double Rest = Area - Pi * P.Radius * P.Radius;
		Run = std::min(Rest / std::max(2.0 * P.Radius, 0.5), T::MaxRunCm) * Steep;
	}
	else P.Radius = std::min(Disc, T::MaxRadiusCm);
	P.Bx = P.Ax + Fx * Run;
	P.By = P.Ay + Fy * Run;
	P.Bz = P.Az + Fz * Run;
}

void OilSpotSet::Add(double X, double Y, double Z, double DownX, double DownY, double DownZ, double Nx, double Ny, double Nz, double Ml)
{
	if (!(Ml > 0)) return;
	using T = OilSpotTuning;
	// Near one already: more oil on it (the top stays where it first met; a run moves its foot).
	int Best = -1;
	double BestD = 1e18;
	for (int i = 0; i < T::MaxSpots; ++i)
	{
		if (!S[size_t(i)].Used()) continue;
		const double D = SegDist(S[size_t(i)], X, Y, Z);
		if (D < S[size_t(i)].Radius + T::JoinCm && D < BestD) { Best = i; BestD = D; }
	}
	if (Best < 0)
	{
		// A new spot: in a free slot, else over the one that has dried most.
		for (int i = 0; i < T::MaxSpots && Best < 0; ++i)
			if (!S[size_t(i)].Used()) Best = i;
		if (Best < 0)
		{
			double Driest = 1e18;
			for (int i = 0; i < T::MaxSpots; ++i)
			{
				const double V = S[size_t(i)].Wet + 0.5 * S[size_t(i)].Dark;
				if (V < Driest) { Driest = V; Best = i; }
			}
		}
		OilSpot& P = S[size_t(Best)];
		P = OilSpot{};
		P.Ax = X; P.Ay = Y; P.Az = Z;
	}
	OilSpot& P = S[size_t(Best)];
	// (Fresh oil over a soaked spot brings its gloss back: half a millilitre wets it all again.)
	P.Ml += Ml;
	P.Wet = std::min(1.0, P.Wet + 2.0 * Ml);
	P.Dark = std::min(1.0, std::max(P.Dark, P.Wet));
	Shape(P, DownX, DownY, DownZ, Nx, Ny, Nz);
}

bool OilSpotSet::Step(double Dt)
{
	using T = OilSpotTuning;
	if (!(Dt > 0)) return Any();
	const double KWet = std::exp2(-Dt / T::WetHalfLifeS), KDark = std::exp2(-Dt / T::DarkHalfLifeS);
	for (OilSpot& P : S)
	{
		if (!P.Used()) continue;
		P.Wet *= KWet;
		P.Dark *= KDark;
		if (P.Wet < T::GoneBelow && P.Dark < T::GoneBelow) P = OilSpot{};
	}
	return Any();
}
} // namespace DeadIronLeak
