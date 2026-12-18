// The weather field (Sim/Weather/WeatherField, lighting plan L4, Docs/Weather.md "The weather field"): one
// weather over the map, so it never rains from an open sky, showers are real clouds that drift, and fronts
// bring their cloud ahead of their rain.
#include "simtest.h"

#include "Weather/EstateWeather.h"
#include "Weather/Torque/SkyModel.h"
#include "Weather/WeatherField.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

using namespace DeadIronSim;

#define CHECK(Ok, What) SimTest::Check((Ok), (What), __FILE__, __LINE__)

namespace
{
std::string ReadFile(const std::string& Path)
{
	std::ifstream F(Path, std::ios::binary);
	std::stringstream S;
	S << F.rdbuf();
	return S.str();
}

// A held spell as the regime (the "Always ..." settings), the spells' own rules.
FRegimeAt Held(EWeatherKind Kind, double From = 0.0, bool bStormy = false)
{
	return [Kind, From, bStormy](double H) {
		FWeatherState W;
		FSpell S;
		S.Kind = Kind;
		S.From = bStormy ? 0.0 : From;   // (IsThunderSpell hashes From: 0 isn't a storm, try others)
		S.To = 1e9;
		if (bStormy)
			for (double F = 0.0; F < 500.0; F += 1.0)
			{
				S.From = F;
				if (IsThunderSpell(S)) break;
			}
		W.Spells.push_back(S);
		return SpellRegime(W, H);
	};
}

// Dry until Change game hours, then Kind.
FRegimeAt Changing(EWeatherKind Kind, double Change)
{
	return [Kind, Change](double H) {
		FWeatherState W;
		W.Spells.push_back({EWeatherKind::Dry, -1e9, Change});
		W.Spells.push_back({Kind, Change, 1e9});
		return SpellRegime(W, H);
	};
}

struct FSweep
{
	int Points = 0, Raining = 0, OpenAndRaining = 0, DrawnOpenAndRaining = 0;
	double WorstCover = 1.0, WorstDrawn = 1.0;
};

// Rain only under closed cloud: over a 60 km square through a game day, and as the sky draws it.
FSweep Sweep(const FWeatherField& F, const FRegimeAt& R, const TorqueSky::Looks& L, double FromH, double ToH, double StepH)
{
	FSweep S;
	for (double H = FromH; H <= ToH; H += StepH)
	{
		const std::vector<FShowerCell> Cells = F.Cells(R, H);
		const TorqueWeather::State Here = F.At(R, 0.0, 0.0, H, Cells);
		const double HereShown = L.CoverShown.At(Here.LowCloud);
		for (int Row = 0; Row < 31; ++Row)
			for (int Col = 0; Col < 31; ++Col)
			{
				const double E = (Col - 15) * 2000.0, N = (Row - 15) * 2000.0;
				const TorqueWeather::State P = F.At(R, E, N, H, Cells);
				++S.Points;
				if (P.Rain <= 0.0) continue;
				++S.Raining;
				S.WorstCover = std::min(S.WorstCover, P.LowCloud);
				if (P.LowCloud < F.Looks().ClosedCover) ++S.OpenAndRaining;
				// M_DICloud's cover at that place: the camera's drawn cover plus the weather map's difference.
				const double Drawn = std::min(1.0, std::max(0.0, HereShown + (P.LowCloud - Here.LowCloud)));
				S.WorstDrawn = std::min(S.WorstDrawn, Drawn);
				if (Drawn < L.V2ClosedFrom) ++S.DrawnOpenAndRaining;
			}
	}
	return S;
}
} // namespace

