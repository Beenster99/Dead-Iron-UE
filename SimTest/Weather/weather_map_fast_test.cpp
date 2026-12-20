// The cloud's weather map painted fast (Sim/Weather/WeatherMapFast, 18 Dec hitch fix): the same bytes as
// torque-shed-ue's PaintWeatherMap for the weather field's grids (near + wide, drift, forecast hours),
// and quick enough for the game thread.
#include "WeatherMapFast.h"

#include <algorithm>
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
	// The lightning's storm cells on the fast grids: the same cells as TorqueStorm::StormCells, quickly.
	{
		L.StormFarthestM = 40000.0;
		TorqueWeather::State Here;
		Here.Cape = 1200.0;
		Here.Rain = 6.0;
		Here.LowCloud = 1.0;
		for (int Case = 0; Case < 2; ++Case)
		{
			const TorqueSky::MapGrids& Gs = Case == 0 ? G : D;
			const auto C0 = Clock::now();
			const std::vector<TorqueStorm::Cell> FastCells = DIWeatherMap::StormCells(Gs, Here, Lat, Lon, L);
			const double CellsMs = std::chrono::duration<double, std::milli>(Clock::now() - C0).count();
			const auto C1 = Clock::now();
			const std::vector<TorqueStorm::Cell> OldCells = TorqueStorm::StormCells(Gs, Here, Lat, Lon, L);
			const double OldCellsMs = std::chrono::duration<double, std::milli>(Clock::now() - C1).count();
			bool Same = FastCells.size() == OldCells.size();
			double Most = 0.0;
			for (size_t I = 0; Same && I < FastCells.size(); ++I)
			{
				const TorqueStorm::Cell& A = FastCells[I];
				const TorqueStorm::Cell& B = OldCells[I];
				Same = A.I == B.I && A.J == B.J;
				Most = std::max({Most, std::fabs(A.Storm - B.Storm), std::fabs(A.Lat - B.Lat) * 1e3, std::fabs(A.Lon - B.Lon) * 1e3,
					std::fabs(A.BaseAsl - B.BaseAsl) / 1000.0, std::fabs(A.Hail - B.Hail)});
			}
			std::printf("     storm cells (%s): %zu cells, fast %.2f ms, torque %.0f ms, most diff %.4f\n", Case == 0 ? "field" : "live",
				FastCells.size(), CellsMs, OldCellsMs, Most);
			Check(Same && Most < 0.02, Case == 0 ? "storm cells (field grids): the same cells as TorqueStorm" : "storm cells (live grids): the same cells");
			Check(CellsMs < 5.0, "storm cells: found in under 5 ms on the game thread");
		}
	}
	// The drawn cloud toward the sun: a cloud patch 6 km east of the camera at 1-2 km; the sun low in the east
	// looks through it, the sun overhead doesn't.
	{
		const int Px = 64;
		const double Size = 64000.0;   // (1 km texels)
		std::vector<unsigned char> B(static_cast<size_t>(Px) * Px * 4, 0);
		for (int R = 28; R < 36; ++R)
			for (int C = 36; C < 42; ++C) B[((size_t)R * Px + C) * 4 + 2] = 255;   // (x 4-10 km east, y -4..4 km)
		const double El = std::atan2(1500.0, 7000.0);
		const DIWeatherMap::FSunPath East = DIWeatherMap::CoverTowardSun(B, Px, Size, 0.0, 0.0, std::cos(El), 0.0, std::sin(El), 1000.0, 2000.0, 3000.0, 4000.0);
		const DIWeatherMap::FSunPath Up = DIWeatherMap::CoverTowardSun(B, Px, Size, 0.0, 0.0, 0.0, 0.0, 1.0, 1000.0, 2000.0, 3000.0, 4000.0);
		const DIWeatherMap::FSunPath West = DIWeatherMap::CoverTowardSun(B, Px, Size, 0.0, 0.0, -std::cos(El), 0.0, std::sin(El), 1000.0, 2000.0, 3000.0, 4000.0);
		const DIWeatherMap::FSunPath Far = DIWeatherMap::CoverTowardSun(B, Px, Size, 0.0, 0.0, 0.999, 0.0, 0.03, 1000.0, 2000.0, 3000.0, 4000.0);
		std::printf("     toward the sun: east %.2f, overhead %.2f, west %.2f, very low %s\n", East.LowCover, Up.LowCover, West.LowCover, Far.bInMap ? "in map" : "off the map");
		Check(East.LowCover > 0.7 && East.bInMap, "toward the sun: a low sun behind a cloud patch is shaded by it");
		Check(Up.LowCover < 0.05 && West.LowCover < 0.05, "toward the sun: the same patch doesn't shade a sun overhead or in the west");
		Check(!Far.bInMap, "toward the sun: a ray that leaves the map says so (the caller uses the camera's cover)");
	}
	std::printf("%s\n", Fails ? "weather_map_fast_test FAILED" : "weather_map_fast_test PASS");
	return Fails ? 1 : 0;
}
