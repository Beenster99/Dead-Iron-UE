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
	// (The estate's roads are earth and gravel like its tracks: the person, 7 Dec and 0.13.0, "there is no
	// tarmac in the game", "the road should chew up like it's made of soil". Layer 6, tarmac, is unused.)
	case ClassTrack:
	case ClassRoad:
	case ClassYard:
	case ClassRuin: return 4;
	case ClassRock: return 5;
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
	// The skirt: each edge's points again, down to under anything a neighbour's edge can be there (the
	// lowest survey point within SkirtReach points along the edge, less 0.5 m, and at least Skirt m), joined
	// to the edge both ways round (so it shows from either side: which side faces out differs per edge).
	// EdgeLine: the survey's points along the edge, from index Lo to Hi of the other axis.
	auto Edge = [&](const std::vector<int32_t>& Top, bool bAlongI, int Fixed, int Lo, int Hi, const std::vector<int>& At) {
		std::vector<double> Line;
		Line.reserve(size_t(Hi - Lo + 1 + 2 * S.SkirtReach));
		for (int K = Lo - S.SkirtReach; K <= Hi + S.SkirtReach; ++K) Line.push_back(bAlongI ? G.At(K, Fixed) : G.At(Fixed, K));
		const int32_t Base = int32_t(Out.Vertices());
		for (size_t K = 0; K < Top.size(); ++K)
		{
			const int32_t V = Top[K];
			const float* P = &Out.Pos[size_t(V) * 3];
			const double Bottom = GroundSkirtBottom(Line, At[K] - Lo + S.SkirtReach, P[1], S.Skirt, S.SkirtReach);
			Add(P[0], Bottom, P[2], Out.Nrm[size_t(V) * 3], Out.Nrm[size_t(V) * 3 + 1], Out.Nrm[size_t(V) * 3 + 2]);
		}
		for (size_t K = 0; K + 1 < Top.size(); ++K)
		{
			const int32_t A = Top[K], B = Top[K + 1], Lo1 = Base + int32_t(K), Lo2 = Lo1 + 1;
			Out.Tri.insert(Out.Tri.end(), {A, Lo1, B, B, Lo1, Lo2, A, B, Lo1, B, Lo2, Lo1});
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
	Edge(North, true, Js.front(), Is.front(), Is.back(), Is);
	Edge(South, true, Js.back(), Is.front(), Is.back(), Is);
	Edge(West, false, Is.front(), Js.front(), Js.back(), Js);
	Edge(East, false, Is.back(), Js.front(), Js.back(), Js);
}

double GroundSkirtBottom(const std::vector<double>& Line, int Index, double Top, double Skirt, int Reach)
{
	double Low = Top;
	const int N = int(Line.size());
	for (int K = std::max(0, Index - Reach); K <= std::min(N - 1, Index + Reach); ++K) Low = std::min(Low, Line[size_t(K)]);
	return std::min(Top - Skirt, Low - 0.5);
}

double GroundSkirtGap(const FEstateGround& G, int Cells, int StepA, int StepB, const GroundChunkSpec& Sk, long long* Uncovered)
{
	if (!G.IsLoaded() || Cells < 1 || StepA < 1 || StepB < 1) return 0.0;
	double Worst = 0.0;
	long long Count = 0;
	// Along one shared edge (a line of survey points Lo..Hi), the two chunks' edges and their skirts.
	auto Check = [&](bool bAlongI, int Fixed, int Lo, int Hi) {
		std::vector<double> Line;
		for (int K = Lo - Sk.SkirtReach; K <= Hi + Sk.SkirtReach; ++K) Line.push_back(bAlongI ? G.At(K, Fixed) : G.At(Fixed, K));
		auto Poly = [&](int Step, std::vector<double>& H, std::vector<double>& Bot) {
			std::vector<int> P;
			for (int K = Lo; K < Hi; K += Step) P.push_back(K);
			P.push_back(Hi);
			H.assign(size_t(Hi - Lo + 1), 0.0);
			Bot.assign(H.size(), 0.0);
			for (size_t Q = 0; Q + 1 < P.size(); ++Q)
			{
				const double H0 = Line[size_t(P[Q] - Lo + Sk.SkirtReach)], H1 = Line[size_t(P[Q + 1] - Lo + Sk.SkirtReach)];
				const double B0 = GroundSkirtBottom(Line, P[Q] - Lo + Sk.SkirtReach, H0, Sk.Skirt, Sk.SkirtReach);
				const double B1 = GroundSkirtBottom(Line, P[Q + 1] - Lo + Sk.SkirtReach, H1, Sk.Skirt, Sk.SkirtReach);
				for (int K = P[Q]; K <= P[Q + 1]; ++K)
				{
					const double T = double(K - P[Q]) / double(P[Q + 1] - P[Q]);
					H[size_t(K - Lo)] = H0 + (H1 - H0) * T;
					Bot[size_t(K - Lo)] = B0 + (B1 - B0) * T;
				}
			}
		};
		std::vector<double> Ha, Ba, Hb, Bb;
		Poly(StepA, Ha, Ba);
		Poly(StepB, Hb, Bb);
		for (size_t K = 0; K < Ha.size(); ++K)
		{
			// The gap runs from the lower edge up to the higher; the higher one's skirt must reach the lower edge.
			const double Out = Ha[K] >= Hb[K] ? Ba[K] - Hb[K] : Bb[K] - Ha[K];
			if (Out > 1e-6) ++Count;
			Worst = std::max(Worst, Out);
		}
	};
	for (int C = Cells; C < G.Nx - 1; C += Cells)
		for (int J0 = 0; J0 < G.Nz - 1; J0 += Cells) Check(false, C, J0, std::min(J0 + Cells, G.Nz - 1));
	for (int C = Cells; C < G.Nz - 1; C += Cells)
		for (int I0 = 0; I0 < G.Nx - 1; I0 += Cells) Check(true, C, I0, std::min(I0 + Cells, G.Nx - 1));
	if (Uncovered) *Uncovered = Count;
	return Worst;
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
