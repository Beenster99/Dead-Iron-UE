#include "VehicleLook/TyreSquash.h"

#include <algorithm>
#include <cmath>

namespace DeadIronLook
{
double SectionOf(double Radius, double Width) { return std::max(0.0, std::min(0.9 * Width, 0.45 * Radius)); }

FTyreSquash Squash(const FTyreIn& In)
{
	FTyreSquash S;
	if (!In.Contact || In.Radius <= 0) return S;
	const double P = std::clamp(In.Pressure, 0.0, 1.0);
	const double H = In.Section > 0 ? In.Section : SectionOf(In.Radius, In.Width);
	const double Most = RimDeflection * H;
	S.Flat = std::clamp(In.FlatDrop * (1 - P), 0.0, Most);
	// Its real deflection: the load over the air's and the casing's stiffness at this pressure.
	const double K = std::max(In.StaticLoad, 1.0) / std::max(RatedDeflection * H, 1e-4);
	const double Stiff = K * (Casing + (1 - Casing) * P);
	const double Real = std::clamp(std::max(In.Load, 0.0) / Stiff, 0.0, Most);
	S.Sag = std::max(0.0, Real - S.Flat);
	S.Bulge = BulgeOf(S.Deflection(), In.Width, H, P);
	return S;
}

double BulgeOf(double Deflection, double Width, double Section, double Pressure)
{
	if (Section <= 0 || Width <= 0 || Deflection <= 0) return 0;
	const double X = Deflection / Section;
	const double Soft = 1 + Slack * (1 - std::clamp(Pressure, 0.0, 1.0));
	return std::clamp(Width * (BulgeLinear * X + BulgeSquare * X * X) * Soft, 0.0, MostBulge * Width);
}

double PressureOf(double Flat, double FlatDrop) { return FlatDrop > 0 ? std::clamp(1 - Flat / FlatDrop, 0.0, 1.0) : 1.0; }

uint8_t ToMm(double Metres)
{
	const double Mm = std::round(Metres * 1000.0);
	return uint8_t(std::clamp(Mm, 0.0, 255.0));
}

double FromMm(uint8_t Mm) { return double(Mm) / 1000.0; }
} // namespace DeadIronLook
