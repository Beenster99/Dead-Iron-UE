// Flung mud (Source/DeadIron/Sim/Mud, Docs/Mud.md): how much a tyre's tread picks up and lets go
// (FMudFling: the CPU's count, which the Niagara system NS_DIMudFling throws, flies and splats), the coat's
// layout (MudCoatLayout) against Tools/mud/coat.hlsl compiled here as C++, and Data/Mud's meshes. Where the
// mud lands and how the coat builds is the GPU's, checked in the engine by Tools/mud_drive_test.ps1.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "simtest.h"
#include "Mud/MudBody.h"
#include "Mud/MudFling.h"
#include "Mud/MudStuck.h"
#include "Mud/MudClumps.h"
#include "../VehicleLook/hlsl_shim.h"

namespace HlslShim
{
float4 Coat(float3 P, float3 Nl, float4 Cx, float4 Cy, float4 Plane, float Tile, float H)
{
#include "../../Tools/mud/coat.hlsl"
}
} // namespace HlslShim

using namespace DeadIronSim;

namespace
{
// A wheel of 0.4 m rolling forward (-z) at Speed m/s, its tread turning at Spin rad/s, on ground Soft.
FMudWheelIn Wheel(int64_t Id, double Speed, double Spin, double Soft, double Water = 0)
{
	FMudWheelIn W;
	W.Id = Id;
	W.Hub = V3(0, 0.4, 0);
	W.HubVel = V3(0, 0, -Speed);
	W.Radius = 0.4;
	W.Spin = Spin;
	W.bContact = true;
	W.Soft = Soft;
	W.Water = Water;
	return W;
}

struct FRun
{
	int Globs = 0, Specks = 0;
};
FRun Run(FMudFling& F, const FMudWheelIn& W, double Seconds)
{
	FRun R;
	for (int K = 0; K < int(Seconds * 60); ++K)
	{
		const FMudThrown T = F.Wheel(W, 1.0 / 60);
		R.Globs += T.Globs;
		R.Specks += T.Specks;
	}
	return R;
}

void PickUp()
{
	SIMTEST_SECTION("The tread picks mud up rolling through soft ground, none on firm");
	FMudFling F;
	Run(F, Wheel(1, 1.0, 2.5, 0.9), 10); // crawling through a bog (1 m/s, no slip)
	Run(F, Wheel(2, 1.0, 2.5, 0.05), 10); // the same on a firm track
	Run(F, Wheel(3, 1.0, 2.5, 0.4), 10);  // a soft track
	std::printf("       load: bog %.2f, soft %.2f, firm %.2f\n", F.Load(1), F.Load(3), F.Load(2));
	SIMTEST_CHECK(F.Load(1) > 0.5, "crawling through a bog cakes the tread");
	SIMTEST_CHECK(F.Load(2) == 0, "a firm track puts none on");
	SIMTEST_CHECK(F.Load(3) > 0 && F.Load(3) < F.Load(1), "a soft track some, less than a bog");
	FMudFling S;
	Run(S, Wheel(1, 1.0, 2.5, 0.9), 2);
	Run(S, Wheel(2, 1.0, 6.0, 0.9), 2); // spinning: the tread over the ground faster than she goes
	SIMTEST_CHECK(S.Load(2) > S.Load(1), "spinning in it picks up more than rolling");
	for (int K = 1; K <= 3; ++K) SIMTEST_CHECK(F.Load(K) >= 0 && F.Load(K) <= 1, "load stays 0..1");
}

void LetGo()
{
	SIMTEST_SECTION("It holds while the tread turns slowly and is slung off when the turn beats its hold");
	FMudFling F;
	const FRun Crawl = Run(F, Wheel(1, 1.0, 2.5, 0.9), 10);
	const double Caked = F.Load(1);
	std::printf("       crawling: %d globs, %d flecks thrown, load %.2f\n", Crawl.Globs, Crawl.Specks, Caked);
	SIMTEST_CHECK(Crawl.Globs + Crawl.Specks == 0, "crawling (w^2 r under 1 g) throws none");
	// Out onto the firm track at 50 km/h: the tread slings it all off.
	const FRun Fast = Run(F, Wheel(1, 14.0, 35.0, 0.05), 3);
	std::printf("       then 50 km/h on the track: %d globs, %d flecks, load %.3f\n", Fast.Globs, Fast.Specks, F.Load(1));
	SIMTEST_CHECK(Fast.Globs + Fast.Specks > 100, "speeding up on the track slings it off in a shower");
	SIMTEST_CHECK(F.Loose(1) < 0.05, "and the loose load on the tread is slung off");
	SIMTEST_CHECK(F.Packed(1) > 0.2, "but the mud pressed into its grooves stays");
	SIMTEST_CHECK(Fast.Specks > Fast.Globs, "mostly fine spray, some globs");
}

void Spinning()
{
	SIMTEST_SECTION("A tyre spinning in a bog throws a stream of it; deeper bog, globbier");
	FMudFling F;
	const FRun Bog = Run(F, Wheel(1, 0.3, 20.0, 0.95), 5);
	const FRun Soft = Run(F, Wheel(2, 0.3, 20.0, 0.35), 5);
	const FRun Firm = Run(F, Wheel(3, 0.3, 20.0, 0.02), 5);
	std::printf("       5 s spinning: bog %d globs + %d flecks, soft track %d + %d, firm %d + %d\n", Bog.Globs, Bog.Specks, Soft.Globs,
		Soft.Specks, Firm.Globs, Firm.Specks);
	SIMTEST_CHECK(Bog.Globs + Bog.Specks > 500, "a stream of it from the bog");
	SIMTEST_CHECK(Bog.Globs + Bog.Specks > Soft.Globs + Soft.Specks, "more from a bog than a soft track");
	SIMTEST_CHECK(Firm.Globs + Firm.Specks == 0, "none from a firm track");
	const double BogShare = double(Bog.Globs) / std::max(1, Bog.Globs + Bog.Specks);
	const double SoftShare = double(Soft.Globs) / std::max(1, Soft.Globs + Soft.Specks);
	SIMTEST_CHECK(BogShare > SoftShare, "a bog's globbier than a soft track's");
	const FMudFlingStats St = F.TakeStats();
	SIMTEST_CHECK(St.Thrown == Bog.Globs + Bog.Specks + Soft.Globs + Soft.Specks && St.Globs == Bog.Globs + Soft.Globs, "the stats count what was thrown");
	SIMTEST_CHECK(F.TakeStats().Thrown == 0, "and start again once taken");
}

void Water()
{
	SIMTEST_SECTION("Water: a ford washes the tread; a firm track rubs the packing out");
	FMudFling F;
	Run(F, Wheel(1, 1.0, 2.5, 0.9), 10);
	const double Caked = F.Load(1);
	const FRun Ford = Run(F, Wheel(1, 1.0, 2.5, 0.9, 0.3), 3);
	std::printf("       caked %.2f, after 3 s in a ford %.2f (%d globs)\n", Caked, F.Load(1), Ford.Globs);
	SIMTEST_CHECK(F.Load(1) < Caked * 0.1, "deep water takes it off the tread");
	FMudFling R;
	Run(R, Wheel(1, 1.0, 2.5, 0.9), 10);
	const double Before = R.Load(1);
	Run(R, Wheel(1, 2.0, 5.0, 0.0), 20); // slow on firm ground: under the sling
	std::printf("       firm track at 7 km/h for 20 s: %.2f to %.2f\n", Before, R.Load(1));
	SIMTEST_CHECK(R.Load(1) < Before && R.Load(1) > 0, "rolling on firm ground rubs some packing out");
}

void Forget()
{
	SIMTEST_SECTION("Wheels not seen are forgotten");
	FMudFling F;
	Run(F, Wheel(7, 1.0, 2.5, 0.9), 2);
	SIMTEST_CHECK(F.Load(7) > 0, "a wheel's load is kept");
	F.ForgetUnseen();
	SIMTEST_CHECK(F.Load(7) > 0, "seen since the last call: kept");
	F.ForgetUnseen();
	SIMTEST_CHECK(F.Load(7) == 0, "not seen since: forgotten");
	SIMTEST_CHECK(F.Wheel(Wheel(8, 1, 2.5, 0.9), 0).Globs == 0 && F.Load(8) == 0, "a zero step does nothing");
}

void Layout()
{
	SIMTEST_SECTION("The coat's layout: faces, layers, regions inside a tile, texels inside the atlas");
	using namespace MudCoatLayout;
	SIMTEST_CHECK(FaceOf(V3(-1, 0.2, 0.1)) == 0 && FaceOf(V3(1, 0, 0)) == 1 && FaceOf(V3(0, 0, -1)) == 2 && FaceOf(V3(0.1, 0, 1)) == 3 &&
			FaceOf(V3(0, 1, 0)) == 4 && FaceOf(V3(0, -1, 0)) == 5,
		"a normal falls on the face of its largest axis");
	bool bIn = true, bApart = true;
	std::vector<std::vector<int>> Boxes;
	for (int Face = 0; Face < 6; ++Face)
		for (int Layer = 0; Layer < (Face == 2 || Face == 3 ? 3 : 2); ++Layer) // sides, top, underside two; ends three
		{
			int X0, Y0, W, H;
			Region(Face, Layer, X0, Y0, W, H);
			if (W <= 0 || H <= 0) continue;
			bIn &= X0 >= 0 && Y0 >= 0 && X0 + W <= TileSize && Y0 + H <= TileSize;
			for (const auto& B : Boxes)
				bApart &= X0 >= B[0] + B[2] || B[0] >= X0 + W || Y0 >= B[1] + B[3] || B[1] >= Y0 + H;
			Boxes.push_back({X0, Y0, W, H});
		}
	SIMTEST_CHECK(Boxes.size() == 14, "every face has its layers");
	SIMTEST_CHECK(bIn, "every region inside the tile");
	SIMTEST_CHECK(bApart, "no two regions overlap");
	bool bTex = true;
	for (int Tile = 1; Tile <= 16; ++Tile)
		for (double A : {0.0, 0.5, 1.0})
			for (double B : {0.0, 0.5, 1.0})
			{
				int X, Y;
				Texel(Tile, 1, 0, A, B, X, Y);
				const int Tx = (Tile - 1) % 4 * TileSize, Ty = (Tile - 1) / 4 * TileSize;
				bTex &= X >= Tx && X < Tx + TileSize && Y >= Ty && Y < Ty + TileSize;
			}
	SIMTEST_CHECK(bTex, "a tile's texels stay in its own square of the atlas");
	const V3 Lo(-1.2, 0, -2.6), Hi(1.2, 2.6, 2.6);
	SIMTEST_CHECK(LayerOf(0, V3(-1.15, 1, 0), Lo, Hi) != LayerOf(0, V3(-0.6, 1, 0), Lo, Hi), "her skin and a surface deep inside on that side are apart");
}

void ShaderMatches()
{
	SIMTEST_SECTION("Tools/mud/coat.hlsl reads the coat where the coat was laid");
	// A light truck's coat box in her own frame (m): x across, y up from her ground line, z along.
	const V3 Lo(-1.2, 0.0, -2.6), Hi(1.2, 2.6, 2.6);
	const double Lx = Hi.x - Lo.x, Lz = Hi.z - Lo.z;
	using HlslShim::float3;
	using HlslShim::float4;
	// A part on her, in Unreal's axes (cm): turned Ang about her up and set Off from her ground line's
	// origin. Her Unreal (X, Y, Z) are the sim's (x, z, y).
	const double Ang = 0.6, Ca = std::cos(Ang), Sa = std::sin(Ang);
	const double OX = 30, OY = 55, OZ = -12;
	auto HerUnreal = [&](double X, double Y, double Z) { return V3(X * Ca - Y * Sa + OX, X * Sa + Y * Ca + OY, Z + OZ); };
	// Her x and z as covectors of the part's frame, giving 0..1 across her coat box (UDIMudSubsystem's sums).
	const float4 Cx(Ca / (100 * Lx), -Sa / (100 * Lx), 0, (Lo.x - OX / 100) / Lx);
	const float4 Cy(Sa / (100 * Lz), Ca / (100 * Lz), 0, (Lo.z - OY / 100) / Lz);
	const float4 Plane(0, 0, 1, -OZ);
	int Bad = 0, N = 0;
	for (int K = 0; K < 3000; ++K)
	{
		const double U1 = std::fmod(K * 0.618034, 1.0), U2 = std::fmod(K * 0.414214, 1.0), U3 = std::fmod(K * 0.732051, 1.0);
		const double X = -300 + 600 * U1, Y = -300 + 600 * U2, Z = 260 * U3;
		const V3 Hu = HerUnreal(X, Y, Z);
		const V3 P(Hu.x / 100, Hu.z / 100, Hu.y / 100); // her sim frame, m
		if (P.x < Lo.x || P.x > Hi.x || P.z < Lo.z || P.z > Hi.z || P.y < 0 || P.y > Hi.y) continue;
		const int FaceK = K % 6;
		const V3 Nh = FaceK == 0 ? V3(-1, 0, 0) : FaceK == 1 ? V3(1, 0, 0) : FaceK == 2 ? V3(0, 0, -1) : FaceK == 3 ? V3(0, 0, 1) : FaceK == 4 ? V3(0, 1, 0) : V3(0, -1, 0);
		// That normal in her Unreal axes, then turned back into the part's.
		const double Nx = Nh.x, Ny = Nh.z, Nz = Nh.y;
		const float3 Np(Nx * Ca + Ny * Sa, -Nx * Sa + Ny * Ca, Nz);
		const float4 R = HlslShim::Coat(float3(X, Y, Z), Np, Cx, Cy, Plane, 6, float(Hi.y * 100));
		const int Face = MudCoatLayout::FaceOf(Nh);
		double A, Bb, U, V;
		MudCoatLayout::FaceAB(Face, P, Lo, Hi, A, Bb);
		MudCoatLayout::TileUV(Face, MudCoatLayout::LayerOf(Face, P, Lo, Hi), A, Bb, U, V);
		// Tile 6 is the atlas's second row, second column.
		const double Ua = (1 + U) / 4, Va = (1 + V) / 4;
		++N;
		if (int(R.w) != Face || std::fabs(R.x - Ua) > 2e-4 || std::fabs(R.y - Va) > 2e-4 || R.z != 1) ++Bad;
	}
	std::printf("       %d points, %d read elsewhere\n", N, Bad);
	SIMTEST_CHECK(N > 300 && Bad == 0, "the shader and the coat agree on every face and layer");
	const float4 Off0 = HlslShim::Coat(float3(0, 0, 0), float3(1, 0, 0), Cx, Cy, Plane, 0, 200);
	SIMTEST_CHECK(Off0.z == 0, "a part with no coat set reads none");
}

// Data/Mud's OBJ (Tools/mud/make_mud_meshes.py): positions, normals, faces (v//vn).
struct FObj
{
	std::vector<V3> V, N;
	std::vector<int> F, FN; // three a face
	bool bRead = false;
	int Uvs = 0;
	bool bUvsOk = true; // every face's vt in range (Unreal's OBJ import ensures on one that isn't)
};

FObj ReadObj(const char* Path)
{
	FObj O;
	FILE* F = std::fopen(Path, "r");
	if (!F) return O;
	char Line[256];
	while (std::fgets(Line, sizeof(Line), F))
	{
		double X, Y, Z;
		int A, At, An, B, Bt, Bn, C, Ct, Cn;
		if (std::sscanf(Line, "v %lf %lf %lf", &X, &Y, &Z) == 3) O.V.push_back(V3(X, Y, Z));
		else if (std::sscanf(Line, "vn %lf %lf %lf", &X, &Y, &Z) == 3) O.N.push_back(V3(X, Y, Z));
		else if (std::sscanf(Line, "vt %lf %lf", &X, &Y) == 2) ++O.Uvs;
		else if (std::sscanf(Line, "f %d/%d/%d %d/%d/%d %d/%d/%d", &A, &At, &An, &B, &Bt, &Bn, &C, &Ct, &Cn) == 9)
		{
			O.bUvsOk &= At >= 1 && At <= O.Uvs && Bt >= 1 && Bt <= O.Uvs && Ct >= 1 && Ct <= O.Uvs;
			O.F.insert(O.F.end(), {A - 1, B - 1, C - 1});
			O.FN.insert(O.FN.end(), {An - 1, Bn - 1, Cn - 1});
		}
	}
	std::fclose(F);
	O.bRead = !O.V.empty();
	return O;
}

// What the user saw as "low poly": few faceted triangles. Each mesh must be round enough and smooth-shaded.
void Meshes()
{
	SIMTEST_SECTION("Meshes: smooth, closed, lumpy globs and round droplets (Data/Mud)");
	const char* Names[] = {"Data/Mud/glob0.obj", "Data/Mud/glob1.obj", "Data/Mud/glob2.obj", "Data/Mud/fleck.obj"};
	std::vector<double> Spreads;
	for (int K = 0; K < 4; ++K)
	{
		const bool bGlob = K < 3;
		FObj O = ReadObj(Names[K]);
		SIMTEST_CHECK(O.bRead, Names[K]);
		if (!O.bRead) continue;
		const size_t Tris = O.F.size() / 3;
		SIMTEST_CHECK(Tris == (bGlob ? 320u : 80u), bGlob ? "a glob is 320 triangles" : "a droplet is 80 triangles");
		SIMTEST_CHECK(O.N.size() == O.V.size(), "a normal for every vertex (smooth shading, not faceted)");
		SIMTEST_CHECK(O.Uvs == int(O.V.size()) && O.bUvsOk, "a uv for every vertex, every face's in range (for Unreal's OBJ import)");
		// Closed: every edge in exactly two faces, once each way (wound the same way round).
		std::map<std::pair<int, int>, int> Edges;
		bool bIndices = true;
		for (size_t I = 0; I < O.F.size(); I += 3)
			for (int E = 0; E < 3; ++E)
			{
				const int A = O.F[I + E], B = O.F[I + (E + 1) % 3];
				bIndices &= A >= 0 && B >= 0 && A < int(O.V.size()) && B < int(O.V.size()) && O.FN[I + E] == A;
				++Edges[{A, B}];
			}
		SIMTEST_CHECK(bIndices, "faces name real vertices and their own normals");
		bool bClosed = true;
		for (const auto& E : Edges) bClosed &= E.second == 1 && Edges.count({E.first.second, E.first.first}) == 1;
		SIMTEST_CHECK(bClosed, "closed, every edge shared once each way");
		// Normals: unit, outward, near the faces round them (smooth), and the faces wind outward.
		V3 Mid;
		for (const V3& P : O.V) Mid = Mid + P;
		Mid = Mid * (1.0 / double(O.V.size()));
		double WorstDot = 1, WorstLen = 0;
		int Inward = 0;
		for (size_t I = 0; I < O.F.size(); I += 3)
		{
			const V3 &A = O.V[O.F[I]], &B = O.V[O.F[I + 1]], &C = O.V[O.F[I + 2]];
			V3 Fn = (B - A).Cross(C - A);
			Fn = Fn * (1.0 / std::sqrt(Fn.LengthSq()));
			if (Fn.Dot((A + B + C) * (1.0 / 3) - Mid) <= 0) ++Inward;
			for (int E = 0; E < 3; ++E)
			{
				const V3& N = O.N[O.FN[I + E]];
				WorstLen = std::max(WorstLen, std::fabs(std::sqrt(N.LengthSq()) - 1.0));
				WorstDot = std::min(WorstDot, N.Dot(Fn));
			}
		}
		SIMTEST_CHECK(Inward == 0, "every face winds outward");
		SIMTEST_CHECK(WorstLen < 1e-3, "unit normals");
		SIMTEST_CHECK(WorstDot > 0.7, "each normal within 45 degrees of its faces (smooth, no creases)");
		// Size and shape: 100 cm across; a glob bulges (its radius varies), a droplet is round.
		double Lo = 1e9, Hi = 0, Top = 0, Side = 0;
		for (const V3& P : O.V)
		{
			const double R = std::sqrt((P - Mid).LengthSq());
			Lo = std::min(Lo, R), Hi = std::max(Hi, R);
			Top = std::max(Top, std::fabs(P.z - Mid.z)), Side = std::max(Side, std::fabs(P.x - Mid.x));
		}
		if (bGlob)
		{
			SIMTEST_CHECK(Hi < 75 && Lo > 25, "a glob is about a metre across (scaled to its size in the game)");
			SIMTEST_CHECK(Hi / Lo > 1.3, "and lumpy: its widest a third more than its narrowest");
			SIMTEST_CHECK(Top < Side, "and sagged (less tall than wide)");
			Spreads.push_back(Hi / Lo);
		}
		else
			SIMTEST_CHECK(Hi < 50.5 && Lo > 47, "a droplet is round, 100 cm across");
	}
	SIMTEST_CHECK(Spreads.size() == 3 && Spreads[0] != Spreads[1] && Spreads[1] != Spreads[2] && Spreads[0] != Spreads[2], "three shapes, each its own");
}
} // namespace

