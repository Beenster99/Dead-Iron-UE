// The cloud's weather map painted fast (Sim/Weather/WeatherMapFast, 18 Dec hitch fix): the same bytes as
// torque-shed-ue's PaintWeatherMap for the weather field's grids (near + wide, drift, forecast hours),
// and quick enough for the game thread.
#include "WeatherMapFast.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

static int Fails = 0;
static void Check(bool Ok, const char* What)
{
	std::printf("%s  %s\n", Ok ? "ok  " : "FAIL", What);
	if (!Ok) ++Fails;
}

static unsigned Seed = 12345u;
static double Rnd() { Seed = Seed * 1664525u + 1013904223u; return (Seed >> 8) / double(1u << 24); }

static TorqueWeather::Grid MakeGrid(int N, double StepM, double Lat, double Lon, int AheadHours)
{
	TorqueWeather::Grid G;
	G.N = N;
	G.StepM = StepM;
	G.Lat = Lat;
	G.Lon = Lon;
	auto Fill = [N](std::vector<TorqueWeather::State>& Pts)
	{
		Pts.assign((size_t)N * N, TorqueWeather::State());
		for (int R = 0; R < N; ++R)
			for (int C = 0; C < N; ++C)
			{
				TorqueWeather::State& S = Pts[(size_t)R * N + C];
				const double Blob = std::exp(-((R - N * 0.4) * (R - N * 0.4) + (C - N * 0.6) * (C - N * 0.6)) / (N * 1.5));
				S.Rain = 12.0 * Blob * Rnd();
				S.LowCloud = std::min(1.0, Blob + 0.3 * Rnd());
				S.MidCloud = Rnd();
				S.Cape = 1500.0 * Rnd();
				S.Wind = 4.0 + 6.0 * Rnd();
				S.WindFrom = 200.0 + 60.0 * Rnd();
			}
	};
	Fill(G.Points);
	G.Elevation.assign((size_t)N * N, 0.0);
	for (int H = 0; H < AheadHours; ++H)
	{
		G.Ahead.emplace_back();
		Fill(G.Ahead.back());
		G.AheadIn.push_back(3600.0 * (H + 1));
	}
	return G;
}

static int MostDiff(const TorqueSky::WeatherMap& A, const TorqueSky::WeatherMap& B)
{
	if (!A.Valid() || !B.Valid() || A.Bgra.size() != B.Bgra.size()) return 999;
	int Most = 0;
	for (size_t I = 0; I < A.Bgra.size(); ++I) Most = std::max(Most, std::abs((int)A.Bgra[I] - (int)B.Bgra[I]));
	return Most;
}

int main()
{
	TorqueSky::Looks L;
	L.MapPx = 128;
	L.MapSizeM = 90000.0;
	L.MapRainMm = 10.0;
	const double Lat = 55.53, Lon = -5.55;
	// The weather field's own: 129 x 129 near over the map, 17 x 12 km wide, no drift (it paints its own).
	const TorqueWeather::Grid Near = MakeGrid(129, 90000.0 / 128.0, Lat + 0.01, Lon - 0.02, 0);
	const TorqueWeather::Grid Wide = MakeGrid(17, 12000.0, Lat, Lon, 0);
	TorqueSky::MapGrids G;
	G.Near = &Near;
	G.Wide = &Wide;
	using Clock = std::chrono::steady_clock;
	const auto T0 = Clock::now();
	const TorqueSky::WeatherMap Fast = DIWeatherMap::Paint(G, Lat, Lon, L);
	const double FastMs = std::chrono::duration<double, std::milli>(Clock::now() - T0).count();
	const auto T1 = Clock::now();
	const TorqueSky::WeatherMap Old = TorqueSky::PaintWeatherMap(G, Lat, Lon, L);
	const double OldMs = std::chrono::duration<double, std::milli>(Clock::now() - T1).count();
	std::printf("     field grids: fast %.1f ms, torque %.0f ms\n", FastMs, OldMs);
	Check(MostDiff(Fast, Old) <= 1, "field grids: the same map as PaintWeatherMap (within a byte)");
	Check(std::fabs(Fast.HereLow - Old.HereLow) < 1e-9 && std::fabs(Fast.HereMid - Old.HereMid) < 1e-9, "field grids: the same cover here");
	Check(FastMs < 30.0, "field grids: painted in under 30 ms (was ~2 s on the game thread)");
	Check(FastMs * 20.0 < OldMs, "field grids: at least 20x faster than PaintWeatherMap");

	// Live weather's: grids carried on the wind and stepping into forecast hours.
	const TorqueWeather::Grid LiveNear = MakeGrid(9, 10000.0, Lat, Lon, 0);
	const TorqueWeather::Grid LiveWide = MakeGrid(7, 30000.0, Lat, Lon, 3);
	TorqueSky::MapGrids D;
	D.Near = &LiveNear;
	D.NearDriftS = 1800.0;
	D.Wide = &LiveWide;
	D.WideDriftS = 5400.0;
	Check(MostDiff(DIWeatherMap::Paint(D, Lat, Lon, L), TorqueSky::PaintWeatherMap(D, Lat, Lon, L)) <= 1, "drifting + forecast grids: the same map");
	TorqueSky::MapGrids Ring;
	Ring.Wide = &LiveWide;
	Ring.WideDriftS = 900.0;
	Check(MostDiff(DIWeatherMap::Paint(Ring, Lat, Lon, L), TorqueSky::PaintWeatherMap(Ring, Lat, Lon, L)) <= 1, "wide only (the ring): the same map");
	Check(!DIWeatherMap::Paint(TorqueSky::MapGrids(), Lat, Lon, L).Valid(), "no grids: no map");
	// Towers only where it rains: a showery day's CAPE everywhere, rain in one patch.
	{
		const int Px = 16;
		std::vector<unsigned char> B(static_cast<size_t>(Px) * Px * 4, 0);
		for (int I = 0; I < Px * Px; ++I) { B[I * 4 + 2] = 230; B[I * 4 + 3] = 56; }   // (closed low cloud, CAPE 450)
		B[(5 * Px + 5) * 4] = 26;   // (1 mm/h of a 10 mm/h map at one texel)
		DIWeatherMap::TowersOnlyWhereItRains(B, Px, 0.3, 10.0);
		Check(B[(5 * Px + 5) * 4 + 3] == 56, "towers: the raining texel keeps its CAPE");
		Check(B[(5 * Px + 6) * 4 + 3] == 56, "towers: and its neighbour (a tower is wider than its rain)");
		Check(B[(9 * Px + 9) * 4 + 3] == 0, "towers: dry closed cloud elsewhere doesn't heap up");
		Check(B[(9 * Px + 9) * 4 + 2] == 230, "towers: the cover itself is untouched");
	}
	std::printf("%s\n", Fails ? "weather_map_fast_test FAILED" : "weather_map_fast_test PASS");
	return Fails ? 1 : 0;
}
