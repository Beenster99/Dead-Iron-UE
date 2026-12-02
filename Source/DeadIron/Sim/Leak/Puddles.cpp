#include "Leak/Puddles.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronLeak
{
namespace PuddleDetail
{
constexpr double Pi = 3.14159265358979323846;
const char* const Names[FluidCount] = {"oil", "coolant", "fuel", "water"};

void ReadRgb(const DeadIronSim::Json& J, const char* Key, Rgb& Out)
{
	if (const DeadIronSim::Json* A = J.Get(Key))
		if (A->IsArray() && A->Size() >= 3) Out = {A->At(0), A->At(1), A->At(2)};
}

double Area(const LeakSpec& S, const Puddle& P)
{
	const double R = RadiusOf(S, P.Fluid, P.Litres);
	return Pi * R * R;
}
} // namespace PuddleDetail

const char* FluidName(EFluid F) { return PuddleDetail::Names[int(F) % FluidCount]; }

bool FluidFromName(const std::string& Name, EFluid& Out)
{
	for (int I = 0; I < FluidCount; ++I)
		if (Name == PuddleDetail::Names[I])
		{
			Out = EFluid(I);
			return true;
		}
	return false;
}

LeakSpec::LeakSpec()
{
	// Engine oil: near black, glossy, lies thick and stays (a stain on a floor for days); a little film on top.
	Fluids[int(EFluid::Oil)] = {{0.012, 0.010, 0.008}, 1.0, 0.06, 2.5, 0.003, 0.0004, 0.30, 0.3};
	// Coolant: water with green antifreeze, see-through, spreads thin and dries in the hour.
	Fluids[int(EFluid::Coolant)] = {{0.14, 0.55, 0.12}, 0.50, 0.03, 3.0, 0.002, 0.0025, 0.45, 0.0};
	// Diesel on a floor: a dark wet stain with a rainbow film over it; dries slowly.
	Fluids[int(EFluid::Fuel)] = {{0.045, 0.036, 0.020}, 0.62, 0.025, 2.0, 0.0015, 0.0012, 0.60, 1.0};
	// Plain water: barely there but for the wet shine.
	Fluids[int(EFluid::Water)] = {{0.30, 0.32, 0.34}, 0.30, 0.02, 3.0, 0.002, 0.003, 0.75, 0.0};
}

bool LeakSpec::FromJson(const DeadIronSim::Json& J)
{
	using namespace PuddleDetail;
	if (!J.IsObject()) return false;
	if (const DeadIronSim::Json* Fs = J.Get("fluids"))
		for (int I = 0; I < FluidCount; ++I)
			if (const DeadIronSim::Json* F = Fs->Get(Names[I]))
			{
				FluidLook& L = Fluids[I];
				ReadRgb(*F, "colour", L.Colour);
				L.Opacity = F->Num("opacity", L.Opacity);
				L.Roughness = F->Num("roughness", L.Roughness);
				L.DropMl = F->Num("dropMl", L.DropMl);
				L.Depth = F->Num("depth", L.Depth);
				L.Soak = F->Num("soak", L.Soak);
				L.Lift = F->Num("liftCm", L.Lift);
				L.Sheen = F->Num("sheen", L.Sheen);
			}
	if (const DeadIronSim::Json* D = J.Get("drops"))
	{
		MaxDrops = D->Num("max", MaxDrops);
		MaxDropScale = D->Num("maxScale", MaxDropScale);
		Gravity = D->Num("gravity", Gravity);
	}
	if (const DeadIronSim::Json* P = J.Get("puddles"))
	{
		Join = P->Num("join", Join);
		MergeMin = P->Num("mergeMin", MergeMin);
		MergeRise = P->Num("mergeRise", MergeRise);
		MaxRadius = P->Num("maxRadius", MaxRadius);
		MinLitres = P->Num("minLitres", MinLitres);
		MaxPuddles = int(P->Num("most", MaxPuddles));
		SoftSoak = P->Num("softSoak", SoftSoak);
	}
	BowlLitres = J.Num("bowlLitres", BowlLitres);
	for (const FluidLook& L : Fluids)
		if (!(L.DropMl > 0 && L.Depth > 0 && L.Soak >= 0 && L.Opacity > 0 && L.Opacity <= 1 && L.Sheen >= 0 && L.Sheen <= 1)) return false;
	return MaxDrops > 0 && MaxPuddles > 0 && MaxRadius > 0 && Gravity > 0;
}

bool LeakSpec::LoadFile(const std::string& Path, LeakSpec& Out, std::string* Error)
{
	DeadIronSim::Json J;
	if (!DeadIronSim::Json::ParseFile(Path, J, Error)) return false;
	LeakSpec S;
	if (!S.FromJson(J))
	{
		if (Error) *Error = "numbers out of range";
		return false;
	}
	Out = S;
	return true;
}

double RadiusOf(const LeakSpec& S, EFluid F, double Litres)
{
	if (Litres <= 0) return 0;
	const double R = std::sqrt((Litres / 1000.0) / (PuddleDetail::Pi * S.Of(F).Depth));
	return std::min(R, S.MaxRadius);
}

int PuddleField::Spill(EFluid F, double X, double Y, double Z, double Nx, double Ny, double Nz, double Litres, bool Soft)
{
	if (!(Litres > 0) || !std::isfinite(X) || !std::isfinite(Y) || !std::isfinite(Z)) return -1;
	// The nearest of the same fluid close enough to run into.
	int Best = -1;
	double BestD = 1e30;
	for (size_t I = 0; I < P.size(); ++I)
	{
		const Puddle& Q = P[I];
		if (Q.Fluid != F || std::fabs(Q.Z - Z) > S->MergeRise) continue;
		const double D = std::hypot(Q.X - X, Q.Y - Y);
		const double Reach = std::max(S->MergeMin, RadiusOf(*S, F, Q.Litres) * S->Join);
		if (D <= Reach && D < BestD)
		{
			BestD = D;
			Best = int(I);
		}
	}
	++V;
	if (Best >= 0)
	{
		Puddle& Q = P[size_t(Best)];
		// (It creeps a little toward where the new comes down.)
		const double W = Litres / (Q.Litres + Litres);
		Q.X += (X - Q.X) * W;
		Q.Y += (Y - Q.Y) * W;
		Q.Z += (Z - Q.Z) * W;
		Q.Litres += Litres;
		Q.Soft = Q.Soft && Soft;
		return Best;
	}
	if (int(P.size()) >= S->MaxPuddles && !P.empty())
	{
		size_t Small = 0;
		for (size_t I = 1; I < P.size(); ++I)
			if (P[I].Litres < P[Small].Litres) Small = I;
		P.erase(P.begin() + std::ptrdiff_t(Small));
	}
	Puddle N;
	N.X = X;
	N.Y = Y;
	N.Z = Z;
	const double Len = std::sqrt(Nx * Nx + Ny * Ny + Nz * Nz);
	if (Len > 1e-6 && Nz / Len > 0.2)
	{
		N.Nx = Nx / Len;
		N.Ny = Ny / Len;
		N.Nz = Nz / Len;
	}
	N.Fluid = F;
	N.Litres = Litres;
	N.Soft = Soft;
	NextSeed = NextSeed * 1664525u + 1013904223u;
	N.Seed = NextSeed | 1u;
	P.push_back(N);
	return int(P.size()) - 1;
}

void PuddleField::Step(double Dt, double DryScale)
{
	if (!(Dt > 0) || P.empty()) return;
	const double Scale = std::max(0.0, DryScale);
	bool Changed = false;
	for (Puddle& Q : P)
	{
		const FluidLook& L = S->Of(Q.Fluid);
		const double Gone = L.Soak * (Q.Soft ? S->SoftSoak : 1.0) * PuddleDetail::Area(*S, Q) * Dt * Scale;
		if (Gone > 0)
		{
			Q.Litres -= Gone;
			Changed = true;
		}
	}
	const size_t Before = P.size();
	P.erase(std::remove_if(P.begin(), P.end(), [this](const Puddle& Q) { return Q.Litres < S->MinLitres; }), P.end());
	if (Changed || P.size() != Before) ++V;
}

double PuddleField::Total(EFluid F) const
{
	double T = 0;
	for (const Puddle& Q : P)
		if (Q.Fluid == F) T += Q.Litres;
	return T;
}

void PuddleField::Restore(const std::vector<Puddle>& From)
{
	P.clear();
	for (const Puddle& Q : From)
		if (Q.Litres >= S->MinLitres && std::isfinite(Q.X) && std::isfinite(Q.Y) && std::isfinite(Q.Z) && int(P.size()) < S->MaxPuddles) P.push_back(Q);
	++V;
}
} // namespace DeadIronLeak
