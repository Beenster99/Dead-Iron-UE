// Dent and bend repair (Source/DeadIron/Sim/Repair, Docs/Repair.md): the one rule is that work only
// ever makes a part better. Every dent on a real Ranger door taps out to nothing and never grows; the
// chips stay; tapping in time is quicker; held taps are steady; a bent bumper and a bent track rod come
// straight and never go past it; a bent rod pulls her off a straight line until it is straightened;
// straight parts are worth more.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Condition/Condition.h"
#include "Condition/Damage.h"
#include "Repair/Repair.h"
#include "Vehicle/GridTerrain.h"
#include "Vehicle/SimJson.h"
#include "Vehicle/Truck.h"
#include "Workshop/Finish.h"
#include "Workshop/Glb.h"
#include "Workshop/PartsRegister.h"
#include "simtest.h"

using namespace DeadIronRepair;
using DeadIronCondition::PartDent;
using DeadIronCondition::PartGeom;
using DeadIronSim::V3;
using DeadIronWorkshop::PartFinish;

namespace
{
bool LoadGeom(const DeadIronWorkshop::Register& R, const std::string& Id, PartGeom& G)
{
	const DeadIronWorkshop::Place* P = R.Find(Id);
	std::vector<DeadIronWorkshop::GlbPrimitive> Prims;
	if (!P || !DeadIronWorkshop::ReadGlb("Data/Vehicles/" + R.Kind + "/parts/" + Id + ".glb", Prims)) return false;
	G = PartGeom();
	G.Id = Id;
	G.Pivot = P->Pivot;
	for (const auto& Pr : Prims)
	{
		const uint32_t Base = uint32_t(G.Pos.size());
		G.Pos.insert(G.Pos.end(), Pr.Pos.begin(), Pr.Pos.end());
		for (size_t i = 0; i + 2 < Pr.Idx.size(); i += 3)
		{
			for (int k = 0; k < 3; k++) G.Idx.push_back(Base + Pr.Idx[i + size_t(k)]);
			G.Painted.push_back(Pr.Material == "paint");
		}
	}
	G.Bound();
	return !G.Idx.empty();
}

} // namespace

