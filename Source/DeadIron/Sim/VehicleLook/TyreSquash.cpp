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
	S.Bulge = std::min(BulgeShare * S.Deflection(), MostBulge * std::max(In.Width, 0.0));
	return S;
}

uint8_t ToMm(double Metres)
{
	const double Mm = std::round(Metres * 1000.0);
	return uint8_t(std::clamp(Mm, 0.0, 255.0));
}

double FromMm(uint8_t Mm) { return double(Mm) / 1000.0; }
} // namespace DeadIronLook
