// A truck as a new game stands her (Docs/NewTruck.md). 0.3.0-b5's Wayfarer came with no roof: her red roof
// is a shade off Dead Iron's tail-lamp red, so the exporter tagged it lamp glass. These check, for every kind
// in Data/Vehicles/index.json:
//   * as she comes (Teardown::Start), nothing is off her but her add-ons and what Dead Iron leaves off;
//   * every part that is on her has its mesh, with triangles, in surfaces vehicle.json lists;
//   * no part carries more lamp glass than a lamp has (a roof, a side or a door drawn as a lens);
//   * her roof sits on her cab: the windscreen frame, sides and tail window that hold it up reach its
//     underside (0.7.1: the Scout's and Wayfarer's raised roofs floated over their windows; RoofPillars).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "simtest.h"
#include "Vehicle/SimJson.h"
#include "Workshop/Glb.h"
#include "Workshop/PartsRegister.h"

using namespace DeadIronWorkshop;
using DeadIronSim::Json;
using DeadIronSim::V3;

namespace
{
// The most lamp glass one part has (m², every side): the most Dead Iron has is the Drover's frame, with
// its rows of red and amber marker lamps, 0.32; a roof drawn as a lens was 10.5, the Scout's spare-wheel hub 0.6.
constexpr double LampMost = 0.4;

// The parts that hold a roof up: each, where she has it, must reach the roof's underside (top within this
// much of it, m). Doors are not among them: the sides' top rail runs over them, as in Dead Iron.
const char* const RoofPillars[] = {"screenFrame", "sideL", "sideR", "tailWindow"};
constexpr double RoofReach = 0.01;

double Area(const GlbPrimitive& P)
{
	double A = 0;
	for (size_t I = 0; I + 2 < P.Idx.size(); I += 3)
	{
		const V3 a = P.Pos[P.Idx[I]], b = P.Pos[P.Idx[I + 1]], c = P.Pos[P.Idx[I + 2]];
		const V3 u = b - a, v = c - a;
		const double x = u.y * v.z - u.z * v.y, y = u.z * v.x - u.x * v.z, z = u.x * v.y - u.y * v.x;
		A += 0.5 * std::sqrt(x * x + y * y + z * z);
	}
	return A;
}
} // namespace

