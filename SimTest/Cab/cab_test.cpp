// The driving seat, checked on every kind's real models (Data/Vehicles/<kind>/parts/*.glb, placed as
// the truck places them: Vehicle/DITruck BuildModel). Docs/CabView.md.
//
//   1. Every kind with an engine has a seat in Data/Vehicles/cabs.json.
//   2. Her driver's eye is clear of every surface of her by more than the camera's near plane and a
//      head's room (EyeClear), so nothing is cut open in front of the eyes: the bug of 0.2.0 was an
//      eye 27 cm inside her dashboard.
//   3. It is inside her cab: looking down, forward, left, right and back each meets her within
//      InsideReach (and up, her roof, but for a driver whose head is out of a hatch).
//   4. Every cab control is seen from the eye (nothing of hers between), and a look straight at it
//      picks it and not a neighbour (PickCabControl, the click's own rule).
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "simtest.h"
#include "Vehicle/Cab.h"
#include "Vehicle/SimJson.h"
#include "Workshop/Glb.h"

using namespace DeadIronSim;

namespace
{
// The camera's near plane (Config/DefaultEngine.ini NearClipPlane, 10 cm) and a margin for a head.
constexpr double EyeClear = 0.11;
// How far round the eye her cab must be.
constexpr double InsideReach = 1.6;
constexpr double RoofReach = 1.0;
// Drivers whose heads are out of a hatch (Dead Iron: the Thane's driver sits in her bow, head out).
bool HeadOut(const std::string& Kind) { return Kind == "thane"; }

struct FTri
{
	V3 A, B, C;
	std::string Part;
};

// Her parts as the truck hangs them: each part's mesh at its pivot, the glTF frame (x left, z
// forward) turned into her design frame (x right, -z forward).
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
		std::vector<DeadIronWorkshop::GlbPrimitive> Prims;
		if (!DeadIronWorkshop::ReadGlb("Data/Vehicles/" + Kind + "/" + P.Str("file"), Prims)) return false;
		auto Design = [&](const V3& G) { return V3(-(G.x + Pivot.x), G.y + Pivot.y, -(G.z + Pivot.z)); };
		for (const auto& Prim : Prims)
		{
			auto At = [&](size_t i) { return Design(Prim.Pos[Prim.Idx.empty() ? i : Prim.Idx[i]]); };
			const size_t N = Prim.Idx.empty() ? Prim.Pos.size() : Prim.Idx.size();
			for (size_t i = 0; i + 2 < N; i += 3) Out.push_back({At(i), At(i + 1), At(i + 2), P.Str("id")});
		}
	}
	return !Out.empty();
}

// The nearest point of a triangle to P (Ericson, Real-Time Collision Detection 5.1.5): its distance.
double TriDistance(const V3& P, const FTri& T)
{
	const V3 ab = T.B - T.A, ac = T.C - T.A, ap = P - T.A;
	const double d1 = ab.Dot(ap), d2 = ac.Dot(ap);
	if (d1 <= 0 && d2 <= 0) return ap.Length();
	const V3 bp = P - T.B;
	const double d3 = ab.Dot(bp), d4 = ac.Dot(bp);
	if (d3 >= 0 && d4 <= d3) return bp.Length();
	const double vc = d1 * d4 - d3 * d2;
	if (vc <= 0 && d1 >= 0 && d3 <= 0) return (P - (T.A + ab * (d1 / (d1 - d3)))).Length();
	const V3 cp = P - T.C;
	const double d5 = ab.Dot(cp), d6 = ac.Dot(cp);
	if (d6 >= 0 && d5 <= d6) return cp.Length();
	const double vb = d5 * d2 - d1 * d6;
	if (vb <= 0 && d2 >= 0 && d6 <= 0) return (P - (T.A + ac * (d2 / (d2 - d6)))).Length();
	const double va = d3 * d6 - d5 * d4;
	if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) return (P - (T.B + (T.C - T.B) * ((d4 - d3) / ((d4 - d3) + (d5 - d6))))).Length();
	const double den = 1.0 / (va + vb + vc);
	return (P - (T.A + ab * (vb * den) + ac * (vc * den))).Length();
}

// Where a ray first meets a triangle (Moller-Trumbore, both faces), or a negative number.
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

struct FHit
{
	double T = 1e9;
	const FTri* Tri = nullptr;
};
FHit FirstHit(const std::vector<FTri>& Tris, const V3& O, const V3& D)
{
	FHit H;
	for (const FTri& T : Tris)
	{
		const double t = RayHit(O, D, T);
		if (t > 0 && t < H.T) H = {t, &T};
	}
	return H;
}
} // namespace

