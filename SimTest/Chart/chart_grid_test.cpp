// The paper map's grid and ruler (Sim/Chart/Grid): the estate is Ordnance Survey square NR, the field's
// middle at NR 740 320, references to 100 m and 10 m, kilometre lines numbered as on a sheet, finer lines
// as you zoom in, bearings and the ruler's lengths, and every shipped map pack naming its origin.
#include <cmath>
#include <string>

#include "Chart/Grid.h"
#include "Vehicle/SimJson.h"
#include "simtest.h"

using namespace DeadIronChart;

int main()
{
	SIMTEST_SECTION("The estate's grid (origin from its estate_ground.json)");
	DeadIronSim::Json J;
	SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Maps/Estate/estate_ground.json", J), "the estate's ground file reads");
	const DeadIronSim::Json* O = J.Get("origin");
	SIMTEST_CHECK(O != nullptr, "it names its origin");
	Grid G;
	if (O)
	{
		G.E0 = O->Num("e");
		G.N0 = O->Num("n");
		G.bReal = true;
	}
	SIMTEST_CHECK(G.Square(0, 0) == "NR", "Saddell is in square NR");
	SIMTEST_CHECK(G.Ref(0, 0) == "NR 740 320", ("the field's middle is NR 740 320: " + G.Ref(0, 0)).c_str());
	SIMTEST_CHECK(G.Ref(1234, -567, 8) == "NR 7523 3256", ("1234 m east, 567 m north: NR 7523 3256: " + G.Ref(1234, -567, 8)).c_str());
	SIMTEST_CHECK(G.Ref(-4999, 4999, 4) == "NR 69 27", ("the south-west corner is in NR 69 27: " + G.Ref(-4999, 4999, 4)).c_str());
	SIMTEST_CHECK(G.Ref(3060, -1870, 6) == "NR 770 338", ("the yard is at NR 770 338: " + G.Ref(3060, -1870, 6)).c_str());
	{
		double E, N, X, Z;
		G.ToGrid(250, -300, E, N);
		SIMTEST_NEAR(E, 174250, 1e-9, "easting grows east");
		SIMTEST_NEAR(N, 632300, 1e-9, "northing grows north (sim z is south)");
		G.ToSim(E, N, X, Z);
		SIMTEST_CHECK(X == 250 && Z == -300, "and back");
	}
	SIMTEST_CHECK(Grid::KmLabel(174000) == 74 && Grid::KmLabel(169999) == 69 && Grid::KmLabel(700000) == 0, "kilometre lines numbered as on a sheet");
	{
		Grid Plain;
		SIMTEST_CHECK(Plain.Ref(1234, -567, 8) == "0123 0056", ("no origin: plain figures from 0, 0: " + Plain.Ref(1234, -567, 8)).c_str());
		SIMTEST_CHECK(Plain.Square(0, 0).empty(), "and no letters");
	}

	SIMTEST_SECTION("Every shipped map names its origin");
	SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Maps/Estate/estate_ground.json", J) && J.Get("origin") && J.Get("origin")->Num("e") > 0, "Estate");

	SIMTEST_SECTION("Grid lines as you zoom");
	SIMTEST_CHECK(LineStep(10000, 760) == 1000, "whole estate: kilometre squares");
	SIMTEST_CHECK(LineStep(4000, 760) == 1000, "4 km across: still kilometres");
	SIMTEST_CHECK(LineStep(600, 760) == 100, "600 m across: 100 m squares");
	SIMTEST_CHECK(LineStep(100000, 760) == 10000, "far out: 10 km");

	SIMTEST_SECTION("Bearings");
	SIMTEST_NEAR(BearingTo(0, 0, 0, -100), 0, 1e-9, "north is 0");
	SIMTEST_NEAR(BearingTo(0, 0, 100, 0), 90, 1e-9, "east is 90");
	SIMTEST_NEAR(BearingTo(0, 0, 0, 100), 180, 1e-9, "south is 180");
	SIMTEST_NEAR(BearingTo(0, 0, -100, 0), 270, 1e-9, "west is 270");
	SIMTEST_NEAR(BearingTo(0, 0, -100, -100), 315, 1e-9, "north-west is 315");

	SIMTEST_SECTION("The ruler");
	Ruler R;
	SIMTEST_CHECK(R.Length() == 0 && R.LengthTo(5, 5) == 0, "empty: nothing");
	R.Add(0, 0);
	R.Add(300, 0);
	R.Add(300, -400);
	SIMTEST_NEAR(R.Leg(0), 300, 1e-9, "first leg 300 m");
	SIMTEST_NEAR(R.Leg(1), 400, 1e-9, "second leg 400 m");
	SIMTEST_NEAR(R.Length(), 700, 1e-9, "whole line 700 m");
	SIMTEST_NEAR(R.LengthTo(600, -400), 1000, 1e-9, "and on to the pointer");
	R.Undo();
	SIMTEST_NEAR(R.Length(), 300, 1e-9, "undo takes the last point off");
	R.Clear();
	SIMTEST_CHECK(R.Points.empty(), "clear");

	SIMTEST_SECTION("Distance words");
	SIMTEST_CHECK(DistanceWords(85.4) == "85 m", DistanceWords(85.4).c_str());
	SIMTEST_CHECK(DistanceWords(640) == "640 m (0.40 mi)", DistanceWords(640).c_str());
	SIMTEST_CHECK(DistanceWords(1240) == "1.24 km (0.77 mi)", DistanceWords(1240).c_str());
	return SimTest::Finish("chart_grid_test");
}
