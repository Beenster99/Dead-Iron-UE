#include "Wet/BodyWet.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
namespace
{
double Clamp(double V, double Lo, double Hi) { return std::min(Hi, std::max(Lo, V)); }

// How much of the wheels' thrown mud reaches a band whose middle is at H m: all of it up to the
// wheel arches, tailing off to nothing at CakeTop.
double CakeShare(double H, const FBodyWetConfig& C)
{
	const double Full = 0.55 * C.CakeTop;
	if (H <= Full) return 1.0;
	return Clamp((C.CakeTop - H) / (C.CakeTop - Full), 0.0, 1.0);
}
} // namespace

const FBodyWetConfig& BodyWetConfig()
{
	static const FBodyWetConfig C;
	return C;
}

void StepBodyWet(FBodyWet& S, const FBodyWetIn& In, double Dt, double Dh, const FBodyWetConfig& C)
{
	Dt = std::max(0.0, Dt);
	Dh = std::max(0.0, Dh);
	const bool bIn = In.WaterNow > 0.0;
	// (Muddy water in the ruts wets her like any water, but only clean water washes.)
	const double WetNow = std::max(In.WaterNow, In.Puddle);
	const bool bWetIn = WetNow > 0.0;
	const double Rain = In.bCovered ? 0.0 : Clamp(In.Rain, 0.0, 1.0);

	// The wet line: up to the water and its bow wave while she's in it; it stays where it got to as
	// she dries, and goes when she's dry.
	if (bWetIn)
	{
		S.WetLine = std::max(S.WetLine, WetNow + Clamp(In.Bow, 0.0, C.SplashMost));
		S.Wet = 1.0;
	}
	else
	{
		const double Dry = std::max(0.0, In.DryRate) * (1.0 - 0.85 * Rain);
		S.Wet = std::max(0.0, S.Wet - Dh * Dry / C.DryHours);
		if (S.Wet <= 0.0) S.WetLine = 0.0;
	}

	// Rain: wet all over quickly, dries like the rest.
	if (Rain > S.RainWet)
		S.RainWet = std::min(Rain, S.RainWet + Dh / C.RainWetHours);
	else
		S.RainWet = std::max(Rain, S.RainWet - Dh * std::max(0.0, In.DryRate) / C.DryHours);

	const double Flow = std::fabs(In.Flow);
	for (int B = 0; B < WetBands; ++B)
	{
		double& D = S.Dirt[B];
		const double Mid = (B + 0.5) * C.Band;
		// Under water: fresh mud comes off fast, then the paint's own grime slowly, down to MostClean.
		if (bIn && Mid < In.WaterNow)
		{
			const double Work = Dt * (1.0 + Flow);
			if (D > 0.0) D = std::max(0.0, D - C.MudWash * Work);
			else D = std::max(-C.MostClean, D - C.GrimeWash * Work);
		}
		// The wheels throw mud up her sides in soft ground.
		const double Cake = (C.Cake * std::max(0.0, In.Slip) + C.CakeDrive * std::max(0.0, In.SoftSpeed)) * Dt * CakeShare(Mid, C);
		if (Cake > 0.0 && !(bIn && Mid < In.WaterNow)) D = std::min(1.0, D + Cake);
		// Rain rinses fresh mud, the higher bands (more exposed) more; washed paint dulls back slowly.
		if (D > 0.0) D = std::max(0.0, D - Dh * C.RainWash * Rain * (0.5 + 0.5 * B / double(WetBands - 1)));
		else if (D < 0.0 && !(bIn && Mid < In.WaterNow)) D = std::min(0.0, D + Dh * C.Settle);
	}
}

double DirtAt(const FBodyWet& S, double Height, const FBodyWetConfig& C)
{
	const double F = Clamp(Height / C.Band - 0.5, 0.0, double(WetBands - 1));
	const int I = std::min(WetBands - 2, int(F));
	const double T = F - I;
	return S.Dirt[I] * (1 - T) + S.Dirt[I + 1] * T;
}

FBodyWetWire PackBodyWet(const FBodyWet& S)
{
	FBodyWetWire W;
	W.LineCm = uint16_t(Clamp(std::round(S.WetLine * 100.0), 0.0, 65535.0));
	W.Wet = uint8_t(Clamp(std::round(S.Wet * 255.0), 0.0, 255.0));
	W.RainWet = uint8_t(Clamp(std::round(S.RainWet * 255.0), 0.0, 255.0));
	for (int B = 0; B < WetBands; ++B) W.Dirt[B] = int8_t(Clamp(std::round(S.Dirt[B] * 127.0), -127.0, 127.0));
	return W;
}

FBodyWet UnpackBodyWet(const FBodyWetWire& W)
{
	FBodyWet S;
	S.WetLine = W.LineCm / 100.0;
	S.Wet = W.Wet / 255.0;
	S.RainWet = W.RainWet / 255.0;
	for (int B = 0; B < WetBands; ++B) S.Dirt[B] = W.Dirt[B] / 127.0;
	return S;
}
} // namespace DeadIronSim
