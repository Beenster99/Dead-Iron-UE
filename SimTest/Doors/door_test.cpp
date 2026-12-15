// Her doors, checked on every kind's real models (Data/Vehicles/<kind>/parts/*.glb, placed as the truck
// places them) and her parts register (Data/Vehicles/<kind>/vehicle.json). Docs/CabDoors.md.
//
//   1. Every door of every kind swings: each part named a door, a tail door or a tailgate has a hinge
//      (the person, 1 Dec 2026: "is it possible to open the boot of the kintail and the scout?": the
//      Wayfarer's tail door had none).
//   2. Swung open, a rear door goes out behind her and a side door out to her side, not into her.
//   3. A part hinged away from its pivot (hinge "at") has its hinge on its mesh's edge.
//   4. From her driver's seat her driver's door is clicked (the person, 1 Dec 2026: "In first person I
//      should be able to L Click the door when I am in the driver seat to open or close it"): a look from
//      the eye meets it first, within CabDoorReach (DITruck CabDoorFrame's rule, on her real meshes).
//      The same from her passenger's eye for her passenger's door.
//   5. Every hinged part creaks on the click and slams when it gets shut (the person, 15 Dec 2026: "a creak (when
//      pressed) and a slam when closed ... the same for ALL doors with a variety"): its voice's six creaks and six
//      slams are in Data/Sounds/Workshop, a slam comes only on reaching shut, and no take plays twice in a row.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "simtest.h"
#include "Vehicle/Cab.h"
#include "Vehicle/SimJson.h"
#include "Workshop/DoorSounds.h"
#include "Workshop/Glb.h"
#include "Workshop/PartsRegister.h"

using namespace DeadIronSim;
using DeadIronWorkshop::EDrawn;
using DeadIronWorkshop::Place;

