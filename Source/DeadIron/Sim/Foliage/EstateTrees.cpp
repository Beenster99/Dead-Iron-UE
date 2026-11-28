#include "Foliage/EstateTrees.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>

#include "Vehicle/SimJson.h"

namespace DeadIronSim
{
namespace
{
constexpr double Square = 8.0;   // Dead Iron terrain.ts GRID, as FEstateGround's
long long KeyOf(long long SX, long long SZ) { return (SZ + (1 << 20)) * (1LL << 21) + (SX + (1 << 20)); }

bool ReadFile(const std::string& Path, std::vector<uint8_t>& Out)
{
	std::ifstream F(Path, std::ios::binary);
	if (!F) return false;
	Out.assign(std::istreambuf_iterator<char>(F), std::istreambuf_iterator<char>());
	return true;
}

uint16_t U16(const uint8_t* P) { return uint16_t(P[0] | (P[1] << 8)); }
uint32_t U32(const uint8_t* P) { return uint32_t(P[0]) | (uint32_t(P[1]) << 8) | (uint32_t(P[2]) << 16) | (uint32_t(P[3]) << 24); }
} // namespace

bool FEstateTrees::Load(const std::string& Dir, std::string* Error)
{
	Models.clear();
	Trees.clear();
	Chunks.clear();
	Squares.clear();
	NumSolidTrees = 0;
	Json Spec;
	if (!Json::ParseFile(Dir + "/trees.json", Spec, Error)) return false;
	ChunkSize = Spec.Num("chunkSize", 1000.0);
	const double Base = Spec.Num("baseHeight", 0.0);
	if (const Json* Ms = Spec.Get("models"))
		for (const Json& M : Ms->A)
		{
			FTreeModel T;
			T.Name = M.Str("name");
			T.Species = M.Str("species");
			T.Height = M.Num("height", 10.0);
			T.Radius = M.Num("radius", 3.0);
			T.Trunk = M.Num("trunk", 0.2);
			T.bConifer = M.Bool("conifer");
			T.bEvergreen = M.Bool("evergreen");
			Models.push_back(T);
		}
	if (Models.empty())
	{
		if (Error) *Error = Dir + "/trees.json lists no models";
		return false;
	}
	// The field's frame and chunks: the estate's (estate_ground.json, one folder up).
	Json Ground;
	if (Json::ParseFile(Dir + "/../estate_ground.json", Ground, nullptr))
	{
		X0 = Ground.Num("x0", -5000.0);
		Z0 = Ground.Num("z0", -5000.0);
		ChunksX = int(Ground.Num("chunksX", 10));
		ChunksZ = int(Ground.Num("chunksZ", 10));
	}
	else
	{
		ChunksX = ChunksZ = 10;
	}
	Chunks.assign(size_t(ChunksX) * ChunksZ, FRange{});
	std::vector<uint8_t> B;
	for (int J = 0; J < ChunksZ; ++J)
		for (int I = 0; I < ChunksX; ++I)
		{
			FRange& R = Chunks[size_t(J) * ChunksX + I];
			R.Begin = R.End = Trees.size();
			if (!ReadFile(Dir + "/t_" + std::to_string(I) + "_" + std::to_string(J) + ".bin", B)) continue;
			if (B.size() < 12 || std::memcmp(B.data(), "DIT1", 4) != 0)
			{
				if (Error) *Error = "not a DIT1 tree file: t_" + std::to_string(I) + "_" + std::to_string(J) + ".bin";
				return false;
			}
			const uint32_t N = U32(&B[4]);
			if (B.size() < 12 + size_t(N) * 10)
			{
				if (Error) *Error = "tree file cut short: t_" + std::to_string(I) + "_" + std::to_string(J) + ".bin";
				return false;
			}
			const double Ox = X0 + I * ChunkSize, Oz = Z0 + J * ChunkSize;
			Trees.reserve(Trees.size() + N);
			for (uint32_t K = 0; K < N; ++K)
			{
				const uint8_t* P = &B[12 + size_t(K) * 10];
				FTree T;
				T.X = float(Ox + U16(P) * 0.02);
				T.Z = float(Oz + U16(P + 2) * 0.02);
				T.Y = float(Base + U16(P + 4) * 0.01);
				T.Model = P[6] < Models.size() ? P[6] : 0;
				T.Yaw = P[7];
				T.Scale = P[8];
				T.Flags = P[9];
				Trees.push_back(T);
			}
			R.End = Trees.size();
		}
	// The solid ones, filed by square.
	for (size_t K = 0; K < Trees.size(); ++K)
	{
		const FTree& T = Trees[K];
		if (!T.IsSolid()) continue;
		const long long SX = (long long)std::floor(T.X / Square), SZ = (long long)std::floor(T.Z / Square);
		Squares[KeyOf(SX, SZ)].push_back(uint32_t(K));
		++NumSolidTrees;
	}
	return true;
}

FEstateTrees::FRange FEstateTrees::Chunk(int I, int J) const
{
	if (I < 0 || J < 0 || I >= ChunksX || J >= ChunksZ) return FRange{};
	return Chunks[size_t(J) * ChunksX + I];
}

void FEstateTrees::ChunkOf(double X, double Z, int& I, int& J) const
{
	I = std::clamp(int(std::floor((X - X0) / ChunkSize)), 0, std::max(ChunksX - 1, 0));
	J = std::clamp(int(std::floor((Z - Z0) / ChunkSize)), 0, std::max(ChunksZ - 1, 0));
}

double FEstateTrees::TrunkRadius(const FTree& T) const { return Models[T.Model].Trunk * T.ScaleFactor(); }

double FEstateTrees::TreeHeight(const FTree& T) const { return Models[T.Model].Height * T.ScaleFactor(); }

void FEstateTrees::ObstaclesNear(double X, double Z, double R, std::vector<Obstacle>& Out) const
{
	// (As FEstateGround's: by square, z then x rising; every solid trunk in the squares reaching R.)
	if (!std::isfinite(X + Z + R) || R > 1000) return;
	const long long X0s = (long long)std::floor((X - R) / Square), X1s = (long long)std::floor((X + R) / Square);
	const long long Z0s = (long long)std::floor((Z - R) / Square), Z1s = (long long)std::floor((Z + R) / Square);
	for (long long SZ = Z0s; SZ <= Z1s; ++SZ)
		for (long long SX = X0s; SX <= X1s; ++SX)
		{
			auto It = Squares.find(KeyOf(SX, SZ));
			if (It == Squares.end()) continue;
			for (uint32_t K : It->second)
			{
				const FTree& T = Trees[K];
				Out.push_back({double(T.X), double(T.Z), TrunkRadius(T)});
			}
		}
}

void FEstateTrees::AnchorsNear(double X, double Z, double R, std::vector<size_t>& Out) const
{
	Out.clear();
	if (!std::isfinite(X + Z + R) || R > 1000) return;
	const long long X0s = (long long)std::floor((X - R) / Square), X1s = (long long)std::floor((X + R) / Square);
	const long long Z0s = (long long)std::floor((Z - R) / Square), Z1s = (long long)std::floor((Z + R) / Square);
	for (long long SZ = Z0s; SZ <= Z1s; ++SZ)
		for (long long SX = X0s; SX <= X1s; ++SX)
		{
			auto It = Squares.find(KeyOf(SX, SZ));
			if (It == Squares.end()) continue;
			for (uint32_t K : It->second)
			{
				const FTree& T = Trees[K];
				const double Dx = T.X - X, Dz = T.Z - Z;
				if (Dx * Dx + Dz * Dz <= R * R) Out.push_back(K);
			}
		}
}

long long FEstateTrees::NearestAnchor(double X, double Z, double R) const
{
	std::vector<size_t> Near;
	AnchorsNear(X, Z, R, Near);
	long long Best = -1;
	double BestD = R * R;
	for (size_t K : Near)
	{
		const double Dx = Trees[K].X - X, Dz = Trees[K].Z - Z;
		const double D = Dx * Dx + Dz * Dz;
		if (D <= BestD) BestD = D, Best = (long long)K;
	}
	return Best;
}
} // namespace DeadIronSim
