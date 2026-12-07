// Flung mud and the mud coat (Source/DeadIron/Sim/Mud, Docs/Mud.md): mud thrown along the tread, held
// until the turn slings it, globs and spray by the ground, striking a truck's shape, the coat it builds,
// washing, and Tools/mud/coat.hlsl (compiled here as C++) against the coat's own layout.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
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
auto Flat = [](double, double) { return 0.0; };

// A light estate truck in her own frame (m): x across, y up from her ground line, z along, forward -z.
// Chassis rails and sills, a cab, a bed, mudguards over four wheels of 0.4 m on hubs 0.4 m up.
const double HubY = 0.4, Rad = 0.4, Wid = 0.25, HalfTrack = 0.8, Axle = 1.4;
V3 HubOf(int W) { return V3(W % 2 ? HalfTrack : -HalfTrack, HubY, W < 2 ? -Axle : Axle); }

void BuildTruck(FMudBody& B)
{
	B.Shape.Reset(V3(-1.05, 0.25, -2.4), V3(1.05, 2.2, 2.4));
	B.Shape.AddBox(V3(-0.95, 0.45, -2.3), V3(0.95, 0.85, 2.3));  // chassis, sills
	B.Shape.AddBox(V3(-0.95, 0.85, -2.3), V3(0.95, 2.1, -0.9));  // cab and bonnet
	B.Shape.AddBox(V3(-0.95, 0.85, -0.7), V3(0.95, 1.35, 2.3));  // the bed
	for (int W = 0; W < 4; ++W)
	{
		const V3 H = HubOf(W);
		B.Shape.AddBox(V3(H.x - 0.2, 0.3, H.z - 0.6), V3(H.x + 0.2, 1.02, H.z + 0.6)); // mudguard and arch
	}
	for (int W = 0; W < 4; ++W) B.Shape.CarveWheel(HubOf(W), Rad, Wid);
	B.FitCoat();
	B.UpdateReach();
}

FMudWheelIn WheelIn(const FMudBody& B, int W, double Spin, double Speed, double Soft)
{
	FMudWheelIn In;
	In.Id = W;
	In.Hub = B.Origin + HubOf(W);
	In.Up = V3(0, 1, 0);
	In.Forward = V3(0, 0, -1);
	In.HubVel = V3(0, 0, -Speed);
	In.Radius = Rad;
	In.Width = Wid;
	In.Spin = Spin;
	In.bContact = true;
	In.Soft = Soft;
	return In;
}

void Thrown()
{
	SIMTEST_SECTION("Mud leaves along the tread: up and back behind a tyre rolling forward, forward over its top");
	FMudFling F;
	FMudWheelIn W;
	W.Hub = V3(0, 0.4, 0);
	W.Radius = 0.4;
	W.Spin = 20; // 8 m/s of tread, spinning on the spot (her hub still)
	W.bContact = true;
	W.Soft = 0.9;
	for (int K = 0; K < 30; ++K) W.Id = 1, F.Wheel(W, 1.0 / 60);
	int N = 0, Behind = 0, BehindUp = 0, Over = 0, OverFwd = 0;
	double WorstRadial = 0, MeanSpeed = 0;
	for (const std::vector<FMudBit>* Pool : {&F.Globs(), &F.Specks()})
		for (const FMudBit& B : *Pool)
		{
			if (B.Life <= 0) continue;
			++N;
			const V3 R = B.Pos - W.Hub;
			const V3 Rel = B.Vel;
			const V3 Out = V3(0, R.y, R.z).Normalized();
			WorstRadial = std::max(WorstRadial, Rel.Dot(Out) / std::max(1e-6, Rel.Length()));
			MeanSpeed += Rel.Length();
			if (R.z > 0.25 && std::fabs(R.y) < 0.2) { ++Behind; if (Rel.y > 2) ++BehindUp; }
			if (R.y > 0.3) { ++Over; if (Rel.z < -2) ++OverFwd; }
		}
	MeanSpeed /= std::max(1, N);
	std::printf("       %d bits, mean speed %.1f m/s, %d behind (%d going up), %d over the top (%d going forward)\n", N, MeanSpeed, Behind, BehindUp,
		Over, OverFwd);
	SIMTEST_CHECK(N > 100, "a tyre spinning in a bog throws a stream of mud");
	SIMTEST_CHECK(MeanSpeed > 5.5 && MeanSpeed < 12, "about the tread's own speed (8 m/s)");
	SIMTEST_CHECK(Behind > 10 && BehindUp > 0.8 * Behind, "behind the tyre it goes up, as the tread does there");
	SIMTEST_CHECK(Over == 0 || OverFwd > 0.7 * Over, "over the top it goes forward");
	SIMTEST_CHECK(WorstRadial < 0.6, "flung along the tread (tangential), not straight out");

	SIMTEST_SECTION("Backward: the other way round");
	FMudFling R;
	W.Spin = -20;
	for (int K = 0; K < 30; ++K) W.Id = 2, R.Wheel(W, 1.0 / 60);
	int Front = 0, FrontUp = 0;
	for (const FMudBit& B : R.Specks())
		if (B.Life > 0 && (B.Pos - W.Hub).z < -0.25 && std::fabs((B.Pos - W.Hub).y) < 0.2) { ++Front; if (B.Vel.y > 2) ++FrontUp; }
	SIMTEST_CHECK(Front > 10 && FrontUp > 0.8 * Front, "spinning in reverse it goes up in front of the tyre");
}

