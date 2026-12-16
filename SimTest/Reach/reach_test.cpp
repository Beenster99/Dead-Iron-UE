// Her engine bay, leaned into (Sim/Vehicle/BodyReach; the person, 30 Nov 2026: "a clip box stops you
// leaning into the engine bay, even when you remove the wings"). On every kind with a bonnet, from her
// own part boxes (Data/Vehicles/<kind>/vehicle.json, the bounds the truck hangs them at):
//   1. her body box is cut back behind her engine, and her primer and stop lever (Data/Fix/works.json)
//      are not inside what is left;
//   2. with her wings, inner wings and bonnet panels on, someone standing beside her reaches the stop
//      lever (the hands' 2 m, Fix/DIFixHands Reach);
//   3. with them off, standing up to her and leaning in (FLean, as Game/DICharacter leans looking down)
//      brings the eye at least 25 cm nearer it than the old whole-body box let it come, and within a
//      metre of it.
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "simtest.h"
#include "Vehicle/BodyReach.h"
#include "Vehicle/SimJson.h"

using namespace DeadIronSim;

namespace
{
constexpr double Radius = 0.34, Height = 1.8, EyeUp = 1.6, Reach = 2.0;

bool LoadBoxes(const std::string& Kind, std::vector<ReachBox>& Parts, V3& BodyLo, V3& BodyHi)
{
	Json V;
	if (!Json::ParseFile("Data/Vehicles/" + Kind + "/vehicle.json", V)) return false;
	const Json* List = V.Get("parts");
	if (!List || !List->IsArray()) return false;
	bool bFirst = true;
	for (const Json& P : List->A)
	{
		if (P.Bool("leftOff") || P.Bool("addon")) continue;
		const Json* B = P.Get("bounds");
		const Json* Lo = B ? B->Get("min") : nullptr;
		const Json* Hi = B ? B->Get("max") : nullptr;
		if (!Lo || !Hi) continue;
		// (glTF frame, x left, z forward: her design frame is (-x, y, -z).)
		ReachBox R;
		R.Part = P.Str("id");
		R.Lo = V3(-Hi->At(0), Lo->At(1), -Hi->At(2));
		R.Hi = V3(-Lo->At(0), Hi->At(1), -Lo->At(2));
		const bool bWheel = R.Part.rfind("wheel", 0) == 0;
		if (!bWheel)
		{
			BodyLo = bFirst ? R.Lo : V3(std::fmin(BodyLo.x, R.Lo.x), std::fmin(BodyLo.y, R.Lo.y), std::fmin(BodyLo.z, R.Lo.z));
			BodyHi = bFirst ? R.Hi : V3(std::fmax(BodyHi.x, R.Hi.x), std::fmax(BodyHi.y, R.Hi.y), std::fmax(BodyHi.z, R.Hi.z));
			bFirst = false;
		}
		if (!IsWholeBodyPart(R.Part)) Parts.push_back(R);
	}
	return !bFirst;
}

bool WorksPoint(const Json& Works, const std::string& Kind, const char* Key, V3& Out)
{
	const Json* K = Works.Get(Kind);
	const Json* E = K ? K->Get("engine") : nullptr;
	const Json* P = E ? E->Get(Key) : nullptr;
	if (!P || P->Size() < 3) return false;
	Out = V3(P->At(0), P->At(1), P->At(2));
	return true;
}

bool InsideAny(const V3& P, const BodyCut& Body, const std::vector<ReachBox>& Parts)
{
	const double R = FLean::HeadRadius;
	auto In = [&](const V3& Lo, const V3& Hi) { return P.x > Lo.x - R && P.x < Hi.x + R && P.y > Lo.y - R && P.y < Hi.y + R && P.z > Lo.z - R && P.z < Hi.z + R; };
	if (In(Body.Lo, Body.Hi)) return true;
	for (const ReachBox& B : Parts)
		if (In(B.Lo, B.Hi)) return true;
	return false;
}

// The nearest an eye gets to Point from anywhere a person can stand clear of the boxes (a 2 cm grid
// round her), or a big number.
double NearestEye(const V3& Point, const BodyCut& Body, const std::vector<ReachBox>& Parts, bool bLean = true)
{
	double Best = 1e9;
	for (double x = Point.x - 2.5; x <= Point.x + 2.5; x += 0.02)
		for (double z = Point.z - 2.5; z <= Point.z + 2.5; z += 0.02)
		{
			if (!StandsClear(x, z, Radius, Height, Body, Parts)) continue;
			// Looking at it and leaning in along the look, as far as the head goes clear (bLean), in 5 cm steps.
			const V3 Eye0(x, EyeUp, z);
			const V3 To = Point - Eye0;
			const double Dist = To.Length();
			const double PitchDown = std::atan2(EyeUp - Point.y, std::sqrt(To.x * To.x + To.z * To.z)) * 57.29577951308232;
			const double Lean = bLean ? FLean::Reach * FLean::Amount(PitchDown) : 0.0;
			double D = Dist;
			for (double L = 0.05; L <= Lean + 1e-9 && L < Dist; L += 0.05)
			{
				if (InsideAny(Eye0 + To * (L / Dist), Body, Parts)) break;
				D = Dist - L;
			}
			if (D < Best) Best = D;
		}
	return Best;
}
} // namespace

