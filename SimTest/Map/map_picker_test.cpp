// Picking a place on a map (Sim/Map/MapPicker, map baker): latitude and longitude to the National Grid as
// Tools/map/geo.py has them, OpenStreetMap's tile pixels, the bake's square and the grid reference bake.py
// reads back to the same kilometre.
#include <cmath>
#include <cstdio>
#include <string>

#include "Map/MapPicker.h"
#include "simtest.h"

using namespace DeadIronSim::MapPicker;

int main()
{
	SIMTEST_SECTION("Latitude, longitude to the National Grid (geo.py's figures)");
	struct P { double Lat, Lon, E, N; const char* Where; };
	const P Ps[] = {{57.006, -3.396, 315309.405, 791405.349, "Braemar"}, {55.5, -5.6, 172730.943, 628803.755, "Kintyre"},
		{51.5, -0.12, 530591.166, 179571.066, "London"}, {60.15, -1.15, 447297.006, 1140915.174, "Shetland"}};
	for (const P& p : Ps)
	{
		double E, N, Lat, Lon;
		WgsToOsgb(p.Lat, p.Lon, E, N);
		SIMTEST_CHECK(std::abs(E - p.E) < 0.01 && std::abs(N - p.N) < 0.01, (std::string(p.Where) + ": the same as geo.py").c_str());
		OsgbToWgs(E, N, Lat, Lon);
		SIMTEST_CHECK(std::abs(Lat - p.Lat) < 1e-7 && std::abs(Lon - p.Lon) < 1e-7, (std::string(p.Where) + ": and back").c_str());
		SIMTEST_CHECK(InGrid(E, N), (std::string(p.Where) + ": on the grid").c_str());
	}
	{
		double E, N;
		WgsToOsgb(40.7, -74.0, E, N);
		SIMTEST_CHECK(!InGrid(E, N), "New York: off the grid");
	}

	SIMTEST_SECTION("OpenStreetMap's tiles");
	{
		double X, Y, Lat, Lon;
		LatLonToPixel(0, 0, 0, X, Y);
		SIMTEST_CHECK(std::abs(X - 128) < 1e-9 && std::abs(Y - 128) < 1e-9, "0, 0 is the middle of the world's one tile");
		LatLonToPixel(57.006, -3.396, 10, X, Y);
		SIMTEST_CHECK(int(X / TileSize) == 502 && int(Y / TileSize) == 313, "Braemar at zoom 10 is tile 502, 313");
		PixelToLatLon(X, Y, 10, Lat, Lon);
		SIMTEST_CHECK(std::abs(Lat - 57.006) < 1e-9 && std::abs(Lon + 3.396) < 1e-9, "and back");
		double X2, Y2;
		LatLonToPixel(57.006, -3.396, 11, X2, Y2);
		SIMTEST_CHECK(std::abs(X2 - 2 * X) < 1e-6 && std::abs(Y2 - 2 * Y) < 1e-6, "a zoom in is twice the pixels");
	}

	SIMTEST_SECTION("The bake's square");
	{
		SIMTEST_CHECK(SnapKm(315309) == 315000 && SnapKm(791605) == 792000, "on whole kilometres");
		SIMTEST_CHECK(SnapKm(15500) == 16000 && SnapKm(14500) == 14000, "halves to even, as Python's round");
		SIMTEST_CHECK(GridRef(315000, 791000) == "NO 15000 91000", "Braemar's square: NO 15000 91000");
		SIMTEST_CHECK(GridRef(176000, 633000) == "NR 76000 33000", "Saddell's: NR 76000 33000");
		SIMTEST_CHECK(GridRef(530000, 180000) == "TQ 30000 80000", "London's: TQ 30000 80000");
		SIMTEST_CHECK(GridRef(447000, 1140000) == "HU 47000 40000", "Shetland's: HU 47000 40000");
		SIMTEST_CHECK(GridRef(-5, 100).empty(), "off the grid: none");
		double E, N;
		SIMTEST_CHECK(ParseGridRef("NO 150 910", E, N) && E == 315050 && N == 791050, "reads NO 150 910 as bake.py does");
		SIMTEST_CHECK(ParseGridRef("nr7633", E, N) && E == 176500 && N == 633500, "and nr7633");
		SIMTEST_CHECK(ParseGridRef(GridRef(315000, 791000), E, N) && SnapKm(E) == 315000 && SnapKm(N) == 791000, "its own back to the same kilometre");
		SIMTEST_CHECK(!ParseGridRef("Braemar", E, N) && !ParseGridRef("NO1", E, N) && !ParseGridRef("57.0, -3.4", E, N), "not grid references");
		const FSquare S = RealSquare(315000, 791000, 6000, 0.5);
		double E0, N0, E2, N2;
		WgsToOsgb(S.Lat[0], S.Lon[0], E0, N0);
		WgsToOsgb(S.Lat[2], S.Lon[2], E2, N2);
		SIMTEST_CHECK(std::abs(E0 - 309000) < 0.01 && std::abs(N0 - 785000) < 0.01, "6 km at a half: 12 km of Britain, south-west corner");
		SIMTEST_CHECK(std::abs(E2 - 321000) < 0.01 && std::abs(N2 - 797000) < 0.01, "and north-east");
		SIMTEST_CHECK(S.Lat[2] > S.Lat[0] && S.Lon[1] > S.Lon[0], "north is up, east is right");
	}
	return SimTest::Finish("map_picker_test");
}
