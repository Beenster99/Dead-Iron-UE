#include "VehicleUpgrades/CabMist.h"

#include <algorithm>

namespace DeadIronVehicleUpgrades
{
double DemistHeat(const MistIn& In, const MistTuning& T)
{
	if (!In.bDemister) return 0.0;
	const double Span = std::max(1.0, T.WarmFull - T.WarmFrom);
	return std::clamp((In.WaterTemp - T.WarmFrom) / Span, 0.0, 1.0);
}

double StepMist(double Mist, const MistIn& In, const MistTuning& T, double Dt)
{
	const double Wet = std::clamp(std::max(In.Damp, 0.0) + 0.5 * std::clamp(In.Cold, 0.0, 1.0), 0.0, 1.0);
	const double Heat = DemistHeat(In, T);
	double Rate = 0.0;
	if (In.bOccupied && Wet > 0.0 && Heat <= 0.0) Rate = T.Rise * Wet;
	else Rate = -T.Fall;
	Rate -= T.Clear * Heat;
	return std::clamp(Mist + Rate * Dt, 0.0, T.Most);
}

double SeeThrough(double FaceOpacity)
{
	const double Pass = 1.0 - std::clamp(FaceOpacity, 0.0, 1.0);
	return Pass * Pass;
}

PaneLook MistedPane(const PaneLook& Clean, double Mist, const MistTuning& T)
{
	const double Share = T.Most > 0.0 ? std::clamp(Mist / T.Most, 0.0, 1.0) : 0.0;
	PaneLook Out;
	Out.Opacity = std::max(Clean.Opacity, std::min(T.PaneMost, Clean.Opacity + T.PaneOpacity * Share));
	Out.Dust = std::min(1.0, Clean.Dust + T.PaneDust * Share);
	return Out;
}
} // namespace DeadIronVehicleUpgrades
