#include "WeatherField.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
namespace
{
constexpr double Pi = 3.14159265358979323846;
constexpr double DegToRad = Pi / 180.0;

double Clamp(double V, double Lo, double Hi) { return V < Lo ? Lo : (V > Hi ? Hi : V); }
double Clamp01(double V) { return Clamp(V, 0.0, 1.0); }
double Lerp(double A, double B, double T) { return A + (B - A) * T; }
double Smooth(double E0, double E1, double X)
{
	const double T = Clamp01((X - E0) / std::max(E1 - E0, 1e-9));
	return T * T * (3.0 - 2.0 * T);
}

uint32_t Mix(uint32_t X)
{
	X ^= X >> 16;
	X *= 0x7feb352dU;
	X ^= X >> 15;
	X *= 0x846ca68bU;
	X ^= X >> 16;
	return X;
}
uint32_t Hash3(uint32_t A, uint32_t B, uint32_t C) { return Mix(A ^ Mix(B + 0x9e3779b9U * Mix(C + 0x85ebca6bU))); }
double Unit(uint32_t H) { return (H & 0xffffffU) / double(0x1000000); }

// Smooth value noise 0..1 over the plane (two octaves), from the seed.
double ValueNoise(uint32_t Seed, double X, double Y)
{
	auto Corner = [Seed](int64_t Ix, int64_t Iy) { return Unit(Hash3(Seed, (uint32_t)(Ix & 0xffffffff), (uint32_t)(Iy & 0xffffffff))); };
	auto One = [&Corner](double Px, double Py) {
		const double Fx = std::floor(Px), Fy = std::floor(Py);
		const int64_t Ix = (int64_t)Fx, Iy = (int64_t)Fy;
		double Tx = Px - Fx, Ty = Py - Fy;
		Tx = Tx * Tx * (3.0 - 2.0 * Tx);
		Ty = Ty * Ty * (3.0 - 2.0 * Ty);
		const double A = Lerp(Corner(Ix, Iy), Corner(Ix + 1, Iy), Tx);
		const double B = Lerp(Corner(Ix, Iy + 1), Corner(Ix + 1, Iy + 1), Tx);
		return Lerp(A, B, Ty);
	};
	return (One(X, Y) * 2.0 + One(X * 2.13 + 17.3, Y * 2.13 - 5.1)) / 3.0;
}

// The wind that carries the low cloud (850 hPa when known, else the surface wind a little stronger),
// metres a second toward east and north.
void CarryOf(const TorqueWeather::State& S, double& VE, double& VN)
{
	const bool bAloft = S.Wind850 > 0.0;
	const double Speed = bAloft ? S.Wind850 : S.Wind * 1.6;
	const double To = ((bAloft ? S.Wind850From : S.WindFrom) + 180.0) * DegToRad;
	VE = std::sin(To) * Speed;
	VN = std::cos(To) * Speed;
}

double PeakRainOf(const FFieldLooks& L, double Cape) { return Lerp(L.CellRainLo, L.CellRainHi, Clamp01(Cape / 1500.0)); }

// A shower's rain over its core, averaged over the core and its life (the core's soft edge and its
// growing and dying): how much rain one shower lays on its area.
constexpr double CoreMean = 0.45;

double StratiformRain(const FRegime& R) { return std::max(R.S.Rain, 0.0) * (1.0 - Clamp01(R.Showery)); }
double ShowerRain(const FRegime& R) { return std::max(R.S.Rain, 0.0) * Clamp01(R.Showery); }
} // namespace

double ShowerinessOf(const TorqueWeather::State& S)
{
	// Unstable air makes showers; so does rain under broken low cloud (a front's rain falls from a closed deck).
	const double ByCape = Clamp01((S.Cape - 150.0) / 650.0);
	const double ByCover = S.Rain > 0.05 ? Clamp01((0.92 - S.LowCloud) / 0.3) : 0.0;
	return std::max(ByCape, ByCover);
}

double FWeatherField::LocalHour(const FRegime& Now, double East, double North, double H) const
{
	// Weather comes from upwind: a place that far toward where the wind blows from sees later weather.
	const double From = (Now.S.Wind850 > 0.0 ? Now.S.Wind850From : Now.S.WindFrom) * DegToRad;
	const double Upwind = East * std::sin(From) + North * std::cos(From);
	return H + Upwind / std::max(L.FrontKmPerHour * 1000.0, 1.0);
}

