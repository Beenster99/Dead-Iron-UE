// The portable work lights' plain rules (Source/DeadIron/Sim/Lights/WorkLights.h) against the real data.
#include "simtest.h"

#include <cmath>
#include <string>

#include "Lights/WorkLights.h"
#include "Vehicle/SimJson.h"

using namespace DeadIronLights;

int main()
{
	SIMTEST_SECTION("Data/Lights/lights.json");
	DeadIronSim::Json J;
	std::string Err;
	SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Lights/lights.json", J, &Err), "lights.json parses");
	Table T;
	SIMTEST_CHECK(ReadTable(J, T, &Err), "lights.json reads (every kind in range)");
	if (!Err.empty()) std::printf("       %s\n", Err.c_str());
	SIMTEST_CHECK(T.Kinds.size() == 3, "three kinds of light");
	const Kind* Tripod = T.Find("tripod");
	const Kind* Trolley = T.Find("trolley");
	const Kind* Under = T.Find("under");
	SIMTEST_CHECK(Tripod && Trolley && Under, "the tripod, the trolley and the under-vehicle light");
	if (!Tripod || !Trolley || !Under) return SimTest::Finish("lights_test");

	SIMTEST_SECTION("60 fps budget");
	const std::vector<std::string> Over = Budget(T);
	for (const std::string& S : Over) std::printf("       %s\n", S.c_str());
	SIMTEST_CHECK(Over.empty(), "at most 3 shadow-casting lights, 20 m reach, 12,000 lm each");
	Table Greedy = T;
	Greedy.Kinds.push_back(*Tripod);
	Greedy.Kinds.back().Id = "fourth";
	SIMTEST_CHECK(!Budget(Greedy).empty(), "a fourth shadow-casting light breaks the budget");
	Greedy = T;
	Greedy.Kinds[0].RadiusCm = 5000;
	SIMTEST_CHECK(!Budget(Greedy).empty(), "a light reaching 50 m breaks the budget");

	SIMTEST_SECTION("Pushing");
	const Pose Me{100, 200, 90};
	const Pose Want = HeldAt(Me, Trolley->HoldCm);
	SIMTEST_NEAR(Want.X, 100, 1e-6, "held straight ahead (x)");
	SIMTEST_NEAR(Want.Y, 200 + Trolley->HoldCm, 1e-6, "held straight ahead (y)");
	Pose L{0, 0, -170};
	for (int i = 0; i < 60; i++) L = Follow(L, Want, 1.0 / 60.0);
	SIMTEST_NEAR(L.X, Want.X, 1.0, "within 1 cm after a second (x)");
	SIMTEST_NEAR(L.Y, Want.Y, 1.0, "within 1 cm after a second (y)");
	SIMTEST_NEAR(L.Yaw, 90, 1.0, "turned to face your way");
	Pose Turn{0, 0, 170};
	Turn = Follow(Turn, Pose{0, 0, -170}, 1.0 / 60.0);
	SIMTEST_CHECK(Turn.Yaw > 170 || Turn.Yaw < -175, "turns the short way round past 180");
	const Pose Big = Follow(Pose{0, 0, 0}, Pose{100, 0, 0}, 5.0);
	SIMTEST_NEAR(Big.X, 100, 1e-6, "a long frame doesn't overshoot");

	SIMTEST_SECTION("Tilting and sliding");
	SIMTEST_NEAR(Tilt(*Tripod, Tripod->TiltStart, 1), Tripod->TiltStart + Tripod->TiltStep, 1e-9, "a wheel notch tilts the head one step up");
	SIMTEST_NEAR(Tilt(*Tripod, Tripod->TiltStart, -100), Tripod->TiltMin, 1e-9, "kept to its lowest");
	SIMTEST_NEAR(Tilt(*Tripod, Tripod->TiltStart, 100), Tripod->TiltMax, 1e-9, "kept to its highest");
	SIMTEST_CHECK(Under->TiltMax >= 90, "the under light can shine straight up");
	SIMTEST_CHECK(Tripod->Slides() && Trolley->Slides(), "the wheel pushes the stands nearer or further too (every held thing: Docs/Gear.md)");
	SIMTEST_CHECK(Under->Slides(), "the under light slides");
	SIMTEST_NEAR(Slide(*Under, Under->HoldCm, 2), Under->HoldCm + 2 * SlideStepCm, 1e-9, "two notches slide it 40 cm further");
	SIMTEST_NEAR(Slide(*Under, Under->HoldCm, 100), Under->SlideMaxCm, 1e-9, "no further than its reach");
	SIMTEST_CHECK(Under->SlideMaxCm >= 200, "slides 2 m out: past a truck's middle from her side");

	SIMTEST_SECTION("Under a truck");
	SIMTEST_CHECK(FitsUnder(*Under, 30), "the under light goes under 30 cm of clearance");
	SIMTEST_CHECK(!FitsUnder(*Under, 12), "but not under 12 cm");
	SIMTEST_CHECK(!FitsUnder(*Tripod, 300), "the tripod never goes under a truck");
	// The Ranger's lowest point: her axles' diff housings, taken as half her wheel's radius off the ground
	// (cautious: the real ones ride higher).
	DeadIronSim::Json R;
	SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Sim/Vehicles/ranger.json", R, &Err), "ranger.json parses");
	const DeadIronSim::Json* W = R.Get("wheel");
	const double Clear = W ? 50.0 * W->Num("radius", 0.0) : 0.0;
	SIMTEST_CHECK(Clear > 0 && FitsUnder(*Under, Clear), "fits under the Ranger's axles");

	SIMTEST_SECTION("Data/Lights/placed.json");
	DeadIronSim::Json PJ;
	SIMTEST_CHECK(DeadIronSim::Json::ParseFile("Data/Lights/placed.json", PJ, &Err), "placed.json parses");
	Placed P;
	SIMTEST_CHECK(ReadPlaced(PJ, P, &Err), "placed.json reads");
	for (const char* Map : {"/Game/Maps/Yard", "/Game/Maps/Estate"})
	{
		const std::vector<Spot>* S = P.Of(Map);
		const std::string M(Map);
		SIMTEST_CHECK(S && S->size() == 3, (M + ": three lights stand in its shed").c_str());
		if (!S) continue;
		int Shadowed = 0;
		for (const Spot& Sp : *S)
		{
			const Kind* K = T.Find(Sp.Kind);
			SIMTEST_CHECK(K != nullptr, (M + ": " + Sp.Kind + " is a kind in lights.json").c_str());
			if (K && K->bShadows) ++Shadowed;
		}
		SIMTEST_CHECK(Shadowed <= MostShadowed, (M + ": within the shadow budget").c_str());
	}
	return SimTest::Finish("lights_test");
}
