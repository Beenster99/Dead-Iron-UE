#include "Foliage/GroundCover.h"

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
bool ReadFile(const std::string& Path, std::vector<uint8_t>& Out)
{
	std::ifstream F(Path, std::ios::binary);
	if (!F) return false;
	Out.assign(std::istreambuf_iterator<char>(F), std::istreambuf_iterator<char>());
	return true;
}

uint32_t U32(const uint8_t* P) { return uint32_t(P[0]) | (uint32_t(P[1]) << 8) | (uint32_t(P[2]) << 16) | (uint32_t(P[3]) << 24); }

// Runs of (count - 1, value) into Out (exactly N values); false if they don't add up.
bool Unrun(const uint8_t* P, size_t Bytes, size_t N, std::vector<uint8_t>& Out)
{
	Out.clear();
	Out.reserve(N);
	for (size_t K = 0; K + 2 <= Bytes; K += 2)
	{
		const size_t Count = size_t(P[K]) + 1;
		if (Out.size() + Count > N) return false;
		Out.insert(Out.end(), Count, P[K + 1]);
	}
	return Out.size() == N;
}

uint32_t Mix(uint32_t X)
{
	X ^= X >> 16; X *= 0x7feb352dU; X ^= X >> 15; X *= 0x846ca68bU; X ^= X >> 16;
	return X;
}
} // namespace

double FGroundCover::Hash01(uint32_t A, uint32_t B, uint32_t C)
{
	const uint32_t H = Mix(A * 0x9E3779B1U ^ Mix(B * 0x85EBCA77U ^ Mix(C * 0xC2B2AE3DU + 0x27D4EB2FU)));
	return (H & 0xFFFFFF) / double(0x1000000);
}

