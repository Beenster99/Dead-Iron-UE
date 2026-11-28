#include "VehicleLook/TyreSquash.h"

#include <algorithm>
#include <cmath>

namespace DeadIronLook
{
FTyreSquash Squash(const FTyreIn& In)
{
	FTyreSquash S;
	if (!In.Contact || In.Radius <= 0) return S;
	const double P = std::clamp(In.Pressure, 0.0, 1.0);
	const double Most = MostDeflection * In.Radius;
	S.Flat = std::clamp(In.FlatDrop * (1 - P), 0.0, Most);
	const double Share = std::clamp(In.Load / std::max(In.StaticLoad, 1.0), 0.0, SagMostLoads);
	S.Sag = std::clamp(SagAtRest * In.Radius * Share * (1 + SagSoftTyre * (1 - P)), 0.0, std::max(0.0, Most - S.Flat));
	S.Bulge = BulgeOf(S.Deflection(), In.Width);
	return S;
}

double BulgeOf(double Deflection, double Width) { return std::clamp(BulgeShare * Deflection, 0.0, MostBulge * std::max(Width, 0.0)); }

uint8_t ToMm(double Metres)
{
	const double Mm = std::round(Metres * 1000.0);
	return uint8_t(std::clamp(Mm, 0.0, 255.0));
}

double FromMm(uint8_t Mm) { return double(Mm) / 1000.0; }
} // namespace DeadIronLook
