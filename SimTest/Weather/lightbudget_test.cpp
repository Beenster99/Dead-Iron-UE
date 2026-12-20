// One light budget per moment (Sim/Weather/LightBudget, lighting plan "L4+ one picture", 18 Dec): the
// rules every moment keeps, whatever the weather, time and season.
#include "LightBudget.h"

#include <cmath>
#include <algorithm>
#include <cstdio>

using namespace DILight;
using TorqueSky::Sky;

static int Fails = 0;
static void Check(bool Ok, const char* What)
{
	std::printf("%s  %s\n", Ok ? "ok  " : "FAIL", What);
	if (!Ok) ++Fails;
}

enum class EWx { Clear, Broken, Overcast, Rain, Storm };

static FBudgetInputs Moment(EWx W, double Elev, double Snow = 0.0, double Moon = 0.0)
{
	FBudgetInputs In;
	Sky& S = In.Sky;
	S.SunElevation = Elev;
	S.ClearLux = TorqueSky::ClearSkyLux(Elev, TorqueSky::Looks());
	if (S.ClearLux <= 0.0) S.ClearLux = Elev > 0.0 ? 120000.0 * std::sin(Elev * 3.14159265 / 180.0) + 2000.0 : 2.0 * std::pow(10.0, Elev / 3.0);
	switch (W)
	{
	case EWx::Clear: break;
	case EWx::Broken: S.LowDrawn.Cover = 0.45; S.Weight[TorqueSky::Cumulus] = 1.0; break;
	case EWx::Overcast: S.LowDrawn.Cover = 1.0; S.Weight[TorqueSky::Stratocumulus] = 1.0; break;
	case EWx::Rain: S.LowDrawn.Cover = 1.0; S.MidDrawn.Cover = 0.9; S.Weight[TorqueSky::Nimbostratus] = 1.0; S.Weight[TorqueSky::Altostratus] = 1.0; break;
	case EWx::Storm: S.LowDrawn.Cover = 1.0; S.MidDrawn.Cover = 0.8; S.Weight[TorqueSky::Towering] = 1.0; S.Weight[TorqueSky::Altostratus] = 1.0; S.Thunder = 1.0; break;
	}
	In.SnowCover = Snow;
	In.MoonLux = Moon;
	return In;
}

