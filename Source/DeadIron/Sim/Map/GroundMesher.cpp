#include "Map/GroundMesher.h"

#include <algorithm>
#include <cmath>

#include "Map/EstateGround.h"

namespace DeadIronSim
{
int GroundLayerOf(int C)
{
	switch (C)
	{
	case ClassGrass:
	case ClassRush: return 0;
	case ClassMoor: return 1;
	case ClassPeat:
	case ClassMud: return 2;
	case ClassForest:
	case ClassWood: return 3;
	case ClassTrack:
	case ClassYard:
	case ClassRuin: return 4;
	case ClassRock: return 5;
	case ClassRoad: return 6;
	case ClassBed:
	case ClassShore:
	case ClassSeabed:
	case ClassBridge: return 7;
	default: return 0;
	}
}

bool GroundCellInHole(const std::vector<std::array<double, 4>>& Holes, double X, double Z, double Size)
{
	for (const std::array<double, 4>& H : Holes)
		if (X <= H[2] && X + Size >= H[0] && Z <= H[3] && Z + Size >= H[1]) return true;
	return false;
}

int GroundStepFor(double Distance, double Near, int MaxStep)
{
	int Step = 1;
	double Reach = Near;
	while (Distance > Reach && Step < MaxStep)
	{
		Step *= 2;
		Reach *= 2.0;
	}
	return Step;
}

int GroundStepKeep(double Distance, int Current, double Near, double Margin, int MaxStep)
{
	const int Want = GroundStepFor(Distance, Near, MaxStep);
	if (Current <= 0 || Current == Want) return Want;
	const int Lo = GroundStepFor(Distance > Margin ? Distance - Margin : 0.0, Near, MaxStep);
	const int Hi = GroundStepFor(Distance + Margin, Near, MaxStep);
	return Current >= Lo && Current <= Hi ? Current : Want;
}

void BuildGroundChunk(const FEstateGround& G, const GroundChunkSpec& S, GroundChunkMesh& Out)
{
	Out.Clear();
	if (!G.IsLoaded() || S.Step < 1 || S.Cells < 1) return;
	if (S.I0 < 0 || S.J0 < 0 || S.I0 >= G.Nx - 1 || S.J0 >= G.Nz - 1) return;
	const int Step = S.Step;
	const int I1 = std::min(S.I0 + S.Cells, G.Nx - 1), J1 = std::min(S.J0 + S.Cells, G.Nz - 1);
	// The chunk's columns and rows of points: every Step-th, and always its last edge.
	std::vector<int> Is, Js;
	for (int I = S.I0; I < I1; I += Step) Is.push_back(I);
	Is.push_back(I1);
	for (int J = S.J0; J < J1; J += Step) Js.push_back(J);
	Js.push_back(J1);
	const int Cols = int(Is.size()), Rows = int(Js.size());
	const double C = G.CellSize;
	auto Add = [&Out](double X, double Y, double Z, double Nx, double Ny, double Nz) {
		Out.Pos.insert(Out.Pos.end(), {float(X), float(Y), float(Z)});
		Out.Nrm.insert(Out.Nrm.end(), {float(Nx), float(Ny), float(Nz)});
		Out.UV.insert(Out.UV.end(), {float(X / 4.0), float(Z / 4.0)});
	};
	Out.Pos.reserve(size_t(Cols) * Rows * 3 + size_t(Cols + Rows) * 12);
	for (int R = 0; R < Rows; ++R)
		for (int Q = 0; Q < Cols; ++Q)
		{
			const int I = Is[Q], J = Js[R];
			// The slope over the points Step either side (the drawn surface's own at this step).
			const double Dx = (G.At(I + Step, J) - G.At(I - Step, J)) / (2.0 * Step * C);
			const double Dz = (G.At(I, J + Step) - G.At(I, J - Step)) / (2.0 * Step * C);
			const double L = std::sqrt(Dx * Dx + 1.0 + Dz * Dz);
			Add(G.X0 + I * C, G.At(I, J), G.Z0 + J * C, -Dx / L, 1.0 / L, -Dz / L);
		}
	Out.Tri.reserve(size_t(Cols - 1) * (Rows - 1) * 6);
	for (int R = 0; R + 1 < Rows; ++R)
		for (int Q = 0; Q + 1 < Cols; ++Q)
		{
			if (Step == 1 && G.ClassAtPoint(Is[Q], Js[R]) == ClassBridge) continue;   // (the deck is drawn over it)
			if (Step == 1 && !S.Holes.empty() && GroundCellInHole(S.Holes, G.X0 + Is[Q] * C, G.Z0 + Js[R] * C, C)) continue;   // (the pit's)
			const int32_t A = R * Cols + Q, B = A + 1, Cc = A + Cols, D = Cc + 1;
			Out.Tri.insert(Out.Tri.end(), {A, Cc, B, B, Cc, D});
		}
	if (S.Skirt <= 0) return;
	// The skirt: each edge's points again, Skirt m lower, joined to the edge both ways round (so it shows
	// from either side: which side faces out differs per edge).
	auto Edge = [&](const std::vector<int32_t>& Top) {
		const int32_t Base = int32_t(Out.Vertices());
		for (int32_t V : Top)
		{
			const float* P = &Out.Pos[size_t(V) * 3];
			Add(P[0], P[1] - S.Skirt, P[2], Out.Nrm[size_t(V) * 3], Out.Nrm[size_t(V) * 3 + 1], Out.Nrm[size_t(V) * 3 + 2]);
		}
		for (size_t K = 0; K + 1 < Top.size(); ++K)
		{
			const int32_t A = Top[K], B = Top[K + 1], Lo = Base + int32_t(K), Lo1 = Lo + 1;
			Out.Tri.insert(Out.Tri.end(), {A, Lo, B, B, Lo, Lo1, A, B, Lo, B, Lo1, Lo});
		}
	};
	std::vector<int32_t> North, South, West, East;
	for (int Q = 0; Q < Cols; ++Q)
	{
		North.push_back(Q);
		South.push_back((Rows - 1) * Cols + Q);
	}
	for (int R = 0; R < Rows; ++R)
	{
		West.push_back(R * Cols);
		East.push_back(R * Cols + Cols - 1);
	}
	Edge(North);
	Edge(South);
	Edge(West);
	Edge(East);
}

void BuildGroundWeights(const FEstateGround& G, int Px, std::vector<uint8_t>& A, std::vector<uint8_t>& B)
{
	A.assign(size_t(Px) * Px * 4, 0);
	B.assign(size_t(Px) * Px * 4, 0);
	if (!G.IsLoaded() || Px < 1) return;
	for (int Y = 0; Y < Px; ++Y)
		for (int X = 0; X < Px; ++X)
		{
			// The pixel's middle on the grid, and the 3 x 3 points round its nearest point.
			const int I = int(std::lround((X + 0.5) / Px * (G.Nx - 1)));
			const int J = int(std::lround((Y + 0.5) / Px * (G.Nz - 1)));
			float W[8] = {0};
			for (int Dj = -1; Dj <= 1; ++Dj)
				for (int Di = -1; Di <= 1; ++Di) W[GroundLayerOf(G.ClassAtPoint(std::clamp(I + Di, 0, G.Nx - 1), std::clamp(J + Dj, 0, G.Nz - 1)))] += 1.0f / 9.0f;
			const size_t O = (size_t(Y) * Px + X) * 4;
			for (int K = 0; K < 4; ++K)
			{
				A[O + K] = uint8_t(std::clamp(W[K] * 255.0f + 0.5f, 0.0f, 255.0f));
				B[O + K] = uint8_t(std::clamp(W[K + 4] * 255.0f + 0.5f, 0.0f, 255.0f));
			}
		}
}
} // namespace DeadIronSim
