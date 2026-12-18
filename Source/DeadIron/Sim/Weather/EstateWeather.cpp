#include "EstateWeather.h"

#include "Torque/SkyModel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace DeadIronSim
{
namespace
{
constexpr int KindCount = (int)EWeatherKind::Count;
const char* const Keys[KindCount] = {"dry", "showers", "steady", "heavy", "fog"};
const char* const Labels[KindCount] = {"dry", "showers", "steady rain", "heavy rain", "fog"};
const char* const DifficultyKeys[(int)EWeatherDifficulty::Count] = {"settled", "changeable", "wet"};

double Clamp(double V, double Lo, double Hi) { return V < Lo ? Lo : (V > Hi ? Hi : V); }
const FWeatherKindDef& Def(EWeatherKind K) { return WeatherConfig().Kinds[(int)K]; }

// weather.ts deal: spells onto the end of the list until it reaches `Until` game hours. Never the same
// kind twice running (a spell's end is a change); the kind by the difficulty's weights.
void Deal(FWeatherState& W, double Until)
{
	const FWeatherConfig& C = WeatherConfig();
	while (W.Spells.empty() || W.Spells.back().To < Until)
	{
		const FSpell* Last = W.Spells.empty() ? nullptr : &W.Spells.back();
		const double* Weights = C.Weights[(int)W.Difficulty];
		EWeatherKind Kinds[KindCount];
		int N = 0;
		for (int K = 0; K < KindCount; ++K)
			if (!Last || (int)Last->Kind != K) Kinds[N++] = (EWeatherKind)K;
		double Sum = 0.0;
		for (int I = 0; I < N; ++I) Sum += Weights[(int)Kinds[I]];
		double R = Mulberry32(W.Rng);
		EWeatherKind Kind = Kinds[N - 1];
		for (int I = 0; I < N; ++I)
		{
			if ((R -= Weights[(int)Kinds[I]] / Sum) <= 0.0)
			{
				Kind = Kinds[I];
				break;
			}
		}
		const FWeatherKindDef& D = Def(Kind);
		R = Mulberry32(W.Rng);
		const double From = Last ? Last->To : W.Hours;
		W.Spells.push_back({Kind, From, From + D.HoursLo + (D.HoursHi - D.HoursLo) * R});
	}
}

// A small integer hash (for which heavy spells are storms, and their wind's turn): the same on every machine.
uint32_t Hash(uint32_t X)
{
	X ^= X >> 16;
	X *= 0x7feb352dU;
	X ^= X >> 15;
	X *= 0x846ca68bU;
	X ^= X >> 16;
	return X;
}
double HashOf(const FSpell& S, uint32_t Salt)
{
	// (the spell's start to the hundredth of a second of game time: what every machine has the same)
	const uint32_t At = (uint32_t)(long long)std::floor(S.From * 360000.0);
	return (Hash(At ^ (Salt * 0x9e3779b9U)) & 0xffffffU) / 16777216.0;
}
} // namespace

const char* WeatherKey(EWeatherKind K) { return (int)K < KindCount ? Keys[(int)K] : "dry"; }
const char* WeatherLabel(EWeatherKind K) { return (int)K < KindCount ? Labels[(int)K] : "dry"; }
const char* DifficultyKey(EWeatherDifficulty D) { return (int)D < (int)EWeatherDifficulty::Count ? DifficultyKeys[(int)D] : "changeable"; }

bool WeatherFromKey(const std::string& Key, EWeatherKind& Out)
{
	for (int K = 0; K < KindCount; ++K)
		if (Key == Keys[K]) { Out = (EWeatherKind)K; return true; }
	return false;
}

bool DifficultyFromKey(const std::string& Key, EWeatherDifficulty& Out)
{
	for (int D = 0; D < (int)EWeatherDifficulty::Count; ++D)
		if (Key == DifficultyKeys[D]) { Out = (EWeatherDifficulty)D; return true; }
	return false;
}

const FWeatherConfig& WeatherConfig()
{
	static const FWeatherConfig C;
	return C;
}

double Mulberry32(uint32_t& State)
{
	// Dead Iron's, bit for bit: JavaScript's int32 sums and Math.imul are uint32 arithmetic.
	const uint32_t T0 = State + 0x6d2b79f5U;
	uint32_t T = (T0 ^ (T0 >> 15)) * (1U | T0);
	T = (T + ((T ^ (T >> 7)) * (61U | T))) ^ T;
	State = T0;
	return (double)(T ^ (T >> 14)) / 4294967296.0;
}

FWeatherState NewWeather(uint32_t Seed, EWeatherDifficulty Difficulty, EWeatherKind First)
{
	const FWeatherConfig& C = WeatherConfig();
	FWeatherState W;
	W.Difficulty = Difficulty;
	W.Rng = (uint32_t)((uint64_t)Seed * 2654435761ULL);
	W.Open = W.Forest = C.Normal;
	// (A game opens in a dry spell, so the first trip out can be made before the rain: the forecast says when it comes.)
	const FWeatherKindDef& D = Def(First);
	const double R = Mulberry32(W.Rng);
	W.Spells.push_back({First, 0.0, D.HoursLo + (D.HoursHi - D.HoursLo) * R});
	Deal(W, C.Forecast + 1.0);
	return W;
}

double RainIn(EWeatherKind Kind, double H)
{
	const FWeatherKindDef& K = Def(Kind);
	if (K.Burst <= 0.0 || K.Period <= 0.0) return K.Rain;
	const double Phase = std::fmod(H / K.Period, 1.0);
	// (Soft edges: a shower comes on and goes off over a tenth of its period.)
	const double Edge = 0.1;
	const double On = Clamp(std::min(Phase, K.Burst - Phase) / Edge + 0.5, 0.0, 1.0);
	return K.Rain * On;
}

const FSpell* SpellAt(const FWeatherState& W, double H)
{
	for (const FSpell& S : W.Spells)
		if (H < S.To) return &S;
	return W.Spells.empty() ? nullptr : &W.Spells.back();
}

FWeatherNow WeatherNow(const FWeatherState* W)
{
	const FWeatherConfig& C = WeatherConfig();
	FWeatherNow N;
	N.Open = N.Forest = C.Normal;
	if (!W || W->Spells.empty()) return N;
	const FSpell* S = SpellAt(*W, W->Hours);
	const size_t Index = (size_t)(S - W->Spells.data());
	const FSpell* After = Index + 1 < W->Spells.size() ? &W->Spells[Index + 1] : nullptr;
	// Blended into the next over its last half hour (so the sky greys before the rain).
	const double Blend = After ? Clamp(1.0 - (S->To - W->Hours) / 0.5, 0.0, 1.0) : 0.0;
	const FWeatherKindDef& A = Def(S->Kind);
	const FWeatherKindDef& B = After ? Def(After->Kind) : A;
	auto Mix = [Blend](double X, double Y) { return X + (Y - X) * Blend; };
	N.Kind = S->Kind;
	N.Rain = Mix(RainIn(S->Kind, W->Hours), After ? RainIn(After->Kind, W->Hours) : 0.0);
	N.Cloud = Mix(A.Cloud, B.Cloud);
	N.Fog = Mix(A.Fog, B.Fog);
	N.Open = W->Open;
	N.Forest = W->Forest;
	N.Flood = W->Flood;
	N.Next = After ? After->Kind : S->Kind;
	N.Blend = Blend;
	return N;
}

void StepWeather(FWeatherState& W, double Dh)
{
	if (!(Dh > 0.0)) return;
	const FWeatherConfig& C = WeatherConfig();
	const FWeatherNow Now = WeatherNow(&W);
	const double Drying = 1.0 - Now.Cloud / 2.0;
	W.Open += (Now.Rain * C.Soak * (1.0 - W.Open) - C.DryOpen * Drying * (W.Open - C.Driest)) * Dh;
	W.Forest += (Now.Rain * C.Soak * C.Catch * (1.0 - W.Forest) - C.DryForest * Drying * (W.Forest - C.Driest)) * Dh;
	W.Open = Clamp(W.Open, C.Driest, 1.0);
	W.Forest = Clamp(W.Forest, C.Driest, 1.0);
	// The spate: climbs with hard rain (the burns gather the whole hill's), falls back by a share of itself.
	W.Flood = Clamp(W.Flood + (Now.Rain * Now.Rain * C.FloodFill * (1.0 - W.Flood) - C.FloodFall * W.Flood) * Dh, 0.0, 1.0);
	W.Hours += Dh;
	while (W.Spells.size() > 1 && W.Spells.front().To <= W.Hours) W.Spells.erase(W.Spells.begin());
	Deal(W, W.Hours + C.Forecast + 1.0);
}

double WetSoftness(double S0, double Wet, int Surface)
{
	// CONFIG.weather.soften { rise 0.85, softFirst 0.6, firm 0.9, surface [1, 0.5, 0, 1] }.
	static const double Take[4] = {1.0, 0.5, 0.0, 1.0};
	const double Rise = 0.85, SoftFirst = 0.6, Firm = 0.9;
	const double Normal = WeatherConfig().Normal;
	const double T = (Surface >= 0 && Surface < 4) ? Take[Surface] : 1.0;
	const double E = Wet - Normal;
	if (E >= 0.0) return S0 + (1.0 - S0) * Rise * (E / (1.0 - Normal)) * T * (1.0 - SoftFirst + SoftFirst * S0);
	return S0 * std::max(0.0, 1.0 + Firm * E * T);
}

std::vector<FForecastLine> Forecast(const FWeatherState& W, double Clock)
{
	std::vector<FForecastLine> Out;
	const double Ahead = WeatherConfig().Forecast;
	int I = 0;
	for (const FSpell& S : W.Spells)
	{
		if (!(S.From < W.Hours + Ahead)) continue;
		FForecastLine L;
		L.Kind = S.Kind;
		L.At = std::fmod(std::fmod(Clock + std::max(0.0, S.From - W.Hours), 24.0) + 24.0, 24.0);
		L.Hours = S.To - std::max(S.From, W.Hours);
		L.bNow = I == 0;
		Out.push_back(L);
		++I;
	}
	return Out;
}

std::string GroundWords(double Wet)
{
	const double N = WeatherConfig().Normal;
	return Wet < N - 0.15 ? "dry and firm" : Wet < N + 0.1 ? "as usual" : Wet < N + 0.3 ? "wet" : Wet < N + 0.5 ? "very wet" : "waterlogged";
}

std::string FloodWords(double Flood)
{
	return Flood < 0.1 ? "normal" : Flood < 0.35 ? "up a little" : Flood < 0.65 ? "high" : "in spate";
}

FForecastCard ForecastCard(const FWeatherState& W, double Clock)
{
	FForecastCard Card;
	auto Hhmm = [](double H) {
		char B[16];
		std::snprintf(B, sizeof(B), "%02d:%02d", (int)std::floor(H), (int)std::floor(std::fmod(H, 1.0) * 60.0));
		return std::string(B);
	};
	const std::vector<FForecastLine> F = Forecast(W, Clock);
	for (const FForecastLine& S : F)
	{
		if (Card.Lines.size() >= 7) break;
		std::string Text = S.bNow ? std::string("Now: ") + WeatherLabel(S.Kind) : Hhmm(S.At) + "  " + WeatherLabel(S.Kind);
		std::string Note;
		if (S.bNow) Note = "Ground " + GroundWords(W.Open) + "; in the woods " + GroundWords(W.Forest) + "; burns " + FloodWords(W.Flood);
		else
		{
			// (JavaScript's Math.round: halves up)
			const long Hr = (long)std::floor(S.Hours + 0.5);
			Note = "for about " + std::to_string(std::max(1L, Hr)) + " hour" + (Hr > 1 ? "s" : "");
		}
		Card.Lines.push_back({Text, Note});
	}
	const FForecastLine* Wet = nullptr;
	for (const FForecastLine& S : F)
		if (!S.bNow && Def(S.Kind).Rain > 0.0) { Wet = &S; break; }
	const bool bNowRain = Def(F.empty() ? EWeatherKind::Dry : F[0].Kind).Rain > 0.0;
	std::string Summary = F.empty() ? std::string() : std::string("Now ") + WeatherLabel(F[0].Kind);
	if (Wet && !bNowRain) Summary += std::string("; ") + WeatherLabel(Wet->Kind) + " from " + Hhmm(Wet->At);
	Card.Summary = Summary + ". Ground " + GroundWords(W.Open) + ".";
	return Card;
}

double WetLookOf(double Wet)
{
	// Driest (0.08) looks bone dry, the map's normal 0.35 a little damp (Scotland), 0.85 and up soaked.
	return Clamp((Wet - WeatherConfig().Driest) / (0.85 - WeatherConfig().Driest), 0.0, 1.0);
}

double PuddlesOf(double Wet)
{
	return Clamp((Wet - 0.5) / 0.4, 0.0, 1.0);
}

// --- The clock and the sky ---------------------------------------------------------------------------

const FEstateCalendar& EstateCalendar()
{
	static const FEstateCalendar C;
	return C;
}

namespace
{
bool Leap(int Y) { return (Y % 4 == 0 && Y % 100 != 0) || Y % 400 == 0; }
int DaysIn(int Y) { return Leap(Y) ? 366 : 365; }
// Day of the week, 0 Sunday, for a day of a year (Zeller-free: from 1970-01-01, a Thursday).
int WeekDay(int Year, int DayOfYear)
{
	const long long Days = (long long)std::floor(UnixOfDay(Year, DayOfYear) / 86400.0 + 0.5);
	return (int)(((Days + 4) % 7 + 7) % 7);
}
// The last Sunday of a month (1-based month), as a day of the year.
int LastSunday(int Year, int Month)
{
	static const int Cum[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
	const int Lengths[12] = {31, Leap(Year) ? 29 : 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
	int Day = Cum[Month - 1] + (Month > 2 && Leap(Year) ? 1 : 0) + Lengths[Month - 1];
	while (WeekDay(Year, Day) != 0) --Day;
	return Day;
}
// The local day and hour, and the year, for game hours since the start.
void LocalAt(double Hours, const FEstateCalendar& C, int& Year, int& Day, double& Hour)
{
	const double Local = C.StartHour + Hours;
	const long long Days = (long long)std::floor(Local / 24.0);
	Hour = Local - 24.0 * (double)Days;
	Year = C.StartYear;
	long long D = C.StartDay + Days;
	while (D > DaysIn(Year)) { D -= DaysIn(Year); ++Year; }
	while (D < 1) { --Year; D += DaysIn(Year); }
	Day = (int)D;
}
} // namespace

double UnixOfDay(int Year, int DayOfYear)
{
	long long Days = 0;
	for (int Y = 1970; Y < Year; ++Y) Days += DaysIn(Y);
	for (int Y = Year; Y < 1970; ++Y) Days -= DaysIn(Y);
	return (double)(Days + DayOfYear - 1) * 86400.0;
}

bool BritishSummerTime(int Year, int DayOfYear)
{
	return DayOfYear >= LastSunday(Year, 3) && DayOfYear < LastSunday(Year, 10);
}

double FEstateClock::Clock(const FEstateCalendar& C) const
{
	int Y = 0, D = 0;
	double H = 0.0;
	LocalAt(Hours, C, Y, D, H);
	return H;
}

int FEstateClock::DayOfYear(const FEstateCalendar& C) const
{
	int Y = 0, D = 0;
	double H = 0.0;
	LocalAt(Hours, C, Y, D, H);
	return D;
}

int FEstateClock::Year(const FEstateCalendar& C) const
{
	int Y = 0, D = 0;
	double H = 0.0;
	LocalAt(Hours, C, Y, D, H);
	return Y;
}

double FEstateClock::Unix(const FEstateCalendar& C) const
{
	int Y = 0, D = 0;
	double H = 0.0;
	LocalAt(Hours, C, Y, D, H);
	const double Utc = H - (BritishSummerTime(Y, D) ? 1.0 : 0.0);
	return UnixOfDay(Y, D) + Utc * 3600.0;
}

double FEstateClock::SolarHours(const FEstateCalendar& C) const
{
	int Y = 0, D = 0;
	double H = 0.0;
	LocalAt(Hours, C, Y, D, H);
	const double Utc = H - (BritishSummerTime(Y, D) ? 1.0 : 0.0);
	const double Solar = Utc + C.Lon / 15.0 + TorqueWeather::EquationOfTime(D) / 60.0;
	return std::fmod(std::fmod(Solar, 24.0) + 24.0, 24.0);
}

void EstateSun(const FEstateClock& Clock, const FEstateCalendar& C, double& Elevation, double& Bearing)
{
	TorqueSky::SunAt(C.Lat, Clock.DayOfYear(C), Clock.SolarHours(C), Elevation, Bearing);
}

bool IsThunderSpell(const FSpell& S)
{
	return S.Kind == EWeatherKind::Heavy && HashOf(S, 1) < 0.35;
}

TorqueWeather::State SpellSky(const FSpell& S, double H, double Night)
{
	// Each kind's sky over the west coast of Kintyre (Docs/Weather.md). Cloud covers by layer, rain at
	// the spell's heaviest in mm an hour (a shower's bursts and Dead Iron's 0..1 scale it), the wind
	// (south westerly, turned a little spell by spell), visibility, humidity, how unstable the air is.
	TorqueWeather::State W;
	const FWeatherKindDef& D = Def(S.Kind);
	const double RainShare = D.Rain > 0.0 ? RainIn(S.Kind, H) / D.Rain : 0.0;
	W.WindFrom = std::fmod(225.0 + (HashOf(S, 2) - 0.5) * 90.0 + 360.0, 360.0);
	W.Air = 14.0 - 4.0 * Night;
	W.DirectSun = W.DiffuseSun = -1.0;
	switch (S.Kind)
	{
	case EWeatherKind::Dry:
		W.LowCloud = 0.15; W.MidCloud = 0.05; W.HighCloud = 0.25; W.Rain = 0.0;
		W.Wind = 5.0; W.Gust = 9.0; W.Visibility = 40000.0; W.Humidity = 72.0; W.Cape = 250.0;
		W.CloudBase = 900.0; W.Code = 2;
		break;
	case EWeatherKind::Showers:
		W.LowCloud = 0.5; W.MidCloud = 0.15; W.HighCloud = 0.2; W.Rain = 3.0 * RainShare;
		W.Wind = 8.0; W.Gust = 15.0; W.Visibility = 25000.0 - 17000.0 * RainShare; W.Humidity = 82.0; W.Cape = 450.0;
		W.CloudBase = 700.0; W.Code = RainShare > 0.05 ? 81 : 3;
		break;
	case EWeatherKind::Steady:
		W.LowCloud = 0.9; W.MidCloud = 0.85; W.HighCloud = 0.5; W.Rain = 1.5;
		W.Wind = 9.0; W.Gust = 15.0; W.Visibility = 8000.0; W.Humidity = 93.0; W.Cape = 0.0;
		W.CloudBase = 450.0; W.Code = 63;
		break;
	case EWeatherKind::Heavy:
		W.LowCloud = 1.0; W.MidCloud = 1.0; W.HighCloud = 0.6; W.Rain = 6.0;
		W.Wind = 12.0; W.Gust = 22.0; W.Visibility = 4000.0; W.Humidity = 97.0; W.Cape = 0.0;
		W.CloudBase = 300.0; W.Code = 65;
		if (IsThunderSpell(S))
		{
			// A thunderstorm: unstable air (towering cloud, an anvil), lightning (the thunder code).
			W.Cape = 1400.0; W.Code = 95; W.Rain = 9.0; W.Gust = 26.0; W.LowCloud = 0.95;
		}
		break;
	case EWeatherKind::Fog:
		// Hill fog in from the sea: a low grey deck down on the tops, visibility a few hundred metres.
		W.LowCloud = 0.75; W.MidCloud = 0.3; W.HighCloud = 0.0; W.Rain = 0.0;
		W.Wind = 2.0; W.Gust = 4.0; W.Visibility = 300.0; W.Humidity = 99.0; W.Cape = 0.0;
		W.CloudBase = 120.0; W.Code = 45;
		break;
	default:
		break;
	}
	W.Cloud = std::max(W.LowCloud, W.MidCloud);
	return W;
}

FLeafSeason LeafSeason(int DayOfYear)
{
	const double D = (double)DayOfYear;
	auto Ease = [](double X, double From, double To) {
		const double T = Clamp((X - From) / (To - From), 0.0, 1.0);
		return T * T * (3.0 - 2.0 * T);
	};
	FLeafSeason S;
	// Leaves out from about 20 April (day 110) to 5 May; bare again from late October (295) to mid November (320).
	const double Out = Ease(D, 105.0, 125.0);
	S.Drop = D < 200.0 ? 1.0 - Out : Ease(D, 295.0, 322.0);
	// Fresh green as they come out, gone by late June.
	S.Fresh = D < 200.0 ? Ease(D, 108.0, 125.0) * (1.0 - Ease(D, 150.0, 178.0)) : 0.0;
	// The turn: from mid September (258) to full colour late October (300), held while they fall.
	S.Turn = D < 200.0 ? (1.0 - Out) : Ease(D, 258.0, 300.0);
	return S;
}

FRegime SpellRegime(const FWeatherState& W, double H)
{
	auto One = [H](const FSpell& S) {
		FRegime R;
		R.S = SpellSky(S, H, 0.0);
		switch (S.Kind)
		{
		case EWeatherKind::Showers:
		{
			// The bursts' mean (the field's showers come and go by themselves).
			const FWeatherKindDef& D = Def(S.Kind);
			const double Mean = D.Period > 0.0 ? Clamp(D.Burst / D.Period, 0.0, 1.0) : 1.0;
			R.S.Rain = 3.0 * Mean;
			R.S.Code = 81;
			R.S.Visibility = 45000.0;   // (showery polar air is clear between the showers: they are seen from far off)
			R.Showery = 1.0;
			break;
		}
		case EWeatherKind::Heavy:
			R.Showery = IsThunderSpell(S) ? 0.5 : 0.0;
			break;
		default:
			R.Showery = 0.0;
			break;
		}
		return R;
	};
	if (W.Spells.empty())
	{
		FSpell Dry;
		return One(Dry);
	}
	const FSpell* S = SpellAt(W, H);
	const size_t Index = (size_t)(S - W.Spells.data());
	const FRegime A = One(*S);
	if (Index + 1 >= W.Spells.size()) return A;
	const double Blend = Clamp(1.0 - (S->To - H) / 0.5, 0.0, 1.0);
	if (Blend <= 0.0) return A;
	const FRegime B = One(W.Spells[Index + 1]);
	FRegime Out;
	Out.S = TorqueWeather::Blend(A.S, B.S, Blend);
	Out.Showery = A.Showery + (B.Showery - A.Showery) * Blend;
	return Out;
}

TorqueWeather::State SkyWeather(const FWeatherState& W, const FEstateClock& Clock, const FEstateCalendar& C)
{
	double SunE = 0.0, SunB = 0.0;
	EstateSun(Clock, C, SunE, SunB);
	const double Night = Clamp((2.0 - SunE) / 10.0, 0.0, 1.0);
	TorqueWeather::State Out;
	if (W.Spells.empty())
	{
		FSpell Dry;
		Out = SpellSky(Dry, W.Hours, Night);
	}
	else
	{
		const FWeatherNow Now = WeatherNow(&W);
		const FSpell* S = SpellAt(W, W.Hours);
		const size_t Index = (size_t)(S - W.Spells.data());
		Out = SpellSky(*S, W.Hours, Night);
		if (Index + 1 < W.Spells.size() && Now.Blend > 0.0)
			Out = TorqueWeather::Blend(Out, SpellSky(W.Spells[Index + 1], W.Hours, Night), Now.Blend);
	}
	// The ground as the weather has left it (the sky model reads the road's wetness for the wet look).
	Out.RoadWet = WetLookOf(W.Open);
	Out.Puddles = PuddlesOf(W.Open);
	Out.Snow = 0.0;
	Out.SnowDepth = 0.0;
	return Out;
}
} // namespace DeadIronSim
