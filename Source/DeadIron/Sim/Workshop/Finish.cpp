#include "Workshop/Finish.h"

#include "Condition/Condition.h"
#include "Condition/Filler.h"

#include <algorithm>
#include <cmath>

namespace DeadIronWorkshop
{
namespace FinishDetail
{
double Clamp01(double V) { return std::min(1.0, std::max(0.0, V)); }
const char* const kFinishes[] = {"gloss", "matte", "metallic", "chrome", "patina"};
const char* const kCoats[] = {"clear", "satin_clear", "enamel_black", "enamel_silver"};
const char* const kNames[] = {"Red", "Blue", "Orange", "Green", "Purple", "White", "Black", "Teal", "Silver", "Gold", "Yellow", "Pink",
	"Burgundy", "Brown", "Cream", "Olive"};
const Rgb kColours[] = {{0.78, 0.09, 0.08}, {0.1, 0.35, 0.8}, {0.95, 0.6, 0.05}, {0.1, 0.6, 0.3}, {0.55, 0.15, 0.7}, {0.9, 0.9, 0.9},
	{0.06, 0.06, 0.06}, {0.0, 0.6, 0.7}, {0.72, 0.73, 0.75}, {0.8, 0.62, 0.2}, {0.95, 0.85, 0.1}, {0.95, 0.4, 0.6}, {0.42, 0.06, 0.1},
	{0.45, 0.28, 0.14}, {0.9, 0.85, 0.7}, {0.31, 0.33, 0.2}};   // (Olive: army olive drab, FS 34087 near enough; was a yellow-green)

std::string Lower(std::string S)
{
	for (char& C : S) C = char(std::tolower((unsigned char)C));
	return S;
}

// RGB <-> HSV as Unreal's FLinearColor::LinearRGBToHSV does it (Torque Shed darkens patina so).
void ToHsv(const Rgb& C, double& H, double& S, double& V)
{
	const double Mx = std::max({C.R, C.G, C.B}), Mn = std::min({C.R, C.G, C.B}), D = Mx - Mn;
	V = Mx;
	S = Mx > 0 ? D / Mx : 0;
	if (D <= 0) H = 0;
	else if (Mx == C.R) H = std::fmod(((C.G - C.B) / D) * 60.0 + 360.0, 360.0);
	else if (Mx == C.G) H = ((C.B - C.R) / D) * 60.0 + 120.0;
	else H = ((C.R - C.G) / D) * 60.0 + 240.0;
}
Rgb FromHsv(double H, double S, double V)
{
	const double C = V * S, Hp = std::fmod(H, 360.0) / 60.0, X = C * (1 - std::fabs(std::fmod(Hp, 2.0) - 1)), M = V - C;
	Rgb O;
	if (Hp < 1) O = {C, X, 0};
	else if (Hp < 2) O = {X, C, 0};
	else if (Hp < 3) O = {0, C, X};
	else if (Hp < 4) O = {0, X, C};
	else if (Hp < 5) O = {X, 0, C};
	else O = {C, 0, X};
	return {O.R + M, O.G + M, O.B + M};
}
Rgb Mix(const Rgb& A, const Rgb& B, double T) { return {A.R + (B.R - A.R) * T, A.G + (B.G - A.G) * T, A.B + (B.B - A.B) * T}; }
Rgb Scale(const Rgb& A, double K) { return {A.R * K, A.G * K, A.B * K}; }
} // namespace FinishDetail
using namespace FinishDetail;

namespace Palette
{
Rgb Colour(int Index) { return kColours[std::min(Count - 1, std::max(0, Index))]; }
const char* Name(int Index) { return Index >= 0 && Index < Count ? kNames[Index] : "Custom"; }
const char* Finish(int Index) { return kFinishes[std::min(FinishCount - 1, std::max(0, Index))]; }
int FinishIndex(const std::string& F)
{
	for (int I = 0; I < FinishCount; ++I)
		if (F == kFinishes[I]) return I;
	return -1;
}
const char* FinishName(const std::string& F)
{
	if (F == "matte") return "Matte";
	if (F == "metallic") return "Metallic flake";
	if (F == "chrome") return "Chrome";
	if (F == "patina") return "Old patina";
	return "Gloss";
}
const char* Coat(int Index) { return kCoats[std::min(CoatCount - 1, std::max(0, Index))]; }
const char* CoatName(const std::string& C)
{
	if (C == "clear") return "Clear lacquer";
	if (C == "satin_clear") return "Satin clear lacquer";
	if (C == "enamel_black") return "Black engine enamel";
	if (C == "enamel_silver") return "Silver engine enamel";
	return "Coat";
}
bool IsLacquer(const std::string& C) { return C == "clear" || C == "satin_clear"; }
} // namespace Palette

bool PartFinish::operator==(const PartFinish& O) const
{
	return Rust == O.Rust && Grime == O.Grime && bBlasted == O.bBlasted && BlastQ == O.BlastQ && Colour == O.Colour && Finish == O.Finish &&
		   PaintQ == O.PaintQ && Primer == O.Primer && bPrimerTop == O.bPrimerTop && Coat == O.Coat && CoatQ == O.CoatQ && Holes == O.Holes &&
		   Dents == O.Dents && Filled == O.Filled && Sanded == O.Sanded && Bend == O.Bend && Plates == O.Plates;
}

std::string JobWord(double Q, double Overdone)
{
	std::string W = Q > 0.95 ? "a perfect coat" : (Q > 0.85 ? "a good coat" : (Q > 0.7 ? "a bit patchy" : "patchy"));
	if (Overdone > 0.15) W += ", with runs";
	else if (Overdone > 0.04) W += ", a few runs";
	return W;
}

namespace FinishDetail2
{
std::string BlastWord(double Q, double Over)
{
	std::string W = Q > 0.95 ? "clean bright metal" : (Q > 0.85 ? "clean metal" : (Q > 0.7 ? "mostly clean, some rust left" : "patchy, rust left in places"));
	if (Over > 0.15) W += ", the thin metal warped where it was held too long";
	else if (Over > 0.04) W += ", a little pitting";
	return W;
}

double Score(const Job& J, const FinishTuning& T)
{
	const double Hand = J.Quality > 0 ? Clamp01(J.Quality) : T.HandCoat;
	(void)T;
	return Hand;
}
} // namespace FinishDetail2
using namespace FinishDetail2;

std::string Check(const PartFinish& F, const Job& J, const FinishTuning& T)
{
	switch (J.Act)
	{
	case EAct::Blast:
		if (F.bBlasted && F.Rust < 0.01 && F.BlastQ > 0.95) return "It's already clean bare metal.";
		return std::string();
	case EAct::Prime:
		if (F.Rust > T.MaxPaintRust) return "Too rusty to prime. Blast it back to bare metal first.";
		if (const char* Why = DeadIronCondition::FillerBeforePrimer(F)) return Why;
		if (const char* Why = DeadIronWeld::PlatesBeforePrimer(F.Plates)) return Why;
		if (F.bPrimerTop) return "It's already in primer. Spray its colour on.";
		return std::string();
	case EAct::Paint:
	{
		if (F.Rust > T.MaxPaintRust) return "Too rusty to paint. Blast it back to bare metal first.";
		if (const char* Why = DeadIronCondition::FillerBeforePrimer(F)) return Why;
		if (const char* Why = DeadIronWeld::PlatesBeforePrimer(F.Plates)) return Why;
		const std::string Fin = Palette::FinishIndex(J.Finish) >= 0 ? J.Finish : "gloss";
		if (!F.bPrimerTop && F.Finish == Fin && F.Colour == J.Colour)
			return std::string("It's already ") + Lower(Palette::FinishName(Fin)) + " " + Lower(Palette::Name(J.Colour)) + ".";
		return std::string();
	}
	case EAct::Coat:
	{
		bool bCoat = false;
		for (int I = 0; I < Palette::CoatCount; ++I) bCoat = bCoat || J.Finish == Palette::Coat(I);
		if (!bCoat) return "That's not a coat the spray gun has.";
		if (Palette::IsLacquer(J.Finish) && F.bPrimerTop) return "Lacquer goes over the colour, not bare primer. Spray the colour coat on first.";
		if (Palette::IsLacquer(J.Finish) && F.PaintQ < 0) return "Lacquer goes over fresh paint. Spray its colour on first.";
		if (F.Rust > T.MaxPaintRust) return "Too rusty to coat. Blast it back to bare metal first.";
		return std::string();
	}
	}
	return std::string();
}

std::string Apply(PartFinish& F, const Job& J, const std::string& What, const FinishTuning& T)
{
	const double Q = Score(J, T);
	switch (J.Act)
	{
	case EAct::Blast:
	{
		// Everything off it back to steel: old paint, primer, lacquer, rust (all of it from a good blast,
		// what the score missed is left in the pits), and the dirt.
		F.Rust = F.Rust * Clamp01((T.BlastClean - Q) / T.BlastClean);
		F.Grime = 0;
		F.bBlasted = true;
		F.BlastQ = Q;
		F.Bare = 0;
		F.Colour = -1;
		F.Finish.clear();
		F.PaintQ = -1;
		F.Primer = 0;
		F.bPrimerTop = false;
		F.Coat.clear();
		F.CoatQ = 0;
		// (Its dents stay, and its holes open: only welding closes those.)
		DeadIronCondition::CoverChips(F);
		return "Blasted the " + What + ": " + BlastWord(Q, J.Runs);
	}
	case EAct::Prime:
	{
		// Grey primer: over a good blast it keys better.
		const double Key = F.bBlasted ? T.BlastKey * F.BlastQ : 0.0;
		F.Coat.clear();
		F.CoatQ = 0;
		F.Primer = Clamp01(Q + Key);
		F.bPrimerTop = true;
		F.bBlasted = false;
		F.Bare = 0;
		DeadIronCondition::CoverChips(F);
		return "Primed the " + What + ": " + JobWord(F.Primer, J.Runs);
	}
	case EAct::Paint:
	{
		const bool bPrimed = F.bPrimerTop;
		F.Colour = std::min(Palette::Count - 1, std::max(0, J.Colour));
		F.Finish = Palette::FinishIndex(J.Finish) >= 0 ? J.Finish : "gloss";
		F.Coat.clear();
		F.CoatQ = 0;
		double PQ = Q;
		if (bPrimed) PQ = std::min(1.0, PQ + T.PrimerBonus * F.Primer);
		F.bPrimerTop = false;
		F.bBlasted = false;
		F.Bare = 0;
		F.PaintQ = PQ;
		DeadIronCondition::CoverChips(F);
		std::string Text = "Sprayed the " + What + " " + Lower(Palette::FinishName(F.Finish)) + " " + Lower(Palette::Name(F.Colour));
		if (bPrimed) Text += " over primer";
		return Text + ": " + JobWord(PQ, J.Runs);
	}
	case EAct::Coat:
	{
		if (Palette::IsLacquer(J.Finish))
		{
			if (F.PaintQ >= 0 && !Palette::IsLacquer(F.Coat)) F.PaintQ = std::min(1.0, F.PaintQ + T.LacquerBonus * Q);
		}
		else
		{
			const bool bSilver = J.Finish == "enamel_silver";
			F.Colour = bSilver ? 8 : 6;
			F.Finish = bSilver ? "metallic" : "gloss";
			const double Under = F.bPrimerTop ? F.Primer : 0.0;
			F.PaintQ = std::min(1.0, Q + T.PrimerBonus * Under);
			F.bPrimerTop = false;
			F.bBlasted = false;
			F.Bare = 0;
			DeadIronCondition::CoverChips(F);
		}
		F.Coat = J.Finish;
		F.CoatQ = Q;
		return "Gave the " + What + " a coat of " + Lower(Palette::CoatName(J.Finish)) + ": " + JobWord(Q, J.Runs);
	}
	}
	return std::string();
}

void Weather(PartFinish& F, double Dt, const FinishTuning& T)
{
	// (The bare metal at its dents' chips stands and rusts too: Sim/Condition.)
	DeadIronCondition::WeatherChips(F, Dt);
	if (!F.bBlasted || Dt <= 0) return;
	const double Past = std::max(0.0, F.Bare + Dt - std::max(F.Bare, T.FlashAfter));
	F.Bare += Dt;
	F.Rust = std::min(1.0, F.Rust + T.FlashRate * Past);
}

Look LookOf(const PartFinish& F, const Factory& Own)
{
	Look L;
	L.Rust = F.Rust;
	L.Grime = F.Grime;
	if (F.bBlasted)
	{
		// Bare steel: metal, a fine matte tooth (rougher for a coarse, patchy blast).
		L.Colour = Palette::BareSteel();
		L.Metallic = BareLook::Metallic;
		L.Roughness = BareLook::Roughness + 0.12 * (1.0 - F.BlastQ);
		L.Bare = 1.0;
		return L;
	}
	if (!F.Repainted())
	{
		L.Colour = Own.Colour;
		L.Metallic = Own.Metallic;
		L.Roughness = Own.Roughness;
		return L;
	}
	L.Patchy = F.bPrimerTop ? 1.0 - F.Primer : 1.0 - std::max(0.0, F.PaintQ);
	if (F.bPrimerTop)
	{
		L.Colour = Palette::Primer();
		L.Metallic = 0;
		L.Roughness = 0.92;   // (dead matt grey: the person, 0.13.0, "should have a grey matte finish")
		return L;
	}
	// Torque Shed FinishLook.
	Rgb C = Palette::Colour(F.Colour);
	double Metal = 0.05, Rough = 0.12;
	if (F.Finish == "matte")
	{
		Metal = 0;
		Rough = 0.9;
		C = Scale(C, 0.92);
	}
	else if (F.Finish == "metallic")
	{
		Metal = 0.8;
		Rough = 0.32;
		C = Mix(C, {1, 1, 1}, 0.08);
	}
	else if (F.Finish == "chrome")
	{
		Metal = 1;
		Rough = 0.1;
		C = Mix(C, {0.97, 0.97, 0.99}, 0.7);
	}
	else if (F.Finish == "patina")
	{
		Metal = 0.15;
		Rough = 0.78;
		double H, S, V;
		ToHsv(C, H, S, V);
		C = FromHsv(H, S * 0.55, V * 0.8);
	}
	// (A satin clear takes the shine off, as Torque Shed's flattener does.)
	if (F.Coat == "satin_clear") Rough = Rough + (0.8 - Rough) * 0.5;
	L.Colour = C;
	L.Metallic = Metal;
	L.Roughness = Rough;
	return L;
}
} // namespace DeadIronWorkshop