// ---- The person's mud rules (14 Dec 2026) ----

void Speed()
{
	SIMTEST_SECTION("Rule 1: more mud thrown from faster wheels (rolling on through a bog, no slip)");
	// Each speed its own fresh wheel, 10 s at a steady speed through the bog: what its tread throws.
	const double Speeds[] = {4.0, 8.0, 12.0, 16.0};
	int Thrown[4] = {};
	for (int K = 0; K < 4; ++K)
	{
		FMudFling F;
		const FRun R = Run(F, Wheel(1, Speeds[K], Speeds[K] / 0.4, 0.9), 10);
		Thrown[K] = R.Globs + R.Specks;
	}
	std::printf("       10 s through a bog at 4, 8, 12, 16 m/s: %d, %d, %d, %d thrown\n", Thrown[0], Thrown[1], Thrown[2], Thrown[3]);
	SIMTEST_CHECK(Thrown[0] < Thrown[1] && Thrown[1] < Thrown[2] && Thrown[2] < Thrown[3], "the faster the wheel, the more it throws");
	// In proportion to its speed once the turn flings it all off: twice the speed, about twice the mud. (Slower, a
	// wheel only just pulling harder than the mud holds keeps some of it: 4 m/s throws a little under its share.)
	const double Ratio = double(Thrown[3]) / std::max(1, Thrown[1]);
	std::printf("       16 m/s over 8 m/s: x%.2f\n", Ratio);
	SIMTEST_CHECK(Ratio > 1.7 && Ratio < 2.3, "about in proportion to its speed (x2 the speed, about x2 the mud)");
	FMudFling Slow;
	SIMTEST_CHECK(Run(Slow, Wheel(1, 1.0, 2.5, 0.9), 10).Specks == 0, "a crawl throws none: the tread packs instead");
}