int main()
{
	std::string Err;
	const RepairTuning& T = Tune();
	DeadIronWorkshop::Register Ranger;
	SIMTEST_CHECK(Ranger.LoadFile("Data/Vehicles/ranger/vehicle.json", &Err), ("the Ranger's parts load " + Err).c_str());

	SIMTEST_SECTION("R1: every dent on a Ranger door taps out to nothing, and never grows");
	PartGeom Door;
	SIMTEST_CHECK(LoadGeom(Ranger, "doorL", Door), "her left door's shape loads");
	{
		// An old wreck's dents, all put on the door (several seeds, so it has a good few).
		PartFinish F;
		for (int Seed = 1; Seed < 40 && F.Dents.size() < 5; Seed++)
		{
			const auto Dealt = DeadIronCondition::DealWreck({Door}, 1.0, Seed);
			for (const PartDent& D : Dealt[0]) DeadIronCondition::AddDent(F, D);
		}
		SIMTEST_CHECK(F.Dents.size() >= 4, "the test door has four or more dents");
		const size_t Had = F.Dents.size();
		std::vector<double> Chips;
		for (const PartDent& D : F.Dents) Chips.push_back(D.Chip);
		const double Start = DentLeft(F);
		bool bNeverGrew = true, bNeverChips = true, bToneRises = true;
		int Taps = 0, Dings = 0;
		bool bDone = false;
		// Tap the middle of whatever dent is deepest, as a player following the marks would.
		while (!bDone && Taps < 400)
		{
			size_t Worst = 0;
			for (size_t i = 0; i < F.Dents.size(); i++)
				if (F.Dents[i].Depth > F.Dents[Worst].Depth) Worst = i;
			const V3 At = F.Dents[Worst].At;
			const double Before = F.Dents[Worst].Depth, LeftBefore = DentLeft(F);
			std::vector<double> Each;
			for (const PartDent& D : F.Dents) Each.push_back(D.Depth);
			const TapResult R = Tap(F, At, 1.0);
			Taps++;
			bNeverGrew &= DentLeft(F) <= LeftBefore + 1e-12;
			for (size_t i = 0; i < F.Dents.size() && i < Each.size(); i++) bNeverGrew &= F.Dents[i].Depth <= Each[i] + 1e-12;
			bToneRises &= R.bHit && std::fabs(R.Tone - ToneOf(Before)) < 1e-12;
			Dings += R.bDentOut ? 1 : 0;
			bDone = R.bPanelDone;
		}
		SIMTEST_CHECK(bDone && DentLeft(F) == 0 && Dented(F) == 0, "every dent is out");
		SIMTEST_CHECK(bNeverGrew, "no tap ever deepened a dent or the panel");
		SIMTEST_CHECK(bToneRises, "every tap's tone is its dent's depth's (thud deep, ring flat)");
		SIMTEST_CHECK(Dings >= 1, "dents coming out ding");
		std::printf("       %zu dents, %.3f m in all, out in %d taps held still\n", Had, Start, Taps);
		SIMTEST_CHECK(Taps <= int(Had) * 22, "a handful of taps a dent (at most 22 each)");
		for (const PartDent& D : F.Dents) bNeverChips &= D.Chip > 0;
		size_t ChippedHad = 0;
		for (double C : Chips) ChippedHad += C > 0 ? 1 : 0;
		SIMTEST_CHECK(F.Dents.size() == ChippedHad && bNeverChips, "the chipped paint is still chipped (the person: it doesn't come back)");
		// Primer over it covers the chips; then the tapped-out dents are gone from the list.
		DeadIronCondition::CoverChips(F);
		Tidy(F);
		SIMTEST_CHECK(F.Dents.empty(), "once a coat covers the chips the tapped-out dents are tidied away");
		// Tapping a flat panel: rings, does nothing.
		const TapResult Flat = Tap(F, Door.Lo, 3.0);
		SIMTEST_CHECK(!Flat.bHit && Flat.Tone == 1 && F.Dents.empty(), "a tap on flat metal rings and changes nothing");
	}
	{
		// A dent out of the hammer's reach is untouched; at its rim it is met.
		PartFinish F;
		PartDent D;
		D.At = V3(0, 0, 0), D.Into = V3(1, 0, 0), D.R = 0.3, D.Depth = 0.1, D.Chip = 0;
		F.Dents.push_back(D);
		SIMTEST_CHECK(!Tap(F, V3(0, 0.3 + T.Reach + 0.05, 0), 1).bHit && F.Dents[0].Depth == 0.1, "a tap well off a dent misses it");
		SIMTEST_CHECK(Tap(F, V3(0, 0.3 + T.Reach - 0.02, 0), 1).bHit && F.Dents[0].Depth < 0.1, "a tap at its rim takes some out");
		// The last of it comes out by itself.
		F.Dents[0].Depth = T.FinishLeft * 1.1;
		const TapResult R = Tap(F, V3(0, 0, 0), 1);
		SIMTEST_CHECK(R.bPanelDone && F.Dents.empty(), "a panel nearly there finishes itself (no chips: nothing kept)");
		// A big strength never takes more than is there.
		F.Dents.push_back(D);
		Tap(F, V3(0, 0, 0), 1000);
		SIMTEST_CHECK(F.Dents.empty() || F.Dents[0].Depth >= 0, "a hard tap never goes past flat");
	}

	SIMTEST_SECTION("R1: rhythm is quicker, holding is steady, nothing is punished");
	{
		Hammer H;
		bool bIn = false;
		SIMTEST_NEAR(Swing(H, 10.0, true, true, &bIn), 1, 1e-12, "a first click is a plain tap");
		SIMTEST_CHECK(Swing(H, 10.05, true, true) == 0, "a click too soon after is no tap (and costs nothing)");
		double S = Swing(H, 10.0 + T.Beat, true, true, &bIn);
		SIMTEST_CHECK(bIn && S > 1.4, "a click on the beat is in time and takes more");
		const double S2 = Swing(H, 10.0 + 2 * T.Beat, true, true, &bIn);
		SIMTEST_CHECK(bIn && S2 > S, "in time again takes more again (a streak)");
		S = Swing(H, 10.0 + 2 * T.Beat + 0.8, true, true, &bIn);
		SIMTEST_CHECK(!bIn && S == 1, "off the beat: a plain tap, the streak over, nothing worse");
		// Held: steady taps every HoldEvery.
		Hammer Held;
		int N = 0;
		for (int f = 0; f < 600; f++) N += Swing(Held, 20.0 + f / 60.0, f == 0, true) > 0 ? 1 : 0;
		SIMTEST_CHECK(N >= 20 && N <= 24, "holding the button for 10 s gives a steady tap every 0.45 s");
		// Tapping in time takes a dent out in fewer seconds than holding.
		auto SecondsToFlat = [&](bool bRhythm) {
			PartFinish F;
			PartDent D;
			D.At = V3(0, 0, 0), D.Into = V3(1, 0, 0), D.R = 0.3, D.Depth = 0.15;
			F.Dents.push_back(D);
			Hammer K;
			for (int f = 0; f < 60 * 120; f++)
			{
				const double Now = f / 60.0;
				// (Clicking on the beat: a click every Beat, rounded to the frame.)
				const bool bClick = bRhythm ? (f % int(std::round(T.Beat * 60)) == 0) : f == 0;
				const double St = Swing(K, Now, bClick, !bRhythm || bClick);
				if (St > 0 && Tap(F, V3(0, 0, 0), St).bPanelDone) return Now;
			}
			return 999.0;
		};
		const double Held10 = SecondsToFlat(false), Beat10 = SecondsToFlat(true);
		std::printf("       a 15 cm dent: %.1f s held, %.1f s tapped in time\n", Held10, Beat10);
		SIMTEST_CHECK(Held10 < 12, "holding takes a deep dent out in under 12 s");
		SIMTEST_CHECK(Beat10 < Held10 * 0.6, "tapping in time is much quicker");
	}

	SIMTEST_SECTION("R1: co-op, two hammers on one panel");
	{
		PartFinish F;
		for (int i = 0; i < 2; i++)
		{
			PartDent D;
			D.At = V3(i * 0.8, 0, 0), D.Into = V3(0, 0, 1), D.R = 0.25, D.Depth = 0.12, D.Chip = 0.5;
			F.Dents.push_back(D);
		}
		int Taps = 0;
		bool bDone = false;
		while (!bDone && Taps < 200)
		{
			// (Both players at once: one on each dent, the host takes each tap as it comes.)
			bDone |= Tap(F, V3(0, 0, 0), 1).bPanelDone;
			bDone |= Tap(F, V3(0.8, 0, 0), 1).bPanelDone;
			Taps += 2;
		}
		SIMTEST_CHECK(bDone && Dented(F) == 0, "two players tapping a panel finish it together");
	}

	SIMTEST_SECTION("R2: a bent bumper comes straight and never goes past it");
	PartGeom Bumper;
	SIMTEST_CHECK(LoadGeom(Ranger, "bumper", Bumper), "her bumper's shape loads");
	SIMTEST_CHECK(Bendable("bumper") && Bendable("doorL") && Bendable("grille") && Bendable("bedSideL") && !Bendable("engine") && !Bendable("wheel0") &&
					  !Bendable("screenL"),
		"bumpers, doors, the grille and bed sides bend; the engine, wheels and glass don't");
	for (const EPull How : {EPull::Winch, EPull::Jack, EPull::Press, EPull::Ram})
	{
		PartFinish F;
		F.Bend = 0.9;
		bool bNeverWorse = true, bClunk = false;
		int Clunks = 0, Steps = 0;
		for (; Steps < 2000; Steps++)
		{
			const double Was = F.Bend;
			const PullResult R = Straighten(F, PullAmount(How, 1.0 / 60, 15000));
			bNeverWorse &= F.Bend <= Was && F.Bend >= 0;
			Clunks += R.bStraight ? 1 : 0;
			bClunk |= R.bStraight;
			if (F.Bend == 0 && Steps > 1500) break;
		}
		const char* Name = How == EPull::Winch ? "winch" : How == EPull::Jack ? "jack" : How == EPull::Press ? "bench press" : "portable ram";
		SIMTEST_CHECK(F.Bend == 0 && bNeverWorse, (std::string("the ") + Name + " takes it straight and no further").c_str());
		SIMTEST_CHECK(bClunk && Clunks == 1, (std::string("the ") + Name + " clunks once, at straight").c_str());
	}
	{
		SIMTEST_CHECK(PullAmount(EPull::Winch, 1, 1000) == 0, "a slack winch cable straightens nothing");
		SIMTEST_CHECK(PullAmount(EPull::Winch, 1, 30000) <= T.WinchRate + 1e-12, "a winch pulls it round no faster than WinchRate");
		PartFinish F;
		F.Bend = 0.9;
		int Pumps = 0;
		while (F.Bend > 0 && Pumps < 50) Straighten(F, PullAmount(EPull::Press)), Pumps++;
		SIMTEST_CHECK(Pumps >= 3 && Pumps <= 5, "a few pumps of the bench press");
		Pumps = 0, F.Bend = 0.9;
		while (F.Bend > 0 && Pumps < 50) Straighten(F, PullAmount(EPull::Ram)), Pumps++;
		SIMTEST_CHECK(Pumps >= 4 && Pumps <= 7, "a few more with the portable ram");
		SIMTEST_CHECK(SmallEnough(Ranger.Find("bumper")->Mass) && SmallEnough(Ranger.Find("doorL")->Mass) && !SmallEnough(Ranger.Find("engine")->Mass),
			"her bumper and doors go in the press; the engine doesn't");
	}
	{
		// Bends dealt: none on a new truck, some on old wrecks, only on parts that bend, never past 1.
		std::vector<std::string> Ids;
		for (const auto& P : Ranger.Places) Ids.push_back(P.Id);
		int Bent = 0, Wrong = 0;
		for (int Seed = 1; Seed <= 50; Seed++)
		{
			const std::vector<double> New = DealBends(Ids, 0, Seed);
			for (double B : New) Wrong += B != 0 ? 1 : 0;
			// (A truck of the workshop's usual age, 0.5, a starter or a game's healthy one: none either.)
			for (double B : DealBends(Ids, 0.5, Seed)) Wrong += B != 0 ? 1 : 0;
			const std::vector<double> Old = DealBends(Ids, 1, Seed);
			for (size_t i = 0; i < Ids.size(); i++)
			{
				Bent += Old[i] > 0 ? 1 : 0;
				Wrong += (Old[i] > 0 && !Bendable(Ids[i])) || Old[i] > 1 ? 1 : 0;
			}
		}
		SIMTEST_CHECK(Wrong == 0, "a new truck has no bends; a wreck's are only on bendable parts");
		SIMTEST_CHECK(Bent >= 25, "old wrecks have bent parts (about one in two)");
		SIMTEST_CHECK(BendFromKnock("bumper", 0.04) == 0 && BendFromKnock("bumper", 0.12) > 0.5 && BendFromKnock("engine", 0.16) == 0, "a hard knock bends a bumper; a light one doesn't");
		// Drawn: a push in at one end, into her, on her bumper and her door.
		const auto BD = BendDents(Bumper, 1, 3);
		SIMTEST_CHECK(BD.size() == 1 && BD[0].Depth > 0.03 && BD[0].R > 0.15, "a bent bumper is drawn pushed in at one end");
		// (Her bumper is at her front: pushed back, design +z, glTF -z.)
		SIMTEST_CHECK(BD.size() == 1 && BD[0].Into.z < -0.9, "pushed back into her");
		const auto DD = BendDents(Door, 1, 3);
		const V3 DoorMid = DeadIronCondition::PartToDesign(Door, (Door.Lo + Door.Hi) * 0.5);
		SIMTEST_CHECK(DD.size() == 1 && std::fabs(DD[0].Into.x) > 0.9 && (DeadIronCondition::DirToPart(DD[0].Into).x * DoorMid.x) < 0,
			"a bent door is pushed in toward her middle");
		SIMTEST_CHECK(BendDents(Door, 0, 3).empty(), "a straight part draws no bend");
	}

	SIMTEST_SECTION("R3: a bent track rod pulls her steering until straightened");
	{
		DeadIronSim::SimWorld World;
		DeadIronSim::VehicleSpec Spec;
		DeadIronSim::GridTerrain Ground;
		SIMTEST_CHECK(DeadIronSim::SimWorld::LoadFile("Data/Sim/Vehicles/_world.json", World, &Err) && DeadIronSim::VehicleSpec::LoadFile("Data/Sim/Vehicles/ranger.json", Spec, &Err) &&
						  Ground.Load("SimTest/Vehicle/data/proving", &Err),
			("the Ranger and the proving ground load " + Err).c_str());
		DeadIronSim::TruckSim Sim(Spec, World);
		// Drive straight ahead (steering wheel dead centre) for 12 s: how far off her line she ends.
		auto Drift = [&](double Bent) {
			DeadIronSim::TruckState t = Sim.NewTruck("a", 0, 60, 0, Ground);
			if (Bent > 0) t.SetFault(TrackRodSlot(), TrackRodFault(), Bent);
			for (int Tick = 0; Tick < 60 * 14; Tick++)
			{
				t.Master = true;
				t.Starter = !t.Engine.Running && Tick < 240;
				if (Tick > 120)
				{
					t.Handbrake = false;
					t.Gear = 2;
					t.Throttle = 0.6;
				}
				t.Steer = 0;
				for (int k = 0; k < 4; k++) Sim.Step(t, 1.0 / 240, Ground);
			}
			return std::fabs(t.Pos.x);
		};
		const double Straight = Drift(0), Bent = Drift(1);
		std::printf("       off her line after 14 s: %.2f m straight, %.2f m with a bent rod\n", Straight, Bent);
		SIMTEST_CHECK(Bent > Straight + 1.0, "a bent rod pulls her off a straight line");
		SIMTEST_NEAR(SteerPull(1), -0.12, 1e-12, "the rule's pull is the truck sim's (0.12 of lock, to her left)");
		SIMTEST_CHECK(SteerPull(0) == 0, "a straight rod pulls nothing");
		// Straightened with the jack (held) or the ram (pumped): the fault goes to nothing and so does the pull.
		DeadIronSim::TruckState t = Sim.NewTruck("b", 0, 60, 0, Ground);
		t.SetFault(TrackRodSlot(), TrackRodFault(), 0.8);
		PartFinish Rod;
		Rod.Bend = t.FaultIn(TrackRodSlot(), TrackRodFault());
		bool bClunk = false;
		for (int i = 0; i < 600 && Rod.Bend > 0; i++) bClunk |= Straighten(Rod, PullAmount(EPull::Jack, 1.0 / 60)).bStraight;
		t.SetFault(TrackRodSlot(), TrackRodFault(), Rod.Bend);
		SIMTEST_CHECK(bClunk && t.FaultIn(TrackRodSlot(), TrackRodFault()) == 0 && SteerPull(Rod.Bend) == 0, "the jack takes the rod straight: no pull left");
		const double After = [&] {
			DeadIronSim::TruckState u = Sim.NewTruck("c", 0, 60, 0, Ground);
			u.SetFault(TrackRodSlot(), TrackRodFault(), Rod.Bend);
			for (int Tick = 0; Tick < 60 * 14; Tick++)
			{
				u.Master = true;
				u.Starter = !u.Engine.Running && Tick < 240;
				if (Tick > 120) u.Handbrake = false, u.Gear = 2, u.Throttle = 0.6;
				u.Steer = 0;
				for (int k = 0; k < 4; k++) Sim.Step(u, 1.0 / 240, Ground);
			}
			return std::fabs(u.Pos.x);
		}();
		SIMTEST_NEAR(After, Straight, 1e-9, "straightened, she drives as straight as a truck that was never bent");
		// What bends it: a hard knock low at her front, from ahead; not one high up or at her back.
		DeadIronCondition::Knock K;
		K.At = V3(0.3, 0.4, -1.6), K.Into = V3(0, 0, 1), K.Depth = 0.08;
		SIMTEST_CHECK(RodFromKnock(K, -1.4) > 0.9, "a hard knock low at her front bends the rod");
		K.At.y = 1.4;
		SIMTEST_CHECK(RodFromKnock(K, -1.4) == 0, "one high up doesn't");
		K.At = V3(0.3, 0.4, 2.0);
		SIMTEST_CHECK(RodFromKnock(K, -1.4) == 0, "one at her back doesn't");
		int Rods = 0;
		for (int Seed = 1; Seed <= 100; Seed++) Rods += DealRod(1, Seed) > 0 ? 1 : 0, Rods += DealRod(0, Seed) > 0 ? 1000 : 0, Rods += DealRod(0.5, Seed) > 0 ? 1000 : 0;
		SIMTEST_CHECK(Rods >= 30 && Rods <= 70, "about half of old wrecks have a bent rod; new trucks none");
	}

	SIMTEST_SECTION("R3: straight parts are worth more");
	{
		PartFinish F;
		SIMTEST_NEAR(Worth(F), 1, 1e-12, "a straight, flat part is worth all of a good one");
		F.Bend = 0.8;
		PartDent D;
		D.At = V3(0, 0, 0), D.Into = V3(1, 0, 0), D.R = 0.3, D.Depth = 0.12, D.Chip = 1;
		F.Dents.push_back(D);
		const double Bad = Worth(F);
		Straighten(F, 1);
		const double Straightened = Worth(F);
		while (!Tap(F, V3(0, 0, 0), 1).bPanelDone) {}
		const double Flat = Worth(F);
		SIMTEST_CHECK(Bad < 0.7 && Straightened > Bad && Flat > Straightened && Flat == 1, "worth rises as it is straightened and tapped flat");
	}
	return SimTest::Finish("repair_test");
}