void Ground()
{
	SIMTEST_SECTION("The ground: none on firm ground, more and globbier in a bog");
	FMudWheelIn W;
	W.Hub = V3(0, 0.4, 0);
	W.Radius = 0.4;
	W.Spin = 20;
	W.HubVel = V3(0, 0, -3);
	W.bContact = true;
	FMudFling Firm;
	W.Soft = 0.08;
	for (int K = 0; K < 120; ++K) Firm.Wheel(W, 1.0 / 60);
	SIMTEST_CHECK(Firm.GlobsFlying() + Firm.SpecksFlying() == 0, "a firm track throws nothing");
	FMudFling Soft, Bog;
	W.Soft = 0.35;
	for (int K = 0; K < 30; ++K) Soft.Wheel(W, 1.0 / 60);
	W.Soft = 0.95;
	for (int K = 0; K < 30; ++K) Bog.Wheel(W, 1.0 / 60);
	auto Mass = [](const FMudFling& F) {
		double M = 0;
		for (const std::vector<FMudBit>* Pool : {&F.Globs(), &F.Specks()})
			for (const FMudBit& Bit : *Pool)
				if (Bit.Life > 0) M += Bit.Size * Bit.Size * Bit.Size * 524; // kg (a ball of mud, 1000 kg/m3)
		return M;
	};
	const double TM = Mass(Soft), BM = Mass(Bog);
	const double TG = double(Soft.GlobsFlying()) / std::max(1, Soft.GlobsFlying() + Soft.SpecksFlying());
	const double BG = double(Bog.GlobsFlying()) / std::max(1, Bog.GlobsFlying() + Bog.SpecksFlying());
	std::printf("       half a second: soft track %.2f kg (%.0f%% of bits globs), bog %.2f kg (%.0f%% globs)\n", TM, TG * 100, BM, BG * 100);
	SIMTEST_CHECK(BM > 2 * TM, "a bog throws much more mud than a soft track");
	SIMTEST_CHECK(BG > TG, "and more of it in globs");
	double Big = 0, Small = 1;
	for (const FMudBit& G : Bog.Globs())
		if (G.Life > 0) Big = std::max(Big, G.Size);
	for (const FMudBit& S : Bog.Specks())
		if (S.Life > 0) Small = std::min(Small, S.Size);
	SIMTEST_CHECK(Big > 0.04 && Big <= 0.07, "globs up to 7 cm");
	SIMTEST_CHECK(Small >= 0.003 && Small < 0.005, "spray down to a few mm");
}