void Ground()
{
	SIMTEST_SECTION("Rule 2: the ground says how much: most in the bog, little on the tracks, none on hard ground");
	auto At = [](double Soft) {
		FMudFling F;
		const FRun R = Run(F, Wheel(1, 8.0, 20.0, Soft), 10);
		return R.Globs + R.Specks;
	};
	// (A dry estate track's soil is 0.2-0.34 soft: FEstateGround::WaySoil; a bog 0.9; shed hardstanding 0.02.)
	const int Bog = At(0.9), Field = At(0.5), Track = At(0.27), Hard = At(0.02);
	std::printf("       10 s at 8 m/s: bog %d, soft field %d, dry track %d, hardstanding %d\n", Bog, Field, Track, Hard);
	SIMTEST_CHECK(Bog > Field && Field > Track && Track > Hard, "bog, field, track, hard: less each");
	SIMTEST_CHECK(Track * 5 < Bog, "a dry track throws under a fifth of a bog's");
	SIMTEST_CHECK(Hard == 0, "none off hard ground");
}

void Ford()
{
	SIMTEST_SECTION("Rule 2: a ford washes the wheels, as deep as the water stands");
	const FMudFordWash Dry = MudFordWash(0.0, 0.45, 20.0, 1.0 / 60);
	SIMTEST_CHECK(Dry.Under == 0 && Dry.Wash == 0, "no water, no washing");
	const FMudFordWash Shallow = MudFordWash(0.12, 0.45, 20.0, 1.0 / 60);
	const FMudFordWash Deep = MudFordWash(0.4, 0.45, 20.0, 1.0 / 60);
	SIMTEST_CHECK(Shallow.Under > 0.2 && Shallow.Under < 0.35, "a shallow ford washes its tread and its walls' outer edge");
	SIMTEST_CHECK(Deep.Under > 0.85, "a deep one washes it nearly to its hub (its rim's dish too)");
	const FMudFordWash Still = MudFordWash(0.4, 0.45, 0.0, 1.0 / 60);
	SIMTEST_CHECK(Deep.Wash > Still.Wash * 5, "turning through it washes it far faster than standing in it");
	double Coat = 1.0;
	for (int K = 0; K < 3 * 60; ++K) Coat *= 1.0 - MudFordWash(0.3, 0.45, 20.0, 1.0 / 60).Wash;
	std::printf("       caked wheel through a 30 cm ford for 3 s: %.2f of its coat left under the water\n", Coat);
	SIMTEST_CHECK(Coat < 0.2, "three seconds through a ford washes most of it off");
}

