// The portable work lights' plain rules (Source/DeadIron/Sim/Lights/WorkLights.h) against the real data.
#include "simtest.h"

#include <cmath>
#include <string>

#include "Lights/Power.h"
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
	// (An FName can hand a kind back as "Trolley": 0.4.0's trolley never stood.)
	SIMTEST_CHECK(T.Find("Trolley") == Trolley && T.Find("UNDER") == Under && !T.Find("trolleys"), "a kind is found whatever its case");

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
		// Its shed's walls are there, and every light starts inside them (on the shed's sockets).
		const ShedBox* B = P.ShedOf(Map);
		SIMTEST_CHECK(B != nullptr, (M + ": its shed's walls").c_str());
		if (!B) continue;
		bool bIn = true;
		for (const Spot& Sp : *S) bIn = bIn && B->Inside(Sp.X, Sp.Y, Sp.Z + 10.0);
		SIMTEST_CHECK(bIn, (M + ": every light starts in the shed, on its sockets").c_str());
		const Spot& First = S->front();
		SIMTEST_CHECK(!B->Inside(First.X + 3000.0, First.Y, First.Z) || !B->Inside(First.X, First.Y + 3000.0, First.Z),
			(M + ": 30 m off is out of the shed").c_str());
		SIMTEST_CHECK(!B->Inside(First.X, First.Y, First.Z + 1000.0), (M + ": 10 m up is over its roof").c_str());
	}

	SIMTEST_SECTION("Power (lights.json \"power\")");
	Power Pw;
	SIMTEST_CHECK(ReadPower(J, Pw, &Err), "the power block reads");
	if (!Err.empty()) std::printf("       %s\n", Err.c_str());
	SIMTEST_CHECK(Pw.GeneratorProp == "portable_generator", "the generator is the shed's portable_generator prop");
	SIMTEST_CHECK(Tripod->Watts + Trolley->Watts + Under->Watts <= Pw.RatedW, "the generator runs all three lights");
	SIMTEST_CHECK(Pw.Outlets >= 3, "with an outlet for each");
	SIMTEST_NEAR(BurnLph(Pw, 0), Pw.IdleLph, 1e-9, "idling burns the idle rate");
	SIMTEST_NEAR(BurnLph(Pw, Pw.RatedW * 4), Pw.FullLph, 1e-9, "never more than the full rate");
	SIMTEST_CHECK(BurnLph(Pw, 175) > BurnLph(Pw, 0), "more for more load");
	{
		const double Hours = Pw.TankL / BurnLph(Pw, Tripod->Watts + Trolley->Watts + Under->Watts);
		std::printf("       a full tank runs all three lights %.1f hours\n", Hours);
		SIMTEST_CHECK(Hours >= 6.0 && Hours <= 30.0, "a full tank sees a night's work through, but not a week's");
	}
	{
		Generator G;
		std::string Why;
		SIMTEST_CHECK(!CanStart(G, &Why) && Why.find("jerry") != std::string::npos, "it won't start dry, and says to fill it from a jerry can");
		const double Moved = Pour(Pw, G, 20.0, 2.0);
		SIMTEST_NEAR(Moved, Pw.PourLps * 2.0, 1e-9, "pouring: its rate a second");
		SIMTEST_NEAR(Pour(Pw, G, 0.3, 10.0), 0.3, 1e-9, "no more than the can holds");
		double Total = G.FuelL;
		for (int I = 0; I < 100; ++I) Total += Pour(Pw, G, 20.0, 1.0);
		SIMTEST_NEAR(G.FuelL, Pw.TankL, 1e-9, "filled to the brim and no further");
		SIMTEST_NEAR(Total, Pw.TankL, 1e-9, "every litre poured is in the tank");
		SIMTEST_CHECK(CanStart(G), "it starts with fuel in");
		G.bRunning = true;
		SIMTEST_CHECK(Run(Pw, G, 175, 60.0) == EGenEvent::None && G.bRunning, "it runs");
		SIMTEST_CHECK(G.FuelL < Pw.TankL, "and burns fuel");
		SIMTEST_CHECK(!CanStart(G, &Why), "it can't be started again while it runs");
		SIMTEST_CHECK(Run(Pw, G, Pw.RatedW + 500, 0.1) == EGenEvent::Overloaded && !G.bRunning, "overloaded, it trips and stops");
		G.bRunning = true;
		EGenEvent E = EGenEvent::None;
		for (int I = 0; I < 200000 && E == EGenEvent::None; ++I) E = Run(Pw, G, 175, 10.0);
		SIMTEST_CHECK(E == EGenEvent::RanDry && !G.bRunning && G.FuelL <= 0, "it runs dry and stops");
		SIMTEST_CHECK(Run(Pw, G, 175, 10.0) == EGenEvent::None, "stopped, nothing more happens");
	}
	{
		std::vector<Generator> Gens(2);
		Gens[0] = Generator{0, 0, 0, true, 3};
		Gens[1] = Generator{6000, 0, 0, true, 3};
		std::vector<Lamp> Ls;
		Ls.push_back(Lamp{1000, 0, 0, Tripod->Watts, true, false});     // 10 m from the first
		Ls.push_back(Lamp{0, 0, 0, Trolley->Watts, true, true});        // in a shed: its sockets
		Ls.push_back(Lamp{3000, 4000, 0, Under->Watts, true, false});   // out of both leads' reach
		Ls.push_back(Lamp{5000, 0, 0, Under->Watts, false, false});     // nearer the second, switched off
		std::vector<int> F = Feed(Pw, Ls, Gens);
		SIMTEST_CHECK(F[0] == 0, "a light within its lead's reach plugs into the generator");
		SIMTEST_CHECK(F[1] == FeedMains, "in the shed: the shed's sockets");
		SIMTEST_CHECK(F[2] == FeedNone, "out of reach of every lead: dark");
		SIMTEST_CHECK(F[3] == 1, "the nearer generator");
		std::vector<double> Ld = Loads(Ls, F, Gens.size());
		SIMTEST_NEAR(Ld[0], Tripod->Watts, 1e-9, "the first powers the tripod");
		SIMTEST_NEAR(Ld[1], 0.0, 1e-9, "a switched-off light draws nothing");
		Gens[0].bRunning = false;
		F = Feed(Pw, Ls, Gens);
		SIMTEST_CHECK(F[0] == FeedNone, "its generator stopped: dark (the other is out of reach)");
		Gens[0].bRunning = true;
		std::vector<Lamp> Many(Pw.Outlets + 1, Lamp{100, 0, 0, 10, true, false});
		F = Feed(Pw, Many, Gens);
		SIMTEST_CHECK(F.back() == FeedNone, "one light more than its outlets stays dark");
		SIMTEST_CHECK(F.front() == 0, "the first ones are plugged in");
	}
	{
		DeadIronSim::Json Bad;
		SIMTEST_CHECK(DeadIronSim::Json::Parse("{\"power\": {\"ratedW\": 0}}", Bad, &Err), "a bad block parses");
		SIMTEST_CHECK(!ReadPower(Bad, Pw, &Err), "and is refused");
	}
	return SimTest::Finish("lights_test");
}
