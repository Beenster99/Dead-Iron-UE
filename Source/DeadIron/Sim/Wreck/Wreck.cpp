#include "Wreck/Wreck.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"
#include "Workshop/Finish.h"
#include "Workshop/PartsRegister.h"

namespace DeadIronWreck
{
namespace
{
const char* const kNames[] = {"", "barn", "trees", "buried", "sections", "fire", "flood"};
const char* const kWords[] = {"", "in an old shed", "in the trees", "half buried", "in pieces", "burnt out", "flooded"};
constexpr double Pi = 3.14159265358979323846;

// Park and Miller's small stream (as the director's), from a seed.
struct Stream
{
	uint32_t S;
	explicit Stream(uint32_t Seed) : S(Seed % 2147483646u + 1u) {}
	double Next()
	{
		S = uint32_t((uint64_t(S) * 48271u) % 2147483647u);
		return double(S - 1) / 2147483646.0;
	}
	int Pick(int N) { return N <= 0 ? 0 : int(Next() * N) % N; }
};

uint32_t Hash(const std::string& S, uint32_t Seed)
{
	uint32_t H = 2166136261u ^ Seed;
	for (const char C : S)
	{
		H ^= uint8_t(C);
		H *= 16777619u;
	}
	return H;
}

bool AnyOf(const std::vector<std::string>& Patterns, const std::string& Id)
{
	for (const std::string& P : Patterns)
		if (Matches(P, Id)) return true;
	return false;
}
} // namespace

const char* LieName(Lie L) { return int(L) < int(Lie::Count) ? kNames[int(L)] : ""; }
const char* LieWords(Lie L) { return int(L) < int(Lie::Count) ? kWords[int(L)] : ""; }

bool LieByName(const std::string& Name, Lie& Out)
{
	for (int I = 1; I < int(Lie::Count); ++I)
		if (Name == kNames[I])
		{
			Out = Lie(I);
			return true;
		}
	Out = Lie::None;
	return false;
}

bool Matches(const std::string& Pattern, const std::string& Id)
{
	if (!Pattern.empty() && Pattern.back() == '*') return Id.compare(0, Pattern.size() - 1, Pattern, 0, Pattern.size() - 1) == 0;
	return Pattern == Id;
}

Tuning::Tuning()
{
	Lies[int(Lie::Barn)].FoundWithin = 9;
	Lies[int(Lie::Trees)].FoundWithin = 20;
	Lies[int(Lie::Buried)].FoundWithin = 30;
	Lies[int(Lie::Buried)].Sink = 0.45;
	LieTuning& S = Lies[int(Lie::Sections)];
	S.Apart[0] = 2;
	S.Apart[1] = 4;
	S.Missing[0] = 1;
	S.Missing[1] = 3;
}

void Tuning::Read(const DeadIronSim::Json& J)
{
	Age = J.Num("age", Age);
	if (const DeadIronSim::Json* L = J.Get("lies"))
		for (int I = 1; I < int(Lie::Count); ++I)
			if (const DeadIronSim::Json* Q = L->Get(kNames[I]))
			{
				LieTuning& T = Lies[I];
				T.FoundWithin = Q->Num("foundWithin", T.FoundWithin);
				T.Sink = Q->Num("sink", T.Sink);
				if (const DeadIronSim::Json* A = Q->Get("apart"); A && A->Size() >= 2)
				{
					T.Apart[0] = int(A->At(0));
					T.Apart[1] = int(A->At(1));
				}
				if (const DeadIronSim::Json* M = Q->Get("missing"); M && M->Size() >= 2)
				{
					T.Missing[0] = int(M->At(0));
					T.Missing[1] = int(M->At(1));
				}
				if (const DeadIronSim::Json* Sc = Q->Get("scatter"); Sc && Sc->Size() >= 2)
				{
					T.ScatterNear = Sc->At(0);
					T.ScatterFar = Sc->At(1);
				}
			}
	auto Strings = [&J](const char* K, std::vector<std::string>& Out) {
		if (const DeadIronSim::Json* L = J.Get(K))
		{
			Out.clear();
			for (const DeadIronSim::Json& V : L->A) Out.push_back(V.S);
		}
	};
	Strings("sectionParts", SectionParts);
	Strings("burnParts", BurnParts);
	if (const DeadIronSim::Json* F = J.Get("fallenTree"))
	{
		if (const DeadIronSim::Json* C = F->Get("chance"))
			for (int I = 1; I < int(Lie::Count); ++I) Log.Chance[I] = C->Num(kNames[I], Log.Chance[I]);
		Log.Asset = F->Str("asset", Log.Asset);
		Log.Length = F->Num("length", Log.Length);
		Log.Trunk = F->Num("trunk", Log.Trunk);
		Log.Root = F->Num("root", Log.Root);
		Log.Hook = F->Num("hook", Log.Hook);
		Log.HookHeight = F->Num("hookHeight", Log.HookHeight);
		Log.Rest = F->Num("rest", Log.Rest);
		Log.WreckR = F->Num("wreckR", Log.WreckR);
		Log.Drag = F->Num("drag", Log.Drag);
		Log.Give = F->Num("give", Log.Give);
		Log.MaxSpeed = F->Num("maxSpeed", Log.MaxSpeed);
		Log.Skew = F->Num("skew", Log.Skew);
	}
	if (const DeadIronSim::Json* B = J.Get("barn"))
	{
		Barn.Asset = B->Str("asset", Barn.Asset);
		Barn.TruckX = B->Num("truckX", Barn.TruckX);
		Barn.TruckZ = B->Num("truckZ", Barn.TruckZ);
		Barn.Sink = B->Num("sink", Barn.Sink);
		Barn.PostR = B->Num("postR", Barn.PostR);
		Barn.Step = B->Num("step", Barn.Step);
		if (const DeadIronSim::Json* W = B->Get("walls"))
		{
			Barn.Walls.clear();
			for (const DeadIronSim::Json& V : W->A)
				if (V.Size() >= 4) Barn.Walls.push_back({V.At(0), V.At(1), V.At(2), V.At(3)});
		}
	}
}

bool Tuning::LoadFile(const std::string& Path, std::string* Error)
{
	DeadIronSim::Json J;
	if (!DeadIronSim::Json::ParseFile(Path, J, Error)) return false;
	Read(J);
	return true;
}

Barn BarnFor(double TruckX, double TruckZ, double OutX, double OutZ, const BarnTuning& T)
{
	Barn B;
	const double L = std::sqrt(OutX * OutX + OutZ * OutZ);
	if (L < 1e-9)
	{
		OutX = 0;
		OutZ = -1;
	}
	else
	{
		OutX /= L;
		OutZ /= L;
	}
	// Local (x, z) to the world: turned by Yaw, so that local +z lies along Out.
	const double Psi = std::atan2(-OutX, OutZ);
	const double C = std::cos(Psi), S = std::sin(Psi);
	auto World = [&](double X, double Z, double& Wx, double& Wz) {
		Wx = X * C - Z * S;
		Wz = X * S + Z * C;
	};
	double Ox = 0, Oz = 0;
	World(T.TruckX, T.TruckZ, Ox, Oz);
	B.X = TruckX - Ox;
	B.Z = TruckZ - Oz;
	B.Yaw = Psi * 180.0 / Pi;
	B.TruckYaw = std::atan2(OutZ, OutX) * 180.0 / Pi;
	for (const BarnTuning::Wall& W : T.Walls)
	{
		const double Len = std::hypot(W.X1 - W.X0, W.Z1 - W.Z0);
		const int N = std::max(1, int(std::ceil(Len / std::max(0.1, T.Step))));
		for (int I = 0; I <= N; ++I)
		{
			const double F = double(I) / N;
			double Wx = 0, Wz = 0;
			World(W.X0 + (W.X1 - W.X0) * F, W.Z0 + (W.Z1 - W.Z0) * F, Wx, Wz);
			B.Walls.push_back({B.X + Wx, B.Z + Wz, T.PostR});
		}
	}
	return B;
}

bool ClearOfWalls(const Barn& B, double X, double Z, double R)
{
	for (const Circle& C : B.Walls)
		if (std::hypot(C.X - X, C.Z - Z) < C.R + R) return false;
	return true;
}

std::vector<Piece> Sections(const DeadIronWorkshop::Register& R, const std::vector<std::string>& Gone, uint32_t Seed, const LieTuning& L, const Tuning& T, double AtX, double AtZ)
{
	auto IsGone = [&Gone](const std::string& Id) { return std::find(Gone.begin(), Gone.end(), Id) != Gone.end(); };
	std::vector<std::string> Can;
	for (const DeadIronWorkshop::Place& P : R.Places)
	{
		if (IsGone(P.Id) || !P.Upgrade.empty() || P.bAddon || P.bLeftOff || P.Wheel >= 0 || !AnyOf(T.SectionParts, P.Id)) continue;
		// (Not one another part still on it hangs on: that would be left in the air.)
		bool bHeld = false;
		for (const DeadIronWorkshop::Place& Q : R.Places)
			if (!IsGone(Q.Id) && std::find(Q.On.begin(), Q.On.end(), P.Id) != Q.On.end()) bHeld = true;
		if (!bHeld) Can.push_back(P.Id);
	}
	Stream S(Seed ^ 0x5eC7u);
	const int Apart = L.Apart[0] + S.Pick(std::max(1, L.Apart[1] - L.Apart[0] + 1));
	const int Missing = L.Missing[0] + S.Pick(std::max(1, L.Missing[1] - L.Missing[0] + 1));
	std::vector<Piece> Out;
	for (int I = 0; I < Apart + Missing && !Can.empty(); ++I)
	{
		const size_t K = size_t(S.Pick(int(Can.size())));
		Piece P;
		P.Id = Can[K];
		Can.erase(Can.begin() + long(K));
		P.bLying = I < Apart;
		if (P.bLying)
		{
			const double A = S.Next() * 2 * Pi;
			const double D = L.ScatterNear + S.Next() * std::max(0.0, L.ScatterFar - L.ScatterNear);
			P.X = AtX + std::sin(A) * D;
			P.Z = AtZ - std::cos(A) * D;
			P.Yaw = S.Next() * 360.0;
		}
		Out.push_back(P);
	}
	return Out;
}

std::vector<std::string> BurntAway(const DeadIronWorkshop::Register& R, const std::vector<std::string>& Gone, const Tuning& T)
{
	std::vector<std::string> Out;
	for (const DeadIronWorkshop::Place& P : R.Places)
	{
		if (std::find(Gone.begin(), Gone.end(), P.Id) != Gone.end() || !P.Upgrade.empty() || P.bAddon || P.bLeftOff || P.Wheel >= 0) continue;
		bool bSoft = !P.Surfaces.empty();
		for (const DeadIronWorkshop::Surface& Sf : P.Surfaces)
			if (Sf.Tag != "glass" && Sf.Tag != "rubber" && Sf.Tag != "canvas" && Sf.Tag != "wood" && Sf.Tag != "lamp_lens") bSoft = false;
		if (bSoft || AnyOf(T.BurnParts, P.Id))
		{
			// (Nothing still on it hangs on it.)
			bool bHeld = false;
			for (const DeadIronWorkshop::Place& Q : R.Places)
				if (std::find(Gone.begin(), Gone.end(), Q.Id) == Gone.end() && std::find(Q.On.begin(), Q.On.end(), P.Id) != Q.On.end() && !AnyOf(T.BurnParts, Q.Id)) bHeld = true;
			if (!bHeld) Out.push_back(P.Id);
		}
	}
	return Out;
}

void Burn(DeadIronWorkshop::PartFinish& F, double U, bool bHoley)
{
	F.Rust = std::max(F.Rust, 0.85 + 0.15 * U);
	F.Grime = std::max(F.Grime, 0.9);
	F.Colour = -1;
	F.Finish.clear();
	F.PaintQ = 0;
	F.Primer = 0;
	F.bPrimerTop = false;
	F.Coat.clear();
	F.CoatQ = 0;
	if (bHoley) F.Holes = std::min(1.0, F.Holes + 0.15 + 0.2 * U);
}

void Silt(DeadIronWorkshop::PartFinish& F, double U, bool bLow)
{
	F.Grime = std::max(F.Grime, 0.85 + 0.15 * U);
	if (bLow) F.Rust = std::min(1.0, F.Rust + 0.15 + 0.15 * U);
}

void Bury(DeadIronWorkshop::PartFinish& F, double U, bool bLow)
{
	if (!bLow) return;
	F.Grime = std::max(F.Grime, 0.8);
	F.Rust = std::min(1.0, F.Rust + 0.2 + 0.2 * U);
}

bool Low(const std::string& Id)
{
	static const char* const kLow[] = {"wheel*", "axle*", "spring*", "shaft*", "bumper", "sill*", "sump", "sumpPlug", "rearWing*", "tailgate", "step*", "track*", "frame", "bedSide*"};
	for (const char* P : kLow)
		if (Matches(P, Id)) return true;
	return false;
}

double PartLuck(uint32_t Seed, const std::string& Id) { return double(Hash(Id, Seed) % 10007u) / 10006.0; }

// ---- a fallen tree ----

double Log::HookX() const { return X + Hook * std::cos(Yaw); }
double Log::HookZ() const { return Z + Hook * std::sin(Yaw); }
double Log::TopX(double L) const { return X + L * std::cos(Yaw); }
double Log::TopZ(double L) const { return Z + L * std::sin(Yaw); }

bool HasLog(Lie L, uint32_t Seed, const LogTuning& T)
{
	if (int(L) <= 0 || int(L) >= int(Lie::Count)) return false;
	return PartLuck(Seed, "fallenTree") < T.Chance[int(L)];
}

Log LogOver(double X, double Z, double Heading, uint32_t Seed, const LogTuning& T)
{
	Stream R(Hash("fallenTreeLie", Seed));
	// Across her, from one side or the other, a little skewed; its root Root from her middle.
	const double Side = R.Next() < 0.5 ? 1.0 : -1.0;
	const double Skew = (R.Next() * 2 - 1) * T.Skew * Pi / 180.0;
	const double Yaw = Heading + Side * Pi / 2 + Skew;
	Log G;
	G.Yaw = Yaw;
	G.Hook = T.Hook;
	G.X = X - T.Root * std::cos(Yaw);
	G.Z = Z - T.Root * std::sin(Yaw);
	// (Along the trunk her middle is Root from the root, so the trunk crosses her whatever the skew.)
	return G;
}

double LogGap(const Log& G, double X, double Z, const LogTuning& T)
{
	const double L = G.Cut >= 0 ? std::min(G.Cut, T.Trunk) : T.Trunk;
	const double Dx = std::cos(G.Yaw), Dz = std::sin(G.Yaw);
	const double Along = std::clamp((X - G.X) * Dx + (Z - G.Z) * Dz, 0.0, std::max(0.0, L));
	return std::hypot(X - (G.X + Along * Dx), Z - (G.Z + Along * Dz));
}

bool Across(const Log& G, double X, double Z, const LogTuning& T) { return LogGap(G, X, Z, T) < T.WreckR; }

double Drag(Log& G, double FromX, double FromZ, double Tension, double Dt, const LogTuning& T)
{
	if (Tension <= T.Drag || Dt <= 0) return 0;
	const double Hx = G.HookX(), Hz = G.HookZ();
	const double Dx = FromX - Hx, Dz = FromZ - Hz;
	const double D = std::hypot(Dx, Dz);
	if (D < 0.05) return 0;
	const double Step = std::min({(Tension - T.Drag) * T.Give, T.MaxSpeed * Dt, D - 0.05});
	if (Step <= 0) return 0;
	const double Nx = Hx + Dx / D * Step, Nz = Hz + Dz / D * Step;
	// Its top trails behind the hook: the trunk turns toward where its top was.
	const double TopX = G.TopX(T.Length), TopZ = G.TopZ(T.Length);
	const double Ty = std::atan2(TopZ - Nz, TopX - Nx);
	G.Yaw = Ty;
	G.X = Nx - G.Hook * std::cos(Ty);
	G.Z = Nz - G.Hook * std::sin(Ty);
	return Step;
}

double LogPitch(const Log& G, double WreckX, double WreckZ, const LogTuning& T)
{
	if (!Across(G, WreckX, WreckZ, T)) return 0;
	const double Along = (WreckX - G.X) * std::cos(G.Yaw) + (WreckZ - G.Z) * std::sin(G.Yaw);
	return std::atan2(T.Rest, std::max(1.0, Along));
}
} // namespace DeadIronWreck
