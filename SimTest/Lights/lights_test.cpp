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
	SIMTEST_CHECK(T.Kinds.size() == 2, "two kinds of light (the wheeled flood went: the tripod does its job; the person, 2026-12-03)");
	const Kind* Tripod = T.Find("tripod");
	const Kind* Under = T.Find("under");
	SIMTEST_CHECK(Tripod && Under && !T.Find("trolley"), "the tripod and the under-vehicle light");
	if (!Tripod || !Under) return SimTest::Finish("lights_test");
	// (An FName can hand a kind back as "Trolley": 0.4.0's trolley never stood.)
	SIMTEST_CHECK(T.Find("Tripod") == Tripod && T.Find("UNDER") == Under && !T.Find("tripods"), "a kind is found whatever its case");

	SIMTEST_SECTION("60 fps budget");
	const std::vector<std::string> Over = Budget(T);
	for (const std::string& S : Over) std::printf("       %s\n", S.c_str());
	SIMTEST_CHECK(Over.empty(), "at most 3 shadow-casting lights, 20 m reach, 12,000 lm each");
	Table Greedy = T;
	Greedy.Kinds.push_back(*Tripod);
	Greedy.Kinds.back().Id = "fourth";
	SIMTEST_CHECK(!Budget(Greedy).empty(), "more shadow-casting lamps break the budget (a tripod has two)");
	Greedy = T;
	Greedy.Kinds[0].RadiusCm = 5000;
	SIMTEST_CHECK(!Budget(Greedy).empty(), "a light reaching 50 m breaks the budget");

	SIMTEST_SECTION("Pushing");
	const Pose Me{100, 200, 90};
	const Pose Want = HeldAt(Me, Tripod->HoldCm);
	SIMTEST_NEAR(Want.X, 100, 1e-6, "held straight ahead (x)");
	SIMTEST_NEAR(Want.Y, 200 + Tripod->HoldCm, 1e-6, "held straight ahead (y)");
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
	SIMTEST_CHECK(Tripod->Slides(), "the wheel pushes the stands nearer or further too (every held thing: Docs/Gear.md)");
	SIMTEST_CHECK(Under->Slides(), "the under light slides");
	SIMTEST_NEAR(Slide(*Under, Under->HoldCm, 2), Under->HoldCm + 2 * SlideStepCm, 1e-9, "two notches slide it 40 cm further");
	SIMTEST_NEAR(Slide(*Under, Under->HoldCm, 100), Under->SlideMaxCm, 1e-9, "no further than its reach");
	SIMTEST_CHECK(Under->SlideMaxCm >= 200, "slides 2 m out: past a truck's middle from her side");

	SIMTEST_SECTION("The tall tripod: mast, aim, switch, fold");
	SIMTEST_CHECK(Tripod->HasMast() && Tripod->bSwitchBox && Tripod->bPacks && Tripod->LampCount() == 2, "the tripod has a mast, a switch box, folds up, and two lamps");
	SIMTEST_CHECK(!Under->HasMast() && !Under->bPacks && Under->LampCount() == 1, "the under light has none of that");
	SIMTEST_NEAR(Mast(*Tripod, 0, 1), Tripod->MastStepCm, 1e-9, "a wheel notch on the column raises the lamps a step");
	SIMTEST_NEAR(Mast(*Tripod, 0, 100), Tripod->MastMaxCm, 1e-9, "no higher than its top");
	SIMTEST_NEAR(Mast(*Tripod, 0, -100), Tripod->MastMinCm, 1e-9, "no lower than its bottom");
	SIMTEST_CHECK(Tripod->MastMaxCm - Tripod->MastMinCm >= 60, "the lamps travel 60 cm or more");
	{
		Aim A{0, Tripod->TiltStart};
		A = Drag(*Tripod, A, 100, 0);
		SIMTEST_NEAR(A.Pan, 100 * Tripod->AimDegPerCount, 1e-9, "the mouse moved right turns the lamps right");
		SIMTEST_NEAR(A.Tilt, Tripod->TiltStart, 1e-9, "and leaves their tilt");
		A = Drag(*Tripod, A, 0, 50);
		SIMTEST_NEAR(A.Tilt, Tripod->TiltStart + 50 * Tripod->AimDegPerCount, 1e-9, "the mouse moved up tilts them up");
		A = Drag(*Tripod, A, 1e6, -1e6);
		SIMTEST_CHECK(A.Pan == Tripod->PanMax && A.Tilt == Tripod->TiltMin, "kept to their ranges");
	}
	SIMTEST_CHECK(ZoneAt(*Tripod, true, 0, 0, 190) == EZone::Lamps, "a look at the lamps aims them");
	SIMTEST_CHECK(ZoneAt(*Tripod, false, 4, 30, 112) == EZone::Switch, "a look at the red switch switches it");
	SIMTEST_CHECK(ZoneAt(*Tripod, false, 30, 4, 136) == EZone::Knob, "a look at the clamp knob folds it");
	SIMTEST_CHECK(ZoneAt(*Tripod, false, 40, 40, 160) == EZone::Mast, "a look at the column is for the wheel");
	SIMTEST_CHECK(ZoneAt(*Tripod, false, 90, 90, 30) == EZone::Stand, "a look at its legs picks it up");
	SIMTEST_CHECK(ZoneAt(*Under, true, 0, 0, 5) == EZone::Lamps && ZoneAt(*Under, false, 0, 0, 100) == EZone::Stand, "a light with no mast has only lamps and stand");
	SIMTEST_CHECK(Tripod->Hook[2] >= 50, "its plug hangs on the mast, well off the floor");
	SIMTEST_CHECK(Tripod->OuterCone - Tripod->InnerCone >= 40, "a soft edge to its beams (the person: a diffused arc, not a clear line)");

	SIMTEST_SECTION("Under a truck");
	SIMTEST_CHECK(FitsUnder(*Under, 30), "the under light goes under 30 cm of clearance");
	// A click picks a light up unless it is on a lamp head with power to switch (0.7.1: the under light
	// couldn't be picked up, only said it had no power).
	SIMTEST_CHECK(!ClickSwitches(*Under, false, true), "the under light, unplugged: a click picks it up");
	SIMTEST_CHECK(!ClickSwitches(*Under, true, true), "the under light, plugged in: a click still picks it up (E switches it)");
	SIMTEST_CHECK(!ClickSwitches(*Tripod, false, true), "a tripod's lamp head with no power: a click picks it up");
	SIMTEST_CHECK(!ClickSwitches(*Tripod, true, true), "a tripod's lamps never switch it: its red switch does");
	SIMTEST_CHECK(!ClickSwitches(*Tripod, true, false), "a light's stand: a click picks it up");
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
		SIMTEST_CHECK(S && S->size() == 2, (M + ": two lights stand in its shed").c_str());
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
	SIMTEST_CHECK(Pw.GeneratorProp == "small_generator", "the small generator is the shed's small_generator prop (our own model)");
	SIMTEST_CHECK(Pw.Kinds.size() == 2 && Pw.Kinds[0].Id == "small" && Pw.KindById("field") == 1, "two kinds: the small generator and the field generator");
	SIMTEST_CHECK(Pw.KindOfProp("field_generator") == 1 && Pw.KindOfProp("small_generator") == 0 && Pw.KindOfProp("portable_generator") == -1,
		"each kind is found by its prop");
	if (Pw.Kinds.size() == 2)
	{
		const GenKind& Field = Pw.Kinds[1];
		SIMTEST_CHECK(Field.RatedW >= 2 * Pw.RatedW && Field.TankL > Pw.TankL, "the field generator is the bigger: more power, a bigger tank");
		Generator G;
		G.Kind = 1;
		SIMTEST_NEAR(Pour(Pw, G, 100.0, 1000.0), Field.TankL, 1e-9, "its tank fills to its own size");
		G.bRunning = true;
		SIMTEST_CHECK(Run(Pw, G, Pw.RatedW + 500, 1.0) == EGenEvent::None && G.bRunning, "it carries more than the small one's rated load");
		SIMTEST_CHECK(Run(Pw, G, Field.RatedW + 1, 1.0) == EGenEvent::Overloaded, "and trips past its own");
		SIMTEST_CHECK(BurnLph(Field, 0) == Field.IdleLph && BurnLph(Field, Field.RatedW) == Field.FullLph, "it burns by its own numbers");
	}
	SIMTEST_CHECK(Tripod->Watts + Under->Watts <= Pw.RatedW, "the generator runs both lights");
	SIMTEST_CHECK(Pw.Outlets >= 2 && Pw.Kind(0).Outlets == Pw.Outlets, "with an outlet for each (a couple of plugs on it: the person, 2026-12-03)");
	SIMTEST_NEAR(BurnLph(Pw, 0), Pw.IdleLph, 1e-9, "idling burns the idle rate");
	SIMTEST_NEAR(BurnLph(Pw, Pw.RatedW * 4), Pw.FullLph, 1e-9, "never more than the full rate");
	SIMTEST_CHECK(BurnLph(Pw, 175) > BurnLph(Pw, 0), "more for more load");
	{
		const double Hours = Pw.TankL / BurnLph(Pw, Tripod->Watts + Under->Watts + 100.0);
		std::printf("       a full tank runs both lights and 100 W more %.1f hours\n", Hours);
		SIMTEST_CHECK(Hours >= 6.0 && Hours <= 30.0, "a full tank sees a night's work through, but not a week's");
	}
	{
		Generator G;
		std::string Why;
		SIMTEST_CHECK(!CanStart(Pw, G, &Why) && Why.find("petrol") != std::string::npos, "it won't start dry, and says to fill it with petrol");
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
	SIMTEST_SECTION("Like a real one: petrol, oil, its switch and starter (the person, 2026-12-03)");
	SIMTEST_CHECK(Pw.Fuel == "petrol" && Pw.OilKind == "engineOil", "petrol in its tank, engine oil in its sump");
	for (const GenKind& K : Pw.Kinds)
	{
		const std::string N = " (" + K.Id + ")";
		SIMTEST_CHECK(int(K.Points.Outlets.size()) == K.Outlets && K.Outlets >= 2, (std::string("a point on its model for each outlet") + N).c_str());
		SIMTEST_CHECK(K.Points.Start.Z > 0 && K.Points.Switch.Z > 0 && K.Points.Fuel.Y > K.Points.Start.Y, (std::string("its switch and button on its front, its filler on top") + N).c_str());
		Generator G;
		G.Kind = int(&K - &Pw.Kinds[0]);
		G.OilL = 0;
		G.FuelL = K.TankL;
		std::string Why;
		SIMTEST_CHECK(!CanCrank(Pw, G, &Why) && Why.find("oil") != std::string::npos, (std::string("with no oil it won't turn over: the low-oil light") + N).c_str());
		SIMTEST_NEAR(PourOil(Pw, G, 5.0, 100.0), K.OilL, 1e-9, (std::string("its sump fills to its own size") + N).c_str());
		G.bSwitchOn = false;
		SIMTEST_CHECK(!CanCrank(Pw, G, &Why) && Why.find("switch") != std::string::npos, (std::string("its engine switch off: the button does nothing") + N).c_str());
		G.bSwitchOn = true;
		SIMTEST_CHECK(CanStart(Pw, G), (std::string("switched on, oil and petrol in: it can be started") + N).c_str());
		SIMTEST_NEAR(CatchChance(Pw, G), K.CatchCold, 1e-9, (std::string("cold, it catches at its cold chance") + N).c_str());
		SIMTEST_CHECK(K.CatchCold < 1.0, (std::string("so it sometimes doesn't start first time") + N).c_str());
		SIMTEST_CHECK(!Crank(Pw, G, 0.999) && !G.bRunning && G.Tries == 1, (std::string("a turn that doesn't catch: still stopped, one try counted") + N).c_str());
		SIMTEST_CHECK(CatchChance(Pw, G) > K.CatchCold, (std::string("the next try is likelier") + N).c_str());
		int Presses = 1;
		while (!G.bRunning && Presses < 20)
		{
			Crank(Pw, G, 0.999);
			++Presses;
		}
		SIMTEST_CHECK(G.bRunning && Presses <= 4, (std::string("it always goes in a few tries") + N).c_str());
		for (int I = 0; I < 60; ++I) Run(Pw, G, 100, 5.0);
		SIMTEST_NEAR(G.Warm, 1.0, 1e-9, (std::string("run a few minutes, it is warm") + N).c_str());
		SIMTEST_CHECK(G.OilL < K.OilL, (std::string("and burns a little oil") + N).c_str());
		G.bSwitchOn = false;
		SIMTEST_CHECK(Run(Pw, G, 100, 0.2) == EGenEvent::None && !G.bRunning, (std::string("switched off, it stops") + N).c_str());
		G.bSwitchOn = true;
		SIMTEST_CHECK(CatchChance(Pw, G) >= K.CatchWarm - 1e-9, (std::string("warm, it catches at its warm chance") + N).c_str());
		for (int I = 0; I < 200; ++I) Run(Pw, G, 0, 10.0);
		SIMTEST_CHECK(G.Warm == 0.0, (std::string("stopped a while, it is cold again") + N).c_str());
		G.FuelL = 0;
		SIMTEST_CHECK(CatchChance(Pw, G) == 0.0 && !Crank(Pw, G, 0.0) && G.Tries == 0, (std::string("dry, it turns over but never catches") + N).c_str());
		G.FuelL = K.TankL;
		SIMTEST_CHECK(Crank(Pw, G, 0.0), (std::string("and goes again with petrol") + N).c_str());
		G.OilL = K.OilMinL + 0.0005;
		EGenEvent E = EGenEvent::None;
		for (int I = 0; I < 100000 && E == EGenEvent::None; ++I) E = Run(Pw, G, 0, 10.0);
		SIMTEST_CHECK(E == EGenEvent::LowOil && !G.bRunning, (std::string("its oil burnt under the cut-out's level, it stops") + N).c_str());
	}
	{
		// Each kind's outlets: the field generator has more than the small one.
		std::vector<Lamp> Three(3, Lamp{6100, 0, 0, 10, true, Plug{EPlugAt::Generator, 0}});
		Three.back().P = Plug{EPlugAt::Coiled, -1};
		SIMTEST_CHECK(!CanPlug(Pw, Three, 2, EPlugAt::Generator, 0, 6000, 0, 0, nullptr, Pw.Kind(0).Outlets), "a third plug: the small one's two outlets are in use");
		SIMTEST_CHECK(CanPlug(Pw, Three, 2, EPlugAt::Generator, 0, 6000, 0, 0, nullptr, Pw.Kind(1).Outlets), "the field generator takes it");
	}
	SIMTEST_SECTION("Plugs: wall sockets and the generator's outlets");
	SIMTEST_CHECK(Pw.SocketOutlets == 2, "a wall socket is a double socket");
	SIMTEST_CHECK(Pw.CableCm >= 1000 && Pw.CableCm <= 5000, "a lead of 10 to 50 m");
	{
		std::vector<WallSocket> Sockets(1);
		Sockets[0] = WallSocket{0, 0, 120};
		std::vector<Generator> Gens(1);
		Gens[0] = Generator{6000, 0, 0, true, 3};
		std::vector<Lamp> Ls(5);
		Ls[0] = Lamp{500, 0, 0, Tripod->Watts, true, Plug{EPlugAt::Wall, 0}};
		Ls[1] = Lamp{5000, 0, 0, Tripod->Watts, true, Plug{EPlugAt::Generator, 0}};
		Ls[2] = Lamp{1000, 1000, 0, Under->Watts, true, Plug{EPlugAt::Coiled, -1}};
		Ls[3] = Lamp{200, 0, 0, Under->Watts, false, Plug{EPlugAt::Hand, -1}};
		Ls[4] = Lamp{5500, 0, 0, Under->Watts, false, Plug{EPlugAt::Generator, 0}};
		std::vector<Fed> F = Feed(Pw, Ls, Sockets, Gens);
		SIMTEST_CHECK(F[0].bPowered && F[0].Generator == -1 && !F[0].bPulledOut, "in a wall socket: mains power");
		SIMTEST_CHECK(F[1].bPowered && F[1].Generator == 0, "in the running generator: power from it");
		SIMTEST_CHECK(!F[2].bPowered && !F[2].bPulledOut, "its plug coiled at its foot: no power");
		SIMTEST_CHECK(!F[3].bPowered, "its plug in someone's hand: no power");
		std::vector<double> Ld = Loads(Ls, F, Gens.size());
		SIMTEST_NEAR(Ld[0], Tripod->Watts, 1e-9, "the generator powers only the lights switched on in it");
		SIMTEST_CHECK(Plugged(F, Gens.size())[0] == 2, "two plugs in its outlets");
		Gens[0].bRunning = false;
		F = Feed(Pw, Ls, Sockets, Gens);
		SIMTEST_CHECK(!F[1].bPowered && F[1].Generator == 0 && !F[1].bPulledOut, "the generator stopped: still plugged in, no power");
		SIMTEST_CHECK(F[0].bPowered, "the wall socket keeps its power");
		Gens[0].bRunning = true;
		// Pushed (or the generator carried) out of the lead's reach, the plug is pulled out.
		Ls[0].X = Pw.CableCm + 600;
		Ls[1].X = 6000 + Pw.CableCm + 600;
		F = Feed(Pw, Ls, Sockets, Gens);
		SIMTEST_CHECK(F[0].bPulledOut && !F[0].bPowered, "pushed out of its lead's reach of the wall socket: pulled out");
		SIMTEST_CHECK(F[1].bPulledOut && !F[1].bPowered, "and of the generator");
		Ls[0].X = 500;
		Ls[1].X = 5000;

		std::string Why;
		SIMTEST_CHECK(Reaches(Pw, 0, 0, 0, Pw.CableCm - 1, 0, 0) && !Reaches(Pw, 0, 0, 0, Pw.CableCm + 1, 0, 0), "a lead reaches its length and no further");
		SIMTEST_CHECK(CanPlug(Pw, Ls, 2, EPlugAt::Wall, 0, 0, 0, 120, &Why), "the third plugs into the socket's other outlet");
		std::vector<Lamp> Full = Ls;
		Full[3].P = Plug{EPlugAt::Wall, 0};
		SIMTEST_CHECK(!CanPlug(Pw, Full, 2, EPlugAt::Wall, 0, 0, 0, 120, &Why) && Why.find("in use") != std::string::npos,
			"a third plug into a double socket: both in use");
		SIMTEST_CHECK(CanPlug(Pw, Full, 0, EPlugAt::Wall, 0, 0, 0, 120), "a light's own plug doesn't count against it");
		SIMTEST_CHECK(!CanPlug(Pw, Ls, 2, EPlugAt::Wall, 0, Pw.CableCm + 2000, 0, 120, &Why) && Why.find("reach") != std::string::npos,
			"a socket out of the lead's reach: it won't reach");
		std::vector<Lamp> Many(Pw.Outlets + 1, Lamp{6100, 0, 0, 10, true, Plug{EPlugAt::Generator, 0}});
		Many.back().P = Plug{EPlugAt::Coiled, -1};
		SIMTEST_CHECK(!CanPlug(Pw, Many, Many.size() - 1, EPlugAt::Generator, 0, 6000, 0, 0, &Why) && Why.find("every outlet") != std::string::npos,
			"one plug more than the generator's outlets: every outlet in use");
		Many.pop_back();
		Many.pop_back();
		Many.push_back(Lamp{6100, 0, 0, 10, true, Plug{EPlugAt::Coiled, -1}});
		SIMTEST_CHECK(CanPlug(Pw, Many, Many.size() - 1, EPlugAt::Generator, 0, 6000, 0, 0), "with one free, it goes in");
	}
	SIMTEST_SECTION("Wall sockets in each shed (placed.json \"sockets\")");
	for (const char* Map : {"/Game/Maps/Yard", "/Game/Maps/Estate"})
	{
		const std::string M(Map);
		const std::vector<SocketSpot>* So = P.SocketsOf(Map);
		const ShedBox* B = P.ShedOf(Map);
		const std::vector<Spot>* S = P.Of(Map);
		SIMTEST_CHECK(So && So->size() >= 2, (M + ": double sockets on its shed's walls").c_str());
		if (!So || !B || !S) continue;
		bool bIn = true, bReach = true, bHigh = true;
		for (const SocketSpot& K : *So)
		{
			// (Its face, a few cm out from the wall it's on.)
			const double A = K.Yaw * 3.14159265358979 / 180.0;
			bIn = bIn && B->Inside(K.X + 5.0 * std::cos(A), K.Y + 5.0 * std::sin(A), K.Z);
			const double Up = K.Z - (B->OZ + B->Floor);
			bHigh = bHigh && Up > 60 && Up < 200;
		}
		// Every light, where it starts, can reach a socket.
		for (const Spot& Sp : *S)
		{
			bool bAny = false;
			for (const SocketSpot& K : *So) bAny = bAny || Reaches(Pw, Sp.X, Sp.Y, Sp.Z + 50, K.X, K.Y, K.Z);
			bReach = bReach && bAny;
		}
		SIMTEST_CHECK(bIn, (M + ": every socket is inside the shed").c_str());
		SIMTEST_CHECK(bHigh, (M + ": at a hand's height off the floor").c_str());
		SIMTEST_CHECK(bReach, (M + ": every light's lead reaches a socket from where it starts").c_str());
	}
	{
		DeadIronSim::Json Bad;
		SIMTEST_CHECK(DeadIronSim::Json::Parse("{\"power\": {\"ratedW\": 0}}", Bad, &Err), "a bad block parses");
		SIMTEST_CHECK(!ReadPower(Bad, Pw, &Err), "and is refused");
	}
	return SimTest::Finish("lights_test");
}
