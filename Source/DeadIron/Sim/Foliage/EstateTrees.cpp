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
constexpr double RideSquare = 2.0;   // (rocks and dead wood) what a wheel climbs, filed this finely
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
	RideSquares.clear();
	NumRideItems = 0;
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
			const std::string Shape = M.Str("shape");
			T.Shape = Shape == "dome" ? FTreeModel::EShape::Dome : Shape == "stump" ? FTreeModel::EShape::Stump
				: Shape == "log" ? FTreeModel::EShape::Log : Shape == "windblow" ? FTreeModel::EShape::Windblow : FTreeModel::EShape::Upright;
			T.Low = M.Num("low", 0.0);
			T.Length = M.Num("length", 0.0);
			T.Plate = M.Num("plate", 0.0);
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
	// The solid ones, filed by square: an upright one (a trunk, a rock, a stump) where it stands; a windblow by its
	// root plate (its trunk is a lying collider and something a wheel climbs, not an upright); a log not at all.
	for (size_t K = 0; K < Trees.size(); ++K)
	{
		const FTree& T = Trees[K];
		if (!T.IsSolid()) continue;
		const FTreeModel::EShape Sh = Models[T.Model].Shape;
		if (Sh == FTreeModel::EShape::Log) continue;
		double X = T.X, Z = T.Z, R;
		if (Sh == FTreeModel::EShape::Windblow) PlateAt(T, X, Z, R);
		const long long SX = (long long)std::floor(X / Square), SZ = (long long)std::floor(Z / Square);
		Squares[KeyOf(SX, SZ)].push_back(uint32_t(K));
		++NumSolidTrees;
	}
	// What a wheel climbs, by 2 m square: every square its footprint reaches.
	for (size_t K = 0; K < Trees.size(); ++K)
	{
		const FTree& T = Trees[K];
		if (!T.IsRide()) continue;
		const FTreeModel& M = Models[T.Model];
		const double Sc = T.ScaleFactor();
		double X0r, X1r, Z0r, Z1r;
		if (M.Shape == FTreeModel::EShape::Log || M.Shape == FTreeModel::EShape::Windblow)
		{
			double Dx, Dz, Half;
			Axis(T, Dx, Dz, Half);
			const double Rr = M.Trunk * Sc + 0.1;
			X0r = std::min(T.X - Dx * Half, T.X + Dx * Half) - Rr; X1r = std::max(T.X - Dx * Half, T.X + Dx * Half) + Rr;
			Z0r = std::min(T.Z - Dz * Half, T.Z + Dz * Half) - Rr; Z1r = std::max(T.Z - Dz * Half, T.Z + Dz * Half) + Rr;
		}
		else
		{
			const double Rr = (M.Shape == FTreeModel::EShape::Stump ? M.Trunk * 1.7 : M.Radius * 0.8) * Sc;
			X0r = T.X - Rr; X1r = T.X + Rr; Z0r = T.Z - Rr; Z1r = T.Z + Rr;
		}
		for (long long SZ = (long long)std::floor(Z0r / RideSquare); SZ <= (long long)std::floor(Z1r / RideSquare); ++SZ)
			for (long long SX = (long long)std::floor(X0r / RideSquare); SX <= (long long)std::floor(X1r / RideSquare); ++SX)
			{
				// (A lying one: only the squares its axis passes near.)
				if (M.Shape == FTreeModel::EShape::Log || M.Shape == FTreeModel::EShape::Windblow)
				{
					double Dx, Dz, Half;
					Axis(T, Dx, Dz, Half);
					const double Cx = (SX + 0.5) * RideSquare - T.X, Cz = (SZ + 0.5) * RideSquare - T.Z;
					const double Perp = std::fabs(-Cx * Dz + Cz * Dx);
					if (Perp > RideSquare * 0.75 + M.Trunk * Sc) continue;
				}
				RideSquares[KeyOf(SX, SZ)].push_back(uint32_t(K));
			}
		++NumRideItems;
	}
	return true;
}