void Streak()
{
	SIMTEST_SECTION("Rule 5: mud has velocity; striking a face at a slant it streaks, square on it's a blob");
	const V3 Wall(0, 0, 1); // a face looking up z (any frame: dots and lengths only)
	// Square on at 8 m/s: a blob.
	const FMudStreak Square = MudStreak(V3(0, 0, -800), Wall, 3.0, EMudBit::Glob);
	SIMTEST_CHECK(Square.LengthCm == 0, "square on: a blob, no streak");
	// Glancing, 8 m/s along the face and 3 m/s into it: a streak along its way.
	const FMudStreak Glance = MudStreak(V3(800, 0, -300), Wall, 3.0, EMudBit::Glob);
	std::printf("       glob at 8 m/s along the face: streak %.1f cm, blob %.1f cm, tail %.1f cm\n", Glance.LengthCm, Glance.BlotCm, Glance.TailCm);
	SIMTEST_CHECK(Glance.LengthCm > 40 && Glance.LengthCm <= 80, "a streak of half a metre or more");
	SIMTEST_CHECK(Glance.Along.x > 0.99, "along the way it was going");
	SIMTEST_CHECK(Glance.TailCm < Glance.BlotCm, "a thin tail to a thicker blob");
	const FMudStreak Faster = MudStreak(V3(1300, 0, -300), Wall, 3.0, EMudBit::Glob);
	SIMTEST_CHECK(Faster.LengthCm > Glance.LengthCm, "faster along the face, longer");
	SIMTEST_CHECK(MudStreak(V3(5000, 0, -300), Wall, 3.0, EMudBit::Spray).LengthCm <= MudStreakConfig::MostCm, "never past the longest");
	const FMudStreak Clod = MudStreak(V3(800, 0, -300), Wall, 3.0, EMudBit::Clod);
	SIMTEST_CHECK(Clod.LengthCm < Glance.LengthCm, "a heavy clod stops shorter than a glob");
	const FMudStreak Hard = MudStreak(V3(0, 0, -2000), Wall, 3.0, EMudBit::Glob);
	SIMTEST_CHECK(Hard.BlotCm > Square.BlotCm, "harder into the face, a wider blob");
	// Her own mud striking her side as she goes: its velocity relative to her, so her speed taken off.
	const V3 Her(0, 1500, 0), Bit(0, 1400, -200); // both going on at ~15 m/s; the bit 1 m/s slower, 2 m/s into her side
	const FMudStreak Own = MudStreak(Bit - Her, V3(0, 0, 1), 2.0, EMudBit::Spray);
	SIMTEST_CHECK(Own.LengthCm < 2.0, "her own mud, all but keeping pace with her, leaves a short mark, not a 60 cm streak");
	// The Niagara system lays the same streak on the trucks' coats: the same sums in its text.
	std::ifstream In("Tools/mud/niagara_mud.hlsl");
	std::stringstream Ss;
	Ss << In.rdbuf();
	const std::string H = Ss.str();
	SIMTEST_CHECK(H.find("slen = min(80.0, 1.4 * (vtm * vtm - 0.25) * kshare)") != std::string::npos &&
			H.find("float kshare = kind == 0 ? 0.5 : (kind == 1 ? 0.8 : 1.0)") != std::string::npos &&
			H.find("if (vtm >= 0.5)") != std::string::npos,
		"niagara_mud.hlsl's streak is MudStreak's (slide 1.4, at most 80 cm, from 0.5 m/s, clod 0.5 glob 0.8)");
	SIMTEST_CHECK(MudStreakConfig::Slide == 1.4 && MudStreakConfig::MostCm == 80.0 && MudStreakConfig::FromMs == 0.5, "MudStreak's own numbers, as the HLSL's");
}

