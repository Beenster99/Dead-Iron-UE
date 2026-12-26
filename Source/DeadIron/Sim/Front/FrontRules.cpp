#include "Front/FrontRules.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace DeadIronFront
{
using namespace DeadIronSim;

const std::vector<int>& DayLengths()
{
	// Torque Shed's day lengths (Daylight.DAY_LENGTHS), with Dead Iron's own 30 and a few between.
	static const std::vector<int> L = {10, 20, 30, 45, 60, 90, 120, 240, 480, 1440};
	return L;
}

double TimeScaleFor(int DayMinutes)
{
	return DayMinutes > 0 ? double(DeadIronDayMinutes) / double(DayMinutes) : 1.0;
}

int DayMinutesFor(double TimeScale)
{
	const std::vector<int>& L = DayLengths();
	int Best = DeadIronDayMinutes;
	double BestErr = 1e30;
	for (int M : L)
	{
		const double Err = std::fabs(std::log(TimeScaleFor(M)) - std::log(std::max(TimeScale, 1e-6)));
		if (Err < BestErr)
		{
			BestErr = Err;
			Best = M;
		}
	}
	return Best;
}

bool IsLeap(int Y)
{
	return (Y % 4 == 0 && Y % 100 != 0) || Y % 400 == 0;
}

int DaysInMonth(int Year, int Month)
{
	static const int L[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
	Month = std::clamp(Month, 1, 12);
	return L[Month - 1] + (Month == 2 && IsLeap(Year) ? 1 : 0);
}

int DayOfYear(int Year, int Month, int Day)
{
	Month = std::clamp(Month, 1, 12);
	int D = 0;
	for (int M = 1; M < Month; ++M) D += DaysInMonth(Year, M);
	return D + std::clamp(Day, 1, DaysInMonth(Year, Month));
}

void DateOf(int Year, int Doy, int& Month, int& Day)
{
	const int Total = IsLeap(Year) ? 366 : 365;
	Doy = std::clamp(Doy, 1, Total);
	Month = 1;
	while (Month < 12 && Doy > DaysInMonth(Year, Month))
	{
		Doy -= DaysInMonth(Year, Month);
		++Month;
	}
	Day = Doy;
}

double HoursAt(const FEstateCalendar& C, int Year, int Doy, double LocalHour)
{
	// As the weather's own clock counts (FEstateClock: whole days of 24 hours from the start's local
	// hour; summer time only moves the sun's UTC, not the clock's hours).
	const double Days = std::floor((UnixOfDay(Year, Doy) - UnixOfDay(C.StartYear, C.StartDay)) / 86400.0 + 0.5);
	return Days * 24.0 + LocalHour - C.StartHour;
}

std::string DateText(int Year, int Doy)
{
	static const char* Months[12] = {"January", "February", "March", "April", "May", "June", "July", "August", "September",
		"October", "November", "December"};
	int M = 1, D = 1;
	DateOf(Year, Doy, M, D);
	char Buf[64];
	std::snprintf(Buf, sizeof(Buf), "%d %s %d", D, Months[M - 1], Year);
	return Buf;
}

std::string ClockText(double Hour)
{
	Hour = std::fmod(std::fmod(Hour, 24.0) + 24.0, 24.0);
	int Minutes = (int)std::floor(Hour * 60.0 + 0.5);
	if (Minutes >= 24 * 60) Minutes -= 24 * 60;
	char Buf[16];
	std::snprintf(Buf, sizeof(Buf), "%02d:%02d", Minutes / 60, Minutes % 60);
	return Buf;
}

const std::vector<FWeatherPreset>& WeatherPresets()
{
	using K = EWeatherKind;
	using D = EWeatherDifficulty;
	static const std::vector<FWeatherPreset> P = {
		// [L5] Real weather first: the map's own place's records (1975-89, hour by hour), the default; then the live weather.
		{"real", "Real weather for this place", "This place's real weather from the records, hour by hour along the calendar: its blue skies, cloud, rain and storms, real temperatures and winds", false, K::Dry, false, D::Changeable, 0.0, WeatherRecords},
		{"live", "Live weather (needs the internet)", "The real weather at this place right now, fetched every half hour (Open-Meteo); the records stand in when there's no connection", false, K::Dry, false, D::Changeable, 0.0, WeatherLive},
		{"changing", "Made up: changes by itself", "West-coast weather: spells of dry, showers, rain and fog dealt ahead, the forecast on the yard radio", false, K::Dry, false, D::Changeable},
		{"settled", "Made up: settled", "A settled autumn: longer dry spells, the ground firmer", false, K::Dry, false, D::Settled},
		{"wet", "Made up: wet", "A wet autumn: more rain, the burns up more often, soft ground", false, K::Dry, false, D::Wet},
		{"dry", "Always dry", "Clears lying snow when selected, then holds dry weather while the ground dries", true, K::Dry, false, D::Changeable},
		{"showers", "Always showers", "Showers coming and going, held", true, K::Showers, false, D::Changeable},
		{"steady", "Always steady rain", "Steady rain held: the ground softens and the burns rise", true, K::Steady, false, D::Changeable},
		{"heavy", "Always heavy rain", "Heavy rain held: deep mud and the burns in spate", true, K::Heavy, false, D::Changeable},
		{"storm", "Always thunderstorm", "Heavy rain with thunder and lightning, held", true, K::Heavy, true, D::Changeable},
		{"fog", "Always fog", "Low cloud and fog held", true, K::Fog, false, D::Changeable},
		{"snow", "Always snowing", "Steady snow held, cold enough whatever the date: it lies deeper as it goes", true, K::Steady, false, D::Changeable, -14.0},
		{"blizzard", "Always blizzard", "Heavy snow on a gale, held: drifts, and little to be seen", true, K::Heavy, false, D::Changeable, -16.0},
	};
	return P;
}

int WeatherPresetIndex(const std::string& Key)
{
	const std::vector<FWeatherPreset>& P = WeatherPresets();
	for (size_t I = 0; I < P.size(); ++I)
		if (Key == P[I].Key) return (int)I;
	return 0;
}

int NextGameNumber(const std::vector<int>& InUse)
{
	int Top = 0;
	for (int N : InUse) Top = std::max(Top, N);
	return Top + 1;
}

std::string Clash(const std::vector<FBinding>& All, size_t Index, const std::vector<std::string>& Allowed)
{
	if (Index >= All.size()) return std::string();
	const FBinding& A = All[Index];
	for (size_t J = 0; J < All.size(); ++J)
	{
		if (J == Index) continue;
		const FBinding& B = All[J];
		if ((A.Where & B.Where) == 0) continue;
		bool bAllowed = false;
		for (const std::string& Pair : Allowed)
			if (Pair == A.Id + "|" + B.Id || Pair == B.Id + "|" + A.Id) bAllowed = true;
		if (bAllowed) continue;
		for (const std::string& KA : A.Keys)
		{
			if (KA.empty()) continue;
			for (const std::string& KB : B.Keys)
				if (KA == KB) return B.Id;
		}
	}
	return std::string();
}
} // namespace DeadIronFront
