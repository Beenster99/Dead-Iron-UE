#include "VehicleUpgrades/Lamps.h"

#include <algorithm>
#include <cmath>

namespace DeadIronVehicleUpgrades
{
namespace LampsDetail
{
constexpr double Pi = 3.14159265358979323846;
double Rad(double Deg) { return Deg * Pi / 180.0; }
} // namespace LampsDetail

V3 BeamDir(double Yaw, double Dip)
{
	using namespace LampsDetail;
	const double Cy = std::cos(Rad(Yaw)), Sy = std::sin(Rad(Yaw)), Cd = std::cos(Rad(Dip)), Sd = std::sin(Rad(Dip));
	return V3(Sy * Cd, -Sd, -Cy * Cd);
}

PlacedBeam Place(const Beam& B, const V3& PivotGltf)
{
	PlacedBeam P;
	P.At = DesignOf(PivotGltf + B.At);
	P.Dir = BeamDir(B.Yaw, B.Dip);
	P.Lumens = B.Lumens;
	P.Reach = B.Reach;
	P.Inner = B.Inner;
	P.Outer = B.Outer;
	return P;
}

PlacedBeam Headlamp(const V3& At)
{
	PlacedBeam P;
	P.At = At;
	P.Dir = BeamDir(0, HeadDip);
	P.Lumens = HeadLumens;
	P.Reach = HeadReach;
	P.Inner = HeadInner;
	P.Outer = HeadOuter;
	return P;
}

double GroundLux(const std::vector<PlacedBeam>& Beams, double X, double Z)
{
	using namespace LampsDetail;
	double Lux = 0;
	for (const PlacedBeam& B : Beams)
	{
		const V3 To = V3(X, 0, Z) - B.At;
		const double D = To.Length();
		if (D < 1e-3 || D >= B.Reach || B.At.y <= 0) continue;
		const V3 V = To * (1.0 / D);
		const double CosA = std::clamp(V.Dot(B.Dir), -1.0, 1.0);
		const double CosOut = std::cos(Rad(B.Outer)), CosIn = std::cos(Rad(B.Inner));
		if (CosA <= CosOut) continue;
		const double Cone = CosA >= CosIn ? 1.0 : std::pow((CosA - CosOut) / std::max(1e-9, CosIn - CosOut), 2.0);
		const double Candela = B.Lumens / (2.0 * Pi * (1.0 - CosOut));
		const double Window = std::pow(1.0 - std::pow(D / B.Reach, 4.0), 2.0);
		const double Incidence = B.At.y / D;   // (the ground faces up)
		Lux += Candela * Cone * Window * Incidence / (D * D);
	}
	return Lux;
}

double ReachAhead(const std::vector<PlacedBeam>& Beams, double X, double Z0)
{
	double Best = 0;
	for (double S = 0.1; S < 400.0; S += 0.1)
		if (GroundLux(Beams, X, Z0 - S) >= LitLux) Best = S;
	return Best;
}

double ReachBehind(const std::vector<PlacedBeam>& Beams, double X, double Z0)
{
	double Best = 0;
	for (double S = 0.1; S < 400.0; S += 0.1)
		if (GroundLux(Beams, X, Z0 + S) >= LitLux) Best = S;
	return Best;
}

double WidthAt(const std::vector<PlacedBeam>& Beams, double Z)
{
	double Lo = 0, Hi = 0;
	bool bAny = false;
	for (double X = -40.0; X <= 40.0; X += 0.05)
		if (GroundLux(Beams, X, Z) >= LitLux)
		{
			if (!bAny) Lo = X;
			Hi = X;
			bAny = true;
		}
	return bAny ? Hi - Lo : 0.0;
}
} // namespace DeadIronVehicleUpgrades
