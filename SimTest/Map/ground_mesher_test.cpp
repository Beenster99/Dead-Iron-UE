// The ground built as meshes in the game (Source/DeadIron/Sim/Map/GroundMesher, map baker M1), on the
// estate's own pack. Run from the repository root (ctest does).
#include <cmath>
#include <random>
#include <string>

#include "Map/EstateGround.h"
#include "Map/GroundMesher.h"
#include "simtest.h"

using namespace DeadIronSim;

// The mesh's height at (x, z): the triangle of its grid the point is in, as the chunk splits its cells.
static double MeshHeight(const GroundChunkMesh& M, int Cols, double X0, double Z0, double Cell, double X, double Z)
{
	const double U = (X - X0) / Cell, V = (Z - Z0) / Cell;
	const int Q = int(std::floor(U)), R = int(std::floor(V));
	const double Fu = U - Q, Fv = V - R;
	auto H = [&](int q, int r) { return double(M.Pos[(size_t(r) * Cols + q) * 3 + 1]); };
	const double A = H(Q, R), B = H(Q + 1, R), C = H(Q, R + 1), D = H(Q + 1, R + 1);
	// Split from b (+x,-z) to c (-x,+z): triangle a, c, b where Fu + Fv <= 1, else b, c, d.
	if (Fu + Fv <= 1.0) return A + (B - A) * Fu + (C - A) * Fv;
	return D + (C - D) * (1.0 - Fu) + (B - D) * (1.0 - Fv);
}

