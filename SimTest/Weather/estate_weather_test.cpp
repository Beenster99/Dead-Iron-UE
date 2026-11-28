// The estate's weather (Sim/Weather/EstateWeather): Dead Iron's spells, wet ground and spate against
// traces from Dead Iron's own weather.ts (data/dead_iron_weather_gold.json, Tools/weather/make_weather_gold.sh),
// the clock on its calendar, the sun and moon over Saddell, and the sky each kind of weather gives.
#include "simtest.h"

#include "Weather/EstateWeather.h"
#include "Weather/Torque/FitJson.h"
#include "Weather/Torque/NightSky.h"
#include "Weather/Torque/SkyModel.h"
#include "Weather/Torque/StormSky.h"
#include "Map/EstateGround.h"

#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

using namespace DeadIronSim;

static std::string ReadFile(const std::string& Path)
{
	std::ifstream F(Path, std::ios::binary);
	std::stringstream S;
	S << F.rdbuf();
	return S.str();
}

int main()
{
	SIMTEST_SECTION("Dead Iron's weather, against weather.ts itself");
	TorqueFit::Json Gold;
	const bool bRead = TorqueFit::Json::Parse(ReadFile("SimTest/Weather/data/dead_iron_weather_gold.json"), Gold);
	SIMTEST_CHECK(bRead && Gold.IsObject(), "the traces from weather.ts are read");
	struct FCase { const char* Key; uint32_t Seed; EWeatherDifficulty D; };
	const FCase Cases[] = {{"1_changeable", 1, EWeatherDifficulty::Changeable}, {"12345_wet", 12345, EWeatherDifficulty::Wet}, {"777_settled", 777, EWeatherDifficulty::Settled}};
	for (const FCase& C : Cases)
	{
		const TorqueFit::Json* Case = Gold.Get(C.Key);
		const TorqueFit::Json* Trace = Case ? Case->Get("trace") : nullptr;
		if (!SIMTEST_CHECK(Trace && Trace->IsArray() && Trace->Size() == 60, "a case has its 60 points")) continue;
		FWeatherState W = NewWeather(C.Seed, C.D);
		double Worst = 0.0;
		bool bKinds = true, bRng = true, bCount = true;
		size_t Row = 0;
		for (int I = 0; I < 2400; ++I)
		{
			StepWeather(W, 0.05);
			if (I % 40 != 0) continue;
			const TorqueFit::Json& P = Trace->A[Row++];
			const FWeatherNow N = WeatherNow(&W);
			const double Want[] = {P.A[0].N, P.A[2].N, P.A[3].N, P.A[4].N, P.A[5].N, P.A[6].N, P.A[7].N};
			const double Have[] = {W.Hours, N.Rain, N.Cloud, N.Fog, W.Open, W.Forest, W.Flood};
			for (int K = 0; K < 7; ++K) Worst = std::fmax(Worst, std::fabs(Want[K] - Have[K]));
			bKinds = bKinds && P.A[1].S == WeatherKey(N.Kind);
			bRng = bRng && (int32_t)W.Rng == (int32_t)(long long)P.A[8].N;
			bCount = bCount && W.Spells.size() == (size_t)P.A[9].N;
		}
		SIMTEST_CHECK(bKinds, "the same kind of weather at every point, 120 game hours");
		SIMTEST_CHECK(bRng, "the random stream is weather.ts's bit for bit");
		SIMTEST_CHECK(bCount, "the same spells dealt ahead");
		SIMTEST_NEAR(Worst, 0.0, 1e-9, "rain, cloud, fog, both wetnesses and the spate match to 1e-9");
		// The spells left at the end, and the forecast card as the yard's radio says it.
		const TorqueFit::Json* Spells = Case->Get("spells");
		bool bSpells = Spells && Spells->Size() == W.Spells.size();
		for (size_t I = 0; bSpells && I < W.Spells.size(); ++I)
			bSpells = Spells->A[I].Str("kind") == WeatherKey(W.Spells[I].Kind) && std::fabs(Spells->A[I].Num("from") - W.Spells[I].From) < 1e-9
				&& std::fabs(Spells->A[I].Num("to") - W.Spells[I].To) < 1e-9;
		SIMTEST_CHECK(bSpells, "the spells ahead are weather.ts's to 1e-9 hours");
		const FForecastCard Card = ForecastCard(W, 10.5);
		const TorqueFit::Json* GoldCard = Case->Get("card");
		bool bCard = GoldCard && GoldCard->Str("summary") == Card.Summary;
		const TorqueFit::Json* Lines = GoldCard ? GoldCard->Get("lines") : nullptr;
		bCard = bCard && Lines && Lines->Size() == Card.Lines.size();
		for (size_t I = 0; bCard && I < Card.Lines.size(); ++I)
			bCard = Lines->A[I].Str("text") == Card.Lines[I].first && Lines->A[I].Str("note") == Card.Lines[I].second;
		if (!bCard && GoldCard) std::printf("       have \"%s\", want \"%s\"\n", Card.Summary.c_str(), GoldCard->Str("summary").c_str());
		SIMTEST_CHECK(bCard, "the forecast card's words are weather.ts's");
	}
	if (const TorqueFit::Json* Soft = Gold.Get("wetSoft"))
	{
		const double In[5][3] = {{0.3, 0.9, 0}, {0.3, 0.9, 1}, {0.3, 0.9, 2}, {0.6, 0.1, 0}, {0.04, 0.7, 1}};
		double Worst = 0.0, WorstGround = 0.0;
		for (int I = 0; I < 5; ++I)
		{
			Worst = std::fmax(Worst, std::fabs(WetSoftness(In[I][0], In[I][1], (int)In[I][2]) - Soft->A[I].N));
			WorstGround = std::fmax(WorstGround, std::fabs(FEstateGround::WetSoftness(In[I][0], In[I][1], (int)In[I][2]) - Soft->A[I].N));
		}
		SIMTEST_NEAR(Worst, 0.0, 1e-12, "wet softness is weather.ts's (grass, gravel, tarmac, drying)");
		SIMTEST_NEAR(WorstGround, 0.0, 1e-12, "and the estate ground's own copy of the rule agrees");
	}

	SIMTEST_SECTION("Wet ground");
	{
		// A steady rain all day soaks the open ground faster than the forest floor; a dry week firms it.
		FWeatherState W = NewWeather(5, EWeatherDifficulty::Wet, EWeatherKind::Heavy);
		W.Spells = {{EWeatherKind::Heavy, 0.0, 1000.0}};
		for (int I = 0; I < 6 * 60; ++I) StepWeather(W, 1.0 / 60.0);
		SIMTEST_CHECK(W.Open > W.Forest && W.Open > 0.75, "six hours of heavy rain: open ground soaked, the forest floor less");
		SIMTEST_CHECK(W.Flood > 0.5, "and the burns in spate");
		SIMTEST_CHECK(FloodWords(W.Flood) == "high" || FloodWords(W.Flood) == "in spate", "the radio says the burns are up");
		W.Spells = {{EWeatherKind::Dry, W.Hours, W.Hours + 1000.0}};
		for (int I = 0; I < 7 * 24; ++I) StepWeather(W, 1.0);
		SIMTEST_CHECK(W.Open < 0.2 && W.Forest > W.Open, "a dry week: open ground firm, the woods still damp");
		SIMTEST_NEAR(W.Flood, 0.0, 1e-3, "the spate long gone");
		SIMTEST_CHECK(WetLookOf(0.08) == 0.0 && WetLookOf(0.9) == 1.0 && WetLookOf(0.35) > 0.2 && WetLookOf(0.35) < 0.5, "the wet look: dry 0, soaked 1, normal a little damp");
		SIMTEST_CHECK(PuddlesOf(0.35) == 0.0 && PuddlesOf(0.95) == 1.0, "puddles only once it soaks");
	}

	SIMTEST_SECTION("The clock and the sun over Saddell");
	{
		const FEstateCalendar& C = EstateCalendar();
		FEstateClock Clock;
		SIMTEST_NEAR(Clock.Clock(C), 10.0, 1e-9, "a game starts at ten in the morning");
		SIMTEST_CHECK(Clock.DayOfYear(C) == 250 && Clock.Year(C) == 2026, "on 7 September 2026");
		SIMTEST_CHECK(BritishSummerTime(2026, 250) && !BritishSummerTime(2026, 10) && !BritishSummerTime(2026, 320), "summer time in September, not January or November");
		SIMTEST_NEAR(FEstateClock::Rate(C) * 1800.0, 24.0, 1e-9, "a game day is Dead Iron's half hour");
		// 7 Sept 2026 10:00 BST is 09:00 UTC.
		SIMTEST_NEAR(Clock.Unix(C), 1788771600.0, 1.0, "the sky's clock is 09:00 UTC");
		double Best = -90.0, BestAt = 0.0, Rise = -1.0, Set = -1.0, Lowest = 90.0;
		double Prev = 0.0;
		for (int M = 0; M <= 24 * 60; ++M)
		{
			FEstateClock K;
			K.Hours = (M / 60.0) - 10.0 + 24.0;   // the next day, from midnight
			double E = 0.0, B = 0.0;
			EstateSun(K, C, E, B);
			if (E > Best) { Best = E; BestAt = K.Clock(C); }
			Lowest = std::fmin(Lowest, E);
			if (M > 0 && Prev < -0.83 && E >= -0.83) Rise = K.Clock(C);
			if (M > 0 && Prev >= -0.83 && E < -0.83) Set = K.Clock(C);
			Prev = E;
		}
		SIMTEST_NEAR(Best, 39.8, 1.0, "the noon sun stands about 40 degrees up");
		SIMTEST_NEAR(BestAt, 13.35, 0.2, "at about 13:20 BST (the estate is far west)");
		SIMTEST_NEAR(Rise, 6.75, 0.25, "sunrise about 06:45");
		SIMTEST_NEAR(Set, 20.0, 0.25, "sunset about 20:00");
		SIMTEST_CHECK(Lowest < -18.0, "a truly dark night in September (the sun past astronomical twilight)");
		// The calendar rolls over the year end.
		FEstateClock Late;
		Late.Hours = 24.0 * 120.0;
		SIMTEST_CHECK(Late.Year(C) == 2027 && Late.DayOfYear(C) == 5, "120 days on: 5 January 2027");
	}

	SIMTEST_SECTION("The trees' season");
	{
		const FLeafSeason Sept = LeafSeason(250), Oct = LeafSeason(300), Jan = LeafSeason(15), May = LeafSeason(130), Jul = LeafSeason(200);
		SIMTEST_CHECK(Sept.Drop == 0.0 && Sept.Fresh == 0.0 && Sept.Turn == 0.0, "the game's start (7 Sept): late summer leaves");
		SIMTEST_CHECK(Oct.Turn > 0.95 && Oct.Drop > 0.0 && Oct.Drop < 0.5, "late October: turned, starting to fall");
		SIMTEST_CHECK(Jan.Drop == 1.0, "January: bare");
		SIMTEST_CHECK(May.Drop == 0.0 && May.Fresh > 0.9, "May: fresh green");
		SIMTEST_CHECK(Jul.Fresh == 0.0 && Jul.Turn == 0.0 && Jul.Drop == 0.0, "July: summer");
		double Jump = 0.0;
		for (int D = 2; D <= 365; ++D)
		{
			const FLeafSeason A = LeafSeason(D - 1), B = LeafSeason(D);
			Jump = std::fmax(Jump, std::fmax(std::fabs(A.Drop - B.Drop), std::fmax(std::fabs(A.Turn - B.Turn), std::fabs(A.Fresh - B.Fresh))));
		}
		SIMTEST_CHECK(Jump < 0.12, "never more than a small step from one day to the next");
	}

	SIMTEST_SECTION("The sky each weather gives (torque-shed-ue's sky model)");
	{
		const FEstateCalendar& C = EstateCalendar();
		TorqueSky::Looks L;
		TorqueSky::LoadLooks(ReadFile("Data/Sky/sky_looks.json"), L);
		auto SkyOf = [&](EWeatherKind K, double Clock, bool bStorm) {
			FWeatherState W;
			FSpell S{K, 0.0, 100.0};
			if (bStorm)
				for (double From = 0.0; From < 10.0; From += 0.01)
				{
					S.From = From;
					if (IsThunderSpell(S)) break;
				}
			W.Spells = {S};
			W.Hours = S.From + 1.0;
			FEstateClock K2;
			K2.Hours = W.Hours + (Clock - std::fmod(C.StartHour + W.Hours, 24.0));
			TorqueSky::Inputs In;
			In.Weather = SkyWeather(W, K2, C);
			double E = 0.0, B = 0.0;
			EstateSun(K2, C, E, B);
			In.SunElevation = E;
			In.Haze = TorqueWeather::HazeAt(In.Weather, 50.0);
			In.GroundAsl = 50.0;
			In.Lat = C.Lat;
			In.Lon = C.Lon;
			In.DayOfYear = K2.DayOfYear(C);
			const TorqueNight::Moon Moon = TorqueNight::MoonAt(K2.Unix(C), C.Lat, C.Lon);
			In.MoonElevation = Moon.Elevation;
			In.MoonPhaseAngle = Moon.PhaseAngle;
			return std::make_pair(In.Weather, TorqueSky::Compute(In, L));
		};
		const auto Dry = SkyOf(EWeatherKind::Dry, 13.0, false);
		const auto Steady = SkyOf(EWeatherKind::Steady, 13.0, false);
		const auto Heavy = SkyOf(EWeatherKind::Heavy, 13.0, false);
		const auto Fog = SkyOf(EWeatherKind::Fog, 13.0, false);
		const auto Night = SkyOf(EWeatherKind::Dry, 1.0, false);
		const auto Storm = SkyOf(EWeatherKind::Heavy, 1.0, true);
		SIMTEST_NEAR(Dry.second.DayLight, 1.0, 1e-6, "a dry afternoon is full day");
		SIMTEST_CHECK(Dry.second.GroundLux > 40000.0, "and bright (over 40,000 lux)");
		SIMTEST_CHECK(Steady.second.GroundLux < Dry.second.GroundLux * 0.3 && Heavy.second.GroundLux < Steady.second.GroundLux, "rain darkens the day, heavy rain more");
		SIMTEST_CHECK(Steady.second.Dominant(0) == TorqueSky::Nimbostratus || Steady.second.Dominant(0) == TorqueSky::Stratus, "steady rain falls from a grey deck");
		SIMTEST_CHECK(Dry.second.Dominant(0) == TorqueSky::Cumulus, "a dry day has fair-weather cumulus");
		SIMTEST_CHECK(TorqueWeather::FogBoost(Fog.first) > 5.0, "fog thickens the haze");
		SIMTEST_NEAR(Night.second.DayLight, 0.0, 1e-6, "one in the morning is night");
		SIMTEST_CHECK(Night.second.Stars > 0.5, "with the stars out under a clear sky");
		SIMTEST_CHECK(TorqueStorm::Thunderiness(Storm.first, L) > 0.7, "a thunder spell is thundery");
		SIMTEST_CHECK(TorqueStorm::Thunderiness(Heavy.first, L) < 0.2, "plain heavy rain isn't");
		SIMTEST_CHECK(Storm.second.Anvil > 0.2, "and its cloud spreads an anvil");
		// Storm cells and strikes come from a hash of the clock: every machine sees the same flashes.
		const std::vector<TorqueStorm::Cell> Cells = TorqueStorm::StormCells(TorqueSky::MapGrids{}, Storm.first, C.Lat, C.Lon, L);
		const auto A = TorqueStorm::StrikesBetween(Cells, 1.7e9, 1.7e9 + 600.0, L);
		const auto B = TorqueStorm::StrikesBetween(Cells, 1.7e9, 1.7e9 + 600.0, L);
		bool bSame = !A.empty() && A.size() == B.size();
		for (size_t I = 0; bSame && I < A.size(); ++I) bSame = A[I].At == B[I].At && A[I].Seed == B[I].Seed;
		SIMTEST_CHECK(bSame, "ten minutes of a storm: the same lightning, every time it's asked");
		// About a third of heavy spells are storms.
		int Storms = 0;
		for (int I = 0; I < 1000; ++I) Storms += IsThunderSpell({EWeatherKind::Heavy, I * 3.7, I * 3.7 + 2.0}) ? 1 : 0;
		SIMTEST_CHECK(Storms > 280 && Storms < 420, "about a third of heavy rain is a thunderstorm");
		// The blend into the next spell is smooth (no jump in the sky's light over the last half hour).
		FWeatherState W;
		W.Spells = {{EWeatherKind::Dry, 0.0, 5.0}, {EWeatherKind::Heavy, 5.0, 9.0}};
		double Last = -1.0, Jump = 0.0;
		for (int I = 0; I <= 120; ++I)
		{
			W.Hours = 4.0 + I / 60.0;
			FEstateClock K;
			K.Hours = W.Hours;
			const TorqueWeather::State S = SkyWeather(W, K, C);
			if (Last >= 0.0) Jump = std::fmax(Jump, std::fabs(S.LowCloud - Last));
			Last = S.LowCloud;
		}
		SIMTEST_CHECK(Jump < 0.05, "the sky greys into the rain over half an hour, never a jump");
	}
	return SimTest::Finish("estate_weather_test");
}
