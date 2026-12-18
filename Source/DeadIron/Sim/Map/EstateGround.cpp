#include "EstateGround.h"

#include <algorithm>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "Ground/MudContact.h"
#include "Vehicle/SimJson.h"
#include "Weather/SnowField.h"

namespace DeadIronSim
{
// (Named, not anonymous: Unreal builds several .cpp files as one.)
namespace EstateDetail
{
constexpr double Square = 8.0; // Dead Iron terrain.ts GRID: obstacles filed by 8 m square
long long KeyOf(long long SX, long long SZ) { return (SZ + 1048576) * 2097152 + (SX + 1048576); }

bool ReadFile(const std::string& Path, std::vector<uint8_t>& Out)
{
	std::ifstream F(Path, std::ios::binary | std::ios::ate);
	if (!F) return false;
	const std::streamsize N = F.tellg();
	F.seekg(0);
	Out.resize(static_cast<size_t>(N));
	return N == 0 || static_cast<bool>(F.read(reinterpret_cast<char*>(Out.data()), N));
}
} // namespace EstateDetail
using namespace EstateDetail;

bool FEstateGround::Load(const std::string& Dir, std::string* Error)
{
	auto Fail = [&](const std::string& Why) {
		if (Error) *Error = Why;
		Nx = Nz = 0;
		return false;
	};
	Json J;
	if (!Json::ParseFile(Dir + "/estate_ground.json", J, Error)) return Fail(Error ? *Error : "estate_ground.json");
	Nx = int(J.Num("nx"));
	Nz = int(J.Num("nz"));
	CellSize = J.Num("cell", 2.0);
	X0 = J.Num("x0");
	Z0 = J.Num("z0");
	BaseHeight = J.Num("baseHeight");
	Quantum = J.Num("heightQuantum", 0.01);
	const Json* Sea = J.Get("seaLevel");
	bHasSea = Sea && Sea->IsNumber();
	SeaLevel = bHasSea ? Sea->N : -1000.0;
	const int CH = int(J.Num("chunkCells", 500));
	const int CX = int(J.Num("chunksX")), CZ = int(J.Num("chunksZ"));
	if (Nx <= 1 || Nz <= 1 || CH <= 0 || CX * CH + 1 != Nx || CZ * CH + 1 != Nz) return Fail("estate_ground.json: sizes don't add up");
	for (int K = 0; K < ClassCount; ++K) ClassSurface[K] = SurfaceGrass, ClassForest[K] = false;
	if (const Json* Cl = J.Get("classes"))
		for (const Json& C : Cl->A)
		{
			const int Id = int(C.Num("id", -1));
			if (Id < 0 || Id >= ClassCount) continue;
			ClassSurface[Id] = int(C.Num("surface"));
			ClassForest[Id] = C.Num("forest") > 0.5;
		}
	// The tracks and roads are earth and gravel that the weather softens like any open ground (the person, 0.13.0:
	// "the road should chew up like it's made of soil/mud - it's like tarmac at the moment"; there is no tarmac).
	ClassSurface[ClassTrack] = ClassSurface[ClassRoad] = int(SurfaceEarth);

	const size_t N = size_t(Nx) * size_t(Nz);
	Heights.assign(N, 0);
	Soft.assign(N, 0);
	Class.assign(N, 0);
	std::vector<uint8_t> B;
	const int Side = CH + 1;
	const size_t Per = size_t(Side) * size_t(Side);
	for (int Cj = 0; Cj < CZ; ++Cj)
		for (int Ci = 0; Ci < CX; ++Ci)
		{
			char Name[64];
			std::snprintf(Name, sizeof(Name), "/Ground/g_%d_%d.bin", Ci, Cj);
			if (!ReadFile(Dir + Name, B)) return Fail(std::string("cannot read ") + Dir + Name);
			if (B.size() != 8 + Per * 4 || B[0] != 'D' || B[1] != 'I' || B[2] != 'G' || B[3] != '2') return Fail(std::string("bad chunk ") + Name);
			const int Cols = B[4] | (B[5] << 8), Rows = B[6] | (B[7] << 8);
			if (Cols != Side || Rows != Side) return Fail(std::string("chunk size ") + Name);
			// DIG2 (Docs/Map.md): heights as differences from the plane through the three points before.
			const uint8_t* Lo = B.data() + 8;
			const uint8_t* Hi = Lo + Per;
			const uint8_t* S = Hi + Per;
			const uint8_t* K = S + Per;
			std::vector<uint16_t> Hc(Per);
			for (int R = 0; R < Side; ++R)
			{
				uint8_t Sv = 0;
				for (int C = 0; C < Side; ++C)
				{
					const size_t Src = size_t(R) * Side + C;
					const uint32_t Res = uint32_t(Lo[Src] | (Hi[Src] << 8));
					uint32_t Guess = 0;   // (all mod 2^16, as written)
					if (R > 0 && C > 0) Guess = Hc[Src - 1] + Hc[Src - Side] - Hc[Src - Side - 1];
					else if (C > 0) Guess = Hc[Src - 1];
					else if (R > 0) Guess = Hc[Src - Side];
					Hc[Src] = uint16_t(Guess + Res);
					Sv = uint8_t(Sv + S[Src]);
					const size_t Dst = Index(Ci * CH + C, Cj * CH + R);
					Heights[Dst] = Hc[Src];
					Soft[Dst] = Sv;
					Class[Dst] = K[Src] < ClassCount ? K[Src] : uint8_t(ClassGrass);
				}
			}
		}
	// The ground types (environment plan E1, Docs/GroundTypes.md): <Dir>/Types, optional. Any fault leaves the map
	// without them (Dead Iron's ground), never half-read.
	Type.clear();
	TypeCount = 0;
	{
		Json T;
		if (Json::ParseFile(Dir + "/Types/ground_types.json", T, nullptr))
		{
			if (const Json* Ts = T.Get("types"))
				for (const Json& E : Ts->A)
				{
					const int Id = int(E.Num("id", -1));
					if (Id < 0 || Id >= MaxTypes) continue;
					FTypeFeel& F = TypeFeel[Id];
					F.Soft = E.Num("soft", 0.0);
					F.Wet = E.Num("wet", 1.0);
					F.Grip = E.Num("grip", 1.0);
					F.Bump = E.Num("bump", 0.0);
					F.Pitch = std::max(0.5, E.Num("pitch", 1.0));
					F.Hidden = std::clamp(E.Num("hidden", 0.0), 0.0, 1.0);
					TypeCount = std::max(TypeCount, Id + 1);
				}
			std::vector<uint8_t> All(N, 0);
			bool bOk = TypeCount > 0;
			for (int Cj = 0; bOk && Cj < CZ; ++Cj)
				for (int Ci = 0; bOk && Ci < CX; ++Ci)
				{
					char Name[64];
					std::snprintf(Name, sizeof(Name), "/Types/t_%d_%d.bin", Ci, Cj);
					// DIT1: "DIT1", u16 cols, u16 rows, u32 byte length, runs of (u8 count - 1, u8 type).
					if (!ReadFile(Dir + Name, B) || B.size() < 12 || B[0] != 'D' || B[1] != 'I' || B[2] != 'T' || B[3] != '1') { bOk = false; break; }
					const int Cols = B[4] | (B[5] << 8), Rows = B[6] | (B[7] << 8);
					const size_t Len = size_t(B[8]) | (size_t(B[9]) << 8) | (size_t(B[10]) << 16) | (size_t(B[11]) << 24);
					if (Cols != Side || Rows != Side || B.size() != 12 + Len || Len % 2) { bOk = false; break; }
					size_t K = 0;
					for (size_t R = 0; R < Len; R += 2)
					{
						const int Count = B[12 + R] + 1;
						const uint8_t V = B[12 + R + 1] < TypeCount ? B[12 + R + 1] : uint8_t(0);
						for (int Q = 0; Q < Count && K < Per; ++Q, ++K)
							All[Index(Ci * CH + int(K % Side), Cj * CH + int(K / Side))] = V;
					}
					if (K != Per) bOk = false;
				}
			if (bOk) Type = std::move(All);
			else TypeCount = 0;
		}
	}

	// Bridges' decks: features.json.
	Decks.clear();
	{
		Json Fe;
		if (Json::ParseFile(Dir + "/features.json", Fe, nullptr))
			if (const Json* Bs = Fe.Get("bridges"))
				for (const Json& Bj : Bs->A)
				{
					FBridgeDeck D;
					D.X = Bj.Num("x"), D.Z = Bj.Num("z"), D.Span = Bj.Num("span"), D.Width = Bj.Num("width");
					D.Top0 = D.Top1 = Bj.Num("deck");
					if (const Json* E = Bj.Get("ends")) D.Top0 = E->At(0), D.Top1 = E->At(1);
					if (const Json* Dv = Bj.Get("dir")) D.DirX = Dv->At(0), D.DirZ = Dv->At(1);
					Decks.push_back(D);
				}
		// The ways' old wear (after the decks: it fades out onto them).
		Worn.Reset();
		if (Fe.IsObject()) Worn.Build(Fe, *this);
	}
	// Obstacles (buildings' walls, winch trees, posts): Data/Maps/Estate/obstacles.json and obstacles_<what>.json
	// ({"obstacles": [[x, z, r], ...]}: the sites' from Tools/map/make_sites.py, the trees' from theirs).
	Squares.clear();
	std::vector<std::string> Files;
	std::error_code Ec;
	for (const auto& E : std::filesystem::directory_iterator(Dir, Ec))
	{
		const std::string Name = E.path().filename().string();
		if (Name == "obstacles.json" || (Name.rfind("obstacles_", 0) == 0 && Name.size() > 15 && Name.substr(Name.size() - 5) == ".json"))
			Files.push_back(E.path().string());
	}
	std::sort(Files.begin(), Files.end());   // (the same order on every machine)
	for (const std::string& F : Files)
	{
		Json O;
		if (Json::ParseFile(F, O, nullptr))
			if (const Json* L = O.Get("obstacles"))
				for (const Json& X : L->A) AddObstacle({X.At(0), X.At(1), X.At(2)});
	}
	return true;
}

size_t FEstateGround::Index(int I, int J) const
{
	I = I < 0 ? 0 : (I >= Nx ? Nx - 1 : I);
	J = J < 0 ? 0 : (J >= Nz ? Nz - 1 : J);
	return size_t(J) * size_t(Nx) + size_t(I);
}

double FEstateGround::At(int I, int J) const { return BaseHeight + Heights[Index(I, J)] * Quantum; }

EGroundClass FEstateGround::ClassAtPoint(int I, int J) const { return EGroundClass(Class[Index(I, J)]); }

const FBridgeDeck* FEstateGround::DeckAt(double X, double Z) const
{
	for (const FBridgeDeck& D : Decks)
		if (D.Covers(X, Z)) return &D;
	return nullptr;
}

double FEstateGround::Height(double X, double Z) const
{
	if (X < X0 - 1.0 || Z < Z0 - 1.0 || X > X0 + (Nx - 1) * CellSize + 1.0 || Z > Z0 + (Nz - 1) * CellSize + 1.0) return NoGround;
	const double H = SurveyHeight(X, Z);
	if (const FBridgeDeck* D = DeckAt(X, Z)) return std::max(H, D->TopAt(X, Z));
	return H;
}

double FEstateGround::SurveyHeight(double X, double Z) const
{
	// Exactly FGridSurvey's: the diagonal from (1, 0) to (0, 1) of each cell.
	const double Fx = (X - X0) / CellSize;
	const double Fz = (Z - Z0) / CellSize;
	const int I = int(std::floor(Fx));
	const int J = int(std::floor(Fz));
	const double U = Fx - I;
	const double V = Fz - J;
	const double H00 = At(I, J), H10 = At(I + 1, J), H01 = At(I, J + 1), H11 = At(I + 1, J + 1);
	if (U + V <= 1.0) return H00 + U * (H10 - H00) + V * (H01 - H00);
	return H11 + (1.0 - U) * (H01 - H11) + (1.0 - V) * (H10 - H11);
}

double FEstateGround::WaySoil(double X, double Z)
{
	// Packed earth and gravel, dry: ruts a few cm deep under a laden truck (MudContact: the static sinkage at
	// 0.2 is about 3 cm), deeper as rain softens it and traffic works it up (worked ground), firmer and softer in
	// stretches (a stonier length, a wetter dip) and in patches (potholes start where it's softest).
	const double Stretch = MudContact::SoilNoise(X, Z, 9.0, 21u), Patch = MudContact::SoilNoise(X, Z, 2.2, 22u);
	return std::clamp(0.2 + 0.07 * Stretch + 0.05 * Patch, 0.1, 0.34);
}

double FEstateGround::DrySoftness(double X, double Z) const
{
	const double Fx = (X - X0) / CellSize;
	const double Fz = (Z - Z0) / CellSize;
	const int I = int(std::floor(Fx));
	const int J = int(std::floor(Fz));
	const double U = std::clamp(Fx - I, 0.0, 1.0);
	const double V = std::clamp(Fz - J, 0.0, 1.0);
	// (A track's or a road's own point: the ways' soil, WaySoil, not the map's near-hard 0.02 to 0.04.)
	auto S = [&](int A, int B) {
		const size_t K = Index(A, B);
		const uint8_t C = Class[K];
		if (C == ClassTrack || C == ClassRoad) return WaySoil(X0 + A * CellSize, Z0 + B * CellSize);
		// (Ground types: bog wetter, crag and boulder ground firmer, as the map was made.)
		// (Toward bog by its share of what is left to go, toward hard by its share of what it has.)
		if (Type.empty()) return Soft[K] / 255.0;
		const double S0 = Soft[K] / 255.0, D = TypeFeel[Type[K]].Soft;
		return D >= 0 ? S0 + D * (1 - S0) : S0 * (1 + D);
	};
	return (S(I, J) * (1 - U) + S(I + 1, J) * U) * (1 - V) + (S(I, J + 1) * (1 - U) + S(I + 1, J + 1) * U) * V;
}

EGroundClass FEstateGround::ClassAt(double X, double Z) const
{
	return ClassAtPoint(int(std::lround((X - X0) / CellSize)), int(std::lround((Z - Z0) / CellSize)));
}

bool FEstateGround::IsForest(double X, double Z) const { return ClassForest[ClassAt(X, Z)]; }

int FEstateGround::Surface(double X, double Z) const { return DeckAt(X, Z) ? int(SurfaceHard) : ClassSurface[ClassAt(X, Z)]; }

double FEstateGround::WetSoftness(double S0, double WetNow, int Surf)
{
	// Dead Iron weather.ts wetSoftness with CONFIG.weather.soften { rise 0.85, softFirst 0.6, firm 0.9, surface [1, 0.5, 0, 1] }.
	static const double Take[4] = {1.0, 0.5, 0.0, 1.0};
	const double Rise = 0.85, SoftFirst = 0.6, Firm = 0.9;
	const double T = (Surf >= 0 && Surf < 4) ? Take[Surf] : 1.0;
	const double E = WetNow - NormalWet;
	if (E >= 0)
	{
		const double Span = 1.0 - NormalWet;
		return S0 + (1.0 - S0) * Rise * (E / Span) * T * (1.0 - SoftFirst + SoftFirst * S0);
	}
	return S0 * std::max(0.0, 1.0 + Firm * E * T);
}

double FEstateGround::Softness(double X, double Z) const
{
	const double S0 = DrySoftness(X, Z);
	if (DeckAt(X, Z) || InFirm(X, Z)) return 0.0;
	// (Frozen ground carries a wheel: game loop L5, Docs/Loop.md "Weather windows".)
	const double Frozen = Snow.AnyFrost() ? FGroundSnow::FrostFirm(Snow.FrostAt(Height(X, Z))) : 1.0;
	if (Wet.Open == NormalWet && Wet.Forest == NormalWet) return S0 * Frozen;
	const double S = WetSoftness(S0, IsForest(X, Z) ? Wet.Forest : Wet.Open, Surface(X, Z));
	// (Ground types: how much of the weather's change it takes: bog and tussock swell more after rain, rock sheds it.)
	if (Type.empty()) return S * Frozen;
	return std::clamp(S0 + (S - S0) * FeelAt(X, Z).Wet, 0.0, 1.0) * Frozen;
}

int FEstateGround::TypeAtPoint(int I, int J) const { return Type.empty() ? 0 : Type[Index(I, J)]; }

int FEstateGround::TypeAt(double X, double Z) const
{
	return TypeAtPoint(int(std::lround((X - X0) / CellSize)), int(std::lround((Z - Z0) / CellSize)));
}

const FEstateGround::FTypeFeel& FEstateGround::FeelAt(double X, double Z) const
{
	static const FTypeFeel None;
	if (Type.empty()) return None;
	return TypeFeel[TypeAt(X, Z)];
}

double FEstateGround::GripScale(double X, double Z) const
{
	if (Type.empty() || DeckAt(X, Z) || InFirm(X, Z)) return 1.0;
	// (Bilinear between the four points round it, so the grip changes over a cell, not at a line.)
	const double Fx = (X - X0) / CellSize, Fz = (Z - Z0) / CellSize;
	const int I = int(std::floor(Fx)), J = int(std::floor(Fz));
	const double U = std::clamp(Fx - I, 0.0, 1.0), V = std::clamp(Fz - J, 0.0, 1.0);
	auto G = [&](int A, int B) { return TypeFeel[TypeAtPoint(A, B)].Grip; };
	return (G(I, J) * (1 - U) + G(I + 1, J) * U) * (1 - V) + (G(I, J + 1) * (1 - U) + G(I + 1, J + 1) * U) * V;
}

namespace
{
// A stable hash of a lattice cell (the same on every machine: co-op players feel the same lumps).
inline uint32_t LumpHash(int64_t A, int64_t B, uint32_t Salt)
{
	uint64_t H = uint64_t(A) * 0x9E3779B97F4A7C15ull ^ (uint64_t(B) + 0x632BE59BD9B4E019ull) * 0xC2B2AE3D27D4EB4Full ^ Salt;
	H ^= H >> 29; H *= 0xBF58476D1CE4E5B9ull; H ^= H >> 32;
	return uint32_t(H);
}
inline double Unit(uint32_t H) { return (H & 0xFFFFFF) / double(0x1000000); }
} // namespace

double FEstateGround::Lumps(double X, double Z, bool* Hard) const
{
	if (Hard) *Hard = false;
	if (Type.empty() || DeckAt(X, Z) || InFirm(X, Z)) return 0.0;
	// Lumps on a 1 m lattice: in each cell maybe one, somewhere in it, kept by the type at its middle with a share
	// that makes them its `Pitch` apart on average; a smooth dome `Bump` high (half to all of it) and about 0.45 of
	// its pitch across (tussocks and stumps are about as wide as they are apart). The highest under (x, z) counts.
	const double L = 1.0;
	const int64_t Ci = int64_t(std::floor(X / L)), Cj = int64_t(std::floor(Z / L));
	double Best = 0;
	bool bHard = false;
	for (int64_t Dj = -1; Dj <= 1; ++Dj)
		for (int64_t Di = -1; Di <= 1; ++Di)
		{
			const int64_t A = Ci + Di, B = Cj + Dj;
			const uint32_t H = LumpHash(A, B, 0x5EEDu);
			const double Px = (double(A) + 0.15 + 0.7 * Unit(H)) * L, Pz = (double(B) + 0.15 + 0.7 * Unit(H >> 8 | H << 24)) * L;
			const FTypeFeel& F = TypeFeel[TypeAt(Px, Pz)];
			if (F.Bump <= 0) continue;
			const double Keep = std::min(1.0, (L * L) / (F.Pitch * F.Pitch));
			const uint32_t H2 = LumpHash(A, B, 0xB0B5u);
			if (Unit(H2) >= Keep) continue;
			const double R = std::max(0.25, 0.45 * F.Pitch);
			const double D2 = ((X - Px) * (X - Px) + (Z - Pz) * (Z - Pz)) / (R * R);
			if (D2 >= 1) continue;
			const double Height = F.Bump * (0.5 + 0.5 * Unit(H2 >> 7 | H2 << 25));
			const double Dome = Height * (1 - D2) * (1 - D2);
			if (Dome > Best)
			{
				Best = Dome;
				bHard = Unit(LumpHash(A, B, 0x570Eu)) < F.Hidden;
			}
		}
	if (Hard) *Hard = bHard;
	return Best;
}

bool FEstateGround::SnowAt(double X, double Z, SnowPatch& Out) const
{
	if (!Snow.Any() || DeckAt(X, Z)) return false;
	const double H = Height(X, Z);
	if (H <= NoGround + 1.0) return false;
	// Drifted: round what stands in the wind where this machine's view has worked it (SnowField.h), else the
	// wind's ridges and the ground's lee (WindDrift), as the materials draw them.
	double Drift = 1.0;
	if (!SnowField().DriftAt(X, Z, Drift))
	{
		const V3 Nm = Normal(X, Z);
		Drift = WindDrift(X, Z, Snow.WindX, Snow.WindZ, Snow.Wind, Nm.x, Nm.z);
	}
	Out.Depth = Snow.At(H) * Drift * (IsForest(X, Z) ? 0.6 : 1.0);
	// Pressed by the wheels and boots that went before: thinner, and packed.
	Out.Packed = SnowField().PressAt(X, Z);
	Out.Depth *= 1.0 - 0.75 * Out.Packed;
	Out.Slush = Snow.Slush;
	Out.Ice = Snow.Ice;
	Out.Severity = Snow.Severity;
	return Out.Depth > 0.002 || Out.Ice > 0.01;
}

void FEstateGround::AddObstacle(const Obstacle& O)
{
	const long long SX = (long long)std::floor(O.X / Square), SZ = (long long)std::floor(O.Z / Square);
	Squares[KeyOf(SX, SZ)].push_back(O);
}

void FEstateGround::ObstaclesNear(double X, double Z, double R, std::vector<Obstacle>& Out) const
{
	// Dead Iron's order (as GridTerrain): squares by z, then x, both rising.
	Out.clear();
	if (!std::isfinite(X + Z + R) || R > 1000) return;
	const long long X0s = (long long)std::floor((X - R) / Square), X1s = (long long)std::floor((X + R) / Square);
	const long long Z0s = (long long)std::floor((Z - R) / Square), Z1s = (long long)std::floor((Z + R) / Square);
	for (long long SZ = Z0s; SZ <= Z1s; ++SZ)
		for (long long SX = X0s; SX <= X1s; ++SX)
		{
			auto It = Squares.find(KeyOf(SX, SZ));
			if (It != Squares.end()) Out.insert(Out.end(), It->second.begin(), It->second.end());
		}
	// Then the others' (the trees), appended.
	for (const IObstacleSource* S : ObstacleSources)
		if (S) S->ObstaclesNear(X, Z, R, Out);
}

bool FEstateGround::ClutterTop(double X, double Z, double& Top) const
{
	bool bAny = false;
	for (const IClutterSource* S : ClutterSources)
	{
		double T;
		if (S && S->ClutterTop(X, Z, T) && (!bAny || T > Top)) Top = T, bAny = true;
	}
	return bAny;
}

void FEstateGround::PressSnow(double X, double Z, double HalfLen, double HalfWid, double Yaw, double Amount, bool bMud) const
{
	SnowField().Press(X, Z, HalfLen, HalfWid, Yaw, Amount, bMud ? 1 : 0);
}
} // namespace DeadIronSim
