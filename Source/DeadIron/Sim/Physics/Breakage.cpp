#include "Physics/Breakage.h"

#include <algorithm>
#include <cctype>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronPhysics
{
const char* BreakName(EBreak B)
{
	switch (B)
	{
	case EBreak::Dent: return "dent";
	case EBreak::Crack: return "crack";
	case EBreak::Shatter: return "shatter";
	case EBreak::Split: return "split";
	default: return "none";
	}
}

namespace
{
std::vector<std::string> Strings(const DeadIronSim::Json* A)
{
	std::vector<std::string> Out;
	if (A && A->IsArray())
		for (const DeadIronSim::Json& E : A->A)
			if (!E.S.empty()) Out.push_back(E.S);
	return Out;
}

bool Has(const std::vector<std::string>& L, const std::string& S)
{
	return !S.empty() && std::find(L.begin(), L.end(), S) != L.end();
}

bool Fail(std::string* Why, const std::string& S)
{
	if (Why) *Why = S;
	return false;
}
} // namespace

std::string PlaceBase(const std::string& Place)
{
	size_t N = Place.size();
	while (N > 0 && std::isdigit(static_cast<unsigned char>(Place[N - 1]))) --N;
	return Place.substr(0, N);
}

const BreakClass* BreakTable::ClassOf(const std::string& Kit, const std::string& Part, const std::string& Mat) const
{
	const std::string Base = PlaceBase(Part);
	// (A side's part, "lampL", is the same thing as "lamp".)
	const std::string Sideless = Base.size() > 1 && (Base.back() == 'L' || Base.back() == 'R') ? Base.substr(0, Base.size() - 1) : Base;
	for (const BreakClass& C : Classes)
	{
		if (!Kit.empty() && Has(C.Kit, Kit)) return &C;
		if (Kit.empty() && !Base.empty() && (Has(C.Parts, Base) || Has(C.Parts, Sideless))) return &C;
		// (A kit thing named in no class goes by its material too, as a part does.)
		if (Has(C.Mats, Mat)) return &C;
	}
	return nullptr;
}

bool ReadBreakage(const DeadIronSim::Json& J, BreakTable& Out, std::string* Why)
{
	BreakTable T;
	T.IgnoreBelow = J.Num("ignoreBelow", T.IgnoreBelow);
	T.Grace = J.Num("grace", T.Grace);
	T.Gap = J.Num("gap", T.Gap);
	T.DentPerV2 = J.Num("dentPerV2", T.DentPerV2);
	T.DentMost = J.Num("dentMost", T.DentMost);
	if (const DeadIronSim::Json* R = J.Get("dentRadius"); R && R->IsArray() && R->A.size() == 2)
	{
		T.DentRadiusLo = R->A[0].N;
		T.DentRadiusHi = R->A[1].N;
	}
	if (T.IgnoreBelow <= 0 || T.Grace < 0 || T.Gap < 0) return Fail(Why, "breakage.json: ignoreBelow above 0, grace and gap 0 or more");
	if (T.DentPerV2 <= 0 || T.DentMost <= 0 || T.DentMost > 0.2) return Fail(Why, "breakage.json: dentPerV2 above 0, dentMost 0..0.2 m");
	if (T.DentRadiusLo <= 0 || T.DentRadiusHi < T.DentRadiusLo) return Fail(Why, "breakage.json: dentRadius [lo, hi], 0 < lo <= hi");
	const DeadIronSim::Json* Cs = J.Get("classes");
	if (!Cs || !Cs->IsArray() || Cs->A.empty()) return Fail(Why, "breakage.json: no classes");
	for (const DeadIronSim::Json& R : Cs->A)
	{
		BreakClass C;
		C.Id = R.Str("id");
		if (C.Id.empty()) return Fail(Why, "breakage.json: a class with no id");
		if (const DeadIronSim::Json* M = R.Get("match"))
		{
			C.Mats = Strings(M->Get("mat"));
			C.Parts = Strings(M->Get("parts"));
			C.Kit = Strings(M->Get("kit"));
		}
		if (C.Mats.empty() && C.Parts.empty() && C.Kit.empty()) return Fail(Why, "breakage.json: " + C.Id + " matches nothing");
		C.Dent = R.Num("dent", -1);
		C.Crack = R.Num("crack", -1);
		C.Shatter = R.Num("shatter", -1);
		C.Split = R.Num("split", -1);
		C.CrackWear = R.Num("crackWear", 0);
		C.ChargeLost = R.Num("chargeLost", 0);
		C.LeakPerSec = R.Num("leakPerSec", 0);
		if (const DeadIronSim::Json* F = R.Get("crackFault"); F && F->IsObject())
			for (const auto& KV : F->O) C.CrackFault[KV.first] = KV.second.S;
		for (double V : {C.Dent, C.Crack, C.Shatter, C.Split})
			if (V >= 0 && V < T.IgnoreBelow) return Fail(Why, "breakage.json: " + C.Id + ": a threshold under ignoreBelow");
		if (C.Dent >= 0 && C.Crack >= 0 && C.Crack < C.Dent) return Fail(Why, "breakage.json: " + C.Id + ": cracks before it dents");
		if (C.CrackWear < 0 || C.CrackWear > 1 || C.ChargeLost < 0 || C.ChargeLost > 1 || C.LeakPerSec < 0)
			return Fail(Why, "breakage.json: " + C.Id + ": crackWear and chargeLost 0..1, leakPerSec 0 or more");
		if (C.Split >= 0 && C.LeakPerSec <= 0) return Fail(Why, "breakage.json: " + C.Id + ": splits but never leaks");
		T.Classes.push_back(C);
	}
	Out = T;
	return true;
}

BreakResult Judge(const BreakTable& T, const BreakClass* C, double DeltaV, const std::string& Part)
{
	BreakResult R;
	if (!C || !(DeltaV >= T.IgnoreBelow)) return R;
	if (C->Shatter >= 0 && DeltaV >= C->Shatter)
	{
		R.What = EBreak::Shatter;
		return R;
	}
	if (C->Split >= 0 && DeltaV >= C->Split)
	{
		R.What = EBreak::Split;
		R.LeakPerSec = C->LeakPerSec;
		return R;
	}
	if (C->Crack >= 0 && DeltaV >= C->Crack)
	{
		R.What = EBreak::Crack;
		R.Wear = C->CrackWear;
		R.ChargeLost = C->ChargeLost;
		const auto F = C->CrackFault.find(PlaceBase(Part));
		if (F != C->CrackFault.end()) R.Fault = F->second;
		// (A cast casing knocked that hard is dented as well: the crack is where it hit.)
	}
	if (C->Dent >= 0 && DeltaV >= C->Dent)
	{
		const double Depth = std::min(T.DentMost, T.DentPerV2 * (DeltaV * DeltaV - C->Dent * C->Dent));
		if (Depth > 0.002)
		{
			if (R.What == EBreak::None) R.What = EBreak::Dent;
			R.Depth = Depth;
			R.Radius = T.DentRadiusLo + (T.DentRadiusHi - T.DentRadiusLo) * (Depth / T.DentMost);
		}
	}
	return R;
}

double DropSpeed(double H) { return H > 0 ? std::sqrt(2.0 * 9.81 * H) : 0.0; }
double DropFor(double V) { return V * V / (2.0 * 9.81); }
} // namespace DeadIronPhysics