bool FGroundCover::Load(const std::string& Dir, std::string* Error)
{
	Layers.clear(); Species.clear(); Communities.clear(); Com.clear(); Dens.clear(); Nx = Nz = 0;
	Json Spec;
	if (!Json::ParseFile(Dir + "/foliage.json", Spec, Error)) return false;
	if (const Json* Ls = Spec.Get("layers"))
		for (const Json& L : Ls->A)
		{
			FCoverLayer C;
			C.Name = L.Str("name");
			C.Spacing = std::max(0.2, L.Num("spacing", 1.0));
			C.Reach = L.Num("reach", 50.0);
			C.MinDraw = L.Num("min_draw_m", 0.0);
			Layers.push_back(C);
		}
	if (const Json* Ss = Spec.Get("species"))
		for (const Json& S : Ss->A)
		{
			FCoverSpecies C;
			C.Name = S.Str("name");
			C.Mesh = S.Str("mesh");
			C.Cull = S.Num("cull_m", 50.0);
			C.CullSpread = std::max(1.0, S.Num("cull_spread", 1.0));
			C.bShadow = S.Bool("shadow");
			if (const Json* Sc = S.Get("scale")) C.ScaleLo = Sc->At(0, 0.8), C.ScaleHi = Sc->At(1, 1.2);
			C.Sink = S.Num("sink_m", 0.03);
			C.bAlign = S.Bool("align");
			C.GroundBlend = S.Num("ground_blend", 1.0);
			Species.push_back(C);
		}
	if (const Json* Cs = Spec.Get("communities"))
		for (const Json& C : Cs->A)
		{
			FCoverCommunity M;
			M.Name = C.Str("name");
			M.Share.assign(Layers.size(), 0.0f);
			M.Pick.assign(Layers.size(), {});
			if (const Json* Ls = C.Get("layers"))
				for (const Json& L : Ls->A)
				{
					const int Li = int(L.Num("layer", -1));
					if (Li < 0 || Li >= int(Layers.size())) continue;
					M.Share[Li] = float(L.Num("p", 0.0));
					double Sum = 0;
					if (const Json* Sp = L.Get("species"))
					{
						for (const Json& P : Sp->A) Sum += P.At(1, 0.0);
						double Run = 0;
						for (const Json& P : Sp->A)
						{
							const int Si = int(P.At(0, -1));
							if (Si < 0 || Si >= int(Species.size()) || Sum <= 0) continue;
							Run += P.At(1, 0.0) / Sum;
							M.Pick[Li].push_back({uint16_t(Si), float(Run)});
						}
					}
					if (M.Pick[Li].empty()) M.Share[Li] = 0.0f;
				}
			Communities.push_back(M);
		}
	// (15 Dec) No circle at the edge of the plants: each species thins out over its bands (Cull .. Cull x
	// CullSpread) and must have done so before its layer's lattice ends, or every one of it stops at once at
	// the reach. Where a species' tail runs past the furthest layer it grows in, the tail ends at that reach.
	{
		std::vector<double> Most(Species.size(), 0.0);
		for (const FCoverCommunity& M : Communities)
			for (size_t Li = 0; Li < M.Pick.size(); ++Li)
				for (const auto& P : M.Pick[Li])
					if (P.first < Most.size()) Most[P.first] = std::max(Most[P.first], Layers[Li].Reach);
		for (size_t Si = 0; Si < Species.size(); ++Si)
		{
			FCoverSpecies& C = Species[Si];
			if (Most[Si] <= 0.0) continue;
			const double Tail = std::min(C.Cull * C.CullSpread, Most[Si]);
			if (C.Cull > 0.7 * Tail) C.Cull = 0.7 * Tail;
			C.CullSpread = std::max(1.0, Tail / std::max(1.0, C.Cull));
		}
	}
	if (Layers.empty() || Species.empty() || Communities.empty())
	{
		if (Error) *Error = Dir + "/foliage.json has no layers, species or communities";
		return false;
	}
	// The field.
	Json Ground;
	if (!Json::ParseFile(Dir + "/../estate_ground.json", Ground, Error)) return false;
	X0 = Ground.Num("x0", -5000.0);
	Z0 = Ground.Num("z0", -5000.0);
	Cell = Ground.Num("cell", 2.0);
	const int ChunkCells = int(Ground.Num("chunkCells", 500));
	const int CX = int(Ground.Num("chunksX", 10)), CZ = int(Ground.Num("chunksZ", 10));
	Nx = int(Ground.Num("nx", 5001));
	Nz = int(Ground.Num("nz", 5001));
	Com.assign(size_t(Nx) * Nz, 0);
	Dens.assign(size_t(Nx) * Nz, 0);
	std::vector<uint8_t> B, A, D;
	for (int J = 0; J < CZ; ++J)
		for (int I = 0; I < CX; ++I)
		{
			const std::string Name = "c_" + std::to_string(I) + "_" + std::to_string(J) + ".bin";
			if (!ReadFile(Dir + "/" + Name, B)) continue;   // (a missing chunk grows nothing)
			if (B.size() < 12 || std::memcmp(B.data(), "DIC1", 4) != 0)
			{
				if (Error) *Error = "not a DIC1 cover file: " + Name;
				Nx = Nz = 0;
				return false;
			}
			const int Cols = B[4] | (B[5] << 8), Rows = B[6] | (B[7] << 8);
			const size_t N = size_t(Cols) * Rows;
			const uint32_t La = U32(&B[8]);
			if (12 + size_t(La) + 4 > B.size()) { if (Error) *Error = "cover file cut short: " + Name; Nx = Nz = 0; return false; }
			const uint32_t Lb = U32(&B[12 + La]);
			if (16 + size_t(La) + Lb > B.size() || !Unrun(&B[12], La, N, A) || !Unrun(&B[16 + La], Lb, N, D))
			{
				if (Error) *Error = "cover file's runs don't add up: " + Name;
				Nx = Nz = 0;
				return false;
			}
			for (int R = 0; R < Rows; ++R)
				for (int C = 0; C < Cols; ++C)
				{
					const int Gi = I * ChunkCells + C, Gj = J * ChunkCells + R;
					if (Gi >= Nx || Gj >= Nz) continue;
					const size_t S = size_t(R) * Cols + C;
					Com[size_t(Gj) * Nx + Gi] = A[S] < Communities.size() ? A[S] : 0;
					Dens[size_t(Gj) * Nx + Gi] = D[S];
				}
		}
	return true;
}

size_t FGroundCover::Index(int I, int J) const
{
	I = std::clamp(I, 0, Nx - 1);
	J = std::clamp(J, 0, Nz - 1);
	return size_t(J) * size_t(Nx) + size_t(I);
}

int FGroundCover::CommunityAt(double X, double Z) const
{
	if (!IsLoaded()) return 0;
	const double Fi = (X - X0) / Cell, Fj = (Z - Z0) / Cell;
	if (Fi < -0.5 || Fj < -0.5 || Fi > Nx - 0.5 || Fj > Nz - 0.5) return 0;
	return Com[Index(int(std::lround(Fi)), int(std::lround(Fj)))];
}

