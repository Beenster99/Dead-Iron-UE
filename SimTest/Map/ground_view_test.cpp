// The ground view check's judge (Source/DeadIron/Sim/Map/GroundView, behind Map/DIGroundViewTest in the
// packaged game), on the estate's own pack: a picture drawn right passes; holes, a dark hillside and an orange
// one fail. Run from the repository root (ctest does).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Map/EstateGround.h"
#include "Map/GroundMesher.h"
#include "Map/GroundView.h"
#include "simtest.h"

using namespace DeadIronSim;

// A camera over the yard (sim 3060, -1870, the ground 39.4 m), 18 m up, looking along Heading (radians from
// east toward south) and a little down.
static FGroundViewCamera Over(const FEstateGround& G, double Heading)
{
	FGroundViewCamera C;
	C.O[0] = 3060;
	C.O[2] = -1870;
	C.O[1] = G.Height(3060, -1870) + 18.0;
	const double P = -0.1;
	C.F[0] = std::cos(Heading) * std::cos(P);
	C.F[1] = std::sin(P);
	C.F[2] = std::sin(Heading) * std::cos(P);
	// Right: forward x up (in x east, y up, z south, a right-handed turn to the right is toward +z from +x).
	C.R[0] = -std::sin(Heading);
	C.R[1] = 0;
	C.R[2] = std::cos(Heading);
	C.U[0] = C.R[1] * C.F[2] - C.R[2] * C.F[1];
	C.U[1] = C.R[2] * C.F[0] - C.R[0] * C.F[2];
	C.U[2] = C.R[0] * C.F[1] - C.R[1] * C.F[0];
	if (C.U[1] < 0)
		for (double& V : C.U) V = -V;
	C.TanHalfFov = 1.0;
	C.W = 160;
	C.H = 90;
	return C;
}

// The picture as it should be: the ground's own depth (the sky where a ray misses), colour Rgb everywhere.
static void Draw(const FEstateGround& G, const FGroundViewCamera& C, std::vector<float>& Depth, std::vector<float>& Rgb, const float Col[3])
{
	Depth.assign(size_t(C.W) * C.H, 1e7f);
	Rgb.assign(size_t(C.W) * C.H * 3, 0.0f);
	for (int Py = 0; Py < C.H; ++Py)
		for (int Px = 0; Px < C.W; ++Px)
		{
			double Ray[3];
			C.Ray(Px, Py, Ray);
			const double L = std::sqrt(Ray[0] * Ray[0] + Ray[1] * Ray[1] + Ray[2] * Ray[2]);
			const double D[3] = {Ray[0] / L, Ray[1] / L, Ray[2] / L};
			const double S = GroundRayHit(G, C.O, D, 20000.0);
			const size_t P = size_t(Py) * C.W + Px;
			if (S > 0) Depth[P] = float(S / L);
			for (int K = 0; K < 3; ++K) Rgb[P * 3 + K] = Col[K];
		}
}