namespace
{
constexpr double DegToRad = 3.14159265358979323846 / 180.0;

struct FTri
{
	V3 A, B, C;
	std::string Part;
};

// glTF part frame (from its pivot) to her design frame (x right, y up, -z forward), as SimTest/Cab.
V3 Design(const V3& G, const V3& Pivot) { return V3(-(G.x + Pivot.x), G.y + Pivot.y, -(G.z + Pivot.z)); }

bool PartTris(const std::string& Kind, const std::string& File, const V3& Pivot, const std::string& Id, std::vector<FTri>& Out, std::vector<V3>* Local = nullptr)
{
	std::vector<DeadIronWorkshop::GlbPrimitive> Prims;
	if (!DeadIronWorkshop::ReadGlb("Data/Vehicles/" + Kind + "/" + File, Prims)) return false;
	for (const auto& Prim : Prims)
	{
		auto G = [&](size_t i) { return Prim.Pos[Prim.Idx.empty() ? i : Prim.Idx[i]]; };
		const size_t N = Prim.Idx.empty() ? Prim.Pos.size() : Prim.Idx.size();
		for (size_t i = 0; i + 2 < N; i += 3)
		{
			Out.push_back({Design(G(i), Pivot), Design(G(i + 1), Pivot), Design(G(i + 2), Pivot), Id});
			if (Local)
				for (size_t k = 0; k < 3; ++k) Local->push_back(G(i + k));
		}
	}
	return true;
}

// Her parts as she comes (not left off, no add-ons).
bool LoadKind(const std::string& Kind, std::vector<FTri>& Out)
{
	Json V;
	if (!Json::ParseFile("Data/Vehicles/" + Kind + "/vehicle.json", V)) return false;
	const Json* Parts = V.Get("parts");
	if (!Parts || !Parts->IsArray()) return false;
	for (const Json& P : Parts->A)
	{
		if (P.Bool("leftOff") || P.Bool("addon")) continue;
		const Json* Pv = P.Get("pivot");
		const V3 Pivot = Pv && Pv->Size() >= 3 ? V3(Pv->At(0), Pv->At(1), Pv->At(2)) : V3();
		if (!PartTris(Kind, P.Str("file"), Pivot, P.Str("id"), Out)) return false;
	}
	return !Out.empty();
}

double RayHit(const V3& O, const V3& D, const FTri& T)
{
	const V3 e1 = T.B - T.A, e2 = T.C - T.A, p = D.Cross(e2);
	const double det = e1.Dot(p);
	if (std::fabs(det) < 1e-12) return -1;
	const double inv = 1.0 / det;
	const V3 s = O - T.A;
	const double u = s.Dot(p) * inv;
	if (u < 0 || u > 1) return -1;
	const V3 q = s.Cross(e1);
	const double v = D.Dot(q) * inv;
	if (v < 0 || u + v > 1) return -1;
	const double t = e2.Dot(q) * inv;
	return t > 1e-6 ? t : -1;
}

const FTri* FirstHit(const std::vector<FTri>& Tris, const V3& O, const V3& D, double& OutT)
{
	const FTri* Best = nullptr;
	OutT = 1e9;
	for (const FTri& T : Tris)
	{
		const double t = RayHit(O, D, T);
		if (t > 0 && t < OutT) OutT = t, Best = &T;
	}
	return Best;
}

// Rodrigues in the part's glTF frame (Workshop/DITeardownComponent Rotate, the swing drawn).
V3 Rotate(const V3& P, const V3& Axis, double Rad)
{
	const V3 K = Axis.Normalized();
	const double C = std::cos(Rad), S = std::sin(Rad);
	return P * C + K.Cross(P) * S + K * (K.Dot(P) * (1.0 - C));
}

bool IsDoor(const Place& P)
{
	auto Ends = [](const std::string& S, const std::string& End) { return S.size() >= End.size() && S.compare(S.size() - End.size(), End.size(), End) == 0; };
	return P.Drawn == EDrawn::Door || Ends(P.Label, "door") || Ends(P.Label, "Tailgate") || P.Id == "tailgate";
}

// A look from Eye at the door: how many of its triangles' middles a look meets it first at, within reach.
int SeenFrom(const std::vector<FTri>& Tris, const std::string& Door, const V3& Eye, double& Nearest)
{
	int Seen = 0;
	Nearest = 1e9;
	for (const FTri& T : Tris)
	{
		if (T.Part != Door) continue;
		const V3 Mid = (T.A + T.B + T.C) * (1.0 / 3.0);
		const V3 To = Mid - Eye;
		if (To.Length() > CabDoorReach + 0.2) continue;
		double t = 0;
		const FTri* H = FirstHit(Tris, Eye, To.Normalized(), t);
		if (H && H->Part == Door && t <= CabDoorReach)
		{
			++Seen;
			if (t < Nearest) Nearest = t;
		}
	}
	return Seen;
}
} // namespace

