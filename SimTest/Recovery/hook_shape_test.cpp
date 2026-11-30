// The winch hook's shape (Source/DeadIron/Sim/Recovery/HookShape): a real forged hook, not a box (the
// person, 0.5.0: "Make the hooks on the trucks into actual hooks"). Each piece closed (every edge shared
// by two faces, one each way), every face turned out, the eye with a hole a thimble goes through, the
// throat open wide enough for a towing eye's bar, and about the size the box was. Docs/Recovery.md.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <tuple>

#include "Recovery/HookShape.h"
#include "simtest.h"

using namespace DeadIronSim;

namespace
{
// Faces out: each face's own normal (anticlockwise) agrees with its points' normals.
int FacesIn(const HookMesh& M)
{
	int Bad = 0;
	for (size_t t = 0; t + 2 < M.Tri.size(); t += 3)
	{
		const V3 &a = M.Pos[size_t(M.Tri[t])], &b = M.Pos[size_t(M.Tri[t + 1])], &c = M.Pos[size_t(M.Tri[t + 2])];
		const V3 F = (b - a).Cross(c - a);
		const V3 N = M.Nrm[size_t(M.Tri[t])] + M.Nrm[size_t(M.Tri[t + 1])] + M.Nrm[size_t(M.Tri[t + 2])];
		if (F.Dot(N) <= 0) Bad++;
	}
	return Bad;
}

// Closed: with points at one place taken as one, every edge is used once each way.
int OpenEdges(const HookMesh& M)
{
	std::map<std::tuple<long, long, long>, int> Id;
	std::vector<int> Of(M.Pos.size());
	for (size_t i = 0; i < M.Pos.size(); i++)
	{
		const auto K = std::make_tuple(std::lround(M.Pos[i].x * 1e6), std::lround(M.Pos[i].y * 1e6), std::lround(M.Pos[i].z * 1e6));
		auto It = Id.find(K);
		if (It == Id.end()) It = Id.emplace(K, int(Id.size())).first;
		Of[i] = It->second;
	}
	std::map<std::pair<int, int>, int> Edges;
	for (size_t t = 0; t + 2 < M.Tri.size(); t += 3)
		for (int e = 0; e < 3; e++)
		{
			const int p = Of[size_t(M.Tri[t + size_t(e)])], q = Of[size_t(M.Tri[t + size_t((e + 1) % 3)])];
			if (p != q) Edges[{p, q}]++;
		}
	int Open = 0;
	for (const auto& [E, n] : Edges)
	{
		auto It = Edges.find({E.second, E.first});
		if (n != 1 || It == Edges.end() || It->second != 1) Open++;
	}
	return Open;
}

void Bounds(const HookMesh& M, V3& Lo, V3& Hi)
{
	Lo = V3(1e9, 1e9, 1e9);
	Hi = V3(-1e9, -1e9, -1e9);
	for (const V3& p : M.Pos)
	{
		Lo = V3(std::fmin(Lo.x, p.x), std::fmin(Lo.y, p.y), std::fmin(Lo.z, p.z));
		Hi = V3(std::fmax(Hi.x, p.x), std::fmax(Hi.y, p.y), std::fmax(Hi.z, p.z));
	}
}
} // namespace