void FEstateTrees::Axis(const FTree& T, double& Dx, double& Dz, double& Half) const
{
	const double A = T.YawDegrees() * (3.14159265358979323846 / 180.0);
	Dx = std::cos(A);
	Dz = std::sin(A);
	Half = Models[T.Model].Length * T.ScaleFactor() * 0.5;
}

void FEstateTrees::PlateAt(const FTree& T, double& Px, double& Pz, double& R) const
{
	double Dx, Dz, Half;
	Axis(T, Dx, Dz, Half);
	Px = T.X - Dx * Half;
	Pz = T.Z - Dz * Half;
	R = Models[T.Model].Plate * T.ScaleFactor();
}

bool FEstateTrees::TopOf(const FTree& T, double X, double Z, double& Top) const
{
	const FTreeModel& M = Models[T.Model];
	const double Sc = T.ScaleFactor();
	switch (M.Shape)
	{
	case FTreeModel::EShape::Dome:
	{
		// A rock: from its mesh's lowest point up to its top, as a dome over 0.8 of its half width.
		const double R = std::max(0.1, M.Radius * Sc * 0.8);
		const double D2 = ((X - T.X) * (X - T.X) + (Z - T.Z) * (Z - T.Z)) / (R * R);
		if (D2 >= 1) return false;
		const double Base = T.Y + M.Low * Sc, Peak = T.Y + (M.Low + M.Height) * Sc;
		Top = Base + (Peak - Base) * std::sqrt(1 - D2);
		return true;
	}
	case FTreeModel::EShape::Stump:
	{
		// Flat over the cut top; its roots slope down to the ground out to 1.7 of that.
		const double R = std::max(0.05, M.Trunk * Sc);
		const double D = std::hypot(X - T.X, Z - T.Z);
		if (D >= R * 1.7) return false;
		const double Peak = T.Y + M.Height * Sc;
		Top = D <= R ? Peak : Peak + (T.Y + 0.04 - Peak) * (D - R) / (R * 0.7);
		return true;
	}
	case FTreeModel::EShape::Log:
	case FTreeModel::EShape::Windblow:
	{
		double Dx, Dz, Half;
		Axis(T, Dx, Dz, Half);
		const double Ax = (X - T.X) * Dx + (Z - T.Z) * Dz;   // along it (+ to its top)
		const double Pp = -(X - T.X) * Dz + (Z - T.Z) * Dx;  // across it
		const double R = std::max(0.03, M.Trunk * Sc);
		if (std::fabs(Ax) > Half || std::fabs(Pp) >= R) return false;
		double Lift = 0;
		if (M.Shape == FTreeModel::EShape::Windblow)
		{
			// (deadwood_models.windblow: the butt held up by the plate, down to the ground 0.42 of the way along.)
			const double S = (Ax + Half) / std::max(1e-3, 2 * Half);
			Lift = std::max(0.0, 0.42 - S) / 0.42 * M.Plate * Sc * 0.55;
		}
		Top = T.Y + Lift + R + std::sqrt(R * R - Pp * Pp);
		return true;
	}
	default:
		return false;
	}
}

bool FEstateTrees::ClutterTop(double X, double Z, double& Top) const
{
	if (!NumRideItems || !std::isfinite(X + Z)) return false;
	auto It = RideSquares.find(KeyOf((long long)std::floor(X / RideSquare), (long long)std::floor(Z / RideSquare)));
	if (It == RideSquares.end()) return false;
	bool bAny = false;
	for (uint32_t K : It->second)
	{
		double T;
		if (TopOf(Trees[K], X, Z, T) && (!bAny || T > Top)) Top = T, bAny = true;
	}
	return bAny;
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
				if (Models[T.Model].Shape == FTreeModel::EShape::Windblow)
				{
					double Px, Pz, Pr;
					PlateAt(T, Px, Pz, Pr);
					Out.push_back({Px, Pz, Pr});
				}
				else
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