int main()
{
	std::map<std::string, CabSeat> Cabs;
	std::string Err;
	SIMTEST_SECTION("cabs.json");
	if (!SIMTEST_CHECK(ReadCabsFile("Data/Vehicles/cabs.json", Cabs, &Err), "Data/Vehicles/cabs.json reads")) return SimTest::Finish("cab_test");

	// 1. Every kind that can be driven has a seat.
	Json Index;
	if (Json::ParseFile("Data/Vehicles/index.json", Index))
	{
		const Json* Kinds = Index.Get("kinds") ? Index.Get("kinds") : &Index;
		auto Each = [&](const std::string& Kind) {
			Json Spec;
			if (!Json::ParseFile("Data/Sim/Vehicles/" + Kind + ".json", Spec)) return;
			const Json* Tr = Spec.Get("trailer");
			if (Tr && !Tr->IsNull()) return;
			char What[160];
			std::snprintf(What, sizeof What, "%s, a kind with an engine, has a driving seat", Kind.c_str());
			SIMTEST_CHECK(Cabs.count(Kind) == 1, What);
		};
		if (Kinds->IsArray())
			for (const Json& K : Kinds->A) Each(K.IsObject() ? K.Str("kind", K.Str("id")) : K.S);
		else
			for (const auto& [K, _] : Kinds->O) Each(K);
	}

	for (const auto& [Kind, Seat] : Cabs)
	{
		char What[256];
		std::printf("%s\n", Kind.c_str());
		std::vector<FTri> Tris;
		std::snprintf(What, sizeof What, "%s: her part models load", Kind.c_str());
		if (!SIMTEST_CHECK(LoadKind(Kind, Tris), What)) continue;
		const V3 Eye = Seat.Eye;

		// 2. Clear of every surface.
		double Near = 1e9;
		std::string NearPart;
		for (const FTri& T : Tris)
		{
			const double d = TriDistance(Eye, T);
			if (d < Near) Near = d, NearPart = T.Part;
		}
		std::snprintf(What, sizeof What, "%s: her driver's eye (%.2f, %.2f, %.2f) is %.0f cm from her nearest surface (%s), more than %.0f",
			Kind.c_str(), Eye.x, Eye.y, Eye.z, Near * 100, NearPart.c_str(), EyeClear * 100);
		SIMTEST_CHECK(Near > EyeClear, What);

		// 2b. Every passenger's eye clear too (the person, 3 Dec 2026: the whole crew rides in the Scout and
		// the Wayfarer, two in every other truck).
		// (A new find still being built, Docs/NewVehicles.md, takes its crew from its research: one to three.)
		const bool bNew = SimTest::KindStage(Kind) != "in game";
		const size_t WantRiders = (Kind == "scout" || Kind == "wayfarer") ? 3 : 1;
		std::snprintf(What, sizeof What, "%s: %zu passenger seats (want %s)", Kind.c_str(), Seat.Riders.size(), bNew ? "1 to 3" : std::to_string(WantRiders).c_str());
		SIMTEST_CHECK(bNew ? (Seat.Riders.size() >= 1 && Seat.Riders.size() <= 3) : Seat.Riders.size() == WantRiders, What);
		for (size_t R = 0; R < Seat.Riders.size(); ++R)
		{
			const V3 Re = Seat.Riders[R];
			double RNear = 1e9;
			std::string RPart;
			for (const FTri& T : Tris)
			{
				const double d = TriDistance(Re, T);
				if (d < RNear) RNear = d, RPart = T.Part;
			}
			std::snprintf(What, sizeof What, "%s: passenger %zu's eye (%.2f, %.2f, %.2f) is %.0f cm from her nearest surface (%s)",
				Kind.c_str(), R + 1, Re.x, Re.y, Re.z, RNear * 100, RPart.c_str());
			SIMTEST_CHECK(RNear > EyeClear, What);
			// (Under her roof, if she has one: a ray straight up meets something.)
			if (R > 0)
			{
				const FHit Up = FirstHit(Tris, Re, V3(0, 1, 0));
				std::snprintf(What, sizeof What, "%s: passenger %zu sits under her roof (%s)", Kind.c_str(), R + 1, Up.Tri ? Up.Tri->Part.c_str() : "nothing over them");
				SIMTEST_CHECK(Up.Tri && Up.T < 0.8, What);
			}
		}

		// 3. Inside her cab.
		struct FLook { const char* Name; V3 Dir; double Reach; bool bNeeded; };
		const FLook Looks[] = {
			{"down", V3(0, -1, 0), HeadOut(Kind) ? 0.9 : InsideReach, true},
			{"forward", V3(0, 0, -1), InsideReach, !HeadOut(Kind)},
			// (Left at the belt line: her driver's window is open, as Dead Iron's, to lean out of.)
			{"left and down", V3(-1, -0.6, 0).Normalized(), InsideReach, !HeadOut(Kind)},
			// (Across her cab, past the passenger, at the belt line like the left: the rebuilt Wayfarer's roof is back
			// at its old height and her passenger's window is open, as her driver's, so a level look goes out of it.)
			{"right and down", V3(1, -0.6, 0).Normalized(), InsideReach + 0.6, !HeadOut(Kind)},
			// (A wagon's back view at head height goes over the rear seats to her tail window: the Wayfarer's 2.3 m.)
			{"back", V3(0, 0, 1), Kind == "wayfarer" ? 2.4 : InsideReach, !HeadOut(Kind)},
			{"up", V3(0, 1, 0), RoofReach, !HeadOut(Kind)},
		};
		for (const FLook& L : Looks)
		{
			if (!L.bNeeded) continue;
			const FHit H = FirstHit(Tris, Eye, L.Dir);
			std::snprintf(What, sizeof What, "%s: looking %s from the seat meets her (%s) within %.1f m (at %.2f)", Kind.c_str(), L.Name,
				H.Tri ? H.Tri->Part.c_str() : "nothing", L.Reach, H.Tri ? H.T : -1.0);
			SIMTEST_CHECK(H.Tri && H.T <= L.Reach, What);
		}

		// 4. Every control seen and picked from the eye.
		for (const CabControl& C : Seat.Controls)
		{
			const V3 To = C.At - Eye;
			const double Dist = To.Length();
			const V3 Dir = To * (1.0 / Dist);
			// Seen if a look at it, or at some of it (a lever's knob behind a spoke of the wheel), meets
			// nothing of hers short of it: its own shape and the panel it stands on are within its reach.
			const V3 Side = Dir.Cross(V3(0, 1, 0)).Normalized(), Up = Side.Cross(Dir);
			V3 SeenDir;
			double FirstMet = -1;
			bool bSeen = false;
			const double R = C.Reach * 0.6;
			const V3 Offsets[] = {V3(), Side * R, Side * -R, Up * R, Up * -R};
			for (const V3& O : Offsets)
			{
				const V3 Aim = (To + O).Normalized();
				const FHit H = FirstHit(Tris, Eye, Aim);
				if (FirstMet < 0 && H.Tri) FirstMet = H.T;
				if (!H.Tri || H.T >= (To + O).Length() - C.Reach - 0.03)
				{
					bSeen = true;
					SeenDir = Aim;
					break;
				}
			}
			std::snprintf(What, sizeof What, "%s: %s is seen from the seat (%.2f m; a look at its middle first meets her at %.2f)%s", Kind.c_str(), C.Id.c_str(), Dist, FirstMet,
				C.bByFeel ? " or worked by feel, under a head out of her hatch" : "");
			SIMTEST_CHECK(bSeen || (C.bByFeel && HeadOut(Kind)), What);
			if (bSeen)
			{
				const CabControl* SeenPick = PickCabControl(Seat, Eye, SeenDir);
				std::snprintf(What, sizeof What, "%s: a look at the part of %s that shows picks it (picked %s)", Kind.c_str(), C.Id.c_str(), SeenPick ? SeenPick->Id.c_str() : "nothing");
				SIMTEST_CHECK(SeenPick == &C, What);
			}
			const CabControl* Picked = PickCabControl(Seat, Eye, Dir);
			std::snprintf(What, sizeof What, "%s: a look at %s picks it (picked %s)", Kind.c_str(), C.Id.c_str(), Picked ? Picked->Id.c_str() : "nothing");
			SIMTEST_CHECK(Picked == &C, What);
			std::snprintf(What, sizeof What, "%s: %s is within a seated arm's reach (%.2f m)", Kind.c_str(), C.Id.c_str(), Dist);
			SIMTEST_CHECK(Dist < 1.2, What);
		}

		// The pick finds nothing looking straight up or out of the back.
		std::snprintf(What, sizeof What, "%s: a look up or back picks no control", Kind.c_str());
		SIMTEST_CHECK(!PickCabControl(Seat, Eye, V3(0, 1, 0)) && !PickCabControl(Seat, Eye, V3(0, 0, 1)), What);
	}
	return SimTest::Finish("cab_test");
}