// The baked level's ground as ADIBakedGround builds it (MapBaker/DIBakedGround.cpp): 125-cell chunks, each at
// GroundStepFor its distance from the viewer, every Step-th point and the chunk's last edge, cells split as
// the ground contract's; at step 1 the bridge cells left out, the decks drawn over (their Span + 2 m long, as
// BuildBridges). Its height at (X, Z), or false where nothing is drawn. (The skirts close the cracks between
// chunks: ground_mesher_test.)
struct FBakedDrawn
{
	const FEstateGround& G;
	static constexpr int ChunkCells = 125;
	int Cx = 0;
	std::vector<int> Steps;
	FBakedDrawn(const FEstateGround& InG, double Vx, double Vz) : G(InG)
	{
		Cx = (G.Nx - 2) / ChunkCells + 1;
		const int Cz = (G.Nz - 2) / ChunkCells + 1;
		const double Size = ChunkCells * G.CellSize;
		for (int J = 0; J < Cz; ++J)
			for (int I = 0; I < Cx; ++I)
			{
				const double X0 = G.X0 + I * Size, Z0 = G.Z0 + J * Size;
				const double Dx = std::max({X0 - Vx, 0.0, Vx - X0 - Size}), Dz = std::max({Z0 - Vz, 0.0, Vz - Z0 - Size});
				Steps.push_back(GroundStepFor(std::hypot(Dx, Dz)));
			}
	}
	bool Height(double X, double Z, double& Out) const
	{
		const double Fx = (X - G.X0) / G.CellSize, Fz = (Z - G.Z0) / G.CellSize;
		if (Fx < 0 || Fz < 0 || Fx >= G.Nx - 1 || Fz >= G.Nz - 1) return false;
		const int Ci = int(Fx) / ChunkCells, Cj = int(Fz) / ChunkCells, S = Steps[size_t(Cj) * Cx + Ci];
		const int I0 = Ci * ChunkCells, J0 = Cj * ChunkCells;
		const int Ia = I0 + (int(Fx) - I0) / S * S, Ja = J0 + (int(Fz) - J0) / S * S;
		const int Ib = std::min({Ia + S, I0 + ChunkCells, G.Nx - 1}), Jb = std::min({Ja + S, J0 + ChunkCells, G.Nz - 1});
		double Deck = -1e9;
		for (const FBridgeDeck& D : G.Decks)
		{
			const double Dx = X - D.X, Dz = Z - D.Z, A = Dx * D.DirX + Dz * D.DirZ, C = -Dx * D.DirZ + Dz * D.DirX;
			if (std::abs(A) <= D.Span * 0.5 + 1.0 && std::abs(C) <= D.Width * 0.5) Deck = std::max(Deck, D.TopAt(X, Z));
		}
		if (S == 1 && G.ClassAtPoint(Ia, Ja) == ClassBridge)
		{
			Out = Deck;
			return Deck > -1e8;
		}
		const double U = (Fx - Ia) / (Ib - Ia), V = (Fz - Ja) / (Jb - Ja);
		const double H00 = G.At(Ia, Ja), H10 = G.At(Ib, Ja), H01 = G.At(Ia, Jb), H11 = G.At(Ib, Jb);
		Out = std::max(Deck, U + V <= 1.0 ? H00 + U * (H10 - H00) + V * (H01 - H00) : H11 + (1.0 - U) * (H01 - H11) + (1.0 - V) * (H10 - H11));
		return true;
	}
	// How far along the unit ray D from O it meets what is drawn (1e9: the sky, or off the field).
	double Hit(const double O[3], const double D[3]) const
	{
		for (double S = 0.0; S < 12000.0;)
		{
			S += std::max(0.25, S * 0.002);
			const double X = O[0] + D[0] * S, Y = O[1] + D[1] * S, Z = O[2] + D[2] * S;
			double H = 0;
			if (!Height(X, Z, H))
			{
				if (X < G.X0 || Z < G.Z0 || X > G.X0 + (G.Nx - 1) * G.CellSize || Z > G.Z0 + (G.Nz - 1) * G.CellSize) return 1e9;
				continue;   // (a bridge's cell with no deck over it: seen through)
			}
			if (Y <= H) return S;
			if (D[1] > 0 && Y > 1500.0) return 1e9;
		}
		return 1e9;
	}
};