std::vector<FShowerCell> FWeatherField::Cells(const FRegimeAt& Regime, double H) const
{
	std::vector<FShowerCell> Out;
	if (!Regime) return Out;
	const double Now = SkySeconds(H);
	const double Slot = std::max(L.CellSlotS, 1.0);
	const int64_t First = (int64_t)std::floor((Now - L.CellLifeHiS) / Slot);
	const int64_t Last = (int64_t)std::floor(Now / Slot);
	const double Half = L.CellDomainM * 0.5;
	const double RMean = 0.5 * (L.CellRadiusLoM + L.CellRadiusHiM) * L.CellCoreShare * L.CellRainShare;
	const double CoreArea = Pi * RMean * RMean;
	const double LifeMean = 0.5 * (L.CellLifeLoS + L.CellLifeHiS);
	const double DomainArea = L.CellDomainM * L.CellDomainM;
	for (int64_t S = First; S <= Last; ++S)
	{
		const uint32_t Slot32 = (uint32_t)(S & 0xffffffff);
		for (int K = 0; K < L.CellsPerSlot; ++K)
		{
			const uint32_t Hk = Hash3(Seed, Slot32, (uint32_t)K);
			const double Born = (double(S) + Unit(Mix(Hk + 1u))) * Slot;
			if (Born > Now) continue;
			const double Life = Lerp(L.CellLifeLoS, L.CellLifeHiS, Unit(Mix(Hk + 2u)));
			const double Age = (Now - Born) / Life;
			if (Age >= 1.0) continue;
			const double E0 = (Unit(Mix(Hk + 3u)) * 2.0 - 1.0) * Half;
			const double N0 = (Unit(Mix(Hk + 4u)) * 2.0 - 1.0) * Half;
			// The weather where and when it was born decides whether it was born at all.
			const double BornH = Born / 75.0;
			const FRegime There = Regime(LocalHour(Regime(BornH), E0, N0, BornH));
			const double Showers = ShowerRain(There);
			if (Showers < L.RainFloor) continue;
			const double Peak = PeakRainOf(L, There.S.Cape);
			const double RainingShare = std::min(L.ShowerAreaMost, Showers / (Peak * CoreMean));
			const double Alive = RainingShare * DomainArea / CoreArea;
			const double BornPerSlot = Alive * Slot / LifeMean;
			const double Chance = BornPerSlot / std::max(1, L.CellsPerSlot);
			if (Unit(Mix(Hk + 5u)) >= Chance) continue;
			// Carried on the wind it was born in.
			double VE = 0.0, VN = 0.0;
			CarryOf(There.S, VE, VN);
			FShowerCell C;
			C.East = E0 + VE * (Now - Born);
			C.North = N0 + VN * (Now - Born);
			// Its life: it builds (cloud first), rains, and dies away; and it dies early if the weather it
			// drifts into has no showers left in it (a front's clearance, the evening's calm).
			double Strength = Smooth(0.0, 0.25, Age) * (1.0 - Smooth(0.7, 1.0, Age));
			const FRegime Here = Regime(LocalHour(Regime(H), C.East, C.North, H));
			Strength *= Clamp01(ShowerRain(Here) / std::max(Showers * 0.5, 1e-6));
			if (Strength <= 0.01) continue;
			C.Strength = Strength;
			C.RadiusM = Lerp(L.CellRadiusLoM, L.CellRadiusHiM, Unit(Mix(Hk + 6u))) * (0.5 + 0.5 * Strength);
			C.Cape = std::max(There.S.Cape, Here.S.Cape);
			C.Rain = Peak * Lerp(0.7, 1.2, Unit(Mix(Hk + 7u))) * Clamp01((Strength - 0.3) / 0.7);
			C.bStorm = C.Cape >= L.StormCape;
			Out.push_back(C);
		}
	}
	return Out;
}

