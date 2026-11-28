#include "GridTerrain.h"

#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>

#include "SimJson.h"

namespace DeadIronSim
{
// (Named, not anonymous: Unreal builds several .cpp files as one, and anonymous namespaces would meet.)
namespace GridDetail
{
constexpr double Square = 8; // Dead Iron terrain.ts GRID
long long KeyOf(double X, double Z) { return (long long)(std::floor(Z / Square) + 4096) * 8192 + (long long)(std::floor(X / Square) + 4096); }
} // namespace GridDetail
using namespace GridDetail;

bool GridTerrain::Load(const std::string& Base, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(Base + ".json", J, Error)) return false;
	SizeX = J.Num("sizeX");
	SizeZ = J.Num("sizeZ");
	Cell = J.Num("cell", 1);
	Nx = int(J.Num("nx"));
	Nz = int(J.Num("nz"));
	SoftCell = J.Num("softCell", 1);
	SoftNx = int(J.Num("softNx"));
	SoftNz = int(J.Num("softNz"));
	Obstacles.clear();
	if (const Json* O = J.Get("obstacles"))
		for (const Json& X : O->A) Obstacles.push_back({X.At(0), X.At(1), X.At(2)});
	std::ifstream F(Base + ".bin", std::ios::binary);
	if (!F)
	{
		if (Error) *Error = "cannot open " + Base + ".bin";
		return false;
	}
	Heights.resize(size_t(Nx) * size_t(Nz));
	Soft.resize(size_t(SoftNx) * size_t(SoftNz));
	Surf.resize(Soft.size());
	F.read(reinterpret_cast<char*>(Heights.data()), std::streamsize(Heights.size() * sizeof(float)));
	F.read(reinterpret_cast<char*>(Soft.data()), std::streamsize(Soft.size()));
	F.read(reinterpret_cast<char*>(Surf.data()), std::streamsize(Surf.size()));
	if (!F)
	{
		if (Error) *Error = Base + ".bin is short";
		return false;
	}
	Index();
	return true;
}

void GridTerrain::Index()
{
	Squares.clear();
	for (const Obstacle& O : Obstacles) Squares[KeyOf(O.X, O.Z)].push_back(O);
}

double GridTerrain::Height(double X, double Z) const
{
	const double fc = Clamp((X + SizeX / 2) / Cell, 0, Nx - 1.0001);
	const double fr = Clamp((Z + SizeZ / 2) / Cell, 0, Nz - 1.0001);
	const int c = int(std::floor(fc));
	const int r = int(std::floor(fr));
	const double u = fc - c;
	const double v = fr - r;
	const double h00 = Heights[size_t(r * Nx + c)];
	const double h10 = Heights[size_t(r * Nx + c + 1)];
	const double h01 = Heights[size_t((r + 1) * Nx + c)];
	const double h11 = Heights[size_t((r + 1) * Nx + c + 1)];
	if (u + v <= 1) return h00 + u * (h10 - h00) + v * (h01 - h00);
	return h11 + (1 - u) * (h01 - h11) + (1 - v) * (h10 - h11);
}

double GridTerrain::Softness(double X, double Z) const
{
	const double fc = Clamp((X + SizeX / 2) / SoftCell, 0, SoftNx - 1.0001);
	const double fr = Clamp((Z + SizeZ / 2) / SoftCell, 0, SoftNz - 1.0001);
	const int c = int(std::floor(fc));
	const int r = int(std::floor(fr));
	const double u = fc - c;
	const double v = fr - r;
	const size_t i = size_t(r * SoftNx + c);
	const size_t n = size_t(SoftNx);
	return ((Soft[i] * (1 - u) + Soft[i + 1] * u) * (1 - v) + (Soft[i + n] * (1 - u) + Soft[i + n + 1] * u) * v) / 255;
}

int GridTerrain::Surface(double X, double Z) const
{
	// (The nearest point of the softness grid: JavaScript's Math.round, halves upward.)
	const int c = int(std::floor((X + SizeX / 2) / SoftCell + 0.5));
	const int r = int(std::floor((Z + SizeZ / 2) / SoftCell + 0.5));
	if (c < 0 || r < 0 || c >= SoftNx || r >= SoftNz) return SurfaceGrass;
	return Surf[size_t(r * SoftNx + c)];
}

void GridTerrain::ObstaclesNear(double X, double Z, double R, std::vector<Obstacle>& Out) const
{
	Out.clear();
	if (!std::isfinite(X + Z + R) || R > 1000) return;
	for (double gz = std::floor((Z - R) / Square); gz <= std::floor((Z + R) / Square); gz++)
		for (double gx = std::floor((X - R) / Square); gx <= std::floor((X + R) / Square); gx++)
		{
			auto It = Squares.find(KeyOf(gx * Square, gz * Square));
			if (It != Squares.end()) Out.insert(Out.end(), It->second.begin(), It->second.end());
		}
}
} // namespace DeadIronSim