void Stuck()
{
	SIMTEST_SECTION("Rule 4: mud sticks to walls and posts; close strikes thicken one splat; it dries; rain washes it");
	FMudStuck S;
	FMudStrike K;
	K.At = V3(0, 0, 100);
	K.Normal = V3(1, 0, 0);
	K.VelRel = V3(-300, 0, 600); // into the wall and upward along it
	K.SizeCm = 3;
	K.Kind = EMudBit::Glob;
	K.Surface = 7;
	const int A = S.Add(K);
	SIMTEST_CHECK(S.Splats().size() == 1 && S.Find(A) && S.Find(A)->LengthCm > 0, "a glob striking a wall at a slant sticks as a streak");
	SIMTEST_CHECK(S.Find(A)->Along.z > 0.99, "running up the wall, the way it was going");
	const double Thick0 = S.Find(A)->Thick;
	K.At = V3(0, 1.0, 100);
	const int B = S.Add(K);
	SIMTEST_CHECK(B == A && S.Splats().size() == 1 && S.Find(A)->Thick > Thick0, "another just beside it thickens it");
	K.Surface = 8;
	SIMTEST_CHECK(S.Add(K) != A && S.Splats().size() == 2, "the same place on something else: its own");
	K.Surface = 7;
	K.At = V3(0, 60, 100);
	S.Add(K);
	SIMTEST_CHECK(S.Splats().size() == 3, "half a metre off: its own");
	const std::vector<int> Dirty = S.TakeDirty();
	SIMTEST_CHECK(Dirty.size() == 3 && S.TakeDirty().empty(), "new splats to draw, once");
	// A dry day: they dry; an hour later still there.
	for (int T = 0; T < 3600; ++T) S.Step(1.0, 0.0, 1.0);
	SIMTEST_CHECK(S.Splats().size() == 3 && S.Find(A)->Wet < 0.05, "a dry hour: dried to a crust, still there");
	SIMTEST_CHECK(!S.TakeDirty().empty(), "drying is drawn");
	// Under cover (not open to the sky): rain doesn't wash it.
	FMudStuck Cover;
	K.bOpen = false;
	Cover.Add(K);
	for (int T = 0; T < 1800; ++T) Cover.Step(1.0, 1.0, 0.0);
	SIMTEST_CHECK(Cover.Splats().size() == 1, "under a roof, half an hour of rain leaves it");
	// Heavy rain on the open ones: washed off within a quarter of an hour, and said so.
	for (int T = 0; T < 900; ++T) S.Step(1.0, 1.0, 0.0);
	SIMTEST_CHECK(S.Splats().empty(), "a quarter hour of heavy rain washes the open wall clean");
	SIMTEST_CHECK(S.TakeRemoved().size() == 3, "and each one washed off is said, to take its decal away");
	// The most kept: the oldest go first.
	FMudStuckConfig Small;
	Small.Most = 10;
	FMudStuck M(Small);
	int First = 0;
	for (int I = 0; I < 25; ++I)
	{
		K.At = V3(0, I * 50.0, 100);
		const int Id = M.Add(K);
		if (I == 0) First = Id;
	}
	SIMTEST_CHECK(M.Splats().size() == 10 && !M.Find(First), "past the most kept, the oldest go first");
}