int main()
{
	Json Works;
	SIMTEST_CHECK(Json::ParseFile("Data/Fix/works.json", Works), "Data/Fix/works.json reads");
	const std::set<std::string> Opens = {"wingL", "wingR", "innerWingL", "innerWingR", "bonnetL", "bonnetR", "bonnetTop", "lid"};
	for (const char* Kind : {"ranger", "surveyor", "carrier", "scout", "wayfarer"})
	{
		char Name[160];
		std::snprintf(Name, sizeof Name, "%s's engine bay", Kind);
		SIMTEST_SECTION(Name);
		std::vector<ReachBox> Parts;
		V3 Lo, Hi;
		if (!SIMTEST_CHECK(LoadBoxes(Kind, Parts, Lo, Hi), "her part boxes read")) continue;
		const BodyCut Cut = CutBodyAtBay(Lo, Hi, Parts);
		SIMTEST_CHECK(Cut.bCut, "her body box is cut back behind her engine");
		V3 Stop, Primer;
		if (!SIMTEST_CHECK(WorksPoint(Works, Kind, "stop", Stop) && WorksPoint(Works, Kind, "primer", Primer), "her stop lever and primer are in works.json")) continue;
		const ReachBox CutBox{"body", Cut.Lo, Cut.Hi};
		SIMTEST_CHECK(!CutBox.Contains(Stop), "her stop lever is not inside her body box");
		SIMTEST_CHECK(!CutBox.Contains(Primer), "her primer is not inside her body box");

		const double Whole = NearestEye(Stop, BodyCut{Lo, Hi, false}, {}, false);
		const double Closed = NearestEye(Stop, Cut, Parts);
		std::vector<ReachBox> Open;
		for (const ReachBox& B : Parts)
			if (!Opens.count(B.Part)) Open.push_back(B);
		const double Leaned = NearestEye(Stop, Cut, Open);
		std::printf("    stop lever: eye %.2f m off with the old box, %.2f m with her panels on, %.2f m with them off\n", Whole, Closed, Leaned);
		SIMTEST_CHECK(Closed <= Reach, "with her panels on, her stop lever is in a hand's reach from beside her");
		SIMTEST_CHECK(Leaned <= Whole - 0.25, "with her wings and bonnet off, she can be leaned into (25 cm nearer than the old box)");
		SIMTEST_CHECK(Leaned <= 1.0, "with her wings and bonnet off, the eye is within a metre of her stop lever");

		// Climbed up her side (0.5.0): onto a wing, a tyre or a bumper, her engine is nearer from up there.
		const std::vector<ClimbSpot> Spots = ClimbSpots(Cut, Parts, Radius, Height);
		double Up = 1e9;
		std::string On;
		for (const ClimbSpot& C : Spots)
		{
			// Looking down at it from up there and leaning in along the look, as far as the head goes clear.
			const V3 Eye0 = C.Feet + V3(0, EyeUp, 0);
			const V3 To = Stop - Eye0;
			const double Dist = To.Length();
			const double PitchDown = std::atan2(Eye0.y - Stop.y, std::sqrt(To.x * To.x + To.z * To.z)) * 57.29577951308232;
			double D = Dist;
			for (double L = 0.05; L <= FLean::Reach * FLean::Amount(PitchDown) + 1e-9 && L < Dist; L += 0.05)
			{
				if (InsideAny(Eye0 + To * (L / Dist), Cut, Parts)) break;
				D = Dist - L;
			}
			if (D < Up) Up = D, On = C.On;
		}
		std::printf("    climbing: %zu places to stand up on her; the nearest eye to her stop lever %.2f m (on her %s)\n", Spots.size(), Up, On.c_str());
		SIMTEST_CHECK(!Spots.empty(), "she can be climbed (a wing, a tyre, a bumper with room on top)");
		SIMTEST_CHECK(Up <= Reach, "up on her side, looking down into her, her stop lever is in a hand's reach");
	}
	// Up onto her bonnet with one press (the person, 0.5.2: "I cant jump onto the bonnet"): from beside
	// either front wing looking across her, and from in front of her looking back, a press of Jump ends on
	// her bonnet's top (FindClimbPath, the rule the game's Jump uses). Her bonnet sides open (as when you
	// work in her engine), from beside her the climb still ends up on her (a wing, or her bonnet's top).
	for (const char* Kind : {"ranger", "surveyor", "carrier", "scout", "wayfarer", "colossus"})
	{
		char Name[160];
		std::snprintf(Name, sizeof Name, "%s's bonnet climbed", Kind);
		SIMTEST_SECTION(Name);
		std::vector<ReachBox> Parts;
		V3 Lo, Hi;
		if (!SIMTEST_CHECK(LoadBoxes(Kind, Parts, Lo, Hi), "her part boxes read")) continue;
		const BodyCut Cut = CutBodyAtBay(Lo, Hi, Parts);
		const ReachBox* Top = nullptr;
		const ReachBox* Wing[2] = {nullptr, nullptr};
		const ReachBox* Bumper = nullptr;
		for (const ReachBox& B : Parts)
		{
			if (B.Part == "bonnetTop" || B.Part == "lid") Top = &B;
			if (B.Part == "wingL") Wing[0] = &B;
			if (B.Part == "wingR") Wing[1] = &B;
			if (B.Part == "bumper") Bumper = &B;
		}
		if (!SIMTEST_CHECK(Top && Wing[0] && Wing[1], "she has a bonnet top and two front wings")) continue;
		auto Climb = [&](const std::vector<ReachBox>& On, const V3& Feet, const V3& Fwd, ClimbPath& P) {
			const ClimbRay Ray = [&](const V3& A, const V3& B, ClimbHit& H) { return RayBoxes(A, B, Cut, On, H); };
			const ClimbRoom Room = [&](const V3& F) { return StandsClearAt(F.x, F.y, F.z, Radius, Height, Cut, On); };
			return FindClimbPath(Feet, Fwd, Radius, Ray, Room, P);
		};
		const double Mid = 0.5 * (Top->Lo.z + Top->Hi.z);
		for (int Side = 0; Side < 2; Side++)
		{
			const double X = Side == 0 ? Wing[0]->Lo.x - Radius - 0.25 : Wing[1]->Hi.x + Radius + 0.25;
			const V3 Fwd(Side == 0 ? 1.0 : -1.0, 0.0, 0.0);
			ClimbPath P;
			const bool bUp = Climb(Parts, V3(X, 0.0, Mid), Fwd, P);
			std::printf("    from beside her %s wing: %s (%.2f m up, %d steps)\n", Side == 0 ? "left" : "right", bUp ? "climbed" : "nothing", P.Feet.y, P.Steps);
			SIMTEST_CHECK(bUp && std::fabs(P.Feet.y - Top->Hi.y) < 0.03, "a press of Jump beside her front wing ends on her bonnet");
			std::vector<ReachBox> Open;
			for (const ReachBox& B : Parts)
				if (B.Part != "bonnetL" && B.Part != "bonnetR") Open.push_back(B);
			ClimbPath Q;
			SIMTEST_CHECK(Climb(Open, V3(X, 0.0, Mid), Fwd, Q) && Q.Feet.y > 0.9, "with her bonnet sides off, it still gets you up on her");
		}
		// (Pressed again if the first press stops short: it must not.)
		const double Front = (Bumper ? Bumper->Lo.z : Top->Lo.z) - Radius - 0.25;
		V3 Feet(0.0, 0.0, Front);
		int Presses = 0;
		ClimbPath P;
		while (Presses < 2 && std::fabs(Feet.y - Top->Hi.y) >= 0.03 && Climb(Parts, Feet, V3(0, 0, 1), P))
		{
			Feet = P.Feet;
			Presses++;
		}
		std::printf("    from in front of her: %d presses of Jump, %.2f m up\n", Presses, Feet.y);
		SIMTEST_CHECK(std::fabs(Feet.y - Top->Hi.y) < 0.03 && Presses == 1, "from in front of her, a press of Jump gets you onto her bonnet");
	}
	// Up onto her open bed or deck from behind (the person, 0.18.0: "I should be able to jump onto the bed of
	// the ranger"). As the game builds what people on foot meet (Vehicle/DITruckReach): her parts' own boxes,
	// her body box round her body's touching points (Vehicle/DITruck Build) cut behind her engine and at her
	// load floor (CutBodyAtFloor, a box under the floor). Stood behind her looking along her, ONE press of Jump
	// ends on her floor, with her tailgate let down (turned on its hinge, about level with the floor); a floor
	// higher than a ledge (the Colossus's, 2.42 m) is pulled up onto straight from the ground (FClimb::MostOntoFloor).
	for (const char* Kind : {"ranger", "gunner", "carrier", "drover", "colossus"})
	{
		char Name[160];
		std::snprintf(Name, sizeof Name, "%s's bed or deck climbed from behind", Kind);
		SIMTEST_SECTION(Name);
		std::vector<ReachBox> Parts;
		V3 Lo, Hi;
		Json S;
		if (!SIMTEST_CHECK(LoadBoxes(Kind, Parts, Lo, Hi) && Json::ParseFile(std::string("Data/Sim/Vehicles/") + Kind + ".json", S), "her boxes and sim read")) continue;
		const Json* Fl = S.Get("loadFloor");
		const Json* Pts = S.Get("body") ? S.Get("body")->Get("points") : nullptr;
		if (!SIMTEST_CHECK(Fl && Pts && Pts->IsArray() && !Pts->A.empty(), "she has a load floor and body points")) continue;
		// (Her body box as the game makes it.)
		const double WheelR = S.Get("wheel") ? S.Get("wheel")->Num("radius", 0.5) : 0.5;
		V3 BLo(1e9, 1e9, 1e9), BHi(-1e9, -1e9, -1e9);
		for (const Json& Q : Pts->A)
		{
			BLo = V3(std::fmin(BLo.x, Q.At(0)), std::fmin(BLo.y, Q.At(1)), std::fmin(BLo.z, Q.At(2)));
			BHi = V3(std::fmax(BHi.x, Q.At(0)), std::fmax(BHi.y, Q.At(1)), std::fmax(BHi.z, Q.At(2)));
		}
		BHi.y = std::fmax(BHi.y, BLo.y + 1.4);
		BLo.y = std::fmax(BLo.y, WheelR * 1.2);
		BodyCut Cut = CutBodyAtBay(BLo, BHi, Parts);
		const double FY = Fl->Num("y");
		const Json* FZ = Fl->Get("z");
		ReachBox Under;
		bool bWhole = false;
		const bool bFloor = CutBodyAtFloor(Cut, Fl->Num("x"), FZ ? FZ->At(0) : 0, FZ ? FZ->At(1) : 0, FY, Parts, Under, bWhole);
		if (!SIMTEST_CHECK(bFloor, "her body box stops at her load floor")) continue;
		SIMTEST_CHECK(std::fabs((bWhole ? Cut.Hi.y : Under.Hi.y) - FY) < 1e-9, "what holds her floor up has its top at her floor");
		std::vector<ReachBox> On;
		double Ground = 1e9;
		for (const ReachBox& B : Parts)
			if (B.Part.rfind("wheel", 0) == 0) Ground = std::fmin(Ground, B.Lo.y);
		double Back = Cut.Hi.z;
		for (ReachBox B : Parts)
		{
			if (B.Part == "tailgate")
			{
				// Let down: turned out past level on its hinge at its foot (vehicle.json hinge openDeg 100), so
				// about its own height out behind her, a little below the floor.
				const double Len = B.Hi.y - B.Lo.y, Thick = B.Hi.z - B.Lo.z;
				B.Lo = V3(B.Lo.x, B.Lo.y - 0.1 - Thick, B.Hi.z);
				B.Hi = V3(B.Hi.x, B.Lo.y + Thick, B.Lo.z + Len);
			}
			On.push_back(B);
			if (B.Part.rfind("wheel", 0) != 0 && B.Lo.y < Ground + 2.0) Back = std::fmax(Back, B.Hi.z);
		}
		if (!bWhole) On.push_back(Under);
		const ClimbRay Ray = [&](const V3& A, const V3& B, ClimbHit& H) { return RayBoxes(A, B, Cut, On, H); };
		const ClimbRoom Room = [&](const V3& F) { return StandsClearAt(F.x, F.y, F.z, Radius, Height, Cut, On); };
		V3 Feet(0.0, Ground, Back + Radius + 0.05);
		ClimbPath P;
		const bool bUp = FindClimbPath(Feet, V3(0, 0, -1), Radius, Ray, Room, P);
		std::printf("    floor %.2f m up; one press of Jump from behind: %s %.2f m up, %.2f m in from her tail, %d steps\n", FY - Ground, bUp ? "on" : "nothing,", bUp ? P.Feet.y - Ground : 0.0, bUp ? Back - P.Feet.z : 0.0, P.Steps);
		const bool bOnFloor = bUp && std::fabs(P.Feet.y - FY) < 0.15 && FZ && P.Feet.z > FZ->At(0) && P.Feet.z < FZ->At(1) + 0.05;
		SIMTEST_CHECK(FY - Ground <= FClimb::MostOntoFloor, "her floor is no higher than a pull-up onto it");
		SIMTEST_CHECK(bOnFloor, "one press of Jump from behind her gets you up onto her floor");
	}
	return SimTest::Finish("reach_test");
}