void Holds()
{
	SIMTEST_SECTION("Mud holds on a slow tyre and is slung off when she speeds up");
	FMudFling F;
	FMudWheelIn W;
	W.Id = 7;
	W.Hub = V3(0, 0.4, 0);
	W.Radius = 0.4;
	W.bContact = true;
	W.Soft = 0.9;
	W.Spin = 3.5; // 1.4 m/s: crawling through the bog
	W.HubVel = V3(0, 0, -1.4);
	for (int K = 0; K < 600; ++K) F.Wheel(W, 1.0 / 60);
	const double Caked = F.Load(7);
	const FMudFlingStats Crawl = F.TakeStats();
	std::printf("       after 10 s crawling: load %.2f, %d bits thrown\n", Caked, Crawl.Thrown);
	SIMTEST_CHECK(Caked > 0.5, "crawling through a bog cakes the tread");
	SIMTEST_CHECK(Crawl.Thrown < 30, "and throws next to nothing (the turn is too slow to sling it)");
	W.Soft = 0.0; // out onto the hard track at 10 m/s
	W.Spin = 25;
	W.HubVel = V3(0, 0, -10);
	for (int K = 0; K < 180; ++K) F.Wheel(W, 1.0 / 60);
	const FMudFlingStats Fast = F.TakeStats();
	std::printf("       after 3 s at 10 m/s on the track: load %.2f, %d bits thrown\n", F.Load(7), Fast.Thrown);
	SIMTEST_CHECK(F.Load(7) < 0.1, "at speed it is slung off within a few seconds");
	SIMTEST_CHECK(Fast.Thrown > 50, "as a shower of mud");
	W.Water = 0.3;
	W.Soft = 0.9;
	W.Spin = 2;
	W.HubVel = V3(0, 0, -0.8);
	for (int K = 0; K < 600; ++K) F.Wheel(W, 1.0 / 60);
	SIMTEST_CHECK(F.Load(7) < 0.05, "deep water washes the tread instead of caking it");
}

void Shape()
{
	SIMTEST_SECTION("Her shape: a path that meets her stops at the face it met, which way that face looks");
	FMudBody B;
	BuildTruck(B);
	FMudShape::FStrike S;
	SIMTEST_CHECK(B.Shape.Trace(V3(-2, 0.6, 0), V3(-0.5, 0.6, 0), S), "a clod flying at her side strikes it");
	SIMTEST_CHECK(S.Normal.x == -1 && S.At.x < -0.9 && S.At.x > -1.1, "on her -x side, looking -x");
	SIMTEST_CHECK(B.Shape.Trace(V3(0, 3, 1), V3(0, 1, 1), S) && S.Normal.y == 1, "one falling on the bed strikes its top");
	SIMTEST_CHECK(!B.Shape.Trace(V3(-2, 0.6, 0), V3(-1.5, 0.6, 0), S), "one short of her doesn't");
	SIMTEST_CHECK(!B.Shape.IsSolid(HubOf(0)) && !B.Shape.IsSolid(HubOf(0) + V3(0, 0.45, 0)), "her wheels' room is clear");
	const V3 Top = HubOf(0) + V3(0, 0.3, 0);
	SIMTEST_CHECK(B.Shape.Trace(Top, Top + V3(0, 0.6, 0), S) && S.Normal.y == -1, "mud slung up off the tread meets the arch above it, from below");
	SIMTEST_CHECK(!B.Shape.Trace(V3(-2, 3, 0), V3(-2, 3, 1), S), "one passing by doesn't");
}