void StuckOnTrucks()
{
	SIMTEST_SECTION("Rule 5 (0.17.0): her own streaks as splats of their own: kept apart, built up, washed by her bands");
	FMudStuckConfig Cfg;
	Cfg.MostOnATruck = 20;
	FMudStuck S(Cfg);
	FMudStrike K;
	K.Normal = V3(1, 0, 0);
	K.VelRel = V3(-300, 0, -900); // into her side, sliding back along it at 9 m/s
	K.SizeCm = 2;
	K.Kind = EMudBit::Glob;
	K.Surface = 3;
	K.Truck = 42;
	K.At = V3(0, 0, 0);
	K.HeightM = 0.6;
	const int A = S.Add(K);
	SIMTEST_CHECK(S.Find(A) && S.Find(A)->LengthCm > 10, "a glob sliding back along her side at 9 m/s: a streak, not a blot");
	K.At = V3(0, 6.0, 0);
	SIMTEST_CHECK(S.Add(K) != A, "6 cm beside it on her: its own streak (on a wall it would thicken the first)");
	// Many: past the most on her, her smallest go; the big clods stay.
	K.Kind = EMudBit::Clod;
	K.SizeCm = 5;
	K.At = V3(0, 200, 0);
	const int Big = S.Add(K);
	K.Kind = EMudBit::Spray;
	K.SizeCm = 0.5;
	for (int I = 0; I < 40; ++I)
	{
		K.At = V3(0, 20.0 * I, 50);
		S.Add(K);
	}
	int On = 0;
	for (const FMudSplat& P : S.Splats()) On += P.Truck == 42 ? 1 : 0;
	SIMTEST_CHECK(On == 20 && S.Find(Big), "past the most on her: 20 kept, her big clod's splat still there");
	// A ford to 50 cm: her splats below washed, the higher ones not.
	K.Kind = EMudBit::Glob;
	K.SizeCm = 2;
	K.HeightM = 0.2;
	K.At = V3(0, -300, 0);
	const int Low = S.Add(K);
	S.WashTruck(42, 0.0, 0.5, 0.0);
	SIMTEST_CHECK(!S.Find(Low) && S.Find(Big), "a ford to 50 cm washes her splats below it off, not those above");
	// Streaks fanned from her wheels: each its own (never merged into a blot), the oldest going past their share.
	FMudStuckConfig FanCfg;
	FanCfg.MostFansAWheel = 5;
	FMudStuck Fans(FanCfg);
	FMudStrike Fk = K;
	Fk.bFan = true;
	Fk.Truck = 7;
	Fk.VelRel = V3(-150, 0, -600);
	for (int I = 0; I < 8; ++I)
	{
		Fk.At = V3(0, 10.0 * I, 0);
		Fans.Add(Fk);
	}
	SIMTEST_CHECK(Fans.Splats().size() == 5 && Fans.Merged() == 0, "fanned streaks never merge, and keep to their own share");
	// Each wheel its own share: another wheel's fans don't push the first wheel's off.
	Fk.Wheel = 3;
	Fk.BlotCm = 5.0;
	for (int I = 0; I < 8; ++I)
	{
		Fk.At = V3(0, 200 + 10.0 * I, 0);
		Fans.Add(Fk);
	}
	int Firsts = 0;
	bool Wide = true;
	for (const FMudSplat& Q : Fans.Splats())
	{
		Firsts += Q.Wheel == 0 ? 1 : 0;
		if (Q.Wheel == 3) Wide = Wide && Q.BlotCm == 5.0;
	}
	SIMTEST_CHECK(Fans.Splats().size() == 10 && Firsts == 5, "each wheel keeps its own share of fans");
	SIMTEST_CHECK(Wide, "a fan's blob is as wide as it was given");
	Fk.At = V3(0, 272, 0);
	SIMTEST_CHECK(Fans.Add(Fk) == 0 && Fans.Crowded() == 1, "a fan isn't laid over another of the same wheel's");
	S.WashSplat(Big, 0.5);
	SIMTEST_CHECK(S.Find(Big) && S.Find(Big)->Wet == 1.0, "the washer's jet thins one and soaks it");
}

