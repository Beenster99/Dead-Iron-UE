// Where a truck's mud coat lies in her tile of the atlas (MudBody.h).
#include "Mud/MudBody.h"

#include <algorithm>
#include <cmath>

namespace DeadIronSim
{
namespace
{
double Clamp01(double V) { return V < 0 ? 0 : (V > 1 ? 1 : V); }
double Span(double Lo, double Hi) { return std::max(1e-3, Hi - Lo); }
} // namespace

// ---- Layout ----------------------------------------------------------------------------------------

int MudCoatLayout::FaceOf(const V3& N)
{
	const double X = std::fabs(N.x), Y = std::fabs(N.y), Z = std::fabs(N.z);
	if (X >= Y && X >= Z) return N.x < 0 ? 0 : 1;
	if (Z >= Y) return N.z < 0 ? 2 : 3;
	return N.y > 0 ? 4 : 5;
}

void MudCoatLayout::FaceAB(int Face, const V3& P, const V3& Lo, const V3& Hi, double& A, double& B)
{
	const double Ax = (P.x - Lo.x) / Span(Lo.x, Hi.x);
	const double Az = (P.z - Lo.z) / Span(Lo.z, Hi.z);
	const double Ay = P.y / Span(0, Hi.y);
	if (Face <= 1)
		A = Az, B = Ay;
	else if (Face <= 3)
		A = Ax, B = Ay;
	else
		A = Ax, B = Az;
	A = Clamp01(A);
	B = Clamp01(B);
}

int MudCoatLayout::LayerOf(int Face, const V3& P, const V3& Lo, const V3& Hi)
{
	if (Face <= 1)
	{
		// Outer: her skin on that side (the outer eighth of her width); inner: everything deeper.
		const double A = (P.x - Lo.x) / Span(Lo.x, Hi.x);
		return (Face == 0 ? A < 0.125 : A > 0.875) ? 0 : 1;
	}
	if (Face <= 3) return std::min(2, std::max(0, int(std::floor(3 * (P.z - Lo.z) / Span(Lo.z, Hi.z)))));
	return P.y > 0.55 * Hi.y ? 1 : 0;
}

void MudCoatLayout::Region(int Face, int Layer, int& X0, int& Y0, int& W, int& H)
{
	if (Face <= 1)
		X0 = Face * 256, Y0 = Layer * 104, W = 256, H = 104;
	else if (Face <= 3)
		X0 = Layer * 170, Y0 = 208 + (Face - 2) * 104, W = 170, H = 104;
	else
		X0 = ((Face - 4) * 2 + Layer) * 128, Y0 = 416, W = 128, H = 96;
}

void MudCoatLayout::TileUV(int Face, int Layer, double A, double B, double& U, double& V)
{
	// (Kept half a cell inside the region, so a texel filtered at its edge never reads the next one's.)
	int X0, Y0, W, H;
	Region(Face, Layer, X0, Y0, W, H);
	A = std::min(1.0 - 0.5 / W, std::max(0.5 / W, A));
	B = std::min(1.0 - 0.5 / H, std::max(0.5 / H, B));
	U = (X0 + A * W) / 512.0;
	V = (Y0 + B * H) / 512.0;
}

void MudCoatLayout::Texel(int Tile, int Face, int Layer, double A, double B, int& X, int& Y)
{
	double U, V;
	TileUV(Face, Layer, A, B, U, V);
	const int T = Tile - 1, PerRow = AtlasSize / TileSize;
	X = (T % PerRow) * TileSize + int(U * TileSize);
	Y = (T / PerRow) * TileSize + int(V * TileSize);
}
} // namespace DeadIronSim