void Coat()
{
	SIMTEST_SECTION("The coat: a glob a lumpy blot that stays, spray a fleck");
	FMudBody B;
	BuildTruck(B);
	FMudCoat& C = B.Coat;
	int X0, Y0, W, H;
	C.TakeDirty(X0, Y0, W, H); // (a new coat is sent whole once)
	const V3 At(-1.0, 0.7, 0.0), N(-1, 0, 0);
	C.Strike(At, N, V3(6, 0, 2), 0.05, true, 0.8);
	const double Mid = C.ThickAt(0, At);
	const double Near = C.ThickAt(0, At + V3(0, 0.03, 0));
	const double Far = C.ThickAt(0, At + V3(0, 0.4, 0));
	std::printf("       glob: %.2f at its middle, %.2f 3 cm off, %.2f 40 cm off; wet %.2f\n", Mid, Near, Far, C.WetAt(0, At));
	SIMTEST_CHECK(Mid > 0.15 && Mid < 0.6, "a splat where it struck: one glob, not a caked lump (it builds up glob on glob, 0.11)");
	SIMTEST_CHECK(Near > 0.05, "a blot, not a point");
	SIMTEST_CHECK(Far == 0, "and only there");
	SIMTEST_CHECK(std::fabs(C.WetAt(0, At) - 0.8) < 0.02, "as wet as the mud was");
	SIMTEST_CHECK(C.ThickAt(1, V3(1.0, 0.7, 0.0)) == 0, "her other side is untouched");
	SIMTEST_CHECK(C.ThickAt(0, V3(-0.3, 0.7, 0.0)) == 0, "and so is an inner face looking the same way (its own layer)");
	const double V0 = C.Volume();
	C.Strike(V3(-1.0, 1.2, 1.0), N, V3(5, 0, 0), 0.006, false, 0.5);
	SIMTEST_CHECK(C.ThickAt(0, V3(-1.0, 1.2, 1.0)) > 0.05 && C.Volume() - V0 < V0 * 0.1, "a fleck of spray is a speck");
	SIMTEST_CHECK(C.TakeDirty(X0, Y0, W, H) && W > 0 && H > 0 && W < 512, "what changed is sent as a small rectangle");
	std::vector<uint8_t> Px;
	C.PackBGRA(X0, Y0, W, H, Px);
	uint8_t MostR = 0;
	for (size_t I = 2; I < Px.size(); I += 4) MostR = std::max(MostR, Px[I]);
	SIMTEST_CHECK(Px.size() == size_t(W) * H * 4 && MostR > 40, "packed as B, G, R, A bytes, thickness in R");
	SIMTEST_CHECK(!C.TakeDirty(X0, Y0, W, H), "and then nothing more until it changes");

	SIMTEST_SECTION("Washing and drying");
	C.Wash(0.5, 1.0, 0.5);
	SIMTEST_NEAR(C.ThickAt(0, At), Mid * 0.5, 0.01, "the water halves the mud in its band");
	SIMTEST_CHECK(C.ThickAt(0, V3(-1.0, 1.2, 1.0)) > 0.05, "and leaves the band above it");
	for (int K = 0; K < 900; ++K) C.Dry(1.0);
	SIMTEST_CHECK(C.WetAt(0, At) < 0.45 && C.WetAt(0, At) > 0.3, "it dries to half as wet in a quarter of an hour");
	C.Wash(0, 100, 0);
	SIMTEST_CHECK(C.Volume() == 0, "a full wash takes it all off");
}

