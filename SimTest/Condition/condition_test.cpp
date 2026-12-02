// A part's condition (Source/DeadIron/Sim/Condition, Docs/Condition.md): Dead Iron's rust field, the
// paint material's copy of it (Tools/vehicle_look/rust.hlsl, compiled here as C++) agreeing with it,
// where rust starts on the real parts (Data/Vehicles), holes by age, knocks from hits, dents pressed
// into a mesh, chips, and how blasting, primer and paint treat them.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "Condition/Condition.h"
#include "Condition/Damage.h"
#include "Condition/Filler.h"
#include "Condition/RustField.h"
#include "Workshop/Finish.h"
#include "Workshop/Glb.h"
#include "hlsl_shim.h"
#include "simtest.h"

namespace HlslShim
{
using uint = uint32_t;
#include "../../Tools/vehicle_look/rust.hlsl"
} // namespace HlslShim

using namespace DeadIronCondition;
using DeadIronSim::V3;

namespace
{
// A flat field: height 0, softness as set, a post if asked.
struct FFlat : DeadIronSim::ITerrain
{
	double Soft = 0;
	std::vector<DeadIronSim::Obstacle> Posts;
	double Height(double, double) const override { return 0; }
	double Softness(double, double) const override { return Soft; }
	int Surface(double, double) const override { return DeadIronSim::SurfaceGrass; }
	void ObstaclesNear(double, double, double, std::vector<DeadIronSim::Obstacle>& Out) const override { Out = Posts; }
};

// A part's triangles and rust boxes from its .glb, every surface or only one.
struct FPart
{
	PartGeom G;
	std::vector<float> Box;      // four a corner
	std::vector<V3> Nrm;
	std::vector<std::string> Tag;   // by triangle
};

bool LoadPart(const std::string& Kind, const std::string& Id, const V3& Pivot, FPart& Out)
{
	std::vector<DeadIronWorkshop::GlbPrimitive> Prims;
	if (!DeadIronWorkshop::ReadGlb("Data/Vehicles/" + Kind + "/parts/" + Id + ".glb", Prims)) return false;
	Out = FPart();
	Out.G.Id = Id;
	Out.G.Pivot = Pivot;
	for (const auto& P : Prims)
	{
		const uint32_t Base = uint32_t(Out.G.Pos.size());
		for (size_t i = 0; i < P.Pos.size(); i++)
		{
			Out.G.Pos.push_back(P.Pos[i]);
			Out.Nrm.push_back(i < P.Nrm.size() ? P.Nrm[i] : V3(0, 1, 0));
			for (int k = 0; k < 4; k++) Out.Box.push_back(P.Box.size() == P.Pos.size() * 4 ? P.Box[i * 4 + size_t(k)] : 0.f);
		}
		for (size_t i = 0; i + 2 < P.Idx.size(); i += 3)
		{
			for (int k = 0; k < 3; k++) Out.G.Idx.push_back(Base + P.Idx[i + size_t(k)]);
			Out.G.Painted.push_back(P.Material == "paint");
			Out.Tag.push_back(P.Material);
		}
	}
	Out.G.Bound();
	return !Out.G.Idx.empty();
}

// Samples over a part's painted triangles: each its design-frame point, its rust box and its face's up.
struct FSample
{
	V3 D;
	double B[4];
	double Up;
};
std::vector<FSample> Samples(const FPart& P, double PerM2 = 6000)
{
	std::vector<FSample> Out;
	Stream r(7);
	for (size_t t = 0; t < P.G.Painted.size(); t++)
	{
		if (!P.G.Painted[t]) continue;
		const uint32_t i0 = P.G.Idx[t * 3], i1 = P.G.Idx[t * 3 + 1], i2 = P.G.Idx[t * 3 + 2];
		const V3 A = P.G.Pos[i0], B = P.G.Pos[i1], C = P.G.Pos[i2];
		const double Area = (B - A).Cross(C - A).Length() / 2;
		// (By area: so many a square metre, a small face taking one only as often as its share.)
		const int n = int(std::floor(Area * PerM2 + r()));
		const V3 N = DirToPart((B - A).Cross(C - A).Normalized());   // (a direction: the same flip either way)
		for (int k = 0; k < n; k++)
		{
			double u = r(), v = r();
			if (u + v > 1) u = 1 - u, v = 1 - v;
			const double w = 1 - u - v;
			FSample S;
			S.D = PartToDesign(P.G, A * w + B * u + C * v);
			for (int c = 0; c < 4; c++) S.B[c] = P.Box[i0 * 4 + uint32_t(c)] * w + P.Box[i1 * 4 + uint32_t(c)] * u + P.Box[i2 * 4 + uint32_t(c)] * v;
			S.Up = N.y;
			Out.push_back(S);
		}
	}
	return Out;
}
double EdgeOf(const FSample& S)
{
	const double LoB = S.B[2] < -0.5 ? -1 - S.B[2] : S.B[2];
	return std::min(std::min(S.B[0], S.B[1]), std::min(LoB, S.B[3]));
}
} // namespace