int main()
{
	std::string Err;
	FEstateGround G;
	SIMTEST_CHECK(G.Load("Data/Maps/Estate", &Err), ("the estate's ground loads " + Err).c_str());
	if (!G.IsLoaded()) return SimTest::Finish("ground_mesher_test");

	SIMTEST_SECTION("Full detail is the ground contract");
	// A chunk round the yard (sim 3060, -1870), no skirt so the grid is all there is.
	const int I0 = int((3060 - 125 - G.X0) / G.CellSize), J0 = int((-1870 - 125 - G.Z0) / G.CellSize);
	GroundChunkSpec S;
	S.I0 = I0;
	S.J0 = J0;
	S.Cells = 125;
	S.Step = 1;
	S.Skirt = 0;
	GroundChunkMesh M;
	BuildGroundChunk(G, S, M);
	SIMTEST_CHECK(M.Vertices() == 126 * 126, "126 x 126 points");
	SIMTEST_CHECK(M.Triangles() > 125 * 125 * 2 - 400 && M.Triangles() <= 125 * 125 * 2, "two triangles a cell (less any bridge cells)");
	std::mt19937 Rng(7);
	std::uniform_real_distribution<double> Uu(0.0, 125.0 * G.CellSize - 1e-6);
	double Worst = 0;
	for (int K = 0; K < 20000; ++K)
	{
		const double X = G.X0 + I0 * G.CellSize + Uu(Rng), Z = G.Z0 + J0 * G.CellSize + Uu(Rng);
		Worst = std::max(Worst, std::abs(MeshHeight(M, 126, G.X0 + I0 * G.CellSize, G.Z0 + J0 * G.CellSize, G.CellSize, X, Z) - G.SurveyHeight(X, Z)));
	}
	SIMTEST_CHECK(Worst < 0.002, ("drawn = survey at 20,000 points (worst " + std::to_string(Worst) + " m)").c_str());
	bool Up = true;
	for (size_t V = 0; V < M.Nrm.size(); V += 3) Up = Up && M.Nrm[V + 1] > 0.2f && std::abs(M.Nrm[V] * M.Nrm[V] + M.Nrm[V + 1] * M.Nrm[V + 1] + M.Nrm[V + 2] * M.Nrm[V + 2] - 1.0f) < 1e-3f;
	SIMTEST_CHECK(Up, "normals are unit and face up");
	// Winding: the game's ground meshes' (a, c, b): in sim (x, y, z) the cross (c - a) x (b - a) points up.
	{
		const float* P = M.Pos.data();
		const int32_t A = M.Tri[0], C = M.Tri[1], B = M.Tri[2];
		const double Ax = P[A * 3], Az = P[A * 3 + 2], Cx = P[C * 3] - Ax, Cz = P[C * 3 + 2] - Az, Bx = P[B * 3] - Ax, Bz = P[B * 3 + 2] - Az;
		SIMTEST_CHECK(Cx == 0 && Cz > 0 && Bx > 0 && Bz == 0, "the first triangle is a, c, b: a, then south, then east");
	}

	SIMTEST_SECTION("A hole for the shed's inspection pit");
	{
		// A 1.5 x 8 m hole across cell edges: every cell touching it goes (2 x 5 cells), at full detail only;
		// the points stay.
		GroundChunkSpec H = S;
		const double Hx = G.X0 + (I0 + 40) * G.CellSize + 1.3, Hz = G.Z0 + (J0 + 60) * G.CellSize + 0.5;
		H.Holes.push_back({Hx, Hz, Hx + 1.5, Hz + 8.0});
		GroundChunkMesh MH;
		BuildGroundChunk(G, H, MH);
		SIMTEST_CHECK(MH.Vertices() == M.Vertices(), "the same points");
		SIMTEST_CHECK(M.Triangles() - MH.Triangles() == 2 * 5 * 2, "2 x 5 cells (two triangles each) left out");
		SIMTEST_CHECK(GroundCellInHole(H.Holes, Hx - 2.0, Hz, 2.0) && !GroundCellInHole(H.Holes, Hx - 2.4, Hz, 2.0), "a cell touching the hole's edge is in it, one clear of it isn't");
		// No triangle's middle in the hole.
		bool Clear = true;
		for (size_t T = 0; T < MH.Tri.size(); T += 3)
		{
			double X = 0, Z = 0;
			for (int K = 0; K < 3; ++K) X += MH.Pos[size_t(MH.Tri[T + K]) * 3] / 3.0, Z += MH.Pos[size_t(MH.Tri[T + K]) * 3 + 2] / 3.0;
			Clear = Clear && !(X > Hx && X < Hx + 1.5 && Z > Hz && Z < Hz + 8.0);
		}
		SIMTEST_CHECK(Clear, "no ground drawn in the hole");
		H.Step = 2;
		BuildGroundChunk(G, H, MH);
		GroundChunkSpec C2 = S;
		C2.Step = 2;
		GroundChunkMesh M2;
		BuildGroundChunk(G, C2, M2);
		SIMTEST_CHECK(MH.Triangles() == M2.Triangles(), "coarser steps keep it (far off, nobody sees into it)");
		// The rut patch draws nothing there either (0.5.0: it filled the pit to the floor), on the same cells.
		FEstateGround GH;
		SIMTEST_CHECK(GH.Load("Data/Maps/Estate", &Err), "the ground loads again");
		GH.SetHoles(H.Holes);
		FEstateSurvey Survey(GH);
		SIMTEST_CHECK(!Survey.Drawn(Hx + 0.7, Hz + 4.0) && !Survey.Drawn(Hx - 0.2, Hz + 1.0), "the patch draws nothing in the hole, nor in a cell touching it");
		SIMTEST_CHECK(Survey.Drawn(Hx - 3.0, Hz + 4.0) && Survey.Drawn(Hx + 0.7, Hz + 12.0), "and everywhere else as before");
		const FEstateSurvey Whole(G);
		SIMTEST_CHECK(Whole.Drawn(Hx + 0.7, Hz + 4.0), "a ground with no hole is drawn there");
		SIMTEST_CHECK(GH.Height(Hx + 0.7, Hz + 4.0) == G.Height(Hx + 0.7, Hz + 4.0), "the trucks' ground is whole (a wheel never drops in)");
		// Every cell the mesher leaves out, the patch leaves out; every one it keeps, the patch draws.
		bool Same = true;
		for (int J = J0 + 55; J < J0 + 70; ++J)
			for (int I = I0 + 36; I < I0 + 46; ++I)
			{
				const double X = G.X0 + I * G.CellSize, Z = G.Z0 + J * G.CellSize;
				Same = Same && (GroundCellInHole(H.Holes, X, Z, G.CellSize) == !Survey.Drawn(X + 1.0, Z + 1.0));
			}
		SIMTEST_CHECK(Same, "the patch's gap is the drawn ground's, cell for cell");
	}

	SIMTEST_SECTION("Coarser chunks");
	S.Step = 4;
	BuildGroundChunk(G, S, M);
	SIMTEST_CHECK(M.Vertices() == 33 * 33, "every 4th point: 33 x 33 (the last edge kept)");
	bool OnPoints = true;
	for (int R = 0; R < 33; ++R)
		for (int Q = 0; Q < 33; ++Q)
		{
			const int I = std::min(I0 + Q * 4, I0 + 125), J = std::min(J0 + R * 4, J0 + 125);
			OnPoints = OnPoints && std::abs(M.Pos[(size_t(R) * 33 + Q) * 3 + 1] - G.At(I, J)) < 1e-3;
		}
	SIMTEST_CHECK(OnPoints, "its points are the survey's own points");
	S.Skirt = 3;
	BuildGroundChunk(G, S, M);
	SIMTEST_CHECK(M.Vertices() == 33 * 33 + 4 * 33, "a skirt under each of four edges");
	SIMTEST_CHECK(M.Pos[size_t(33 * 33) * 3 + 1] <= M.Pos[1] - 3.0f + 1e-3, "the skirt hangs at least 3 m under its edge");
	S.I0 = G.Nx - 10;
	S.Step = 2;
	S.Skirt = 0;
	BuildGroundChunk(G, S, M);
	// (9 cells left: points Nx-10, -8, -6, -4, -2 and the edge's -1; 125 cells down at 2: 63 rows and the last.)
	SIMTEST_CHECK(M.Vertices() == 6 * 64, "a chunk at the field's edge stops at the edge");
	S.I0 = G.Nx + 5;
	BuildGroundChunk(G, S, M);
	SIMTEST_CHECK(M.Vertices() == 0, "a chunk off the field is empty");

	SIMTEST_SECTION("No crack between chunks at any two steps (holes in the hills)");
	{
		// The old skirt (a fixed depth, here 1.5 x the finer step at its deepest) left gaps on burn banks and crags.
		GroundChunkSpec Old;
		Old.Skirt = 3.0;
		Old.SkirtReach = 0;
		long long OldN = 0;
		const double OldGap = GroundSkirtGap(G, 125, 1, 4, Old, &OldN);
		SIMTEST_CHECK(OldGap > 1.0 && OldN > 0, ("a fixed 3 m skirt leaves gaps (" + std::to_string(OldN) + " points, worst " + std::to_string(OldGap) + " m)").c_str());
		GroundChunkSpec Now;   // (BuildGroundChunk's defaults, as ADIBakedGround uses them)
		Now.Skirt = 1.0;
		const int Steps[] = {1, 2, 4, 8, 16};
		double Worst2 = 0;
		long long N = 0;
		for (int A : Steps)
			for (int B : Steps)
				if (A < B)
				{
					long long Nab = 0;
					Worst2 = std::max(Worst2, GroundSkirtGap(G, 125, A, B, Now, &Nab));
					N += Nab;
				}
		SIMTEST_CHECK(Worst2 <= 0.0 && N == 0, ("every pair of steps 1..16: no gap stands out of the skirts (" + std::to_string(N) + " points, worst " + std::to_string(Worst2) + " m)").c_str());
		// And BuildGroundChunk hangs exactly those skirts.
		GroundChunkSpec C = S;
		C.I0 = I0;
		C.Step = 8;
		C.Skirt = 1.0;
		BuildGroundChunk(G, C, M);
		const int Cols = int(M.Pos.size() / 3) - 4 * 17;   // (125 cells at 8: 16 points and the last, square)
		SIMTEST_CHECK(Cols == 17 * 17, "a step 8 chunk: 17 x 17 points and four skirts");
		std::vector<double> Line;
		for (int K = I0 - 16; K <= I0 + 125 + 16; ++K) Line.push_back(G.At(K, J0));
		bool Same = true;
		for (int Q = 0; Q < 17; ++Q)
		{
			const int I = std::min(I0 + Q * 8, I0 + 125);
			const double Want = GroundSkirtBottom(Line, I - I0 + 16, G.At(I, J0), 1.0, 16);
			Same = Same && std::abs(M.Pos[size_t(17 * 17 + Q) * 3 + 1] - Want) < 1e-3;
		}
		SIMTEST_CHECK(Same, "the north skirt reaches the lowest survey point within 16 along its edge");
	}

	SIMTEST_SECTION("Detail by distance");
	SIMTEST_CHECK(GroundStepFor(0) == 1 && GroundStepFor(399) == 1, "full detail within 400 m");
	SIMTEST_CHECK(GroundStepFor(500) == 2 && GroundStepFor(1000) == 4 && GroundStepFor(2000) == 8, "halved as the distance doubles");
	SIMTEST_CHECK(GroundStepFor(100000) == 16, "never coarser than every 16th point (32 m)");
	// A camera swinging round its player on a boundary doesn't have chunks rebuilt back and forth.
	SIMTEST_CHECK(GroundStepKeep(410, 1) == 1 && GroundStepKeep(390, 2) == 2, "a step kept within 40 m either side of its boundary");
	SIMTEST_CHECK(GroundStepKeep(450, 1) == 2 && GroundStepKeep(350, 2) == 1, "and changed beyond it");
	SIMTEST_CHECK(GroundStepKeep(410, 0) == 2 && GroundStepKeep(2000, 1) == 8, "not drawn yet, or far off: the distance's own step");

	SIMTEST_SECTION("Layer weights");
	std::vector<uint8_t> A, B;
	BuildGroundWeights(G, 256, A, B);
	SIMTEST_CHECK(A.size() == 256u * 256u * 4u && B.size() == A.size(), "two RGBA pictures");
	bool Sum = true;
	for (size_t P = 0; P < A.size(); P += 4)
	{
		int T = 0;
		for (int K = 0; K < 4; ++K) T += A[P + K] + B[P + K];
		Sum = Sum && std::abs(T - 255) <= 4;
	}
	SIMTEST_CHECK(Sum, "the eight weights add to one everywhere");
	SIMTEST_CHECK(GroundLayerOf(ClassTrack) == 4 && GroundLayerOf(ClassRoad) == 4 && GroundLayerOf(ClassPeat) == 2, "classes go to make_terrain's layers");

	return SimTest::Finish("ground_mesher_test");
}