void ShaderMatches()
{
	SIMTEST_SECTION("Tools/mud/coat.hlsl reads the coat where the coat was laid");
	FMudBody B;
	BuildTruck(B);
	const V3 Lo = B.Coat.BoxLo(), Hi = B.Coat.BoxHi();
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

void Bog()
{
	SIMTEST_SECTION("Five minutes in a bog: the mud builds up over the minutes, low down, the arches thickest");
	FMudBody B;
	BuildTruck(B);
	FMudFling F;
	std::vector<FMudBody*> Bodies{&B};
	const double Dt = 1.0 / 60;
	double Ms = 0;
	int Frames = 0;
	// Each minute: 30 s churning on the spot (spinning, her wheels at 15 rad/s), then 30 s ploughing on at 4 m/s.
	double MinuteLow = 0, MinuteEnds = 0;
	for (int K = 0; K < 3600 * 5; ++K)
	{
		const bool bStuck = K % 3600 < 1800;
		const double Speed = bStuck ? 0.0 : 4.0;
		const double Spin = bStuck ? 15.0 : 13.0;
		B.Vel = V3(0, 0, -Speed);
		B.Origin = B.Origin + B.Vel * Dt;
		B.UpdateReach();
		const auto T0 = std::chrono::steady_clock::now();
		for (int W = 0; W < 4; ++W) F.Wheel(WheelIn(B, W, Spin, Speed, 0.9), Dt, 0);
		F.Step(Dt, Flat, Bodies);
		Ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
		++Frames;
		if (K == 3599)
		{
			const FMudCoat& C1 = B.Coat;
			MinuteLow = std::min(C1.Cover(0, 0, 0.1, 0.42), C1.Cover(1, 0, 0.1, 0.42));
			MinuteEnds = std::max({C1.Cover(2, 0, 0, 0.6), C1.Cover(2, 1, 0, 0.6), C1.Cover(2, 2, 0, 0.6), C1.Cover(3, 0, 0, 0.6), C1.Cover(3, 1, 0, 0.6), C1.Cover(3, 2, 0, 0.6)});
		}
	}
	const FMudFlingStats S = F.TakeStats();
	const FMudCoat& C = B.Coat;
	// Her outer sides: low (sills, up to the arches) and high (cab sides up top).
	const double LowL = C.Cover(0, 0, 0.1, 0.42), HighL = C.Cover(0, 0, 0.6, 1.0);
	const double LowR = C.Cover(1, 0, 0.1, 0.42), HighR = C.Cover(1, 0, 0.6, 1.0);
	const double Under = std::max(C.Cover(5, 0, 0, 1), C.Cover(5, 1, 0, 1));
	const double Inner = std::max(C.Cover(0, 1, 0, 0.6), C.Cover(1, 1, 0, 0.6));
	const double Ends = std::max({C.Cover(2, 0, 0, 0.6), C.Cover(2, 1, 0, 0.6), C.Cover(2, 2, 0, 0.6), C.Cover(3, 0, 0, 0.6), C.Cover(3, 1, 0, 0.6), C.Cover(3, 2, 0, 0.6)});
	std::printf("       thrown %d, struck her %d, landed %d; %.1f litres on her\n", S.Thrown, S.Struck, S.Landed, C.Volume() * 1000);
	std::printf("       outer sides low %.0f%% / %.0f%%, high %.0f%% / %.0f%%; under %.0f%%, inner faces %.0f%%, arch fronts/backs %.0f%%\n", LowL * 100,
		LowR * 100, HighL * 100, HighR * 100, Under * 100, Inner * 100, Ends * 100);
	// MUD_TEST_DUMP=<file.ppm>: her tile as a picture (thickness red, wet green, lumps blue), to look at.
	if (const char* Dump = std::getenv("MUD_TEST_DUMP"))
	{
		std::vector<uint8_t> Px;
		B.Coat.PackBGRA(0, 0, 512, 512, Px);
		if (FILE* F2 = std::fopen(Dump, "wb"))
		{
			std::fprintf(F2, "P6 512 512 255\n");
			for (size_t I = 0; I < Px.size(); I += 4)
			{
				const uint8_t Rgb[3] = {Px[I + 2], Px[I + 1], Px[I]};
				std::fwrite(Rgb, 1, 3, F2);
			}
			std::fclose(F2);
		}
	}
	std::printf("       %.3f ms a frame (4 wheels, ~%d bits flying)\n", Ms / Frames, F.GlobsFlying() + F.SpecksFlying());
	std::printf("       after one minute: outer sides low %.0f%%, arch fronts/backs %.0f%% (thick over 0.15)\n", MinuteLow * 100, MinuteEnds * 100);
	SIMTEST_CHECK(MinuteLow < 0.6 * std::min(LowL, LowR) && MinuteEnds < 0.75 * Ends, "after one minute far less than after five: it builds up with time");
	SIMTEST_CHECK(S.Struck > 0.15 * S.Thrown, "a good share of it strikes her");
	SIMTEST_CHECK(LowL > 0.05 && LowR > 0.05, "her sides are muddied low down (round the arches, along the sills)");
	SIMTEST_CHECK(HighL < LowL * 0.3 && HighR < LowR * 0.3, "and hardly at all up top");
	SIMTEST_CHECK(Under > 0.2 && Ends > 0.3, "the arches and mudguards are thick with it");
	SIMTEST_CHECK(C.Volume() > 0.002, "litres of it, not a dusting");
	SIMTEST_CHECK(Ms / Frames < 2.0, "cheap: under 2 ms a frame");
}

void Pools()
{
	SIMTEST_SECTION("Pools: never more than the pool, all of it down within its life");
	FMudFling F;
	FMudWheelIn W;
	W.Hub = V3(0, 0.4, 0);
	W.Radius = 0.4;
	W.Spin = 30;
	W.bContact = true;
	W.Soft = 1;
	for (int K = 0; K < 600; ++K)
		for (int I = 0; I < 8; ++I) W.Id = I, F.Wheel(W, 1.0 / 60);
	SIMTEST_CHECK(F.GlobsFlying() <= F.Config().Globs && F.SpecksFlying() <= F.Config().Specks, "the pools are the most");
	SIMTEST_CHECK(F.SpecksFlying() > F.Config().Specks / 2, "and eight spinning wheels fill them");
	for (int K = 0; K < 200; ++K) F.Step(1.0 / 60, Flat, {});
	SIMTEST_CHECK(F.GlobsFlying() + F.SpecksFlying() == 0, "it all comes down");
	F.ForgetUnseen();
	F.ForgetUnseen();
	SIMTEST_CHECK(F.Load(3) == 0, "wheels not seen are forgotten");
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
	Thrown();
	Ground();
	Holds();
	Shape();
	Coat();
	ShaderMatches();
	Bog();
	Pools();
	Meshes();
	return SimTest::Finish("mud_test");
}