int main()
{
	std::map<std::string, CabSeat> Cabs;
	SIMTEST_SECTION("cabs.json");
	if (!SIMTEST_CHECK(ReadCabsFile("Data/Vehicles/cabs.json", Cabs), "Data/Vehicles/cabs.json reads")) return SimTest::Finish("door_test");

	Json Index;
	std::vector<std::string> Kinds;
	if (Json::ParseFile("Data/Vehicles/index.json", Index))
	{
		const Json* K = Index.Get("kinds") ? Index.Get("kinds") : &Index;
		if (K->IsArray())
			for (const Json& E : K->A) Kinds.push_back(E.IsObject() ? E.Str("kind", E.Str("id")) : E.S);
		else
			for (const auto& [Name, _] : K->O) Kinds.push_back(Name);
	}
	SIMTEST_CHECK(Kinds.size() >= 9, "Data/Vehicles/index.json lists her kinds");

	char What[320];
	for (const std::string& Kind : Kinds)
	{
		SIMTEST_SECTION(Kind.c_str());
		DeadIronWorkshop::Register Reg;
		std::snprintf(What, sizeof What, "%s: her parts register reads", Kind.c_str());
		if (!SIMTEST_CHECK(Reg.LoadFile("Data/Vehicles/" + Kind + "/vehicle.json"), What)) continue;

		// 1-3. Every door swings, out of her, about its own edge.
		for (const Place& P : Reg.Places)
		{
			if (!IsDoor(P) || !P.Upgrade.empty()) continue;
			std::snprintf(What, sizeof What, "%s: %s (%s) has a hinge, so a click opens and shuts it", Kind.c_str(), P.Id.c_str(), P.Label.c_str());
			if (!SIMTEST_CHECK(P.bHinged && std::fabs(P.OpenDeg) > 30.0, What)) continue;
			std::vector<FTri> Tris;
			std::vector<V3> Local;
			if (!PartTris(Kind, P.File, P.Pivot, P.Id, Tris, &Local) || Local.empty()) continue;
			V3 Lo = Local[0], Hi = Local[0], Mid;
			for (const V3& L : Local)
			{
				Lo = V3(std::fmin(Lo.x, L.x), std::fmin(Lo.y, L.y), std::fmin(Lo.z, L.z));
				Hi = V3(std::fmax(Hi.x, L.x), std::fmax(Hi.y, L.y), std::fmax(Hi.z, L.z));
				Mid = Mid + L;
			}
			Mid = Mid * (1.0 / double(Local.size()));
			const V3 H = P.HingeAt;
			if (H.x != 0.0 || H.y != 0.0 || H.z != 0.0)
			{
				// The hinge line along her axis lies on the mesh's box: on a face square to some other axis.
				const double Off = std::fmin(std::fmin(std::fabs(H.y - Lo.y), std::fabs(H.y - Hi.y)), std::fmin(std::fabs(H.x - Lo.x), std::fabs(H.x - Hi.x)));
				std::snprintf(What, sizeof What, "%s: %s's hinge (%.2f, %.2f, %.2f) is on its edge (%.1f cm off)", Kind.c_str(), P.Id.c_str(), H.x, H.y, H.z, Off * 100);
				SIMTEST_CHECK(Off < 0.02, What);
			}
			// Its middle, swung open, against shut, in her design frame.
			const V3 Open = Rotate(Mid - H, P.HingeAxis, P.OpenDeg * DegToRad) + H;
			const V3 Was = Design(Mid, P.Pivot), Now = Design(Open, P.Pivot);
			const bool bRear = Was.z > 0.5 && std::fabs(Was.x) < 0.6;   // at her tail, across her
			if (bRear)
			{
				// (Or right round against her side, as a box trailer's barn doors fold back.)
				std::snprintf(What, sizeof What, "%s: %s swung open goes out behind her (its middle %.2f m further back, %.2f m further out)", Kind.c_str(), P.Id.c_str(),
					Now.z - Was.z, std::fabs(Now.x) - std::fabs(Was.x));
				SIMTEST_CHECK(Now.z - Was.z > 0.05 || std::fabs(Now.x) - std::fabs(Was.x) > 0.3, What);
			}
			else
			{
				std::snprintf(What, sizeof What, "%s: %s swung open goes out to her side (its middle %.2f m further out)", Kind.c_str(), P.Id.c_str(), std::fabs(Now.x) - std::fabs(Was.x));
				SIMTEST_CHECK(std::fabs(Now.x) - std::fabs(Was.x) > 0.05 || P.Drawn != EDrawn::Door, What);
			}
		}

		// 5. Its creak and slam.
		const bool bTrailer = Kind.size() > 7 && Kind.compare(Kind.size() - 7, 7, "trailer") == 0;
		for (const Place& P : Reg.Places)
		{
			if (!P.bHinged || P.Drawn == EDrawn::Wheel) continue;
			const DeadIronWorkshop::EDoorVoice V = DeadIronWorkshop::DoorVoiceOf(P, bTrailer);
			int Have = 0;
			for (int T = 0; T < DeadIronWorkshop::DoorTakes; ++T)
				for (bool bSlam : {false, true})
					Have += std::ifstream("Data/Sounds/Workshop/" + DeadIronWorkshop::DoorSoundName(bSlam, V, T) + ".wav").good() ? 1 : 0;
			std::snprintf(What, sizeof What, "%s: %s (%s) has the %s door voice's %d creaks and slams (%d found)", Kind.c_str(), P.Id.c_str(), P.Label.c_str(),
				DeadIronWorkshop::DoorVoiceName(V), 2 * DeadIronWorkshop::DoorTakes, Have);
			SIMTEST_CHECK(Have == 2 * DeadIronWorkshop::DoorTakes, What);
		}

		// 4. Her doors from her seats.
		const auto Cab = Cabs.find(Kind);
		if (Cab == Cabs.end()) continue;
		std::vector<FTri> Tris;
		std::snprintf(What, sizeof What, "%s: her part models load", Kind.c_str());
		if (!SIMTEST_CHECK(LoadKind(Kind, Tris), What)) continue;
		for (const Place& P : Reg.Places)
		{
			if (P.Drawn != EDrawn::Door || !P.Upgrade.empty()) continue;
			const bool bDriver = P.Label.rfind("Driver", 0) == 0, bPassenger = P.Label.rfind("Passenger", 0) == 0;
			if (!bDriver && !bPassenger) continue;
			double Near = 0;
			const int Seen = SeenFrom(Tris, P.Id, bDriver ? Cab->second.Eye : Cab->second.PassengerEye, Near);
			std::snprintf(What, sizeof What, "%s: from her %s's seat a look meets %s first within %.1f m (%d of its faces, the nearest %.2f m)", Kind.c_str(),
				bDriver ? "driver" : "passenger", P.Id.c_str(), CabDoorReach, Seen, Seen ? Near : -1.0);
			SIMTEST_CHECK(Seen >= 3, What);
		}
	}
	SIMTEST_SECTION("creak and slam");
	{
		using namespace DeadIronWorkshop;
		// A swing at 1.6 a second (DITeardownComponent HingeRate), clicked shut while open: no slam until it is shut.
		double Shown = 1.0;
		int Slams = 0, FramesToSlam = -1;
		for (int F = 0; F < 120; ++F)
		{
			const double Was = Shown;
			Shown = std::max(0.0, Shown - 1.6 / 60.0);
			if (DoorSlams(Was, Shown)) { ++Slams; FramesToSlam = F; }
		}
		std::snprintf(What, sizeof What, "a door clicked shut slams once, as it gets shut (%d slams, frame %d of the swing, not the click)", Slams, FramesToSlam);
		SIMTEST_CHECK(Slams == 1 && FramesToSlam >= 30, What);
		SIMTEST_CHECK(!DoorSlams(0.0, 0.0), "a door standing shut never slams");
		SIMTEST_CHECK(!DoorSlams(0.0, 0.1), "a door opening never slams");
		int Last = -1, Repeats = 0, Seen = 0;
		for (int I = 0; I < 200; ++I)
		{
			const int T = NextDoorTake(Last, I * 7 + I / 3);
			Repeats += T == Last ? 1 : 0;
			Seen |= 1 << T;
			SIMTEST_CHECK(T >= 0 && T < DoorTakes, "a take is one of the six");
			Last = T;
		}
		std::snprintf(What, sizeof What, "no take plays twice in a row (%d repeats) and every take is heard (mask %x)", Repeats, Seen);
		SIMTEST_CHECK(Repeats == 0 && Seen == (1 << DoorTakes) - 1, What);
		Place Locker, Tailgate, Lid, Cab;
		Locker.Id = "lockerDoorL0"; Locker.Drawn = EDrawn::Door;
		Tailgate.Id = "tailgate"; Tailgate.Drawn = EDrawn::Body;
		Lid.Id = "lid"; Lid.Drawn = EDrawn::Lid;
		Cab.Id = "doorL"; Cab.Drawn = EDrawn::Door;
		SIMTEST_CHECK(DoorVoiceOf(Locker, false) == EDoorVoice::Locker && DoorVoiceOf(Tailgate, false) == EDoorVoice::Tail && DoorVoiceOf(Lid, false) == EDoorVoice::Bonnet
			&& DoorVoiceOf(Cab, false) == EDoorVoice::Cab && DoorVoiceOf(Cab, true) == EDoorVoice::Tail, "lockers, tailgates, bonnets, cab doors and a trailer's doors each have their voice");
	}
	return SimTest::Finish("door_test");
}
