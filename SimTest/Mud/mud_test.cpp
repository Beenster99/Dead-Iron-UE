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
	SIMTEST_CHECK(F.Load(1) < 0.05, "and the tread comes out nearly clean");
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

int main()
{
	PickUp();
	LetGo();
	Spinning();
	Water();
	Forget();
	Layout();
	ShaderMatches();
	Meshes();
	return SimTest::Finish("mud_test");
}