int main()
{
	Json Index;
	std::string Err;
	SIMTEST_CHECK(Json::ParseFile("Data/Vehicles/index.json", Index, &Err), ("index.json reads " + Err).c_str());
	const Json* Kinds = Index.Get("kinds");
	SIMTEST_CHECK(Kinds && Kinds->IsObject() && Kinds->Size() >= 9, "index.json lists the kinds");
	if (!Kinds) return SimTest::Finish("new_truck_test");
	for (const auto& KV : Kinds->O)
	{
		const std::string K = KV.first;
		const std::string Dir = "Data/Vehicles/" + K + "/";
		SIMTEST_SECTION((K + ": as a new game stands her").c_str());
		Register R;
		const bool bRead = R.LoadFile(Dir + "vehicle.json", &Err);
		SIMTEST_CHECK(bRead, (K + " vehicle.json reads " + Err).c_str());
		if (!bRead) continue;

		// Nothing off her but her add-ons and what Dead Iron leaves off every truck.
		Teardown T;
		T.Start(R, 0.0);
		std::string Off;
		for (const Place& P : R.Places)
			if (T.IsGone(P.Id) != (P.bAddon || P.bLeftOff)) Off += " " + P.Id;
		SIMTEST_CHECK(Off.empty(), (K + ": every part but her add-ons on her (wrong:" + Off + ")").c_str());

		// Every part on her has a mesh with triangles, in the surfaces vehicle.json says.
		Json J;
		Json::ParseFile(Dir + "vehicle.json", J, nullptr);
		const Json* Parts = J.Get("parts");
		std::string NoMesh, WrongSurfaces, Lamps;
		std::map<std::string, std::pair<double, double>> Height;   // part: lowest, highest point (m, design y)
		size_t On = 0;
		if (Parts && Parts->IsArray())
			for (const Json& E : Parts->A)
			{
				const std::string Id = E.Str("id");
				if (E.Bool("leftOff")) continue;
				++On;
				std::vector<GlbPrimitive> Prims;
				std::string Why;
				size_t Tris = 0;
				if (!ReadGlb(Dir + E.Str("file"), Prims, &Why)) Prims.clear();
				for (const GlbPrimitive& P : Prims) Tris += P.Idx.size() / 3;
				if (Tris == 0)
				{
					NoMesh += " " + Id;
					continue;
				}
				std::set<std::string> Have, Said;
				double Lamp = 0;
				for (const GlbPrimitive& P : Prims)
				{
					Have.insert(P.Material);
					if (P.Material.rfind("lamp_", 0) == 0) Lamp += Area(P);
				}
				if (const Json* S = E.Get("surfaces"))
					for (const Json& X : S->A) Said.insert(X.Str("tag"));
				if (Have != Said) WrongSurfaces += " " + Id;
				{
					// (A part's file is in its pivot's frame.)
					const Json* Pv = E.Get("pivot");
					const double Py = Pv && Pv->IsArray() ? Pv->At(1) : 0.0;
					double Lo = 1e9, Hi = -1e9;
					for (const GlbPrimitive& P : Prims)
						for (const V3& X : P.Pos)
						{
							Lo = std::min(Lo, X.y + Py);
							Hi = std::max(Hi, X.y + Py);
						}
					Height[Id] = {Lo, Hi};
				}
				if (Lamp > LampMost)
				{
					char B[96];
					std::snprintf(B, sizeof B, " %s (%.2f m²)", Id.c_str(), Lamp);
					Lamps += B;
				}
			}
		SIMTEST_CHECK(On > 0, (K + ": she has parts").c_str());
		SIMTEST_CHECK(NoMesh.empty(), (K + ": every part on her has a mesh (none:" + NoMesh + ")").c_str());
		SIMTEST_CHECK(WrongSurfaces.empty(), (K + ": each mesh's surfaces are vehicle.json's (differ:" + WrongSurfaces + ")").c_str());
		SIMTEST_CHECK(Lamps.empty(), (K + ": no panel drawn as lamp glass (too much lens:" + Lamps + ")").c_str());

		// Her roof sits on her cab: every pillar she has reaches its underside, raised cab or not.
		if (Height.count("roof"))
		{
			const double Under = Height["roof"].first;
			std::string Short;
			int Pillars = 0;
			for (const char* Pl : RoofPillars)
			{
				if (!Height.count(Pl)) continue;
				++Pillars;
				const double Gap = Under - Height[Pl].second;
				if (Gap > RoofReach)
				{
					char B[96];
					std::snprintf(B, sizeof B, " %s (%.0f mm under it)", Pl, Gap * 1000.0);
					Short += B;
				}
			}
			if (Pillars > 0)
				SIMTEST_CHECK(Short.empty(), (K + ": her roof sits on her windscreen frame, sides and tail window (short of it:" + Short + ")").c_str());
		}
	}

	// The two that went wrong, by name: their roofs are painted metal.
	for (const char* K : {"wayfarer", "scout"})
	{
		std::vector<GlbPrimitive> Prims;
		ReadGlb(std::string("Data/Vehicles/") + K + "/parts/roof.glb", Prims, nullptr);
		double Paint = 0, All = 0;
		for (const GlbPrimitive& P : Prims)
		{
			All += Area(P);
			if (P.Material.rfind("paint", 0) == 0) Paint += Area(P);
		}
		SIMTEST_CHECK(All > 0 && Paint > 0.9 * All, (std::string(K) + ": her roof is painted metal, not a lens").c_str());
	}
	return SimTest::Finish("new_truck_test");
}