int main()
{
	std::string Err;
	FEstateGround G;
	SIMTEST_CHECK(G.Load("Data/Maps/Estate", &Err), ("the estate's ground loads " + Err).c_str());
	if (!G.IsLoaded()) return SimTest::Finish("ground_view_test");

	SIMTEST_SECTION("The ray meets the ground");
	{
		const double O[3] = {3060, G.Height(3060, -1870) + 10.0, -1870};
		const double Down[3] = {0, -1, 0};
		SIMTEST_NEAR(GroundRayHit(G, O, Down), 10.0, 0.01, "straight down from 10 m up: 10 m");
		const double Up[3] = {0, 1, 0};
		SIMTEST_CHECK(GroundRayHit(G, O, Up) < 0, "straight up: never");
		const double Out[3] = {1, 0, 0};
		const double High[3] = {3060, 2000, -1870};
		SIMTEST_CHECK(GroundRayHit(G, High, Out) < 0, "level from 2 km up: off the field first");
	}

	SIMTEST_SECTION("Drawn right: no holes, a real ground's colour");
	const float Grass[3] = {0.105f, 0.14f, 0.045f};
	std::vector<float> Depth, Rgb;
	const double Headings[] = {0.0, 1.6, 3.1, 4.7};
	for (double Hd : Headings)
	{
		const FGroundViewCamera C = Over(G, Hd);
		Draw(G, C, Depth, Rgb, Grass);
		const FGroundViewResult R = JudgeGroundView(G, C, Depth.data(), Rgb.data(), 1);
		SIMTEST_CHECK(R.Verdict(true).empty(), ("heading " + std::to_string(Hd) + ": passes (" + R.Verdict(true) + ") " + std::to_string(R.Valid) + " ground rays").c_str());
		SIMTEST_CHECK(R.Holes == 0, "no holes");
	}

	SIMTEST_SECTION("Holes, a dark hillside, an orange one");
	const FGroundViewCamera C = Over(G, 3.1);
	Draw(G, C, Depth, Rgb, Grass);
	{
		// A gap the size of a 250 m chunk's crack, seen 500 m off: a band of pixels seeing the sky.
		std::vector<float> D = Depth;
		int Cut = 0;
		for (int Py = 40; Py < 46; ++Py)
			for (int Px = 30; Px < 90; ++Px)
				if (D[size_t(Py) * C.W + Px] < 1e6f) D[size_t(Py) * C.W + Px] = 1e7f, ++Cut;
		std::vector<uint8_t> Mask;
		const FGroundViewResult R = JudgeGroundView(G, C, D.data(), Rgb.data(), 1, 1.0, &Mask);
		SIMTEST_CHECK(R.Holes == Cut && Cut > 50, ("every pixel seeing the sky through the ground is a hole (" + std::to_string(R.Holes) + " of " + std::to_string(Cut) + ")").c_str());
		SIMTEST_CHECK(!R.Verdict(true).empty() && R.Verdict(true).find("holes") != std::string::npos, ("it fails: " + R.Verdict(true)).c_str());
		size_t Marked = 0;
		for (uint8_t M : Mask) Marked += M;
		SIMTEST_CHECK(Marked == size_t(R.Holes), "the hole picture marks them");
		// A tree in front is no hole.
		std::vector<float> T = Depth;
		for (int Py = 30; Py < 60; ++Py) T[size_t(Py) * C.W + 80] = 5.0f;
		SIMTEST_CHECK(JudgeGroundView(G, C, T.data(), Rgb.data(), 1).Holes == 0, "something nearer than the ground is no hole");
	}
	{
		const float Moor09[3] = {0.050f, 0.056f, 0.008f};   // (0.9.0's moor: 5% bright)
		std::vector<float> Dk;
		Draw(G, C, Depth, Dk, Moor09);
		const std::string V = JudgeGroundView(G, C, Depth.data(), Dk.data(), 1).Verdict(true);
		SIMTEST_CHECK(V.find("bright") != std::string::npos, ("0.9.0's dark moor fails: " + V).c_str());
		const float Orange[3] = {0.328f, 0.181f, 0.071f};   // (0.9.0's forest floor)
		Draw(G, C, Depth, Dk, Orange);
		const std::string O = JudgeGroundView(G, C, Depth.data(), Dk.data(), 1).Verdict(true);
		SIMTEST_CHECK(O.find("orange") != std::string::npos, ("0.9.0's orange forest floor fails: " + O).c_str());
		// Soaked ground is darker by the weather's own amount: judged as it would be dry.
		const float Wet[3] = {Grass[0] * 0.71f, Grass[1] * 0.71f, Grass[2] * 0.71f};
		Draw(G, C, Depth, Dk, Wet);
		const FGroundViewResult R = JudgeGroundView(G, C, Depth.data(), Dk.data(), 1, 0.71);
		SIMTEST_NEAR(R.Lum(), 0.2126 * Grass[0] + 0.7152 * Grass[1] + 0.0722 * Grass[2], 1e-3, "wet ground judged as dry");
	}

	SIMTEST_SECTION("The baked level's ground as the game builds it, from the start: no holes");
	{
		// The estate's start (features.json start), as DIGroundViewTest looks round from it on the Baked level:
		// 18 m up, eight headings, 6 degrees down, 90 degrees wide, 320 x 180.
		const double Vx = 3061.37, Vz = -1873.76;
		const FBakedDrawn Baked(G, Vx, Vz);
		int Worst = 0;
		for (int V = 0; V < 8; ++V)
		{
			FGroundViewCamera Cam = Over(G, 0.0);
			Cam.O[0] = Vx;
			Cam.O[2] = Vz;
			Cam.O[1] = G.Height(Vx, Vz) + 18.0;
			const double Yaw = V * 0.25 * 3.14159265358979, Pitch = -6.0 * 3.14159265358979 / 180.0;
			const double F[3] = {std::cos(Pitch) * std::cos(Yaw), std::sin(Pitch), std::cos(Pitch) * std::sin(Yaw)};
			const double R[3] = {-std::sin(Yaw), 0.0, std::cos(Yaw)};
			const double U[3] = {-std::sin(Pitch) * std::cos(Yaw), std::cos(Pitch), -std::sin(Pitch) * std::sin(Yaw)};
			for (int K = 0; K < 3; ++K) Cam.F[K] = F[K], Cam.R[K] = R[K], Cam.U[K] = U[K];
			Cam.W = 320;
			Cam.H = 180;
			std::vector<float> D(size_t(Cam.W) * Cam.H, 1e9f), Col(size_t(Cam.W) * Cam.H * 3, 0.12f);
			for (int Py = 1; Py < Cam.H; Py += 2)
				for (int Px = 1; Px < Cam.W; Px += 2)
				{
					double Ray[3];
					Cam.Ray(Px, Py, Ray);
					const double L = std::sqrt(Ray[0] * Ray[0] + Ray[1] * Ray[1] + Ray[2] * Ray[2]);
					const double Dir[3] = {Ray[0] / L, Ray[1] / L, Ray[2] / L};
					const double S = Baked.Hit(Cam.O, Dir);
					D[size_t(Py) * Cam.W + Px] = S > 1e8 ? 1e9f : float(S / L);
				}
			const FGroundViewResult Res = JudgeGroundView(G, Cam, D.data(), Col.data(), 2);
			Worst = std::max(Worst, Res.Holes);
			SIMTEST_CHECK(Res.Verdict(false).empty(), ("heading " + std::to_string(45 * V) + ": " + std::to_string(Res.Holes) + " holes in " +
				std::to_string(Res.Valid) + " ground rays " + Res.Verdict(false)).c_str());
		}
		std::printf("  (the most holes in a heading: %d: a crest's silhouette drawn coarser)\n", Worst);
	}
	return SimTest::Finish("ground_view_test");
}