TorqueWeather::State FWeatherField::At(const FRegimeAt& Regime, double East, double North, double H, const std::vector<FShowerCell>& CellsNow) const
{
	if (!Regime) return TorqueWeather::State();
	const FRegime Now = Regime(H);
	const double Hx = LocalHour(Now, East, North, H);
	const FRegime R = Hx == H ? Now : Regime(Hx);
	TorqueWeather::State S = R.S;
	const double Showery = Clamp01(R.Showery);

	// Steady rain, in bands carried on the wind.
	double VE = 0.0, VN = 0.0;
	CarryOf(S, VE, VN);
	const double T = SkySeconds(H);
	const double Patch = ValueNoise(Seed ^ 0xa5a5a5a5U, (East - VE * T) / std::max(L.PatchSizeM, 1.0), (North - VN * T) / std::max(L.PatchSizeM, 1.0));
	double Steady = StratiformRain(R) * std::max(0.0, 1.0 + L.StratiformPatch * (Patch - 0.5) * 2.0);
	if (Steady < L.RainFloor) Steady = 0.0;

	// Between showers the low cloud is the fair-weather kind, broken (sunny spells): the showers are the
	// cloud's thick parts.
	double Low = Clamp01(S.LowCloud);
	if (Showery > 0.0) Low = std::min(Low * (1.0 - 0.35 * Showery), Lerp(Low, 0.8, Showery));
	double Mid = Clamp01(S.MidCloud), High = Clamp01(S.HighCloud);

	// Showers.
	double CellRain = 0.0, Cape = S.Cape;
	bool bStorm = false;
	for (const FShowerCell& C : CellsNow)
	{
		const double DE = East - C.East, DN = North - C.North;
		const double D2 = DE * DE + DN * DN;
		if (D2 >= C.RadiusM * C.RadiusM) continue;
		const double D = std::sqrt(D2) / std::max(C.RadiusM, 1.0);
		// The cloud: closed out to its core's edge, thinning to its rim.
		const double Cover = 1.0 - Smooth(L.CellCoreShare, 1.0, D);
		Low = std::max(Low, Cover * Lerp(0.85, 1.0, C.Strength));
		// The heaped cloud's own air across its whole cloud (the drawn tower is as wide as its cloud).
		Cape = std::max(Cape, std::max(C.Cape, L.CellCapeLeast) * Cover);
		if (D < L.CellCoreShare)
		{
			Low = std::max(Low, L.ClosedCover);
			// The rain falls from the middle of the closed core, so the cloud overhead stays closed a good
			// way round where it rains (a shower's edge seen from under it is cloud, not blue sky).
			const double Core = 1.0 - Smooth(L.CellCoreShare * L.CellRainShare * 0.5, L.CellCoreShare * L.CellRainShare, D);
			CellRain += C.Rain * Core;
			bStorm |= C.bStorm && Core > 0.3;
		}
	}
	if (CellRain < L.RainFloor) CellRain = 0.0;

	// Cloud ahead of a front: the high wisps first, then the grey veil, before the rain arrives.
	if (StratiformRain(R) < L.RainFloor)
	{
		for (int K = 1; K <= 8; ++K)
		{
			const double Ahead = K * 0.5;
			if (Ahead > std::max(L.HighLeadH, L.MidLeadH)) break;
			if (StratiformRain(Regime(Hx + Ahead)) < L.RainFloor) continue;
			if (Ahead <= L.HighLeadH) High = std::max(High, L.HighLead * (1.0 - Ahead / (L.HighLeadH + 0.5)));
			if (Ahead <= L.MidLeadH) Mid = std::max(Mid, L.MidLead * (1.0 - Ahead / (L.MidLeadH + 0.5)));
			break;
		}
	}

	S.Rain = Steady + CellRain;
	if (StratiformRain(R) >= L.RainFloor)
	{
		// Frontal rain falls from a deep grey deck, and the deck is whole between its bands of rain too
		// (nimbostratus has no holes: Si-Beast 18 Dec saw 8-14% broken sky over steady rain).
		Low = std::max(Low, L.ClosedCover);
		Mid = std::max(Mid, 0.8);
	}
	// THE RULE: rain only under closed cloud.
	if (S.Rain > 0.0) Low = std::max(Low, L.ClosedCover);
	S.LowCloud = Low;
	S.MidCloud = Mid;
	S.HighCloud = High;
	S.Cloud = std::max(Low, Mid);
	S.Cape = Cape;
	// The words and the air for what falls here (the snow line, the cold, is ColdSky's afterwards).
	if (S.Rain > 0.0)
	{
		if (bStorm) S.Code = 95;
		else if (CellRain > Steady) S.Code = CellRain > 8.0 ? 82 : CellRain > 2.0 ? 81 : 80;
		else S.Code = S.Rain > 4.0 ? 65 : S.Rain > 1.0 ? 63 : 61;
		S.Visibility = std::min(S.Visibility, 30000.0 / (1.0 + S.Rain));
		S.Humidity = std::max(S.Humidity, 90.0);
	}
	else if (S.Code >= 50 && S.Code != 45 && S.Code != 48)
	{
		// The region's rain isn't here (between showers, ahead of the front).
		S.Code = Low > 0.85 ? 3 : Low > 0.3 ? 2 : 1;
		S.Visibility = std::max(S.Visibility, 20000.0);
	}
	return S;
}

double FWeatherField::MeanRain(const FRegimeAt& Regime, double H, double SideM, int Samples) const
{
	if (!Regime || Samples < 1) return 0.0;
	const std::vector<FShowerCell> CellsNow = Cells(Regime, H);
	double Sum = 0.0;
	for (int Row = 0; Row < Samples; ++Row)
		for (int Col = 0; Col < Samples; ++Col)
		{
			const double E = ((Col + 0.5) / Samples - 0.5) * SideM;
			const double N = ((Row + 0.5) / Samples - 0.5) * SideM;
			Sum += At(Regime, E, N, H, CellsNow).Rain;
		}
	return Sum / double(Samples * Samples);
}

TorqueWeather::Grid FWeatherField::Paint(const FRegimeAt& Regime, double H, double CentreE, double CentreN, int N, double StepM,
	double MiddleLat, double MiddleLon, const std::vector<FShowerCell>& CellsNow) const
{
	TorqueWeather::Grid G;
	if (!Regime || N < 2) return G;
	G.N = N;
	G.StepM = StepM;
	TorqueWeather::Offset(MiddleLat, MiddleLon, CentreE, CentreN, G.Lat, G.Lon);
	G.Points.resize((size_t)N * N);
	G.Elevation.assign((size_t)N * N, 0.0);
	const double Half = (N - 1) * 0.5;
	for (int Row = 0; Row < N; ++Row)
		for (int Col = 0; Col < N; ++Col)
		{
			const double E = CentreE + (Col - Half) * StepM;
			const double Nm = CentreN + (Half - Row) * StepM;
			G.Points[(size_t)Row * N + Col] = At(Regime, E, Nm, H, CellsNow);
		}
	return G;
}
} // namespace DeadIronSim
