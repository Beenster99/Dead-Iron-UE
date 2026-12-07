// The jets out of the sandblaster, the spray guns, the oil can and the pressure washer, as particles
// (Source/DeadIron/Sim/Jet, drawn by Source/DeadIron/Jet/DIJetFx; Docs/Workshop.md). These were the blast
// and paint rooms' tests until the rooms went (1 Dec 2026); the jets stay.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

#include "Jet/Jet.h"
#include "Jet/Pile.h"
#include "simtest.h"

using namespace DeadIronJet;
using DeadIronSim::V3;

int main()
{
	SIMTEST_SECTION("The jets");
	{
		JetSurface S;
		S.bHit = true;
		S.At = V3(0, 60, 120);
		S.N = V3(0, -1, 0);
		S.Radius = 40;
		Jet G(EJet::Grit, 7);
		G.FloorZ = 0;
		int MostStreaks = 0;
		for (int I = 0; I < 60 * 3; ++I)
		{
			G.Step(1.0 / 60, V3(0, 0, 120), V3(0, 1, 0), true, S);
			MostStreaks = std::max(MostStreaks, G.Streaks());
		}
		SIMTEST_CHECK(G.Hits > 1500, "three seconds of grit meets the panel");
		SIMTEST_CHECK(G.Puffed > 150 && G.Puffs() > 20, "and comes off it as dust");
		SIMTEST_CHECK(MostStreaks > 20 && MostStreaks <= G.T.MaxStreaks, "a stream of streaks, never more than the cap");
		SIMTEST_CHECK(G.Puffs() <= G.T.MaxPuffs, "never more dust than the cap");
		// (The person, 0.9.0 and 1 Dec 2026: "super fine spray, not great globs".)
		for (const JetTuning& Fine : {JetTuning::Grit(), JetTuning::Paint()})
		{
			SIMTEST_CHECK(Fine.Size <= 0.15, "grit and droplets a millimetre or so across");
			SIMTEST_CHECK(Fine.PuffSize <= 1.5 && Fine.PuffSize + Fine.PuffGrow * Fine.PuffLife <= 32.0, "dust and mist in small wisps, never great globs");
		}
		bool bPast = false, bDustFront = true;
		for (const Bit& B : G.Bits())
		{
			if (B.Kind == EBit::Streak && B.P.y > 62) bPast = true;
			if (B.Kind == EBit::Dust && B.P.y > 61) bDustFront = false;
			if (B.Kind == EBit::Dust && B.P.z < 0) bDustFront = false;
		}
		SIMTEST_CHECK(!bPast, "no grit goes through the panel");
		SIMTEST_CHECK(bDustFront, "the dust stays on the near side and above the floor");
		// (The person, 0.11.0: "no dust or air pushing dust (as per the movie)".)
		int Haze = 0, Blown = 0;
		bool bHazeFront = true;
		for (const Bit& B : G.Bits())
			if (B.Kind == EBit::Haze)
			{
				++Haze;
				if (std::hypot(B.P.x, B.P.z - 120) > 40) ++Blown;
				if (B.P.y > 61) bHazeFront = false;
			}
		SIMTEST_CHECK(Haze > 15, "the blast raises a haze of dust");
		SIMTEST_CHECK(Blown > 5, "blown out along the panel by the air, past where the grit lands");
		SIMTEST_CHECK(bHazeFront, "and never through it");
		{
			Jet A(EJet::Grit, 5);
			A.FloorZ = 0;
			JetSurface None;
			// A dust puff hanging in the stream's way is pushed on by the air.
			for (int I = 0; I < 30; ++I) A.Step(1.0 / 60, V3(0, 0, 120), V3(0, 1, 0), true, None);
			SIMTEST_CHECK(A.T.AirPush > 500 && A.T.HazeLife > 2.5, "the air pushes what's in its stream, and the haze hangs a few seconds");
		}
		// Off the trigger: it all comes down and fades.
		for (int I = 0; I < 60 * 6; ++I) G.Step(1.0 / 60, V3(0, 0, 120), V3(0, 1, 0), false, S);
		SIMTEST_CHECK(G.Idle(), "six seconds after the trigger's let go, nothing's left in the air");

		Jet P(EJet::Paint, 3);
		for (int I = 0; I < 60 * 2; ++I) P.Step(1.0 / 60, V3(0, 0, 120), V3(0, 1, 0), true, S);
		SIMTEST_CHECK(P.Hits > 500, "the paint fan lands on the panel");
		int Mist = 0;
		for (const Bit& B : P.Bits()) Mist += B.Kind == EBit::Mist;
		SIMTEST_CHECK(Mist > 5, "with a little mist coming back off it");
		// Nothing in front: it flies out to its reach and no further.
		Jet F(EJet::Paint, 5);
		double Furthest = 0;
		for (int I = 0; I < 60; ++I)
		{
			F.Step(1.0 / 60, V3(0, 0, 120), V3(0, 1, 0), true, JetSurface());
			for (const Bit& B : F.Bits()) Furthest = std::fmax(Furthest, B.P.y);
		}
		SIMTEST_CHECK(F.Hits == 0 && Furthest < F.T.Reach * 1.25, "with nothing in front it fades out at its reach");
		// Same seed, same jet.
		Jet A(EJet::Grit, 11), B(EJet::Grit, 11);
		for (int I = 0; I < 30; ++I)
		{
			A.Step(1.0 / 60, V3(0, 0, 120), V3(0, 1, 0), true, S);
			B.Step(1.0 / 60, V3(0, 0, 120), V3(0, 1, 0), true, S);
		}
		SIMTEST_CHECK(A.Bits().size() == B.Bits().size() && A.Hits == B.Hits, "the same seed throws the same jet");
		SIMTEST_NEAR(JetTuning::Grit().Gravity, 49.0, 1e-9, "grit and paint fly as before");
		SIMTEST_NEAR(JetTuning::Paint().Gravity, 49.0, 1e-9, "paint too");

		// The penetrating oil can (the person, 1 Dec 2026: "squirt oil from the nozzle"): a thin jet out of
		// its straw that lands on what it's aimed at, and droops when it meets nothing.
		Jet O(EJet::Oil, 9);
		O.FloorZ = 0;
		int MostOil = 0;
		for (int I = 0; I < 60; ++I)
		{
			O.Step(1.0 / 60, V3(0, 0, 120), V3(0, 1, 0), true, S);
			MostOil = std::max(MostOil, O.Streaks());
		}
		SIMTEST_CHECK(O.Kind() == EJet::Oil, "an oil jet");
		SIMTEST_CHECK(MostOil > 10 && MostOil <= O.T.MaxStreaks, "a second held: a stream of drops in the air");
		SIMTEST_CHECK(O.Hits > 60, "the oil lands on what it's aimed at");
		bool bOilPast = false;
		for (const Bit& Bt : O.Bits())
			if (Bt.Kind == EBit::Streak && Bt.P.y > 62) bOilPast = true;
		SIMTEST_CHECK(!bOilPast, "and sticks there: none goes through");
		SIMTEST_CHECK(O.T.Cone < JetTuning::Paint().Cone && O.T.Cone < JetTuning::Grit().Cone, "a thin jet, narrower than the spray gun's fan");
		Jet Od(EJet::Oil, 13);
		double Lowest = 1e9, OilFurthest = 0;
		for (int I = 0; I < 30; ++I)
		{
			Od.Step(1.0 / 60, V3(0, 0, 120), V3(0, 1, 0), true, JetSurface());
			for (const Bit& Bt : Od.Bits())
			{
				Lowest = std::fmin(Lowest, Bt.P.z);
				OilFurthest = std::fmax(OilFurthest, Bt.P.y);
			}
		}
		SIMTEST_CHECK(Lowest < 117.0, "with nothing in front the oil droops as it goes (it isn't grit)");
		SIMTEST_CHECK(OilFurthest > 40.0 && OilFurthest < Od.T.Reach * 1.25, "it reaches out about a metre, no further");
		for (int I = 0; I < 60 * 2; ++I) O.Step(1.0 / 60, V3(0, 0, 120), V3(0, 1, 0), false, S);
		SIMTEST_CHECK(O.Idle(), "let go, it's all landed in two seconds");
	}
	SIMTEST_SECTION("What comes off piles up under the part");
	{
		// Ten seconds' blast at a part held at 1.5 m: about 600 grit streaks a second meet it.
		Pile P(3);
		const V3 At(10, 20, 150);
		for (int I = 0; I < 600; ++I) P.Drop(EPile::Grit, At, 0.0, 10, 0.62, 0.57, 0.49, 0.8);
		SIMTEST_NEAR(P.Total(), 600 * 10 * Pile::GritPerHit, 1e-6, "every hit's grit lands");
		double Top = 0, Far = 0, Wx = 0, Wy = 0;
		bool bOnFloor = true, bRusty = true;
		for (const Heap& H : P.Heaps())
		{
			Top = std::max(Top, H.Height());
			Far = std::max(Far, std::hypot(H.At.x - At.x, H.At.y - At.y));
			Wx += H.At.x * H.Amount;
			Wy += H.At.y * H.Amount;
			bOnFloor = bOnFloor && std::fabs(H.At.z) < 1e-9;
			bRusty = bRusty && H.R > H.B + 0.1;
		}
		Wx /= P.Total();
		Wy /= P.Total();
		SIMTEST_CHECK(bOnFloor, "on the floor");
		SIMTEST_CHECK(std::hypot(Wx - At.x, Wy - At.y) < 4.0, "heaped under where it hit");
		SIMTEST_CHECK(Top > 1.0 && Top <= Pile::MaxHeight + 1e-9, "a mound, never higher than it can stand");
		SIMTEST_CHECK(Far < 70.0, "not strewn across the shed");
		SIMTEST_CHECK(int(P.Heaps().size()) > 20, "a spreading mound, not one spike");
		SIMTEST_CHECK(bRusty, "rusty grit: red-brown");

		Pile S(4);
		for (int I = 0; I < 600; ++I) S.Drop(EPile::Overspray, At, 0.0, 10, 0.1, 0.3, 0.8);
		SIMTEST_CHECK(S.Total() < P.Total() * 0.2, "overspray is a dusting next to the grit");
		bool bBlue = true;
		for (const Heap& H : S.Heaps()) bBlue = bBlue && H.B > H.R;
		SIMTEST_CHECK(bBlue, "in the paint's colour");

		P.Taken();
		for (int I = 0; I < 60; ++I) P.Step(1.0);
		SIMTEST_CHECK(!P.Heaps().empty(), "still there after a minute");
		double Before = P.Total();
		for (int I = 0; I < 60 * 3; ++I) P.Step(1.0);
		SIMTEST_CHECK(P.Total() < Before, "left alone, it goes down");
		for (int I = 0; I < 60 * 6; ++I) P.Step(1.0);
		SIMTEST_CHECK(P.Heaps().empty(), "and is gone (swept away) in under ten minutes");

		Pile Big(5);
		for (int I = 0; I < 4000; ++I) Big.Drop(EPile::Grit, V3(I % 400 * 7.0, I / 400 * 40.0, 100), 0.0, 5, 0.6, 0.5, 0.4);
		SIMTEST_CHECK(int(Big.Heaps().size()) <= Pile::MaxHeaps, "never more heaps than the cap");

		// (0.10.0: grit scattered beside the work lay at the height of the floor under the hit.) Each
		// landing lies on the ground where it falls: here a step down 20 cm at x = 0 under the hit.
		Pile Step(6);
		Step.GroundAt = [](double X, double, double& Z) { Z = X < 0 ? 0.0 : -20.0; return true; };
		for (int I = 0; I < 300; ++I) Step.Drop(EPile::Grit, V3(0, 0, 60), 0.0, 12, 0.6, 0.5, 0.4);
		bool bOnIt = true, bLow = false, bHigh = false;
		for (const Heap& H : Step.Heaps())
		{
			const double Want = H.At.x < 0 ? 0.0 : -20.0;
			bOnIt = bOnIt && std::fabs(H.At.z - Want) < 1e-9;
			bLow = bLow || H.At.z < -10;
			bHigh = bHigh || H.At.z > -10;
		}
		SIMTEST_CHECK(bOnIt && bLow && bHigh, "each heap lies on the ground at its own square, both sides of a step");
	}
	SIMTEST_SECTION("Dust and overspray drawn as a fine speckle, not globs");
	{
		// (0.9.0: coin-sized domes full of holes, in a grid. The person: "super fine spray - not great globs".)
		SIMTEST_CHECK(Pile::Speck <= 0.3, "a speck is a few millimetres across at most");
		SIMTEST_CHECK(Pile::Speck * 10.0 <= Pile::Cell, "many specks to a heap, not one blob");
		SIMTEST_CHECK(Pile::MostCover < 0.95, "never a solid sheet: floor shows between the specks");
		SIMTEST_CHECK(Pile::DrawLift < 0.2, "lies flat on the floor, no mound");
		Heap H;
		H.Amount = 0.01;
		SIMTEST_CHECK(H.Cover() > 0.0 && H.Cover() < 0.02, "a trace of dust is a few specks");
		H.Amount = 50;
		SIMTEST_CHECK(H.Cover() > 0.8 && H.Cover() <= Pile::MostCover, "a heap is dense with them");
		SIMTEST_CHECK(H.Radius() > Pile::Cell * 0.75, "each disc overlaps its neighbours (no grid)");
		std::ifstream InPy("Tools/jet/ue_jet.py");
		const std::string Py((std::istreambuf_iterator<char>(InPy)), std::istreambuf_iterator<char>());
		char Want[64];
		std::snprintf(Want, sizeof(Want), "float speck = %.1f;", Pile::Speck);
		SIMTEST_CHECK(Py.find(Want) != std::string::npos, "M_JetPile draws specks this size (Tools/jet/ue_jet.py)");
		std::ifstream InFx("Source/DeadIron/Workshop/DISprayFx.cpp");
		const std::string Fx((std::istreambuf_iterator<char>(InFx)), std::istreambuf_iterator<char>());
		SIMTEST_CHECK(Fx.find("BasicShapes/Plane") != std::string::npos && Fx.find("BasicShapes/Sphere") == std::string::npos, "drawn flat on a plane, never as domes (Workshop/DISprayFx)");
	}
	return SimTest::Finish("jet_test");
}