int main()
{
	const EWx All[] = {EWx::Clear, EWx::Broken, EWx::Overcast, EWx::Rain, EWx::Storm};
	const double Times[] = {45.0, 8.0, 1.0, -4.0, -20.0};
	const double Snows[] = {0.0, 1.0};
	bool BaseNotDarker = true, ShadeLit = true, Floor = true, Finite = true;
	for (EWx W : All)
		for (double E : Times)
			for (double Sn : Snows)
			{
				const FLightBudget B = Budget(Moment(W, E, Sn));
				Finite &= std::isfinite(B.GlobalLux) && std::isfinite(B.BaseLum) && std::isfinite(B.HazeLum) && std::isfinite(B.WhiteK);
				if (B.Cover > 0.0) BaseNotDarker &= B.BaseLum >= B.GroundLum * 0.999;
				if (E > 0.0) ShadeLit &= B.ShadeRatio > 0.05;
				Floor &= B.GlobalLux >= 0.01 * 0.999;
			}
	Check(Finite, "every moment: finite figures");
	Check(BaseNotDarker, "every moment: a cloud base is never darker than the ground it lights (snow too)");
	Check(ShadeLit, "every day moment: shade gets at least 5% of the sunlit ground's light (never black)");
	Check(Floor, "every moment: at least the night floor (0.01 lux)");

	const FLightBudget Clear = Budget(Moment(EWx::Clear, 45.0));
	const FLightBudget Over = Budget(Moment(EWx::Overcast, 45.0));
	const FLightBudget Rain = Budget(Moment(EWx::Rain, 45.0));
	const FLightBudget Storm = Budget(Moment(EWx::Storm, 45.0));
	const FLightBudget Broken = Budget(Moment(EWx::Broken, 45.0));
	std::printf("     noon global: clear %.0f, broken %.0f, overcast %.0f, rain %.0f, storm %.0f lux\n", Clear.GlobalLux, Broken.GlobalLux, Over.GlobalLux, Rain.GlobalLux, Storm.GlobalLux);
	std::printf("     Duv clear %.4f overcast %.4f\n", Clear.WhiteDuv, Over.WhiteDuv);
	std::printf("     shade ratio clear %.2f broken %.2f; base cd/m2 overcast %.0f rain %.0f storm %.0f; WhiteK clear %.0f overcast %.0f\n",
		Clear.ShadeRatio, Broken.ShadeRatio, Over.BaseLum, Rain.BaseLum, Storm.BaseLum, Clear.WhiteK, Over.WhiteK);
	Check(Over.GlobalLux > 0.15 * Clear.GlobalLux && Over.GlobalLux < 0.45 * Clear.GlobalLux, "overcast stratocumulus: 15-45% of a clear noon (measured 20-35%)");
	Check(Rain.GlobalLux > 0.05 * Clear.GlobalLux && Rain.GlobalLux < 0.2 * Clear.GlobalLux, "rain under nimbostratus: 5-20% of clear");
	Check(Storm.GlobalLux > 0.01 * Clear.GlobalLux && Storm.GlobalLux < 0.08 * Clear.GlobalLux, "thunderstorm: 1-8% of clear (dark as a storm is)");
	Check(Clear.ShadeRatio > 0.1 && Clear.ShadeRatio < 0.3, "clear noon: shade 10-30% of sun (2-3 stops)");
	Check(Over.SunLux < 0.01 * Clear.SunLux, "closed deck: the sun's beam is gone");
	Check(Over.BaseLum > Rain.BaseLum && Rain.BaseLum > Storm.BaseLum, "bases darken stratocumulus > nimbostratus > storm");
	Check(Over.WhiteK > 5500.0 && Over.WhiteK < 8000.0, "overcast light is neutral daylight (5500-8000 K): no lilac or amber cast");
	Check(Clear.WhiteK > 5000.0 && Clear.WhiteK < 7500.0, "clear noon light 5000-7500 K");
	Check(std::fabs(Duv(FRgb{1.0, 1.0, 1.0})) < 0.004, "Duv: D65 white sits on the daylight line (|Duv| < 0.004)");
	Check(Duv(FRgb{1.0, 0.8, 1.1}) < -0.01, "Duv: a lilac colour is magenta (Duv < -0.01)");
	Check(std::fabs(Over.WhiteDuv) < 0.008 && std::fabs(Clear.WhiteDuv) < 0.008, "overcast and clear light: no tint off the daylight line (|Duv| < 0.008)");
	{
		FBudgetInputs Dusk = Moment(EWx::Overcast, 2.0);
		const FLightBudget D = Budget(Dusk);
		Check(Kelvin(D.BeamColour) > Kelvin(D.SunColour) + 500.0, "low sun under a closed deck: the beam's colour is the cloud's, not the red sun's");
	}
	{
		const FRgb A0 = AmbientScale(Clear), A1 = AmbientScale(Over), A2 = AmbientScale(Storm);
		std::printf("     ambient scale clear %.2f %.2f %.2f, overcast %.2f %.2f %.2f, storm %.2f %.2f %.2f\n", A0.R, A0.G, A0.B, A1.R, A1.G, A1.B, A2.R, A2.G, A2.B);
		Check(std::fabs(A0.R - 1.0) < 0.05 && std::fabs(A0.B - 1.0) < 0.05, "clear sky: the engine's clear-sky ambient is left as it is");
		Check(A2.G < A1.G, "storm: the sky ambient dimmed more than under plain overcast");
		Check(A1.R / A1.B > 1.15, "overcast: the ambient loses the clear sky's blue (cloud light is neutral)");
	}
	const FLightBudget Low = Budget(Moment(EWx::Clear, 3.0));
	Check(Kelvin(Low.SunColour) < 4000.0, "a low sun's beam is warm (< 4000 K)");
	const FLightBudget Snow = Budget(Moment(EWx::Overcast, 20.0, 1.0)), Grass = Budget(Moment(EWx::Overcast, 20.0, 0.0));
	Check(Snow.GlobalLux > Grass.GlobalLux * 1.3, "snow under a deck: the ground lights the base back (brighter than over grass)");
	Check(Snow.BaseLum >= Snow.GroundLum, "snow under a deck: the sky is at least as bright as the snow");
	Check(std::fabs(Over.HazeLum - Over.BaseLum) < 0.35 * Over.BaseLum, "closed deck: the haze low down is about as bright as the base (no white band)");
	// Nothing jumps: cover from 0 to 1 in small steps.
	bool Smooth = true;
	double Was = -1.0;
	for (int I = 0; I <= 100; ++I)
	{
		FBudgetInputs In = Moment(EWx::Overcast, 30.0);
		In.Sky.LowDrawn.Cover = I / 100.0;
		const double G = Budget(In).GlobalLux;
		if (Was > 0.0 && std::fabs(G - Was) > 0.06 * Was) { Smooth = false; std::printf("     step at cover %d%%: %.0f -> %.0f\n", I, Was, G); }
		Was = G;
	}
	Check(Smooth, "cover 0 -> 1: the light eases (no step over 6% between 1% covers)");
	// Night: the moon through cloud, the floor below it.
	const FLightBudget Moonlit = Budget(Moment(EWx::Clear, -30.0, 0.0, 0.25));
	const FLightBudget MoonOver = Budget(Moment(EWx::Overcast, -30.0, 0.0, 0.25));
	Check(Moonlit.bNight && Moonlit.GlobalLux > 0.2, "full moon, clear: ~0.25 lux");
	Check(MoonOver.GlobalLux < Moonlit.GlobalLux && MoonOver.GlobalLux >= 0.01, "full moon behind a deck: dimmer, never under the floor");
	{
		// The light stays on the Planckian line at dusk (round 15: a storm dusk drew pink-purple, Duv -0.022).
		double Worst = 0.0;
		for (EWx W : All)
			for (double E : {20.0, 8.0, 5.0, 3.0, 1.0, 0.0, -2.0, -4.0})
			{
				const FLightBudget B = Budget(Moment(W, E));
				Worst = std::max({Worst, std::fabs(Duv(B.SkyColour)), B.BaseLum > 0.0 ? std::fabs(Duv(B.BaseColour)) : 0.0, std::fabs(Duv(B.SunColour))});
			}
		std::printf("     dusk tint: worst |Duv| %.4f\n", Worst);
		Check(Worst < 0.006, "sun, sky and base colours stay within Duv 0.006 of the Planckian line, sunset included");
	}
	{
		// The beam follows the cloud drawn on the sun's ray, not the cover overhead.
		FBudgetInputs Gap = Moment(EWx::Overcast, 30.0);
		Gap.SunRayLow = 0.0;   // (a gap in the deck between here and the sun)
		FBudgetInputs Shaded = Moment(EWx::Broken, 30.0);
		Shaded.SunRayLow = 1.0;   // (a cumulus over the sun)
		const FLightBudget G = Budget(Gap), Sh = Budget(Shaded), Plain = Budget(Moment(EWx::Broken, 30.0));
		std::printf("     beam: overcast with a gap to the sun %.2f (closed %.2f), broken with a cloud on the sun %.3f, broken overhead %.2f\n",
			G.SunThrough, G.BeamClosed, Sh.SunThrough, Plain.SunThrough);
		Check(G.SunThrough > 0.9 && G.BeamClosed < 0.05, "beam: a gap toward the sun lets it through, under a deck overhead");
		Check(Sh.SunThrough < 0.05 && Sh.BeamClosed > 0.95, "beam: a cloud on the sun puts it out, on a broken day");
		Check(Plain.SunThrough > 0.95, "beam: broken cloud overhead leaves the beam to the cloud shadow map (no grey noon)");
		FBudgetInputs Deck = Moment(EWx::Overcast, 30.0);
		Check(Budget(Deck).SunThrough < 0.05, "beam: with no ray known, a closed deck overhead stands in");
	}
	{
		// A rain shaft's light: under its own cloud, whatever the camera's sky; a thundery one darker; white.
		const FRgb Shower = UnderShowerLux(Clear, 80.0), Storm = UnderShowerLux(Clear, 144.0);
		const FRgb LowShower = UnderShowerLux(Low, 80.0);
		std::printf("     under a shower: %.0f lux (storm %.0f, low sun %.0f); clear ground %.0f\n", Shower.Luma(), Storm.Luma(), LowShower.Luma(), Clear.GlobalLux);
		Check(Shower.Luma() < 0.2 * Clear.GlobalLux && Shower.Luma() > 0.02 * Clear.GlobalLux, "rain shaft: lit by the light under its cloud (2-20% of a clear day's)");
		Check(Storm.Luma() < Shower.Luma(), "rain shaft: a thundery shower's curtain is darker");
		Check(LowShower.Luma() < Shower.Luma(), "rain shaft: dimmer with a low sun");
	}
	std::printf("%s\n", Fails ? "lightbudget_test FAILED" : "lightbudget_test PASS");
	return Fails ? 1 : 0;
}
