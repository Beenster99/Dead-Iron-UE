// See Snow.h.
#include "Weather/Snow.h"

#include "Weather/Precip.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace DeadIronSim
{
namespace
{
constexpr double TwoPi = 6.283185307179586;
double Clamp(double V, double A, double B) { return V < A ? A : V > B ? B : V; }
double Lerp(double A, double B, double T) { return A + (B - A) * T; }
// A hash of a spell (when it starts, its kind, a salt), 0..1: the same on every machine.
double SpellHash(const FSpell& S, uint32_t Salt)
{
	const int64_t Minutes = (int64_t)std::llround(S.From * 60.0);
	uint32_t H = (uint32_t)(Minutes & 0xffffffff) * 2654435761u ^ (uint32_t)((uint64_t)Minutes >> 32) * 40503u ^ ((uint32_t)S.Kind + 1u) * 2246822519u ^ Salt * 3266489917u;
	H ^= H >> 15;
	H *= 2246822519u;
	H ^= H >> 13;
	return (double)(H & 0xFFFFFFu) / 16777215.0;
}
// 0 high summer .. 1 the depth of winter.
double Winterness(int DayOfYear, const FSnowConfig& K)
{
	return 0.5 + 0.5 * std::cos(TwoPi * (DayOfYear - K.ColdestDay) / 365.0);
}
} // namespace

const FSnowConfig& SnowConfig()
{
	static const FSnowConfig K;
	return K;
}

double SpellChill(const FSpell& S, int DayOfYear)
{
	const double Wn = Winterness(DayOfYear, SnowConfig());
	double C = (SpellHash(S, 5) - 0.5) * 4.0;
	if (SpellHash(S, 6) < 0.12 + 0.28 * Wn) C -= 3.0 + 6.0 * SpellHash(S, 7);
	else if (S.Kind == EWeatherKind::Steady || S.Kind == EWeatherKind::Heavy) C += 1.0;
	return C;
}

double AirAt(const FWeatherState& W, const FEstateCalendar& C, double HeightM)
{
	const FSnowConfig& K = SnowConfig();
	// [L5] The real air (the place's records or the live feed) when there is one.
	if (W.AirSea > -100.0) return W.AirSea + W.Chill - K.Lapse * HeightM;
	FEstateClock Clock;
	Clock.Hours = W.Hours;
	const int Doy = Clock.DayOfYear(C);
	// (Kintyre's monthly means, with the cold snaps' share given back so a spell's chill averages out.)
	const double Mean = K.SeaMean - K.SeaSwing * std::cos(TwoPi * (Doy - K.ColdestDay) / 365.0) + 0.6 + 1.8 * Winterness(Doy, K);
	const FWeatherNow N = WeatherNow(&W);
	const double Range = Lerp(K.DayRangeClear, K.DayRangeDull, Clamp(N.Cloud, 0.0, 1.0));
	const double Day = Range * std::cos(TwoPi * (Clock.Clock(C) - 15.0) / 24.0);
	double Chill = 0.0;
	if (const FSpell* S = SpellAt(W, W.Hours))
	{
		Chill = SpellChill(*S, Doy);
		const size_t I = (size_t)(S - W.Spells.data());
		if (I + 1 < W.Spells.size() && N.Blend > 0.0) Chill = Lerp(Chill, SpellChill(W.Spells[I + 1], Doy), N.Blend);
	}
	return Mean + Day + Chill + W.Chill - K.Lapse * HeightM;
}

double SnowDepthAt(const FWeatherState& W, double HeightM)
{
	FGroundSnow G;
	std::memcpy(G.Depth, W.Snow, sizeof(G.Depth));
	return G.At(HeightM);
}

double SnowSeverity(EWeatherDifficulty D)
{
	return D == EWeatherDifficulty::Settled ? 0.6 : D == EWeatherDifficulty::Wet ? 1.35 : 1.0;
}

FGroundSnow GroundSnowOf(const FWeatherState& W)
{
	FGroundSnow G;
	std::memcpy(G.Depth, W.Snow, sizeof(G.Depth));
	G.Slush = W.Slush;
	G.Ice = W.Ice;
	G.Severity = SnowSeverity(W.Difficulty);
	std::memcpy(G.Frost, W.Frost, sizeof(G.Frost));
	return G;
}

void StepSnow(FWeatherState& W, const FEstateCalendar& C, double Dh)
{
	if (Dh <= 0.0) return;
	const FSnowConfig& K = SnowConfig();
	FEstateClock Clock;
	Clock.Hours = W.Hours;
	const TorqueWeather::State Sky = SkyWeather(W, Clock, C);
	const double Falling = std::max(0.0, Sky.Rain);   // mm/h of water, whatever it falls as
	double Sun = 0.0, SunB = 0.0;
	EstateSun(Clock, C, Sun, SunB);
	const double Daylight = Clamp(Sun / 20.0, 0.0, 1.0) * (1.0 - 0.7 * Clamp(Sky.Cloud, 0.0, 1.0));
	double Melted = 0.0, MeltedHigh = 0.0;
	double Air0 = 0.0, FreshCm0 = 0.0;
	for (int B = 0; B < FGroundSnow::Bands; ++B)
	{
		const double Air = AirAt(W, C, B * FGroundSnow::Step);
		const double Share = SnowShare(Air);
		const double FreshCm = Falling * Share * K.SnowPerMm * Dh;
		// It lies where it lands cold (a little melts as it lands in sleet).
		const double Lies = FreshCm * 0.01 * Clamp((1.5 - Air) / 1.0, 0.0, 1.0);
		double D = W.Snow[B] + Lies;
		double Melt = 0.0;
		if (Air > 0.0) Melt += (K.MeltPerDegree * Air + K.MeltPerRain * Falling * (1.0 - Share)) * Dh;
		if (Air > -2.0) Melt += K.MeltSun * Daylight * Dh;
		Melt = std::min(Melt, D);
		D -= Melt + D * K.Settle * Dh;
		W.Snow[B] = Clamp(D, 0.0, K.MostDepth);
		// Frost in the ground: in with the cold (slower under snow), out with warm air and rain.
		const double Insulate = 1.0 / (1.0 + W.Snow[B] / std::max(0.01, K.InsulateDepth));
		double Fr = W.Frost[B];
		if (Air < 0.0) Fr += K.FrostIn * -Air * Insulate * Dh;
		else Fr -= (K.FrostOut * Air + K.FrostRain * Falling * (1.0 - Share)) * Dh;
		W.Frost[B] = Clamp(Fr, 0.0, 1.0);
		if (B == 0)
		{
			Melted = Melt;
			Air0 = Air;
			FreshCm0 = FreshCm;
		}
		MeltedHigh += Melt / FGroundSnow::Bands;
	}
	// Thaw to slush, slush refreezing to ice (the yard's height: what the trucks mostly drive on).
	const bool bLying = W.Snow[0] > 0.002 || W.Snow[1] > 0.002;
	if (bLying && Air0 > 0.5) W.Slush = std::min(1.0, W.Slush + 0.5 * Dh);
	else if (Air0 < -0.5)
	{
		W.Ice = std::min(1.0, W.Ice + W.Slush * 0.8 * Dh);
		W.Slush = std::max(0.0, W.Slush - 0.8 * Dh);
	}
	if (Air0 > 1.0 || !bLying) W.Ice = std::max(0.0, W.Ice - (Air0 > 1.0 ? 0.3 : 0.05) * Dh);
	if (!bLying) W.Slush = std::max(0.0, W.Slush - 0.5 * Dh);
	W.Ice = std::max(0.0, W.Ice - FreshCm0 * 0.05);   // (fresh snow over it)
	// The meltwater: into the open ground at the yard's height, and off the hills into the burns.
	const double Water = Melted * K.WaterShare * 1000.0, HillWater = MeltedHigh * K.WaterShare * 1000.0;   // mm
	if (Water > 0.0)
	{
		W.Open = std::min(1.0, W.Open + Water * 0.01 * (1.0 - W.Open));
		W.Forest = std::min(1.0, W.Forest + Water * 0.006 * (1.0 - W.Forest));
	}
	if (HillWater > 0.0) W.Flood = std::min(1.0, W.Flood + HillWater * 0.004);
}

void ColdSky(TorqueWeather::State& Sky, const FWeatherState& W, const FEstateCalendar& C, double HeightM)
{
	const double Air = AirAt(W, C, HeightM);
	const double Total = std::max(0.0, Sky.Rain);
	const double Share = SnowShare(Air);
	Sky.Air = Air;
	Sky.Snow = Total * Share * SnowConfig().SnowPerMm;
	Sky.Rain = Total * (1.0 - Share);
	Sky.SnowDepth = SnowDepthAt(W, HeightM);
	Sky.FreezingLevel = std::max(0.0, HeightM + Air / SnowConfig().Lapse);
	if (Total > 0.05 && Share > 0.5)
	{
		const bool Showers = Sky.Code >= 80 && Sky.Code <= 82;
		Sky.Code = Showers ? (Sky.Snow > 1.5 ? 86 : 85) : (Sky.Snow > 2.5 ? 75 : Sky.Snow > 0.8 ? 73 : 71);
		// Falling snow closes the view in, a blizzard most.
		const double See = Lerp(4000.0, 400.0, Clamp(Sky.Snow / 4.0, 0.0, 1.0)) / (1.0 + std::max(0.0, Sky.Wind - 6.0) / 8.0);
		Sky.Visibility = std::min(Sky.Visibility, See);
	}
}

const std::vector<FSeason>& Seasons()
{
	static const std::vector<FSeason> All = {
		{"autumn", "Autumn", 0, 0},
		{"winter", "Winter", 12, 1},
		{"deepwinter", "Deep winter", 1, 10},
		{"spring", "Spring", 3, 20},
		{"summer", "Summer", 6, 21},
	};
	return All;
}
} // namespace DeadIronSim