int main()
{
	SIMTEST_SECTION("The pieces it is made from are closed and face out");
	{
		const HookMesh R = Ring(V3(0, 0, 0), V3(1, 0, 0), 0.03, 0.01, 24, 10);
		SIMTEST_CHECK(OpenEdges(R) == 0 && FacesIn(R) == 0, "a ring");
		const HookMesh T = TaperedTube({V3(0, 0, 0), V3(0, 0, -0.05), V3(0.03, 0, -0.08)}, {0.01, 0.012, 0.006}, 12);
		SIMTEST_CHECK(OpenEdges(T) == 0, "a tube, capped at both ends, is closed");
		SIMTEST_CHECK(FacesIn(T) == 0, "and faces out");
		const HookMesh B = Box(V3(0, 0, 0), V3(0.1, 0.02, 0.003));
		SIMTEST_CHECK(OpenEdges(B) == 0 && FacesIn(B) == 0, "a box");
	}

	SIMTEST_SECTION("The winch hook");
	{
		const HookParts H = WinchHook();
		std::printf("  hook: %zu + %zu triangles, throat %.1f cm, seat at (%.3f, %.3f), tip at (%.3f, %.3f)\n", H.Body.Tri.size() / 3,
			H.Latch.Tri.size() / 3, H.Throat * 100, H.Seat.x, H.Seat.z, H.TipAt.x, H.TipAt.z);
		SIMTEST_CHECK(FacesIn(H.Body) == 0 && FacesIn(H.Latch) == 0, "every face of it faces out");
		SIMTEST_CHECK(OpenEdges(H.Latch) == 0, "its latch is a closed strip");
		V3 Lo, Hi;
		Bounds(H.Body, Lo, Hi);
		SIMTEST_NEAR(Hi.z, 0.0, 0.002, "the eye's top is at its origin (the cable's end)");
		SIMTEST_CHECK(-Lo.z > 0.13 && -Lo.z < 0.2, "it hangs 13 to 20 cm, as the box it replaces (16 cm) did");
		SIMTEST_CHECK(Hi.x - Lo.x > 0.08 && Hi.x - Lo.x < 0.12, "its bight is 8 to 12 cm across");
		SIMTEST_CHECK(Hi.y - Lo.y < 0.07, "and no thicker than its swivel eye is across: a forging, not a block");
		SIMTEST_CHECK(H.Throat > 0.03, "its throat takes a towing eye's 3 cm bar");
		SIMTEST_CHECK(H.TipAt.z > H.Seat.z + 0.03, "its point is turned up, well above where a ring sits");
		SIMTEST_CHECK(H.Seat.x > 0.02 && H.Seat.z < -0.1, "the seat is down in the bight, beside the shank");
		SIMTEST_CHECK(H.Body.Tri.size() / 3 < 2000, "under 2000 triangles: cheap enough for every truck");
		// The cable's loop links through the swivel eye, as chain links do (the person, 2026-11-30: "they
		// intersect but don't link"): the two rings' wires never meet, and the loop's bottom wire passes
		// through the eye's hole.
		SIMTEST_CHECK(OpenEdges(H.Loop) == 0 && FacesIn(H.Loop) == 0, "the cable's loop is a closed ring, faces out");
		double Closest = 1e9;
		for (int i = 0; i < 360; i++)
			for (int j = 0; j < 360; j++)
			{
				const double a = i * 3.14159265358979 / 180.0, b = j * 3.14159265358979 / 180.0;
				// The loop's wire middle (in x-z, about LoopC) and the eye's (in y-z, about EyeC).
				const double lx = H.LoopC.x + H.LoopR * std::cos(a), lz = H.LoopC.z + H.LoopR * std::sin(a);
				const double ey = H.EyeC.y + H.EyeR * std::cos(b), ez = H.EyeC.z + H.EyeR * std::sin(b);
				Closest = std::min(Closest, std::sqrt(lx * lx + ey * ey + (lz - ez) * (lz - ez)));
			}
		SIMTEST_CHECK(Closest >= H.LoopBar + H.EyeBar, "the loop's wire and the eye's bar never meet");
		const double Bottom = H.LoopC.z - H.LoopR;
		SIMTEST_CHECK(std::fabs(Bottom - H.EyeC.z) + H.LoopBar < H.EyeR - H.EyeBar, "the loop's bottom wire runs through the eye's hole: linked, not beside it");
		SIMTEST_CHECK(H.LoopC.z + H.LoopR > 0.0 && H.LineAt.z > 0.0, "the loop stands above the eye, the line coming into its top");
	}
	return SimTest::Finish("hook_shape_test");
}
