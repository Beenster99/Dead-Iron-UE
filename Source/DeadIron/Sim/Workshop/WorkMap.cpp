#include "Workshop/WorkMap.h"

#include <algorithm>
#include <cmath>

#include "Workshop/Coverage.h"

namespace DeadIronWorkshop
{
namespace WorkMapDetail
{
// V with a share By (of 255) of it covered over.
uint8_t Less(uint8_t V, uint8_t By) { return uint8_t((int(V) * (255 - int(By)) + 127) / 255); }
} // namespace WorkMapDetail

bool WorkMap::Setup(const std::vector<V3>& Pos, const std::vector<uint32_t>& Idx)
{
	Clear();
	Points.clear();
	Normals.clear();
	double S = Cell;
	for (int Attempt = 0; Attempt < 8; ++Attempt)
	{
		Points.clear();
		Normals.clear();
		SampleTriangles(Pos, Idx, S, Points, &Normals);
		if (int(Points.size()) <= MaxPoints) break;
		S *= 1.4;
	}
	Spacing = S;
	Bare.assign(Points.size(), 0);
	Primer.assign(Points.size(), 0);
	Paint.assign(Points.size(), 0);
	return !Points.empty();
}

bool WorkMap::Any() const
{
	for (size_t I = 0; I < Points.size(); ++I)
		if (Bare[I] || Primer[I] || Paint[I]) return true;
	return false;
}

void WorkMap::Clear()
{
	std::fill(Bare.begin(), Bare.end(), 0);
	std::fill(Primer.begin(), Primer.end(), 0);
	std::fill(Paint.begin(), Paint.end(), 0);
	PaintColour = -1;
	PaintFinish.clear();
}

int WorkMap::Lay(EAct Act, const std::vector<uint32_t>& Idx, const std::vector<uint8_t>& Amount, int Colour, const std::string& Finish)
{
	if (Act == EAct::Coat || Idx.size() != Amount.size()) return 0;
	if (Act == EAct::Paint)
	{
		// (One colour for the painted areas: the one sprayed last.)
		PaintColour = Colour;
		PaintFinish = Finish;
	}
	int Changed = 0;
	for (size_t K = 0; K < Idx.size(); ++K)
	{
		const size_t I = Idx[K];
		const uint8_t A = Amount[K];
		if (I >= Points.size() || A == 0) continue;
		const uint8_t B0 = Bare[I], P0 = Primer[I], C0 = Paint[I];
		switch (Act)
		{
		case EAct::Blast:
			// Grit cuts everything back to steel where it lands.
			Bare[I] = std::max(Bare[I], A);
			Primer[I] = WorkMapDetail::Less(Primer[I], A);
			Paint[I] = WorkMapDetail::Less(Paint[I], A);
			break;
		case EAct::Prime:
			Primer[I] = std::max(Primer[I], A);
			Paint[I] = WorkMapDetail::Less(Paint[I], A);
			break;
		case EAct::Paint: Paint[I] = std::max(Paint[I], A); break;
		default: break;
		}
		if (Bare[I] != B0 || Primer[I] != P0 || Paint[I] != C0) ++Changed;
	}
	return Changed;
}

uint8_t WorkMap::OnTop(EAct Act, size_t I) const
{
	if (I >= Points.size()) return 0;
	switch (Act)
	{
	case EAct::Blast: return WorkMapDetail::Less(WorkMapDetail::Less(Bare[I], Primer[I]), Paint[I]);
	case EAct::Prime: return WorkMapDetail::Less(Primer[I], Paint[I]);
	case EAct::Paint: return Paint[I];
	default: return 0;
	}
}

double WorkMap::Share(EAct Act) const
{
	if (Points.empty() || Act == EAct::Coat) return 0;
	size_t N = 0;
	for (size_t I = 0; I < Points.size(); ++I)
		if (OnTop(Act, I) >= Full) ++N;
	return double(N) / double(Points.size());
}

std::vector<uint8_t> WorkMap::ChunkBytes(int C) const
{
	std::vector<uint8_t> Out;
	const size_t From = size_t(std::max(0, C)) * ChunkPoints, To = std::min(Points.size(), From + ChunkPoints);
	for (size_t I = From; I < To; ++I)
	{
		Out.push_back(Bare[I]);
		Out.push_back(Primer[I]);
		Out.push_back(Paint[I]);
	}
	return Out;
}

void WorkMap::SetChunk(int C, const uint8_t* Data, size_t N)
{
	const size_t From = size_t(std::max(0, C)) * ChunkPoints;
	for (size_t K = 0; K + 2 < N && K / 3 < size_t(ChunkPoints); K += 3)
	{
		const size_t I = From + K / 3;
		if (I >= Points.size()) break;
		Bare[I] = Data[K];
		Primer[I] = Data[K + 1];
		Paint[I] = Data[K + 2];
	}
}

void WorkAtlas::Build(const WorkMap& M)
{
	Bytes.clear();
	if (M.Points.empty()) return;
	V3 Lo(1e30, 1e30, 1e30), Hi(-1e30, -1e30, -1e30);
	for (const V3& P : M.Points)
	{
		Lo = V3(std::fmin(Lo.x, P.x), std::fmin(Lo.y, P.y), std::fmin(Lo.z, P.z));
		Hi = V3(std::fmax(Hi.x, P.x), std::fmax(Hi.y, P.y), std::fmax(Hi.z, P.z));
	}
	const V3 Size0 = Hi - Lo;
	// Cubes no smaller than the points are apart (so no holes between them), and few enough to fit.
	Vx = std::fmax(M.Spacing * 1.2, std::fmax(Size0.x, std::fmax(Size0.y, Size0.z)) / double(MaxDim - 4));
	Origin = Lo - V3(Vx * 2, Vx * 2, Vx * 2);
	const V3 Size = Size0 + V3(Vx * 4, Vx * 4, Vx * 4);
	for (int A = 0; A < 3; ++A)
	{
		const double L = A == 0 ? Size.x : (A == 1 ? Size.y : Size.z);
		Dims[A] = std::min(MaxDim, std::max(2, int(std::ceil(L / Vx))));
	}
	Grid = std::max(1, int(std::ceil(std::sqrt(double(Dims[2])))));
	W = Grid * Dims[0];
	H = ((Dims[2] + Grid - 1) / Grid) * Dims[1];
	Bytes.assign(size_t(W) * H * 4, 0);
	// Each point into its cube and the ones next to it it reaches (half a cube round it), the most of each layer.
	const double Reach = Vx * 0.5;
	for (size_t I = 0; I < M.Points.size(); ++I)
	{
		const V3 P = M.Points[I];
		const uint8_t L[3] = {M.OnTop(EAct::Blast, I), M.OnTop(EAct::Prime, I), M.Paint[I]};
		const int X0 = int(std::floor((P.x - Reach - Origin.x) / Vx)), X1 = int(std::floor((P.x + Reach - Origin.x) / Vx));
		const int Y0 = int(std::floor((P.y - Reach - Origin.y) / Vx)), Y1 = int(std::floor((P.y + Reach - Origin.y) / Vx));
		const int Z0 = int(std::floor((P.z - Reach - Origin.z) / Vx)), Z1 = int(std::floor((P.z + Reach - Origin.z) / Vx));
		for (int Z = std::max(0, Z0); Z <= std::min(Dims[2] - 1, Z1); ++Z)
			for (int Y = std::max(0, Y0); Y <= std::min(Dims[1] - 1, Y1); ++Y)
				for (int X = std::max(0, X0); X <= std::min(Dims[0] - 1, X1); ++X)
				{
					const int Tx = (Z % Grid) * Dims[0] + X, Ty = (Z / Grid) * Dims[1] + Y;
					uint8_t* B = &Bytes[(size_t(Ty) * W + Tx) * 4];
					B[2] = std::max(B[2], L[0]);   // r: bare
					B[1] = std::max(B[1], L[1]);   // g: primer
					B[0] = std::max(B[0], L[2]);   // b: paint
					B[3] = 255;
				}
	}
}

const uint8_t* WorkAtlas::At(const V3& P) const
{
	if (Bytes.empty()) return nullptr;
	const int X = int(std::floor((P.x - Origin.x) / Vx)), Y = int(std::floor((P.y - Origin.y) / Vx)), Z = int(std::floor((P.z - Origin.z) / Vx));
	if (X < 0 || Y < 0 || Z < 0 || X >= Dims[0] || Y >= Dims[1] || Z >= Dims[2]) return nullptr;
	const int Tx = (Z % Grid) * Dims[0] + X, Ty = (Z / Grid) * Dims[1] + Y;
	return &Bytes[(size_t(Ty) * W + Tx) * 4];
}
} // namespace DeadIronWorkshop
