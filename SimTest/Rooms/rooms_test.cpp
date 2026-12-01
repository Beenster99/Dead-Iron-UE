// The blast and paint rooms (Source/DeadIron/Sim/Rooms, Docs/Rooms.md): the rooms as
// Tools/rooms/make_rooms.py wrote them, hanging parts on their hooks, the air, the rooms' rules for a
// job, and the jets' particles.
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

#include "Rooms/Jet.h"
#include "Rooms/Rooms.h"
#include "Workshop/Finish.h"
#include "simtest.h"

using namespace DeadIronRooms;
using DeadIronWorkshop::EAct;
using DeadIronWorkshop::Job;

namespace
{
std::string ReadAll(const char* Path)
{
	std::ifstream F(Path, std::ios::binary);
	std::stringstream S;
	S << F.rdbuf();
	return S.str();
}

const Room* Find(const std::vector<Room>& Rs, ERoom K)
{
	for (const Room& R : Rs)
		if (R.Kind == K) return &R;
	return nullptr;
}
} // namespace

int main()
{
	SIMTEST_SECTION("The rooms as make_rooms.py wrote them");
	std::string Err;
	const std::vector<Room> Rs = ReadRooms(ReadAll("Data/Rooms/rooms.json"), &Err);
	SIMTEST_CHECK(Rs.size() == 2, "two rooms read from Data/Rooms/rooms.json");
	const Room* Blast = Find(Rs, ERoom::Blast);
	const Room* Paint = Find(Rs, ERoom::Paint);
	SIMTEST_CHECK(Blast && Paint, "a blast room and a paint room");
	if (!Blast || !Paint) return SimTest::Finish("rooms_test");
	for (const Room* R : {Blast, Paint})
	{
		int Wire = 0, Wall = 0;
		bool bInside = true;
		for (const Hook& H : R->Hooks)
		{
			(H.Kind == EHook::Wire ? Wire : Wall)++;
			bInside = bInside && R->Inside.Has(H.At);
		}
		SIMTEST_CHECK(Wire >= 6 && Wall >= 5, "each room has a wire of hooks and a rail of wall hooks");
		SIMTEST_CHECK(bInside, "every hook is inside its room");
		SIMTEST_CHECK(R->Inside.Hi.z - R->Inside.Lo.z > 280, "the rooms are tall enough to stand in");
		// A door 2.4 m high and at least 1.4 m wide at the room's front (its -y side).
		SIMTEST_CHECK(R->Door.Hi.z - R->Door.Lo.z >= 235 && R->Door.Hi.x - R->Door.Lo.x >= 140, "a doorway a person and a bonnet go through");
		SIMTEST_CHECK(R->Door.Hi.y >= R->Inside.Lo.y - 1 && R->Door.Lo.y < R->Inside.Lo.y, "the doorway opens into the room from the shed");
		// Parts on the wire hang clear of the floor: the longest door (150 cm) under a hook.
		double Lowest = 1e9;
		for (const Hook& H : R->Hooks)
			if (H.Kind == EHook::Wire) Lowest = std::fmin(Lowest, H.At.z - R->Inside.Lo.z);
		SIMTEST_CHECK(Lowest > 165, "a part 150 cm long hangs off the wire clear of the floor");
	}

	SIMTEST_SECTION("Hanging parts");
	{
		Hangers H(*Blast);
		int W0 = -1, W1 = -1;
		for (int I = 0; I < H.Count(); ++I)
			if (H.HookAt(I).Kind == EHook::Wire)
			{
				if (W0 < 0) W0 = I;
				else if (W1 < 0) W1 = I;
			}
		SIMTEST_CHECK(H.Refusal(W0, 22, 50, "door").empty(), "a 22 kg door goes on the wire");
		SIMTEST_CHECK(H.Hang(W0, 1, 22, 50), "hung");
		SIMTEST_CHECK(!H.Refusal(W0, 5, 10, "mirror").empty(), "nothing else on a taken hook");
		SIMTEST_CHECK(!H.Refusal(W1, 10, 30, "wing").empty(), "too close to the door on the next hook");
		int Far = -1;
		for (int I = 0; I < H.Count(); ++I)
			if (H.HookAt(I).Kind == EHook::Wire && (H.HookAt(I).At - H.HookAt(W0).At).Length() > 90) Far = Far < 0 ? I : Far;
		SIMTEST_CHECK(Far >= 0 && H.Refusal(Far, 10, 30, "wing").empty(), "a hook further along takes the wing");
		SIMTEST_CHECK(!H.Refusal(Far, 60, 30, "bonnet").empty(), "a 60 kg bonnet is too heavy for one hook");
		const double SagEmpty = Hangers(*Blast).Sag();
		SIMTEST_CHECK(H.Sag() > SagEmpty, "the wire sags a little more with a door on it");
		SIMTEST_CHECK(H.HookOf(1) == W0 && H.Unhang(1) && H.HookOf(1) < 0, "taken off its hook");
		// The whole wire's load.
		int Hung = 0;
		for (int I = 0; I < H.Count(); ++I)
			if (H.HookAt(I).Kind == EHook::Wire && H.Refusal(I, 40, 2, "drum").empty()) H.Hang(I, 100 + I, 40, 2), ++Hung;
		SIMTEST_CHECK(Hung == 4 && H.WireLoad() <= Tuning().WireLoadKg, "the wire takes four 40 kg parts and no more");
		// Picking a hook by looking at it.
		const Hook& K = Blast->Hooks.back();
		const V3 Eye = K.At + K.Out * 120.0 + V3(0, 0, -20);
		const V3 Dir = (K.At - Eye).Normalized();
		SIMTEST_CHECK(Hangers(*Blast).Nearest(Eye, Dir, true) == int(Blast->Hooks.size()) - 1, "the hook you look at is the one picked");
		SIMTEST_CHECK(Hangers(*Blast).Nearest(Eye, V3(0, 0, 1), true) < 0, "looking at the ceiling picks none");
	}

	SIMTEST_SECTION("How a part hangs");
	{
		// A door: 100 long, 6 thick, 90 high: thin faces out, its up stays up.
		const HangPose D = PoseOf(V3(-50, -3, 0), V3(50, 3, 90));
		SIMTEST_CHECK(D.Thin == 1 && D.Up == 2 && D.Along == 0, "a door hangs upright, its face out");
		SIMTEST_NEAR(D.Top.z, 90, 1e-9, "by the middle of its top edge");
		SIMTEST_NEAR(D.HalfAlong, 50, 1e-9, "half its length along the wire");
		// A bonnet lying flat (thin in z): it hangs by its long edge, the short way down.
		const HangPose B = PoseOf(V3(-60, -45, 0), V3(60, 45, 8));
		SIMTEST_CHECK(B.Thin == 2 && B.Up == 1 && B.Along == 0, "a flat bonnet hangs by its long edge");
		SIMTEST_NEAR(B.Drop, 90, 1e-9, "and hangs its width down");
	}

	SIMTEST_SECTION("The air");
	{
		Air A;
		for (int I = 0; I < 30 * 30; ++I) A.Step(1.0 / 30, ERoom::Blast, 1, 0);
		SIMTEST_CHECK(A.Dust > 0.5, "half a minute of blasting fills the blast room with dust");
		const double Thick = A.Dust;
		for (int I = 0; I < 30 * 20; ++I) A.Step(1.0 / 30, ERoom::Blast, 0, 0);
		SIMTEST_CHECK(A.Dust < Thick - 0.3, "it clears when you stop");
		Air P;
		for (int I = 0; I < 30 * 60; ++I) P.Step(1.0 / 30, ERoom::Paint, 0, 1);
		Air O;
		for (int I = 0; I < 30 * 60; ++I) O.Step(1.0 / 30, ERoom::None, 0, 1);
		SIMTEST_CHECK(P.Mist < 0.2 && O.Mist > P.Mist * 3, "the paint room's fan keeps the overspray down; the open shed doesn't");
	}

	SIMTEST_SECTION("Jobs in the rooms");
	{
		SIMTEST_CHECK(!Check(ERoom::Paint, EAct::Blast).empty(), "no blasting in the paint room");
		SIMTEST_CHECK(Check(ERoom::Blast, EAct::Blast).empty() && Check(ERoom::Paint, EAct::Paint).empty() && Check(ERoom::None, EAct::Blast).empty(),
			"blasting in the blast room or the shed, painting anywhere");
		Air Clean;
		Job J;
		J.Act = EAct::Paint;
		J.Quality = 0.8;
		Adjust(ERoom::Paint, Clean, J);
		SIMTEST_CHECK(J.bBooth && J.Quality == 0.8, "paint in the paint room: a booth's finish");
		Job K;
		K.Act = EAct::Blast;
		K.Quality = 0.8;
		Adjust(ERoom::Blast, Clean, K);
		SIMTEST_CHECK(K.bBooth, "blasting in the blast room: the booth's");
		Air Dusty;
		Dusty.Dust = 0.8;
		Job D;
		D.Act = EAct::Prime;
		D.Quality = 0.8;
		const std::string Said = Adjust(ERoom::Blast, Dusty, D);
		SIMTEST_CHECK(!D.bBooth && D.Quality < 0.7 && !Said.empty(), "priming in the dust: grit in the wet coat");
		Job O;
		O.Act = EAct::Paint;
		O.Quality = 0.8;
		Adjust(ERoom::None, Clean, O);
		SIMTEST_CHECK(!O.bBooth && O.Quality == 0.8, "in the open shed: as it was");
		// And the booth shows in the finish (Torque Shed's rule, Sim/Workshop Finish).
		DeadIronWorkshop::PartFinish F1, F2;
		F1.Rust = F2.Rust = 0;
		Job Open = O, Booth = J;
		DeadIronWorkshop::Apply(F1, Open, "door");
		DeadIronWorkshop::Apply(F2, Booth, "door");
		SIMTEST_CHECK(F2.PaintQ > F1.PaintQ, "a coat in the booth comes out better than one in the shed");
	}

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
		bool bPast = false, bDustFront = true;
		for (const Bit& B : G.Bits())
		{
			if (B.Kind == EBit::Streak && B.P.y > 62) bPast = true;
			if (B.Kind == EBit::Dust && B.P.y > 61) bDustFront = false;
			if (B.Kind == EBit::Dust && B.P.z < 0) bDustFront = false;
		}
		SIMTEST_CHECK(!bPast, "no grit goes through the panel");
		SIMTEST_CHECK(bDustFront, "the dust stays on the near side and above the floor");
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
	return SimTest::Finish("rooms_test");
}