int main()
{
	TorqueSky::Looks L;
	std::string Why;
	CHECK(TorqueSky::LoadLooks(ReadFile("Data/Sky/sky_looks.json"), L, &Why), "the sky's looks read");
	FWeatherField F(1234u);

	SimTest::Section("Rain only under closed cloud");
	const struct { const char* Name; FRegimeAt R; } Cases[] = {
		{"showers", Held(EWeatherKind::Showers)},
		{"steady rain", Held(EWeatherKind::Steady)},
		{"heavy rain", Held(EWeatherKind::Heavy)},
		{"thunderstorm", Held(EWeatherKind::Heavy, 0.0, true)},
		{"dry into showers", Changing(EWeatherKind::Showers, 6.0)},
		{"dry into steady rain", Changing(EWeatherKind::Steady, 6.0)},
	};
	for (const auto& C : Cases)
	{
		const FSweep S = Sweep(F, C.R, L, 0.0, 24.0, 0.5);
		char Buf[256];
		std::snprintf(Buf, sizeof(Buf), "%s: %d of %d places raining, none under open cloud (lowest cover %.2f)", C.Name, S.Raining, S.Points, S.WorstCover);
		CHECK(S.Raining > 0 && S.OpenAndRaining == 0, Buf);
		std::snprintf(Buf, sizeof(Buf), "%s: as drawn, every raining place is under a closed sheet (lowest %.2f, closed from %.2f)", C.Name, S.WorstDrawn, L.V2ClosedFrom);
		CHECK(S.DrawnOpenAndRaining == 0, Buf);
	}
	{
		const FSweep S = Sweep(F, Held(EWeatherKind::Dry), L, 0.0, 24.0, 0.5);
		CHECK(S.Raining == 0, "a dry day never rains anywhere");
	}
	{
		// Steady rain's deck is whole between its bands of rain too (Si-Beast 18 Dec: holes in the rain cloud).
		const FRegimeAt R = Held(EWeatherKind::Steady);
		double Lowest = 1.0;
		for (double H = 1.0; H < 24.0; H += 1.5)
			for (double E = -40000.0; E <= 40000.0; E += 2500.0)
				for (double N = -40000.0; N <= 40000.0; N += 2500.0)
					Lowest = std::min(Lowest, F.At(R, E, N, H, F.Cells(R, H)).LowCloud);
		char Buf[160];
		std::snprintf(Buf, sizeof(Buf), "steady rain: the low cloud is closed everywhere, dry bands included (lowest %.2f)", Lowest);
		CHECK(Lowest >= 0.95 - 1e-9, Buf);
	}

	{
		// Looking up from under a shower's rain you see its cloud: closed for a kilometre round (Si-Beast
		// 18 Dec: rain at a shower's very edge with a quarter of the view overhead blue).
		const FRegimeAt R = Held(EWeatherKind::Showers);
		int Wet = 0, Open = 0;
		for (double H = 1.0; H < 24.0; H += 0.25)
		{
			const std::vector<FShowerCell> Cells = F.Cells(R, H);
			for (double E = -30000.0; E <= 30000.0; E += 1500.0)
				for (double N = -30000.0; N <= 30000.0; N += 1500.0)
				{
					if (F.At(R, E, N, H, Cells).Rain <= 0.0) continue;
					++Wet;
					for (int K = 0; K < 8; ++K)
					{
						const double A = K * 3.14159265358979 / 4.0;
						if (F.At(R, E + 1000.0 * std::cos(A), N + 1000.0 * std::sin(A), H, Cells).LowCloud < 0.9) { ++Open; break; }
					}
				}
		}
		char Buf[160];
		std::snprintf(Buf, sizeof(Buf), "under a shower's rain the cloud is closed a kilometre round (%d of %d raining places have a gap)", Open, Wet);
		CHECK(Wet > 50 && Open <= Wet / 50, Buf);
	}

	SimTest::Section("Showers are clouds that come and go");
	{
		const FRegimeAt R = Held(EWeatherKind::Showers);
		int Wet = 0, Sunny = 0, Samples = 0, Changes = 0;
		bool bWas = false;
		double MostCells = 0.0, Mean = 0.0;
		for (double H = 0.0; H < 24.0; H += 0.05)
		{
			const std::vector<FShowerCell> Cells = F.Cells(R, H);
			MostCells = std::max(MostCells, (double)Cells.size());
			const TorqueWeather::State P = F.At(R, 0.0, 0.0, H, Cells);
			const bool bWet = P.Rain > 0.0;
			if (Samples > 0 && bWet != bWas) ++Changes;
			bWas = bWet;
			Wet += bWet;
			Sunny += P.LowCloud < 0.5;
			++Samples;
		}
		for (double H = 1.0; H < 24.0; H += 2.0) Mean += F.MeanRain(R, H, 60000.0) / 12.0;
		char Buf[256];
		std::snprintf(Buf, sizeof(Buf), "one place has showers %.0f%% of the day and sunny spells %.0f%% (%d changes, up to %.0f showers about)",
			100.0 * Wet / Samples, 100.0 * Sunny / Samples, Changes, MostCells);
		CHECK(Wet > Samples / 30 && Wet < Samples * 2 / 3 && Sunny > Samples / 5 && Changes >= 6, Buf);
		const double Want = R(12.0).S.Rain;
		std::snprintf(Buf, sizeof(Buf), "the area's rain is about the spell's (%.2f mm/h, the spell %.2f)", Mean, Want);
		CHECK(Mean > Want * 0.4 && Mean < Want * 1.6, Buf);
		// A shower drifts on the wind.
		const std::vector<FShowerCell> A = F.Cells(R, 10.0), B = F.Cells(R, 10.2);
		double VE = 0.0, VN = 0.0;
		const TorqueWeather::State S = R(10.0).S;
		const double To = (S.Wind850From + 180.0) * 3.14159265358979 / 180.0;
		VE = std::sin(To) * S.Wind850;
		VN = std::cos(To) * S.Wind850;
		bool bDrift = false;
		for (const FShowerCell& C : A)
			for (const FShowerCell& D : B)
				if (std::fabs(D.East - (C.East + VE * 15.0)) < 1.0 && std::fabs(D.North - (C.North + VN * 15.0)) < 1.0) bDrift = true;
		CHECK(bDrift, "a shower is carried on the wind (15 s of sky in a fifth of a game hour)");
	}
	{
		const FRegimeAt R = Held(EWeatherKind::Heavy, 0.0, true);
		bool bStorm = false;
		for (double H = 0.0; H < 6.0 && !bStorm; H += 0.25)
			for (const FShowerCell& C : F.Cells(R, H)) bStorm |= C.bStorm && C.Rain > 0.0;
		CHECK(bStorm, "a thunderstorm spell has storm cells in it");
	}

	SimTest::Section("Fronts bring their cloud first");
	{
		const FRegimeAt R = Changing(EWeatherKind::Steady, 12.0);
		double RainFrom = -1.0;
		for (double H = 6.0; H < 18.0 && RainFrom < 0.0; H += 0.05)
			if (F.At(R, 0.0, 0.0, H).Rain > 0.0) RainFrom = H;
		CHECK(RainFrom > 11.0 && RainFrom < 13.0, "the rain arrives here about when the spell turns");
		const TorqueWeather::State Before = F.At(R, 0.0, 0.0, RainFrom - 1.0);
		const TorqueWeather::State Long = F.At(R, 0.0, 0.0, RainFrom - 5.0);
		char Buf[200];
		std::snprintf(Buf, sizeof(Buf), "an hour before, high and middle cloud are building (%.2f, %.2f; five hours before %.2f, %.2f)",
			Before.HighCloud, Before.MidCloud, Long.HighCloud, Long.MidCloud);
		CHECK(Before.HighCloud > 0.5 && Before.MidCloud > 0.3 && Long.HighCloud < Before.HighCloud, Buf);
		// Upwind sees it first.
		const TorqueWeather::State S = R(12.0).S;
		const double From = S.Wind850From * 3.14159265358979 / 180.0;
		const TorqueWeather::State Up = F.At(R, std::sin(From) * 20000.0, std::cos(From) * 20000.0, RainFrom - 1.0);
		CHECK(Up.Rain > 0.0, "20 km upwind it is already raining an hour before it reaches here");
	}

	SimTest::Section("The same weather on every machine");
	{
		const FRegimeAt R = Held(EWeatherKind::Showers);
		FWeatherField G(1234u);
		const TorqueWeather::State A = F.At(R, 3000.0, -7000.0, 9.37), B = G.At(R, 3000.0, -7000.0, 9.37);
		CHECK(A.Rain == B.Rain && A.LowCloud == B.LowCloud, "the same seed and hour give the same weather");
		const TorqueWeather::Grid Gr = F.Paint(R, 9.37, 0.0, 0.0, 17, 2000.0, 55.53, -5.55, F.Cells(R, 9.37));
		CHECK(Gr.Valid() && Gr.Centre().LowCloud == F.At(R, 0.0, 0.0, 9.37).LowCloud, "the sky's grid is the field at its points");
	}
	return SimTest::Finish("weather_field_test");
}
