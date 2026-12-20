#include "LightBudget.h"

#include <algorithm>
#include <cmath>

namespace DILight
{
namespace
{
constexpr double Pi = 3.14159265358979323846;
constexpr double DegToRad = Pi / 180.0;
double Clamp01(double V) { return V < 0.0 ? 0.0 : V > 1.0 ? 1.0 : V; }
double Smooth(double A, double B, double V) { const double T = Clamp01((V - A) / (B - A)); return T * T * (3.0 - 2.0 * T); }
double Lerp(double A, double B, double T) { return A + (B - A) * T; }
FRgb Unit(FRgb C)
{
	const double L = std::max(C.Luma(), 1e-9);
	return {C.R / L, C.G / L, C.B / L};
}
FRgb Mix(const FRgb& A, double Wa, const FRgb& B, double Wb)
{
	const double W = std::max(Wa + Wb, 1e-12);
	return Unit({(A.R * Wa + B.R * Wb) / W, (A.G * Wa + B.G * Wb) / W, (A.B * Wa + B.B * Wb) / W});
}

// Each kind's optical depth where it covers (visible light), a middling one of its kind: the drawn cloud's
// weights blend them. Thunder deepens the heaped kinds (a cumulonimbus is 100+).
// (cumulus, stratocumulus, stratus, nimbostratus, towering, altocumulus, altostratus, cirrus, cirrostratus)
constexpr double KindTau[TorqueSky::KindCount] = {15.0, 18.0, 20.0, 60.0, 80.0, 5.0, 10.0, 0.4, 1.2};

// A conservative scattering layer's diffuse transmission (two-stream, asymmetry g = 0.85): 1 / (1 + 3/4 (1-g) tau).
double Through(double Tau) { return 1.0 / (1.0 + 0.75 * (1.0 - 0.85) * std::max(Tau, 0.0)); }

void PlanckXy(double T, double& x, double& y);
FRgb PlanckRgb(double T);
double KelvinOf(const FRgb& C);
// The light's colour: the sun's beam through the air (redder as the air mass grows); the clear sky's blue.
// [19 Dec] put on the Planckian line at its own temperature: the air mass's red and blue losses as three
// numbers drift off it towards magenta at a low sun (Si-Beast round 15: storm dusk drawn pink-purple, the
// budget's base R/G 1.9 B/G 1.09, Duv -0.022; real daylight and twilight sit within about +-0.005).
FRgb SunColourAt(double ElevationDeg)
{
	const double E = std::max(ElevationDeg, 0.5);
	const double AirMass = 1.0 / (std::sin(E * DegToRad) + 0.50572 * std::pow(E + 6.07995, -1.6364));
	const FRgb Raw = Unit({1.0, std::exp(-0.055 * (AirMass - 1.0)), 0.93 * std::exp(-0.16 * (AirMass - 1.0))});
	return PlanckRgb(KelvinOf(Raw));
}
// The clear sky's diffuse on the ground as the sun sets: towards a neutral 6,500 K near sunset (the blue
// overhead and the bright warm horizon round the sun together), back to the deep blue of the blue hour.
FRgb TwilightSkyColour(double ElevationDeg);
const FRgb ClearSkyBlue = Unit({0.78, 0.93, 1.32});
const FRgb MoonColour = Unit({1.04, 1.0, 0.92});
const FRgb NightFloorColour = Unit({1.0, 0.97, 0.92});   // (airglow green and towns' sodium averaged near neutral)

double LayerTau(const TorqueSky::Sky& S, int From, int To)
{
	double W = 0.0, T = 0.0;
	for (int K = From; K < To; ++K)
	{
		W += S.Weight[K];
		T += S.Weight[K] * KindTau[K];
	}
	return W > 1e-6 ? T / W : KindTau[From];
}
}

double Kelvin(const FRgb& C)
{
	const double X = 0.4124 * C.R + 0.3576 * C.G + 0.1805 * C.B;
	const double Y = 0.2126 * C.R + 0.7152 * C.G + 0.0722 * C.B;
	const double Z = 0.0193 * C.R + 0.1192 * C.G + 0.9505 * C.B;
	const double Sum = std::max(X + Y + Z, 1e-9);
	const double x = X / Sum, y = Y / Sum;
	const double N = (x - 0.3320) / (0.1858 - y);
	const double K = 449.0 * N * N * N + 3525.0 * N * N + 6823.3 * N + 5520.33;
	return std::clamp(K, 1500.0, 25000.0);
}

namespace
{
void XyOf(const FRgb& C, double& x, double& y)
{
	const double X = 0.4124 * C.R + 0.3576 * C.G + 0.1805 * C.B;
	const double Y = 0.2126 * C.R + 0.7152 * C.G + 0.0722 * C.B;
	const double Z = 0.0193 * C.R + 0.1192 * C.G + 0.9505 * C.B;
	const double Sum = std::max(X + Y + Z, 1e-9);
	x = X / Sum;
	y = Y / Sum;
}
// The Planckian locus in xy (Kim et al. 2002, 1667 .. 25000 K).
void PlanckXy(double T, double& x, double& y)
{
	T = std::clamp(T, 1667.0, 25000.0);
	const double I = 1e3 / T, I2 = I * I, I3 = I2 * I;
	x = T <= 4000.0 ? -0.2661239 * I3 - 0.2343589 * I2 + 0.8776956 * I + 0.179910
					: -3.0258469 * I3 + 2.1070379 * I2 + 0.2226347 * I + 0.240390;
	const double x2 = x * x, x3 = x2 * x;
	y = T <= 2222.0 ? -1.1063814 * x3 - 1.34811020 * x2 + 2.18555832 * x - 0.20219683
	  : T <= 4000.0 ? -0.9549476 * x3 - 1.37418593 * x2 + 2.09137015 * x - 0.16748867
					:  3.0817580 * x3 - 5.87338670 * x2 + 3.75112997 * x - 0.37001483;
}
void UvOf(double x, double y, double& u, double& v)
{
	const double D = -2.0 * x + 12.0 * y + 3.0;
	u = 4.0 * x / D;
	v = 6.0 * y / D;
}
}
namespace
{
// A blackbody's colour, linear Rec.709 of unit luminance.
FRgb PlanckRgb(double T)
{
	double x = 0.0, y = 0.0;
	PlanckXy(T, x, y);
	const double X = x / std::max(y, 1e-9), Y = 1.0, Z = (1.0 - x - y) / std::max(y, 1e-9);
	return Unit({std::max(3.2406 * X - 1.5372 * Y - 0.4986 * Z, 0.0), std::max(-0.9689 * X + 1.8758 * Y + 0.0415 * Z, 0.0),
		std::max(0.0557 * X - 0.2040 * Y + 1.0570 * Z, 0.0)});
}
double KelvinOf(const FRgb& C) { return Kelvin(C); }
FRgb TwilightSkyColour(double ElevationDeg)
{
	const double W = 0.8 * Smooth(15.0, 0.0, ElevationDeg) * Smooth(-7.0, -1.5, ElevationDeg);
	return Mix(ClearSkyBlue, 1.0 - W, PlanckRgb(6500.0), W);
}
}

FRgb UnderShowerLux(const FLightBudget& B, double Tau)
{
	const FRgb C = Mix(B.SunColour, B.SunLux, B.ClearSkyColour, B.ClearSkyLux);
	const double E = (B.SunLux + B.ClearSkyLux) * Through(Tau);
	return {C.R * E, C.G * E, C.B * E};
}

FRgb AmbientScale(const FLightBudget& B, double Most)
{
	if (B.ClearSkyLux <= 1e-6) return {Most, Most, Most};
	const double K = B.SkyLux / B.ClearSkyLux;
	auto Ch = [K, Most](double Want, double Clear) { return std::clamp(K * Want / std::max(Clear, 1e-6), 0.0, Most); };
	return {Ch(B.SkyColour.R, B.ClearSkyColour.R), Ch(B.SkyColour.G, B.ClearSkyColour.G), Ch(B.SkyColour.B, B.ClearSkyColour.B)};
}

double Duv(const FRgb& C)
{
	double x = 0.0, y = 0.0, px = 0.0, py = 0.0, u = 0.0, v = 0.0, pu = 0.0, pv = 0.0;
	XyOf(C, x, y);
	PlanckXy(Kelvin(C), px, py);
	UvOf(x, y, u, v);
	UvOf(px, py, pu, pv);
	const double D = std::sqrt((u - pu) * (u - pu) + (v - pv) * (v - pv));
	return v >= pv ? D : -D;
}

FLightBudget Budget(const FBudgetInputs& In)
{
	const TorqueSky::Sky& S = In.Sky;
	FLightBudget B;
	B.GroundAlbedo = Lerp(Clamp01(In.GroundAlbedo), 0.8, Clamp01(In.SnowCover));

	// The cloud drawn: each layer's cover and depth, the low layer deepened by thunder.
	const double Thunder = Clamp01(S.Thunder);
	const double TauLow = LayerTau(S, TorqueSky::Cumulus, TorqueSky::Altocumulus) * (1.0 + 0.8 * Thunder);
	const double TauMid = LayerTau(S, TorqueSky::Altocumulus, TorqueSky::Cirrus);
	const double TauHigh = LayerTau(S, TorqueSky::Cirrus, TorqueSky::KindCount);
	const double CL = Clamp01(S.LowDrawn.Cover), CM = Clamp01(S.MidDrawn.Cover), CH = Clamp01(S.HighShown);
	// (random overlap of the low and middle: the share of the sky with cloud on the way; the high veil is thin)
	const double C = 1.0 - (1.0 - CL) * (1.0 - CM);
	B.Cover = C;
	B.Tau = C > 1e-6 ? (CL * TauLow + CM * TauMid) / C : 0.0;
	B.Closed = Smooth(0.85, 0.97, std::max(CL, CM));
	B.Transmit = Through(B.Tau);

	// The light above the cloud: the sun's beam and the clear sky's diffuse (from the clear-sky table the
	// sky already lights by), or by night the moon's; never below the night floor in the end.
	const double Elev = S.SunElevation;
	const double ClearLux = std::max(S.ClearLux, 0.0);
	const double Moon = std::max(In.MoonLux, 0.0);
	B.bNight = ClearLux < Moon || Elev < -6.0;
	double DirTop = 0.0, DiffTop = 0.0;
	FRgb DirColour, DiffColour;
	if (!B.bNight)
	{
		// (beam W/m2 x 93 lm/W, at most 88% of the whole; twilight is all diffuse)
		DirTop = std::min(TorqueSky::ClearDirect(Elev) * 93.0, 0.88 * ClearLux);
		DiffTop = ClearLux - DirTop;
		DirColour = SunColourAt(Elev);
		// (the clear sky's light turns from blue toward the low sun's as it sets)
		DiffColour = TwilightSkyColour(Elev);
	}
	else
	{
		DirTop = 0.85 * Moon;
		DiffTop = 0.15 * Moon;
		DirColour = MoonColour;
		DiffColour = MoonColour;
	}
	const double Top = DirTop + DiffTop;
	const double Mu = std::max(std::sin(std::max(B.bNight ? 30.0 : Elev, 1.0) * DegToRad), 0.05);

	// The beam where no drawn cloud shades it: thinned by the high veil, gone as the deck closes.
	const double HighThin = std::exp(-CH * TauHigh / Mu);
	// (the beam here: the drawn cloud on the sun's ray, or with no map the cover overhead)
	{
		const double RL = In.SunRayLow >= 0.0 ? Clamp01(In.SunRayLow) : CL, RM = In.SunRayMid >= 0.0 ? Clamp01(In.SunRayMid) : CM;
		// (only the closing part: the map's cover is a mean over ~1.4 km texels, and a broken sky's cumulus is either
		// on the sun or not, which the engine's cloud shadow map draws pixel by pixel; round 17: a fair noon with
		// 18% on the ray read 0.64 and would have softened the whole sun)
		const double ShutL = Smooth(0.85, 0.97, RL), ShutM = Smooth(0.85, 0.97, RM);
		B.SunThrough = HighThin * Lerp(1.0, std::exp(-TauLow / Mu), ShutL) * Lerp(1.0, std::exp(-TauMid / Mu), ShutM);
		B.BeamClosed = std::max(ShutL, ShutM);
	}
	B.SunLux = DirTop * HighThin * Lerp(1.0, std::exp(-B.Tau / Mu), B.Closed);
	B.SunColour = DirColour;
	B.BeamColour = Mix(DirColour, 1.0 - B.Closed, Mix(DirColour, DirTop, DiffColour, DiffTop), B.Closed);
	// Diffuse: the clear part's sky, and what the cloudy part lets through (all of the light above it,
	// beam included, scattered). The ground and the cloud base pass light back and forth: E / (1 - A R C).
	const double Reflect = 1.0 - B.Transmit;
	const double First = (1.0 - C) * DiffTop * Lerp(1.0, HighThin, 0.3) + C * B.Transmit * Top;
	const double Bounce = 1.0 / std::max(1.0 - B.GroundAlbedo * Reflect * C, 0.05);
	B.SkyLux = First * Bounce;
	B.ClearSkyLux = DiffTop;
	B.ClearSkyColour = DiffColour;
	B.SkyColour = Mix(DiffColour, (1.0 - C) * DiffTop, Mix(DirColour, DirTop, DiffColour, DiffTop), C * B.Transmit * Top);
	// The beam on open ground, on the mean: where the low and middle cloud leave the sun clear, and what
	// the cloud's own depth lets straight through elsewhere (the drawn shadows do the where).
	const double BeamMean = DirTop * HighThin * ((1.0 - C) + C * std::exp(-B.Tau / Mu));
	B.GlobalLux = BeamMean + B.SkyLux;
	B.ShadeRatio = (B.SunLux + B.SkyLux) > 0.0 ? B.SkyLux / (B.SunLux + B.SkyLux) : 1.0;

	// The night floor: starlight, airglow and the towns' glow on cloud.
	const double Floor = std::max(In.NightFloorLux, 0.0);
	if (B.GlobalLux < Floor)
	{
		const double Add = Floor - B.GlobalLux;
		B.SkyColour = Mix(B.SkyColour, B.SkyLux, NightFloorColour, Add);
		B.SkyLux += Add;
		B.GlobalLux = Floor;
		B.ShadeRatio = (B.SunLux + B.SkyLux) > 0.0 ? B.SkyLux / (B.SunLux + B.SkyLux) : 1.0;
	}

	// What you see: the base passes on what it lets through and sends back what the ground gives it.
	const FRgb Light = Mix(B.SunColour, BeamMean, B.SkyColour, B.SkyLux);
	if (C > 1e-6)
	{
		B.BaseLum = (B.Transmit * Top + Reflect * B.GroundAlbedo * B.GlobalLux) / Pi;
		B.BaseLum = std::max(B.BaseLum, B.GroundAlbedo * B.GlobalLux / Pi);   // (never darker than the ground it lights)
		B.BaseColour = Mix(Mix(DirColour, DirTop, DiffColour, DiffTop), B.Transmit * Top, Light, Reflect * B.GroundAlbedo * B.GlobalLux);
	}
	B.GroundLum = B.GroundAlbedo * B.GlobalLux / Pi;
	// The haze low down glows with the diffuse light that is actually there: under a deck about as bright as
	// the base (no white band under a dark deck), under a clear sky as the sky's horizon.
	B.HazeLum = Lerp(1.15 * B.SkyLux / Pi, std::max(B.BaseLum, B.SkyLux / Pi), B.Closed);
	B.HazeColour = Mix(B.SkyColour, 1.0 - B.Closed, B.BaseColour, B.Closed);
	B.WhiteK = Kelvin(Light);
	B.WhiteDuv = Duv(Light);
	return B;
}
}