void Grooves()
{
	SIMTEST_SECTION("Rule 3 (0.17.0): mud collects in the treads' grooves and stays there at speed");
	FMudFling F;
	Run(F, Wheel(1, 8.0, 20.0, 0.85), 15); // 120 m of bog at 29 km/h
	std::printf("       after 120 m of bog at 8 m/s: loose %.2f, packed in the grooves %.2f\n", F.Loose(1), F.Packed(1));
	SIMTEST_CHECK(F.Packed(1) > 0.7, "the grooves fill driving through a bog at speed");
	Run(F, Wheel(1, 14.0, 35.0, 0.27), 10); // then 140 m of dry track at 50 km/h
	std::printf("       then 140 m of dry track at 14 m/s: loose %.2f, packed %.2f\n", F.Loose(1), F.Packed(1));
	SIMTEST_CHECK(F.Packed(1) > 0.6, "and stay full at speed on a track (not slung out)");
	Run(F, Wheel(1, 10.0, 25.0, 0.02), 60); // 600 m of hard standing
	SIMTEST_CHECK(F.Packed(1) < 0.4 && F.Packed(1) > 0.0, "hard ground slowly wears them out");
	FMudFling W;
	Run(W, Wheel(1, 8.0, 20.0, 0.85), 15);
	Run(W, Wheel(1, 2.0, 5.0, 0.85, 0.4), 4); // through a ford
	std::printf("       after 4 s through a 40 cm ford: packed %.2f\n", W.Packed(1));
	SIMTEST_CHECK(W.Packed(1) < 0.1, "a ford washes the grooves out");
	FMudFling H;
	Run(H, Wheel(1, 8.0, 20.0, 0.02), 30);
	SIMTEST_CHECK(H.Packed(1) == 0, "hard ground never packs them");

	// The person, 16 Dec 2026: "it can get real bad when wet": past full grooves wet mud builds over the lugs.
	FMudFling C;
	Run(C, Wheel(1, 3.0, 6.7, 0.95), 40); // 120 m of wet bog at 11 km/h
	std::printf("       after 120 m of wet bog at 3 m/s: packed %.2f, caked over the lugs %.2f\n", C.Packed(1), C.Caked(1));
	SIMTEST_CHECK(C.Packed(1) > 0.9 && C.Caked(1) > 0.3, "slow through a wet bog, mud builds over the lugs' tops");
	FMudFling D;
	Run(D, Wheel(1, 3.0, 6.7, 0.3), 40); // a soft, drier field
	SIMTEST_CHECK(D.Caked(1) < 0.05, "drier mud only fills the grooves");
	const double Was = C.Caked(1);
	Run(C, Wheel(1, 14.0, 35.0, 0.27), 3); // off up a track at 50 km/h
	std::printf("       then 3 s at 14 m/s on a track: caked %.2f\n", C.Caked(1));
	SIMTEST_CHECK(C.Caked(1) < 0.5 * Was && C.Packed(1) > 0.8, "a fast wheel slings the cake but keeps its grooves full");
}