double FGroundCover::DensityAt(double X, double Z) const
{
	if (!IsLoaded()) return 0.0;
	const double Fi = (X - X0) / Cell, Fj = (Z - Z0) / Cell;
	if (Fi < -0.5 || Fj < -0.5 || Fi > Nx - 0.5 || Fj > Nz - 0.5) return 0.0;
	return Dens[Index(int(std::lround(Fi)), int(std::lround(Fj)))] / 255.0;
}

void FGroundCover::Scatter(int Li, double SqX0, double SqZ0, double Size, const FHeightFn& Height, double Density,
                           std::vector<FPlant>& Out) const
{
	if (!IsLoaded() || Li < 0 || Li >= int(Layers.size()) || Density <= 0.0) return;
	const FCoverLayer& L = Layers[Li];
	const double Sx = L.Spacing, Sz = L.Spacing * 0.8660254037844386;
	// The lattice over the whole field: row r at z = Z0 + r Sz, its points at x = X0 + (c + (r odd) / 2) Sx.
	const long long R0 = (long long)std::ceil((SqZ0 - Z0) / Sz), R1 = (long long)std::ceil((SqZ0 + Size - Z0) / Sz);
	const uint32_t Salt = uint32_t(Li) * 7919u + 17u;
	for (long long R = R0; R < R1; ++R)
	{
		const double Zr = Z0 + R * Sz;
		const double Off = (R & 1) ? 0.5 * Sx : 0.0;
		const long long C0 = (long long)std::ceil((SqX0 - X0 - Off) / Sx), C1 = (long long)std::ceil((SqX0 + Size - X0 - Off) / Sx);
		for (long long C = C0; C < C1; ++C)
		{
			const uint32_t Hr = uint32_t(R), Hc = uint32_t(C);
			const double X = X0 + Off + C * Sx + (Hash01(Hr, Hc, Salt) - 0.5) * 0.7 * Sx;
			const double Z = Zr + (Hash01(Hr, Hc, Salt + 1) - 0.5) * 0.7 * Sz;
			const int Ci = CommunityAt(X, Z);
			if (Ci <= 0) continue;
			const FCoverCommunity& M = Communities[Ci];
			const double Keep = M.Share[Li] * DensityAt(X, Z) * Density;
			if (Keep <= 0.0 || Hash01(Hr, Hc, Salt + 2) >= Keep) continue;
			const double U = Hash01(Hr, Hc, Salt + 3);
			uint16_t Si = M.Pick[Li].back().first;
			for (const auto& P : M.Pick[Li])
				if (U < P.second) { Si = P.first; break; }
			const FCoverSpecies& S = Species[Si];
			FPlant P;
			P.Species = Si;
			P.Layer = uint16_t(Li);
			P.X = float(X);
			P.Z = float(Z);
			P.Yaw = float(Hash01(Hr, Hc, Salt + 4) * 360.0);
			P.Scale = float(S.ScaleLo + (S.ScaleHi - S.ScaleLo) * Hash01(Hr, Hc, Salt + 5));
			P.Band = float(Hash01(Hr, Hc, Salt + 6));
			if (Height) Settle(P, Height);
			Out.push_back(P);
		}
	}
}

void FGroundCover::Settle(FPlant& P, const FHeightFn& Height) const
{
	const FCoverSpecies& S = Species[P.Species];
	const double X = P.X, Z = P.Z;
	const double H = Height(X, Z);
	// The slope, from the ground half a metre either side.
	const double Dx = Height(X + 0.5, Z) - Height(X - 0.5, Z), Dz = Height(X, Z + 0.5) - Height(X, Z - 0.5);
	if (S.bAlign)
	{
		const double Inv = 1.0 / std::sqrt(Dx * Dx + 1.0 + Dz * Dz);
		P.Nx = float(-Dx * Inv);
		P.Nz = float(-Dz * Inv);
		P.Y = float(H - S.Sink);
	}
	else
	{
		// Upright: sunk a little more on a slope so the downhill side of its foot doesn't float.
		P.Nx = P.Nz = 0.0f;
		P.Y = float(H - S.Sink - std::min(std::sqrt(Dx * Dx + Dz * Dz), 1.0) * 0.08 * P.Scale);
	}
}

void FGroundCover::ScatterAll(double SqX0, double SqZ0, double Size, const FHeightFn& Height, double Density, std::vector<FPlant>& Out) const
{
	for (int Li = 0; Li < int(Layers.size()); ++Li) Scatter(Li, SqX0, SqZ0, Size, Height, Density, Out);
}
} // namespace DeadIronSim