int main()
{
	HlslShim::FDIRust Shader;

	SIMTEST_SECTION("The rust field: the rules and the paint material's copy agree");
	{
		Stream r(3);
		double Worst = 0, WorstProne = 0, WorstAt = 0;
		for (int i = 0; i < 4000; i++)
		{
			const V3 P((r() - 0.5) * 9, r() * 3.5, (r() - 0.5) * 12);
			const double b0 = r() * 0.6, b1 = r() * 0.6, b2 = r() < 0.3 ? -1 - r() * 0.6 : r() * 0.6, b3 = r() * 0.6, up = r() * 2 - 1;
			Worst = std::max(Worst, std::fabs(Field(P) - Shader.RustField(HlslShim::float3(P.x, P.y, P.z))));
			WorstProne = std::max(WorstProne, std::fabs(Prone(b0, b1, b2, b3, P.y, up) - Shader.RustProne(float(b0), float(b1), float(b2), float(b3), float(P.y), float(up))));
			WorstAt = std::max(WorstAt, std::fabs(At(P, Prone(b0, b1, b2, b3, P.y, up)) - Shader.RustAt(HlslShim::float3(P.x, P.y, P.z), float(b0), float(b1), float(b2), float(b3), float(up))));
		}
		SIMTEST_CHECK(Worst < 2e-5, "the field: the shader's within 2e-5 of the rules' at 4000 points");
		SIMTEST_CHECK(WorstProne < 2e-5, "where rust starts: the same in both");
		SIMTEST_CHECK(WorstAt < 4e-5, "the field where rust has started: the same in both");
		SIMTEST_CHECK(std::fabs(Hash(0, 0, 0) - Shader.RustHash(0, 0, 0)) < 1e-7 && std::fabs(Hash(-7, 3, 11) - Shader.RustHash(-7, 3, 11)) < 1e-7, "the hash: the same whole numbers (to a float's last bit)");
		// (Build 23: the rust drew as big blocky pixels, Dead Iron's per-cell hash drawn at full resolution.)
		// The drawn detail is smooth: half a millimetre on, it never jumps as a hashed cell's edge does (the old
		// cells jumped up to 0.03 in the field, 0.75 in the scale's shade, 1 at a chip's edge).
		double JumpDrawn = 0, JumpCrust = 0, JumpChip = 0;
		for (int i = 0; i < 20000; i++)
		{
			const double x = 0.5 + i * 0.0005, y = 0.4 + i * 0.00013, z = 0.2;
			const HlslShim::float3 A{float(x), float(y), float(z)}, B{float(x + 0.0005), float(y), float(z)};
			JumpDrawn = std::max(JumpDrawn, double(std::fabs(Shader.RustDrawn(A, 0.3f, 0.3f, 0.3f, 0.3f, 0.f) - Shader.RustDrawn(B, 0.3f, 0.3f, 0.3f, 0.3f, 0.f))));
			JumpCrust = std::max(JumpCrust, double(std::fabs(Shader.CrustShade(A, 0.5f, 0.f) - Shader.CrustShade(B, 0.5f, 0.f))));
			// (The dent's chips in cm: the same walk, a tenth of a millimetre a step: their edge is crisp, but not a cell's.)
			const HlslShim::float3 Ac{float(x * 100), float(y * 100), float(z * 100)}, Bc{float(x * 100 + 0.01), float(y * 100), float(z * 100)};
			const HlslShim::float4 Dent{float(x * 100 + 3), float(y * 100), float(z * 100), 20.f};
			JumpChip = std::max(JumpChip, double(std::fabs(Shader.ChipAt(Ac, Dent, 0.7f, 0.5f) - Shader.ChipAt(Bc, Dent, 0.7f, 0.5f))));
		}
		SIMTEST_CHECK(JumpDrawn < 0.008, "the drawn field's ragged edge is smooth (no hashed cells)");
		SIMTEST_CHECK(JumpCrust < 0.25, "thick scale's shading is smooth (no blocky pixels)");
		SIMTEST_CHECK(JumpChip < 0.5, "a dent's paint chips have smooth edges (no blocky pixels)");
		// Dead Iron's own numbers (src/sim/rustField.ts run in Node at 64766a9).
		SIMTEST_NEAR(Hash(0, 0, 0), 0.6751788365654647, 1e-12, "the hash at the origin, as Dead Iron's");
		SIMTEST_NEAR(Field(V3(0.3, 1.2, -0.7)), 0.49044603108152474, 1e-12, "the field at a point, as Dead Iron's");
		SIMTEST_NEAR(Prone(0.02, 0.5, 0.5, 0.5, 2.0), 0.95703125, 1e-12, "where rust starts by a lower lip, as Dead Iron's");
		SIMTEST_NEAR(At(V3(1, 2, 3), 0.4), 0.2829348335387251, 1e-12, "the field where rust has started, as Dead Iron's");
		SIMTEST_NEAR(CutFor(0.2), 0.38561956571400635, 1e-12, "the cut for a fifth of the surface, as Dead Iron's");
	}

	SIMTEST_SECTION("Cuts: each takes its share of the surface");
	{
		Stream r(99);
		std::vector<double> F;
		for (int i = 0; i < 20000; i++) F.push_back(Field(V3(r() * 6 - 3, r() * 6 - 3, r() * 6 - 3)));
		for (double Share : {0.05, 0.2, 0.5})
		{
			const double Cut = CutFor(Share);
			const double Under = double(std::count_if(F.begin(), F.end(), [&](double v) { return v < Cut; })) / double(F.size());
			char W[96];
			std::snprintf(W, sizeof W, "CutFor(%.2f) has %.3f of the field under it", Share, Under);
			SIMTEST_NEAR(Under, Share, 0.02, W);
		}
		SIMTEST_CHECK(CutFor(0) == -1 && BloomCut(0.05) == -1 && HoleCut(0) == -1, "a sound part has none of them");
		SIMTEST_CHECK(BloomCut(0.6) > BloomCut(0.3) && HoleCut(1) > HoleCut(0.3), "more rust, more of it rusted");
		SIMTEST_CHECK(ThickCut(0.6, 0.5) > HoleCut(0.5), "thick scale reaches further than the holes it rings");
		SIMTEST_CHECK(HolesOfAge(0.4) == 0 && HolesOfAge(0.45) == 0 && HolesOfAge(1) == 1, "rusted through from age 0.45 (Dead Iron decay.holesFrom), all of it by 1");
	}

	SIMTEST_SECTION("Where rust starts: edges, lower lips, floors that hold water, low on her");
	{
		const double Mid = Prone(0.5, 0.5, 0.5, 0.5, 2.0, 0);
		SIMTEST_NEAR(Mid, 0, 1e-12, "the middle of a high panel: nothing");
		SIMTEST_NEAR(Prone(0.5, 0.5, 0.01, 0.5, 2.0, 0), 0.75 * (1 - 0.01 / 0.07 * 0.01 / 0.07 * (3 - 2 * 0.01 / 0.07)), 1e-9, "1 cm from a side edge: Dead Iron's edge weight");
		SIMTEST_CHECK(Prone(0.02, 0.5, 0.5, 0.5, 2.0, 0) > Prone(0.5, 0.5, 0.5, 0.5, 2.0, 0) + 0.8, "the lower lip of an upright panel (a door's bottom, a tailgate's base)");
		SIMTEST_CHECK(Prone(0.5, 0.5, -1.5, 0.5, 1.2, 0.95) > Prone(0.5, 0.5, -1.5, 0.5, 1.2, -0.95) + 0.1, "a floor facing up holds water (a footwell, her bed); its underside doesn't");
		SIMTEST_CHECK(Prone(0.5, 0.5, -1.05, 0.5, 1.2, 0.95) > Prone(0.5, 0.5, -1.5, 0.5, 1.2, 0.95), "worst where the floor meets its walls");
		SIMTEST_CHECK(Prone(0, 0, 0, 0, 0.3, 0) > Prone(0, 0, 0, 0, 1.5, 0), "low on her (her sills, round the wheels) more than high up");
	}

	SIMTEST_SECTION("Every vehicle's parts carry where rust starts (the exporter's rust boxes)");
	{
		for (const char* Kind : {"ranger", "surveyor", "carrier", "drover", "scout", "wayfarer", "colossus", "sixty", "thane"})
		{
			int Paint = 0, WithBox = 0;
			for (const char* Id : {"shell", "doorL", "bonnetL", "wingL", "tailgate", "bumper", "lid", "bedSideL", "cabSideL"})
			{
				std::vector<DeadIronWorkshop::GlbPrimitive> Prims;
				if (!DeadIronWorkshop::ReadGlb(std::string("Data/Vehicles/") + Kind + "/parts/" + Id + ".glb", Prims)) continue;
				for (const auto& P : Prims)
				{
					if (P.Material.rfind("paint", 0) != 0) continue;
					Paint++;
					bool bSome = P.Box.size() == P.Pos.size() * 4;
					double Sum = 0;
					for (float v : P.Box) Sum += std::fabs(v);
					WithBox += bSome && Sum > 0;
				}
			}
			char W[96];
			std::snprintf(W, sizeof W, "%s: every painted surface has its rust boxes (%d of %d)", Kind, WithBox, Paint);
			SIMTEST_CHECK(Paint > 0 && WithBox == Paint, W);
		}
	}

	SIMTEST_SECTION("The Ranger's door: rust at its edges and bottom first, holes at age 1");
	{
		FPart Door;
		SIMTEST_CHECK(LoadPart("ranger", "doorL", V3(1.114, 0, 1.196), Door), "reads her left door");
		const std::vector<FSample> S = Samples(Door);
		SIMTEST_CHECK(S.size() > 500, "samples over its painted face");
		const double Bloom = BloomCut(0.35);
		int EdgeN = 0, EdgeR = 0, MidN = 0, MidR = 0, LowN = 0, LowR = 0, HighN = 0, HighR = 0;
		for (const FSample& s : S)
		{
			const bool bRust = At(s.D, Prone(s.B[0], s.B[1], s.B[2], s.B[3], s.D.y, s.Up)) < Bloom;
			if (EdgeOf(s) < 0.05) EdgeN++, EdgeR += bRust;
			else if (EdgeOf(s) > 0.2) MidN++, MidR += bRust;
			if (s.B[2] > -0.5)
			{
				if (s.B[0] < 0.12) LowN++, LowR += bRust;
				else if (s.B[0] > 0.4) HighN++, HighR += bRust;
			}
		}
		const double Edge = double(EdgeR) / std::max(1, EdgeN), Mid = double(MidR) / std::max(1, MidN);
		const double Low = double(LowR) / std::max(1, LowN), High = double(HighR) / std::max(1, HighN);
		std::printf("       rust 0.35: edges %.2f, middle %.2f; lower lip %.2f, higher up %.2f\n", Edge, Mid, Low, High);
		SIMTEST_CHECK(Edge > Mid * 1.5 && Edge > 0.3, "its edges rust first");
		SIMTEST_CHECK(Low > High * 1.5, "its lower lip more than higher up (water runs down and sits there)");
		const double Hole = HoleCut(HolesOfAge(1.0));
		int Holes = 0, HolesLow = 0;
		for (const FSample& s : S)
			if (At(s.D, Prone(s.B[0], s.B[1], s.B[2], s.B[3], s.D.y, s.Up)) < Hole)
			{
				Holes++;
				HolesLow += s.B[2] > -0.5 && s.B[0] < 0.2;
			}
		std::printf("       age 1: %.1f %% of it rusted through, %d of %d holes along its bottom 20 cm\n", 100.0 * Holes / S.size(), HolesLow, Holes);
		SIMTEST_CHECK(Holes > 0 && Holes < int(S.size()) / 2, "an old wreck's door is holed, not gone");
		SIMTEST_CHECK(HoleCut(HolesOfAge(0.4)) == -1, "a tired truck's has none");
	}

	SIMTEST_SECTION("The Ranger's load bed is steel: its floor rusts where water lies, and holes when she is old");
	{
		FPart Bed;
		SIMTEST_CHECK(LoadPart("ranger", "fixed", V3(0, 0, 0), Bed), "reads her frame and bed");
		std::vector<FSample> Floor;
		for (const FSample& s : Samples(Bed))
			if (s.Up > 0.9 && s.D.y > 1.2 && s.D.y < 1.5 && s.D.z > 0.3) Floor.push_back(s);
		SIMTEST_CHECK(Floor.size() > 500, "her bed floor is painted steel (Dead Iron drew planks)");
		const double Bloom = BloomCut(0.35), Hole = HoleCut(HolesOfAge(0.95));
		int R = 0, H = 0;
		for (const FSample& s : Floor)
		{
			const double f = At(s.D, Prone(s.B[0], s.B[1], s.B[2], s.B[3], s.D.y, s.Up));
			R += f < Bloom, H += f < Hole;
		}
		std::printf("       bed floor at rust 0.35: %.2f rusty; age 0.95: %.1f %% rusted through\n", double(R) / Floor.size(), 100.0 * H / Floor.size());
		SIMTEST_CHECK(double(R) / Floor.size() > 0.1, "water lies on it: far more of it rusts than a door's middle (0.01)");
		SIMTEST_CHECK(H > 0, "an old one is holed");
		SIMTEST_CHECK(Holey("fixed", "paint"), "and it rusts through (sheet metal, not her frame rails)");
	}

	SIMTEST_SECTION("Knocks: a drop onto her roof, a slow bump, soft ground, a tree");
	{
		SIMTEST_CHECK(!SkinOf("ranger").empty() && SkinOf("thane").empty(), "the Ranger has a damage skin, the tank none");
		FFlat Ground;
		const V3 Com(0, 1.1, 0);
		auto Drop = [&](double Speed, double Soft, std::vector<Knock>& K) {
			Ground.Soft = Soft;
			SkinMemory M;
			Pose P;
			// Upside down, her roof (2.65 m up her) just over the ground, then a tick later in it.
			P.Rot = DeadIronSim::Quat::FromAxisAngle(V3(0, 0, 1), 3.14159265358979);
			P.Pos = V3(0, 2.65 - 1.1 + 0.02, 0);
			StepDamage("ranger", P, Com, 7000, Ground, K, M);
			P.Pos.y -= 0.05;
			P.Vel = V3(0, -Speed, 0);
			return StepDamage("ranger", P, Com, 7000, Ground, K, M);
		};
		std::vector<Knock> Hard, Slow, Soft;
		const std::vector<double> H = Drop(9, 0, Hard);
		Drop(3.5, 0, Slow);
		Drop(9, 1, Soft);
		SIMTEST_CHECK(!H.empty() && !Hard.empty(), "landing on her roof at 9 m/s dents it");
		SIMTEST_CHECK(Hard.size() <= size_t(Damage().PerTick), "at most three places a tick");
		SIMTEST_CHECK(Slow.empty(), "3.5 m/s (under the 4 m/s threshold) springs back");
		bool bUp = !Hard.empty();
		for (const Knock& K : Hard) bUp = bUp && K.At.y > 2.5 && K.Into.y < -0.9;
		SIMTEST_CHECK(bUp, "on her roof, pressed down into her");
		SIMTEST_CHECK(!Soft.empty() && Soft[0].Depth < Hard[0].Depth, "soft ground gives way: a shallower dent");
		// (Dead Iron's rule by hand: E = 1/2 m share/places (v^2 - 16), depth = E / (crush m/1000), at most 0.16.)
		const double E = 0.5 * 7000 * (0.5 / Hard.size()) * (81 - 16);
		SIMTEST_NEAR(Hard[0].Depth, std::min(0.16, std::round(E / (20000 * 7.0) * 1000) / 1000), 1e-9, "as deep as the energy rule says");
		// Driven into a tree at 7 m/s.
		Ground.Soft = 0;
		Ground.Posts = {{0, -4.2, 0.3}};
		std::vector<Knock> Tree;
		SkinMemory M;
		Pose P;
		// (She faces -z: her bumper's front at -3.4 m.)
		P.Pos = V3(0, 1.1, -0.4);
		StepDamage("ranger", P, Com, 7000, Ground, Tree, M);
		P.Pos.z = -0.6;
		P.Vel = V3(0, 0, -7);
		StepDamage("ranger", P, Com, 7000, Ground, Tree, M);
		SIMTEST_CHECK(!Tree.empty() && Tree[0].Into.z > 0.8 && Tree[0].At.z < -3, "a tree at 7 m/s dents her front (into her, backward)");
		// A truck looked at for the first time already lying in the ground is not hit.
		std::vector<Knock> First;
		SkinMemory M2;
		P.Pos = V3(0, 0.3, 20);
		P.Vel = V3(0, -9, 0);
		Ground.Posts.clear();
		StepDamage("ranger", P, Com, 7000, Ground, First, M2);
		SIMTEST_CHECK(First.empty(), "a truck made in the ground is not hit (her first tick)");
	}

	SIMTEST_SECTION("Knocks merge and are kept to forty");
	{
		std::vector<Knock> L;
		AddKnock(L, V3(1, 1, 1), V3(-1, 0, 0), 0.05, 1);
		AddKnock(L, V3(1, 1.1, 1), V3(-1, 0, 0), 0.05, 2);
		SIMTEST_CHECK(L.size() == 1 && std::fabs(L[0].Depth - 0.08) < 1e-9, "a second knock within 30 cm deepens the first (by 0.6 of it)");
		for (int i = 0; i < 60; i++) AddKnock(L, V3(i * 0.5, 0, 0), V3(0, -1, 0), 0.02, i);
		SIMTEST_CHECK(L.size() == 40, "at most forty");
		std::vector<Dent> D1, D2;
		Crumple(V3(0, 1, 0), V3(-1, 0, 0), 0.5, 0.12, 77, D1);
		Crumple(V3(0, 1, 0), V3(-1, 0, 0), 0.5, 0.12, 77, D2);
		bool bSame = D1.size() == D2.size();
		for (size_t i = 0; bSame && i < D1.size(); i++) bSame = D1[i].At.x == D2[i].At.x && D1[i].Depth == D2[i].Depth;
		SIMTEST_CHECK(D1.size() >= 4 && bSame, "crumpled the same way from the same seed (every machine draws the same)");
		SIMTEST_CHECK(D1[0].Flat > 0, "a wide one (over 42 cm) is crushed flat-floored");
	}

	SIMTEST_SECTION("Pressing a dent into a flat panel");
	{
		// A metre square in x y (cm), facing +z, two triangles; each corner: position, normal.
		Mesh M;
		M.Stride = 6, M.Pos = 0, M.Nrm = 3;
		auto Corner = [&](double x, double y) { M.V.insert(M.V.end(), {float(x), float(y), 0.f, 0.f, 0.f, 1.f}); };
		Corner(0, 0), Corner(100, 0), Corner(100, 100);
		Corner(0, 0), Corner(100, 100), Corner(0, 100);
		std::vector<Dent> D = {{V3(0.5, 0.5, 0), V3(0, 0, -1), 0.3, 0.06, 0}};
		const int Moved = Press(M, D, 100.0);
		SIMTEST_CHECK(M.Corners() > 100, "cut finer where the dent reaches");
		SIMTEST_CHECK(Moved > 20, "the corners within it pressed in");
		double Deepest = 0, AtEdge = 0, Tilt = 0;
		for (size_t i = 0; i < M.Corners(); i++)
		{
			const float* v = &M.V[i * 6];
			Deepest = std::min(Deepest, double(v[2]));
			const double r = std::sqrt((v[0] - 50) * (v[0] - 50) + (v[1] - 50) * (v[1] - 50));
			if (r > 31) AtEdge = std::max(AtEdge, std::fabs(double(v[2])));
			if (r > 8 && r < 25 && v[0] > 50 + 5) Tilt = std::max(Tilt, double(-v[3]));
		}
		SIMTEST_NEAR(Deepest, -6, 0.6, "6 cm deep in its middle");
		SIMTEST_NEAR(AtEdge, 0, 1e-6, "nothing outside its reach");
		SIMTEST_CHECK(Tilt > 0.05, "the hollow's sides face in toward its middle (lit as a dent)");
	}

	SIMTEST_SECTION("A dent's crease: a sharp kinked fold, the paint cracked open along it");
	{
		const V3 At(0.5, 0.5, 0), Into(0, 0, -1);
		const Crease C = CreaseOf(At, Into, 0.3, 0.06, 41);
		const Crease C2 = CreaseOf(At, Into, 0.3, 0.06, 41);
		SIMTEST_CHECK(C.A.x == C2.A.x && C.K.y == C2.K.y && C.B.z == C2.B.z, "the same crease from the same dent (every machine draws the same)");
		SIMTEST_CHECK(std::fabs(C.A.z) < 1e-9 && std::fabs(C.K.z) < 1e-9 && std::fabs(C.B.z) < 1e-9, "on the panel, across the way in");
		const double Long = (C.K - C.A).Length() + (C.B - C.K).Length();
		SIMTEST_CHECK(Long > 0.3 && Long < 0.55, "1.2 to 1.6 of the radius long");
		SIMTEST_CHECK((C.A - At).Length() < 0.3 && (C.B - At).Length() < 0.3, "within the dent");
		SIMTEST_NEAR(C.Wide, 0.024, 1e-9, "its fold 8% of the radius either side");
		SIMTEST_NEAR(C.Depth, 0.03, 1e-9, "half as deep again as the dent");
		const Crease Flat = CreaseOf(At, Into, 0.3, 0.0, 41);
		SIMTEST_CHECK(Flat.Depth == 0 && Flat.A.x == C.A.x && Flat.K.y == C.K.y, "tapped out: flat, its line where it was (the cracked paint stays)");
		std::vector<Dent> All, Runs;
		Crumple(At, Into, 0.3, 0.06, 41, All);
		for (const Dent& D : All)
			if (D.Wide > 0) Runs.push_back(D);
		SIMTEST_CHECK(Runs.size() == 2 && Runs[0].Group == Runs[1].Group && Runs[0].Group > 0, "crumpled with its crease: two runs, one fold");
		std::vector<Dent> NoCrease;
		Crumple(At, Into, 0.3, 0.0, 41, NoCrease);
		bool bAny = false;
		for (const Dent& D : NoCrease) bAny = bAny || D.Wide > 0;
		SIMTEST_CHECK(!bAny, "a dent tapped flat has no fold to press");
		// Only the fold pressed into a flat metre (cm): deepest on its line, nothing a fold's width off it.
		Mesh M;
		M.Stride = 6, M.Pos = 0, M.Nrm = 3;
		auto Corner = [&](double x, double y) { M.V.insert(M.V.end(), {float(x), float(y), 0.f, 0.f, 0.f, 1.f}); };
		Corner(0, 0), Corner(100, 0), Corner(100, 100);
		Corner(0, 0), Corner(100, 100), Corner(0, 100);
		Press(M, Runs, 100.0);
		double Deepest = 0, Off = 0, Steep = 0;
		for (size_t i = 0; i < M.Corners(); i++)
		{
			const float* v = &M.V[i * 6];
			const V3 P(v[0] / 100.0, v[1] / 100.0, 0);
			const double Dist = std::min(ToRun(P, C.A, C.K, nullptr), ToRun(P, C.K, C.B, nullptr));
			Deepest = std::min(Deepest, double(v[2]));
			if (Dist > C.Wide * 1.05) Off = std::max(Off, std::fabs(double(v[2])));
			if (Dist > C.Wide * 0.2 && Dist < C.Wide * 0.8 && (P - C.K).Length() < 0.05) Steep = std::max(Steep, 1.0 - double(v[5]));
		}
		SIMTEST_CHECK(M.Corners() < 20000, "cut fine only along the fold");
		SIMTEST_NEAR(Deepest, -3, 0.5, "3 cm deep at its kink");
		SIMTEST_NEAR(Off, 0, 1e-6, "nothing a fold's width off its line");
		SIMTEST_CHECK(Steep > 0.3, "its sides steep (a sharp fold, lit as a crease)");
		// The paint material's crack along it (Tools/vehicle_look/rust.hlsl CreaseAt, cm).
		HlslShim::FDIRust Paint;
		const HlslShim::float4 A4(C.A.x * 100, C.A.y * 100, C.A.z * 100, C.Wide * 100), K4(C.K.x * 100, C.K.y * 100, 0, 0), B4(C.B.x * 100, C.B.y * 100, 0, 0);
		const V3 Mid = C.K + (C.A - C.K) * 0.1;
		const HlslShim::float3 OnLine(Mid.x * 100, Mid.y * 100, 0);
		const V3 Away = Mid + (C.K - C.A).Cross(V3(0, 0, 1)).Normalized() * 0.06;
		const HlslShim::float3 Off6(Away.x * 100, Away.y * 100, 0);
		SIMTEST_CHECK(Paint.CreaseAt(OnLine, A4, K4, B4, 0.8f, 0.5f).x > 0.9f, "the paint cracked open on its line");
		SIMTEST_CHECK(Paint.CreaseAt(Off6, A4, K4, B4, 0.8f, 0.5f).x == 0.0f, "and whole 6 cm off it");
		SIMTEST_CHECK(Paint.CreaseAt(OnLine, A4, K4, B4, 0.0f, 0.5f).x == 0.0f, "none once it is painted over (no chip)");
		SIMTEST_CHECK(Paint.CreaseAt(OnLine, A4, K4, B4, 0.8f, 0.5f).y > 0.5f, "its rust free to bleed out round it");
	}

	SIMTEST_SECTION("A knock on the Ranger's door: dented, chipped, rusting; primer covers; blasting keeps dents and holes");
	{
		FPart Door;
		LoadPart("ranger", "doorL", V3(1.114, 0, 1.196), Door);
		// Her left side faces -x in her design frame... her left is +x (design x right is her right? Dead
		// Iron: x right): the door's pivot (glTF x 1.114) is design x -1.114.
		Knock K;
		K.At = V3(-1.2, 1.4, -0.9);
		K.Into = V3(1, 0, 0);
		K.R = 0.3, K.Depth = 0.06, K.Seed = 5;
		PartDent PD;
		const bool bOn = DentOn(K, Door.G, PD);
		SIMTEST_CHECK(bOn, "a knock on her left side, 1.4 m up, finds her left door");
		if (bOn)
		{
			const V3 OnHer = PartToDesign(Door.G, PD.At);
			SIMTEST_CHECK(OnHer.x < -1.0 && OnHer.x > -1.3, "on its outer skin, where her side is drawn");
		}
		FFlat None;
		(void)None;
		DeadIronWorkshop::PartFinish F;
		DeadIronCondition::Starting(F, "doorL", 0.3, 11);
		AddDent(F, PD);
		SIMTEST_CHECK(F.Dents.size() == 1 && F.Dents[0].Chip > 0.5, "the knock cracks her paint off round it");
		DeadIronWorkshop::Weather(F, 10 * 60);
		SIMTEST_CHECK(ChipRust(F.Dents[0]) == 0, "bare a few minutes: still bright");
		DeadIronWorkshop::Weather(F, 3 * 3600);
		SIMTEST_CHECK(ChipRust(F.Dents[0]) > 0.5, "left a few hours: the chips have rusted");
		F.Rust = 0.1;
		DeadIronWorkshop::Job Prime;
		Prime.Act = DeadIronWorkshop::EAct::Prime;
		Prime.Quality = 0.9;
		SIMTEST_CHECK(DeadIronWorkshop::Check(F, Prime).empty(), "a lightly rusted door takes primer");
		DeadIronWorkshop::Apply(F, Prime, "door");
		SIMTEST_CHECK(F.Dents.size() == 1 && F.Dents[0].Chip == 0, "primer covers the chips; the dent stays");
		F.Holes = 0.4;
		DeadIronWorkshop::Job Blast;
		Blast.Act = DeadIronWorkshop::EAct::Blast;
		Blast.Quality = 0.95;
		DeadIronWorkshop::Apply(F, Blast, "door");
		SIMTEST_CHECK(F.Dents.size() == 1 && F.Holes == 0.4 && F.Rust == 0, "blasted: rust off, the dent and the holes still there");
		PartDent Again = PD;
		Again.At = PD.At + V3(0, 0.6, 0);
		AddDent(F, Again);
		SIMTEST_CHECK(F.Dents.size() == 2 && F.Dents[1].Chip == 0, "a knock on bare metal has no paint to chip");
		DeadIronWorkshop::PartFinish G = F;
		SIMTEST_CHECK(G == F, "finishes with dents compare equal");
		G.Dents[0].Depth += 0.01;
		SIMTEST_CHECK(!(G == F), "and differ when a dent does");
	}

	SIMTEST_SECTION("An old wreck: dents dealt onto bumpers, doors, wings first; every part its own rust");
	{
		std::vector<PartGeom> Parts;
		const char* Ids[] = {"bumper", "doorL", "doorR", "wingL", "wingR", "grille", "bonnetL", "bonnetR", "bedSideL", "bedSideR", "tailgate", "roof", "wheel0", "engine"};
		const V3 Piv[] = {{0, 0.9, 3.38}, {1.114, 0, 1.196}, {-1.114, 0, 1.196}, {0.95, 1.4, 2.2}, {-0.95, 1.4, 2.2}, {0, 1.5, 3.1}, {0.511, 1.75, 2.96},
			{-0.511, 1.75, 2.96}, {1.18, 2, -1.8}, {-1.18, 2, -1.8}, {0, 1.47, -3.35}, {0, 2.74, 0.6}, {0.95, 0.4834, 1.95}, {0, 1.3, 2.15}};
		for (size_t i = 0; i < sizeof Ids / sizeof Ids[0]; i++)
		{
			FPart P;
			if (LoadPart("ranger", Ids[i], Piv[i], P)) Parts.push_back(P.G);
		}
		SIMTEST_CHECK(Parts.size() >= 12, "her body parts read");
		const auto Old = DealWreck(Parts, 1.0, 4242);
		const auto Again = DealWreck(Parts, 1.0, 4242);
		const auto Young = DealWreck(Parts, 0.0, 4242);
		size_t N = 0, NY = 0, OnWheel = 0;
		bool bSame = true;
		for (size_t i = 0; i < Parts.size(); i++)
		{
			N += Old[i].size(), NY += Young[i].size();
			if (Parts[i].Id == "wheel0" || Parts[i].Id == "engine") OnWheel += Old[i].size();
			bSame = bSame && Old[i].size() == Again[i].size();
		}
		std::printf("       age 1: %zu dents, age 0: %zu\n", N, NY);
		SIMTEST_CHECK(N >= 7 && N <= 9 && NY <= 1, "nine at age 1 (a few may miss), one at age 0 (Dead Iron decay.wreck.dents)");
		SIMTEST_CHECK(OnWheel == 0, "none on a wheel or the engine");
		SIMTEST_CHECK(bSame, "the same wreck from the same seed (every player sees the same)");
		bool bChipsRusted = true;
		for (const auto& L : Old)
			for (const PartDent& D : L) bChipsRusted = bChipsRusted && ChipRust(D) > 0.2;
		SIMTEST_CHECK(bChipsRusted, "an old wreck's chips long rusted");
		DeadIronWorkshop::PartFinish A, B, C;
		Starting(A, "doorL", 0.8, 3);
		Starting(B, "doorR", 0.8, 3);
		Starting(C, "doorL", 0.8, 3);
		SIMTEST_CHECK(A.Rust != B.Rust && A.Rust == C.Rust, "her doors rust differently, the same on every machine");
		SIMTEST_CHECK(A.Holes > 0 || B.Holes > 0, "at age 0.8 rotten through somewhere");
		SIMTEST_CHECK(Holey("doorL", "paint") && !Holey("doorL", "paint_frame") && !Holey("engine", "paint") && !Holey("wheel0", "paint"),
			"only body sheet metal rusts through (her frame, engine and wheels pit)");
	}
	SIMTEST_SECTION("Filling rust holes: blast, fill, sand, then prime with the rest of the panel");
	{
		using DeadIronWorkshop::EAct;
		using DeadIronWorkshop::Job;
		DeadIronWorkshop::PartFinish F;
		F.Rust = 0.6, F.Holes = HolesOfAge(0.95);
		SIMTEST_CHECK(HasHoles("doorL", F) && !HasHoles("engine", F), "an old door has holes to fill; the engine pits instead");
		SIMTEST_CHECK(!FillCheck("doorL", F).empty(), "filler won't go on rust: blast it first");
		DeadIronWorkshop::PartFinish Sound;
		SIMTEST_CHECK(FillCheck("doorL", Sound) == "No holes in it to fill.", "a sound door has nothing to fill");
		Job Blast;
		Blast.Act = EAct::Blast, Blast.Quality = 0.95;
		DeadIronWorkshop::Apply(F, Blast, "door");
		SIMTEST_CHECK(FillCheck("doorL", F).empty(), "blasted to bare metal, it can be filled");
		const double Cut = HoleCut(F.Holes);
		SIMTEST_CHECK(OpenCut(Cut, 0) == Cut && OpenCut(Cut, 0.5) < Cut && OpenCut(Cut, 1) == -1, "its holes close from the edge in as it fills, and are gone once full");
		// Holding the button: fills, then sands, then done; letting go part way loses nothing.
		double Held = 0;
		while (FillStage(F) == EFillStage::Fill && Held < 120) StepFiller(F, 0.25), Held += 0.25;
		std::printf("       filling took %.1f s held; ", Held);
		SIMTEST_CHECK(Held > 4 && Held < 40, "filling an old door's holes takes a few seconds to half a minute");
		Job Prime;
		Prime.Act = EAct::Prime;
		SIMTEST_CHECK(DeadIronWorkshop::Check(F, Prime) == "Sand the filler smooth first.", "primer waits until the filler is sanded");
		const double Was = F.Sanded;
		StepFiller(F, 1.0);
		const double Part = F.Sanded;
		DeadIronWorkshop::Weather(F, 600);
		SIMTEST_CHECK(Part > Was && F.Sanded == Part, "sanding carries on where it stopped");
		double Sand = 1;
		while (FillStage(F) == EFillStage::Sand && Sand < 120) StepFiller(F, 0.25), Sand += 0.25;
		std::printf("sanding %.1f s\n", Sand);
		SIMTEST_CHECK(FillStage(F) == EFillStage::Done && Sand < 30, "then it's smooth");
		SIMTEST_CHECK(FillCheck("doorL", F) == "Filled and sanded smooth. Prime it with the rest of the panel.", "the filler says what's next");
		SIMTEST_CHECK(DeadIronWorkshop::Check(F, Prime).empty(), "primer goes on over the filler");
		DeadIronWorkshop::Apply(F, Prime, "door");
		SIMTEST_CHECK(F.Filled == 1 && F.bPrimerTop && OpenCut(HoleCut(F.Holes), F.Filled) == -1, "primed with the rest of the panel: no hole left open");
		DeadIronWorkshop::Apply(F, Blast, "door");
		SIMTEST_CHECK(F.Filled == 1 && F.Sanded == 1, "blasting doesn't dig the filler out");
		DeadIronWorkshop::PartFinish Half;
		Half.Holes = 0.4, Half.bBlasted = true;
		StepFiller(Half, 2);
		SIMTEST_CHECK(DeadIronWorkshop::Check(Half, Prime) == "Finish filling its holes first.", "half filled, primer waits too");
	}
	return SimTest::Finish("condition_test");
}