void Clumps()
{
	SIMTEST_SECTION("Mud that gathers (15 Dec): lumps in the arches grow, the treads fill patchily");
	FMudClumpsConfig C;
	C.MostAWheel = 10;
	FMudClumps M(C);
	// A shower of globs on the same spot under the arch: one lump, growing.
	int First = 0;
	for (int I = 0; I < 30; ++I)
	{
		const int Id = M.Add(5, 1, V3(0.3 * (I % 3), 0.2 * (I % 2), 0), V3(0, 0, -1), 2.0, 0.9);
		if (I == 0) First = Id;
	}
	const FMudClump* K = M.Find(First);
	SIMTEST_CHECK(M.Clumps().size() == 1 && K && K->SizeCm > 5.0, "strikes close together build one lump, growing");
	SIMTEST_CHECK(K && K->SizeCm <= C.MostCm, "no bigger than the most");
	// Spread over the arch: separate lumps, at most the most a wheel, the smallest going.
	for (int I = 0; I < 40; ++I) M.Add(5, 1, V3(20.0 * I, 0, 0), V3(0, 0, -1), 1.0 + 0.1 * I, 0.9);
	int On1 = 0;
	for (const FMudClump& Q : M.Clumps()) On1 += Q.Wheel == 1 ? 1 : 0;
	SIMTEST_CHECK(On1 == C.MostAWheel && M.Find(First), "the most a wheel kept, the big lump among them");
	// Another wheel's arch keeps its own.
	M.Add(5, 2, V3(0, 0, 0), V3(0, 0, -1), 2.0, 0.9);
	SIMTEST_CHECK(M.Clumps().size() == size_t(C.MostAWheel + 1), "another wheel's arch its own");
	// A ford up to 1 m washes them; the pressure washer's jet where it strikes.
	M.WashTruck(5, 0.0, 1.0, 0.0);
	SIMTEST_CHECK(M.Clumps().empty() && M.TakeRemoved().size() >= 11, "a ford over them washes them all off");
	const int J = M.Add(5, 1, V3(0, 0, 0), V3(0, 0, -1), 6.0, 0.9);
	M.WashNear(5, V3(50, 0, 0), 5.0, 0.0);
	SIMTEST_CHECK(M.Find(J) != nullptr, "the jet only where it strikes");
	M.WashNear(5, V3(1, 0, 0), 5.0, 0.0);
	SIMTEST_CHECK(M.Find(J) == nullptr, "and there it washes it off");
	// The tread: empty grooves no lumps; filling patchily from a fifth; full nearly all lumps.
	int At0 = 0, At3 = 0, At10 = 0;
	for (int I = 0; I < 200; ++I)
	{
		At0 += MudTreadPack(I, 0.1) > 0 ? 1 : 0;
		At3 += MudTreadPack(I, 0.35) > 0 ? 1 : 0;
		At10 += MudTreadPack(I, 1.0) > 0 ? 1 : 0;
	}
	std::printf("       tread slots with a lump: at 10%% full %d/200, 35%% %d/200, full %d/200\n", At0, At3, At10);
	SIMTEST_CHECK(At0 == 0 && At3 > 20 && At3 < 100 && At10 > 170 && At10 < 200, "the tread fills patchily and nearly all round when full");
}

int main()
{
	PickUp();
	LetGo();
	StuckOnTrucks();
	Spinning();
	Water();
	Forget();
	Layout();
	ShaderMatches();
	Meshes();
	Speed();
	Ground();
	Ford();
	Streak();
	Stuck();
	Grooves();
	Clumps();
	return SimTest::Finish("mud_test");
}
