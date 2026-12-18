// Real weather records (Sim/Weather/WeatherRecords, lighting plan L5, Docs/Weather.md "Real weather records"):
// the estate's records.bin (Tools/mapbaker/fetch_records.py, ERA5 1975-1989) read, played along the calendar,
// and turned into the weather field's regime and Dead Iron's spells.
#include "simtest.h"

#include "Weather/EstateWeather.h"
#include "Weather/WeatherField.h"
#include "Weather/WeatherRecords.h"

#include <cmath>
#include <cstdio>

using namespace DeadIronSim;

#define CHECK(Ok, What) SimTest::Check((Ok), (What), __FILE__, __LINE__)

int main()
{
	FWeatherRecords R;
	std::string Why;
	CHECK(R.Load("Data/Maps/Estate/Weather/records.bin", &Why), "the estate's records read");
	CHECK(R.FirstYear() == 1975 && R.Years() == 15 && R.HourCount() == 131496, "fifteen years of hours from 1975");
	CHECK(std::fabs(R.Lat() - 55.53) < 0.01 && std::fabs(R.Lon() + 5.55) < 0.01, "for Saddell");
	CHECK(!FWeatherRecords().LoadBytes({'n', 'o', 'p', 'e'}), "a file that isn't one is refused");

	SimTest::Section("The calendar finds its hours");
	{
		// 7 September 2026 10:00 BST = 09:00 UTC. Year offset 0: 2026 % 15 = 1 -> 1976.
		const double Unix = 1788771600.0;   // 2026-09-07 09:00:00 UTC
		const double I = R.IndexFor(Unix, 0);
		// 1975 has 365 days; 7 Sept 1976 is day 250 (0-based) of a leap year: the same date, not the same day number.
		const double Want = (365.0 + 250.0) * 24.0 + 9.0;
		SimTest::Near(I, Want, 1e-6, "7 Sept 2026 09:00 UTC is 7 Sept 1976 09:00 in the records", __FILE__, __LINE__);
		CHECK(R.IndexFor(Unix, 3) - I > 365.0 * 24.0 * 2.5, "a save's year offset moves it to another record year");
		CHECK(std::fabs(R.IndexFor(Unix + 1800.0, 0) - I - 0.5) < 1e-9, "half an hour on is half a record hour on");
	}

	SimTest::Section("Regimes and spells from the records");
	{
		int Kinds[(int)EWeatherKind::Count] = {};
		double Coldest = 99.0, Warmest = -99.0;
		bool bRainCovered = true;
		for (double I = 0.0; I < (double)R.HourCount() - 2; I += 7.0)
		{
			const FRegime G = R.RegimeAt(I);
			Coldest = std::min(Coldest, G.S.Air);
			Warmest = std::max(Warmest, G.S.Air);
			++Kinds[(int)R.KindAt(I)];
			(void)bRainCovered;
		}
		char Buf[256];
		std::snprintf(Buf, sizeof(Buf), "every kind of weather happens: dry %d, showers %d, steady %d, heavy %d, fog %d", Kinds[0], Kinds[1], Kinds[2], Kinds[3], Kinds[4]);
		CHECK(Kinds[0] > 0 && Kinds[1] > 0 && Kinds[2] > 0 && Kinds[3] > 0 && Kinds[4] > 0, Buf);
		std::snprintf(Buf, sizeof(Buf), "real temperatures: %.1f to %.1f C", Coldest, Warmest);
		// (Kintyre's sea air: an ERA5 cell's hours run from frosts to the high teens.)
		CHECK(Coldest < 0.0 && Warmest > 17.0, Buf);
		// Spells for a game day from a calendar (a game hour = a record hour).
		const double Base = R.IndexFor(1788771600.0, 0);
		auto IndexAtH = [Base](double H) { return Base + H; };
		const std::vector<FSpell> S = R.Spells(0.0, 48.0, IndexAtH);
		bool bJoined = !S.empty() && S.front().From == 0.0;
		for (size_t K = 1; K < S.size(); ++K) bJoined = bJoined && S[K].From == S[K - 1].To && S[K].Kind != S[K - 1].Kind;
		std::snprintf(Buf, sizeof(Buf), "two game days as %d spells, end to end, never the same kind twice running", (int)S.size());
		CHECK(bJoined && S.back().To >= 48.0, Buf);
	}

	SimTest::Section("A game month is the place's real month");
	{
		// The field over the records, a game August walked at the calendar: share of hours raining at the yard.
		FWeatherField F(7u);
		const double Aug = R.IndexFor(1785542400.0, 0);   // 2026-08-01 00:00 UTC
		auto Regime = [&R, Aug](double H) { return R.RegimeAt(Aug + H); };
		int Wet = 0, N = 0;
		for (double H = 0.0; H < 31.0 * 24.0; H += 0.5, ++N)
			Wet += F.At(Regime, 0.0, 0.0, H).Rain > 0.0;
		double RecWet = 0.0;
		int RecN = 0;
		for (double H = 0.0; H < 31.0 * 24.0; H += 1.0, ++RecN) RecWet += R.At((long long)(Aug + H)).Precip >= 0.1;
		const double Game = double(Wet) / N, Rec = RecWet / RecN;
		char Buf[200];
		std::snprintf(Buf, sizeof(Buf), "rain at the yard %.0f%% of a game August, the records' %.0f%% of hours wet", Game * 100.0, Rec * 100.0);
		CHECK(Game > Rec * 0.35 && Game < Rec * 1.5 + 0.02, Buf);
		const FWeatherRecords::FMonthMix M = R.MonthMix(8);
		std::snprintf(Buf, sizeof(Buf), "an August's hours: dry %.0f%%, cloudy %.0f%%, wet %.0f%%, stormy %.1f%%", M.Dry * 100, M.Cloudy * 100, M.Wet * 100, M.Stormy * 100);
		CHECK(M.Dry > 0.05 && M.Cloudy > 0.05 && M.Wet > 0.05 && M.Dry + M.Cloudy + M.Wet > 0.99, Buf);
	}
	return SimTest::Finish("weather_records_test");
}
